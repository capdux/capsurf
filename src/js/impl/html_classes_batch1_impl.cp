// src/js/impl/html_classes_batch1_impl.cp
// Native CP implementation for Batch 1 HTML Element classes:
// HTMLTableElement, HTMLTableSectionElement, HTMLTableRowElement, HTMLTableCellElement,
// HTMLTableColElement, HTMLTableCaptionElement, HTMLQuoteElement, HTMLModElement,
// HTMLTimeElement, HTMLOListElement, HTMLUListElement, HTMLLIElement,
// HTMLMeterElement, HTMLProgressElement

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
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
    htmlReflectGetInt,
    htmlReflectSetInt,
    htmlReflectSetUInt,
} from "./html_reflect_impl.cp";

@c {
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}

pub let g_batch1_realm_state_class_id: u32 = 0;
pub let g_html_table_element_class_id: u32 = 0;
pub let g_html_table_section_element_class_id: u32 = 0;
pub let g_html_table_row_element_class_id: u32 = 0;
pub let g_html_table_cell_element_class_id: u32 = 0;
pub let g_html_table_col_element_class_id: u32 = 0;
pub let g_html_table_caption_element_class_id: u32 = 0;
pub let g_html_quote_element_class_id: u32 = 0;
pub let g_html_mod_element_class_id: u32 = 0;
pub let g_html_time_element_class_id: u32 = 0;
pub let g_html_olist_element_class_id: u32 = 0;
pub let g_html_ulist_element_class_id: u32 = 0;
pub let g_html_li_element_class_id: u32 = 0;
pub let g_html_meter_element_class_id: u32 = 0;
pub let g_html_progress_element_class_id: u32 = 0;
pub let g_html_geolocation_element_class_id: u32 = 0;
pub let g_html_usermedia_element_class_id: u32 = 0;

struct Batch1RealmState {
    labels_cache: JSValue,
}

@c fn qjs_batch1_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_batch1_realm_state_class_id)) {
        const s = unsafe { @as(*Batch1RealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.labels_cache, mark_func);
    }
}

@c fn qjs_batch1_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_batch1_realm_state_class_id)) {
        const s = unsafe { @as(*Batch1RealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.labels_cache);
        // QuickJS GC opaque state lifetime is owned by this finalizer.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

// ============================================================================
// JS Call & Value Helpers
// ============================================================================

fn isObjectOrFunction(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn getRealmState(ctx: *JSContext): (*Batch1RealmState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_batch1_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_batch1_realm_state_class_id)) {
        return unsafe { @as(*Batch1RealmState, @ptrCast(ptr)) };
    }
    return null;
}

fn jsValToSlice(ctx: *JSContext, val: JSValue, buf: []u8): usize {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return 0;
    defer JS_FreeCString(ctx, ptr);
    const copy_len = @min(len, buf.len);
    @memcpy(buf[0..copy_len], unsafe { ptr.?[0..copy_len] });
    return copy_len;
}

fn asciiLowerSlice(src: []const u8, dst: []u8): []const u8 {
    const n = @min(src.len, dst.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = src[i];
        dst[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return dst[0..n];
}

fn getJsArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!isObjectOrFunction(arr)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0 || n <= 0) return 0;
    return @as(u32, @intCast(n));
}

fn pushJsArray(ctx: *JSContext, arr: JSValue, out_idx: *u32, item: JSValue) {
    * = JS_SetPropertyUint32(ctx, arr, out_idx.*, item);
    out_idx.* += 1;
}

fn isSameJsObject(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!isObjectOrFunction(a) || !isObjectOrFunction(b)) return false;
    const na = unsafe { JS_GetPropertyStr(ctx, a, "_nid") };
    const nb = unsafe { JS_GetPropertyStr(ctx, b, "_nid") };
    defer JS_FreeValue(ctx, na);
    defer JS_FreeValue(ctx, nb);
    if (!jsIsUndefined(na) && !jsIsNull(na) && !jsIsUndefined(nb) && !jsIsNull(nb)) {
        let ia: i32 = 0;
        let ib: i32 = 0;
        if (JS_ToInt32(ctx, &ia, na) >= 0 && JS_ToInt32(ctx, &ib, nb) >= 0 && ia > 0) {
            return ia == ib;
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const is_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "is") };
    defer JS_FreeValue(ctx, is_fn);
    if (JS_IsFunction(ctx, is_fn)) {
        const res = jsCall2(ctx, is_fn, obj_ctor, a, b);
        defer JS_FreeValue(ctx, res);
        return JS_ToBool(ctx, res) > 0;
    }
    return false;
}

// ============================================================================
// DOM Element & Attribute Helpers
// ============================================================================

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall0(ctx, f, obj);
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall1(ctx, f, obj, a0);
}

fn callMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall2(ctx, f, obj, a0, a1);
}

fn getElAttr(ctx: *JSContext, el: JSValue, attr: []const u8): JSValue {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    return callMethod1(ctx, el, "getAttribute", js_a);
}

fn setElAttrStr(ctx: *JSContext, el: JSValue, attr: []const u8, val: []const u8) {
    const js_a = jsNewString(ctx, attr);
    const js_v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, js_a);
    defer JS_FreeValue(ctx, js_v);
    const res = callMethod2(ctx, el, "setAttribute", js_a, js_v);
    JS_FreeValue(ctx, res);
}

fn hasElAttr(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    const res = callMethod1(ctx, el, "hasAttribute", js_a);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn getElNodeType(ctx: *JSContext, el: JSValue): i32 {
    if (!isObjectOrFunction(el)) return 0;
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    defer JS_FreeValue(ctx, nt);
    let v: i32 = 0;
    * = JS_ToInt32(ctx, &v, nt);
    return v;
}

fn isHtmlElement(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    if (getElNodeType(ctx, el) != 1) return false;
    const ns = unsafe { JS_GetPropertyStr(ctx, el, "namespaceURI") };
    defer JS_FreeValue(ctx, ns);
    let buf: [64]u8 = undefined;
    const s = buf[0..jsValToSlice(ctx, ns, buf[0..])];
    return std.mem.eql(u8, s, "http://www.w3.org/1999/xhtml");
}

fn getElLocalLower(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    if (!isObjectOrFunction(el)) return 0;
    let ov = unsafe { JS_GetPropertyStr(ctx, el, "_localNameOverride") };
    if (jsIsUndefined(ov)) {
        JS_FreeValue(ctx, ov);
        ov = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    }
    if (jsIsUndefined(ov) || jsIsNull(ov)) {
        JS_FreeValue(ctx, ov);
        ov = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    }
    defer JS_FreeValue(ctx, ov);
    if (jsIsUndefined(ov) || jsIsNull(ov)) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, ov, 0);
    if (ptr == null) return 0;
    defer JS_FreeCString(ctx, ptr);
    const n = @min(len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = unsafe { ptr.?[i] };
        buf[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return n;
}

fn getOwnerDocOrGlobalDoc(ctx: *JSContext, el: JSValue): JSValue {
    const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (!jsIsNull(od) && !jsIsUndefined(od) && isObjectOrFunction(od)) return od;
    JS_FreeValue(ctx, od);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return unsafe { JS_GetPropertyStr(ctx, g, "document") };
}

fn docCreateElement(ctx: *JSContext, el: JSValue, tag: []const u8): JSValue {
    const doc = getOwnerDocOrGlobalDoc(ctx, el);
    defer JS_FreeValue(ctx, doc);
    if (!isObjectOrFunction(doc)) return jsNull();
    const js_tag = jsNewString(ctx, tag);
    defer JS_FreeValue(ctx, js_tag);
    return callMethod1(ctx, doc, "createElement", js_tag);
}

fn makeLiveHtmlCollection(
    ctx: *JSContext,
    target_el: JSValue,
    source_fn: (@c fn(*JSContext, JSValue, i32, [*]const JSValue!, i32, [*]JSValue!): JSValue),
): JSValue {
    let data: [1]JSValue = [target_el];
    const cb = unsafe { JS_NewCFunctionData2(ctx, source_fn, "collSource", 0, 0, 1, @ptrCast(&data[0])) };
    defer JS_FreeValue(ctx, cb);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeHtmlCollection") };
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        return jsCall1(ctx, make_fn, g, cb);
    }
    const arr = jsCall0(ctx, cb, jsUndefined());
    if (jsIsException(arr)) return arr;
    const hc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLCollection") };
    defer JS_FreeValue(ctx, hc_ctor);
    if (JS_IsFunction(ctx, hc_ctor)) {
        let args: [1]JSValue = [arr];
        const res = JS_CallConstructor(ctx, hc_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        return res;
    }
    return arr;
}

fn makeLiveNodeList(
    ctx: *JSContext,
    target_el: JSValue,
    source_fn: (@c fn(*JSContext, JSValue, i32, [*]const JSValue!, i32, [*]JSValue!): JSValue),
): JSValue {
    let data: [1]JSValue = [target_el];
    const cb = unsafe { JS_NewCFunctionData2(ctx, source_fn, "nlSource", 0, 0, 1, @ptrCast(&data[0])) };
    defer JS_FreeValue(ctx, cb);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeLiveNodeList") };
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        return jsCall1(ctx, make_fn, g, cb);
    }
    const arr = jsCall0(ctx, cb, jsUndefined());
    if (jsIsException(arr)) return arr;
    const nl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "NodeList") };
    defer JS_FreeValue(ctx, nl_ctor);
    if (JS_IsFunction(ctx, nl_ctor)) {
        let args: [1]JSValue = [arr];
        const res = JS_CallConstructor(ctx, nl_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        return res;
    }
    return arr;
}

