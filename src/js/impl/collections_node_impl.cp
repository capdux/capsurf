// src/js/impl/collections_node_impl.cp
// Native CP implementation for HTMLCollection, HTMLFormControlsCollection,
// RadioNodeList, HTMLOptionsCollection, HTMLAllCollection, and NodeList.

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
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetPrototype,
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
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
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
    JS_ToFloat64,
    JS_GetException,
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

@c {
    fn JS_SetPropertyValue(ctx: *JSContext, this_obj: JSValue, prop: JSValue, val: JSValue, flags: i32): i32;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsSameValue(ctx: *JSContext, op1: JSValue, op2: JSValue): bool;
    fn JS_DupAtom(ctx: *JSContext, v: u32): u32;
}

pub let g_html_collection_class_id: u32 = 0;
pub let g_html_form_controls_class_id: u32 = 0;
pub let g_radio_node_list_class_id: u32 = 0;
pub let g_html_options_collection_class_id: u32 = 0;
pub let g_html_all_collection_class_id: u32 = 0;
pub let g_node_list_class_id: u32 = 0;

struct CollectionData {
    source: JSValue;
    owner: JSValue;
    filter_key: ([]u8)?;
    expandos: JSValue;
}

// ============================================================================
// Memory & String Helpers
// ============================================================================

fn dupSliceAlloc(s: []const u8): []u8 {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    // Owned byte buffer transferred to C-heap opaque struct / seen_keys cleanup boundary.
    let buf = OwnedBytes.fromSlice(std.heap.c_allocator, s) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    return buf.toOwnedSlice() catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn freeSliceAlloc(s: []u8) {
    if (s.len > 0) {
        // Frees owned slice previously returned by dupSliceAlloc / OwnedBytes.toOwnedSlice.
        unsafe {
            std.heap.c_allocator.free(s);
        }
    }
}

fn freeOptSliceAlloc(opt: ([]u8)?) {
    if (s := opt) {
        freeSliceAlloc(s);
    }
}

fn jsValToSliceAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    return dupSliceAlloc(unsafe { cstr.?[0..len] });
}

fn jsValSame(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn parseArrayIndexSlice(s: []const u8): usize? {
    if (s.len == 0) return null;
    if (s.len > 1 && s[0] == '0') return null;
    for (c of s) {
        if (c < '0' || c > '9') return null;
    }
    const val = std.fmt.parseInt(u64, s, 10) catch return null;
    if (val >= 4294967295) return null;
    return @as(usize, @intCast(val));
}

fn newAtomFromSlice(ctx: *JSContext, s: []const u8): u32 {
    if (s.len < 256) {
        let buf: [256]u8 = [0; 256];
        @memcpy(buf[0..s.len], s);
        buf[s.len] = 0;
        return unsafe { JS_NewAtom(ctx, @ptrCast(&buf)) };
    }
    let ob = OwnedBytes.init(std.heap.c_allocator);
    ob.appendSlice(s) catch return 0;
    ob.appendByte(0) catch return 0;
    return unsafe { JS_NewAtom(ctx, @ptrCast(ob.asSlice().ptr)) };
}

fn asciiLowerEql(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (std.ascii.toLower(a[i]) != std.ascii.toLower(b[i])) return false;
    }
    return true;
}

// ============================================================================
// Common CollectionData Finalizer & GC Mark
// ============================================================================

fn freeCollectionData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        const data = unsafe { @as(*CollectionData, @ptrCast(p)) };
        JS_FreeValueRT(rt, data.source);
        JS_FreeValueRT(rt, data.owner);
        JS_FreeValueRT(rt, data.expandos);
        freeOptSliceAlloc(data.filter_key);
        // QuickJS GC finalizer owns freeing the heap-allocated CollectionData opaque struct.
        unsafe {
            std.heap.c_allocator.destroy(data);
        }
    }
}

fn markCollectionData(rt: *JSRuntime, ptr: *!?, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (p := ptr) {
        const data = unsafe { @as(*CollectionData, @ptrCast(p)) };
        JS_MarkValue(rt, data.source, mark_func);
        JS_MarkValue(rt, data.owner, mark_func);
        JS_MarkValue(rt, data.expandos, mark_func);
    }
}

@c fn qjs_hc_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_html_collection_class_id));
}
@c fn qjs_hc_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_html_collection_class_id), mark_func);
}

@c fn qjs_fcc_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_html_form_controls_class_id));
}
@c fn qjs_fcc_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_html_form_controls_class_id), mark_func);
}

@c fn qjs_rnl_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_radio_node_list_class_id));
}
@c fn qjs_rnl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_radio_node_list_class_id), mark_func);
}

@c fn qjs_hoc_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_html_options_collection_class_id));
}
@c fn qjs_hoc_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_html_options_collection_class_id), mark_func);
}

@c fn qjs_all_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_html_all_collection_class_id));
}
@c fn qjs_all_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_html_all_collection_class_id), mark_func);
}

@c fn qjs_nl_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCollectionData(rt, JS_GetOpaque(val, g_node_list_class_id));
}
@c fn qjs_nl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    markCollectionData(rt, JS_GetOpaque(val, g_node_list_class_id), mark_func);
}

// ============================================================================
// DOM & List Inspection Helpers
// ============================================================================

fn isHtmlNsElement(ctx: *JSContext, el: JSValue): bool {
    if (jsIsNull(el) || jsIsUndefined(el)) return true;
    const ns_val = unsafe { JS_GetPropertyStr(ctx, el, "namespaceURI") };
    defer JS_FreeValue(ctx, ns_val);
    if (jsIsUndefined(ns_val)) return true;
    if (jsIsNull(ns_val) || jsIsException(ns_val)) return false;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, ns_val, 0);
    if (cstr == null) return false;
    defer JS_FreeCString(ctx, cstr);
    const ns = unsafe { cstr.?[0..len] };
    return std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
}

fn getElAttrOrPropAlloc(ctx: *JSContext, el: JSValue, prop_name: [*c]const u8): ([]u8)? {
    const pv = JS_GetPropertyStr(ctx, el, prop_name);
    if (!jsIsException(pv) && !jsIsUndefined(pv) && !jsIsNull(pv)) {
        if (s := jsValToSliceAlloc(ctx, pv)) {
            JS_FreeValue(ctx, pv);
            if (s.len > 0) return s;
            freeSliceAlloc(s);
        } else {
            JS_FreeValue(ctx, pv);
        }
    } else {
        JS_FreeValue(ctx, pv);
    }

    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const arg_str = unsafe { std.mem.span(prop_name) };
        let args: [1]JSValue = [jsNewString(ctx, arg_str)];
        const av = JS_Call(ctx, get_attr, el, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, args[0]);
        if (!jsIsException(av) && !jsIsNull(av) && !jsIsUndefined(av)) {
            const s = jsValToSliceAlloc(ctx, av);
            JS_FreeValue(ctx, av);
            if (sv := s) {
                if (sv.len > 0) return sv;
                freeSliceAlloc(sv);
            }
        } else {
            JS_FreeValue(ctx, av);
        }
    }
    return null;
}

fn getElIdAlloc(ctx: *JSContext, el: JSValue): ([]u8)? {
    return getElAttrOrPropAlloc(ctx, el, "id");
}

fn getElNameAlloc(ctx: *JSContext, el: JSValue): ([]u8)? {
    return getElAttrOrPropAlloc(ctx, el, "name");
}

fn getListLength(ctx: *JSContext, list: JSValue): u32 {
    if (jsIsNull(list) || jsIsUndefined(list)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, list, "length") };
    defer JS_FreeValue(ctx, lv);
    if (jsIsException(lv) || jsIsUndefined(lv) || jsIsNull(lv)) return 0;
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) return 0;
    if (n < 0) return 0;
    return @as(u32, @intCast(n));
}

fn evalSourceList(ctx: *JSContext, source: JSValue): JSValue {
    if (JS_IsFunction(ctx, source)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = JS_Call(ctx, source, jsUndefined(), 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(res)) return res;
        if (jsIsNull(res) || jsIsUndefined(res)) {
            JS_FreeValue(ctx, res);
            return JS_NewArray(ctx);
        }
        return res;
    }
    if (jsIsNull(source) || jsIsUndefined(source)) {
        return JS_NewArray(ctx);
    }
    return JS_DupValue(ctx, source);
}

