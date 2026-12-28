// src/js/impl/attr_map_impl.cp
// Native CP implementation for Attr and NamedNodeMap

import { OwnedBytes, ManagedVec } from "cap:col";
import { webidlBindReceiverRealmProto } from "./realm_proto_impl.cp";
import { ttRequireAttrValueNS, ttRequireAttrValueNSForElem, ttSetBypassNextAttrCheck } from "./trusted_types_impl.cp";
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
    JS_TAG_STRING,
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
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewAtom,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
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
    js_malloc,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    jsInt,
    jsBool,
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

pub let g_attr_class_id: u32 = 0;
pub let g_nnm_class_id: u32 = 0;

struct AttrData {
    name: []u8;
    value: []u8;
    namespace_uri: ([]u8)?;
    local_name: ([]u8)?;
    prefix: ([]u8)?;
    owner_element: JSValue;
    owner_document: JSValue;
    has_owner_document: bool;
}

struct NnmEntry {
    key: []u8;
    attr: JSValue;
}

struct NamedNodeMapData {
    owner: JSValue;
    entries: ManagedVec<NnmEntry>;
}

fn dupSliceAlloc(s: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    // Owned string slice stored inside QuickJS opaque AttrData/NnmEntry and freed by GC finalizer.
    const out = unsafe { alloc.alloc(u8, s.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn freeSliceAlloc(s: []u8) {
    if (s.len > 0) {
        // Frees owned string slice owned by QuickJS opaque object.
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn freeOptSliceAlloc(opt: ([]u8)?) {
    if (s := opt) {
        freeSliceAlloc(s);
    }
}

fn asConstOpt(opt: ([]u8)?): ([]const u8)? {
    if (s := opt) {
        return s;
    }
    return null;
}

fn toAsciiLowerAlloc(s: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    // Owned lowercase slice stored inside QuickJS opaque objects or freed by caller.
    let out = unsafe { alloc.alloc(u8, s.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}

fn jsValToSliceAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    return dupSliceAlloc(unsafe { cstr.?[0..len] });
}

fn jsValToOptSliceAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    if (jsIsUndefined(val) || jsIsNull(val)) return null;
    return jsValToSliceAlloc(ctx, val);
}

fn jsValSame(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn newAtomFromSlice(ctx: *JSContext, s: []const u8): u32 {
    if (s.len < 256) {
        let buf: [256]u8 = [0; 256];
        @memcpy(buf[0..s.len], s);
        buf[s.len] = 0;
        return unsafe { JS_NewAtom(ctx, @ptrCast(&buf)) };
    }
    let buf_owned = OwnedBytes.init(std.heap.c_allocator);
    buf_owned.reserve(s.len + 1) catch return 0;
    let buf = buf_owned.buf[0 .. s.len + 1];
    @memcpy(buf[0..s.len], s);
    buf[s.len] = 0;
    return unsafe { JS_NewAtom(ctx, @ptrCast(buf.ptr)) };
}

fn hasAsciiUpper(s: []const u8): bool {
    for (c of s) {
        if (c >= 'A' && c <= 'Z') return true;
    }
    return false;
}

fn isHtmlElementInHtmlDoc(ctx: *JSContext, owner: JSValue): bool {
    if (jsIsNull(owner) || jsIsUndefined(owner)) return false;
    const od = unsafe { JS_GetPropertyStr(ctx, owner, "ownerDocument") };
    if (od.tag == JS_TAG_OBJECT) {
        const ct = unsafe { JS_GetPropertyStr(ctx, od, "contentType") };
        if (!jsIsNull(ct) && !jsIsUndefined(ct)) {
            let ct_len: usize = 0;
            const ct_cstr = JS_ToCStringLen2(ctx, &ct_len, ct, 0);
            if (ct_cstr != null) {
                const ct_s = unsafe { ct_cstr.?[0..ct_len] };
                const is_html_doc = std.mem.eql(u8, ct_s, "text/html");
                JS_FreeCString(ctx, ct_cstr);
                if (!is_html_doc) {
                    JS_FreeValue(ctx, ct);
                    JS_FreeValue(ctx, od);
                    return false;
                }
            }
        }
        JS_FreeValue(ctx, ct);
    }
    JS_FreeValue(ctx, od);

    const ns_val = unsafe { JS_GetPropertyStr(ctx, owner, "namespaceURI") };
    defer JS_FreeValue(ctx, ns_val);
    if (jsIsNull(ns_val) || jsIsUndefined(ns_val)) return false;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, ns_val, 0);
    if (cstr == null) return false;
    defer JS_FreeCString(ctx, cstr);
    const ns = unsafe { cstr.?[0..len] };
    return std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
}

fn isHtmlNamespace(ctx: *JSContext, owner: JSValue): bool {
    if (jsIsNull(owner) || jsIsUndefined(owner)) return true;
    const ns_val = unsafe { JS_GetPropertyStr(ctx, owner, "namespaceURI") };
    defer JS_FreeValue(ctx, ns_val);
    if (jsIsNull(ns_val) || jsIsUndefined(ns_val)) return true;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, ns_val, 0);
    if (cstr == null) return true;
    defer JS_FreeCString(ctx, cstr);
    const ns = unsafe { cstr.?[0..len] };
    return std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
}

// ============================================================================
// Attr implementation
// ============================================================================

@c fn qjs_attr_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_attr_class_id)) {
        const data = unsafe { @as(*AttrData, @ptrCast(ptr)) };
        freeSliceAlloc(data.name);
        freeSliceAlloc(data.value);
        freeOptSliceAlloc(data.namespace_uri);
        freeOptSliceAlloc(data.local_name);
        freeOptSliceAlloc(data.prefix);
        JS_FreeValueRT(rt, data.owner_element);
        JS_FreeValueRT(rt, data.owner_document);
        // QuickJS opaque object freed in GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_attr_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_attr_class_id)) {
        const data = unsafe { @as(*AttrData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.owner_element, mark_func);
        JS_MarkValue(rt, data.owner_document, mark_func);
    }
}

fn createAttrObject(
    ctx: *JSContext,
    name: []const u8,
    value: []const u8,
    owner_el: JSValue,
    ns: ([]const u8)?,
    loc: ([]const u8)?,
    pfx: ([]const u8)?,
): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_attr_finalizer.
    let data = unsafe { alloc.create(AttrData) } catch return jsException();

    let final_pfx: ([]u8)? = null;
    if (p := pfx) {
        final_pfx = dupSliceAlloc(p);
    }

    let final_loc: ([]u8)? = null;
    if (l := loc) {
        final_loc = dupSliceAlloc(l);
    } else {
        final_loc = dupSliceAlloc(name);
    }

    let final_ns: ([]u8)? = null;
    if (n := ns) {
        final_ns = dupSliceAlloc(n);
    }

    data.* = AttrData {
        name: dupSliceAlloc(name),
        value: dupSliceAlloc(value),
        namespace_uri: final_ns,
        local_name: final_loc,
        prefix: final_pfx,
        owner_element: if (!jsIsUndefined(owner_el) && !jsIsNull(owner_el)) JS_DupValue(ctx, owner_el) else jsNull(),
        owner_document: jsUndefined(),
        has_owner_document: false,
    };

    const obj = JS_NewObjectClass(ctx, g_attr_class_id);
    if (jsIsException(obj)) {
        freeSliceAlloc(data.name);
        freeSliceAlloc(data.value);
        freeOptSliceAlloc(data.namespace_uri);
        freeOptSliceAlloc(data.local_name);
        freeOptSliceAlloc(data.prefix);
        JS_FreeValue(ctx, data.owner_element);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_attr_create_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const name_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const name_s = jsValToSliceAlloc(ctx, name_val) orelse return jsException();
    defer freeSliceAlloc(name_s);

    let val_s: []u8 = undefined;
    if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) {
        val_s = jsValToSliceAlloc(ctx, unsafe { argv[1] }) orelse return jsException();
    } else {
        val_s = dupSliceAlloc("");
    }
    defer freeSliceAlloc(val_s);

    const owner_el = if (argc >= 3) unsafe { argv[2] } else jsNull();

    let ns_s: ([]u8)? = null;
    if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] }) && !jsIsNull(unsafe { argv[3] })) {
        ns_s = jsValToSliceAlloc(ctx, unsafe { argv[3] });
    }
    defer freeOptSliceAlloc(ns_s);

    let loc_s: ([]u8)? = null;
    let has_loc = false;
    if (argc >= 5 && !jsIsUndefined(unsafe { argv[4] })) {
        has_loc = true;
        if (!jsIsNull(unsafe { argv[4] })) {
            loc_s = jsValToSliceAlloc(ctx, unsafe { argv[4] });
        }
    }
    defer freeOptSliceAlloc(loc_s);

    let pfx_s: ([]u8)? = null;
    let has_pfx = false;
    if (argc >= 6 && !jsIsUndefined(unsafe { argv[5] })) {
        has_pfx = true;
        if (!jsIsNull(unsafe { argv[5] })) {
            pfx_s = jsValToSliceAlloc(ctx, unsafe { argv[5] });
        }
    }
    defer freeOptSliceAlloc(pfx_s);

    const colon = std.mem.indexOfScalar(u8, name_s, ':');
    let eff_loc: ([]const u8)? = null;
    if (has_loc) {
        eff_loc = asConstOpt(loc_s);
    } else if (c := colon) {
        eff_loc = name_s[c + 1 ..];
    } else {
        eff_loc = name_s;
    }

    let eff_pfx: ([]const u8)? = null;
    if (has_pfx) {
        eff_pfx = asConstOpt(pfx_s);
    } else if (c := colon) {
        eff_pfx = name_s[0..c];
    }

    const eff_ns: ([]const u8)? = asConstOpt(ns_s);
    return createAttrObject(ctx, name_s, val_s, owner_el, eff_ns, eff_loc, eff_pfx);
}