// ============================================================================
// Generic Reflection Tables (via JS_NewCFunctionData2 magic index)
// ============================================================================

const REFLECT_STR_ATTRS: [19][]const u8 = [
    "align",       // 0
    "border",      // 1
    "frame",       // 2
    "rules",       // 3
    "summary",     // 4
    "width",       // 5
    "bgcolor",     // 6
    "cellpadding", // 7
    "cellspacing", // 8
    "char",        // 9
    "charoff",     // 10
    "valign",      // 11
    "abbr",        // 12
    "scope",       // 13
    "headers",     // 14
    "axis",        // 15
    "height",      // 16
    "datetime",    // 17
    "type",        // 18
];

@c fn qjs_reflect_str_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (!b1CheckReflectBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx >= REFLECT_STR_ATTRS.len) return jsUndefined();
    if (idx == 13) {
        const raw = htmlReflectGetStr(ctx, this_val, "scope");
        if (jsIsException(raw)) return raw;
        let buf: [32]u8 = undefined;
        const s = buf[0..jsValToSlice(ctx, raw, buf[0..])];
        JS_FreeValue(ctx, raw);
        if (std.ascii.eqlIgnoreCase(s, "row")) return jsNewString(ctx, "row");
        if (std.ascii.eqlIgnoreCase(s, "col")) return jsNewString(ctx, "col");
        if (std.ascii.eqlIgnoreCase(s, "rowgroup")) return jsNewString(ctx, "rowgroup");
        if (std.ascii.eqlIgnoreCase(s, "colgroup")) return jsNewString(ctx, "colgroup");
        return jsNewString(ctx, "");
    }
    return htmlReflectGetStr(ctx, this_val, REFLECT_STR_ATTRS[idx]);
}

@c fn qjs_reflect_str_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (!b1CheckReflectBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx >= REFLECT_STR_ATTRS.len) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if ((idx == 6 || idx == 7 || idx == 8) && jsIsNull(v)) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS[idx], empty);
    }
    return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS[idx], v);
}

const REFLECT_BOOL_ATTRS: [5][]const u8 = [
    "nowrap",     // 0
    "reversed",   // 1
    "compact",    // 2
    "autolocate", // 3
    "watch",      // 4
];

@c fn qjs_reflect_bool_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (!b1CheckReflectBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx >= REFLECT_BOOL_ATTRS.len) return jsUndefined();
    if (idx == 0 && !b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if ((idx == 3 || idx == 4) && !permIsTag(ctx, this_val, false)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, REFLECT_BOOL_ATTRS[idx]);
}

@c fn qjs_reflect_bool_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (!b1CheckReflectBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx >= REFLECT_BOOL_ATTRS.len) return jsUndefined();
    if (idx == 0 && !b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if ((idx == 3 || idx == 4) && !permIsTag(ctx, this_val, false)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, REFLECT_BOOL_ATTRS[idx], v);
}

fn defineReflectStrBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_reflect_str_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_reflect_str_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectStrBranded(ctx, proto, js_name, attr_idx, 0);
}

fn defineReflectStrTable(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectStrBranded(ctx, proto, js_name, attr_idx, 1);
}

fn defineReflectBoolBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_reflect_bool_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_reflect_bool_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectBool(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectBoolBranded(ctx, proto, js_name, attr_idx, 0);
}

// ============================================================================
// Table DOM Collection & Row Helpers
// ============================================================================

fn appendChildTags(ctx: *JSContext, parent: JSValue, tag1: []const u8, tag2: []const u8, out: JSValue, out_idx: *u32) {
    if (!isObjectOrFunction(parent)) return;
    const kids = unsafe { JS_GetPropertyStr(ctx, parent, "children") };
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    let buf: [64]u8 = undefined;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (isHtmlElement(ctx, ch)) {
            const tn = buf[0..getElLocalLower(ctx, ch, buf[0..])];
            if (std.mem.eql(u8, tn, tag1) || (tag2.len > 0 && std.mem.eql(u8, tn, tag2))) {
                pushJsArray(ctx, out, out_idx, ch);
                continue;
            }
        }
        JS_FreeValue(ctx, ch);
    }
}

fn collectChildTags(ctx: *JSContext, parent: JSValue, tag1: []const u8, tag2: []const u8): JSValue {
    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    appendChildTags(ctx, parent, tag1, tag2, out, &out_idx);
    return out;
}

fn collectTableRows(ctx: *JSContext, tbl: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    if (!isObjectOrFunction(tbl)) return out;
    const thead_rows = JS_NewArray(ctx);
    const body_rows = JS_NewArray(ctx);
    const tfoot_rows = JS_NewArray(ctx);

    let thead_idx: u32 = 0;
    let body_idx: u32 = 0;
    let tfoot_idx: u32 = 0;

    const kids = unsafe { JS_GetPropertyStr(ctx, tbl, "children") };
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    let buf: [64]u8 = undefined;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (isHtmlElement(ctx, ch)) {
            const tn = buf[0..getElLocalLower(ctx, ch, buf[0..])];
            if (std.mem.eql(u8, tn, "thead")) {
                appendChildTags(ctx, ch, "tr", "", thead_rows, &thead_idx);
                JS_FreeValue(ctx, ch);
            } else if (std.mem.eql(u8, tn, "tfoot")) {
                appendChildTags(ctx, ch, "tr", "", tfoot_rows, &tfoot_idx);
                JS_FreeValue(ctx, ch);
            } else if (std.mem.eql(u8, tn, "tbody")) {
                appendChildTags(ctx, ch, "tr", "", body_rows, &body_idx);
                JS_FreeValue(ctx, ch);
            } else if (std.mem.eql(u8, tn, "tr")) {
                pushJsArray(ctx, body_rows, &body_idx, ch);
            } else {
                JS_FreeValue(ctx, ch);
            }
        } else {
            JS_FreeValue(ctx, ch);
        }
    }
    JS_FreeValue(ctx, kids);

    let out_idx: u32 = 0;
    let j: u32 = 0;
    while (j < thead_idx) : (j += 1) {
        const item = JS_GetPropertyUint32(ctx, thead_rows, j);
        pushJsArray(ctx, out, &out_idx, item);
    }
    j = 0;
    while (j < body_idx) : (j += 1) {
        const item = JS_GetPropertyUint32(ctx, body_rows, j);
        pushJsArray(ctx, out, &out_idx, item);
    }
    j = 0;
    while (j < tfoot_idx) : (j += 1) {
        const item = JS_GetPropertyUint32(ctx, tfoot_rows, j);
        pushJsArray(ctx, out, &out_idx, item);
    }
    JS_FreeValue(ctx, thead_rows);
    JS_FreeValue(ctx, body_rows);
    JS_FreeValue(ctx, tfoot_rows);
    return out;
}

fn findFirstChildTag(ctx: *JSContext, parent: JSValue, tag: []const u8): JSValue {
    const kids = unsafe { JS_GetPropertyStr(ctx, parent, "children") };
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    let buf: [64]u8 = undefined;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (isHtmlElement(ctx, ch)) {
            const tn = buf[0..getElLocalLower(ctx, ch, buf[0..])];
            if (std.mem.eql(u8, tn, tag)) return ch;
        }
        JS_FreeValue(ctx, ch);
    }
    return jsNull();
}

// ============================================================================
// HTMLTableElement
// ============================================================================

fn b1ClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn b1RequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b1ClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        b1ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        b1ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b1ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

fn b1RequireTableBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "table");
}

fn b1RequireSectionBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "thead") ||
        b1RequireLocalBrand(ctx, this_val, "tbody") ||
        b1RequireLocalBrand(ctx, this_val, "tfoot");
}

fn b1RequireRowBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "tr");
}

fn b1RequireCellBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "td") ||
        b1RequireLocalBrand(ctx, this_val, "th");
}

fn b1RequireColBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "col") ||
        b1RequireLocalBrand(ctx, this_val, "colgroup");
}

fn b1RequireQuoteBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "blockquote") ||
        b1RequireLocalBrand(ctx, this_val, "q");
}

fn b1RequireModBrand(ctx: *JSContext, this_val: JSValue): bool {
    return b1RequireLocalBrand(ctx, this_val, "ins") ||
        b1RequireLocalBrand(ctx, this_val, "del");
}

fn b1CheckReflectBrand(ctx: *JSContext, this_val: JSValue, brand: i32): bool {
    if (brand == 1) return b1RequireTableBrand(ctx, this_val);
    if (brand == 2) return b1RequireSectionBrand(ctx, this_val);
    if (brand == 3) return b1RequireRowBrand(ctx, this_val);
    if (brand == 4) return b1RequireCellBrand(ctx, this_val);
    if (brand == 5) return b1RequireColBrand(ctx, this_val);
    if (brand == 6) return b1RequireQuoteBrand(ctx, this_val);
    if (brand == 7) return b1RequireModBrand(ctx, this_val);
    if (brand == 8) return b1RequireLocalBrand(ctx, this_val, "time");
    if (brand == 9) return b1RequireLocalBrand(ctx, this_val, "ol");
    if (brand == 10) return b1RequireLocalBrand(ctx, this_val, "ul");
    if (brand == 11) return b1RequireLocalBrand(ctx, this_val, "li");
    if (brand == 12) return b1RequireLocalBrand(ctx, this_val, "caption");
    if (brand == 13) return b1RequireLocalBrand(ctx, this_val, "geolocation");
    return true;
}