fn upgradeIfPossible(ctx: *JSContext, el: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const up = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
    defer JS_FreeValue(ctx, up);
    if (JS_IsFunction(ctx, up)) {
        let args: [1]JSValue = [el];
        const res = JS_Call(ctx, up, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(res) && !jsIsNull(res) && !jsIsUndefined(res)) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return JS_DupValue(ctx, el);
}

// ============================================================================
// Select Options & Document All Walkers
// ============================================================================

fn collectSelectOptionsRecursive(ctx: *JSContext, node: JSValue, in_optgroup: bool, out: JSValue, out_len: *u32) {
    if (jsIsNull(node) || jsIsUndefined(node)) return;

    const children_arr = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    if (JS_IsArray(children_arr)) {
        const n = getListLength(ctx, children_arr);
        let i: u32 = 0;
        while (i < n) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, children_arr, i);
            if (!jsIsNull(c) && !jsIsUndefined(c)) {
                const nt_val = unsafe { JS_GetPropertyStr(ctx, c, "nodeType") };
                let nt: i32 = 0;
                * = JS_ToInt32(ctx, &nt, nt_val);
                JS_FreeValue(ctx, nt_val);
                if (nt == 1) {
                    const tag_val = unsafe { JS_GetPropertyStr(ctx, c, "tagName") };
                    const tag_opt = jsValToSliceAlloc(ctx, tag_val);
                    JS_FreeValue(ctx, tag_val);
                    if (tag := tag_opt) {
                        if (asciiLowerEql(tag, "option")) {
                            const up_el = upgradeIfPossible(ctx, c);
                            * = JS_SetPropertyUint32(ctx, out, out_len.*, up_el);
                            out_len.* += 1;
                        } else if (asciiLowerEql(tag, "select") || asciiLowerEql(tag, "hr") || asciiLowerEql(tag, "datalist")) {
                            // stop subtree
                        } else if (asciiLowerEql(tag, "optgroup")) {
                            if (!in_optgroup) collectSelectOptionsRecursive(ctx, c, true, out, out_len);
                        } else {
                            collectSelectOptionsRecursive(ctx, c, in_optgroup, out, out_len);
                        }
                        freeSliceAlloc(tag);
                    }
                }
            }
            JS_FreeValue(ctx, c);
        }
        JS_FreeValue(ctx, children_arr);
        return;
    }
    JS_FreeValue(ctx, children_arr);

    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (!jsIsNull(child) && !jsIsUndefined(child) && !jsIsException(child)) {
        const nt_val = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_val);
        JS_FreeValue(ctx, nt_val);
        if (nt == 1) {
            const tag_val = unsafe { JS_GetPropertyStr(ctx, child, "tagName") };
            const tag_opt = jsValToSliceAlloc(ctx, tag_val);
            JS_FreeValue(ctx, tag_val);
            if (tag := tag_opt) {
                if (asciiLowerEql(tag, "option")) {
                    const up_el = upgradeIfPossible(ctx, child);
                    * = JS_SetPropertyUint32(ctx, out, out_len.*, up_el);
                    out_len.* += 1;
                } else if (asciiLowerEql(tag, "select") || asciiLowerEql(tag, "hr") || asciiLowerEql(tag, "datalist")) {
                    // stop subtree
                } else if (asciiLowerEql(tag, "optgroup")) {
                    if (!in_optgroup) collectSelectOptionsRecursive(ctx, child, true, out, out_len);
                } else {
                    collectSelectOptionsRecursive(ctx, child, in_optgroup, out, out_len);
                }
                freeSliceAlloc(tag);
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn getSelectOptionsArray(ctx: *JSContext, select_el: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    let out_len: u32 = 0;
    collectSelectOptionsRecursive(ctx, select_el, false, out, &out_len);
    return out;
}

fn collectAllDocElementsRecursive(ctx: *JSContext, node: JSValue, out: JSValue, out_len: *u32) {
    if (jsIsNull(node) || jsIsUndefined(node)) return;
    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (!jsIsNull(child) && !jsIsUndefined(child) && !jsIsException(child)) {
        const nt_val = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_val);
        JS_FreeValue(ctx, nt_val);
        if (nt == 1) {
            const up_el = upgradeIfPossible(ctx, child);
            * = JS_SetPropertyUint32(ctx, out, out_len.*, up_el);
            out_len.* += 1;
            collectAllDocElementsRecursive(ctx, child, out, out_len);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn getAllDocElementsArray(ctx: *JSContext, doc: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    let out_len: u32 = 0;
    collectAllDocElementsRecursive(ctx, doc, out, &out_len);
    return out;
}

// ============================================================================
// Named Item Helpers
// ============================================================================

fn findNamedItemInList(ctx: *JSContext, list: JSValue, key: []const u8): JSValue {
    if (key.len == 0) return jsNull();
    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!jsIsNull(el) && !jsIsUndefined(el)) {
            if (id_s := getElIdAlloc(ctx, el)) {
                const eq = std.mem.eql(u8, id_s, key);
                freeSliceAlloc(id_s);
                if (eq) return el;
            }
        }
        JS_FreeValue(ctx, el);
    }
    i = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!jsIsNull(el) && !jsIsUndefined(el) && isHtmlNsElement(ctx, el)) {
            if (nm_s := getElNameAlloc(ctx, el)) {
                const eq = std.mem.eql(u8, nm_s, key);
                freeSliceAlloc(nm_s);
                if (eq) return el;
            }
        }
        JS_FreeValue(ctx, el);
    }
    return jsNull();
}

fn elementMatchesKey(ctx: *JSContext, el: JSValue, key: []const u8): bool {
    if (id_s := getElIdAlloc(ctx, el)) {
        const eq = std.mem.eql(u8, id_s, key);
        freeSliceAlloc(id_s);
        if (eq) return true;
    }
    if (isHtmlNsElement(ctx, el)) {
        if (nm_s := getElNameAlloc(ctx, el)) {
            const eq = std.mem.eql(u8, nm_s, key);
            freeSliceAlloc(nm_s);
            if (eq) return true;
        }
    }
    return false;
}

fn filterListByKey(ctx: *JSContext, list: JSValue, key: []const u8): JSValue {
    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    const len = getListLength(ctx, list);
    let out_idx: u32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!jsIsNull(el) && !jsIsUndefined(el)) {
            if (elementMatchesKey(ctx, el, key)) {
                * = JS_SetPropertyUint32(ctx, out, out_idx, el);
                out_idx += 1;
                continue;
            }
        }
        JS_FreeValue(ctx, el);
    }
    return out;
}

fn isAllNamedTag(tag: []const u8): bool {
    return asciiLowerEql(tag, "a")
        || asciiLowerEql(tag, "applet")
        || asciiLowerEql(tag, "area")
        || asciiLowerEql(tag, "embed")
        || asciiLowerEql(tag, "form")
        || asciiLowerEql(tag, "frame")
        || asciiLowerEql(tag, "frameset")
        || asciiLowerEql(tag, "iframe")
        || asciiLowerEql(tag, "img")
        || asciiLowerEql(tag, "object");
}

// ============================================================================
// Object Construction Helpers
// ============================================================================