@c fn qjs_attr_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_attr_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.name);
}

@c fn qjs_attr_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.value);
}

@c fn qjs_attr_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*AttrData, @ptrCast(ptr.?)) };

    let next: []u8 = undefined;
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) {
        next = dupSliceAlloc("");
    } else {
        next = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    }
    freeSliceAlloc(data.value);
    data.value = next;

    if (!jsIsNull(data.owner_element) && !jsIsUndefined(data.owner_element)) {
        const has_ns = if (ns := data.namespace_uri) ns.len > 0 else false;
        if (has_ns) {
            const set_ns_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_element, "setAttributeNS") };
            defer JS_FreeValue(ctx, set_ns_fn);
            if (JS_IsFunction(ctx, set_ns_fn)) {
                const ns_s = data.namespace_uri orelse "";
                let args: [3]JSValue = [jsNewString(ctx, ns_s), jsNewString(ctx, data.name), jsNewString(ctx, data.value)];
                const res = JS_Call(ctx, set_ns_fn, data.owner_element, 3, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
                JS_FreeValue(ctx, args[2]);
                if (jsIsException(res)) return res;
                JS_FreeValue(ctx, res);
            }
        } else {
            const set_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_element, "setAttribute") };
            defer JS_FreeValue(ctx, set_fn);
            if (JS_IsFunction(ctx, set_fn)) {
                let args: [2]JSValue = [jsNewString(ctx, data.name), jsNewString(ctx, data.value)];
                const res = JS_Call(ctx, set_fn, data.owner_element, 2, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
                if (jsIsException(res)) return res;
                JS_FreeValue(ctx, res);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_attr_get_owner_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.owner_element);
}

@c fn qjs_attr_set_owner_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*AttrData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.owner_element);
    if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) {
        data.owner_element = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.owner_element = jsNull();
    }
    return jsUndefined();
}

@c fn qjs_attr_get_owner_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };

    if (!jsIsNull(data.owner_element) && !jsIsUndefined(data.owner_element)) {
        const od = unsafe { JS_GetPropertyStr(ctx, data.owner_element, "ownerDocument") };
        if (jsIsException(od)) return od;
        if (!jsIsNull(od) && !jsIsUndefined(od)) {
            return od;
        }
        JS_FreeValue(ctx, od);
    }
    if (data.has_owner_document) {
        return JS_DupValue(ctx, data.owner_document);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (jsIsException(doc)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsNull();
    }
    if (jsIsUndefined(doc)) {
        JS_FreeValue(ctx, doc);
        return jsNull();
    }
    return doc;
}

@c fn qjs_attr_set_owner_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*AttrData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.owner_document);
    if (argc >= 1) {
        data.owner_document = JS_DupValue(ctx, unsafe { argv[0] });
        data.has_owner_document = !jsIsUndefined(unsafe { argv[0] });
    } else {
        data.owner_document = jsUndefined();
        data.has_owner_document = false;
    }
    return jsUndefined();
}

@c fn qjs_attr_lookup_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'lookupNamespaceURI' on 'Node': 1 argument required, but only 0 present.");
    const oe = qjs_attr_get_owner_element(ctx, this_val, 0, argv);
    if (jsIsException(oe)) return oe;
    defer JS_FreeValue(ctx, oe);
    if (jsIsNull(oe) || jsIsUndefined(oe)) return jsNull();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, oe, "lookupNamespaceURI") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsNull();
    const arg0 = unsafe { argv[0] };
    let args: [1]JSValue = [arg0];
    return unsafe { JS_Call(ctx, fn_v, oe, 1, @ptrCast(&args[0])) };
}

@c fn qjs_attr_lookup_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'lookupPrefix' on 'Node': 1 argument required, but only 0 present.");
    const oe = qjs_attr_get_owner_element(ctx, this_val, 0, argv);
    if (jsIsException(oe)) return oe;
    defer JS_FreeValue(ctx, oe);
    if (jsIsNull(oe) || jsIsUndefined(oe)) return jsNull();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, oe, "lookupPrefix") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsNull();
    const arg0 = unsafe { argv[0] };
    let args: [1]JSValue = [arg0];
    return unsafe { JS_Call(ctx, fn_v, oe, 1, @ptrCast(&args[0])) };
}