@c fn qjs_table_tbodies_source(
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
    return collectChildTags(ctx, unsafe { func_data[0] }, "tbody", "");
}

@c fn qjs_table_rows_source(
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
    return collectTableRows(ctx, unsafe { func_data[0] });
}

@c fn qjs_table_get_tbodies(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return makeLiveHtmlCollection(ctx, this_val, qjs_table_tbodies_source);
}

@c fn qjs_table_get_rows(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return makeLiveHtmlCollection(ctx, this_val, qjs_table_rows_source);
}

@c fn qjs_table_get_caption(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return findFirstChildTag(ctx, this_val, "caption");
}

@c fn qjs_table_set_caption(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (!jsIsNull(v)) {
        let buf: [64]u8 = undefined;
        if (!isObjectOrFunction(v) || getElNodeType(ctx, v) != 1 || !std.mem.eql(u8, buf[0..getElLocalLower(ctx, v, buf[0..])], "caption")) {
            return webidlThrowTypeError(ctx, "Failed to set the 'caption' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableCaptionElement'.");
        }
    }
    const existing = findFirstChildTag(ctx, this_val, "caption");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    if (!jsIsNull(v)) {
        const first = unsafe { JS_GetPropertyStr(ctx, this_val, "firstChild") };
        defer JS_FreeValue(ctx, first);
        const ins = callMethod2(ctx, this_val, "insertBefore", v, first);
        JS_FreeValue(ctx, ins);
    }
    return jsUndefined();
}

@c fn qjs_table_get_thead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return findFirstChildTag(ctx, this_val, "thead");
}

@c fn qjs_table_set_thead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (!jsIsNull(v)) {
        if (!isObjectOrFunction(v) || getElNodeType(ctx, v) != 1) {
            return webidlThrowTypeError(ctx, "Failed to set the 'tHead' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableSectionElement'.");
        }
        let buf: [64]u8 = undefined;
        if (!std.mem.eql(u8, buf[0..getElLocalLower(ctx, v, buf[0..])], "thead")) {
            return webidlThrowDOMException(ctx, "Failed to set the 'tHead' property on 'HTMLTableElement': Not a thead element.", "HierarchyRequestError");
        }
    }
    const existing = findFirstChildTag(ctx, this_val, "thead");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    if (!jsIsNull(v)) {
        const kids = unsafe { JS_GetPropertyStr(ctx, this_val, "children") };
        defer JS_FreeValue(ctx, kids);
        const len = getJsArrayLen(ctx, kids);
        let after = jsNull();
        let i: u32 = 0;
        let buf: [64]u8 = undefined;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            const tn = buf[0..getElLocalLower(ctx, ch, buf[0..])];
            if (std.mem.eql(u8, tn, "caption") || std.mem.eql(u8, tn, "colgroup")) {
                JS_FreeValue(ctx, after);
                after = ch;
            } else {
                JS_FreeValue(ctx, ch);
            }
        }
        defer JS_FreeValue(ctx, after);
        if (!jsIsNull(after)) {
            const nxt = unsafe { JS_GetPropertyStr(ctx, after, "nextSibling") };
            defer JS_FreeValue(ctx, nxt);
            const ins = callMethod2(ctx, this_val, "insertBefore", v, nxt);
            JS_FreeValue(ctx, ins);
        } else {
            const first = unsafe { JS_GetPropertyStr(ctx, this_val, "firstChild") };
            defer JS_FreeValue(ctx, first);
            const ins = callMethod2(ctx, this_val, "insertBefore", v, first);
            JS_FreeValue(ctx, ins);
        }
    }
    return jsUndefined();
}

@c fn qjs_table_get_tfoot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return findFirstChildTag(ctx, this_val, "tfoot");
}

@c fn qjs_table_set_tfoot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (!jsIsNull(v)) {
        if (!isObjectOrFunction(v) || getElNodeType(ctx, v) != 1) {
            return webidlThrowTypeError(ctx, "Failed to set the 'tFoot' property on 'HTMLTableElement': Failed to convert value to 'HTMLTableSectionElement'.");
        }
        let buf: [64]u8 = undefined;
        if (!std.mem.eql(u8, buf[0..getElLocalLower(ctx, v, buf[0..])], "tfoot")) {
            return webidlThrowDOMException(ctx, "Failed to set the 'tFoot' property on 'HTMLTableElement': Not a tfoot element.", "HierarchyRequestError");
        }
    }
    const existing = findFirstChildTag(ctx, this_val, "tfoot");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    if (!jsIsNull(v)) {
        const app = callMethod1(ctx, this_val, "appendChild", v);
        JS_FreeValue(ctx, app);
    }
    return jsUndefined();
}

@c fn qjs_table_create_thead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "thead");
    if (!jsIsNull(existing)) return existing;
    const th = docCreateElement(ctx, this_val, "thead");
    if (jsIsNull(th) || jsIsException(th)) return th;
    defer JS_FreeValue(ctx, th);

    const kids = unsafe { JS_GetPropertyStr(ctx, this_val, "children") };
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    let after = jsNull();
    let i: u32 = 0;
    let buf: [64]u8 = undefined;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        const tn = buf[0..getElLocalLower(ctx, ch, buf[0..])];
        if (std.mem.eql(u8, tn, "caption") || std.mem.eql(u8, tn, "colgroup")) {
            JS_FreeValue(ctx, after);
            after = ch;
        } else {
            JS_FreeValue(ctx, ch);
        }
    }
    defer JS_FreeValue(ctx, after);
    if (!jsIsNull(after)) {
        const nxt = unsafe { JS_GetPropertyStr(ctx, after, "nextSibling") };
        defer JS_FreeValue(ctx, nxt);
        return callMethod2(ctx, this_val, "insertBefore", th, nxt);
    }
    const first = unsafe { JS_GetPropertyStr(ctx, this_val, "firstChild") };
    defer JS_FreeValue(ctx, first);
    return callMethod2(ctx, this_val, "insertBefore", th, first);
}

@c fn qjs_table_delete_thead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "thead");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    return jsUndefined();
}

@c fn qjs_table_create_tfoot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "tfoot");
    if (!jsIsNull(existing)) return existing;
    const tf = docCreateElement(ctx, this_val, "tfoot");
    if (jsIsNull(tf) || jsIsException(tf)) return tf;
    defer JS_FreeValue(ctx, tf);
    return callMethod1(ctx, this_val, "appendChild", tf);
}

@c fn qjs_table_delete_tfoot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "tfoot");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    return jsUndefined();
}

@c fn qjs_table_create_tbody(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tb = docCreateElement(ctx, this_val, "tbody");
    if (jsIsNull(tb) || jsIsException(tb)) return tb;
    defer JS_FreeValue(ctx, tb);
    const bodies = collectChildTags(ctx, this_val, "tbody", "");
    defer JS_FreeValue(ctx, bodies);
    const blen = getJsArrayLen(ctx, bodies);
    if (blen > 0) {
        const last_body = JS_GetPropertyUint32(ctx, bodies, blen - 1);
        defer JS_FreeValue(ctx, last_body);
        const nxt = unsafe { JS_GetPropertyStr(ctx, last_body, "nextSibling") };
        defer JS_FreeValue(ctx, nxt);
        return callMethod2(ctx, this_val, "insertBefore", tb, nxt);
    }
    return callMethod1(ctx, this_val, "appendChild", tb);
}

@c fn qjs_table_create_caption(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "caption");
    if (!jsIsNull(existing)) return existing;
    const cap = docCreateElement(ctx, this_val, "caption");
    if (jsIsNull(cap) || jsIsException(cap)) return cap;
    defer JS_FreeValue(ctx, cap);
    const first = unsafe { JS_GetPropertyStr(ctx, this_val, "firstChild") };
    defer JS_FreeValue(ctx, first);
    return callMethod2(ctx, this_val, "insertBefore", cap, first);
}

@c fn qjs_table_delete_caption(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = findFirstChildTag(ctx, this_val, "caption");
    defer JS_FreeValue(ctx, existing);
    if (!jsIsNull(existing)) {
        const rm = callMethod1(ctx, this_val, "removeChild", existing);
        JS_FreeValue(ctx, rm);
    }
    return jsUndefined();
}

@c fn qjs_table_insert_row(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let idx: i32 = -1;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const rows = collectTableRows(ctx, this_val);
    defer JS_FreeValue(ctx, rows);
    const rlen = @as(i32, @intCast(getJsArrayLen(ctx, rows)));
    if (idx < -1 || idx > rlen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertRow' on 'HTMLTableElement': index out of range.", "IndexSizeError");
    }
    const tr = docCreateElement(ctx, this_val, "tr");
    if (jsIsNull(tr) || jsIsException(tr)) return tr;
    if (rlen == 0) {
        const bodies = collectChildTags(ctx, this_val, "tbody", "");
        defer JS_FreeValue(ctx, bodies);
        const blen = getJsArrayLen(ctx, bodies);
        if (blen > 0) {
            const target = JS_GetPropertyUint32(ctx, bodies, blen - 1);
            defer JS_FreeValue(ctx, target);
            const app = callMethod1(ctx, target, "appendChild", tr);
            JS_FreeValue(ctx, app);
        } else {
            const new_tb = docCreateElement(ctx, this_val, "tbody");
            defer JS_FreeValue(ctx, new_tb);
            const app_tb = callMethod1(ctx, this_val, "appendChild", new_tb);
            defer JS_FreeValue(ctx, app_tb);
            const target = if (isObjectOrFunction(app_tb)) app_tb else new_tb;
            const app_tr = callMethod1(ctx, target, "appendChild", tr);
            JS_FreeValue(ctx, app_tr);
        }
    } else if (idx == -1 || idx == rlen) {
        const last = JS_GetPropertyUint32(ctx, rows, @as(u32, @intCast(rlen - 1)));
        defer JS_FreeValue(ctx, last);
        const p = unsafe { JS_GetPropertyStr(ctx, last, "parentNode") };
        defer JS_FreeValue(ctx, p);
        if (isObjectOrFunction(p)) {
            const app = callMethod1(ctx, p, "appendChild", tr);
            JS_FreeValue(ctx, app);
        }
    } else {
        const ref_el = JS_GetPropertyUint32(ctx, rows, @as(u32, @intCast(idx)));
        defer JS_FreeValue(ctx, ref_el);
        const p = unsafe { JS_GetPropertyStr(ctx, ref_el, "parentNode") };
        defer JS_FreeValue(ctx, p);
        if (isObjectOrFunction(p)) {
            const ins = callMethod2(ctx, p, "insertBefore", tr, ref_el);
            JS_FreeValue(ctx, ins);
        }
    }
    return tr;
}