fn createCollectionInstance(ctx: *JSContext, class_id: u32, source: JSValue, owner: JSValue, filter_key: ([]const u8)?): JSValue {
    const alloc = std.heap.c_allocator;
    // QuickJS opaque pointer lifecycle boundary (freed in freeCollectionData GC finalizer).
    let data = unsafe { alloc.create(CollectionData) } catch return jsException();
    data.* = CollectionData {
        source: JS_DupValue(ctx, source),
        owner: JS_DupValue(ctx, owner),
        filter_key: if (fk := filter_key) dupSliceAlloc(fk) else null,
        expandos: jsUndefined(),
    };
    const obj = JS_NewObjectClass(ctx, class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.source);
        JS_FreeValue(ctx, data.owner);
        freeOptSliceAlloc(data.filter_key);
        unsafe {
            alloc.destroy(data);
        }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn evalCollectionList(ctx: *JSContext, data: *const CollectionData, class_id: u32): JSValue {
    if (class_id == g_html_options_collection_class_id) {
        return getSelectOptionsArray(ctx, data.owner);
    }
    if (class_id == g_html_all_collection_class_id) {
        return getAllDocElementsArray(ctx, data.owner);
    }
    const raw_list = evalSourceList(ctx, data.source);
    if (jsIsException(raw_list)) return raw_list;
    if (fk := data.filter_key) {
        const filtered = filterListByKey(ctx, raw_list, fk);
        JS_FreeValue(ctx, raw_list);
        return filtered;
    }
    return raw_list;
}

// ============================================================================
// HTMLCollection / HTMLFormControlsCollection Implementation
// ============================================================================

fn isHcProtoProp(s: []const u8): bool {
    return std.mem.eql(u8, s, "length")
        || std.mem.eql(u8, s, "item")
        || std.mem.eql(u8, s, "namedItem")
        || std.mem.eql(u8, s, "constructor")
        || std.mem.eql(u8, s, "toString")
        || std.mem.eql(u8, s, "valueOf")
        || std.mem.eql(u8, s, "hasOwnProperty");
}

fn isHocProtoProp(s: []const u8): bool {
    return isHcProtoProp(s)
        || std.mem.eql(u8, s, "selectedIndex")
        || std.mem.eql(u8, s, "add")
        || std.mem.eql(u8, s, "remove");
}

fn getCollectionDataAndId(obj: JSValue, out_cid: *u32): *!? {
    if (p := JS_GetOpaque(obj, g_html_collection_class_id)) {
        out_cid.* = g_html_collection_class_id;
        return p;
    }
    if (p := JS_GetOpaque(obj, g_html_form_controls_class_id)) {
        out_cid.* = g_html_form_controls_class_id;
        return p;
    }
    if (p := JS_GetOpaque(obj, g_html_options_collection_class_id)) {
        out_cid.* = g_html_options_collection_class_id;
        return p;
    }
    return null;
}

fn hcNamedLookup(ctx: *JSContext, data: *const CollectionData, cid: u32, list: JSValue, key: []const u8): JSValue {
    if (cid == g_html_form_controls_class_id) {
        const matches = filterListByKey(ctx, list, key);
        if (jsIsException(matches)) return matches;
        const mlen = getListLength(ctx, matches);
        if (mlen == 0) {
            JS_FreeValue(ctx, matches);
            return jsNull();
        }
        if (mlen == 1) {
            const first = JS_GetPropertyUint32(ctx, matches, 0);
            JS_FreeValue(ctx, matches);
            return first;
        }
        JS_FreeValue(ctx, matches);
        return createCollectionInstance(ctx, g_radio_node_list_class_id, data.source, jsUndefined(), key);
    }
    return findNamedItemInList(ctx, list, key);
}

fn hcGetExpandoDesc(ctx: *JSContext, expandos: JSValue, key_s: []const u8, desc: (*JSPropertyDescriptor)?): bool {
    if (jsIsUndefined(expandos) || jsIsNull(expandos)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return false;
    const key_val = jsNewString(ctx, key_s);
    defer JS_FreeValue(ctx, key_val);
    let args: [2]JSValue = [expandos, key_val];
    const res = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsUndefined(res) || jsIsNull(res)) return false;
    if (d := desc) {
        const val = JS_GetPropertyStr(ctx, res, "value");
        const get_v = JS_GetPropertyStr(ctx, res, "get");
        const set_v = JS_GetPropertyStr(ctx, res, "set");
        const enum_v = JS_GetPropertyStr(ctx, res, "enumerable");
        const conf_v = JS_GetPropertyStr(ctx, res, "configurable");
        const writ_v = JS_GetPropertyStr(ctx, res, "writable");
        let flags: i32 = 0;
        if (jsToBool(ctx, conf_v)) flags |= JS_PROP_CONFIGURABLE;
        if (jsToBool(ctx, enum_v)) flags |= JS_PROP_ENUMERABLE;
        if (jsToBool(ctx, writ_v)) flags |= JS_PROP_WRITABLE;
        JS_FreeValue(ctx, enum_v);
        JS_FreeValue(ctx, conf_v);
        JS_FreeValue(ctx, writ_v);
        if (!jsIsUndefined(get_v) || !jsIsUndefined(set_v)) {
            flags |= 16;
            JS_FreeValue(ctx, val);
            d.value = jsUndefined();
            d.getter = get_v;
            d.setter = set_v;
        } else {
            JS_FreeValue(ctx, get_v);
            JS_FreeValue(ctx, set_v);
            d.value = val;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        d.flags = flags;
    }
    return true;
}

@c fn qjs_hc_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(obj, &cid);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (hcGetExpandoDesc(ctx, data.expandos, s, desc)) return 1;

    if (cid == g_html_options_collection_class_id) {
        if (isHocProtoProp(s)) return 0;
    } else {
        if (isHcProtoProp(s)) return 0;
    }

    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return -1;
    defer JS_FreeValue(ctx, list);
    const list_len = getListLength(ctx, list);

    if (idx := parseArrayIndexSlice(s)) {
        if (idx >= @as(usize, list_len)) return 0;
        if (d := desc) {
            const item_val = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
            d.value = item_val;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }

    const named = hcNamedLookup(ctx, data, cid, list, s);
    if (jsIsException(named)) return -1;
    if (!jsIsNull(named)) {
        if (d := desc) {
            d.flags = JS_PROP_CONFIGURABLE;
            d.value = named;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        } else {
            JS_FreeValue(ctx, named);
        }
        return 1;
    }
    return 0;
}

fn hcHasNamedProp(ctx: *JSContext, data: *const CollectionData, cid: u32, s: []const u8): i32 {
    if (cid == g_html_options_collection_class_id) {
        if (isHocProtoProp(s)) return 0;
    } else {
        if (isHcProtoProp(s)) return 0;
    }
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return -1;
    defer JS_FreeValue(ctx, list);
    const named = hcNamedLookup(ctx, data, cid, list, s);
    if (jsIsException(named)) return -1;
    if (!jsIsNull(named)) {
        JS_FreeValue(ctx, named);
        return 1;
    }
    return 0;
}

@c fn qjs_hc_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(obj, &cid);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    defer JS_FreeValue(ctx, list);

    let exp_tab: [*]JSPropertyEnum!? = null;
    let exp_len: u32 = 0;
    if (!jsIsUndefined(data.expandos) && !jsIsNull(data.expandos)) {
        if (JS_GetOwnPropertyNames(ctx, &exp_tab, &exp_len, data.expandos, 1 | 2) < 0) {
            unsafe { plen.* = 0; ptab.* = null; }
            return -1;
        }
    }
    defer {
        if (exp_tab != null) JS_FreePropertyEnum(ctx, exp_tab, exp_len);
    }

    const n = @as(usize, getListLength(ctx, list));
    if (n == 0 && exp_len == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }

    const max_total = n * 3 + @as(usize, exp_len);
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

    let seen_keys = ManagedVec<[]u8>.init(std.heap.c_allocator);
    defer {
        for (k of seen_keys.asSlice()) freeSliceAlloc(k);
    }

    i = 0;
    while (i < n) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(i)));
        if (!jsIsNull(el) && !jsIsUndefined(el)) {
            if (id_s := getElIdAlloc(ctx, el)) {
                let is_proto = false;
                if (cid == g_html_options_collection_class_id) {
                    is_proto = isHocProtoProp(id_s);
                } else {
                    is_proto = isHcProtoProp(id_s);
                }
                if (is_proto) {
                    freeSliceAlloc(id_s);
                } else {
                    let dup = false;
                    for (sk of seen_keys.items) {
                        if (std.mem.eql(u8, sk, id_s)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        const atom = newAtomFromSlice(ctx, id_s);
                        if (atom != 0) {
                            unsafe {
                                tab[count] = JSPropertyEnum { is_enumerable: false, atom: atom };
                            }
                            count += 1;
                            seen_keys.push(id_s) catch freeSliceAlloc(id_s);
                        } else {
                            freeSliceAlloc(id_s);
                        }
                    } else {
                        freeSliceAlloc(id_s);
                    }
                }
            }
            if (isHtmlNsElement(ctx, el)) {
                if (nm_s := getElNameAlloc(ctx, el)) {
                    let is_proto = false;
                    if (cid == g_html_options_collection_class_id) {
                        is_proto = isHocProtoProp(nm_s);
                    } else {
                        is_proto = isHcProtoProp(nm_s);
                    }
                    if (is_proto) {
                        freeSliceAlloc(nm_s);
                    } else {
                        let dup = false;
                        for (sk of seen_keys.items) {
                            if (std.mem.eql(u8, sk, nm_s)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup) {
                            const atom = newAtomFromSlice(ctx, nm_s);
                            if (atom != 0) {
                                unsafe {
                                    tab[count] = JSPropertyEnum { is_enumerable: false, atom: atom };
                                }
                                count += 1;
                                seen_keys.push(nm_s) catch freeSliceAlloc(nm_s);
                            } else {
                                freeSliceAlloc(nm_s);
                            }
                        } else {
                            freeSliceAlloc(nm_s);
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, el);
    }

    if (exp_len > 0 && exp_tab != null) {
        let ei: u32 = 0;
        while (ei < exp_len) : (ei += 1) {
            const ep = unsafe { exp_tab.?[ei] };
            let elen: usize = 0;
            const ecstr = JS_AtomToCStringLen(ctx, &elen, ep.atom);
            if (ecstr != null) {
                const es = unsafe { ecstr.?[0..elen] };
                let dup = false;
                if (eidx := parseArrayIndexSlice(es)) {
                    if (eidx < n) dup = true;
                }
                if (!dup) {
                    for (sk of seen_keys.items) {
                        if (std.mem.eql(u8, sk, es)) {
                            dup = true;
                            break;
                        }
                    }
                }
                JS_FreeCString(ctx, ecstr);
                if (!dup) {
                    unsafe {
                        tab[count] = JSPropertyEnum {
                            is_enumerable: ep.is_enumerable,
                            atom: JS_DupAtom(ctx, ep.atom),
                        };
                    }
                    count += 1;
                }
            }
        }
    }

    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

@c fn qjs_hc_delete_property(ctx: *JSContext, obj: JSValue, prop: u32): i32 {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(obj, &cid);
    if (ptr == null) return 1;
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 1;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (hcGetExpandoDesc(ctx, data.expandos, s, null)) {
        return JS_DeleteProperty(ctx, data.expandos, prop, 0);
    }

    if (cid == g_html_options_collection_class_id) {
        if (isHocProtoProp(s)) return 1;
    } else {
        if (isHcProtoProp(s)) return 1;
    }

    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return -1;
    defer JS_FreeValue(ctx, list);
    const list_len = getListLength(ctx, list);

    if (idx := parseArrayIndexSlice(s)) {
        if (idx < @as(usize, list_len)) return 0;
        return 1;
    }

    const named = hcNamedLookup(ctx, data, cid, list, s);
    if (jsIsException(named)) return -1;
    if (!jsIsNull(named)) {
        JS_FreeValue(ctx, named);
        return 0;
    }
    return 1;
}

@c fn qjs_hc_define_own_property(
    ctx: *JSContext,
    this_obj: JSValue,
    prop: u32,
    val: JSValue,
    getter: JSValue,
    setter: JSValue,
    flags: i32,
): i32 {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(this_obj, &cid);
    if (ptr == null) return 0;
    const data = unsafe { @as(*CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (parseArrayIndexSlice(s) != null) {
        if ((flags & (1 << 14)) != 0) {
            * = webidlThrowTypeError(ctx, "Cannot define indexed property on HTMLCollection");
            return -1;
        }
        return 0;
    }

    if (!hcGetExpandoDesc(ctx, data.expandos, s, null)) {
        const has_named = hcHasNamedProp(ctx, data, cid, s);
        if (has_named < 0) return -1;
        if (has_named > 0) {
            if ((flags & (1 << 14)) != 0) {
                * = webidlThrowTypeError(ctx, "Cannot define named property on HTMLCollection");
                return -1;
            }
            return 0;
        }
    }

    if (jsIsUndefined(data.expandos)) {
        data.expandos = JS_NewObject(ctx);
    }
    if (!jsIsUndefined(getter) || !jsIsUndefined(setter)) {
        * = JS_DefinePropertyGetSet(ctx, data.expandos, prop, JS_DupValue(ctx, getter), JS_DupValue(ctx, setter), flags & 7);
    } else {
        * = JS_DefinePropertyValue(ctx, data.expandos, prop, JS_DupValue(ctx, val), flags & 7);
    }
    return 1;
}

fn hcRejectIndexedSet(ctx: *JSContext, flags: i32): i32 {
    if ((flags & (1 << 14)) != 0) {
        * = webidlThrowTypeError(ctx, "Cannot assign to read only property");
        return -1;
    }
    if ((flags & (1 << 15)) != 0) {
        const dummy = JS_NewObject(ctx);
        if (!jsIsException(dummy)) {
            const prop = JS_NewAtom(ctx, "x");
            * = JS_DefinePropertyValue(ctx, dummy, prop, jsUndefined(), 0);
            JS_FreeAtom(ctx, prop);
            const r = JS_SetPropertyValue(ctx, dummy, jsNewString(ctx, "x"), jsUndefined(), (1 << 15));
            JS_FreeValue(ctx, dummy);
            return r;
        }
    }
    return 0;
}

@c fn qjs_hc_set_property(ctx: *JSContext, obj: JSValue, atom: u32, val: JSValue, receiver: JSValue, flags: i32): i32 {
    if (!JS_IsSameValue(ctx, obj, receiver)) {
        const rc = JS_DefinePropertyValue(ctx, receiver, atom, JS_DupValue(ctx, val), JS_PROP_C_W_E);
        if (rc < 0) return -1;
        return rc;
    }
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(obj, &cid);
    if (ptr == null) return 0;
    const data = unsafe { @as(*CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (parseArrayIndexSlice(s) != null) {
        return hcRejectIndexedSet(ctx, flags);
    }

    if (!hcGetExpandoDesc(ctx, data.expandos, s, null)) {
        const has_named = hcHasNamedProp(ctx, data, cid, s);
        if (has_named < 0) return -1;
        if (has_named > 0) {
            return hcRejectIndexedSet(ctx, flags);
        }
    }

    if (jsIsUndefined(data.expandos)) {
        data.expandos = JS_NewObject(ctx);
    }
    * = JS_DefinePropertyValue(ctx, data.expandos, atom, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    return 1;
}

let HC_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_hc_get_own_property,
    get_own_property_names: qjs_hc_get_own_property_names,
    delete_property: unsafe { @ptrCast(@constCast(&qjs_hc_delete_property)) },
    define_own_property: unsafe { @ptrCast(@constCast(&qjs_hc_define_own_property)) },
    has_property: null,
    get_property: null,
    set_property: unsafe { @ptrCast(@constCast(&qjs_hc_set_property)) },
};

@c fn qjs_hc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const src = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return createCollectionInstance(ctx, g_html_collection_class_id, src, jsUndefined(), null);
}

@c fn qjs_fcc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_hc_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);
    return jsInt(@as(i32, @intCast(getListLength(ctx, list))));
}

@c fn qjs_hc_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'item': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    const uidx: u32 = @bitCast(idx);
    const len = getListLength(ctx, list);
    if (uidx >= len) return jsNull();
    return JS_GetPropertyUint32(ctx, list, uidx);
}

@c fn qjs_hc_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'namedItem': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const name_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const key = jsValToSliceAlloc(ctx, name_val) orelse return jsException();
    defer freeSliceAlloc(key);
    return hcNamedLookup(ctx, data, cid, list, key);
}

@c fn qjs_hc_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getCollectionDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, JS_GetPropertyUint32(ctx, list, i));
    }
    const values_fn = unsafe { JS_GetPropertyStr(ctx, arr, "values") };
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, values_fn, arr, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, arr);
    return iter;
}

