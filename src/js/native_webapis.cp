// src/js/native_webapis.cp
// CapSurf QuickJS Native WebAPI Bridge
// Exposes pure-CP WHATWG URLPattern, cap:url (RFC 2397 Data URL, PSL site boundary),
// structured-clone, opfs, indexeddb, and web-streams directly onto QuickJS globalThis.

import {
    URLPattern,
    URLPatternInit,
    URLPatternOptions,
    URLPatternResult,
    URLPatternComponentResult,
} from "cap:url/pattern";
import { parseDataUrl, isSameSite, registrableDomain } from "cap:url";
import {
    fillRandom,
    randomUUIDInto,
    hmacSha256Raw,
    hmacSha512Raw,
    pbkdf2Raw,
} from "cap:crypto";
import { CloneGraph, structuredClone } from "cap:web/clone";
import {
    OpfsStorage,
    GetHandleOptions,
    CreateWritableOptions,
} from "cap:web/opfs";
import {
    IDBKey,
    IDBDatabase,
    IDBTransactionMode,
    ObjectStoreOptions,
} from "cap:web/idb";
import {
    ReadableStream,
    WritableStream,
    TransformStream,
    PipeOptions,
    pipeTo,
    pipeThrough,
} from "cap:web/streams";
import { isValidHeaderName, isValidHeaderValue } from "../net/headers_parser.cp";
import { isForbiddenRequestHeader, isForbiddenMethod } from "../net/forbidden_headers.cp";
import { isSafelistRequestHeader } from "../net/cors.cp";
import { parseReferrerPolicy, determineReferrer, isPotentiallyTrustworthy } from "../net/referrer_policy.cp";
import { privateNetworkRefusal } from "../net/private_network.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JsContext,
    JS_TAG_OBJECT,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    JS_CFUNC_constructor,
    jsNull,
    jsUndefined,
    jsTrue,
    jsFalse,
    jsBool,
    jsInt,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    jsNewString,
    jsException,
    defineMethod,
    JS_GetRuntime,
    JS_NewClass,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_SetConstructorBit,
    JS_NewCFunction2,
    JS_DefinePropertyValueStr,
    JS_GetGlobalObject,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_NewObject,
    JS_NewArray,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_NewArrayBufferCopy,
    JS_NewUint8ArrayCopy,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetUint8Array,
} from "./qjs_engine.cp";
import {
    webidlExtractBytes,
    webidlEnsureClassId,
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlToBoolean,
} from "./webidl_runtime.cp";

pub let g_urlpattern_class_id: u32 = 0;

struct JsUrlPatternData {
    pattern: URLPattern,
    owned_buf: []u8,
}

@c fn qjs_urlpattern_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    const ptr = JS_GetOpaque(val, g_urlpattern_class_id);
    if (ptr != null) {
        const data = unsafe { @as(*JsUrlPatternData, @ptrCast(ptr.?)) };
        // QuickJS GC finalizer releases opaque JsUrlPatternData and its owned string arena buffer.
        if (data.owned_buf.len > 0) {
            unsafe { std.heap.page_allocator.free(data.owned_buf); }
        }
        unsafe { std.heap.page_allocator.destroy(data); }
    }
}

struct TempCStr {
    ptr: [*]const u8!? = null,
    len: usize = 0,
    present: bool = false,
}

fn freeTempCStrs(ctx: *JSContext, items: []TempCStr) {
    for (item of items) {
        if (item.ptr != null) {
            JS_FreeCString(ctx, item.ptr);
        }
    }
}

fn readOptionalStrProp(ctx: *JSContext, obj: JSValue, key: [*:0]const u8, out: *TempCStr): bool {
    const val = JS_GetPropertyStr(ctx, obj, key);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val)) return false;
    if (jsIsUndefined(val)) {
        out.* = TempCStr{ ptr: null, len: 0, present: false };
        return true;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return false;
    out.* = TempCStr{ ptr: ptr, len: len, present: true };
    return true;
}

fn readUrlPatternOptions(ctx: *JSContext, val: JSValue, out_opts: *URLPatternOptions): bool {
    if (jsIsUndefined(val) || jsIsNull(val)) {
        out_opts.* = URLPatternOptions{};
        return true;
    }
    if (val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "URLPatternOptions must be an object");
        return false;
    }
    const ic = JS_GetPropertyStr(ctx, val, "ignoreCase");
    defer JS_FreeValue(ctx, ic);
    if (jsIsException(ic)) return false;
    out_opts.* = URLPatternOptions{
        ignoreCase: webidlToBoolean(ctx, ic),
    };
    return true;
}

fn sliceFromBuf(buf: []u8, offset: *usize, t: TempCStr): string? {
    if (!t.present) return null;
    if (t.len == 0) return "";
    const start = offset.*;
    const end = start + t.len;
    unsafe { @memcpy(buf[start..end], t.ptr.?[0..t.len]); }
    offset.* = end;
    return buf[start..end];
}

fn sliceFromTemp(t: TempCStr): string? {
    if (!t.present) return null;
    if (t.len == 0) return "";
    return unsafe { t.ptr.?[0..t.len] };
}