@c fn qjs_table_delete_row(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireTableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'deleteRow' on 'HTMLTableElement': 1 argument required, but only 0 present.");
    let idx: i32 = 0;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const rows = collectTableRows(ctx, this_val);
    defer JS_FreeValue(ctx, rows);
    const rlen = @as(i32, @intCast(getJsArrayLen(ctx, rows)));
    if (idx == -1) {
        if (rlen == 0) return jsUndefined();
        idx = rlen - 1;
    }
    if (idx < 0 || idx >= rlen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deleteRow' on 'HTMLTableElement': index out of range.", "IndexSizeError");
    }
    const row = JS_GetPropertyUint32(ctx, rows, @as(u32, @intCast(idx)));
    defer JS_FreeValue(ctx, row);
    const p = unsafe { JS_GetPropertyStr(ctx, row, "parentNode") };
    defer JS_FreeValue(ctx, p);
    if (isObjectOrFunction(p)) {
        const rm = callMethod1(ctx, p, "removeChild", row);
        JS_FreeValue(ctx, rm);
    }
    return jsUndefined();
}

// ============================================================================
// HTMLTableSectionElement
// ============================================================================

@c fn qjs_section_rows_source(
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
    return collectChildTags(ctx, unsafe { func_data[0] }, "tr", "");
}

@c fn qjs_section_get_rows(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireSectionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return makeLiveHtmlCollection(ctx, this_val, qjs_section_rows_source);
}

@c fn qjs_section_insert_row(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireSectionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let idx: i32 = -1;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const rows = collectChildTags(ctx, this_val, "tr", "");
    defer JS_FreeValue(ctx, rows);
    const rlen = @as(i32, @intCast(getJsArrayLen(ctx, rows)));
    if (idx < -1 || idx > rlen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertRow' on 'HTMLTableSectionElement': index out of range.", "IndexSizeError");
    }
    const tr = docCreateElement(ctx, this_val, "tr");
    if (jsIsNull(tr) || jsIsException(tr)) return tr;
    if (idx == -1 || idx == rlen) {
        const app = callMethod1(ctx, this_val, "appendChild", tr);
        JS_FreeValue(ctx, app);
    } else {
        const ref_el = JS_GetPropertyUint32(ctx, rows, @as(u32, @intCast(idx)));
        defer JS_FreeValue(ctx, ref_el);
        const ins = callMethod2(ctx, this_val, "insertBefore", tr, ref_el);
        JS_FreeValue(ctx, ins);
    }
    return tr;
}

@c fn qjs_section_delete_row(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireSectionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'deleteRow' on 'HTMLTableSectionElement': 1 argument required, but only 0 present.");
    let idx: i32 = 0;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const rows = collectChildTags(ctx, this_val, "tr", "");
    defer JS_FreeValue(ctx, rows);
    const rlen = @as(i32, @intCast(getJsArrayLen(ctx, rows)));
    if (idx == -1) {
        if (rlen == 0) return jsUndefined();
        idx = rlen - 1;
    }
    if (idx < 0 || idx >= rlen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deleteRow' on 'HTMLTableSectionElement': index out of range.", "IndexSizeError");
    }
    const row = JS_GetPropertyUint32(ctx, rows, @as(u32, @intCast(idx)));
    defer JS_FreeValue(ctx, row);
    const rm = callMethod1(ctx, this_val, "removeChild", row);
    JS_FreeValue(ctx, rm);
    return jsUndefined();
}

// ============================================================================
// HTMLTableRowElement
// ============================================================================

@c fn qjs_row_cells_source(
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
    return collectChildTags(ctx, unsafe { func_data[0] }, "td", "th");
}

@c fn qjs_row_get_cells(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireRowBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return makeLiveHtmlCollection(ctx, this_val, qjs_row_cells_source);
}

@c fn qjs_row_get_row_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireRowBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
    let buf: [64]u8 = undefined;
    let guard: usize = 0;
    while (isObjectOrFunction(p) && guard < 8) : (guard += 1) {
        const pt = buf[0..getElLocalLower(ctx, p, buf[0..])];
        if (std.mem.eql(u8, pt, "table")) break;
        if (!std.mem.eql(u8, pt, "thead") && !std.mem.eql(u8, pt, "tbody") && !std.mem.eql(u8, pt, "tfoot")) {
            JS_FreeValue(ctx, p);
            return jsInt(-1);
        }
        const next_p = unsafe { JS_GetPropertyStr(ctx, p, "parentNode") };
        JS_FreeValue(ctx, p);
        p = next_p;
    }
    defer JS_FreeValue(ctx, p);
    if (!isObjectOrFunction(p) || !std.mem.eql(u8, buf[0..getElLocalLower(ctx, p, buf[0..])], "table")) {
        return jsInt(-1);
    }
    const rows = collectTableRows(ctx, p);
    defer JS_FreeValue(ctx, rows);
    const len = getJsArrayLen(ctx, rows);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const r = JS_GetPropertyUint32(ctx, rows, i);
        const eq = isSameJsObject(ctx, r, this_val);
        JS_FreeValue(ctx, r);
        if (eq) return jsInt(@as(i32, @intCast(i)));
    }
    return jsInt(-1);
}

@c fn qjs_row_get_section_row_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireRowBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
    defer JS_FreeValue(ctx, p);
    if (!isObjectOrFunction(p)) return jsInt(-1);
    let buf: [64]u8 = undefined;
    const pt = buf[0..getElLocalLower(ctx, p, buf[0..])];
    const is_table = std.mem.eql(u8, pt, "table");
    if (!is_table && !std.mem.eql(u8, pt, "thead") && !std.mem.eql(u8, pt, "tbody") && !std.mem.eql(u8, pt, "tfoot")) {
        return jsInt(-1);
    }
    const rows = if (is_table) collectTableRows(ctx, p) else collectChildTags(ctx, p, "tr", "");
    defer JS_FreeValue(ctx, rows);
    const len = getJsArrayLen(ctx, rows);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const r = JS_GetPropertyUint32(ctx, rows, i);
        const eq = isSameJsObject(ctx, r, this_val);
        JS_FreeValue(ctx, r);
        if (eq) return jsInt(@as(i32, @intCast(i)));
    }
    return jsInt(-1);
}

@c fn qjs_row_insert_cell(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireRowBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let idx: i32 = -1;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const cells = collectChildTags(ctx, this_val, "td", "th");
    defer JS_FreeValue(ctx, cells);
    const clen = @as(i32, @intCast(getJsArrayLen(ctx, cells)));
    if (idx < -1 || idx > clen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertCell' on 'HTMLTableRowElement': index out of range.", "IndexSizeError");
    }
    const td = docCreateElement(ctx, this_val, "td");
    if (jsIsNull(td) || jsIsException(td)) return td;
    if (idx == -1 || idx == clen) {
        const app = callMethod1(ctx, this_val, "appendChild", td);
        JS_FreeValue(ctx, app);
    } else {
        const ref_el = JS_GetPropertyUint32(ctx, cells, @as(u32, @intCast(idx)));
        defer JS_FreeValue(ctx, ref_el);
        const ins = callMethod2(ctx, this_val, "insertBefore", td, ref_el);
        JS_FreeValue(ctx, ins);
    }
    return td;
}

@c fn qjs_row_delete_cell(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireRowBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'deleteCell' on 'HTMLTableRowElement': 1 argument required, but only 0 present.");
    let idx: i32 = 0;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    }
    const cells = collectChildTags(ctx, this_val, "td", "th");
    defer JS_FreeValue(ctx, cells);
    const clen = @as(i32, @intCast(getJsArrayLen(ctx, cells)));
    if (idx == -1) {
        if (clen == 0) return jsUndefined();
        idx = clen - 1;
    }
    if (idx < 0 || idx >= clen) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deleteCell' on 'HTMLTableRowElement': index out of range.", "IndexSizeError");
    }
    const cell = JS_GetPropertyUint32(ctx, cells, @as(u32, @intCast(idx)));
    defer JS_FreeValue(ctx, cell);
    const rm = callMethod1(ctx, this_val, "removeChild", cell);
    JS_FreeValue(ctx, rm);
    return jsUndefined();
}

// ============================================================================
// HTMLTableCellElement & HTMLTableColElement
// ============================================================================