// ============================================================================
// HTMLOptionsCollection Methods & Exotic Setter
// ============================================================================

fn setSelectOptionsLength(ctx: *JSContext, select: JSValue, val: JSValue): JSValue {
    let fv: f64 = 0.0;
    if (JS_ToFloat64(ctx, &fv, val) < 0) return jsException();
    if (std.math.isNan(fv) || fv < 0.0) fv = 0.0;
    if (fv > 100000.0) fv = 100000.0;
    const target: u32 = @as(u32, @intFromFloat(@floor(fv)));

    const list = getSelectOptionsArray(ctx, select);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);
    const cur = getListLength(ctx, list);

    if (target < cur) {
        let i: u32 = cur;
        while (i > target) {
            i -= 1;
            const o = JS_GetPropertyUint32(ctx, list, i);
            if (!jsIsNull(o) && !jsIsUndefined(o)) {
                const pn = unsafe { JS_GetPropertyStr(ctx, o, "parentNode") };
                if (!jsIsNull(pn) && !jsIsUndefined(pn)) {
                    const rem = unsafe { JS_GetPropertyStr(ctx, pn, "removeChild") };
                    if (JS_IsFunction(ctx, rem)) {
                        let args: [1]JSValue = [o];
                        const r = JS_Call(ctx, rem, pn, 1, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, rem);
                }
                JS_FreeValue(ctx, pn);
            }
            JS_FreeValue(ctx, o);
        }
    } else if (target > cur) {
        let doc = unsafe { JS_GetPropertyStr(ctx, select, "ownerDocument") };
        let create_fn = if (!jsIsNull(doc) && !jsIsUndefined(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "createElement") } else jsUndefined();
        if (!JS_IsFunction(ctx, create_fn)) {
            JS_FreeValue(ctx, create_fn);
            JS_FreeValue(ctx, doc);
            const g = JS_GetGlobalObject(ctx);
            doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            JS_FreeValue(ctx, g);
            create_fn = if (!jsIsNull(doc) && !jsIsUndefined(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "createElement") } else jsUndefined();
        }
        defer JS_FreeValue(ctx, doc);
        defer JS_FreeValue(ctx, create_fn);
        const append_fn = unsafe { JS_GetPropertyStr(ctx, select, "appendChild") };
        defer JS_FreeValue(ctx, append_fn);

        let i: u32 = cur;
        while (i < target) : (i += 1) {
            let opt = jsNull();
            if (JS_IsFunction(ctx, create_fn)) {
                let cargs: [1]JSValue = [jsNewString(ctx, "option")];
                opt = JS_Call(ctx, create_fn, doc, 1, unsafe { @ptrCast(&cargs[0]) });
                JS_FreeValue(ctx, cargs[0]);
            }
            if (!jsIsNull(opt) && !jsIsUndefined(opt) && !jsIsException(opt) && JS_IsFunction(ctx, append_fn)) {
                let aargs: [1]JSValue = [opt];
                const r = JS_Call(ctx, append_fn, select, 1, unsafe { @ptrCast(&aargs[0]) });
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, opt);
        }
    }
    return jsUndefined();
}