@c fn qjs_attr_is_default_namespace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'isDefaultNamespace' on 'Node': 1 argument required, but only 0 present.");
    const oe = qjs_attr_get_owner_element(ctx, this_val, 0, argv);
    if (jsIsException(oe)) return oe;
    defer JS_FreeValue(ctx, oe);
    const arg0 = unsafe { argv[0] };
    if (!jsIsNull(oe) && !jsIsUndefined(oe)) {
        const fn_v = unsafe { JS_GetPropertyStr(ctx, oe, "isDefaultNamespace") };
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            let args: [1]JSValue = [arg0];
            return unsafe { JS_Call(ctx, fn_v, oe, 1, @ptrCast(&args[0])) };
        }
    }
    if (jsIsNull(arg0) || jsIsUndefined(arg0)) return jsBool(true);
    let len: usize = 0;
    const cs = unsafe { JS_ToCStringLen2(ctx, &len, arg0, 0) };
    if (cs == null) return jsException();
    defer JS_FreeCString(ctx, cs.?);
    return jsBool(len == 0);
}

@c fn qjs_attr_get_base_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const od = qjs_attr_get_owner_document(ctx, this_val, 0, argv);
    if (jsIsException(od)) return od;
    if (!jsIsNull(od) && !jsIsUndefined(od)) {
        const bu = unsafe { JS_GetPropertyStr(ctx, od, "baseURI") };
        JS_FreeValue(ctx, od);
        if (jsIsException(bu)) return bu;
        if (!jsIsUndefined(bu) && !jsIsNull(bu)) return bu;
        JS_FreeValue(ctx, bu);
    } else {
        JS_FreeValue(ctx, od);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (jsIsException(doc)) return doc;
    if (!jsIsNull(doc) && !jsIsUndefined(doc)) {
        const bu = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        JS_FreeValue(ctx, doc);
        if (jsIsException(bu)) return bu;
        if (!jsIsUndefined(bu) && !jsIsNull(bu)) return bu;
        JS_FreeValue(ctx, bu);
    } else {
        JS_FreeValue(ctx, doc);
    }
    return jsNewString(ctx, "about:blank");
}

@c fn qjs_attr_get_local_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    if (loc := data.local_name) {
        return jsNewString(ctx, loc);
    }
    if (colon := std.mem.indexOfScalar(u8, data.name, ':')) {
        return jsNewString(ctx, data.name[colon + 1 ..]);
    }
    const lower = toAsciiLowerAlloc(data.name);
    defer freeSliceAlloc(lower);
    return jsNewString(ctx, lower);
}

@c fn qjs_attr_get_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    if (pfx := data.prefix) {
        return jsNewString(ctx, pfx);
    }
    return jsNull();
}

@c fn qjs_attr_get_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };
    if (ns := data.namespace_uri) {
        return jsNewString(ctx, ns);
    }
    return jsNull();
}

@c fn qjs_attr_get_specified(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    return jsBool(true);
}

@c fn qjs_attr_is_same_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'isSameNode' on 'Node': 1 argument required, but only 0 present.");
    return jsBool(jsValSame(this_val, unsafe { argv[0] }));
}

@c fn qjs_attr_clone_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_attr_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const AttrData, @ptrCast(ptr.?)) };

    const ns: ([]const u8)? = asConstOpt(data.namespace_uri);
    const loc: ([]const u8)? = asConstOpt(data.local_name);
    const pfx: ([]const u8)? = asConstOpt(data.prefix);
    const clone = createAttrObject(ctx, data.name, data.value, jsNull(), ns, loc, pfx);
    if (jsIsException(clone)) return clone;

    const od = qjs_attr_get_owner_document(ctx, this_val, 0, unsafe { @ptrCast(&this_val) });
    if (!jsIsException(od)) {
        if (c_ptr := JS_GetOpaque(clone, g_attr_class_id)) {
            let c_data = unsafe { @as(*AttrData, @ptrCast(c_ptr)) };
            JS_FreeValue(ctx, c_data.owner_document);
            c_data.owner_document = od;
            c_data.has_owner_document = true;
        } else {
            JS_FreeValue(ctx, od);
        }
    }
    return clone;
}

// ============================================================================
// NamedNodeMap implementation
// ============================================================================

@c fn qjs_nnm_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_nnm_class_id)) {
        let data = unsafe { @as(*NamedNodeMapData, @ptrCast(ptr)) };
        for (entry of data.entries.items) {
            freeSliceAlloc(entry.key);
            JS_FreeValueRT(rt, entry.attr);
        }
        data.entries.deinit();
        JS_FreeValueRT(rt, data.owner);
        // QuickJS opaque object freed in GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_nnm_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_nnm_class_id)) {
        const data = unsafe { @as(*NamedNodeMapData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.owner, mark_func);
        for (entry of data.entries.items) {
            JS_MarkValue(rt, entry.attr, mark_func);
        }
    }
}

fn nnmGetCurrentAttrList(ctx: *JSContext, owner: JSValue): JSValue {
    const attr_list = unsafe { JS_GetPropertyStr(ctx, owner, "_attrList") };
    if (!jsIsException(attr_list) && !jsIsUndefined(attr_list) && !jsIsNull(attr_list)) {
        return attr_list;
    }
    JS_FreeValue(ctx, attr_list);

    const attrs_map = unsafe { JS_GetPropertyStr(ctx, owner, "_attrs") };
    if (jsIsException(attrs_map) || jsIsUndefined(attrs_map) || jsIsNull(attrs_map)) {
        JS_FreeValue(ctx, attrs_map);
        return JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, attrs_map);

    const values_fn = unsafe { JS_GetPropertyStr(ctx, attrs_map, "values") };
    defer JS_FreeValue(ctx, values_fn);
    if (!JS_IsFunction(ctx, values_fn)) return JS_NewArray(ctx);

    let dummy: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, values_fn, attrs_map, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(iter)) return iter;
    defer JS_FreeValue(ctx, iter);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);
    if (!JS_IsFunction(ctx, from_fn)) return JS_NewArray(ctx);

    let args: [1]JSValue = [iter];
    return JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&args[0]) });
}