fn parseClampedAttrInt(ctx: *JSContext, el: JSValue, attr: []const u8, def_val: i32, min_val: i32, max_val: i32): i32 {
    const raw = getElAttr(ctx, el, attr);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return def_val;
    let buf: [64]u8 = undefined;
    const s = std.mem.trimStart(u8, buf[0..jsValToSlice(ctx, raw, buf[0..])], " \t\n\r\x0c");
    if (s.len == 0) return def_val;
    let i: usize = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    let end = i;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {}
    if (end == i) return def_val;
    const n = std.fmt.parseInt(i64, s[0..end], 10) catch return def_val;
    if (n < min_val) return def_val;
    if (n > max_val) return max_val;
    return @as(i32, @intCast(n));
}

fn setClampedAttrInt(ctx: *JSContext, el: JSValue, attr: []const u8, val: JSValue, underflow_val: i32, min_val: i32, max_val: i32) {
    * = min_val;
    * = max_val;
    const r = htmlReflectSetUInt(ctx, el, attr, val, underflow_val);
    JS_FreeValue(ctx, r);
}

@c fn qjs_cell_get_cell_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
    defer JS_FreeValue(ctx, p);
    let buf: [64]u8 = undefined;
    if (!isHtmlElement(ctx, p) || !std.mem.eql(u8, buf[0..getElLocalLower(ctx, p, buf[0..])], "tr")) {
        return jsInt(-1);
    }
    const cells = collectChildTags(ctx, p, "td", "th");
    defer JS_FreeValue(ctx, cells);
    const len = getJsArrayLen(ctx, cells);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, cells, i);
        const eq = isSameJsObject(ctx, c, this_val);
        JS_FreeValue(ctx, c);
        if (eq) return jsInt(@as(i32, @intCast(i)));
    }
    return jsInt(-1);
}

@c fn qjs_cell_get_col_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(parseClampedAttrInt(ctx, this_val, "colspan", 1, 1, 1000));
}

@c fn qjs_cell_set_col_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    setClampedAttrInt(ctx, this_val, "colspan", v, 1, 1, 1000);
    return jsUndefined();
}

@c fn qjs_cell_get_row_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(parseClampedAttrInt(ctx, this_val, "rowspan", 1, 0, 65534));
}

@c fn qjs_cell_set_row_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireCellBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    setClampedAttrInt(ctx, this_val, "rowspan", v, 1, 0, 65534);
    return jsUndefined();
}

@c fn qjs_col_get_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireColBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(parseClampedAttrInt(ctx, this_val, "span", 1, 1, 1000));
}

@c fn qjs_col_set_span(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireColBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    setClampedAttrInt(ctx, this_val, "span", v, 1, 1, 1000);
    return jsUndefined();
}

// ============================================================================
// HTMLQuoteElement & HTMLModElement (cite URL reflection)
// ============================================================================

@c fn qjs_cite_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = getElAttr(ctx, this_val, "cite");
    if (jsIsException(raw)) return raw;
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    let base = jsUndefined();
    const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    if (isObjectOrFunction(od)) {
        base = unsafe { JS_GetPropertyStr(ctx, od, "baseURI") };
    }
    JS_FreeValue(ctx, od);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (jsIsUndefined(base) || jsIsNull(base) || JS_ToBool(ctx, base) <= 0) {
        JS_FreeValue(ctx, base);
        const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        if (isObjectOrFunction(doc)) {
            base = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        } else {
            base = jsUndefined();
        }
        JS_FreeValue(ctx, doc);
    }
    if (jsIsUndefined(base) || jsIsNull(base) || JS_ToBool(ctx, base) <= 0) {
        JS_FreeValue(ctx, base);
        const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
        if (isObjectOrFunction(loc)) {
            base = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        } else {
            base = jsUndefined();
        }
        JS_FreeValue(ctx, loc);
    }
    defer JS_FreeValue(ctx, base);
    if (!jsIsUndefined(base) && !jsIsNull(base) && JS_ToBool(ctx, base) > 0) {
        const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
        defer JS_FreeValue(ctx, url_ctor);
        if (JS_IsFunction(ctx, url_ctor)) {
            let args: [2]JSValue = [raw, base];
            const u = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(u)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return raw;
            }
            defer JS_FreeValue(ctx, u);
            const href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
            if (!jsIsException(href) && !jsIsUndefined(href)) {
                JS_FreeValue(ctx, raw);
                return href;
            }
            JS_FreeValue(ctx, href);
        }
    }
    return raw;
}

@c fn qjs_cite_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "cite", v);
}

@c fn qjs_quote_cite_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireQuoteBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cite_get(ctx, this_val, argc, argv);
}

@c fn qjs_quote_cite_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireQuoteBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cite_set(ctx, this_val, argc, argv);
}

@c fn qjs_mod_cite_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireModBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cite_get(ctx, this_val, argc, argv);
}

@c fn qjs_mod_cite_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireModBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cite_set(ctx, this_val, argc, argv);
}

// ============================================================================
// HTMLOListElement & HTMLLIElement (start, value)
// ============================================================================

@c fn qjs_ol_get_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "ol")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetInt(ctx, this_val, "start", 1);
}

@c fn qjs_ol_set_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "ol")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetInt(ctx, this_val, "start", v);
}

@c fn qjs_li_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "li")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetInt(ctx, this_val, "value", 0);
}

@c fn qjs_li_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "li")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetInt(ctx, this_val, "value", v);
}

// ============================================================================
// HTMLProgressElement & HTMLMeterElement
// ============================================================================

fn parseValidHtmlFloat(s_raw: []const u8): f64? {
    let i: usize = 0;
    while (i < s_raw.len && (s_raw[i] == ' ' || s_raw[i] == '\t' || s_raw[i] == '\n' || s_raw[i] == '\r' || s_raw[i] == 0x0C)) : (i += 1) {}
    if (i >= s_raw.len) return null;
    const start = i;
    if (s_raw[i] == '+' || s_raw[i] == '-') i += 1;
    let int_digits: usize = 0;
    while (i < s_raw.len && s_raw[i] >= '0' && s_raw[i] <= '9') : (i += 1) {
        int_digits += 1;
    }
    let frac_digits: usize = 0;
    if (i < s_raw.len && s_raw[i] == '.') {
        i += 1;
        while (i < s_raw.len && s_raw[i] >= '0' && s_raw[i] <= '9') : (i += 1) {
            frac_digits += 1;
        }
    }
    if (int_digits == 0 && frac_digits == 0) return null;
    let num_end = i;
    if (i < s_raw.len && (s_raw[i] == 'e' || s_raw[i] == 'E')) {
        let ei = i + 1;
        if (ei < s_raw.len && (s_raw[ei] == '+' || s_raw[ei] == '-')) ei += 1;
        let exp_digits: usize = 0;
        while (ei < s_raw.len && s_raw[ei] >= '0' && s_raw[ei] <= '9') : (ei += 1) {
            exp_digits += 1;
        }
        if (exp_digits > 0) {
            num_end = ei;
        }
    }
    const n = std.fmt.parseFloat(f64, s_raw[start..num_end]) catch return null;
    if (!std.math.isFinite(n)) return null;
    return n;
}

fn getAttrValidFloat(ctx: *JSContext, el: JSValue, attr: []const u8): f64? {
    const raw = getElAttr(ctx, el, attr);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return null;
    let buf: [128]u8 = undefined;
    const s = buf[0..jsValToSlice(ctx, raw, buf[0..])];
    return parseValidHtmlFloat(s);
}

fn setDoubleAttr(ctx: *JSContext, el: JSValue, attr: []const u8, val: JSValue, only_positive: bool): JSValue {
    let n: f64 = 0.0;
    if (JS_ToFloat64(ctx, &n, val) < 0) return jsException();
    if (!std.math.isFinite(n)) {
        return webidlThrowTypeError(ctx, "The provided double value is non-finite.");
    }
    if (!only_positive || n > 0.0) {
        const fval = jsFloat(n);
        defer JS_FreeValue(ctx, fval);
        const sval = JS_ToString(ctx, fval);
        defer JS_FreeValue(ctx, sval);
        if (!jsIsException(sval)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, sval, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                setElAttrStr(ctx, el, attr, unsafe { ptr.?[0..len] });
            }
        }
    }
    return jsUndefined();
}

fn progressGetMaxVal(ctx: *JSContext, el: JSValue): f64 {
    if (n := getAttrValidFloat(ctx, el, "max")) {
        if (n > 0.0) return n;
    }
    return 1.0;
}

@c fn qjs_progress_get_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsFloat(progressGetMaxVal(ctx, this_val));
}

@c fn qjs_progress_set_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "max", v, true);
}

@c fn qjs_progress_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!hasElAttr(ctx, this_val, "value")) return jsFloat(0.0);
    if (n := getAttrValidFloat(ctx, this_val, "value")) {
        if (n <= 0.0) return jsFloat(0.0);
        const m = progressGetMaxVal(ctx, this_val);
        return jsFloat(if (n > m) m else n);
    }
    return jsFloat(0.0);
}

@c fn qjs_progress_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "value", v, false);
}

@c fn qjs_progress_get_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!hasElAttr(ctx, this_val, "value")) return jsFloat(-1.0);
    let clamped: f64 = 0.0;
    if (n := getAttrValidFloat(ctx, this_val, "value")) {
        if (n > 0.0) clamped = n;
    }
    const m = progressGetMaxVal(ctx, this_val);
    if (clamped > m) clamped = m;
    return jsFloat(clamped / m);
}