@c fn qjs_urlpattern_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'URLPattern': Please use the 'new' operator.");
    }

    let opts = URLPatternOptions{};
    let is_init = false;
    let cstrs: [11]TempCStr = [TempCStr{}; 11];
    defer freeTempCStrs(ctx, cstrs[0..]);

    if (argc == 0 || jsIsUndefined(unsafe { argv[0] })) {
        is_init = true;
        if (argc >= 2 && !readUrlPatternOptions(ctx, unsafe { argv[1] }, &opts)) {
            return jsException();
        }
    } else {
        const arg0 = unsafe { argv[0] };
        if (arg0.tag == JS_TAG_OBJECT) {
            is_init = true;
            if (argc >= 2) {
                const arg1 = unsafe { argv[1] };
                if (!jsIsUndefined(arg1) && !jsIsNull(arg1) && arg1.tag != JS_TAG_OBJECT) {
                    return webidlThrowTypeError(ctx, "Failed to construct 'URLPattern': baseURL cannot be provided when input is an object.");
                }
                if (!readUrlPatternOptions(ctx, arg1, &opts)) {
                    return jsException();
                }
            }
            if (!readOptionalStrProp(ctx, arg0, "protocol", &cstrs[0])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "username", &cstrs[1])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "password", &cstrs[2])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "hostname", &cstrs[3])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "port", &cstrs[4])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "pathname", &cstrs[5])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "search", &cstrs[6])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "hash", &cstrs[7])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "baseURL", &cstrs[8])) return jsException();
        } else {
            let p_len: usize = 0;
            const p_ptr = JS_ToCStringLen2(ctx, &p_len, arg0, 0);
            if (p_ptr == null) return jsException();
            cstrs[9] = TempCStr{ ptr: p_ptr, len: p_len, present: true };

            if (argc >= 2) {
                const arg1 = unsafe { argv[1] };
                if (!jsIsUndefined(arg1)) {
                    if (arg1.tag == JS_TAG_OBJECT) {
                        if (!readUrlPatternOptions(ctx, arg1, &opts)) {
                            return jsException();
                        }
                    } else {
                        let b_len: usize = 0;
                        const b_ptr = JS_ToCStringLen2(ctx, &b_len, arg1, 0);
                        if (b_ptr == null) return jsException();
                        cstrs[10] = TempCStr{ ptr: b_ptr, len: b_len, present: true };
                        if (argc >= 3 && !readUrlPatternOptions(ctx, unsafe { argv[2] }, &opts)) {
                            return jsException();
                        }
                    }
                } else if (argc >= 3 && !readUrlPatternOptions(ctx, unsafe { argv[2] }, &opts)) {
                    return jsException();
                }
            }
        }
    }

    let total_len: usize = 0;
    for (item of cstrs) {
        if (item.present) total_len += item.len;
    }

    let empty_buf: [0]u8 = [];
    let owned_buf: []u8 = empty_buf[0..0];
    if (total_len > 0) {
        // Backing string buffer owned by JsUrlPatternData; freed in qjs_urlpattern_finalizer.
        owned_buf = unsafe { std.heap.page_allocator.alloc(u8, total_len) } catch {
            return webidlThrowTypeError(ctx, "Out of memory constructing URLPattern");
        };
    }

    let offset: usize = 0;
    let compiled: URLPattern? = null;
    if (is_init) {
        const init = URLPatternInit{
            protocol: sliceFromBuf(owned_buf, &offset, cstrs[0]),
            username: sliceFromBuf(owned_buf, &offset, cstrs[1]),
            password: sliceFromBuf(owned_buf, &offset, cstrs[2]),
            hostname: sliceFromBuf(owned_buf, &offset, cstrs[3]),
            port: sliceFromBuf(owned_buf, &offset, cstrs[4]),
            pathname: sliceFromBuf(owned_buf, &offset, cstrs[5]),
            search: sliceFromBuf(owned_buf, &offset, cstrs[6]),
            hash: sliceFromBuf(owned_buf, &offset, cstrs[7]),
            baseURL: sliceFromBuf(owned_buf, &offset, cstrs[8]),
        };
        compiled = URLPattern.fromInitOpts(init, opts);
    } else {
        const pat_str = sliceFromBuf(owned_buf, &offset, cstrs[9]) orelse "";
        const base_str = sliceFromBuf(owned_buf, &offset, cstrs[10]);
        compiled = URLPattern.fromStringOpts(pat_str, base_str, opts);
    }

    if (compiled == null) {
        if (owned_buf.len > 0) unsafe { std.heap.page_allocator.free(owned_buf); }
        return webidlThrowTypeError(ctx, "Failed to construct 'URLPattern': Invalid URLPattern.");
    }

    // QuickJS opaque state object; released in qjs_urlpattern_finalizer.
    let data = unsafe { std.heap.page_allocator.create(JsUrlPatternData) } catch {
        if (owned_buf.len > 0) unsafe { std.heap.page_allocator.free(owned_buf); }
        return webidlThrowTypeError(ctx, "Out of memory constructing URLPattern");
    };
    data.* = JsUrlPatternData{
        pattern: compiled.?,
        owned_buf: owned_buf,
    };

    const obj = JS_NewObjectClass(ctx, @intCast(g_urlpattern_class_id));
    if (jsIsException(obj)) {
        if (owned_buf.len > 0) unsafe { std.heap.page_allocator.free(owned_buf); }
        unsafe { std.heap.page_allocator.destroy(data); }
        return obj;
    }
    const proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn getUrlPatternData(ctx: *JSContext, this_val: JSValue): (*JsUrlPatternData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_urlpattern_class_id);
    if (ptr == null) return null;
    return unsafe { @as(*JsUrlPatternData, @ptrCast(ptr.?)) };
}

fn isUrlPatternIdentPart(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
}

fn shouldCollapseFullWildcard(raw: []const u8, pos: usize): bool {
    if (pos == 0) return true;
    const prev = raw[pos - 1];
    if (prev == '}') return false;
    if (isUrlPatternIdentPart(prev)) {
        let j = pos;
        while (j > 0 && isUrlPatternIdentPart(raw[j - 1])) : (j -= 1) {}
        if (j > 0 && raw[j - 1] == ':') return false;
    }
    return true;
}

fn jsNewCanonicalPatternString(ctx: *JSContext, raw: []const u8): JSValue {
    if (std.mem.indexOf(u8, raw, "(.*)") == null) {
        return jsNewString(ctx, raw);
    }
    let stack_buf: [512]u8 = [0; 512];
    let heap_buf: []u8 = [];
    defer {
        if (heap_buf.len > 0) unsafe { std.heap.page_allocator.free(heap_buf); }
    }
    let out: []u8 = stack_buf[0..stack_buf.len];
    if (raw.len > stack_buf.len) {
        // Function-scoped fallback scratch buffer when pattern exceeds 512 bytes.
        heap_buf = unsafe { std.heap.page_allocator.alloc(u8, raw.len) } catch {
            return jsNewString(ctx, raw);
        };
        out = heap_buf;
    }
    let i: usize = 0;
    let w: usize = 0;
    while (i < raw.len) {
        if (raw[i] == '\\' && i + 1 < raw.len) {
            out[w] = raw[i];
            out[w + 1] = raw[i + 1];
            w += 2;
            i += 2;
            continue;
        }
        if (i + 4 <= raw.len &&
            raw[i] == '(' && raw[i + 1] == '.' && raw[i + 2] == '*' && raw[i + 3] == ')' &&
            shouldCollapseFullWildcard(raw, i))
        {
            out[w] = '*';
            w += 1;
            i += 4;
            continue;
        }
        out[w] = raw[i];
        w += 1;
        i += 1;
    }
    return jsNewString(ctx, out[0..w]);
}

@c fn qjs_urlpattern_get_protocol(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.protocol);
}
@c fn qjs_urlpattern_get_username(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.username);
}
@c fn qjs_urlpattern_get_password(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.password);
}
@c fn qjs_urlpattern_get_hostname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.hostname);
}
@c fn qjs_urlpattern_get_port(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.port);
}
@c fn qjs_urlpattern_get_pathname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.pathname);
}
@c fn qjs_urlpattern_get_search(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.search);
}
@c fn qjs_urlpattern_get_hash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewCanonicalPatternString(ctx, d.pattern.hash);
}
@c fn qjs_urlpattern_get_has_regexp_groups(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(d.pattern.hasRegExpGroups());
}