fn nnmSync(ctx: *JSContext, data: *NamedNodeMapData) {
    if (jsIsNull(data.owner) || jsIsUndefined(data.owner)) return;

    const sync_fn = unsafe { JS_GetPropertyStr(ctx, data.owner, "_syncAttrs") };
    if (!jsIsException(sync_fn) && JS_IsFunction(ctx, sync_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const sr = JS_Call(ctx, sync_fn, data.owner, 0, unsafe { @ptrCast(&dummy[0]) });
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, sync_fn);

    const current_attrs = nnmGetCurrentAttrList(ctx, data.owner);
    if (jsIsException(current_attrs)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return;
    }
    defer JS_FreeValue(ctx, current_attrs);

    const len_val = unsafe { JS_GetPropertyStr(ctx, current_attrs, "length") };
    let arr_len_i: i32 = 0;
    * = JS_ToInt32(ctx, &arr_len_i, len_val);
    JS_FreeValue(ctx, len_val);
    const arr_len: usize = if (arr_len_i > 0) @as(usize, @intCast(arr_len_i)) else 0;

    const alloc = std.heap.c_allocator;
    const prev_len = data.entries.items.len;
    let reused_vec = ManagedVec<bool>.init(alloc);
    reused_vec.reserve(prev_len) catch return;
    reused_vec.len = prev_len;
    reused_vec.items = if (prev_len == 0) reused_vec.buf[0..0] else reused_vec.buf[0..prev_len];
    let reused = reused_vec.asMutSlice();
    @memset(reused, false);

    let prev_entries = move data.entries;
    data.entries = ManagedVec<NnmEntry>.init(alloc);

    const owner_doc = unsafe { JS_GetPropertyStr(ctx, data.owner, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);

    let i: usize = 0;
    while (i < arr_len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, current_attrs, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, item);
        if (jsIsUndefined(item) || jsIsNull(item)) continue;

        const name_v = unsafe { JS_GetPropertyStr(ctx, item, "name") };
        const raw_name = jsValToSliceAlloc(ctx, name_v) orelse {
            JS_FreeValue(ctx, name_v);
            continue;
        };
        JS_FreeValue(ctx, name_v);
        defer freeSliceAlloc(raw_name);

        const eff_name = dupSliceAlloc(raw_name);
        defer freeSliceAlloc(eff_name);

        const val_v = unsafe { JS_GetPropertyStr(ctx, item, "value") };
        let val_s: []u8 = undefined;
        if (jsIsNull(val_v) || jsIsUndefined(val_v)) {
            val_s = dupSliceAlloc("");
        } else {
            val_s = jsValToSliceAlloc(ctx, val_v) orelse dupSliceAlloc("");
        }
        JS_FreeValue(ctx, val_v);
        defer freeSliceAlloc(val_s);

        const ns_v = unsafe { JS_GetPropertyStr(ctx, item, "namespaceURI") };
        const ns_s = jsValToOptSliceAlloc(ctx, ns_v);
        JS_FreeValue(ctx, ns_v);
        defer freeOptSliceAlloc(ns_s);

        const colon = std.mem.indexOfScalar(u8, eff_name, ':');

        const pfx_v = unsafe { JS_GetPropertyStr(ctx, item, "prefix") };
        let pfx_s: ([]u8)? = null;
        if (!jsIsUndefined(pfx_v)) {
            pfx_s = jsValToOptSliceAlloc(ctx, pfx_v);
        } else if (ns_s != null) {
            if (c := colon) {
                pfx_s = dupSliceAlloc(eff_name[0..c]);
            }
        }
        JS_FreeValue(ctx, pfx_v);
        defer freeOptSliceAlloc(pfx_s);

        const loc_v = unsafe { JS_GetPropertyStr(ctx, item, "localName") };
        let loc_s: ([]u8)? = null;
        if (!jsIsUndefined(loc_v) && !jsIsNull(loc_v)) {
            const raw_loc = jsValToSliceAlloc(ctx, loc_v);
            if (rl := raw_loc) {
                loc_s = dupSliceAlloc(rl);
                freeSliceAlloc(rl);
            }
        } else if (ns_s != null) {
            if (c := colon) {
                loc_s = dupSliceAlloc(eff_name[c + 1 ..]);
            } else {
                loc_s = dupSliceAlloc(eff_name);
            }
        } else {
            loc_s = dupSliceAlloc(eff_name);
        }
        JS_FreeValue(ctx, loc_v);
        defer freeOptSliceAlloc(loc_s);

        let reused_attr: JSValue = jsUndefined();
        let k: usize = 0;
        while (k < prev_entries.items.len) : (k += 1) {
            if (!reused[k] && std.mem.eql(u8, prev_entries.items[k].key, eff_name)) {
                reused[k] = true;
                reused_attr = prev_entries.items[k].attr;
                break;
            }
        }

        if (!jsIsUndefined(reused_attr)) {
            if (aptr := JS_GetOpaque(reused_attr, g_attr_class_id)) {
                let adata = unsafe { @as(*AttrData, @ptrCast(aptr)) };
                freeSliceAlloc(adata.name);
                adata.name = dupSliceAlloc(eff_name);
                freeSliceAlloc(adata.value);
                adata.value = dupSliceAlloc(val_s);
                JS_FreeValue(ctx, adata.owner_element);
                adata.owner_element = JS_DupValue(ctx, data.owner);
                freeOptSliceAlloc(adata.namespace_uri);
                adata.namespace_uri = if (n := ns_s) dupSliceAlloc(n) else null;
                freeOptSliceAlloc(adata.local_name);
                adata.local_name = if (l := loc_s) dupSliceAlloc(l) else null;
                freeOptSliceAlloc(adata.prefix);
                adata.prefix = if (p := pfx_s) dupSliceAlloc(p) else null;
            }
            data.entries.push(NnmEntry {
                key: dupSliceAlloc(eff_name),
                attr: JS_DupValue(ctx, reused_attr),
            }) catch {};
        } else {
            const ns_opt: ([]const u8)? = asConstOpt(ns_s);
            const loc_opt: ([]const u8)? = asConstOpt(loc_s);
            const pfx_opt: ([]const u8)? = asConstOpt(pfx_s);
            const attr_obj = createAttrObject(ctx, eff_name, val_s, data.owner, ns_opt, loc_opt, pfx_opt);
            if (!jsIsException(attr_obj)) {
                if (aptr := JS_GetOpaque(attr_obj, g_attr_class_id)) {
                    let adata = unsafe { @as(*AttrData, @ptrCast(aptr)) };
                    JS_FreeValue(ctx, adata.owner_document);
                    adata.owner_document = if (!jsIsUndefined(owner_doc)) JS_DupValue(ctx, owner_doc) else jsNull();
                    adata.has_owner_document = true;
                }
                webidlBindReceiverRealmProto(ctx, attr_obj, data.owner, "Attr");
                data.entries.push(NnmEntry {
                    key: dupSliceAlloc(eff_name),
                    attr: attr_obj,
                }) catch {
                    JS_FreeValue(ctx, attr_obj);
                };
            }
        }
    }

    let j: usize = 0;
    while (j < prev_entries.items.len) : (j += 1) {
        if (!reused[j]) {
            if (aptr := JS_GetOpaque(prev_entries.items[j].attr, g_attr_class_id)) {
                let adata = unsafe { @as(*AttrData, @ptrCast(aptr)) };
                if (!jsIsUndefined(owner_doc) && !jsIsNull(owner_doc)) {
                    JS_FreeValue(ctx, adata.owner_document);
                    adata.owner_document = JS_DupValue(ctx, owner_doc);
                    adata.has_owner_document = true;
                }
                JS_FreeValue(ctx, adata.owner_element);
                adata.owner_element = jsNull();
            }
        }
        freeSliceAlloc(prev_entries.items[j].key);
        JS_FreeValue(ctx, prev_entries.items[j].attr);
    }
    prev_entries.deinit();
}

fn isNnmProtoProp(s: []const u8): bool {
    return std.mem.eql(u8, s, "length")
        || std.mem.eql(u8, s, "item")
        || std.mem.eql(u8, s, "getNamedItem")
        || std.mem.eql(u8, s, "setNamedItem")
        || std.mem.eql(u8, s, "removeNamedItem")
        || std.mem.eql(u8, s, "getNamedItemNS")
        || std.mem.eql(u8, s, "setNamedItemNS")
        || std.mem.eql(u8, s, "removeNamedItemNS")
        || std.mem.eql(u8, s, "_sync")
        || std.mem.eql(u8, s, "constructor")
        || std.mem.eql(u8, s, "toString")
        || std.mem.eql(u8, s, "valueOf")
        || std.mem.eql(u8, s, "hasOwnProperty");
}

fn parseArrayIndexSlice(s: []const u8): usize? {
    if (s.len == 0) return null;
    if (s.len > 1 && s[0] == '0') return null;
    for (c of s) {
        if (c < '0' || c > '9') return null;
    }
    return std.fmt.parseInt(usize, s, 10) catch null;
}

@c fn qjs_nnm_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_nnm_class_id);
    if (ptr == null) return 0;
    let data = unsafe { @as(*NamedNodeMapData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (std.mem.eql(u8, s, "__capsurf_nnm_unwrap_internal__")) {
        if (d := desc) {
            unsafe {
                d.flags = JS_PROP_CONFIGURABLE;
                d.value = JS_DupValue(ctx, obj);
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
        }
        return 1;
    }

    if (isNnmProtoProp(s)) return 0;

    nnmSync(ctx, data);

    if (idx := parseArrayIndexSlice(s)) {
        if (idx >= data.entries.items.len) return 0;
        if (d := desc) {
            unsafe {
                d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
                d.value = JS_DupValue(ctx, data.entries.items[idx].attr);
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
        }
        return 1;
    }

    const is_html = isHtmlElementInHtmlDoc(ctx, data.owner);
    if (is_html && hasAsciiUpper(s)) return 0;

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.key, s)) {
            if (d := desc) {
                unsafe {
                    d.flags = JS_PROP_CONFIGURABLE;
                    d.value = JS_DupValue(ctx, entry.attr);
                    d.getter = jsUndefined();
                    d.setter = jsUndefined();
                }
            }
            return 1;
        }
    }

    return 0;
}