fn setSelectOptionAt(ctx: *JSContext, select: JSValue, idx: u32, val: JSValue): i32 {
    const list = getSelectOptionsArray(ctx, select);
    if (jsIsException(list)) return -1;
    defer JS_FreeValue(ctx, list);
    const cur = getListLength(ctx, list);

    if (jsIsNull(val) || jsIsUndefined(val)) {
        if (idx < cur) {
            const o = JS_GetPropertyUint32(ctx, list, idx);
            if (!jsIsNull(o) && !jsIsUndefined(o)) {
                const pn = unsafe { JS_GetPropertyStr(ctx, o, "parentNode") };
                if (!jsIsNull(pn) && !jsIsUndefined(pn)) {
                    const rem = unsafe { JS_GetPropertyStr(ctx, pn, "removeChild") };
                    if (JS_IsFunction(ctx, rem)) {
                        let args: [1]JSValue = [o];
                        const r = JS_Call(ctx, rem, pn, 1, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, rem);
                }
                JS_FreeValue(ctx, pn);
            }
            JS_FreeValue(ctx, o);
        }
        return 1;
    }

    const tag_val = unsafe { JS_GetPropertyStr(ctx, val, "tagName") };
    const tag_opt = jsValToSliceAlloc(ctx, tag_val);
    JS_FreeValue(ctx, tag_val);
    let is_option = false;
    if (tag := tag_opt) {
        is_option = asciiLowerEql(tag, "option");
        freeSliceAlloc(tag);
    }
    if (!is_option) {
        * = webidlThrowTypeError(ctx, "HTMLOptionsCollection: indexed value must be an HTMLOptionElement");
        return -1;
    }

    if (idx < cur) {
        const o = JS_GetPropertyUint32(ctx, list, idx);
        if (!jsIsNull(o) && !jsIsUndefined(o)) {
            const pn = unsafe { JS_GetPropertyStr(ctx, o, "parentNode") };
            if (!jsIsNull(pn) && !jsIsUndefined(pn)) {
                const rep = unsafe { JS_GetPropertyStr(ctx, pn, "replaceChild") };
                if (JS_IsFunction(ctx, rep)) {
                    let args: [2]JSValue = [val, o];
                    const r = JS_Call(ctx, rep, pn, 2, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, rep);
            }
            JS_FreeValue(ctx, pn);
        }
        JS_FreeValue(ctx, o);
    } else {
        let doc = unsafe { JS_GetPropertyStr(ctx, select, "ownerDocument") };
        let create_fn = if (!jsIsNull(doc) && !jsIsUndefined(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "createElement") } else jsUndefined();
        if (!JS_IsFunction(ctx, create_fn)) {
            JS_FreeValue(ctx, create_fn);
            JS_FreeValue(ctx, doc);
            const g = JS_GetGlobalObject(ctx);
            doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            JS_FreeValue(ctx, g);
            create_fn = if (!jsIsNull(doc) && !jsIsUndefined(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "createElement") } else jsUndefined();
        }
        defer JS_FreeValue(ctx, doc);
        defer JS_FreeValue(ctx, create_fn);
        const append_fn = unsafe { JS_GetPropertyStr(ctx, select, "appendChild") };
        defer JS_FreeValue(ctx, append_fn);

        let i: u32 = cur;
        while (i < idx) : (i += 1) {
            if (JS_IsFunction(ctx, create_fn)) {
                let cargs: [1]JSValue = [jsNewString(ctx, "option")];
                const opt = JS_Call(ctx, create_fn, doc, 1, unsafe { @ptrCast(&cargs[0]) });
                JS_FreeValue(ctx, cargs[0]);
                if (!jsIsNull(opt) && !jsIsUndefined(opt) && !jsIsException(opt) && JS_IsFunction(ctx, append_fn)) {
                    let aargs: [1]JSValue = [opt];
                    const r = JS_Call(ctx, append_fn, select, 1, unsafe { @ptrCast(&aargs[0]) });
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, opt);
            }
        }
        if (JS_IsFunction(ctx, append_fn)) {
            let aargs: [1]JSValue = [val];
            const r = JS_Call(ctx, append_fn, select, 1, unsafe { @ptrCast(&aargs[0]) });
            JS_FreeValue(ctx, r);
        }
    }
    return 1;
}

@c fn qjs_hoc_set_property(ctx: *JSContext, obj: JSValue, atom: u32, val: JSValue, receiver: JSValue, flags: i32): i32 {
    * = receiver; * = flags;
    const ptr = JS_GetOpaque(obj, g_html_options_collection_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, atom);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (idx := parseArrayIndexSlice(s)) {
        return setSelectOptionAt(ctx, data.owner, @as(u32, @intCast(idx)), val);
    }
    if (std.mem.eql(u8, s, "length")) {
        const res = setSelectOptionsLength(ctx, data.owner, val);
        if (jsIsException(res)) return -1;
        JS_FreeValue(ctx, res);
        return 1;
    }
    if (std.mem.eql(u8, s, "selectedIndex")) {
        * = unsafe { JS_SetPropertyStr(ctx, data.owner, "selectedIndex", JS_DupValue(ctx, val)) };
        return 1;
    }
    return 0;
}

let HOC_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_hc_get_own_property,
    get_own_property_names: qjs_hc_get_own_property_names,
    delete_property: unsafe { @ptrCast(@constCast(&qjs_hc_delete_property)) },
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: unsafe { @ptrCast(@constCast(&qjs_hoc_set_property)) },
};

@c fn qjs_hoc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_hoc_set_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_options_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsInt(0);
    return setSelectOptionsLength(ctx, data.owner, val);
}

@c fn qjs_hoc_get_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_html_options_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    if (jsIsNull(data.owner) || jsIsUndefined(data.owner)) return jsInt(-1);
    return unsafe { JS_GetPropertyStr(ctx, data.owner, "selectedIndex") };
}

@c fn qjs_hoc_set_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_options_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    if (!jsIsNull(data.owner) && !jsIsUndefined(data.owner)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsInt(-1);
        * = unsafe { JS_SetPropertyStr(ctx, data.owner, "selectedIndex", JS_DupValue(ctx, val)) };
    }
    return jsUndefined();
}

@c fn qjs_hoc_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_options_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const select = data.owner;
    if (jsIsNull(select) || jsIsUndefined(select)) {
        return webidlThrowTypeError(ctx, "HTMLOptionsCollection.add: missing owner select");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "HTMLOptionsCollection.add: argument must be HTMLOptionElement or HTMLOptGroupElement");
    }
    const element = unsafe { argv[0] };
    const tag_val = unsafe { JS_GetPropertyStr(ctx, element, "tagName") };
    const tag_opt = jsValToSliceAlloc(ctx, tag_val);
    JS_FreeValue(ctx, tag_val);
    let valid_tag = false;
    if (tag := tag_opt) {
        valid_tag = asciiLowerEql(tag, "option") || asciiLowerEql(tag, "optgroup");
        freeSliceAlloc(tag);
    }
    if (!valid_tag) {
        return webidlThrowTypeError(ctx, "HTMLOptionsCollection.add: argument must be HTMLOptionElement or HTMLOptGroupElement");
    }

    const before = if (argc >= 2) unsafe { argv[1] } else jsNull();
    if (jsValSame(before, element)) return jsUndefined();

    let ref_node = jsNull();
    if (!jsIsNull(before) && !jsIsUndefined(before)) {
        if (before.tag == 0 || before.tag == 8) {
            let idx: i32 = 0;
            * = JS_ToInt32(ctx, &idx, before);
            const list = getSelectOptionsArray(ctx, select);
            if (!jsIsException(list)) {
                const len = getListLength(ctx, list);
                if (idx >= 0 && @as(u32, @intCast(idx)) < len) {
                    ref_node = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
                }
                JS_FreeValue(ctx, list);
            }
        } else if (before.tag == -1) {
            ref_node = JS_DupValue(ctx, before);
        }
    }
    defer JS_FreeValue(ctx, ref_node);

    if (!jsIsNull(ref_node) && !jsIsUndefined(ref_node)) {
        let p = unsafe { JS_GetPropertyStr(ctx, ref_node, "parentNode") };
        let is_desc = false;
        while (!jsIsNull(p) && !jsIsUndefined(p) && !jsIsException(p)) {
            if (jsValSame(p, select)) {
                is_desc = true;
                break;
            }
            const next_p = unsafe { JS_GetPropertyStr(ctx, p, "parentNode") };
            JS_FreeValue(ctx, p);
            p = next_p;
        }
        JS_FreeValue(ctx, p);
        if (!is_desc) {
            return webidlThrowDOMException(ctx, "HTMLOptionsCollection.add: before is not a descendant of the select", "NotFoundError");
        }
        const ref_pn = unsafe { JS_GetPropertyStr(ctx, ref_node, "parentNode") };
        defer JS_FreeValue(ctx, ref_pn);
        const ins_fn = if (!jsIsNull(ref_pn) && !jsIsUndefined(ref_pn)) unsafe { JS_GetPropertyStr(ctx, ref_pn, "insertBefore") } else jsUndefined();
        defer JS_FreeValue(ctx, ins_fn);
        if (JS_IsFunction(ctx, ins_fn)) {
            let args: [2]JSValue = [element, ref_node];
            const r = JS_Call(ctx, ins_fn, ref_pn, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
            return jsUndefined();
        }
    }

    const app_fn = unsafe { JS_GetPropertyStr(ctx, select, "appendChild") };
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, app_fn)) {
        let args: [1]JSValue = [element];
        const r = JS_Call(ctx, app_fn, select, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_hoc_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_options_collection_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'remove' on 'HTMLOptionsCollection': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const select = data.owner;
    if (jsIsNull(select) || jsIsUndefined(select)) return jsUndefined();

    let idx: i32 = 0;
    if (argc >= 1) * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    if (idx < 0) return jsUndefined();

    const list = getSelectOptionsArray(ctx, select);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);
    const len = getListLength(ctx, list);
    if (@as(u32, @intCast(idx)) < len) {
        const o = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
        if (!jsIsNull(o) && !jsIsUndefined(o)) {
            const pn = unsafe { JS_GetPropertyStr(ctx, o, "parentNode") };
            if (!jsIsNull(pn) && !jsIsUndefined(pn)) {
                const rem = unsafe { JS_GetPropertyStr(ctx, pn, "removeChild") };
                if (JS_IsFunction(ctx, rem)) {
                    let args: [1]JSValue = [o];
                    const r = JS_Call(ctx, rem, pn, 1, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, rem);
            }
            JS_FreeValue(ctx, pn);
        }
        JS_FreeValue(ctx, o);
    }
    return jsUndefined();
}

// ============================================================================
// NodeList & RadioNodeList Implementation
// ============================================================================

fn getNodeListDataAndId(obj: JSValue, out_cid: *u32): *!? {
    if (p := JS_GetOpaque(obj, g_node_list_class_id)) {
        out_cid.* = g_node_list_class_id;
        return p;
    }
    if (p := JS_GetOpaque(obj, g_radio_node_list_class_id)) {
        out_cid.* = g_radio_node_list_class_id;
        return p;
    }
    return null;
}

fn isNlProtoProp(s: []const u8): bool {
    return std.mem.eql(u8, s, "length")
        || std.mem.eql(u8, s, "item")
        || std.mem.eql(u8, s, "entries")
        || std.mem.eql(u8, s, "keys")
        || std.mem.eql(u8, s, "values")
        || std.mem.eql(u8, s, "forEach")
        || std.mem.eql(u8, s, "value")
        || std.mem.eql(u8, s, "constructor")
        || std.mem.eql(u8, s, "toString")
        || std.mem.eql(u8, s, "valueOf")
        || std.mem.eql(u8, s, "hasOwnProperty");
}

@c fn qjs_nl_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(obj, &cid);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (isNlProtoProp(s)) return 0;

    if (idx := parseArrayIndexSlice(s)) {
        const list = evalCollectionList(ctx, data, cid);
        if (jsIsException(list)) return -1;
        defer JS_FreeValue(ctx, list);
        const list_len = getListLength(ctx, list);
        if (idx >= @as(usize, list_len)) return 0;
        if (d := desc) {
            const item_val = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
            d.value = item_val;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }
    return 0;
}

@c fn qjs_nl_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(obj, &cid);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    defer JS_FreeValue(ctx, list);

    const n = @as(usize, getListLength(ctx, list));
    if (n == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }

    const tab_ptr = js_malloc(ctx, @sizeOf(JSPropertyEnum) * n);
    if (tab_ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    let tab = unsafe { @as([*]JSPropertyEnum, @ptrCast(tab_ptr.?)) };

    let i: usize = 0;
    while (i < n) : (i += 1) {
        unsafe {
            tab[i] = JSPropertyEnum {
                is_enumerable: true,
                atom: JS_NewAtomUInt32(ctx, @as(u32, @intCast(i))),
            };
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(n));
        ptab.* = tab;
    }
    return 0;
}

let NL_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_nl_get_own_property,
    get_own_property_names: qjs_nl_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_nl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_rnl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nl_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);
    return jsInt(@as(i32, @intCast(getListLength(ctx, list))));
}