fn setPropertySlice(ctx: *JSContext, obj: JSValue, name: []const u8, val: JSValue) {
    let stack_buf: [256]u8 = [0; 256];
    if (name.len < stack_buf.len) {
        @memcpy(stack_buf[0..name.len], name);
        stack_buf[name.len] = 0;
        unsafe { * = JS_SetPropertyStr(ctx, obj, @ptrCast(&stack_buf[0]), val); }
        return;
    }
    // Function-scoped NUL-terminated key buffer when property name exceeds 255 bytes.
    let heap_buf = unsafe { std.heap.page_allocator.alloc(u8, name.len + 1) } catch {
        JS_FreeValue(ctx, val);
        return;
    };
    defer unsafe { std.heap.page_allocator.free(heap_buf); }
    @memcpy(heap_buf[0..name.len], name);
    heap_buf[name.len] = 0;
    unsafe { * = JS_SetPropertyStr(ctx, obj, @ptrCast(heap_buf.ptr), val); }
}

fn buildComponentResultObj(ctx: *JSContext, comp: URLPatternComponentResult): JSValue {
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    * = JS_SetPropertyStr(ctx, obj, "input", jsNewString(ctx, comp.input));
    const groups_obj = JS_NewObject(ctx);
    if (jsIsException(groups_obj)) {
        JS_FreeValue(ctx, obj);
        return groups_obj;
    }
    let i: usize = 0;
    while (i < comp.group_count) : (i += 1) {
        const g = comp.groups[i];
        const g_val = if (g.value != null) jsNewString(ctx, g.value.?) else jsUndefined();
        setPropertySlice(ctx, groups_obj, g.name, g_val);
    }
    * = JS_SetPropertyStr(ctx, obj, "groups", groups_obj);
    return obj;
}

fn setInitFieldIfPresent(ctx: *JSContext, obj: JSValue, key: [*:0]const u8, s: string?) {
    if (v := s) {
        * = JS_SetPropertyStr(ctx, obj, key, jsNewString(ctx, v));
    }
}

fn execUrlPatternCommon(ctx: *JSContext, d: *JsUrlPatternData, argc: i32, argv: [*]const JSValue!, build_result: bool): JSValue {
    let cstrs: [11]TempCStr = [TempCStr{}; 11];
    defer freeTempCStrs(ctx, cstrs[0..]);

    let is_init = false;
    let matched_res: URLPatternResult? = null;
    let path_buf: [2048]u8 = [0; 2048];

    if (argc == 0 || jsIsUndefined(unsafe { argv[0] })) {
        is_init = true;
        matched_res = d.pattern.execInit(URLPatternInit{});
    } else {
        const arg0 = unsafe { argv[0] };
        if (arg0.tag == JS_TAG_OBJECT) {
            if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
                return webidlThrowTypeError(ctx, "Failed to execute on 'URLPattern': baseURL cannot be provided when input is an object.");
            }
            is_init = true;
            if (!readOptionalStrProp(ctx, arg0, "protocol", &cstrs[0])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "username", &cstrs[1])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "password", &cstrs[2])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "hostname", &cstrs[3])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "port", &cstrs[4])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "pathname", &cstrs[5])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "search", &cstrs[6])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "hash", &cstrs[7])) return jsException();
            if (!readOptionalStrProp(ctx, arg0, "baseURL", &cstrs[8])) return jsException();

            const init = URLPatternInit{
                protocol: sliceFromTemp(cstrs[0]),
                username: sliceFromTemp(cstrs[1]),
                password: sliceFromTemp(cstrs[2]),
                hostname: sliceFromTemp(cstrs[3]),
                port: sliceFromTemp(cstrs[4]),
                pathname: sliceFromTemp(cstrs[5]),
                search: sliceFromTemp(cstrs[6]),
                hash: sliceFromTemp(cstrs[7]),
                baseURL: sliceFromTemp(cstrs[8]),
            };
            matched_res = d.pattern.execInit(init);
        } else {
            let inp_len: usize = 0;
            const inp_ptr = JS_ToCStringLen2(ctx, &inp_len, arg0, 0);
            if (inp_ptr == null) return jsException();
            cstrs[9] = TempCStr{ ptr: inp_ptr, len: inp_len, present: true };

            let base_str: string? = null;
            if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
                let b_len: usize = 0;
                const b_ptr = JS_ToCStringLen2(ctx, &b_len, unsafe { argv[1] }, 0);
                if (b_ptr == null) return jsException();
                cstrs[10] = TempCStr{ ptr: b_ptr, len: b_len, present: true };
                base_str = sliceFromTemp(cstrs[10]);
            }
            const inp_str = sliceFromTemp(cstrs[9]) orelse "";
            matched_res = d.pattern.execInto(inp_str, base_str, path_buf[0..]);
        }
    }

    if (matched_res == null) {
        return if (build_result) jsNull() else jsFalse();
    }
    if (!build_result) {
        return jsTrue();
    }

    const r = matched_res.?;
    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;

    const inputs_arr = JS_NewArray(ctx);
    if (is_init) {
        const init_obj = JS_NewObject(ctx);
        setInitFieldIfPresent(ctx, init_obj, "protocol", sliceFromTemp(cstrs[0]));
        setInitFieldIfPresent(ctx, init_obj, "username", sliceFromTemp(cstrs[1]));
        setInitFieldIfPresent(ctx, init_obj, "password", sliceFromTemp(cstrs[2]));
        setInitFieldIfPresent(ctx, init_obj, "hostname", sliceFromTemp(cstrs[3]));
        setInitFieldIfPresent(ctx, init_obj, "port", sliceFromTemp(cstrs[4]));
        setInitFieldIfPresent(ctx, init_obj, "pathname", sliceFromTemp(cstrs[5]));
        setInitFieldIfPresent(ctx, init_obj, "search", sliceFromTemp(cstrs[6]));
        setInitFieldIfPresent(ctx, init_obj, "hash", sliceFromTemp(cstrs[7]));
        setInitFieldIfPresent(ctx, init_obj, "baseURL", sliceFromTemp(cstrs[8]));
        * = JS_SetPropertyUint32(ctx, inputs_arr, 0, init_obj);
    } else {
        const inp_str = sliceFromTemp(cstrs[9]) orelse "";
        * = JS_SetPropertyUint32(ctx, inputs_arr, 0, jsNewString(ctx, inp_str));
        if (b := sliceFromTemp(cstrs[10])) {
            * = JS_SetPropertyUint32(ctx, inputs_arr, 1, jsNewString(ctx, b));
        }
    }
    * = JS_SetPropertyStr(ctx, out, "inputs", inputs_arr);
    * = JS_SetPropertyStr(ctx, out, "protocol", buildComponentResultObj(ctx, r.protocol));
    * = JS_SetPropertyStr(ctx, out, "username", buildComponentResultObj(ctx, r.username));
    * = JS_SetPropertyStr(ctx, out, "password", buildComponentResultObj(ctx, r.password));
    * = JS_SetPropertyStr(ctx, out, "hostname", buildComponentResultObj(ctx, r.hostname));
    * = JS_SetPropertyStr(ctx, out, "port", buildComponentResultObj(ctx, r.port));
    * = JS_SetPropertyStr(ctx, out, "pathname", buildComponentResultObj(ctx, r.pathname));
    * = JS_SetPropertyStr(ctx, out, "search", buildComponentResultObj(ctx, r.search));
    * = JS_SetPropertyStr(ctx, out, "hash", buildComponentResultObj(ctx, r.hash));
    return out;
}