@c fn qjs_nnm_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_nnm_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    let data = unsafe { @as(*NamedNodeMapData, @ptrCast(ptr.?)) };
    nnmSync(ctx, data);

    const n = data.entries.items.len;
    if (n == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }

    const max_total = n * 2;
    const tab_ptr = js_malloc(ctx, @sizeOf(JSPropertyEnum) * max_total);
    if (tab_ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    let tab = unsafe { @as([*]JSPropertyEnum, @ptrCast(tab_ptr.?)) };

    let count: usize = 0;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        unsafe {
            tab[count] = JSPropertyEnum {
                is_enumerable: true,
                atom: JS_NewAtomUInt32(ctx, @as(u32, @intCast(i))),
            };
        }
        count += 1;
    }

    const is_html = isHtmlElementInHtmlDoc(ctx, data.owner);
    i = 0;
    while (i < n) : (i += 1) {
        const key = data.entries.items[i].key;
        if (key.len == 0) continue;
        if (is_html && hasAsciiUpper(key)) continue;
        let dup = false;
        let j: usize = 0;
        while (j < i) : (j += 1) {
            const prev_key = data.entries.items[j].key;
            if (is_html && hasAsciiUpper(prev_key)) continue;
            if (std.mem.eql(u8, prev_key, key)) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            const atom = newAtomFromSlice(ctx, key);
            if (atom != 0) {
                unsafe {
                    tab[count] = JSPropertyEnum {
                        is_enumerable: false,
                        atom: atom,
                    };
                }
                count += 1;
            }
        }
    }

    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let NNM_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_nnm_get_own_property,
    get_own_property_names: qjs_nnm_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_nnm_create_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_nnm_finalizer.
    let data = unsafe { alloc.create(NamedNodeMapData) } catch return jsException();
    data.* = NamedNodeMapData {
        owner: if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull(),
        entries: ManagedVec<NnmEntry>.init(alloc),
    };
    const obj = JS_NewObjectClass(ctx, g_nnm_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.owner);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    nnmSync(ctx, data);
    return obj;
}

@c fn qjs_nnm_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nnm_sync(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_nnm_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*NamedNodeMapData, @ptrCast(ptr.?)) };
    nnmSync(ctx, data);
    return jsUndefined();
}

fn nnmUnwrapData(ctx: *JSContext, this_val: JSValue): (*NamedNodeMapData)? {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) {
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return null;
    }
    if (ptr := JS_GetOpaque(this_val, g_nnm_class_id)) {
        return unsafe { @as(*NamedNodeMapData, @ptrCast(ptr)) };
    }
    const raw = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_nnm_unwrap_internal__") };
    if (jsIsException(raw)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return null;
    }
    defer JS_FreeValue(ctx, raw);
    if (raw.tag == JS_TAG_OBJECT && !jsIsNull(raw)) {
        if (ptr := JS_GetOpaque(raw, g_nnm_class_id)) {
            return unsafe { @as(*NamedNodeMapData, @ptrCast(ptr)) };
        }
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

@c fn qjs_nnm_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);
    return jsInt(@as(i32, @intCast(data.entries.items.len)));
}

@c fn qjs_nnm_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    let idx: i32 = 0;
    if (argc >= 1) * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    const uidx: u32 = @bitCast(idx);
    if (@as(usize, uidx) >= data.entries.items.len) return jsNull();
    const attr_val = data.entries.items[@as(usize, uidx)].attr;
    webidlBindReceiverRealmProto(ctx, attr_val, data.owner, "Attr");
    return JS_DupValue(ctx, attr_val);
}

@c fn qjs_nnm_get_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    const name_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const raw_name = jsValToSliceAlloc(ctx, name_val) orelse return jsException();
    defer freeSliceAlloc(raw_name);

    const is_html = isHtmlElementInHtmlDoc(ctx, data.owner);
    const key = if (is_html) toAsciiLowerAlloc(raw_name) else dupSliceAlloc(raw_name);
    defer freeSliceAlloc(key);

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.key, key)) {
            webidlBindReceiverRealmProto(ctx, entry.attr, data.owner, "Attr");
            return JS_DupValue(ctx, entry.attr);
        }
    }
    return jsNull();
}

@c fn qjs_nnm_set_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_nnm_set_named_item_ns(ctx, this_val, argc, argv);
}