@c fn qjs_nl_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'item': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    if (idx < 0) return jsNull();
    const uidx: u32 = @as(u32, @intCast(idx));
    const len = getListLength(ctx, list);
    if (uidx >= len) return jsNull();
    return JS_GetPropertyUint32(ctx, list, uidx);
}

@c fn qjs_nl_foreach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "NodeList.forEach: callback must be a function");
    }
    const cb = unsafe { argv[0] };
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, list, i);
        let cargs: [3]JSValue = [item, jsInt(@as(i32, @intCast(i))), this_val];
        const res = JS_Call(ctx, cb, this_arg, 3, unsafe { @ptrCast(&cargs[0]) });
        JS_FreeValue(ctx, item);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_nl_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const array_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    if (jsIsException(array_ctor)) return array_ctor;
    defer JS_FreeValue(ctx, array_ctor);
    const array_proto = unsafe { JS_GetPropertyStr(ctx, array_ctor, "prototype") };
    if (jsIsException(array_proto)) return array_proto;
    defer JS_FreeValue(ctx, array_proto);
    const values_fn = unsafe { JS_GetPropertyStr(ctx, array_proto, "values") };
    if (jsIsException(values_fn)) return values_fn;
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, values_fn, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

@c fn qjs_nl_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsInt(@as(i32, @intCast(i))));
    }
    const values_fn = unsafe { JS_GetPropertyStr(ctx, arr, "values") };
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, values_fn, arr, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, arr);
    return iter;
}

@c fn qjs_nl_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let cid: u32 = 0;
    const ptr = getNodeListDataAndId(this_val, &cid);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, cid);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const pair = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, pair, 0, jsInt(@as(i32, @intCast(i))));
        * = JS_SetPropertyUint32(ctx, pair, 1, JS_GetPropertyUint32(ctx, list, i));
        * = JS_SetPropertyUint32(ctx, arr, i, pair);
    }
    const values_fn = unsafe { JS_GetPropertyStr(ctx, arr, "values") };
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, values_fn, arr, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, arr);
    return iter;
}

fn isRadioInputElement(ctx: *JSContext, node: JSValue): bool {
    if (jsIsNull(node) || jsIsUndefined(node)) return false;
    const tag_val = unsafe { JS_GetPropertyStr(ctx, node, "tagName") };
    const tag_opt = jsValToSliceAlloc(ctx, tag_val);
    JS_FreeValue(ctx, tag_val);
    let is_input = false;
    if (tag := tag_opt) {
        is_input = asciiLowerEql(tag, "input");
        freeSliceAlloc(tag);
    }
    if (!is_input) return false;

    const type_val = unsafe { JS_GetPropertyStr(ctx, node, "type") };
    const type_opt = jsValToSliceAlloc(ctx, type_val);
    JS_FreeValue(ctx, type_val);
    let is_radio = false;
    if (tp := type_opt) {
        is_radio = asciiLowerEql(tp, "radio");
        freeSliceAlloc(tp);
    }
    return is_radio;
}

@c fn qjs_rnl_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_radio_node_list_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, g_radio_node_list_class_id);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, list, i);
        if (isRadioInputElement(ctx, node)) {
            const chk = unsafe { JS_GetPropertyStr(ctx, node, "checked") };
            const is_chk = jsToBool(ctx, chk);
            JS_FreeValue(ctx, chk);
            if (is_chk) {
                const v = unsafe { JS_GetPropertyStr(ctx, node, "value") };
                JS_FreeValue(ctx, node);
                if (!jsIsNull(v) && !jsIsUndefined(v) && !jsIsException(v)) {
                    if (vs := jsValToSliceAlloc(ctx, v)) {
                        const non_empty = vs.len > 0;
                        freeSliceAlloc(vs);
                        if (non_empty) return v;
                    }
                }
                JS_FreeValue(ctx, v);
                return jsNewString(ctx, "on");
            }
        }
        JS_FreeValue(ctx, node);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_rnl_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_radio_node_list_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = evalCollectionList(ctx, data, g_radio_node_list_class_id);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const target_val = jsValToSliceAlloc(ctx, arg0) orelse return jsException();
    defer freeSliceAlloc(target_val);

    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, list, i);
        if (isRadioInputElement(ctx, node)) {
            const v = unsafe { JS_GetPropertyStr(ctx, node, "value") };
            let matched = false;
            if (!jsIsNull(v) && !jsIsUndefined(v) && !jsIsException(v)) {
                if (vs := jsValToSliceAlloc(ctx, v)) {
                    if (vs.len > 0) {
                        matched = std.mem.eql(u8, vs, target_val);
                    } else {
                        matched = std.mem.eql(u8, "on", target_val);
                    }
                    freeSliceAlloc(vs);
                }
            } else {
                matched = std.mem.eql(u8, "on", target_val);
            }
            JS_FreeValue(ctx, v);
            if (matched) {
                * = unsafe { JS_SetPropertyStr(ctx, node, "checked", jsBool(true)) };
                JS_FreeValue(ctx, node);
                return jsUndefined();
            }
        }
        JS_FreeValue(ctx, node);
    }
    return jsUndefined();
}

// ============================================================================
// HTMLAllCollection Implementation
// ============================================================================