@c fn qjs_urlpattern_test(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return execUrlPatternCommon(ctx, d, argc, argv, false);
}

@c fn qjs_urlpattern_exec(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getUrlPatternData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return execUrlPatternCommon(ctx, d, argc, argv, true);
}

fn registerUrlPatternClass(ctx: *JSContext, global_obj: JSValue) {
    const rt = JS_GetRuntime(ctx);
    webidlEnsureClassId(rt, &g_urlpattern_class_id);
    let def = JSClassDef{
        class_name: "URLPattern",
        finalizer: qjs_urlpattern_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_urlpattern_class_id, &def);
    webidlRegisterDescriptor(g_urlpattern_class_id, 0, "URLPattern");

    const proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, proto, "protocol", qjs_urlpattern_get_protocol, null);
    webidlDefineGetterSetter(ctx, proto, "username", qjs_urlpattern_get_username, null);
    webidlDefineGetterSetter(ctx, proto, "password", qjs_urlpattern_get_password, null);
    webidlDefineGetterSetter(ctx, proto, "hostname", qjs_urlpattern_get_hostname, null);
    webidlDefineGetterSetter(ctx, proto, "port", qjs_urlpattern_get_port, null);
    webidlDefineGetterSetter(ctx, proto, "pathname", qjs_urlpattern_get_pathname, null);
    webidlDefineGetterSetter(ctx, proto, "search", qjs_urlpattern_get_search, null);
    webidlDefineGetterSetter(ctx, proto, "hash", qjs_urlpattern_get_hash, null);
    webidlDefineGetterSetter(ctx, proto, "hasRegExpGroups", qjs_urlpattern_get_has_regexp_groups, null);
    webidlDefineMethod(ctx, proto, "test", qjs_urlpattern_test, 0);
    webidlDefineMethod(ctx, proto, "exec", qjs_urlpattern_exec, 0);
    webidlDefineToStringTag(ctx, proto, "URLPattern");
    JS_SetClassProto(ctx, g_urlpattern_class_id, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_urlpattern_ctor, "URLPattern", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructorBit(ctx, ctor, true);
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "URLPattern", ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    JS_FreeValue(ctx, proto);
}

@c fn nwaUrlPatternTest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();

    const pat_val = unsafe { argv[0] };
    const inp_val = unsafe { argv[1] };

    let pat_len: usize = 0;
    const pat_ptr = JS_ToCStringLen2(ctx, &pat_len, pat_val, 0);
    if (pat_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, pat_ptr);

    let inp_len: usize = 0;
    const inp_ptr = JS_ToCStringLen2(ctx, &inp_len, inp_val, 0);
    if (inp_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, inp_ptr);

    let pat_base_ptr: [*]const u8!? = null;
    let pat_base_len: usize = 0;
    if (argc >= 3) {
        const pb_val = unsafe { argv[2] };
        if (!jsIsUndefined(pb_val) && !jsIsNull(pb_val)) {
            pat_base_ptr = JS_ToCStringLen2(ctx, &pat_base_len, pb_val, 0);
        }
    }
    defer if (pat_base_ptr != null) JS_FreeCString(ctx, pat_base_ptr);

    let inp_base_ptr: [*]const u8!? = null;
    let inp_base_len: usize = 0;
    if (argc >= 4) {
        const ib_val = unsafe { argv[3] };
        if (!jsIsUndefined(ib_val) && !jsIsNull(ib_val)) {
            inp_base_ptr = JS_ToCStringLen2(ctx, &inp_base_len, ib_val, 0);
        }
    }
    defer if (inp_base_ptr != null) JS_FreeCString(ctx, inp_base_ptr);

    const pat_slice: []const u8 = unsafe { pat_ptr.?[0..pat_len] };
    const inp_slice: []const u8 = unsafe { inp_ptr.?[0..inp_len] };

    let pat_base: string? = null;
    if (pat_base_ptr != null) {
        pat_base = unsafe { pat_base_ptr.?[0..pat_base_len] };
    }
    let inp_base: string? = null;
    if (inp_base_ptr != null) {
        inp_base = unsafe { inp_base_ptr.?[0..inp_base_len] };
    }

    if (pat := URLPattern.fromString(pat_slice, pat_base)) {
        return jsBool(pat.testUrl(inp_slice, inp_base));
    }
    return jsFalse();
}

@c fn nwaParseDataUrl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const url_val = unsafe { argv[0] };
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, url_val, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);

    const url_slice: []const u8 = unsafe { url_ptr.?[0..url_len] };
    if (du := parseDataUrl(url_slice)) {
        const essence = du.essence();
        let stack_decode: [8192]u8 = [0; 8192];
        let heap_decode: ([]u8)? = null;
        defer if (heap_decode != null) unsafe { std.heap.page_allocator.free(heap_decode.?); }

        let decode_buf: []u8 = stack_decode[0..];
        if (du.data.len > stack_decode.len) {
            const alloc_buf = unsafe { std.heap.page_allocator.alloc(u8, du.data.len + 16) } catch return jsNull();
            heap_decode = alloc_buf;
            decode_buf = alloc_buf;
        }

        if (decoded := du.decodePayload(decode_buf)) {
            const total_len = essence.len + 1 + decoded.len;
            let stack_out: [8448]u8 = [0; 8448];
            if (total_len <= stack_out.len) {
                @memcpy(stack_out[0..essence.len], essence);
                stack_out[essence.len] = '|';
                @memcpy(stack_out[essence.len + 1 .. total_len], decoded);
                return jsNewString(ctx, stack_out[0..total_len]);
            }
            let heap_out = unsafe { std.heap.page_allocator.alloc(u8, total_len) } catch return jsNull();
            defer unsafe { std.heap.page_allocator.free(heap_out); }
            @memcpy(heap_out[0..essence.len], essence);
            heap_out[essence.len] = '|';
            @memcpy(heap_out[essence.len + 1 .. total_len], decoded);
            return jsNewString(ctx, heap_out);
        }
    }
    return jsNull();
}

@c fn nwaIsSameSite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();

    const a_val = unsafe { argv[0] };
    const b_val = unsafe { argv[1] };

    let a_len: usize = 0;
    const a_ptr = JS_ToCStringLen2(ctx, &a_len, a_val, 0);
    if (a_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, a_ptr);

    let b_len: usize = 0;
    const b_ptr = JS_ToCStringLen2(ctx, &b_len, b_val, 0);
    if (b_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, b_ptr);

    const a_slice: []const u8 = unsafe { a_ptr.?[0..a_len] };
    const b_slice: []const u8 = unsafe { b_ptr.?[0..b_len] };
    return jsBool(isSameSite(a_slice, b_slice));
}