@c fn qjs_nnm_remove_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    const name_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const raw_name = jsValToSliceAlloc(ctx, name_val) orelse return jsException();
    defer freeSliceAlloc(raw_name);

    const is_html = isHtmlElementInHtmlDoc(ctx, data.owner);
    const key = if (is_html) toAsciiLowerAlloc(raw_name) else dupSliceAlloc(raw_name);
    defer freeSliceAlloc(key);

    let found_attr: JSValue = jsUndefined();
    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.key, key)) {
            found_attr = JS_DupValue(ctx, entry.attr);
            break;
        }
    }
    if (jsIsUndefined(found_attr)) {
        return webidlThrowDOMException(ctx, "NotFoundError: No attribute with that name", "NotFoundError");
    }

    if (aptr := JS_GetOpaque(found_attr, g_attr_class_id)) {
        let adata = unsafe { @as(*AttrData, @ptrCast(aptr)) };
        if (!jsIsNull(data.owner) && !jsIsUndefined(data.owner)) {
            const od = unsafe { JS_GetPropertyStr(ctx, data.owner, "ownerDocument") };
            if (!jsIsException(od) && !jsIsUndefined(od) && !jsIsNull(od)) {
                JS_FreeValue(ctx, adata.owner_document);
                adata.owner_document = od;
                adata.has_owner_document = true;
            } else {
                JS_FreeValue(ctx, od);
            }
            const rem_fn = unsafe { JS_GetPropertyStr(ctx, data.owner, "removeAttribute") };
            defer JS_FreeValue(ctx, rem_fn);
            if (JS_IsFunction(ctx, rem_fn)) {
                let args: [1]JSValue = [jsNewString(ctx, adata.name)];
                const res = JS_Call(ctx, rem_fn, data.owner, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, args[0]);
                if (jsIsException(res)) {
                    JS_FreeValue(ctx, found_attr);
                    return res;
                }
                JS_FreeValue(ctx, res);
            }
        }
        JS_FreeValue(ctx, adata.owner_element);
        adata.owner_element = jsNull();
    }

    nnmSync(ctx, data);
    return found_attr;
}

@c fn qjs_nnm_get_named_item_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    let ns_s: ([]u8)? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
        if (s.len > 0) {
            ns_s = s;
        } else {
            freeSliceAlloc(s);
        }
    }
    defer freeOptSliceAlloc(ns_s);

    const loc_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const raw_loc = jsValToSliceAlloc(ctx, loc_val) orelse return jsException();
    defer freeSliceAlloc(raw_loc);

    for (entry of data.entries.items) {
        if (aptr := JS_GetOpaque(entry.attr, g_attr_class_id)) {
            const adata = unsafe { @as(*const AttrData, @ptrCast(aptr)) };
            let ns_match = false;
            if (ns_a := adata.namespace_uri) {
                if (ns_b := ns_s) {
                    ns_match = std.mem.eql(u8, ns_a, ns_b);
                }
            } else {
                ns_match = (ns_s == null);
            }
            if (!ns_match) continue;

            let a_loc_src: []const u8 = adata.name;
            if (l := adata.local_name) {
                a_loc_src = l;
            }
            if (std.mem.eql(u8, a_loc_src, raw_loc)) {
                webidlBindReceiverRealmProto(ctx, entry.attr, data.owner, "Attr");
                return JS_DupValue(ctx, entry.attr);
            }
        }
    }
    return jsNull();
}

fn ttCheckAttrForOwner(ctx: *JSContext, owner: JSValue, attr_local: []const u8, attr_ns: []const u8, attr_val_s: []const u8): JSValue? {
    if (jsIsNull(owner) || jsIsUndefined(owner)) return jsUndefined();
    const elem_tag_v = unsafe { JS_GetPropertyStr(ctx, owner, "tagName") };
    defer JS_FreeValue(ctx, elem_tag_v);
    let tag_ob = OwnedBytes.init(std.heap.c_allocator);
    if (elem_tag_v.tag == JS_TAG_STRING) {
        let tag_len: usize = 0;
        const tag_cstr = JS_ToCStringLen2(ctx, &tag_len, elem_tag_v, 0);
        if (tag_cstr != null) {
            tag_ob.appendSlice(unsafe { tag_cstr.?[0..tag_len] }) catch {};
            JS_FreeCString(ctx, tag_cstr);
        }
    }

    const elem_ns_v = unsafe { JS_GetPropertyStr(ctx, owner, "namespaceURI") };
    defer JS_FreeValue(ctx, elem_ns_v);
    let ns_ob = OwnedBytes.init(std.heap.c_allocator);
    if (elem_ns_v.tag == JS_TAG_STRING) {
        let ns_len: usize = 0;
        const ns_cstr = JS_ToCStringLen2(ctx, &ns_len, elem_ns_v, 0);
        if (ns_cstr != null) {
            ns_ob.appendSlice(unsafe { ns_cstr.?[0..ns_len] }) catch {};
            JS_FreeCString(ctx, ns_cstr);
        }
    }

    const check_val = jsNewString(ctx, attr_val_s);
    defer JS_FreeValue(ctx, check_val);
    const checked_val = ttRequireAttrValueNSForElem(ctx, owner, tag_ob.asSlice(), ns_ob.asSlice(), attr_local, attr_ns, check_val);
    if (jsIsException(checked_val)) return null;
    return checked_val;
}