fn resolveAllNamed(ctx: *JSContext, doc: JSValue, key: []const u8): JSValue {
    if (key.len == 0) return jsNull();
    const list = getAllDocElementsArray(ctx, doc);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const matches = JS_NewArray(ctx);
    if (jsIsException(matches)) return matches;
    let mlen: u32 = 0;

    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!jsIsNull(el) && !jsIsUndefined(el)) {
            let matched = false;
            if (id_s := getElIdAlloc(ctx, el)) {
                matched = std.mem.eql(u8, id_s, key);
                freeSliceAlloc(id_s);
            }
            if (!matched) {
                const tag_val = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
                const tag_opt = jsValToSliceAlloc(ctx, tag_val);
                JS_FreeValue(ctx, tag_val);
                if (tag := tag_opt) {
                    if (isAllNamedTag(tag)) {
                        if (nm_s := getElNameAlloc(ctx, el)) {
                            matched = std.mem.eql(u8, nm_s, key);
                            freeSliceAlloc(nm_s);
                        }
                    }
                    freeSliceAlloc(tag);
                }
            }
            if (matched) {
                * = JS_SetPropertyUint32(ctx, matches, mlen, el);
                mlen += 1;
                continue;
            }
        }
        JS_FreeValue(ctx, el);
    }

    if (mlen == 0) {
        JS_FreeValue(ctx, matches);
        return jsNull();
    }
    if (mlen == 1) {
        const first = JS_GetPropertyUint32(ctx, matches, 0);
        JS_FreeValue(ctx, matches);
        return first;
    }
    const coll = createCollectionInstance(ctx, g_html_collection_class_id, matches, jsUndefined(), null);
    JS_FreeValue(ctx, matches);
    return coll;
}

fn resolveAllItem(ctx: *JSContext, doc: JSValue, arg: JSValue): JSValue {
    if (arg.tag == 0 || arg.tag == 8) {
        let idx: i32 = 0;
        * = JS_ToInt32(ctx, &idx, arg);
        if (idx < 0) return jsNull();
        const list = getAllDocElementsArray(ctx, doc);
        if (jsIsException(list)) return list;
        defer JS_FreeValue(ctx, list);
        const len = getListLength(ctx, list);
        if (@as(u32, @intCast(idx)) >= len) return jsNull();
        return JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
    }
    const s = jsValToSliceAlloc(ctx, arg) orelse return jsException();
    defer freeSliceAlloc(s);
    if (idx := parseArrayIndexSlice(s)) {
        const list = getAllDocElementsArray(ctx, doc);
        if (jsIsException(list)) return list;
        defer JS_FreeValue(ctx, list);
        const len = getListLength(ctx, list);
        if (idx >= @as(usize, len)) return jsNull();
        return JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
    }
    return resolveAllNamed(ctx, doc, s);
}

fn isAllProtoProp(s: []const u8): bool {
    return std.mem.eql(u8, s, "length")
        || std.mem.eql(u8, s, "item")
        || std.mem.eql(u8, s, "namedItem")
        || std.mem.eql(u8, s, "tags")
        || std.mem.eql(u8, s, "constructor")
        || std.mem.eql(u8, s, "toString")
        || std.mem.eql(u8, s, "valueOf")
        || std.mem.eql(u8, s, "hasOwnProperty");
}

@c fn qjs_all_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_html_all_collection_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };

    if (isAllProtoProp(s)) return 0;

    if (idx := parseArrayIndexSlice(s)) {
        const list = getAllDocElementsArray(ctx, data.owner);
        if (jsIsException(list)) return -1;
        defer JS_FreeValue(ctx, list);
        const list_len = getListLength(ctx, list);
        if (idx >= @as(usize, list_len)) return 0;
        if (d := desc) {
            const item_val = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(idx)));
            d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
            d.value = item_val;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        }
        return 1;
    }

    const named = resolveAllNamed(ctx, data.owner, s);
    if (jsIsException(named)) return -1;
    if (!jsIsNull(named)) {
        if (d := desc) {
            d.flags = JS_PROP_CONFIGURABLE;
            d.value = named;
            d.getter = jsUndefined();
            d.setter = jsUndefined();
        } else {
            JS_FreeValue(ctx, named);
        }
        return 1;
    }
    return 0;
}

@c fn qjs_all_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_html_all_collection_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = getAllDocElementsArray(ctx, data.owner);
    if (jsIsException(list)) {
        unsafe { plen.* = 0; ptab.* = null; }
        return -1;
    }
    defer JS_FreeValue(ctx, list);

    const n = @as(usize, getListLength(ctx, list));
    if (n == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }

    const max_total = n * 3;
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

    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let ALL_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_all_get_own_property,
    get_own_property_names: qjs_all_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_all_call(ctx: *JSContext, func_obj: JSValue, this_val: JSValue, argc: i32, argv: [*]const JSValue!, flags: i32): JSValue {
    * = this_val; * = flags;
    const ptr = JS_GetOpaque(func_obj, g_html_all_collection_class_id);
    if (ptr == null) return jsNull();
    if (argc == 0) return jsNull();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    return resolveAllItem(ctx, data.owner, unsafe { argv[0] });
}

@c fn qjs_all_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_all_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_html_all_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = getAllDocElementsArray(ctx, data.owner);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);
    return jsInt(@as(i32, @intCast(getListLength(ctx, list))));
}

@c fn qjs_all_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_all_collection_class_id);
    if (ptr == null) return jsException();
    if (argc == 0) return jsNull();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    return resolveAllItem(ctx, data.owner, unsafe { argv[0] });
}

@c fn qjs_all_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_all_collection_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'HTMLAllCollection': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const name_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const key = jsValToSliceAlloc(ctx, name_val) orelse return jsException();
    defer freeSliceAlloc(key);
    return resolveAllNamed(ctx, data.owner, key);
}

@c fn qjs_all_tags(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_html_all_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };

    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const tag_filter = jsValToSliceAlloc(ctx, arg0) orelse return jsException();
    defer freeSliceAlloc(tag_filter);

    const list = getAllDocElementsArray(ctx, data.owner);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    let out_len: u32 = 0;
    const is_wildcard = std.mem.eql(u8, tag_filter, "*");

    const len = getListLength(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!jsIsNull(el) && !jsIsUndefined(el)) {
            if (is_wildcard) {
                * = JS_SetPropertyUint32(ctx, out, out_len, el);
                out_len += 1;
                continue;
            }
            const tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
            const topt = jsValToSliceAlloc(ctx, tv);
            JS_FreeValue(ctx, tv);
            if (t := topt) {
                const eq = asciiLowerEql(t, tag_filter);
                freeSliceAlloc(t);
                if (eq) {
                    * = JS_SetPropertyUint32(ctx, out, out_len, el);
                    out_len += 1;
                    continue;
                }
            }
        }
        JS_FreeValue(ctx, el);
    }

    const coll = createCollectionInstance(ctx, g_html_collection_class_id, out, jsUndefined(), null);
    JS_FreeValue(ctx, out);
    return coll;
}

@c fn qjs_all_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_html_all_collection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*const CollectionData, @ptrCast(ptr.?)) };
    const list = getAllDocElementsArray(ctx, data.owner);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const values_fn = unsafe { JS_GetPropertyStr(ctx, list, "values") };
    defer JS_FreeValue(ctx, values_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, values_fn, list, 0, unsafe { @ptrCast(&dummy[0]) });
}

// ============================================================================
// Compatibility Factories
// ============================================================================

@c fn qjs_make_html_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const src = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let cid = g_html_collection_class_id;
    if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) {
        const target = unsafe { argv[1] };
        const fcc_flag = unsafe { JS_GetPropertyStr(ctx, target, "_isFormControlsCollection") };
        const is_fcc = jsToBool(ctx, fcc_flag);
        JS_FreeValue(ctx, fcc_flag);
        if (is_fcc) {
            cid = g_html_form_controls_class_id;
        }
    }
    return createCollectionInstance(ctx, cid, src, jsUndefined(), null);
}

@c fn qjs_make_html_options_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const select = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return createCollectionInstance(ctx, g_html_options_collection_class_id, jsUndefined(), select, null);
}

@c fn qjs_make_html_all_collection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const doc = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return createCollectionInstance(ctx, g_html_all_collection_class_id, jsUndefined(), doc, null);
}

@c fn qjs_make_live_node_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const src = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return createCollectionInstance(ctx, g_node_list_class_id, src, jsUndefined(), null);
}

// ============================================================================
// Registration
// ============================================================================

fn defineSymbolIterator(ctx: *JSContext, proto: JSValue, func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)) {
    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    if (!jsIsUndefined(sym_iter) && !jsIsException(sym_iter)) {
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        const iter_fn = unsafe { JS_NewCFunction2(ctx, func, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyValue(ctx, proto, sym_atom, iter_fn, JS_PROP_C_W_E) };
        JS_FreeAtom(ctx, sym_atom);
    }
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);
}