@c fn nwaRegistrableDomain(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const host_val = unsafe { argv[0] };
    let host_len: usize = 0;
    const host_ptr = JS_ToCStringLen2(ctx, &host_len, host_val, 0);
    if (host_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, host_ptr);

    const host_slice: []const u8 = unsafe { host_ptr.?[0..host_len] };
    if (rd := registrableDomain(host_slice)) {
        return jsNewString(ctx, rd);
    }
    return jsNull();
}

const OPFS_NATIVE_BASE_DIR: []const u8 = "/tmp/capsurf_opfs_native";

@c fn nwaStructuredCloneStr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const s_val = unsafe { argv[0] };
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(ctx, &s_len, s_val, 0);
    if (s_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, s_ptr);

    const s_slice: []const u8 = unsafe { s_ptr.?[0..s_len] };
    const alloc = std.heap.page_allocator;

    let g = CloneGraph.init(alloc);
    defer g.deinit();

    const root_id = g.addString(s_slice) catch return jsNull();
    const empty_transfers: [0]u32 = [];
    let decoded = structuredClone(alloc, *g, root_id, empty_transfers[0..]) catch return jsNull();
    defer decoded.deinit();

    const node = decoded.graph.getNode(decoded.root) catch return jsNull();
    return jsNewString(ctx, node.bytes);
}

@c fn nwaOpfsWrite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsFalse();

    const origin_val = unsafe { argv[0] };
    const path_val = unsafe { argv[1] };
    const content_val = unsafe { argv[2] };

    let origin_len: usize = 0;
    const origin_ptr = JS_ToCStringLen2(ctx, &origin_len, origin_val, 0);
    if (origin_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, origin_ptr);

    let path_len: usize = 0;
    const path_ptr = JS_ToCStringLen2(ctx, &path_len, path_val, 0);
    if (path_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, path_ptr);

    let content_len: usize = 0;
    const content_ptr = JS_ToCStringLen2(ctx, &content_len, content_val, 0);
    if (content_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, content_ptr);

    const origin_slice: []const u8 = unsafe { origin_ptr.?[0..origin_len] };
    const path_slice: []const u8 = unsafe { path_ptr.?[0..path_len] };
    const content_slice: []const u8 = unsafe { content_ptr.?[0..content_len] };

    const alloc = std.heap.page_allocator;
    let st = OpfsStorage.init(alloc, OPFS_NATIVE_BASE_DIR, origin_slice, 16 * 1024 * 1024) catch return jsFalse();
    defer st.deinit();

    let dir = st.getRoot();
    defer dir.deinit();

    let rest = path_slice;
    while (true) {
        if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
            const seg = rest[0..slash];
            let next_dir = dir.getDirectoryHandle(seg, GetHandleOptions { create: true }) catch return jsFalse();
            dir.deinit();
            dir = next_dir;
            rest = rest[slash + 1 ..];
        } else {
            break;
        }
    }

    let fh = dir.getFileHandle(rest, GetHandleOptions { create: true }) catch return jsFalse();
    defer fh.deinit();

    let w = fh.createWritable(CreateWritableOptions {}) catch return jsFalse();
    w.write(content_slice) catch {
        w.abort() catch {};
        return jsFalse();
    };
    w.close() catch return jsFalse();
    return jsTrue();
}

@c fn nwaOpfsRead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();

    const origin_val = unsafe { argv[0] };
    const path_val = unsafe { argv[1] };

    let origin_len: usize = 0;
    const origin_ptr = JS_ToCStringLen2(ctx, &origin_len, origin_val, 0);
    if (origin_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, origin_ptr);

    let path_len: usize = 0;
    const path_ptr = JS_ToCStringLen2(ctx, &path_len, path_val, 0);
    if (path_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, path_ptr);

    const origin_slice: []const u8 = unsafe { origin_ptr.?[0..origin_len] };
    const path_slice: []const u8 = unsafe { path_ptr.?[0..path_len] };

    const alloc = std.heap.page_allocator;
    let st = OpfsStorage.init(alloc, OPFS_NATIVE_BASE_DIR, origin_slice, 16 * 1024 * 1024) catch return jsNull();
    defer st.deinit();

    let dir = st.getRoot();
    defer dir.deinit();

    let rest = path_slice;
    while (true) {
        if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
            const seg = rest[0..slash];
            let next_dir = dir.getDirectoryHandle(seg, GetHandleOptions { create: false }) catch return jsNull();
            dir.deinit();
            dir = next_dir;
            rest = rest[slash + 1 ..];
        } else {
            break;
        }
    }

    let fh = dir.getFileHandle(rest, GetHandleOptions { create: false }) catch return jsNull();
    defer fh.deinit();

    let fd = fh.getFile(alloc) catch return jsNull();
    defer fd.deinit(alloc);
    return jsNewString(ctx, fd.bytes);
}

fn nwaIsSafeDbName(name: []const u8): bool {
    if (name.len == 0 || name.len > 64) return false;
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        const c = name[i];
        const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

@c fn nwaIdbEncodeKey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const k_val = unsafe { argv[0] };
    let k_len: usize = 0;
    const k_ptr = JS_ToCStringLen2(ctx, &k_len, k_val, 0);
    if (k_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, k_ptr);

    const k_slice: []const u8 = unsafe { k_ptr.?[0..k_len] };
    const alloc = std.heap.page_allocator;

    const key = IDBKey.stringRef(k_slice);
    const encoded = key.encodeOrdered(alloc) catch return jsNull();
    defer unsafe { alloc.free(encoded); }

    const hex_chars: []const u8 = "0123456789abcdef";
    let hex_buf = unsafe { alloc.alloc(u8, encoded.len * 2) } catch return jsNull();
    defer unsafe { alloc.free(hex_buf); }

    let i: usize = 0;
    while (i < encoded.len) : (i += 1) {
        const b = encoded[i];
        hex_buf[i * 2] = hex_chars[@as(usize, b >> 4)];
        hex_buf[i * 2 + 1] = hex_chars[@as(usize, b & 0x0f)];
    }
    return jsNewString(ctx, hex_buf);
}