@c fn qjs_nnm_set_named_item_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();

    if (argc < 1) return webidlThrowTypeError(ctx, "Attr required");
    const attr_val = unsafe { argv[0] };
    const aptr = JS_GetOpaque(attr_val, g_attr_class_id);
    if (aptr == null) return webidlThrowTypeError(ctx, "Attr required");
    let adata = unsafe { @as(*AttrData, @ptrCast(aptr.?)) };

    let loc_src: []const u8 = adata.name;
    if (l := adata.local_name) {
        loc_src = l;
    }
    let attr_ns_s: []const u8 = "";
    if (n := adata.namespace_uri) {
        attr_ns_s = n;
    }
    const checked_val = ttCheckAttrForOwner(ctx, data.owner, loc_src, attr_ns_s, adata.value) orelse return jsException();
    if (checked_val.tag == JS_TAG_STRING) {
        if (checked_s := jsValToSliceAlloc(ctx, checked_val)) {
            freeSliceAlloc(adata.value);
            adata.value = checked_s;
        }
    }
    JS_FreeValue(ctx, checked_val);

    if (!jsIsNull(adata.owner_element) && !jsIsUndefined(adata.owner_element) && !jsValSame(adata.owner_element, data.owner)) {
        return webidlThrowDOMException(ctx, "InUseAttributeError: Attr is already in use by another element", "InUseAttributeError");
    }

    const ns_val = if (n := adata.namespace_uri) jsNewString(ctx, n) else jsNull();
    let ns_args: [2]JSValue = [ns_val, jsNewString(ctx, loc_src)];
    const old = qjs_nnm_get_named_item_ns(ctx, this_val, 2, unsafe { @ptrCast(&ns_args[0]) });
    JS_FreeValue(ctx, ns_args[0]);
    JS_FreeValue(ctx, ns_args[1]);
    if (jsIsException(old)) return old;
    if (jsValSame(old, attr_val)) return old;

    if (!jsIsNull(old)) {
        if (optr := JS_GetOpaque(old, g_attr_class_id)) {
            let odata = unsafe { @as(*AttrData, @ptrCast(optr)) };
            JS_FreeValue(ctx, odata.owner_element);
            odata.owner_element = jsNull();
        }
    }

    JS_FreeValue(ctx, adata.owner_element);
    adata.owner_element = if (!jsIsNull(data.owner) && !jsIsUndefined(data.owner)) JS_DupValue(ctx, data.owner) else jsNull();

    // Update data.entries before setAttributeNS, because setAttributeNS calls
    // syncAttributesMap -> nnmSync which would otherwise reuse `old` and reset
    // old.owner_element back to data.owner.
    const eff_key = dupSliceAlloc(adata.name);
    let replaced = false;
    let ei: usize = 0;
    while (ei < data.entries.items.len) : (ei += 1) {
        const match_old = !jsIsNull(old) && jsValSame(data.entries.items[ei].attr, old);
        if (match_old || std.mem.eql(u8, data.entries.items[ei].key, eff_key)) {
            freeSliceAlloc(data.entries.items[ei].key);
            data.entries.items[ei].key = eff_key;
            JS_FreeValue(ctx, data.entries.items[ei].attr);
            data.entries.items[ei].attr = JS_DupValue(ctx, attr_val);
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        data.entries.push(NnmEntry {
            key: eff_key,
            attr: JS_DupValue(ctx, attr_val),
        }) catch {
            freeSliceAlloc(eff_key);
        };
    }

    if (!jsIsNull(data.owner) && !jsIsUndefined(data.owner)) {
        if (adata.namespace_uri == null && adata.prefix == null && std.mem.indexOfScalar(u8, adata.name, ':') != null) {
            let attr_list = unsafe { JS_GetPropertyStr(ctx, data.owner, "_attrList") };
            if (!JS_IsArray(attr_list)) {
                JS_FreeValue(ctx, attr_list);
                attr_list = JS_NewArray(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, data.owner, "_attrList", JS_DupValue(ctx, attr_list)); }
            }
            const name_js = jsNewString(ctx, adata.name);
            const val_js = jsNewString(ctx, adata.value);
            const len_v = unsafe { JS_GetPropertyStr(ctx, attr_list, "length") };
            let len_i: i32 = 0;
            * = JS_ToInt32(ctx, &len_i, len_v);
            JS_FreeValue(ctx, len_v);
            let found_entry = false;
            let li: i32 = 0;
            while (li < len_i) : (li += 1) {
                const it = JS_GetPropertyUint32(ctx, attr_list, @as(u32, @intCast(li)));
                const it_ns = unsafe { JS_GetPropertyStr(ctx, it, "namespaceURI") };
                const it_loc = unsafe { JS_GetPropertyStr(ctx, it, "localName") };
                const ns_null = jsIsNull(it_ns) || jsIsUndefined(it_ns);
                JS_FreeValue(ctx, it_ns);
                if (ns_null) {
                    if (loc_s := jsValToSliceAlloc(ctx, it_loc)) {
                        const eq = std.mem.eql(u8, loc_s, adata.name);
                        freeSliceAlloc(loc_s);
                        if (eq) {
                            unsafe { * = JS_SetPropertyStr(ctx, it, "value", JS_DupValue(ctx, val_js)); }
                            found_entry = true;
                            JS_FreeValue(ctx, it_loc);
                            JS_FreeValue(ctx, it);
                            break;
                        }
                    }
                }
                JS_FreeValue(ctx, it_loc);
                JS_FreeValue(ctx, it);
            }
            if (!found_entry) {
                const entry = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, entry, "name", JS_DupValue(ctx, name_js));
                    * = JS_SetPropertyStr(ctx, entry, "value", JS_DupValue(ctx, val_js));
                    * = JS_SetPropertyStr(ctx, entry, "namespaceURI", jsNull());
                    * = JS_SetPropertyStr(ctx, entry, "localName", JS_DupValue(ctx, name_js));
                    * = JS_SetPropertyStr(ctx, entry, "prefix", jsNull());
                }
                const push_fn = unsafe { JS_GetPropertyStr(ctx, attr_list, "push") };
                if (JS_IsFunction(ctx, push_fn)) {
                    let pargs: [1]JSValue = [entry];
                    JS_FreeValue(ctx, JS_Call(ctx, push_fn, attr_list, 1, unsafe { @ptrCast(&pargs[0]) }));
                }
                JS_FreeValue(ctx, push_fn);
                JS_FreeValue(ctx, entry);
            }
            JS_FreeValue(ctx, attr_list);
            JS_FreeValue(ctx, name_js);
            JS_FreeValue(ctx, val_js);
        } else {
            const set_fn = unsafe { JS_GetPropertyStr(ctx, data.owner, "setAttributeNS") };
            defer JS_FreeValue(ctx, set_fn);
            if (JS_IsFunction(ctx, set_fn)) {
                const arg_ns = if (n := adata.namespace_uri) jsNewString(ctx, n) else jsNull();
                let args: [3]JSValue = [arg_ns, jsNewString(ctx, adata.name), jsNewString(ctx, adata.value)];
                ttSetBypassNextAttrCheck(true);
                const res = JS_Call(ctx, set_fn, data.owner, 3, unsafe { @ptrCast(&args[0]) });
                ttSetBypassNextAttrCheck(false);
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
                JS_FreeValue(ctx, args[2]);
                if (jsIsException(res)) {
                    JS_FreeValue(ctx, old);
                    return res;
                }
                JS_FreeValue(ctx, res);
            }
        }
    }

    nnmSync(ctx, data);
    return old;
}

@c fn qjs_nnm_remove_named_item_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    const old = qjs_nnm_get_named_item_ns(ctx, this_val, argc, argv);
    if (jsIsException(old)) return old;
    if (jsIsNull(old)) {
        return webidlThrowDOMException(ctx, "NotFoundError: No attribute matching namespace and localName", "NotFoundError");
    }

    if (aptr := JS_GetOpaque(old, g_attr_class_id)) {
        let adata = unsafe { @as(*AttrData, @ptrCast(aptr)) };
        if (!jsIsNull(data.owner) && !jsIsUndefined(data.owner)) {
            const od = unsafe { JS_GetPropertyStr(ctx, data.owner, "ownerDocument") };
            if (!jsIsException(od) && !jsIsUndefined(od) && !jsIsNull(od)) {
                JS_FreeValue(ctx, adata.owner_document);
                adata.owner_document = od;
                adata.has_owner_document = true;
            } else {
                JS_FreeValue(ctx, od);
            }
            const rem_fn = unsafe { JS_GetPropertyStr(ctx, data.owner, "removeAttributeNS") };
            defer JS_FreeValue(ctx, rem_fn);
            if (JS_IsFunction(ctx, rem_fn)) {
                const arg0 = if (argc >= 1) unsafe { argv[0] } else jsNull();
                const arg1 = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
                let args: [2]JSValue = [arg0, arg1];
                const res = JS_Call(ctx, rem_fn, data.owner, 2, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(res)) {
                    JS_FreeValue(ctx, old);
                    return res;
                }
                JS_FreeValue(ctx, res);
            }
        }
        JS_FreeValue(ctx, adata.owner_element);
        adata.owner_element = jsNull();
    }

    nnmSync(ctx, data);
    return old;
}