fn clampMeter(v: f64, lo: f64, hi: f64): f64 {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

fn meterGetMinVal(ctx: *JSContext, el: JSValue): f64 {
    if (!hasElAttr(ctx, el, "min")) return 0.0;
    return getAttrValidFloat(ctx, el, "min") ?? 0.0;
}

fn meterGetMaxVal(ctx: *JSContext, el: JSValue): f64 {
    const min_v = meterGetMinVal(ctx, el);
    if (!hasElAttr(ctx, el, "max")) return if (1.0 >= min_v) 1.0 else min_v;
    const raw = getAttrValidFloat(ctx, el, "max") ?? 1.0;
    return if (raw >= min_v) raw else min_v;
}

fn meterGetLowVal(ctx: *JSContext, el: JSValue): f64 {
    const min_v = meterGetMinVal(ctx, el);
    const max_v = meterGetMaxVal(ctx, el);
    if (!hasElAttr(ctx, el, "low")) return min_v;
    if (n := getAttrValidFloat(ctx, el, "low")) {
        return clampMeter(n, min_v, max_v);
    }
    return min_v;
}

@c fn qjs_meter_get_min(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsFloat(meterGetMinVal(ctx, this_val));
}

@c fn qjs_meter_set_min(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "min", v, false);
}

@c fn qjs_meter_get_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsFloat(meterGetMaxVal(ctx, this_val));
}

@c fn qjs_meter_set_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "max", v, false);
}

@c fn qjs_meter_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const min_v = meterGetMinVal(ctx, this_val);
    const max_v = meterGetMaxVal(ctx, this_val);
    if (!hasElAttr(ctx, this_val, "value")) return jsFloat(clampMeter(0.0, min_v, max_v));
    const n = getAttrValidFloat(ctx, this_val, "value") ?? 0.0;
    return jsFloat(clampMeter(n, min_v, max_v));
}

@c fn qjs_meter_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "value", v, false);
}

@c fn qjs_meter_get_low(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsFloat(meterGetLowVal(ctx, this_val));
}

@c fn qjs_meter_set_low(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "low", v, false);
}

@c fn qjs_meter_get_high(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const min_v = meterGetMinVal(ctx, this_val);
    const max_v = meterGetMaxVal(ctx, this_val);
    const low_v = meterGetLowVal(ctx, this_val);
    if (!hasElAttr(ctx, this_val, "high")) return jsFloat(max_v);
    if (n := getAttrValidFloat(ctx, this_val, "high")) {
        const c = clampMeter(n, min_v, max_v);
        return jsFloat(if (c < low_v) low_v else c);
    }
    return jsFloat(max_v);
}

@c fn qjs_meter_set_high(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "high", v, false);
}

@c fn qjs_meter_get_optimum(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const min_v = meterGetMinVal(ctx, this_val);
    const max_v = meterGetMaxVal(ctx, this_val);
    const mid = (min_v + max_v) / 2.0;
    if (!hasElAttr(ctx, this_val, "optimum")) return jsFloat(mid);
    if (n := getAttrValidFloat(ctx, this_val, "optimum")) {
        return jsFloat(clampMeter(n, min_v, max_v));
    }
    return jsFloat(mid);
}

@c fn qjs_meter_set_optimum(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return setDoubleAttr(ctx, this_val, "optimum", v, false);
}

// ============================================================================
// Labelable .labels (HTMLMeterElement & HTMLProgressElement)
// ============================================================================

fn isLabelableControl(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el) || getElNodeType(ctx, el) != 1) return false;
    let buf: [64]u8 = undefined;
    const tag = buf[0..getElLocalLower(ctx, el, buf[0..])];
    if (std.mem.eql(u8, tag, "input")) {
        const attr_t = getElAttr(ctx, el, "type");
        defer JS_FreeValue(ctx, attr_t);
        if (!jsIsNull(attr_t) && !jsIsUndefined(attr_t)) {
            let tbuf: [32]u8 = undefined;
            let lbuf: [32]u8 = undefined;
            const ts = asciiLowerSlice(tbuf[0..jsValToSlice(ctx, attr_t, tbuf[0..])], lbuf[0..]);
            return !std.mem.eql(u8, ts, "hidden");
        }
        return true;
    }
    return std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "meter") ||
        std.mem.eql(u8, tag, "output") ||
        std.mem.eql(u8, tag, "progress");
}

fn findFirstLabelableDescendant(ctx: *JSContext, node: JSValue): JSValue {
    if (!isObjectOrFunction(node)) return jsNull();
    let kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    }
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (isObjectOrFunction(ch) && getElNodeType(ctx, ch) == 1) {
            if (isLabelableControl(ctx, ch)) return ch;
            const sub = findFirstLabelableDescendant(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (!jsIsNull(sub)) return sub;
        } else {
            JS_FreeValue(ctx, ch);
        }
    }
    return jsNull();
}

fn findByIdFallback(ctx: *JSContext, node: JSValue, target_id: []const u8): JSValue {
    if (!isObjectOrFunction(node)) return jsNull();
    if (getElNodeType(ctx, node) == 1) {
        const nid = getElAttr(ctx, node, "id");
        defer JS_FreeValue(ctx, nid);
        if (!jsIsNull(nid) && !jsIsUndefined(nid)) {
            let ibuf: [128]u8 = undefined;
            if (std.mem.eql(u8, ibuf[0..jsValToSlice(ctx, nid, ibuf[0..])], target_id)) {
                return JS_DupValue(ctx, node);
            }
        }
    }
    let kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    }
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    if (len > 0) {
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            const found = findByIdFallback(ctx, ch, target_id);
            JS_FreeValue(ctx, ch);
            if (!jsIsNull(found)) return found;
        }
    } else {
        let c = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
        while (isObjectOrFunction(c)) {
            const found = findByIdFallback(ctx, c, target_id);
            if (!jsIsNull(found)) {
                JS_FreeValue(ctx, c);
                return found;
            }
            const nxt = unsafe { JS_GetPropertyStr(ctx, c, "nextSibling") };
            JS_FreeValue(ctx, c);
            c = nxt;
        }
        JS_FreeValue(ctx, c);
    }
    return jsNull();
}

fn getLabelControl(ctx: *JSContext, label_el: JSValue): JSValue {
    if (!isObjectOrFunction(label_el)) return jsNull();
    if (hasElAttr(ctx, label_el, "for")) {
        const for_id = getElAttr(ctx, label_el, "for");
        defer JS_FreeValue(ctx, for_id);
        let fbuf: [128]u8 = undefined;
        const fstr = fbuf[0..jsValToSlice(ctx, for_id, fbuf[0..])];
        if (fstr.len == 0) return jsNull();
        const root = callMethod0(ctx, label_el, "getRootNode");
        defer JS_FreeValue(ctx, root);
        if (!isObjectOrFunction(root)) return jsNull();
        let el = callMethod1(ctx, root, "getElementById", for_id);
        if (jsIsNull(el) || jsIsUndefined(el)) {
            JS_FreeValue(ctx, el);
            el = findByIdFallback(ctx, root, fstr);
        }
        if (isLabelableControl(ctx, el)) return el;
        JS_FreeValue(ctx, el);
        return jsNull();
    }
    return findFirstLabelableDescendant(ctx, label_el);
}

fn walkLabelsRecursive(ctx: *JSContext, node: JSValue, control: JSValue, out: JSValue, out_idx: *u32) {
    if (!isObjectOrFunction(node)) return;
    if (getElNodeType(ctx, node) == 1) {
        let buf: [64]u8 = undefined;
        if (std.mem.eql(u8, buf[0..getElLocalLower(ctx, node, buf[0..])], "label")) {
            const lc = getLabelControl(ctx, node);
            const is_match = isSameJsObject(ctx, lc, control);
            JS_FreeValue(ctx, lc);
            if (is_match) {
                const dup = JS_DupValue(ctx, node);
                pushJsArray(ctx, out, out_idx, dup);
            }
        }
    }
    let kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    }
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    if (len > 0) {
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            walkLabelsRecursive(ctx, ch, control, out, out_idx);
            JS_FreeValue(ctx, ch);
        }
    } else {
        let c = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
        while (isObjectOrFunction(c)) {
            walkLabelsRecursive(ctx, c, control, out, out_idx);
            const nxt = unsafe { JS_GetPropertyStr(ctx, c, "nextSibling") };
            JS_FreeValue(ctx, c);
            c = nxt;
        }
        JS_FreeValue(ctx, c);
    }
}

@c fn qjs_labels_source(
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
    const control = unsafe { func_data[0] };
    const out = JS_NewArray(ctx);
    if (!isLabelableControl(ctx, control)) return out;
    const root = callMethod0(ctx, control, "getRootNode");
    defer JS_FreeValue(ctx, root);
    if (!isObjectOrFunction(root)) return out;
    let out_idx: u32 = 0;
    walkLabelsRecursive(ctx, root, control, out, &out_idx);
    return out;
}

@c fn qjs_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (rs := getRealmState(ctx)) {
        if (isObjectOrFunction(rs.labels_cache)) {
            const cached = callMethod1(ctx, rs.labels_cache, "get", this_val);
            if (!jsIsUndefined(cached) && !jsIsNull(cached) && !jsIsException(cached)) {
                return cached;
            }
            JS_FreeValue(ctx, cached);
            const nl = makeLiveNodeList(ctx, this_val, qjs_labels_source);
            if (!jsIsException(nl)) {
                const s = callMethod2(ctx, rs.labels_cache, "set", this_val, nl);
                JS_FreeValue(ctx, s);
            }
            return nl;
        }
    }
    return makeLiveNodeList(ctx, this_val, qjs_labels_source);
}