@c fn nwaIdbPut(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsFalse();

    const db_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const val_val = unsafe { argv[2] };

    let db_len: usize = 0;
    const db_ptr = JS_ToCStringLen2(ctx, &db_len, db_val, 0);
    if (db_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, db_ptr);

    let key_len: usize = 0;
    const key_ptr = JS_ToCStringLen2(ctx, &key_len, key_val, 0);
    if (key_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, key_ptr);

    let val_len: usize = 0;
    const val_ptr = JS_ToCStringLen2(ctx, &val_len, val_val, 0);
    if (val_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, val_ptr);

    const db_name: []const u8 = unsafe { db_ptr.?[0..db_len] };
    const key_slice: []const u8 = unsafe { key_ptr.?[0..key_len] };
    const val_slice: []const u8 = unsafe { val_ptr.?[0..val_len] };

    if (!nwaIsSafeDbName(db_name)) return jsFalse();

    const prefix: []const u8 = "/tmp/capsurf_idb_native_";
    const suffix: []const u8 = ".sqlite";
    let path_buf: [128]u8 = [0; 128];
    const total_len = prefix.len + db_name.len + suffix.len;
    if (total_len > path_buf.len) return jsFalse();
    @memcpy(path_buf[0..prefix.len], prefix);
    @memcpy(path_buf[prefix.len .. prefix.len + db_name.len], db_name);
    @memcpy(path_buf[prefix.len + db_name.len .. total_len], suffix);
    const db_path = path_buf[0..total_len];

    const alloc = std.heap.page_allocator;
    let db = IDBDatabase.open(alloc, db_path, db_name, 1) catch return jsFalse();
    defer db.close();

    const has_kv = db.hasObjectStore("kv") catch return jsFalse();
    if (!has_kv) {
        * = db.createObjectStore("kv", ObjectStoreOptions { key_path: null, auto_increment: false }) catch return jsFalse();
    }

    let tx = db.transaction(IDBTransactionMode.ReadWrite) catch return jsFalse();
    let store = tx.objectStore("kv") catch {
        tx.abort() catch {};
        return jsFalse();
    };
    let out_k = store.put(alloc, IDBKey.stringRef(key_slice), val_slice) catch {
        tx.abort() catch {};
        return jsFalse();
    };
    out_k.deinit(alloc);
    tx.commit() catch return jsFalse();
    return jsTrue();
}

@c fn nwaIdbGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();

    const db_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };

    let db_len: usize = 0;
    const db_ptr = JS_ToCStringLen2(ctx, &db_len, db_val, 0);
    if (db_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, db_ptr);

    let key_len: usize = 0;
    const key_ptr = JS_ToCStringLen2(ctx, &key_len, key_val, 0);
    if (key_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, key_ptr);

    const db_name: []const u8 = unsafe { db_ptr.?[0..db_len] };
    const key_slice: []const u8 = unsafe { key_ptr.?[0..key_len] };

    if (!nwaIsSafeDbName(db_name)) return jsNull();

    const prefix: []const u8 = "/tmp/capsurf_idb_native_";
    const suffix: []const u8 = ".sqlite";
    let path_buf: [128]u8 = [0; 128];
    const total_len = prefix.len + db_name.len + suffix.len;
    if (total_len > path_buf.len) return jsNull();
    @memcpy(path_buf[0..prefix.len], prefix);
    @memcpy(path_buf[prefix.len .. prefix.len + db_name.len], db_name);
    @memcpy(path_buf[prefix.len + db_name.len .. total_len], suffix);
    const db_path = path_buf[0..total_len];

    const alloc = std.heap.page_allocator;
    let db = IDBDatabase.open(alloc, db_path, db_name, 1) catch return jsNull();
    defer db.close();

    const has_kv = db.hasObjectStore("kv") catch return jsNull();
    if (!has_kv) return jsNull();

    let tx = db.transaction(IDBTransactionMode.ReadOnly) catch return jsNull();
    let store = tx.objectStore("kv") catch return jsNull();
    const opt_bytes = store.get(alloc, IDBKey.stringRef(key_slice)) catch return jsNull();
    tx.commit() catch {};
    if (bytes := opt_bytes) {
        defer unsafe { alloc.free(bytes); }
        return jsNewString(ctx, bytes);
    }
    return jsNull();
}

@c fn nwaStreamRoundtrip(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const s_val = unsafe { argv[0] };
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(ctx, &s_len, s_val, 0);
    if (s_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, s_ptr);

    const s_slice: []const u8 = unsafe { s_ptr.?[0..s_len] };
    const alloc = std.heap.page_allocator;

    let rs = ReadableStream.initDefault(alloc);
    defer rs.deinit();
    rs.enqueue(s_slice) catch return jsNull();
    rs.close() catch return jsNull();

    let ts = TransformStream.initIdentity(alloc);
    defer ts.deinit();
    * = pipeThrough(*rs, *ts, PipeOptions.default()) catch return jsNull();

    let ws = WritableStream.initDefault(alloc);
    defer ws.deinit();
    * = pipeTo(*ts.readable, *ws, PipeOptions.default()) catch return jsNull();

    return jsNewString(ctx, ws.collected());
}

@c fn nwaShaDigestB64(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let algo_len: usize = 0;
    const algo_ptr = JS_ToCStringLen2(ctx, &algo_len, unsafe { argv[0] }, 0);
    if (algo_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, algo_ptr);
    const algo = unsafe { algo_ptr.?[0..algo_len] };

    let b64_len: usize = 0;
    const b64_ptr = JS_ToCStringLen2(ctx, &b64_len, unsafe { argv[1] }, 0);
    if (b64_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, b64_ptr);
    const b64 = unsafe { b64_ptr.?[0..b64_len] };

    const alloc = std.heap.c_allocator;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return jsNull();
    const raw = unsafe { alloc.alloc(u8, dec_len) } catch return jsNull();
    defer unsafe { alloc.free(raw); }
    std.base64.standard.Decoder.decode(raw, b64) catch return jsNull();

    let out_buf: [128]u8 = [0; 128];
    if (std.ascii.eqlIgnoreCase(algo, "SHA-256")) {
        let h: [32]u8 = [0; 32];
        std.crypto.hash.sha2.Sha256.hash(raw, &h, .{});
        const enc = std.base64.standard.Encoder.encode(&out_buf, &h);
        return jsNewString(ctx, enc);
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-384")) {
        let h: [48]u8 = [0; 48];
        std.crypto.hash.sha2.Sha384.hash(raw, &h, .{});
        const enc = std.base64.standard.Encoder.encode(&out_buf, &h);
        return jsNewString(ctx, enc);
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-512")) {
        let h: [64]u8 = [0; 64];
        std.crypto.hash.sha2.Sha512.hash(raw, &h, .{});
        const enc = std.base64.standard.Encoder.encode(&out_buf, &h);
        return jsNewString(ctx, enc);
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-1")) {
        let h: [20]u8 = [0; 20];
        std.crypto.hash.Sha1.hash(raw, &h, .{});
        const enc = std.base64.standard.Encoder.encode(&out_buf, &h);
        return jsNewString(ctx, enc);
    }
    return jsNull();
}

@c fn nwaCryptoFillRandom(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const target = unsafe { argv[0] };
    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const view_ab = JS_GetTypedArrayBuffer(ctx, target, &offset, &byte_len, &bpe);
    if (jsIsException(view_ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsFalse();
    }
    defer JS_FreeValue(ctx, view_ab);
    if (byte_len == 0) return jsTrue();
    let full_len: usize = 0;
    if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
        if (offset + byte_len <= full_len) {
            const dst = unsafe { full_ptr[offset .. offset + byte_len] };
            fillRandom(dst);
            return jsTrue();
        }
    }
    return jsFalse();
}

@c fn nwaCryptoRandomUuid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    let buf: [36]u8 = [0; 36];
    randomUUIDInto(&buf);
    return jsNewString(ctx, buf[0..36]);
}