@c fn qjs_nnm_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let data = nnmUnwrapData(ctx, this_val) orelse return jsException();
    nnmSync(ctx, data);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, data.entries.items[i].attr));
    }

    const values_fn = unsafe { JS_GetPropertyStr(ctx, arr, "values") };
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, values_fn, arr, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, arr);
    return iter;
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerAttrMapClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Register Attr
    if (g_attr_class_id == 0) * = JS_NewClassID(rt, &g_attr_class_id);
    let attr_def = JSClassDef {
        class_name: "Attr",
        finalizer: qjs_attr_finalizer,
        gc_mark: qjs_attr_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_attr_class_id, &attr_def);
    webidlRegisterDescriptor(g_attr_class_id, 0, "Attr");

    const attr_proto = JS_NewObject(ctx);
    const node_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Node") };
    const node_proto = if (!jsIsUndefined(node_ctor) && !jsIsException(node_ctor)) unsafe { JS_GetPropertyStr(ctx, node_ctor, "prototype") } else jsUndefined();
    if (node_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, attr_proto, node_proto);
    }
    JS_FreeValue(ctx, node_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, attr_proto, "nodeType", jsInt(2), JS_PROP_CONFIGURABLE); }
    webidlDefineGetterSetter(ctx, attr_proto, "name", qjs_attr_get_name, null);
    webidlDefineGetterSetter(ctx, attr_proto, "value", qjs_attr_get_value, qjs_attr_set_value);
    webidlDefineGetterSetter(ctx, attr_proto, "nodeName", qjs_attr_get_name, null);
    webidlDefineGetterSetter(ctx, attr_proto, "nodeValue", qjs_attr_get_value, qjs_attr_set_value);
    webidlDefineGetterSetter(ctx, attr_proto, "textContent", qjs_attr_get_value, qjs_attr_set_value);
    webidlDefineGetterSetter(ctx, attr_proto, "ownerElement", qjs_attr_get_owner_element, null);
    webidlDefineGetterSetter(ctx, attr_proto, "ownerDocument", qjs_attr_get_owner_document, qjs_attr_set_owner_document);
    webidlDefineGetterSetter(ctx, attr_proto, "baseURI", qjs_attr_get_base_uri, null);
    webidlDefineGetterSetter(ctx, attr_proto, "localName", qjs_attr_get_local_name, null);
    webidlDefineGetterSetter(ctx, attr_proto, "prefix", qjs_attr_get_prefix, null);
    webidlDefineGetterSetter(ctx, attr_proto, "namespaceURI", qjs_attr_get_namespace_uri, null);
    webidlDefineGetterSetter(ctx, attr_proto, "specified", qjs_attr_get_specified, null);
    webidlDefineMethod(ctx, attr_proto, "isSameNode", qjs_attr_is_same_node, 1);
    webidlDefineMethod(ctx, attr_proto, "lookupNamespaceURI", qjs_attr_lookup_namespace_uri, 1);
    webidlDefineMethod(ctx, attr_proto, "lookupPrefix", qjs_attr_lookup_prefix, 1);
    webidlDefineMethod(ctx, attr_proto, "isDefaultNamespace", qjs_attr_is_default_namespace, 1);
    webidlDefineMethod(ctx, attr_proto, "cloneNode", qjs_attr_clone_node, 0);
    webidlDefineToStringTag(ctx, attr_proto, "Attr");

    JS_SetClassProto(ctx, g_attr_class_id, JS_DupValue(ctx, attr_proto));
    const attr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_attr_ctor, "Attr", 0, JS_CFUNC_constructor, 0) };
    if (node_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, node_ctor)) {
        * = JS_SetPrototype(ctx, attr_ctor, node_ctor);
    }
    JS_FreeValue(ctx, node_ctor);
    * = JS_SetConstructor(ctx, attr_ctor, attr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Attr", attr_ctor, JS_PROP_C_W_E); }
    const attr_factory = unsafe { JS_NewCFunction2(ctx, qjs_attr_create_internal, "__capsurf_createAttr", 6, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_createAttr", attr_factory, 0); }
    JS_FreeValue(ctx, attr_proto);

    // 2. Register NamedNodeMap
    if (g_nnm_class_id == 0) * = JS_NewClassID(rt, &g_nnm_class_id);
    let nnm_def = JSClassDef {
        class_name: "NamedNodeMap",
        finalizer: qjs_nnm_finalizer,
        gc_mark: qjs_nnm_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&NNM_EXOTIC) },
    };
    * = JS_NewClass(rt, g_nnm_class_id, &nnm_def);
    webidlRegisterDescriptor(g_nnm_class_id, 0, "NamedNodeMap");

    const nnm_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nnm_proto, "length", qjs_nnm_get_length, null);
    webidlDefineMethod(ctx, nnm_proto, "item", qjs_nnm_item, 1);
    webidlDefineMethod(ctx, nnm_proto, "getNamedItem", qjs_nnm_get_named_item, 1);
    webidlDefineMethod(ctx, nnm_proto, "setNamedItem", qjs_nnm_set_named_item, 1);
    webidlDefineMethod(ctx, nnm_proto, "removeNamedItem", qjs_nnm_remove_named_item, 1);
    webidlDefineMethod(ctx, nnm_proto, "getNamedItemNS", qjs_nnm_get_named_item_ns, 2);
    webidlDefineMethod(ctx, nnm_proto, "setNamedItemNS", qjs_nnm_set_named_item_ns, 1);
    webidlDefineMethod(ctx, nnm_proto, "removeNamedItemNS", qjs_nnm_remove_named_item_ns, 2);
    webidlDefineMethod(ctx, nnm_proto, "_sync", qjs_nnm_sync, 0);
    webidlDefineToStringTag(ctx, nnm_proto, "NamedNodeMap");

    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    if (!jsIsUndefined(sym_iter) && !jsIsException(sym_iter)) {
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_nnm_iterator, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyValue(ctx, nnm_proto, sym_atom, iter_fn, JS_PROP_C_W_E) };
        JS_FreeAtom(ctx, sym_atom);
    }
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);

    JS_SetClassProto(ctx, g_nnm_class_id, JS_DupValue(ctx, nnm_proto));
    const nnm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nnm_ctor, "NamedNodeMap", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nnm_ctor, nnm_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "NamedNodeMap", nnm_ctor, JS_PROP_C_W_E); }
    const nnm_factory = unsafe { JS_NewCFunction2(ctx, qjs_nnm_create_internal, "__capsurf_createNamedNodeMap", 1, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_createNamedNodeMap", nnm_factory, 0); }
    JS_FreeValue(ctx, nnm_proto);
}