@c fn qjs_meter_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "meter")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_get_labels(ctx, this_val, argc, argv);
}

@c fn qjs_progress_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b1RequireLocalBrand(ctx, this_val, "progress")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_get_labels(ctx, this_val, argc, argv);
}

// ============================================================================
// Class Registration Helper
// ============================================================================

@c fn qjs_html_batch1_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn initBatch1Class(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid: *u32,
    name: [*:0]const u8,
    name_slice: []const u8,
    html_el_ctor: JSValue,
    html_el_proto: JSValue,
): JSValue {
    if (cid.* == 0) {
        * = JS_NewClassID(rt, cid);
    }
    let class_def = JSClassDef {
        class_name: name,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid.*, &class_def);
    webidlRegisterDescriptor(cid.*, 0, name_slice);

    const proto = JS_NewObject(ctx);
    if (isObjectOrFunction(html_el_proto)) {
        * = JS_SetPrototype(ctx, proto, html_el_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_slice);

    JS_SetClassProto(ctx, cid.*, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_batch1_ctor, name, 0, JS_CFUNC_constructor, 0) };
    if (isObjectOrFunction(html_el_ctor)) {
        * = JS_SetPrototype(ctx, ctor, html_el_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, ctor, JS_PROP_C_W_E); }
    return proto;
}

// ============================================================================
// Public Entry Point
// ============================================================================