@c fn nwaSubtleDigestBuf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let algo_len: usize = 0;
    const algo_ptr = JS_ToCStringLen2(ctx, &algo_len, unsafe { argv[0] }, 0);
    if (algo_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, algo_ptr);
    const algo = unsafe { algo_ptr.?[0..algo_len] };

    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(raw); }

    if (std.ascii.eqlIgnoreCase(algo, "SHA-256")) {
        let h: [32]u8 = [0; 32];
        std.crypto.hash.sha2.Sha256.hash(raw, &h, .{});
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 32) };
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-384")) {
        let h: [48]u8 = [0; 48];
        std.crypto.hash.sha2.Sha384.hash(raw, &h, .{});
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 48) };
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-512")) {
        let h: [64]u8 = [0; 64];
        std.crypto.hash.sha2.Sha512.hash(raw, &h, .{});
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 64) };
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-1")) {
        let h: [20]u8 = [0; 20];
        std.crypto.hash.Sha1.hash(raw, &h, .{});
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 20) };
    }
    return jsNull();
}

@c fn nwaSubtleHmacSign(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    let algo_len: usize = 0;
    const algo_ptr = JS_ToCStringLen2(ctx, &algo_len, unsafe { argv[0] }, 0);
    if (algo_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, algo_ptr);
    const algo = unsafe { algo_ptr.?[0..algo_len] };

    const alloc = std.heap.c_allocator;
    const key_bytes = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(key_bytes); }
    const data_bytes = webidlExtractBytes(ctx, unsafe { argv[2] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(data_bytes); }

    if (std.ascii.eqlIgnoreCase(algo, "SHA-256")) {
        let h: [32]u8 = [0; 32];
        hmacSha256Raw(&h, key_bytes, data_bytes);
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 32) };
    } else if (std.ascii.eqlIgnoreCase(algo, "SHA-512")) {
        let h: [64]u8 = [0; 64];
        hmacSha512Raw(&h, key_bytes, data_bytes);
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 64) };
    }
    return jsNull();
}

@c fn nwaSubtlePbkdf2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();
    const alloc = std.heap.c_allocator;
    const pass_bytes = webidlExtractBytes(ctx, unsafe { argv[0] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(pass_bytes); }
    const salt_bytes = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(salt_bytes); }

    let iters: i32 = 1;
    let byte_len: i32 = 32;
    * = JS_ToInt32(ctx, &iters, unsafe { argv[2] });
    * = JS_ToInt32(ctx, &byte_len, unsafe { argv[3] });
    if (iters <= 0 || byte_len <= 0) {
        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(pass_bytes.ptr), 0) };
    }
    const derived = pbkdf2Raw(pass_bytes, salt_bytes, @intCast(iters), @intCast(byte_len));
    defer unsafe { std.heap.page_allocator.free(derived); }
    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(derived.ptr), derived.len) };
}

@c fn nwaUtf8Encode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        let empty: [0]u8 = [];
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&empty), 0) };
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    return JS_NewUint8ArrayCopy(ctx, ptr.?, len);
}

@c fn nwaUtf8Decode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, "");
    defer unsafe { alloc.free(raw); }
    return jsNewString(ctx, raw);
}

@c fn nwaBase64Encode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, "");
    defer unsafe { alloc.free(raw); }
    const enc_len = std.base64.standard.Encoder.calcSize(raw.len);
    const out = unsafe { alloc.alloc(u8, enc_len) } catch return jsNewString(ctx, "");
    defer unsafe { alloc.free(out); }
    const enc = std.base64.standard.Encoder.encode(out, raw);
    return jsNewString(ctx, enc);
}

@c fn nwaTextDecodeFast(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();
    let enc_len: usize = 0;
    const enc_ptr = JS_ToCStringLen2(ctx, &enc_len, unsafe { argv[0] }, 0);
    if (enc_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, enc_ptr);
    const enc_name = unsafe { enc_ptr.?[0..enc_len] };

    if (!std.ascii.eqlIgnoreCase(enc_name, "windows-1252") && !std.ascii.eqlIgnoreCase(enc_name, "iso-8859-1")) {
        return jsNull();
    }

    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return jsNull());
    defer unsafe { alloc.free(raw); }

    let out_buf = unsafe { alloc.alloc(u8, raw.len * 3 + 4) } catch return jsNull();
    defer unsafe { alloc.free(out_buf); }
    let pos: usize = 0;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const b = raw[i];
        if (b < 0x80) {
            out_buf[pos] = b;
            pos += 1;
        } else {
            out_buf[pos] = 0xC0 | (b >> 6);
            out_buf[pos + 1] = 0x80 | (b & 0x3F);
            pos += 2;
        }
    }
    return jsNewString(ctx, out_buf[0..pos]);
}

@c fn nwaUtf8EncodeInto(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const obj = JS_NewObject(ctx);
    if (argc < 2) {
        * = JS_SetPropertyStr(ctx, obj, "read", jsInt(0));
        * = JS_SetPropertyStr(ctx, obj, "written", jsInt(0));
        return obj;
    }
    let dst_len: usize = 0;
    const dst_ptr = JS_GetUint8Array(ctx, &dst_len, unsafe { argv[1] });
    if (dst_ptr == null) {
        * = JS_SetPropertyStr(ctx, obj, "read", jsInt(0));
        * = JS_SetPropertyStr(ctx, obj, "written", jsInt(0));
        return obj;
    }
    const dst = unsafe { dst_ptr.?[0..dst_len] };
    let src_len: usize = 0;
    const src_ptr = JS_ToCStringLen2(ctx, &src_len, unsafe { argv[0] }, 0);
    if (src_ptr == null) {
        * = JS_SetPropertyStr(ctx, obj, "read", jsInt(0));
        * = JS_SetPropertyStr(ctx, obj, "written", jsInt(0));
        return obj;
    }
    defer JS_FreeCString(ctx, src_ptr);
    const src = unsafe { src_ptr.?[0..src_len] };

    let i: usize = 0;
    let written: usize = 0;
    let read: usize = 0;
    while (i < src.len) {
        const b = src[i];
        let seq_len: usize = 1;
        let utf16_units: usize = 1;
        if (b < 0x80) {
            seq_len = 1;
        } else if (b < 0xE0) {
            seq_len = 2;
        } else if (b < 0xF0) {
            seq_len = 3;
        } else {
            seq_len = 4;
            utf16_units = 2;
        }
        if (i + seq_len > src.len) seq_len = src.len - i;
        if (written + seq_len > dst.len) break;
        @memcpy(dst[written .. written + seq_len], src[i .. i + seq_len]);
        i += seq_len;
        written += seq_len;
        read += utf16_units;
    }
    * = JS_SetPropertyStr(ctx, obj, "read", jsInt(@as(i32, @intCast(read))));
    * = JS_SetPropertyStr(ctx, obj, "written", jsInt(@as(i32, @intCast(written))));
    return obj;
}

@c fn nwaNetIsValidHeaderName(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, ptr);
    return jsBool(isValidHeaderName(unsafe { ptr.?[0..len] }));
}

@c fn nwaNetIsValidHeaderValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, ptr);
    return jsBool(isValidHeaderValue(unsafe { ptr.?[0..len] }));
}

@c fn nwaNetIsForbiddenReqHeader(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let n_len: usize = 0;
    const n_ptr = JS_ToCStringLen2(ctx, &n_len, unsafe { argv[0] }, 0);
    if (n_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, n_ptr);
    const name = unsafe { n_ptr.?[0..n_len] };
    if (std.ascii.startsWithIgnoreCase(name, "x-kitesurf-")) return jsTrue();
    let val: []const u8 = "";
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        let v_len: usize = 0;
        const v_ptr = JS_ToCStringLen2(ctx, &v_len, unsafe { argv[1] }, 0);
        if (v_ptr != null) {
            defer JS_FreeCString(ctx, v_ptr);
            val = unsafe { v_ptr.?[0..v_len] };
            return jsBool(isForbiddenRequestHeader(name, val));
        }
    }
    return jsBool(isForbiddenRequestHeader(name, val));
}

@c fn nwaNetIsCorsSafelistHeader(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    let n_len: usize = 0;
    const n_ptr = JS_ToCStringLen2(ctx, &n_len, unsafe { argv[0] }, 0);
    if (n_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, n_ptr);
    let v_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &v_len, unsafe { argv[1] }, 0);
    if (v_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, v_ptr);
    return jsBool(isSafelistRequestHeader(unsafe { n_ptr.?[0..n_len] }, unsafe { v_ptr.?[0..v_len] }));
}

@c fn nwaNetIsForbiddenMethod(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, ptr);
    return jsBool(isForbiddenMethod(unsafe { ptr.?[0..len] }));
}

@c fn nwaNetDetermineReferrer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "");
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(ctx, &s_len, unsafe { argv[0] }, 0);
    if (s_ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, s_ptr);
    let d_len: usize = 0;
    const d_ptr = JS_ToCStringLen2(ctx, &d_len, unsafe { argv[1] }, 0);
    if (d_ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, d_ptr);
    let p_len: usize = 0;
    const p_ptr = JS_ToCStringLen2(ctx, &p_len, unsafe { argv[2] }, 0);
    if (p_ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, p_ptr);
    const pol = parseReferrerPolicy(unsafe { p_ptr.?[0..p_len] });
    return jsNewString(ctx, determineReferrer(unsafe { s_ptr.?[0..s_len] }, unsafe { d_ptr.?[0..d_len] }, pol));
}

@c fn nwaNetIsTrustworthy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, ptr);
    return jsBool(isPotentiallyTrustworthy(unsafe { ptr.?[0..len] }));
}

@c fn nwaNetPrivateNetworkRefusal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    let t_len: usize = 0;
    const t_ptr = JS_ToCStringLen2(ctx, &t_len, unsafe { argv[0] }, 0);
    if (t_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, t_ptr);
    let i_len: usize = 0;
    const i_ptr = JS_ToCStringLen2(ctx, &i_len, unsafe { argv[1] }, 0);
    if (i_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, i_ptr);
    return jsBool(privateNetworkRefusal(unsafe { t_ptr.?[0..t_len] }, unsafe { i_ptr.?[0..i_len] }));
}

/// Mount native WebAPI bridges (`URLPattern`, `parseDataUrl`, `isSameSite`, `registrableDomain`,
/// `structured-clone`, `opfs`, `indexeddb`, `web-streams`) onto the QuickJS global object.
pub fn mountNativeWebApis(ctx: *JsContext)! {
    const raw = ctx.raw_ctx;
    const global = JS_GetGlobalObject(raw);
    defer JS_FreeValue(raw, global);

    defineMethod(raw, global, "__capsurf_urlpattern_test", nwaUrlPatternTest, 2);
    defineMethod(raw, global, "__capsurf_parse_data_url", nwaParseDataUrl, 1);
    defineMethod(raw, global, "__capsurf_is_same_site", nwaIsSameSite, 2);
    defineMethod(raw, global, "__capsurf_registrable_domain", nwaRegistrableDomain, 1);
    defineMethod(raw, global, "__capsurf_structured_clone_str", nwaStructuredCloneStr, 1);
    defineMethod(raw, global, "__capsurf_opfs_write", nwaOpfsWrite, 3);
    defineMethod(raw, global, "__capsurf_opfs_read", nwaOpfsRead, 2);
    defineMethod(raw, global, "__capsurf_idb_encode_key", nwaIdbEncodeKey, 1);
    defineMethod(raw, global, "__capsurf_idb_put", nwaIdbPut, 3);
    defineMethod(raw, global, "__capsurf_idb_get", nwaIdbGet, 2);
    defineMethod(raw, global, "__capsurf_stream_roundtrip", nwaStreamRoundtrip, 1);
    defineMethod(raw, global, "__capsurf_sha_digest_b64", nwaShaDigestB64, 2);
    defineMethod(raw, global, "__capsurf_crypto_fill_random", nwaCryptoFillRandom, 1);
    defineMethod(raw, global, "__capsurf_crypto_random_uuid", nwaCryptoRandomUuid, 0);
    defineMethod(raw, global, "__capsurf_subtle_digest_buf", nwaSubtleDigestBuf, 2);
    defineMethod(raw, global, "__capsurf_subtle_hmac_sign", nwaSubtleHmacSign, 3);
    defineMethod(raw, global, "__capsurf_subtle_pbkdf2", nwaSubtlePbkdf2, 4);
    defineMethod(raw, global, "__capsurf_utf8_encode", nwaUtf8Encode, 1);
    defineMethod(raw, global, "__capsurf_utf8_decode", nwaUtf8Decode, 1);
    defineMethod(raw, global, "__capsurf_base64_encode", nwaBase64Encode, 1);
    defineMethod(raw, global, "__capsurf_text_decode_fast", nwaTextDecodeFast, 4);
    defineMethod(raw, global, "__capsurf_utf8_encode_into", nwaUtf8EncodeInto, 2);
    defineMethod(raw, global, "__capsurf_net_is_valid_header_name", nwaNetIsValidHeaderName, 1);
    defineMethod(raw, global, "__capsurf_net_is_valid_header_value", nwaNetIsValidHeaderValue, 1);
    defineMethod(raw, global, "__capsurf_net_is_forbidden_req_header", nwaNetIsForbiddenReqHeader, 2);
    defineMethod(raw, global, "__capsurf_net_is_cors_safelist_header", nwaNetIsCorsSafelistHeader, 2);
    defineMethod(raw, global, "__capsurf_net_is_forbidden_method", nwaNetIsForbiddenMethod, 1);
    defineMethod(raw, global, "__capsurf_net_determine_referrer", nwaNetDetermineReferrer, 3);
    defineMethod(raw, global, "__capsurf_net_is_trustworthy", nwaNetIsTrustworthy, 1);
    defineMethod(raw, global, "__capsurf_net_private_network_refusal", nwaNetPrivateNetworkRefusal, 2);

    registerUrlPatternClass(raw, global);
}