pub fn registerCollectionsNodeClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. HTMLCollection
    if (g_html_collection_class_id == 0) * = JS_NewClassID(rt, &g_html_collection_class_id);
    let hc_def = JSClassDef {
        class_name: "HTMLCollection",
        finalizer: qjs_hc_finalizer,
        gc_mark: qjs_hc_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&HC_EXOTIC) },
    };
    * = JS_NewClass(rt, g_html_collection_class_id, &hc_def);
    webidlRegisterDescriptor(g_html_collection_class_id, 0, "HTMLCollection");

    const hc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, hc_proto, "length", qjs_hc_get_length, null);
    webidlDefineMethod(ctx, hc_proto, "item", qjs_hc_item, 1);
    webidlDefineMethod(ctx, hc_proto, "namedItem", qjs_hc_named_item, 1);
    defineSymbolIterator(ctx, hc_proto, qjs_hc_iterator);
    webidlDefineToStringTag(ctx, hc_proto, "HTMLCollection");

    JS_SetClassProto(ctx, g_html_collection_class_id, JS_DupValue(ctx, hc_proto));
    const hc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_hc_ctor, "HTMLCollection", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hc_ctor, hc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLCollection", hc_ctor, JS_PROP_C_W_E); }

    // 2. HTMLFormControlsCollection (extends HTMLCollection)
    if (g_html_form_controls_class_id == 0) * = JS_NewClassID(rt, &g_html_form_controls_class_id);
    let fcc_def = JSClassDef {
        class_name: "HTMLFormControlsCollection",
        finalizer: qjs_fcc_finalizer,
        gc_mark: qjs_fcc_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&HC_EXOTIC) },
    };
    * = JS_NewClass(rt, g_html_form_controls_class_id, &fcc_def);
    webidlRegisterDescriptor(g_html_form_controls_class_id, g_html_collection_class_id, "HTMLFormControlsCollection");

    const fcc_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, fcc_proto, hc_proto);
    webidlDefineMethod(ctx, fcc_proto, "namedItem", qjs_hc_named_item, 1);
    webidlDefineToStringTag(ctx, fcc_proto, "HTMLFormControlsCollection");

    JS_SetClassProto(ctx, g_html_form_controls_class_id, JS_DupValue(ctx, fcc_proto));
    const fcc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_fcc_ctor, "HTMLFormControlsCollection", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, fcc_ctor, fcc_proto);
    const hc_ctor_ref = JS_GetPropertyStr(ctx, global_obj, "HTMLCollection");
    if (JS_IsFunction(ctx, hc_ctor_ref)) {
        * = JS_SetPrototype(ctx, fcc_ctor, hc_ctor_ref);
    }
    JS_FreeValue(ctx, hc_ctor_ref);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLFormControlsCollection", fcc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, fcc_proto);

    // 3. HTMLOptionsCollection (extends HTMLCollection)
    if (g_html_options_collection_class_id == 0) * = JS_NewClassID(rt, &g_html_options_collection_class_id);
    let hoc_def = JSClassDef {
        class_name: "HTMLOptionsCollection",
        finalizer: qjs_hoc_finalizer,
        gc_mark: qjs_hoc_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&HOC_EXOTIC) },
    };
    * = JS_NewClass(rt, g_html_options_collection_class_id, &hoc_def);
    webidlRegisterDescriptor(g_html_options_collection_class_id, g_html_collection_class_id, "HTMLOptionsCollection");

    const hoc_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, hoc_proto, hc_proto);
    webidlDefineGetterSetter(ctx, hoc_proto, "length", qjs_hc_get_length, qjs_hoc_set_length);
    webidlDefineGetterSetter(ctx, hoc_proto, "selectedIndex", qjs_hoc_get_selected_index, qjs_hoc_set_selected_index);
    webidlDefineMethod(ctx, hoc_proto, "add", qjs_hoc_add, 1);
    webidlDefineMethod(ctx, hoc_proto, "remove", qjs_hoc_remove, 1);
    webidlDefineToStringTag(ctx, hoc_proto, "HTMLOptionsCollection");

    JS_SetClassProto(ctx, g_html_options_collection_class_id, JS_DupValue(ctx, hoc_proto));
    const hoc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_hoc_ctor, "HTMLOptionsCollection", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hoc_ctor, hoc_proto);
    const hoc_hc_ctor_ref = JS_GetPropertyStr(ctx, global_obj, "HTMLCollection");
    if (JS_IsFunction(ctx, hoc_hc_ctor_ref)) {
        * = JS_SetPrototype(ctx, hoc_ctor, hoc_hc_ctor_ref);
    }
    JS_FreeValue(ctx, hoc_hc_ctor_ref);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLOptionsCollection", hoc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hoc_proto);
    JS_FreeValue(ctx, hc_proto);

    // 4. NodeList
    if (g_node_list_class_id == 0) * = JS_NewClassID(rt, &g_node_list_class_id);
    let nl_def = JSClassDef {
        class_name: "NodeList",
        finalizer: qjs_nl_finalizer,
        gc_mark: qjs_nl_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&NL_EXOTIC) },
    };
    * = JS_NewClass(rt, g_node_list_class_id, &nl_def);
    webidlRegisterDescriptor(g_node_list_class_id, 0, "NodeList");

    const nl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nl_proto, "length", qjs_nl_get_length, null);
    webidlDefineMethod(ctx, nl_proto, "item", qjs_nl_item, 1);
    webidlDefineMethod(ctx, nl_proto, "entries", qjs_nl_entries, 0);
    webidlDefineMethod(ctx, nl_proto, "keys", qjs_nl_keys, 0);
    webidlDefineMethod(ctx, nl_proto, "values", qjs_nl_values, 0);
    webidlDefineMethod(ctx, nl_proto, "forEach", qjs_nl_foreach, 1);
    defineSymbolIterator(ctx, nl_proto, qjs_nl_values);
    webidlDefineToStringTag(ctx, nl_proto, "NodeList");

    JS_SetClassProto(ctx, g_node_list_class_id, JS_DupValue(ctx, nl_proto));
    const nl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nl_ctor, "NodeList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nl_ctor, nl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "NodeList", nl_ctor, JS_PROP_C_W_E); }

    // 5. RadioNodeList (extends NodeList)
    if (g_radio_node_list_class_id == 0) * = JS_NewClassID(rt, &g_radio_node_list_class_id);
    let rnl_def = JSClassDef {
        class_name: "RadioNodeList",
        finalizer: qjs_rnl_finalizer,
        gc_mark: qjs_rnl_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&NL_EXOTIC) },
    };
    * = JS_NewClass(rt, g_radio_node_list_class_id, &rnl_def);
    webidlRegisterDescriptor(g_radio_node_list_class_id, g_node_list_class_id, "RadioNodeList");

    const rnl_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, rnl_proto, nl_proto);
    webidlDefineGetterSetter(ctx, rnl_proto, "value", qjs_rnl_get_value, qjs_rnl_set_value);
    webidlDefineToStringTag(ctx, rnl_proto, "RadioNodeList");

    JS_SetClassProto(ctx, g_radio_node_list_class_id, JS_DupValue(ctx, rnl_proto));
    const rnl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rnl_ctor, "RadioNodeList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rnl_ctor, rnl_proto);
    const nl_ctor_ref = JS_GetPropertyStr(ctx, global_obj, "NodeList");
    if (JS_IsFunction(ctx, nl_ctor_ref)) {
        * = JS_SetPrototype(ctx, rnl_ctor, nl_ctor_ref);
    }
    JS_FreeValue(ctx, nl_ctor_ref);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "RadioNodeList", rnl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rnl_proto);
    JS_FreeValue(ctx, nl_proto);

    // 6. HTMLAllCollection
    if (g_html_all_collection_class_id == 0) * = JS_NewClassID(rt, &g_html_all_collection_class_id);
    let all_def = JSClassDef {
        class_name: "HTMLAllCollection",
        finalizer: qjs_all_finalizer,
        gc_mark: qjs_all_gc_mark,
        call_fn: unsafe { @ptrCast(@constCast(&qjs_all_call)) },
        exotic: unsafe { @ptrCast(&ALL_EXOTIC) },
    };
    * = JS_NewClass(rt, g_html_all_collection_class_id, &all_def);
    webidlRegisterDescriptor(g_html_all_collection_class_id, 0, "HTMLAllCollection");

    const all_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, all_proto, "length", qjs_all_get_length, null);
    webidlDefineMethod(ctx, all_proto, "item", qjs_all_item, 0);
    webidlDefineMethod(ctx, all_proto, "namedItem", qjs_all_named_item, 1);
    webidlDefineMethod(ctx, all_proto, "tags", qjs_all_tags, 1);
    defineSymbolIterator(ctx, all_proto, qjs_all_iterator);
    webidlDefineToStringTag(ctx, all_proto, "HTMLAllCollection");

    JS_SetClassProto(ctx, g_html_all_collection_class_id, JS_DupValue(ctx, all_proto));
    const all_ctor = unsafe { JS_NewCFunction2(ctx, qjs_all_ctor, "HTMLAllCollection", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, all_ctor, all_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLAllCollection", all_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, all_proto);

    // 7. Compatibility Factories
    webidlDefineMethod(ctx, global_obj, "__capsurf_makeHtmlCollection", qjs_make_html_collection, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_makeHtmlOptionsCollection", qjs_make_html_options_collection, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_makeHtmlAllCollection", qjs_make_html_all_collection, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_makeLiveNodeList", qjs_make_live_node_list, 1);
}