fn registerHtmlClassesBatch1Impl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 0. Realm state for labels WeakMap cache
    if (g_batch1_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_batch1_realm_state_class_id);
    }
    let state_def = JSClassDef {
        class_name: "__CapsurfBatch1RealmState",
        finalizer: qjs_batch1_realm_state_finalizer,
        gc_mark: qjs_batch1_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_batch1_realm_state_class_id, &state_def);
    // QuickJS GC opaque state lifetime is owned by qjs_batch1_realm_state_finalizer.
    const rs = unsafe { std.heap.c_allocator.create(Batch1RealmState) } catch null;
    if (state_ptr := rs) {
        state_ptr.* = Batch1RealmState{
            labels_cache: jsNewGlobalInstance(ctx, "WeakMap"),
        };
        const holder = JS_NewObjectClass(ctx, g_batch1_realm_state_class_id);
        if (!jsIsUndefined(holder) && !jsIsException(holder)) {
            * = unsafe { JS_SetOpaque(holder, @ptrCast(state_ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_batch1_realm_state", holder, 0); }
        } else {
            JS_FreeValue(ctx, state_ptr.labels_cache);
            unsafe { std.heap.c_allocator.destroy(state_ptr); }
        }
    }

    // Resolve HTMLElement & HTMLElement.prototype
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    let html_el_proto = jsUndefined();
    if (!jsIsUndefined(html_el_ctor) && !jsIsNull(html_el_ctor)) {
        html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
    } else {
        const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
        if (!jsIsUndefined(el_ctor) && !jsIsNull(el_ctor)) {
            html_el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        }
        JS_FreeValue(ctx, el_ctor);
    }
    defer JS_FreeValue(ctx, html_el_proto);

    // 1. HTMLTableElement
    const tbl_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_element_class_id, "HTMLTableElement", "HTMLTableElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, tbl_proto);
    webidlDefineGetterSetter(ctx, tbl_proto, "caption", qjs_table_get_caption, qjs_table_set_caption);
    webidlDefineGetterSetter(ctx, tbl_proto, "tHead", qjs_table_get_thead, qjs_table_set_thead);
    webidlDefineGetterSetter(ctx, tbl_proto, "tFoot", qjs_table_get_tfoot, qjs_table_set_tfoot);
    webidlDefineGetterSetter(ctx, tbl_proto, "tBodies", qjs_table_get_tbodies, null);
    webidlDefineGetterSetter(ctx, tbl_proto, "rows", qjs_table_get_rows, null);
    webidlDefineMethod(ctx, tbl_proto, "createTHead", qjs_table_create_thead, 0);
    webidlDefineMethod(ctx, tbl_proto, "deleteTHead", qjs_table_delete_thead, 0);
    webidlDefineMethod(ctx, tbl_proto, "createTFoot", qjs_table_create_tfoot, 0);
    webidlDefineMethod(ctx, tbl_proto, "deleteTFoot", qjs_table_delete_tfoot, 0);
    webidlDefineMethod(ctx, tbl_proto, "createTBody", qjs_table_create_tbody, 0);
    webidlDefineMethod(ctx, tbl_proto, "createCaption", qjs_table_create_caption, 0);
    webidlDefineMethod(ctx, tbl_proto, "deleteCaption", qjs_table_delete_caption, 0);
    webidlDefineMethod(ctx, tbl_proto, "insertRow", qjs_table_insert_row, 0);
    webidlDefineMethod(ctx, tbl_proto, "deleteRow", qjs_table_delete_row, 1);
    defineReflectStrTable(ctx, tbl_proto, "align", 0);
    defineReflectStrTable(ctx, tbl_proto, "border", 1);
    defineReflectStrTable(ctx, tbl_proto, "frame", 2);
    defineReflectStrTable(ctx, tbl_proto, "rules", 3);
    defineReflectStrTable(ctx, tbl_proto, "summary", 4);
    defineReflectStrTable(ctx, tbl_proto, "width", 5);
    defineReflectStrTable(ctx, tbl_proto, "bgColor", 6);
    defineReflectStrTable(ctx, tbl_proto, "cellPadding", 7);
    defineReflectStrTable(ctx, tbl_proto, "cellSpacing", 8);

    // 2. HTMLTableSectionElement
    const sec_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_section_element_class_id, "HTMLTableSectionElement", "HTMLTableSectionElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, sec_proto);
    webidlDefineGetterSetter(ctx, sec_proto, "rows", qjs_section_get_rows, null);
    webidlDefineMethod(ctx, sec_proto, "insertRow", qjs_section_insert_row, 0);
    webidlDefineMethod(ctx, sec_proto, "deleteRow", qjs_section_delete_row, 1);
    defineReflectStrBranded(ctx, sec_proto, "align", 0, 2);
    defineReflectStrBranded(ctx, sec_proto, "ch", 9, 2);
    defineReflectStrBranded(ctx, sec_proto, "chOff", 10, 2);
    defineReflectStrBranded(ctx, sec_proto, "vAlign", 11, 2);

    // 3. HTMLTableRowElement
    const row_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_row_element_class_id, "HTMLTableRowElement", "HTMLTableRowElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, row_proto);
    webidlDefineGetterSetter(ctx, row_proto, "rowIndex", qjs_row_get_row_index, null);
    webidlDefineGetterSetter(ctx, row_proto, "sectionRowIndex", qjs_row_get_section_row_index, null);
    webidlDefineGetterSetter(ctx, row_proto, "cells", qjs_row_get_cells, null);
    webidlDefineMethod(ctx, row_proto, "insertCell", qjs_row_insert_cell, 0);
    webidlDefineMethod(ctx, row_proto, "deleteCell", qjs_row_delete_cell, 1);
    defineReflectStrBranded(ctx, row_proto, "align", 0, 3);
    defineReflectStrBranded(ctx, row_proto, "ch", 9, 3);
    defineReflectStrBranded(ctx, row_proto, "chOff", 10, 3);
    defineReflectStrBranded(ctx, row_proto, "vAlign", 11, 3);
    defineReflectStrBranded(ctx, row_proto, "bgColor", 6, 3);

    // 4. HTMLTableCellElement
    const cell_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_cell_element_class_id, "HTMLTableCellElement", "HTMLTableCellElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, cell_proto);
    webidlDefineGetterSetter(ctx, cell_proto, "colSpan", qjs_cell_get_col_span, qjs_cell_set_col_span);
    webidlDefineGetterSetter(ctx, cell_proto, "rowSpan", qjs_cell_get_row_span, qjs_cell_set_row_span);
    webidlDefineGetterSetter(ctx, cell_proto, "cellIndex", qjs_cell_get_cell_index, null);
    defineReflectStrBranded(ctx, cell_proto, "abbr", 12, 4);
    defineReflectStrBranded(ctx, cell_proto, "scope", 13, 4);
    defineReflectStrBranded(ctx, cell_proto, "headers", 14, 4);
    defineReflectStrBranded(ctx, cell_proto, "align", 0, 4);
    defineReflectStrBranded(ctx, cell_proto, "axis", 15, 4);
    defineReflectStrBranded(ctx, cell_proto, "bgColor", 6, 4);
    defineReflectStrBranded(ctx, cell_proto, "ch", 9, 4);
    defineReflectStrBranded(ctx, cell_proto, "chOff", 10, 4);
    defineReflectStrBranded(ctx, cell_proto, "height", 16, 4);
    defineReflectBoolBranded(ctx, cell_proto, "noWrap", 0, 4);
    defineReflectStrBranded(ctx, cell_proto, "vAlign", 11, 4);
    defineReflectStrBranded(ctx, cell_proto, "width", 5, 4);

    // 5. HTMLTableColElement
    const col_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_col_element_class_id, "HTMLTableColElement", "HTMLTableColElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, col_proto);
    webidlDefineGetterSetter(ctx, col_proto, "span", qjs_col_get_span, qjs_col_set_span);
    defineReflectStrBranded(ctx, col_proto, "align", 0, 5);
    defineReflectStrBranded(ctx, col_proto, "ch", 9, 5);
    defineReflectStrBranded(ctx, col_proto, "chOff", 10, 5);
    defineReflectStrBranded(ctx, col_proto, "vAlign", 11, 5);
    defineReflectStrBranded(ctx, col_proto, "width", 5, 5);

    // 6. HTMLTableCaptionElement
    const cap_proto = initBatch1Class(ctx, rt, global_obj, &g_html_table_caption_element_class_id, "HTMLTableCaptionElement", "HTMLTableCaptionElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, cap_proto);
    defineReflectStrBranded(ctx, cap_proto, "align", 0, 12);

    // 7. HTMLQuoteElement
    const quote_proto = initBatch1Class(ctx, rt, global_obj, &g_html_quote_element_class_id, "HTMLQuoteElement", "HTMLQuoteElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, quote_proto);
    webidlDefineGetterSetter(ctx, quote_proto, "cite", qjs_quote_cite_get, qjs_quote_cite_set);

    // 8. HTMLModElement
    const mod_proto = initBatch1Class(ctx, rt, global_obj, &g_html_mod_element_class_id, "HTMLModElement", "HTMLModElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, mod_proto);
    webidlDefineGetterSetter(ctx, mod_proto, "cite", qjs_mod_cite_get, qjs_mod_cite_set);
    defineReflectStrBranded(ctx, mod_proto, "dateTime", 17, 7);

    // 9. HTMLTimeElement
    const time_proto = initBatch1Class(ctx, rt, global_obj, &g_html_time_element_class_id, "HTMLTimeElement", "HTMLTimeElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, time_proto);
    defineReflectStrBranded(ctx, time_proto, "dateTime", 17, 8);

    // 10. HTMLOListElement
    const ol_proto = initBatch1Class(ctx, rt, global_obj, &g_html_olist_element_class_id, "HTMLOListElement", "HTMLOListElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, ol_proto);
    defineReflectBoolBranded(ctx, ol_proto, "reversed", 1, 9);
    webidlDefineGetterSetter(ctx, ol_proto, "start", qjs_ol_get_start, qjs_ol_set_start);
    defineReflectStrBranded(ctx, ol_proto, "type", 18, 9);
    defineReflectBoolBranded(ctx, ol_proto, "compact", 2, 9);

    // 11. HTMLUListElement
    const ul_proto = initBatch1Class(ctx, rt, global_obj, &g_html_ulist_element_class_id, "HTMLUListElement", "HTMLUListElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, ul_proto);
    defineReflectBoolBranded(ctx, ul_proto, "compact", 2, 10);
    defineReflectStrBranded(ctx, ul_proto, "type", 18, 10);

    // 12. HTMLLIElement
    const li_proto = initBatch1Class(ctx, rt, global_obj, &g_html_li_element_class_id, "HTMLLIElement", "HTMLLIElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, li_proto);
    webidlDefineGetterSetter(ctx, li_proto, "value", qjs_li_get_value, qjs_li_set_value);
    defineReflectStrBranded(ctx, li_proto, "type", 18, 11);

    // 13. HTMLMeterElement
    const meter_proto = initBatch1Class(ctx, rt, global_obj, &g_html_meter_element_class_id, "HTMLMeterElement", "HTMLMeterElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, meter_proto);
    webidlDefineGetterSetter(ctx, meter_proto, "value", qjs_meter_get_value, qjs_meter_set_value);
    webidlDefineGetterSetter(ctx, meter_proto, "min", qjs_meter_get_min, qjs_meter_set_min);
    webidlDefineGetterSetter(ctx, meter_proto, "max", qjs_meter_get_max, qjs_meter_set_max);
    webidlDefineGetterSetter(ctx, meter_proto, "low", qjs_meter_get_low, qjs_meter_set_low);
    webidlDefineGetterSetter(ctx, meter_proto, "high", qjs_meter_get_high, qjs_meter_set_high);
    webidlDefineGetterSetter(ctx, meter_proto, "optimum", qjs_meter_get_optimum, qjs_meter_set_optimum);
    webidlDefineGetterSetter(ctx, meter_proto, "labels", qjs_meter_get_labels, null);

    // 14. HTMLProgressElement
    const prog_proto = initBatch1Class(ctx, rt, global_obj, &g_html_progress_element_class_id, "HTMLProgressElement", "HTMLProgressElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, prog_proto);
    webidlDefineGetterSetter(ctx, prog_proto, "value", qjs_progress_get_value, qjs_progress_set_value);
    webidlDefineGetterSetter(ctx, prog_proto, "max", qjs_progress_get_max, qjs_progress_set_max);
    webidlDefineGetterSetter(ctx, prog_proto, "position", qjs_progress_get_position, null);
    webidlDefineGetterSetter(ctx, prog_proto, "labels", qjs_progress_get_labels, null);

    // 15. HTMLGeolocationElement
    const geo_proto = initBatch1Class(ctx, rt, global_obj, &g_html_geolocation_element_class_id, "HTMLGeolocationElement", "HTMLGeolocationElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, geo_proto);
    definePermConst(ctx, geo_proto, "position", 0, 0, qjs_perm_const_get);
    definePermConst(ctx, geo_proto, "error", 0, 0, qjs_perm_const_get);
    defineReflectBoolBranded(ctx, geo_proto, "autolocate", 3, 13);
    defineReflectBoolBranded(ctx, geo_proto, "watch", 4, 13);
    definePermEventHandler(ctx, geo_proto, "onlocation", 0);
    // InPagePermissionMixin
    definePermConst(ctx, geo_proto, "isValid", 0, 1, qjs_perm_const_get);
    definePermConst(ctx, geo_proto, "invalidReason", 0, 2, qjs_perm_const_get);
    definePermConst(ctx, geo_proto, "initialPermissionStatus", 0, 3, qjs_perm_const_get);
    definePermConst(ctx, geo_proto, "permissionStatus", 0, 3, qjs_perm_const_get);
    definePermEventHandler(ctx, geo_proto, "onpromptaction", 1);
    definePermEventHandler(ctx, geo_proto, "onpromptdismiss", 2);
    definePermEventHandler(ctx, geo_proto, "onvalidationstatuschange", 3);

    // 16. HTMLUserMediaElement
    const um_proto = initBatch1Class(ctx, rt, global_obj, &g_html_usermedia_element_class_id, "HTMLUserMediaElement", "HTMLUserMediaElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, um_proto);
    definePermEventHandler(ctx, um_proto, "onstream", 4);
    definePermEventHandler(ctx, um_proto, "oncancel", 5);
    definePermEventHandler(ctx, um_proto, "onerror", 6);
    definePermConst(ctx, um_proto, "stream", 1, 0, qjs_perm_const_get);
    definePermConst(ctx, um_proto, "error", 1, 0, qjs_perm_const_get);
    webidlDefineMethod(ctx, um_proto, "setConstraints", qjs_perm_noop_undef, 0);
}

fn permEvKey(idx: i32): [*:0]const u8 {
    if (idx == 0) return "__ev_onlocation";
    if (idx == 1) return "__ev_onpromptaction";
    if (idx == 2) return "__ev_onpromptdismiss";
    if (idx == 3) return "__ev_onvalidationstatuschange";
    if (idx == 4) return "__ev_onstream";
    if (idx == 5) return "__ev_oncancel";
    return "__ev_onerror";
}

fn permIsTag(ctx: *JSContext, this_val: JSValue, is_usermedia: bool): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const loc = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(loc)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, loc);
    if (jsIsNull(loc) || jsIsUndefined(loc)) return false;
    let buf: [32]u8 = undefined;
    const s = buf[0..jsValToSlice(ctx, loc, buf[0..])];
    const expected = if (is_usermedia) "usermedia" else "geolocation";
    return std.ascii.eqlIgnoreCase(s, expected);
}

@c fn qjs_perm_const_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const is_um = (magic & 16) != 0;
    const kind = magic & 15;
    if (!permIsTag(ctx, this_val, is_um)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (kind == 1) return jsBool(false);
    if (kind == 2) return jsNewString(ctx, "");
    if (kind == 3) return jsNewString(ctx, "prompt");
    return jsNull();
}

@c fn qjs_perm_noop_undef(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!permIsTag(ctx, this_val, true)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

fn definePermConst(
    ctx: *JSContext,
    proto: JSValue,
    js_name: [*:0]const u8,
    owner_kind: i32,
    val_kind: i32,
    getter: *const fn (ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!) callconv(.c): JSValue,
) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (owner_kind * 16) | val_kind;
    const g = unsafe { JS_NewCFunctionData2(ctx, getter, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, jsUndefined(), JS_PROP_C_W_E);
}

@c fn qjs_perm_ev_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!permIsTag(ctx, this_val, magic >= 4)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (magic < 0 || magic > 6) return jsNull();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, permEvKey(magic)) };
    if (jsIsUndefined(v)) return jsNull();
    return v;
}

@c fn qjs_perm_ev_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!permIsTag(ctx, this_val, magic >= 4)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (magic < 0 || magic > 6) return jsUndefined();
    const key = permEvKey(magic);
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, v)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, JS_DupValue(ctx, v), JS_PROP_CONFIGURABLE | JS_PROP_C_W_E); }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_C_W_E); }
    }
    return jsUndefined();
}

fn definePermEventHandler(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, ev_idx: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_perm_ev_get, js_name, 0, ev_idx, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_perm_ev_set, js_name, 1, ev_idx, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

@c fn qjs_register_html_classes_batch1(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    registerHtmlClassesBatch1Impl(ctx, rt, g);
    return jsBool(true);
}

pub fn registerHtmlClassesBatch1(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_classes_batch1", qjs_register_html_classes_batch1, 0);
}
