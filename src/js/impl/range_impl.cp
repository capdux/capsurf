// src/js/impl/range_impl.cp
// Native CP implementation for AbstractRange, StaticRange & Range

import { OwnedBytes, ManagedVec, ManagedAutoMap } from "cap:col";
import { webidlBindReceiverRealmProto, webidlBindReceiverRealmProtoWithMark } from "./realm_proto_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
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
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";
import { ttRequireHtml } from "./trusted_types_impl.cp";

pub let g_abstract_range_class_id: u32 = 0;
pub let g_static_range_class_id: u32 = 0;
pub let g_range_class_id: u32 = 0;

pub fn getRangeClassId(): u32 {
    return g_range_class_id;
}

struct RangeData {
    start_container: JSValue,
    start_offset: u32,
    end_container: JSValue,
    end_offset: u32,
    collapsed: bool,
    is_live: bool,
    ctx_ptr: usize = 0,
    live_idx: usize = 0,
    start_key: u64 = 0,
    end_key: u64 = 0,
}

type RangePtrVec = ManagedVec<*RangeData>;
@tls let g_live_ranges: RangePtrVec = RangePtrVec.init(std.heap.c_allocator);
@tls let g_ranges_by_container: ManagedAutoMap<u64, RangePtrVec> = ManagedAutoMap<u64, RangePtrVec>.init(std.heap.c_allocator);

fn jsObjKey(v: JSValue): u64 {
    return if (jsIsObj(v)) v.u.uint64 else 0;
}

fn rangeMapInsert(key: u64, ptr: *RangeData) {
    if (key == 0) return;
    if (bucket := g_ranges_by_container.getPtr(key)) {
        * = bucket.push(ptr) catch return;
        return;
    }
    let list = RangePtrVec.init(std.heap.c_allocator);
    * = g_ranges_by_container.put(key, move list) catch return;
    if (bucket := g_ranges_by_container.getPtr(key)) {
        * = bucket.push(ptr) catch return;
    }
}

fn rangeMapRemove(key: u64, ptr: *RangeData) {
    if (key == 0) return;
    if (bucket := g_ranges_by_container.getPtr(key)) {
        let i: usize = 0;
        while (i < bucket.items.len) : (i += 1) {
            if (bucket.items[i] == ptr) {
                * = bucket.swapRemove(i);
                break;
            }
        }
        if (bucket.items.len == 0) {
            bucket.deinit();
            * = g_ranges_by_container.remove(key);
        }
    }
}

fn liveRangeSyncKeys(ptr: *RangeData) {
    if (!ptr.is_live) return;
    const new_sk = jsObjKey(ptr.start_container);
    const new_ek = jsObjKey(ptr.end_container);
    const old_sk = ptr.start_key;
    const old_ek = ptr.end_key;
    if (new_sk == old_sk && new_ek == old_ek) return;
    if (old_sk != 0) rangeMapRemove(old_sk, ptr);
    if (old_ek != 0 && old_ek != old_sk) rangeMapRemove(old_ek, ptr);
    ptr.start_key = new_sk;
    ptr.end_key = new_ek;
    if (new_sk != 0) rangeMapInsert(new_sk, ptr);
    if (new_ek != 0 && new_ek != new_sk) rangeMapInsert(new_ek, ptr);
}

fn liveRangeAdd(ctx: *JSContext, ptr: *RangeData) {
    ptr.ctx_ptr = unsafe { @intFromPtr(ctx) };
    ptr.live_idx = g_live_ranges.items.len;
    * = g_live_ranges.push(ptr) catch return;
    const sk = jsObjKey(ptr.start_container);
    const ek = jsObjKey(ptr.end_container);
    ptr.start_key = sk;
    ptr.end_key = ek;
    rangeMapInsert(sk, ptr);
    if (ek != sk) rangeMapInsert(ek, ptr);
}

fn liveRangeRemove(ptr: *RangeData) {
    if (ptr.start_key != 0) rangeMapRemove(ptr.start_key, ptr);
    if (ptr.end_key != 0 && ptr.end_key != ptr.start_key) rangeMapRemove(ptr.end_key, ptr);
    ptr.start_key = 0;
    ptr.end_key = 0;

    const idx = ptr.live_idx;
    if (idx < g_live_ranges.items.len && g_live_ranges.items[idx] == ptr) {
        * = g_live_ranges.swapRemove(idx);
        if (idx < g_live_ranges.items.len) {
            g_live_ranges.items[idx].live_idx = idx;
        }
        return;
    }
    let i: usize = 0;
    while (i < g_live_ranges.items.len) : (i += 1) {
        if (g_live_ranges.items[i] == ptr) {
            * = g_live_ranges.swapRemove(i);
            if (i < g_live_ranges.items.len) {
                g_live_ranges.items[i].live_idx = i;
            }
            return;
        }
    }
}

fn jsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn jsIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsClearException(ctx: *JSContext, v: JSValue): JSValue {
    if (jsIsException(v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsUndefined();
    }
    return v;
}

fn jsGetProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!jsIsObj(obj)) return jsUndefined();
    return jsClearException(ctx, unsafe { JS_GetPropertyStr(ctx, obj, name) });
}

fn jsToUint32(ctx: *JSContext, val: JSValue): u32 {
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return 0;
    }
    if (!std.math.isFinite(d) || d == 0.0) return 0;
    const trunc = @trunc(d);
    const mod_val = @mod(trunc, 4294967296.0);
    const u64_val: u64 = if (mod_val < 0.0) @intFromFloat(mod_val + 4294967296.0) else @intFromFloat(mod_val);
    return @truncate(u64_val);
}

fn jsToDoubleOr(ctx: *JSContext, val: JSValue, fallback: f64): f64 {
    let d: f64 = fallback;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return fallback;
    }
    if (std.math.isNan(d)) return fallback;
    return d;
}

fn getNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObj(node)) return -1;
    const nt = jsGetProp(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    if (nt.tag != JS_TAG_INT && nt.tag != JS_TAG_FLOAT64) return -1;
    let v: i32 = -1;
    if (JS_ToInt32(ctx, &v, nt) < 0) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    return v;
}

fn isNode(ctx: *JSContext, val: JSValue): bool {
    return getNodeType(ctx, val) >= 0;
}

fn getParentNode(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    const p = jsGetProp(ctx, node, "parentNode");
    if (jsIsObj(p)) return p;
    JS_FreeValue(ctx, p);
    return jsNull();
}

fn getFirstChild(ctx: *JSContext, node: JSValue): JSValue {
    return jsGetProp(ctx, node, "firstChild");
}

fn getNextSibling(ctx: *JSContext, node: JSValue): JSValue {
    return jsGetProp(ctx, node, "nextSibling");
}

fn getJsStringLength(ctx: *JSContext, s_val: JSValue): u32 {
    if (s_val.tag != JS_TAG_STRING) return 0;
    const len_v = unsafe { JS_GetPropertyStr(ctx, s_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    return jsToUint32(ctx, len_v);
}

fn getChildNodesProp(ctx: *JSContext, node: JSValue): JSValue {
    const cn = jsGetProp(ctx, node, "childNodes");
    if (jsIsObj(cn)) return cn;
    JS_FreeValue(ctx, cn);
    const ch = jsGetProp(ctx, node, "_children");
    if (jsIsObj(ch)) return ch;
    JS_FreeValue(ctx, ch);
    return jsUndefined();
}

fn getArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!jsIsObj(arr)) return 0;
    const lv = jsGetProp(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    return jsToUint32(ctx, lv);
}

fn getNodeLength(ctx: *JSContext, node: JSValue): u32 {
    const nt = getNodeType(ctx, node);
    if (nt == 3 || nt == 4 || nt == 7 || nt == 8) {
        const d = jsGetProp(ctx, node, "data");
        defer JS_FreeValue(ctx, d);
        if (d.tag == JS_TAG_STRING) {
            return getJsStringLength(ctx, d);
        }
        const tc = jsGetProp(ctx, node, "textContent");
        defer JS_FreeValue(ctx, tc);
        if (tc.tag == JS_TAG_STRING) {
            return getJsStringLength(ctx, tc);
        }
        return 0;
    }
    const cn = getChildNodesProp(ctx, node);
    defer JS_FreeValue(ctx, cn);
    return getArrayLen(ctx, cn);
}

fn getChildIndexInParent(ctx: *JSContext, node: JSValue): i32 {
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return -1;

    const cn = getChildNodesProp(ctx, parent);
    defer JS_FreeValue(ctx, cn);
    if (jsIsObj(cn)) {
        const len = getArrayLen(ctx, cn);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            const matched = jsSameObj(item, node);
            JS_FreeValue(ctx, item);
            if (matched) return @intCast(i);
        }
    }

    let idx: i32 = 0;
    let cur = getFirstChild(ctx, parent);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 100000) : (guard += 1) {
        if (jsSameObj(cur, node)) {
            JS_FreeValue(ctx, cur);
            return idx;
        }
        const next = getNextSibling(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
        idx += 1;
    }
    JS_FreeValue(ctx, cur);
    return -1;
}

fn getRangeRoot(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return JS_DupValue(ctx, node);
    let cur = JS_DupValue(ctx, node);
    let guard: usize = 0;
    while (guard < 4096) : (guard += 1) {
        const p = jsGetProp(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

fn isInclusiveAncestorNode(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (jsSameObj(a, b)) return true;
    let cur = getParentNode(ctx, b);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 4096) : (guard += 1) {
        if (jsSameObj(cur, a)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const p = getParentNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn findChildUnderAncestor(ctx: *JSContext, ancestor: JSValue, descendant: JSValue): JSValue {
    let cur = JS_DupValue(ctx, descendant);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 4096) : (guard += 1) {
        const p = getParentNode(ctx, cur);
        if (jsSameObj(p, ancestor)) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn childIndexBySibling(ctx: *JSContext, parent: JSValue, child: JSValue): u32 {
    const cn = getChildNodesProp(ctx, parent);
    defer JS_FreeValue(ctx, cn);
    if (jsIsObj(cn)) {
        const len = getArrayLen(ctx, cn);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            const matched = jsSameObj(item, child);
            JS_FreeValue(ctx, item);
            if (matched) return i;
        }
    }

    let idx: u32 = 0;
    let sib = getFirstChild(ctx, parent);
    let guard: usize = 0;
    while (jsIsObj(sib) && !jsSameObj(sib, child) && guard < 100000) : (guard += 1) {
        idx += 1;
        const next = getNextSibling(ctx, sib);
        JS_FreeValue(ctx, sib);
        sib = next;
    }
    JS_FreeValue(ctx, sib);
    return idx;
}

fn compareBoundaryPointsInternal(ctx: *JSContext, nodeA: JSValue, offsetA: u32, nodeB: JSValue, offsetB: u32): i32 {
    if (jsSameObj(nodeA, nodeB)) {
        if (offsetA == offsetB) return 0;
        return if (offsetA < offsetB) -1 else 1;
    }

    if (isInclusiveAncestorNode(ctx, nodeA, nodeB)) {
        const child = findChildUnderAncestor(ctx, nodeA, nodeB);
        defer JS_FreeValue(ctx, child);
        if (jsIsObj(child)) {
            const idx = childIndexBySibling(ctx, nodeA, child);
            return if (idx < offsetA) 1 else -1;
        }
    }

    if (isInclusiveAncestorNode(ctx, nodeB, nodeA)) {
        const child = findChildUnderAncestor(ctx, nodeB, nodeA);
        defer JS_FreeValue(ctx, child);
        if (jsIsObj(child)) {
            const idx = childIndexBySibling(ctx, nodeB, child);
            return if (offsetB <= idx) 1 else -1;
        }
    }

    let ancestorsA = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (anc of ancestorsA.items) {
            JS_FreeValue(ctx, anc);
        }
    }

    let cur = JS_DupValue(ctx, nodeA);
    let guardA: usize = 0;
    while (jsIsObj(cur) && guardA < 4096) : (guardA += 1) {
        * = ancestorsA.push(cur) catch {
            JS_FreeValue(ctx, cur);
            break;
        };
        cur = getParentNode(ctx, cur);
    }
    if (!jsIsObj(cur)) {
        JS_FreeValue(ctx, cur);
    }

    let curB = JS_DupValue(ctx, nodeB);
    let prevB = jsNull();
    defer {
        JS_FreeValue(ctx, curB);
        JS_FreeValue(ctx, prevB);
    }

    let guardB: usize = 0;
    while (jsIsObj(curB) && guardB < 4096) : (guardB += 1) {
        let idxA: usize = 0;
        let found = false;
        while (idxA < ancestorsA.items.len) : (idxA += 1) {
            if (jsSameObj(ancestorsA.items[idxA], curB)) {
                found = true;
                break;
            }
        }
        if (found && idxA > 0 && jsIsObj(prevB)) {
            const childA = ancestorsA.items[idxA - 1];
            let s = getNextSibling(ctx, childA);
            let sguard: usize = 0;
            while (jsIsObj(s) && sguard < 100000) : (sguard += 1) {
                if (jsSameObj(s, prevB)) {
                    JS_FreeValue(ctx, s);
                    return -1;
                }
                const next = getNextSibling(ctx, s);
                JS_FreeValue(ctx, s);
                s = next;
            }
            JS_FreeValue(ctx, s);
            return 1;
        }
        JS_FreeValue(ctx, prevB);
        prevB = curB;
        curB = getParentNode(ctx, prevB);
    }

    const cmp_fn = jsGetProp(ctx, nodeA, "compareDocumentPosition");
    defer JS_FreeValue(ctx, cmp_fn);
    if (JS_IsFunction(ctx, cmp_fn)) {
        let args: [1]JSValue = [nodeB];
        const pos_v = jsClearException(ctx, JS_Call(ctx, cmp_fn, nodeA, 1, unsafe { @ptrCast(&args[0]) }));
        defer JS_FreeValue(ctx, pos_v);
        let pos: i32 = 0;
        if (JS_ToInt32(ctx, &pos, pos_v) == 0) {
            if ((pos & 4) != 0) return -1;
            if ((pos & 2) != 0) return 1;
        }
    }
    return 0;
}

fn updateRangeCollapsed(data: *RangeData) {
    data.collapsed = jsSameObj(data.start_container, data.end_container) && data.start_offset == data.end_offset;
}

fn notifySelectionMutated(ctx: *JSContext, range_obj: JSValue) {
    const sel = jsGetProp(ctx, range_obj, "_selection");
    defer JS_FreeValue(ctx, sel);
    if (!jsIsObj(sel)) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cb = jsGetProp(ctx, global, "selOnRangeMutated");
    defer JS_FreeValue(ctx, cb);
    if (JS_IsFunction(ctx, cb)) {
        let args: [2]JSValue = [sel, range_obj];
        const r = jsClearException(ctx, JS_Call(ctx, cb, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, r);
    }
}

fn notifySelectionMutatedPoints(ctx: *JSContext, range_obj: JSValue, sc: JSValue, so: u32, ec: JSValue, eo: u32, is_set_start: bool) {
    const sel = jsGetProp(ctx, range_obj, "_selection");
    defer JS_FreeValue(ctx, sel);
    if (!jsIsObj(sel)) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cb = jsGetProp(ctx, global, "selOnRangeMutated");
    defer JS_FreeValue(ctx, cb);
    if (JS_IsFunction(ctx, cb)) {
        let args: [7]JSValue = [sel, range_obj, sc, jsInt(@intCast(so)), ec, jsInt(@intCast(eo)), jsBool(is_set_start)];
        const r = jsClearException(ctx, JS_Call(ctx, cb, jsUndefined(), 7, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, r);
    }
}

fn computeCommonAncestor(ctx: *JSContext, start_c: JSValue, end_c: JSValue): JSValue {
    if (!jsIsObj(start_c)) return JS_DupValue(ctx, start_c);
    let container = JS_DupValue(ctx, start_c);
    let guard: usize = 0;
    while (jsIsObj(container) && guard < 4096) : (guard += 1) {
        if (isInclusiveAncestorNode(ctx, container, end_c)) {
            return container;
        }
        const p = getParentNode(ctx, container);
        JS_FreeValue(ctx, container);
        container = p;
    }
    JS_FreeValue(ctx, container);
    return JS_DupValue(ctx, start_c);
}

fn jsStringSlice(ctx: *JSContext, s_val: JSValue, start: u32, end_opt: u32?): JSValue {
    if (s_val.tag != JS_TAG_STRING && !jsIsObj(s_val)) return jsNewString(ctx, "");
    const slice_fn = jsClearException(ctx, unsafe { JS_GetPropertyStr(ctx, s_val, "slice") });
    defer JS_FreeValue(ctx, slice_fn);
    if (!JS_IsFunction(ctx, slice_fn)) return jsNewString(ctx, "");
    if (end_val := end_opt) {
        let args: [2]JSValue = [jsInt(@intCast(start)), jsInt(@intCast(end_val))];
        return jsClearException(ctx, JS_Call(ctx, slice_fn, s_val, 2, unsafe { @ptrCast(&args[0]) }));
    }
    let args: [1]JSValue = [jsInt(@intCast(start))];
    return jsClearException(ctx, JS_Call(ctx, slice_fn, s_val, 1, unsafe { @ptrCast(&args[0]) }));
}

fn getNodeDataOrTextVal(ctx: *JSContext, node: JSValue): JSValue {
    const d = jsGetProp(ctx, node, "data");
    if (d.tag == JS_TAG_STRING) return d;
    JS_FreeValue(ctx, d);
    const tc = jsGetProp(ctx, node, "textContent");
    if (tc.tag == JS_TAG_STRING) return tc;
    JS_FreeValue(ctx, tc);
    return jsNewString(ctx, "");
}

fn setNodeDataOrText(ctx: *JSContext, node: JSValue, val: JSValue) {
    const d = jsGetProp(ctx, node, "data");
    const is_str = d.tag == JS_TAG_STRING;
    JS_FreeValue(ctx, d);
    if (is_str) {
        unsafe { * = JS_SetPropertyStr(ctx, node, "data", JS_DupValue(ctx, val)); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, node, "textContent", JS_DupValue(ctx, val)); }
    }
}

fn appendJsString(ctx: *JSContext, buf: *OwnedBytes, s_val: JSValue) {
    if (s_val.tag != JS_TAG_STRING) return;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, s_val, 0);
    if (cstr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return;
    }
    defer JS_FreeCString(ctx, cstr);
    if (len > 0) {
        * = buf.appendSlice(unsafe { cstr.?[0..len] }) catch return;
    }
}

// ---- Finalizers & GC Mark ----

@c fn qjs_range_finalizer(rt: *JSRuntime, val: JSValue) {
    let cid: u32 = g_range_class_id;
    let ptr = JS_GetOpaque(val, cid);
    if (ptr == null) {
        cid = g_static_range_class_id;
        ptr = JS_GetOpaque(val, cid);
    }
    if (ptr == null) {
        cid = g_abstract_range_class_id;
        ptr = JS_GetOpaque(val, cid);
    }
    if (p := ptr) {
        const data = unsafe { @as(*RangeData, @ptrCast(p)) };
        if (data.is_live) {
            liveRangeRemove(data);
        }
        JS_FreeValueRT(rt, data.start_container);
        JS_FreeValueRT(rt, data.end_container);
        // QuickJS GC finalizer owns freeing the heap-allocated RangeData opaque struct.
        unsafe {
            std.heap.c_allocator.destroy(data);
        }
    }
}

@c fn qjs_range_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr = JS_GetOpaque(val, g_range_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_static_range_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_abstract_range_class_id);
    if (p := ptr) {
        const data = unsafe { @as(*RangeData, @ptrCast(p)) };
        JS_MarkValue(rt, data.start_container, mark_func);
        JS_MarkValue(rt, data.end_container, mark_func);
    }
}

// ---- Constructors ----

@c fn qjs_abstract_range_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_static_range_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'StaticRange': Please use the 'new' operator.");
    }
    if (argc < 1 || !jsIsObj(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to construct 'StaticRange': 1 argument required.");
    }
    const init_obj = unsafe { argv[0] };
    const sc = jsGetProp(ctx, init_obj, "startContainer");
    const ec = jsGetProp(ctx, init_obj, "endContainer");
    const so_v = jsGetProp(ctx, init_obj, "startOffset");
    const eo_v = jsGetProp(ctx, init_obj, "endOffset");
    defer {
        JS_FreeValue(ctx, so_v);
        JS_FreeValue(ctx, eo_v);
    }

    const sc_nt = getNodeType(ctx, sc);
    const ec_nt = getNodeType(ctx, ec);
    if (sc_nt < 0 || ec_nt < 0) {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return webidlThrowTypeError(ctx, "Failed to construct 'StaticRange': startContainer and endContainer must be Nodes.");
    }
    if (jsIsUndefined(so_v) || jsIsUndefined(eo_v)) {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return webidlThrowTypeError(ctx, "Failed to construct 'StaticRange': startOffset and endOffset are required.");
    }
    if (sc_nt == 10 || sc_nt == 2 || ec_nt == 10 || ec_nt == 2) {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return webidlThrowDOMException(ctx, "The node provided is of an invalid type.", "InvalidNodeTypeError");
    }

    const so = jsToUint32(ctx, so_v);
    const eo = jsToUint32(ctx, eo_v);

    // QuickJS opaque pointer lifecycle boundary (freed in qjs_range_finalizer).
    let data = unsafe { std.heap.c_allocator.create(RangeData) } catch {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return jsException();
    };
    data.* = RangeData{
        start_container: sc,
        start_offset: so,
        end_container: ec,
        end_offset: eo,
        collapsed: jsSameObj(sc, ec) && so == eo,
        is_live: false,
    };

    const obj = JS_NewObjectClass(ctx, g_static_range_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.start_container);
        JS_FreeValue(ctx, data.end_container);
        // QuickJS GC finalizer owns freeing the heap-allocated RangeData opaque struct.
        unsafe {
            std.heap.c_allocator.destroy(data);
        }
        return jsException();
    }
    const nt_proto = jsGetProp(ctx, new_target, "prototype");
    if (jsIsObj(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

fn createRangeObject(ctx: *JSContext, proto_override: JSValue?, sc: JSValue, so: u32, ec: JSValue, eo: u32): JSValue {
    // QuickJS opaque pointer lifecycle boundary (freed in qjs_range_finalizer).
    let data = unsafe { std.heap.c_allocator.create(RangeData) } catch return jsException();
    data.* = RangeData{
        start_container: JS_DupValue(ctx, sc),
        start_offset: so,
        end_container: JS_DupValue(ctx, ec),
        end_offset: eo,
        collapsed: jsSameObj(sc, ec) && so == eo,
        is_live: true,
    };

    const obj = JS_NewObjectClass(ctx, g_range_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.start_container);
        JS_FreeValue(ctx, data.end_container);
        // QuickJS GC finalizer owns freeing the heap-allocated RangeData opaque struct.
        unsafe {
            std.heap.c_allocator.destroy(data);
        }
        return jsException();
    }
    if (p := proto_override) {
        if (jsIsObj(p)) {
            * = JS_SetPrototype(ctx, obj, p);
        }
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    liveRangeAdd(ctx, data);
    return obj;
}

@c fn qjs_range_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Range': Please use the 'new' operator.");
    }
    let doc = jsNull();
    if (argc >= 1 && isNode(ctx, unsafe { argv[0] })) {
        doc = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gdoc = jsGetProp(ctx, global, "document");
        if (jsIsObj(gdoc)) {
            doc = gdoc;
        } else {
            JS_FreeValue(ctx, gdoc);
        }
    }
    defer JS_FreeValue(ctx, doc);

    const nt_proto = jsGetProp(ctx, new_target, "prototype");
    defer JS_FreeValue(ctx, nt_proto);
    return createRangeObject(ctx, nt_proto, doc, 0, doc, 0);
}

// ---- AbstractRange Getters ----

@c fn qjs_ar_get_start_container(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abstract_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.start_container);
}

@c fn qjs_ar_get_start_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abstract_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return jsInt(@intCast(data.start_offset));
}

@c fn qjs_ar_get_end_container(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abstract_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.end_container);
}

@c fn qjs_ar_get_end_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abstract_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return jsInt(@intCast(data.end_offset));
}

@c fn qjs_ar_get_collapsed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abstract_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return jsBool(data.collapsed);
}

// ---- Range Getters & Methods ----

@c fn qjs_range_get_common_ancestor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    return computeCommonAncestor(ctx, data.start_container, data.end_container);
}

fn rangeSetStartInternal(ctx: *JSContext, range_obj: JSValue, data: *RangeData, node: JSValue, off: u32): JSValue {
    const nt = getNodeType(ctx, node);
    if (nt < 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setStart' on 'Range': parameter 1 is not of type 'Node'.");
    }
    if (nt == 10) {
        return webidlThrowDOMException(ctx, "DocumentType node cannot be used.", "InvalidNodeTypeError");
    }
    if (off > getNodeLength(ctx, node)) {
        return webidlThrowDOMException(ctx, "The offset is larger than the node's length.", "IndexSizeError");
    }

    JS_FreeValue(ctx, data.start_container);
    data.start_container = JS_DupValue(ctx, node);
    data.start_offset = off;

    const r1 = getRangeRoot(ctx, node);
    const r2 = getRangeRoot(ctx, data.end_container);
    const same_root = jsSameObj(r1, r2);
    JS_FreeValue(ctx, r1);
    JS_FreeValue(ctx, r2);

    if (!same_root) {
        const old_ec = JS_DupValue(ctx, data.end_container);
        const old_eo = data.end_offset;
        JS_FreeValue(ctx, data.end_container);
        data.end_container = JS_DupValue(ctx, node);
        data.end_offset = off;
        liveRangeSyncKeys(data);
        updateRangeCollapsed(data);
        notifySelectionMutatedPoints(ctx, range_obj, node, off, old_ec, old_eo, true);
        JS_FreeValue(ctx, old_ec);
        return jsUndefined();
    }

    if (compareBoundaryPointsInternal(ctx, node, off, data.end_container, data.end_offset) > 0) {
        JS_FreeValue(ctx, data.end_container);
        data.end_container = JS_DupValue(ctx, node);
        data.end_offset = off;
    }
    liveRangeSyncKeys(data);
    updateRangeCollapsed(data);
    notifySelectionMutated(ctx, range_obj);
    return jsUndefined();
}

fn rangeSetEndInternal(ctx: *JSContext, range_obj: JSValue, data: *RangeData, node: JSValue, off: u32): JSValue {
    const nt = getNodeType(ctx, node);
    if (nt < 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setEnd' on 'Range': parameter 1 is not of type 'Node'.");
    }
    if (nt == 10) {
        return webidlThrowDOMException(ctx, "DocumentType node cannot be used.", "InvalidNodeTypeError");
    }
    if (off > getNodeLength(ctx, node)) {
        return webidlThrowDOMException(ctx, "The offset is larger than the node's length.", "IndexSizeError");
    }

    JS_FreeValue(ctx, data.end_container);
    data.end_container = JS_DupValue(ctx, node);
    data.end_offset = off;

    const r1 = getRangeRoot(ctx, node);
    const r2 = getRangeRoot(ctx, data.start_container);
    const same_root = jsSameObj(r1, r2);
    JS_FreeValue(ctx, r1);
    JS_FreeValue(ctx, r2);

    if (!same_root) {
        const old_sc = JS_DupValue(ctx, data.start_container);
        const old_so = data.start_offset;
        JS_FreeValue(ctx, data.start_container);
        data.start_container = JS_DupValue(ctx, node);
        data.start_offset = off;
        liveRangeSyncKeys(data);
        updateRangeCollapsed(data);
        notifySelectionMutatedPoints(ctx, range_obj, old_sc, old_so, node, off, false);
        JS_FreeValue(ctx, old_sc);
        return jsUndefined();
    }

    if (compareBoundaryPointsInternal(ctx, node, off, data.start_container, data.start_offset) < 0) {
        JS_FreeValue(ctx, data.start_container);
        data.start_container = JS_DupValue(ctx, node);
        data.start_offset = off;
    }
    liveRangeSyncKeys(data);
    updateRangeCollapsed(data);
    notifySelectionMutated(ctx, range_obj);
    return jsUndefined();
}

@c fn qjs_range_set_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 2 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setStart' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const off = jsToUint32(ctx, unsafe { argv[1] });
    return rangeSetStartInternal(ctx, this_val, data, unsafe { argv[0] }, off);
}

@c fn qjs_range_set_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 2 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setEnd' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const off = jsToUint32(ctx, unsafe { argv[1] });
    return rangeSetEndInternal(ctx, this_val, data, unsafe { argv[0] }, off);
}

@c fn qjs_range_set_start_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setStartBefore' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "The node provided has no parent.", "InvalidNodeTypeError");
    }
    const idx = getChildIndexInParent(ctx, node);
    const off: u32 = if (idx >= 0) @intCast(idx) else 0;
    return rangeSetStartInternal(ctx, this_val, data, parent, off);
}

@c fn qjs_range_set_start_after(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setStartAfter' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "The node provided has no parent.", "InvalidNodeTypeError");
    }
    const idx = getChildIndexInParent(ctx, node);
    const off: u32 = if (idx >= 0) @intCast(idx + 1) else 1;
    return rangeSetStartInternal(ctx, this_val, data, parent, off);
}

@c fn qjs_range_set_end_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setEndBefore' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "The node provided has no parent.", "InvalidNodeTypeError");
    }
    const idx = getChildIndexInParent(ctx, node);
    const off: u32 = if (idx >= 0) @intCast(idx) else 0;
    return rangeSetEndInternal(ctx, this_val, data, parent, off);
}

@c fn qjs_range_set_end_after(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setEndAfter' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "The node provided has no parent.", "InvalidNodeTypeError");
    }
    const idx = getChildIndexInParent(ctx, node);
    const off: u32 = if (idx >= 0) @intCast(idx + 1) else 1;
    return rangeSetEndInternal(ctx, this_val, data, parent, off);
}

@c fn qjs_range_collapse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const to_start = argc >= 1 && jsToBool(ctx, unsafe { argv[0] });
    if (to_start) {
        JS_FreeValue(ctx, data.end_container);
        data.end_container = JS_DupValue(ctx, data.start_container);
        data.end_offset = data.start_offset;
    } else {
        JS_FreeValue(ctx, data.start_container);
        data.start_container = JS_DupValue(ctx, data.end_container);
        data.start_offset = data.end_offset;
    }
    liveRangeSyncKeys(data);
    data.collapsed = true;
    notifySelectionMutated(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_range_select_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'selectNode' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "The node provided has no parent.", "InvalidNodeTypeError");
    }
    const idx = getChildIndexInParent(ctx, node);
    const start_off: u32 = if (idx >= 0) @intCast(idx) else 0;
    const end_off: u32 = if (idx >= 0) @intCast(idx + 1) else 1;
    const r1 = rangeSetStartInternal(ctx, this_val, data, parent, start_off);
    if (jsIsException(r1)) return r1;
    JS_FreeValue(ctx, r1);
    return rangeSetEndInternal(ctx, this_val, data, parent, end_off);
}

@c fn qjs_range_select_node_contents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'selectNodeContents' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "DocumentType node cannot be used.", "InvalidNodeTypeError");
    }
    JS_FreeValue(ctx, data.start_container);
    JS_FreeValue(ctx, data.end_container);
    data.start_container = JS_DupValue(ctx, node);
    data.start_offset = 0;
    data.end_container = JS_DupValue(ctx, node);
    data.end_offset = getNodeLength(ctx, node);
    liveRangeSyncKeys(data);
    updateRangeCollapsed(data);
    notifySelectionMutated(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_range_compare_boundary_points(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (!webidlRequireArgc(ctx, argc, 2, "Range", "compareBoundaryPoints")) return jsException();
    const h = jsToUint32(ctx, unsafe { argv[0] }) & 0xFFFF;
    if (h > 3) {
        return webidlThrowDOMException(ctx, "Invalid compare how type", "NotSupportedError");
    }
    const src_val = unsafe { argv[1] };
    const src_ptr = JS_GetOpaque(src_val, g_range_class_id);
    if (src_ptr == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'compareBoundaryPoints' on 'Range': parameter 2 is not of type 'Range'.");
    }
    const src = unsafe { @as(*RangeData, @ptrCast(src_ptr.?)) };

    const r1 = getRangeRoot(ctx, data.start_container);
    const r2 = getRangeRoot(ctx, src.start_container);
    const same_root = jsSameObj(r1, r2);
    JS_FreeValue(ctx, r1);
    JS_FreeValue(ctx, r2);
    if (!same_root) {
        return webidlThrowDOMException(ctx, "The two ranges are not in the same tree.", "WrongDocumentError");
    }

    let this_node = data.start_container;
    let this_off = data.start_offset;
    let src_node = src.start_container;
    let src_off = src.start_offset;

    if (h == 1) {
        this_node = data.end_container;
        this_off = data.end_offset;
    } else if (h == 2) {
        this_node = data.end_container;
        this_off = data.end_offset;
        src_node = src.end_container;
        src_off = src.end_offset;
    } else if (h == 3) {
        src_node = src.end_container;
        src_off = src.end_offset;
    }

    return jsInt(compareBoundaryPointsInternal(ctx, this_node, this_off, src_node, src_off));
}

@c fn qjs_range_clone_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const cloned = createRangeObject(ctx, null, data.start_container, data.start_offset, data.end_container, data.end_offset);
    if (!jsIsException(cloned)) {
        webidlBindReceiverRealmProtoWithMark(ctx, cloned, this_val, "Range");
    }
    return cloned;
}

@c fn qjs_range_detach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    return jsUndefined();
}

fn toStringWalk(ctx: *JSContext, n: JSValue, data: *const RangeData, buf: *OwnedBytes) {
    if (!jsIsObj(n)) return;
    const nt = getNodeType(ctx, n);
    if (nt == 3) {
        const txt = getNodeDataOrTextVal(ctx, n);
        defer JS_FreeValue(ctx, txt);
        const len = getJsStringLength(ctx, txt);
        const s_cmp = compareBoundaryPointsInternal(ctx, n, 0, data.start_container, data.start_offset);
        const e_cmp = compareBoundaryPointsInternal(ctx, n, len, data.end_container, data.end_offset);
        if (jsSameObj(n, data.start_container) && jsSameObj(n, data.end_container)) {
            const sub = jsStringSlice(ctx, txt, data.start_offset, data.end_offset);
            defer JS_FreeValue(ctx, sub);
            appendJsString(ctx, buf, sub);
        } else if (jsSameObj(n, data.start_container)) {
            const sub = jsStringSlice(ctx, txt, data.start_offset, null);
            defer JS_FreeValue(ctx, sub);
            appendJsString(ctx, buf, sub);
        } else if (jsSameObj(n, data.end_container)) {
            const sub = jsStringSlice(ctx, txt, 0, data.end_offset);
            defer JS_FreeValue(ctx, sub);
            appendJsString(ctx, buf, sub);
        } else if ((s_cmp >= 0 && e_cmp <= 0) ||
            (compareBoundaryPointsInternal(ctx, n, len, data.start_container, data.start_offset) > 0 &&
             compareBoundaryPointsInternal(ctx, n, 0, data.end_container, data.end_offset) < 0))
        {
            appendJsString(ctx, buf, txt);
        }
        return;
    }

    const cn = getChildNodesProp(ctx, n);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        toStringWalk(ctx, ch, data, buf);
        JS_FreeValue(ctx, ch);
    }
}

@c fn qjs_range_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (data.collapsed) return jsNewString(ctx, "");

    const sc_nt = getNodeType(ctx, data.start_container);
    if (jsSameObj(data.start_container, data.end_container) && (sc_nt == 3 || sc_nt == 8)) {
        const txt = getNodeDataOrTextVal(ctx, data.start_container);
        defer JS_FreeValue(ctx, txt);
        return jsStringSlice(ctx, txt, data.start_offset, data.end_offset);
    }

    let buf = OwnedBytes.init(std.heap.c_allocator);

    if (jsSameObj(data.start_container, data.end_container) && sc_nt == 1) {
        const cn = getChildNodesProp(ctx, data.start_container);
        defer JS_FreeValue(ctx, cn);
        const len = getArrayLen(ctx, cn);
        const end_idx = @min(data.end_offset, len);
        let i = data.start_offset;
        while (i < end_idx) : (i += 1) {
            const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            defer JS_FreeValue(ctx, ch);
            if (jsIsObj(ch)) {
                const cnt = getNodeType(ctx, ch);
                if (cnt == 3) {
                    const tv = getNodeDataOrTextVal(ctx, ch);
                    defer JS_FreeValue(ctx, tv);
                    appendJsString(ctx, &buf, tv);
                } else {
                    const tc = jsGetProp(ctx, ch, "textContent");
                    defer JS_FreeValue(ctx, tc);
                    appendJsString(ctx, &buf, tc);
                }
            }
        }
        return jsNewString(ctx, buf.items);
    }

    const root = computeCommonAncestor(ctx, data.start_container, data.end_container);
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root)) return jsNewString(ctx, "");
    toStringWalk(ctx, root, data, &buf);
    return jsNewString(ctx, buf.items);
}

@c fn qjs_range_compare_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 2 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'comparePoint' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const off = jsToUint32(ctx, unsafe { argv[1] });
    const r1 = getRangeRoot(ctx, node);
    defer JS_FreeValue(ctx, r1);
    const r2 = getRangeRoot(ctx, data.start_container);
    defer JS_FreeValue(ctx, r2);
    const same_root = jsSameObj(r1, r2);
    if (!same_root) {
        const is_collapsed = jsSameObj(data.start_container, data.end_container) && data.start_offset == data.end_offset;
        if (is_collapsed) {
            let cur_root = JS_DupValue(ctx, r1);
            let same_shadow_root = false;
            let guard: usize = 0;
            while (guard < 64) : (guard += 1) {
                const host = jsGetProp(ctx, cur_root, "host");
                if (!jsIsObj(host)) {
                    JS_FreeValue(ctx, host);
                    break;
                }
                const next_root = getRangeRoot(ctx, host);
                JS_FreeValue(ctx, host);
                JS_FreeValue(ctx, cur_root);
                cur_root = next_root;
                if (jsSameObj(cur_root, r2)) {
                    same_shadow_root = true;
                    break;
                }
            }
            JS_FreeValue(ctx, cur_root);
            if (same_shadow_root) {
                return jsInt(-1);
            }
        }
        return webidlThrowDOMException(ctx, "The node is not in the same tree as the range.", "WrongDocumentError");
    }
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "DocumentType node cannot be used.", "InvalidNodeTypeError");
    }
    if (off > getNodeLength(ctx, node)) {
        return webidlThrowDOMException(ctx, "The offset is larger than the node's length.", "IndexSizeError");
    }
    if (compareBoundaryPointsInternal(ctx, node, off, data.start_container, data.start_offset) < 0) return jsInt(-1);
    if (compareBoundaryPointsInternal(ctx, node, off, data.end_container, data.end_offset) > 0) return jsInt(1);
    return jsInt(0);
}

@c fn qjs_range_is_point_in_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 2 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isPointInRange' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const off = jsToUint32(ctx, unsafe { argv[1] });
    const r1 = getRangeRoot(ctx, node);
    const r2 = getRangeRoot(ctx, data.start_container);
    const same_root = jsSameObj(r1, r2);
    JS_FreeValue(ctx, r1);
    JS_FreeValue(ctx, r2);
    if (!same_root) return jsBool(false);
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "DocumentType node cannot be used.", "InvalidNodeTypeError");
    }
    if (off > getNodeLength(ctx, node)) {
        return webidlThrowDOMException(ctx, "The offset is larger than the node's length.", "IndexSizeError");
    }
    const in_range = compareBoundaryPointsInternal(ctx, node, off, data.start_container, data.start_offset) >= 0 &&
        compareBoundaryPointsInternal(ctx, node, off, data.end_container, data.end_offset) <= 0;
    return jsBool(in_range);
}

@c fn qjs_range_intersects_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1 || !isNode(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'intersectsNode' on 'Range': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    const r1 = getRangeRoot(ctx, node);
    const r2 = getRangeRoot(ctx, data.start_container);
    const same_root = jsSameObj(r1, r2);
    JS_FreeValue(ctx, r1);
    JS_FreeValue(ctx, r2);
    if (!same_root) return jsBool(false);

    const parent = getParentNode(ctx, node);
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsBool(true);

    const idx = childIndexBySibling(ctx, parent, node);
    const hit = compareBoundaryPointsInternal(ctx, parent, idx, data.end_container, data.end_offset) < 0 &&
        compareBoundaryPointsInternal(ctx, parent, idx + 1, data.start_container, data.start_offset) > 0;
    return jsBool(hit);
}

fn deleteCollectNodes(ctx: *JSContext, n: JSValue, root: JSValue, data: *const RangeData, to_remove: *ManagedVec<JSValue>) {
    if (!jsIsObj(n)) return;
    const nt = getNodeType(ctx, n);
    if (rangeIsCharDataType(nt)) {
        if (jsSameObj(n, data.start_container)) {
            const txt = getNodeDataOrTextVal(ctx, n);
            defer JS_FreeValue(ctx, txt);
            const len = getJsStringLength(ctx, txt);
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            const del_cnt: u32 = if (len > data.start_offset) len - data.start_offset else 0;
            rangeReplaceCharData(ctx, n, data.start_offset, del_cnt, empty_s);
            return;
        }
        if (jsSameObj(n, data.end_container)) {
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            rangeReplaceCharData(ctx, n, 0, data.end_offset, empty_s);
            return;
        }
    }

    if (!jsSameObj(n, root) && !jsSameObj(n, data.start_container) && !jsSameObj(n, data.end_container) &&
        !isInclusiveAncestorNode(ctx, n, data.start_container) && !isInclusiveAncestorNode(ctx, n, data.end_container))
    {
        const p = getParentNode(ctx, n);
        defer JS_FreeValue(ctx, p);
        if (jsIsObj(p)) {
            const idx = childIndexBySibling(ctx, p, n);
            if (compareBoundaryPointsInternal(ctx, p, idx, data.start_container, data.start_offset) >= 0 &&
                compareBoundaryPointsInternal(ctx, p, idx + 1, data.end_container, data.end_offset) <= 0)
            {
                * = to_remove.push(JS_DupValue(ctx, n)) catch {};
            }
        }
        return;
    }

    const cn = getChildNodesProp(ctx, n);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        deleteCollectNodes(ctx, ch, root, data, to_remove);
        JS_FreeValue(ctx, ch);
    }
}

@c fn qjs_range_delete_contents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (data.collapsed || !jsIsObj(data.start_container) || !jsIsObj(data.end_container)) return jsUndefined();

    const sc = JS_DupValue(ctx, data.start_container);
    defer JS_FreeValue(ctx, sc);
    const so = data.start_offset;
    const eo = data.end_offset;

    if (jsSameObj(sc, data.end_container)) {
        if (rangeIsCharDataType(getNodeType(ctx, sc))) {
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            const del_cnt: u32 = if (eo > so) eo - so else 0;
            rangeReplaceCharData(ctx, sc, so, del_cnt, empty_s);
            * = rangeSetStartInternal(ctx, this_val, data, sc, so);
            * = rangeSetEndInternal(ctx, this_val, data, sc, so);
            return jsUndefined();
        }
        const cn = getChildNodesProp(ctx, sc);
        defer JS_FreeValue(ctx, cn);
        const rm_fn = jsGetProp(ctx, sc, "removeChild");
        defer JS_FreeValue(ctx, rm_fn);
        if (jsIsObj(cn) && JS_IsFunction(ctx, rm_fn)) {
            let i: i64 = @as(i64, @intCast(eo)) - 1;
            const min_i: i64 = @intCast(so);
            while (i >= min_i) : (i -= 1) {
                const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, @intCast(i)));
                if (jsIsObj(ch)) {
                    let args: [1]JSValue = [ch];
                    const r = jsClearException(ctx, JS_Call(ctx, rm_fn, sc, 1, unsafe { @ptrCast(&args[0]) }));
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, ch);
            }
        }
        * = rangeSetEndInternal(ctx, this_val, data, sc, so);
        return jsUndefined();
    }

    const root = computeCommonAncestor(ctx, sc, data.end_container);
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root)) return jsUndefined();

    const ec = data.end_container;
    let new_node = jsNull();
    let new_offset: u32 = 0;
    if (jsSameObj(sc, ec) || isInclusiveAncestorNode(ctx, sc, ec)) {
        new_node = JS_DupValue(ctx, sc);
        new_offset = so;
    } else {
        let ref_node = JS_DupValue(ctx, sc);
        let p = getParentNode(ctx, ref_node);
        while (jsIsObj(p) && !isInclusiveAncestorNode(ctx, p, ec)) {
            JS_FreeValue(ctx, ref_node);
            ref_node = p;
            p = getParentNode(ctx, ref_node);
        }
        if (jsIsObj(p)) {
            new_node = p;
            const idx = getChildIndexInParent(ctx, ref_node);
            new_offset = if (idx >= 0) @as(u32, @intCast(idx)) + 1 else 0;
        } else {
            new_node = JS_DupValue(ctx, sc);
            new_offset = so;
        }
        JS_FreeValue(ctx, ref_node);
    }

    let to_remove = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (item of to_remove.items) {
            JS_FreeValue(ctx, item);
        }
    }
    deleteCollectNodes(ctx, root, root, data, &to_remove);

    for (node of to_remove.items) {
        const p = getParentNode(ctx, node);
        if (jsIsObj(p)) {
            const rm_fn = jsGetProp(ctx, p, "removeChild");
            if (JS_IsFunction(ctx, rm_fn)) {
                let args: [1]JSValue = [node];
                const r = jsClearException(ctx, JS_Call(ctx, rm_fn, p, 1, unsafe { @ptrCast(&args[0]) }));
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, rm_fn);
        }
        JS_FreeValue(ctx, p);
    }

    * = rangeSetStartInternal(ctx, this_val, data, new_node, new_offset);
    * = rangeSetEndInternal(ctx, this_val, data, new_node, new_offset);
    JS_FreeValue(ctx, new_node);
    return jsUndefined();
}

fn newDocumentFragmentForNode(ctx: *JSContext, node: JSValue): JSValue {
    if (jsIsObj(node)) {
        const nt = getNodeType(ctx, node);
        const doc = if (nt == 9) JS_DupValue(ctx, node) else jsGetProp(ctx, node, "ownerDocument");
        defer JS_FreeValue(ctx, doc);
        if (jsIsObj(doc)) {
            const cdf = jsGetProp(ctx, doc, "createDocumentFragment");
            defer JS_FreeValue(ctx, cdf);
            if (JS_IsFunction(ctx, cdf)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const f = jsClearException(ctx, JS_Call(ctx, cdf, doc, 0, unsafe { @ptrCast(&dummy[0]) }));
                if (jsIsObj(f)) return f;
                JS_FreeValue(ctx, f);
            }
        }
    }
    return newDocumentFragment(ctx);
}

fn newDocumentFragment(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const df_ctor = jsGetProp(ctx, global, "DocumentFragment");
    defer JS_FreeValue(ctx, df_ctor);
    if (!JS_IsFunction(ctx, df_ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, df_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn rangeCallCloneNodeFalse(ctx: *JSContext, node: JSValue): JSValue {
    const cn_fn = jsGetProp(ctx, node, "cloneNode");
    defer JS_FreeValue(ctx, cn_fn);
    if (!JS_IsFunction(ctx, cn_fn)) return jsNull();
    let args: [1]JSValue = [jsBool(false)];
    return jsClearException(ctx, JS_Call(ctx, cn_fn, node, 1, unsafe { @ptrCast(&args[0]) }));
}

fn rangeCallCloneNodeTrue(ctx: *JSContext, node: JSValue): JSValue {
    const cn_fn = jsGetProp(ctx, node, "cloneNode");
    defer JS_FreeValue(ctx, cn_fn);
    if (!JS_IsFunction(ctx, cn_fn)) return jsNull();
    let args: [1]JSValue = [jsBool(true)];
    return jsClearException(ctx, JS_Call(ctx, cn_fn, node, 1, unsafe { @ptrCast(&args[0]) }));
}

fn rangeCallAppendChild(ctx: *JSContext, parent: JSValue, child: JSValue) {
    const app_fn = jsGetProp(ctx, parent, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (!JS_IsFunction(ctx, app_fn)) return;
    let args: [1]JSValue = [child];
    const r = jsClearException(ctx, JS_Call(ctx, app_fn, parent, 1, unsafe { @ptrCast(&args[0]) }));
    JS_FreeValue(ctx, r);
}

fn rangeConcatStrings(ctx: *JSContext, a: JSValue, b: JSValue): JSValue {
    if (a.tag != JS_TAG_STRING && !jsIsObj(a)) return JS_DupValue(ctx, b);
    const concat_fn = jsClearException(ctx, unsafe { JS_GetPropertyStr(ctx, a, "concat") });
    defer JS_FreeValue(ctx, concat_fn);
    if (!JS_IsFunction(ctx, concat_fn)) return JS_DupValue(ctx, a);
    let args: [1]JSValue = [b];
    return jsClearException(ctx, JS_Call(ctx, concat_fn, a, 1, unsafe { @ptrCast(&args[0]) }));
}

fn rangeReplaceCharData(ctx: *JSContext, node: JSValue, off: u32, count: u32, replacement: JSValue) {
    const rd_fn = jsGetProp(ctx, node, "replaceData");
    defer JS_FreeValue(ctx, rd_fn);
    if (JS_IsFunction(ctx, rd_fn)) {
        let args: [3]JSValue = [jsInt(@intCast(off)), jsInt(@intCast(count)), replacement];
        const r = jsClearException(ctx, JS_Call(ctx, rd_fn, node, 3, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, r);
        return;
    }
    const txt = getNodeDataOrTextVal(ctx, node);
    defer JS_FreeValue(ctx, txt);
    const left = jsStringSlice(ctx, txt, 0, off);
    const right = jsStringSlice(ctx, txt, off + count, null);
    defer JS_FreeValue(ctx, left);
    defer JS_FreeValue(ctx, right);
    const tmp = rangeConcatStrings(ctx, left, replacement);
    defer JS_FreeValue(ctx, tmp);
    const next = rangeConcatStrings(ctx, tmp, right);
    defer JS_FreeValue(ctx, next);
    setNodeDataOrText(ctx, node, next);
}

fn rangeIsCharDataType(nt: i32): bool {
    return nt == 3 || nt == 4 || nt == 7 || nt == 8;
}

fn rangeHasContainedDoctype(ctx: *JSContext, sc: JSValue, so: u32, ec: JSValue, eo: u32): bool {
    if (jsSameObj(sc, ec)) {
        if (so == eo || rangeIsCharDataType(getNodeType(ctx, sc))) return false;
        const cn = getChildNodesProp(ctx, sc);
        defer JS_FreeValue(ctx, cn);
        const clen = getArrayLen(ctx, cn);
        const end_idx = if (eo < clen) eo else clen;
        let i: u32 = so;
        while (i < end_idx) : (i += 1) {
            const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            const is_dt = jsIsObj(ch) && getNodeType(ctx, ch) == 10;
            JS_FreeValue(ctx, ch);
            if (is_dt) return true;
        }
        return false;
    }

    const root = computeCommonAncestor(ctx, sc, ec);
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root) || getNodeType(ctx, root) != 9) return false;

    const cn = getChildNodesProp(ctx, root);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        const is_dt = jsIsObj(ch) && getNodeType(ctx, ch) == 10;
        JS_FreeValue(ctx, ch);
        if (is_dt &&
            compareBoundaryPointsInternal(ctx, root, i, sc, so) >= 0 &&
            compareBoundaryPointsInternal(ctx, root, i + 1, ec, eo) <= 0)
        {
            return true;
        }
    }
    return false;
}

fn extractRangeInto(ctx: *JSContext, sc: JSValue, so: u32, ec: JSValue, eo: u32, frag: JSValue) {
    if (jsSameObj(sc, ec)) {
        if (so == eo) return;
        const nt = getNodeType(ctx, sc);
        if (rangeIsCharDataType(nt)) {
            const txt = getNodeDataOrTextVal(ctx, sc);
            defer JS_FreeValue(ctx, txt);
            const extracted = jsStringSlice(ctx, txt, so, eo);
            defer JS_FreeValue(ctx, extracted);
            const clone = rangeCallCloneNodeFalse(ctx, sc);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, extracted);
                rangeCallAppendChild(ctx, frag, clone);
            }
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            const del_cnt: u32 = if (eo > so) eo - so else 0;
            rangeReplaceCharData(ctx, sc, so, del_cnt, empty_s);
            return;
        }
        const cn = getChildNodesProp(ctx, sc);
        defer JS_FreeValue(ctx, cn);
        const clen = getArrayLen(ctx, cn);
        const end_idx = if (eo < clen) eo else clen;
        let to_move = ManagedVec<JSValue>.init(std.heap.c_allocator);
        defer {
            for (item of to_move.items) JS_FreeValue(ctx, item);
        }
        let i: u32 = so;
        while (i < end_idx) : (i += 1) {
            const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            if (jsIsObj(ch)) {
                * = to_move.push(ch) catch {
                    JS_FreeValue(ctx, ch);
                };
            } else {
                JS_FreeValue(ctx, ch);
            }
        }
        for (ch of to_move.items) {
            rangeCallAppendChild(ctx, frag, ch);
        }
        return;
    }

    const root = computeCommonAncestor(ctx, sc, ec);
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root)) return;

    let first_partial = jsNull();
    let last_partial = jsNull();
    defer JS_FreeValue(ctx, first_partial);
    defer JS_FreeValue(ctx, last_partial);

    let contained = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (item of contained.items) JS_FreeValue(ctx, item);
    }

    const check_first = !jsSameObj(sc, root) && !isInclusiveAncestorNode(ctx, sc, ec);
    const check_last = !jsSameObj(ec, root) && !isInclusiveAncestorNode(ctx, ec, sc);

    const cn = getChildNodesProp(ctx, root);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        if (check_first && !jsIsObj(first_partial) && isInclusiveAncestorNode(ctx, ch, sc)) {
            first_partial = ch;
            continue;
        }
        if (check_last && !jsIsObj(last_partial) && isInclusiveAncestorNode(ctx, ch, ec)) {
            last_partial = ch;
            continue;
        }
        if (compareBoundaryPointsInternal(ctx, ch, 0, sc, so) >= 0 &&
            compareBoundaryPointsInternal(ctx, ch, 0, ec, eo) < 0)
        {
            * = contained.push(ch) catch {
                JS_FreeValue(ctx, ch);
            };
        } else {
            JS_FreeValue(ctx, ch);
        }
    }

    if (jsIsObj(first_partial)) {
        const fnt = getNodeType(ctx, first_partial);
        if (rangeIsCharDataType(fnt)) {
            const txt = getNodeDataOrTextVal(ctx, sc);
            defer JS_FreeValue(ctx, txt);
            const extracted = jsStringSlice(ctx, txt, so, null);
            defer JS_FreeValue(ctx, extracted);
            const clone = rangeCallCloneNodeFalse(ctx, sc);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, extracted);
                rangeCallAppendChild(ctx, frag, clone);
            }
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            const tlen = getJsStringLength(ctx, txt);
            const del_cnt: u32 = if (tlen > so) tlen - so else 0;
            rangeReplaceCharData(ctx, sc, so, del_cnt, empty_s);
        } else {
            const clone = rangeCallCloneNodeFalse(ctx, first_partial);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                rangeCallAppendChild(ctx, frag, clone);
                const fp_len = getNodeLength(ctx, first_partial);
                extractRangeInto(ctx, sc, so, first_partial, fp_len, clone);
            }
        }
    }

    for (ch of contained.items) {
        rangeCallAppendChild(ctx, frag, ch);
    }

    if (jsIsObj(last_partial)) {
        const lnt = getNodeType(ctx, last_partial);
        if (rangeIsCharDataType(lnt)) {
            const txt = getNodeDataOrTextVal(ctx, ec);
            defer JS_FreeValue(ctx, txt);
            const extracted = jsStringSlice(ctx, txt, 0, eo);
            defer JS_FreeValue(ctx, extracted);
            const clone = rangeCallCloneNodeFalse(ctx, ec);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, extracted);
                rangeCallAppendChild(ctx, frag, clone);
            }
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            rangeReplaceCharData(ctx, ec, 0, eo, empty_s);
        } else {
            const clone = rangeCallCloneNodeFalse(ctx, last_partial);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                rangeCallAppendChild(ctx, frag, clone);
                extractRangeInto(ctx, last_partial, 0, ec, eo, clone);
            }
        }
    }
}

@c fn qjs_range_extract_contents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const frag = newDocumentFragmentForNode(ctx, data.start_container);
    if (jsIsException(frag) || !jsIsObj(frag)) return frag;
    webidlBindReceiverRealmProto(ctx, frag, this_val, "DocumentFragment");
    if (data.collapsed) return frag;
    if (rangeHasContainedDoctype(ctx, data.start_container, data.start_offset, data.end_container, data.end_offset)) {
        JS_FreeValue(ctx, frag);
        return webidlThrowDOMException(ctx, "The operation would yield an incorrect node tree.", "HierarchyRequestError");
    }

    const sc = data.start_container;
    const so = data.start_offset;
    const ec = data.end_container;
    const eo = data.end_offset;

    let new_node = jsNull();
    let new_offset: u32 = 0;
    if (jsSameObj(sc, ec) || isInclusiveAncestorNode(ctx, sc, ec)) {
        new_node = JS_DupValue(ctx, sc);
        new_offset = so;
    } else {
        let ref_node = JS_DupValue(ctx, sc);
        let p = getParentNode(ctx, ref_node);
        while (jsIsObj(p) && !isInclusiveAncestorNode(ctx, p, ec)) {
            JS_FreeValue(ctx, ref_node);
            ref_node = p;
            p = getParentNode(ctx, ref_node);
        }
        if (jsIsObj(p)) {
            new_node = p;
            const idx = getChildIndexInParent(ctx, ref_node);
            new_offset = if (idx >= 0) @as(u32, @intCast(idx)) + 1 else 0;
        } else {
            new_node = JS_DupValue(ctx, sc);
            new_offset = so;
        }
        JS_FreeValue(ctx, ref_node);
    }

    extractRangeInto(ctx, sc, so, ec, eo, frag);

    * = rangeSetStartInternal(ctx, this_val, data, new_node, new_offset);
    * = rangeSetEndInternal(ctx, this_val, data, new_node, new_offset);
    JS_FreeValue(ctx, new_node);
    return frag;
}

fn cloneRangeInto(ctx: *JSContext, sc: JSValue, so: u32, ec: JSValue, eo: u32, frag: JSValue) {
    if (jsSameObj(sc, ec)) {
        if (so == eo) return;
        const nt = getNodeType(ctx, sc);
        if (rangeIsCharDataType(nt)) {
            const txt = getNodeDataOrTextVal(ctx, sc);
            defer JS_FreeValue(ctx, txt);
            const cloned_txt = jsStringSlice(ctx, txt, so, eo);
            defer JS_FreeValue(ctx, cloned_txt);
            const clone = rangeCallCloneNodeFalse(ctx, sc);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, cloned_txt);
                rangeCallAppendChild(ctx, frag, clone);
            }
            return;
        }
        const cn = getChildNodesProp(ctx, sc);
        defer JS_FreeValue(ctx, cn);
        const clen = getArrayLen(ctx, cn);
        const end_idx = if (eo < clen) eo else clen;
        let i: u32 = so;
        while (i < end_idx) : (i += 1) {
            const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            if (jsIsObj(ch)) {
                const clone = rangeCallCloneNodeTrue(ctx, ch);
                if (jsIsObj(clone)) {
                    rangeCallAppendChild(ctx, frag, clone);
                }
                JS_FreeValue(ctx, clone);
            }
            JS_FreeValue(ctx, ch);
        }
        return;
    }

    const root = computeCommonAncestor(ctx, sc, ec);
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root)) return;

    let first_partial = jsNull();
    let last_partial = jsNull();
    defer JS_FreeValue(ctx, first_partial);
    defer JS_FreeValue(ctx, last_partial);

    let contained = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (item of contained.items) JS_FreeValue(ctx, item);
    }

    const check_first = !jsSameObj(sc, root) && !isInclusiveAncestorNode(ctx, sc, ec);
    const check_last = !jsSameObj(ec, root) && !isInclusiveAncestorNode(ctx, ec, sc);

    const cn = getChildNodesProp(ctx, root);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        if (check_first && !jsIsObj(first_partial) && isInclusiveAncestorNode(ctx, ch, sc)) {
            first_partial = ch;
            continue;
        }
        if (check_last && !jsIsObj(last_partial) && isInclusiveAncestorNode(ctx, ch, ec)) {
            last_partial = ch;
            continue;
        }
        if (compareBoundaryPointsInternal(ctx, ch, 0, sc, so) >= 0 &&
            compareBoundaryPointsInternal(ctx, ch, 0, ec, eo) < 0)
        {
            * = contained.push(ch) catch {
                JS_FreeValue(ctx, ch);
            };
        } else {
            JS_FreeValue(ctx, ch);
        }
    }

    if (jsIsObj(first_partial)) {
        const fnt = getNodeType(ctx, first_partial);
        if (rangeIsCharDataType(fnt)) {
            const txt = getNodeDataOrTextVal(ctx, sc);
            defer JS_FreeValue(ctx, txt);
            const cloned_txt = jsStringSlice(ctx, txt, so, null);
            defer JS_FreeValue(ctx, cloned_txt);
            const clone = rangeCallCloneNodeFalse(ctx, sc);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, cloned_txt);
                rangeCallAppendChild(ctx, frag, clone);
            }
        } else {
            const clone = rangeCallCloneNodeFalse(ctx, first_partial);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                rangeCallAppendChild(ctx, frag, clone);
                const fp_len = getNodeLength(ctx, first_partial);
                cloneRangeInto(ctx, sc, so, first_partial, fp_len, clone);
            }
        }
    }

    for (ch of contained.items) {
        const clone = rangeCallCloneNodeTrue(ctx, ch);
        if (jsIsObj(clone)) {
            rangeCallAppendChild(ctx, frag, clone);
        }
        JS_FreeValue(ctx, clone);
    }

    if (jsIsObj(last_partial)) {
        const lnt = getNodeType(ctx, last_partial);
        if (rangeIsCharDataType(lnt)) {
            const txt = getNodeDataOrTextVal(ctx, ec);
            defer JS_FreeValue(ctx, txt);
            const cloned_txt = jsStringSlice(ctx, txt, 0, eo);
            defer JS_FreeValue(ctx, cloned_txt);
            const clone = rangeCallCloneNodeFalse(ctx, ec);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                setNodeDataOrText(ctx, clone, cloned_txt);
                rangeCallAppendChild(ctx, frag, clone);
            }
        } else {
            const clone = rangeCallCloneNodeFalse(ctx, last_partial);
            defer JS_FreeValue(ctx, clone);
            if (jsIsObj(clone)) {
                rangeCallAppendChild(ctx, frag, clone);
                cloneRangeInto(ctx, last_partial, 0, ec, eo, clone);
            }
        }
    }
}

@c fn qjs_range_clone_contents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const frag = newDocumentFragmentForNode(ctx, data.start_container);
    if (jsIsException(frag) || !jsIsObj(frag)) return frag;
    webidlBindReceiverRealmProto(ctx, frag, this_val, "DocumentFragment");
    if (data.collapsed) return frag;
    if (rangeHasContainedDoctype(ctx, data.start_container, data.start_offset, data.end_container, data.end_offset)) {
        JS_FreeValue(ctx, frag);
        return webidlThrowDOMException(ctx, "The operation would yield an incorrect node tree.", "HierarchyRequestError");
    }
    cloneRangeInto(ctx, data.start_container, data.start_offset, data.end_container, data.end_offset, frag);
    return frag;
}

struct DocSeqState {
    saw_element: bool,
    saw_doctype: bool,
}

fn rangeIsTextLikeType(nt: i32): bool {
    return nt == 3 || nt == 4;
}

fn rangeNodeCanContainChildren(nt: i32): bool {
    return nt == 1 || nt == 9 || nt == 11;
}

fn rangeNodeTypeIsInsertable(nt: i32): bool {
    return nt == 1 || nt == 3 || nt == 4 || nt == 7 || nt == 8 || nt == 10 || nt == 11;
}

fn checkDocSeqNode(ctx: *JSContext, n: JSValue, state: *DocSeqState): bool {
    const nt = getNodeType(ctx, n);
    if (rangeIsTextLikeType(nt)) return false;
    if (nt == 1) {
        if (state.saw_element) return false;
        state.saw_element = true;
    } else if (nt == 10) {
        if (state.saw_doctype || state.saw_element) return false;
        state.saw_doctype = true;
    }
    return true;
}

fn emitInsertedIntoDocSeq(ctx: *JSContext, node: JSValue, node_type: i32, state: *DocSeqState): bool {
    if (node_type == 11) {
        const fcn = getChildNodesProp(ctx, node);
        defer JS_FreeValue(ctx, fcn);
        const flen = getArrayLen(ctx, fcn);
        let j: u32 = 0;
        while (j < flen) : (j += 1) {
            const fch = jsClearException(ctx, JS_GetPropertyUint32(ctx, fcn, j));
            const ok = if (jsIsObj(fch)) checkDocSeqNode(ctx, fch, state) else false;
            JS_FreeValue(ctx, fch);
            if (!ok) return false;
        }
        return true;
    }
    return checkDocSeqNode(ctx, node, state);
}

fn validateDocumentSequence(ctx: *JSContext, parent: JSValue, reference_node: JSValue, node: JSValue, node_type: i32): bool {
    let state = DocSeqState{ saw_element: false, saw_doctype: false };
    let inserted_emitted = false;
    const cn = getChildNodesProp(ctx, parent);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        if (!inserted_emitted && jsIsObj(reference_node) && jsSameObj(ch, reference_node)) {
            if (!emitInsertedIntoDocSeq(ctx, node, node_type, *state)) {
                JS_FreeValue(ctx, ch);
                return false;
            }
            inserted_emitted = true;
        }
        const ok = checkDocSeqNode(ctx, ch, *state);
        JS_FreeValue(ctx, ch);
        if (!ok) return false;
    }
    if (!inserted_emitted) {
        if (!emitInsertedIntoDocSeq(ctx, node, node_type, *state)) {
            return false;
        }
    }
    return true;
}

// Returns 0 = valid, 1 = HierarchyRequestError, 2 = NotFoundError
fn validatePreInsert(ctx: *JSContext, parent: JSValue, node: JSValue, reference_node: JSValue): i32 {
    const parent_type = getNodeType(ctx, parent);
    if (!rangeNodeCanContainChildren(parent_type) || isInclusiveAncestorNode(ctx, node, parent)) {
        return 1;
    }
    if (jsIsObj(reference_node)) {
        const ref_parent = getParentNode(ctx, reference_node);
        const same = jsIsObj(ref_parent) && jsSameObj(ref_parent, parent);
        JS_FreeValue(ctx, ref_parent);
        if (!same) return 2;
    }
    const node_type = getNodeType(ctx, node);
    if (!rangeNodeTypeIsInsertable(node_type) ||
        (rangeIsTextLikeType(node_type) && parent_type == 9) ||
        (node_type == 10 && parent_type != 9)) {
        return 1;
    }
    if (parent_type == 9) {
        if (!validateDocumentSequence(ctx, parent, reference_node, node, node_type)) {
            return 1;
        }
    }
    return 0;
}

fn prospectiveChildIndexAfterRemoval(ctx: *JSContext, parent: JSValue, reference_node: JSValue, removed_node: JSValue): u32 {
    const cn = getChildNodesProp(ctx, parent);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let idx: u32 = 0;
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        if (jsSameObj(ch, removed_node)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        if (jsIsObj(reference_node) && jsSameObj(ch, reference_node)) {
            JS_FreeValue(ctx, ch);
            return idx;
        }
        JS_FreeValue(ctx, ch);
        idx += 1;
    }
    return idx;
}

fn rangeSurroundComparisonNode(ctx: *JSContext, container: JSValue): JSValue {
    if (rangeIsTextLikeType(getNodeType(ctx, container))) {
        return getParentNode(ctx, container);
    }
    return JS_DupValue(ctx, container);
}

@c fn qjs_range_insert_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'insertNode' on 'Range': 1 argument required, but only 0 present.");
    const node = unsafe { argv[0] };
    if (!isNode(ctx, node)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertNode' on 'Range': parameter 1 is not of type 'Node'.");
    }

    const sc = data.start_container;
    const sc_type = getNodeType(ctx, sc);
    const sc_parent = getParentNode(ctx, sc);
    defer JS_FreeValue(ctx, sc_parent);
    const start_is_text_like = rangeIsTextLikeType(sc_type);

    // Step 1: HierarchyRequestError checks
    if (sc_type == 7 || sc_type == 8 || (start_is_text_like && !jsIsObj(sc_parent)) || jsSameObj(sc, node)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': The node cannot be inserted at the specified point in the hierarchy.", "HierarchyRequestError");
    }

    // Steps 2-5: Determine referenceNode and parent
    let reference_node = jsNull();
    defer JS_FreeValue(ctx, reference_node);
    let parent = jsNull();
    defer JS_FreeValue(ctx, parent);

    if (start_is_text_like) {
        reference_node = JS_DupValue(ctx, sc);
        parent = JS_DupValue(ctx, sc_parent);
    } else {
        const cn = getChildNodesProp(ctx, sc);
        defer JS_FreeValue(ctx, cn);
        const clen = getArrayLen(ctx, cn);
        if (data.start_offset < clen) {
            reference_node = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, data.start_offset));
        }
        parent = JS_DupValue(ctx, sc);
    }
    if (!jsIsObj(parent)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': The node cannot be inserted at the specified point in the hierarchy.", "HierarchyRequestError");
    }

    // Step 6: Ensure pre-insert validity before splitting Text/CDATASection node
    const vpi = validatePreInsert(ctx, parent, node, reference_node);
    if (vpi == 2) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
    }
    if (vpi != 0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': The node cannot be inserted at the specified point in the hierarchy.", "HierarchyRequestError");
    }

    // Step 7: If startContainer is a Text/CDATASection node, split it at startOffset
    if (start_is_text_like) {
        const split_fn = jsGetProp(ctx, sc, "splitText");
        defer JS_FreeValue(ctx, split_fn);
        if (!JS_IsFunction(ctx, split_fn)) {
            return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': splitText is not available.", "InvalidStateError");
        }
        let sargs: [1]JSValue = [jsInt(@as(i32, @intCast(data.start_offset)))];
        const split_res = JS_Call(ctx, split_fn, sc, 1, unsafe { @ptrCast(&sargs[0]) });
        if (jsIsException(split_res)) return split_res;
        JS_FreeValue(ctx, reference_node);
        reference_node = split_res;
    }

    // Step 8: If referenceNode is node, set referenceNode to node's next sibling
    if (jsIsObj(reference_node) && jsSameObj(reference_node, node)) {
        const next = getNextSibling(ctx, node);
        JS_FreeValue(ctx, reference_node);
        reference_node = next;
    }

    // Step 9: Compute newOffset after prospective removal of node (and before DocumentFragment is emptied)
    const node_type = getNodeType(ctx, node);
    const count: u32 = if (node_type == 11) getNodeLength(ctx, node) else 1;
    const new_offset: u32 = prospectiveChildIndexAfterRemoval(ctx, parent, reference_node, node) + count;

    // Step 10: Pre-insert node into parent before referenceNode
    const ins_fn = jsGetProp(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ins_fn)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertNode' on 'Range': parent does not support insertBefore.", "HierarchyRequestError");
    }
    let iargs: [2]JSValue = [node, reference_node];
    const ins_res = JS_Call(ctx, ins_fn, parent, 2, unsafe { @ptrCast(&iargs[0]) });
    if (jsIsException(ins_res)) return ins_res;
    JS_FreeValue(ctx, ins_res);

    // Step 11: If range is collapsed, set range's end to (parent, newOffset)
    const is_collapsed_now = jsSameObj(data.start_container, data.end_container) && data.start_offset == data.end_offset;
    if (is_collapsed_now) {
        JS_FreeValue(ctx, data.end_container);
        data.end_container = JS_DupValue(ctx, parent);
        data.end_offset = new_offset;
        liveRangeSyncKeys(data);
        updateRangeCollapsed(data);
        notifySelectionMutated(ctx, this_val);
    }

    return jsUndefined();
}

@c fn qjs_range_surround_contents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'surroundContents' on 'Range': 1 argument required, but only 0 present.");
    }
    const new_parent = unsafe { argv[0] };
    if (!isNode(ctx, new_parent)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'surroundContents' on 'Range': parameter 1 is not of type 'Node'.");
    }

    // Step 1: If a non-Text node is partially contained in the context object, throw InvalidStateError.
    if (!jsSameObj(data.start_container, data.end_container)) {
        const cmp_s = rangeSurroundComparisonNode(ctx, data.start_container);
        defer JS_FreeValue(ctx, cmp_s);
        const cmp_e = rangeSurroundComparisonNode(ctx, data.end_container);
        defer JS_FreeValue(ctx, cmp_e);
        if (!jsIsObj(cmp_s) || !jsIsObj(cmp_e) || !jsSameObj(cmp_s, cmp_e)) {
            return webidlThrowDOMException(ctx, "Failed to execute 'surroundContents' on 'Range': The Range has partially selected a non-Text node.", "InvalidStateError");
        }
    }

    // Step 2: If newParent is an Attr, Document, DocumentType, or DocumentFragment node, throw InvalidNodeTypeError.
    const np_type = getNodeType(ctx, new_parent);
    if (np_type == 2 || np_type == 9 || np_type == 10 || np_type == 11) {
        return webidlThrowDOMException(ctx, "Failed to execute 'surroundContents' on 'Range': The node provided is of an invalid type.", "InvalidNodeTypeError");
    }

    // Step 3: Let fragment be the result of extracting the context object.
    let dummy_args: [1]JSValue = [jsUndefined()];
    const frag = qjs_range_extract_contents(ctx, this_val, 0, unsafe { @ptrCast(&dummy_args[0]) });
    if (jsIsException(frag)) return frag;
    defer JS_FreeValue(ctx, frag);

    // Step 4: If newParent has children, replace all with null within newParent.
    let guard: i32 = 0;
    while (guard < 10000) : (guard += 1) {
        const fc = jsGetProp(ctx, new_parent, "firstChild");
        if (!jsIsObj(fc)) {
            JS_FreeValue(ctx, fc);
            break;
        }
        const rm_fn = jsGetProp(ctx, new_parent, "removeChild");
        if (!JS_IsFunction(ctx, rm_fn)) {
            JS_FreeValue(ctx, rm_fn);
            JS_FreeValue(ctx, fc);
            break;
        }
        let rargs: [1]JSValue = [fc];
        const rr = JS_Call(ctx, rm_fn, new_parent, 1, unsafe { @ptrCast(&rargs[0]) });
        JS_FreeValue(ctx, rm_fn);
        if (jsIsException(rr)) {
            JS_FreeValue(ctx, fc);
            return rr;
        }
        JS_FreeValue(ctx, rr);
        const fc2 = jsGetProp(ctx, new_parent, "firstChild");
        const stuck = jsSameObj(fc2, fc);
        JS_FreeValue(ctx, fc2);
        JS_FreeValue(ctx, fc);
        if (stuck) break;
    }

    // Step 5: Insert newParent into the context object.
    let np_args: [1]JSValue = [new_parent];
    const ins_res = qjs_range_insert_node(ctx, this_val, 1, unsafe { @ptrCast(&np_args[0]) });
    if (jsIsException(ins_res)) return ins_res;
    JS_FreeValue(ctx, ins_res);

    // Step 6: Validate and append fragment to newParent.
    const vpi_frag = validatePreInsert(ctx, new_parent, frag, jsNull());
    if (vpi_frag != 0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'surroundContents' on 'Range': The node cannot be inserted at the specified point in the hierarchy.", "HierarchyRequestError");
    }
    const app_fn = jsGetProp(ctx, new_parent, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, app_fn)) {
        let args: [1]JSValue = [frag];
        const r = JS_Call(ctx, app_fn, new_parent, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }

    // Step 7: Select newParent within the context object.
    const sel_res = qjs_range_select_node(ctx, this_val, 1, unsafe { @ptrCast(&np_args[0]) });
    if (jsIsException(sel_res)) return sel_res;
    JS_FreeValue(ctx, sel_res);

    return jsUndefined();
}

fn markScriptsExecutable(ctx: *JSContext, n: JSValue) {
    if (!jsIsObj(n)) return;
    const ln = jsGetProp(ctx, n, "localName");
    const tn = if (ln.tag == JS_TAG_STRING) ln else jsGetProp(ctx, n, "tagName");
    if (ln.tag != JS_TAG_STRING) JS_FreeValue(ctx, ln);
    if (tn.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const cstr = JS_ToCStringLen2(ctx, &len, tn, 0);
        if (cstr != null) {
            if (std.ascii.eqlIgnoreCase(unsafe { cstr.?[0..len] }, "script")) {
                if (unsafe { JS_SetPropertyStr(ctx, n, "_alreadyStarted", jsBool(false)) } < 0) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
            JS_FreeCString(ctx, cstr);
        }
    }
    JS_FreeValue(ctx, tn);

    const cn = getChildNodesProp(ctx, n);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        markScriptsExecutable(ctx, ch);
        JS_FreeValue(ctx, ch);
    }
}

fn getLowerTagNameLen(ctx: *JSContext, el: JSValue, buf: *[64]u8): usize {
    if (!jsIsObj(el)) return 0;
    const ln = jsGetProp(ctx, el, "localName");
    const tn = if (ln.tag == JS_TAG_STRING) ln else jsGetProp(ctx, el, "tagName");
    if (ln.tag != JS_TAG_STRING) JS_FreeValue(ctx, ln);
    defer JS_FreeValue(ctx, tn);
    if (tn.tag != JS_TAG_STRING) return 0;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, tn, 0);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const n = @min(len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(unsafe { cstr.?[i] });
    }
    return n;
}

fn cfAsciiContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    const limit = haystack.len - needle.len;
    while (i <= limit) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn cfIsTableCtxTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "caption");
}

fn cfIsOrphanTableTag(tag: []const u8): bool {
    return cfIsTableCtxTag(tag) ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "col");
}

fn cfUnwrapOrphanTableChildren(ctx: *JSContext, container: JSValue) {
    if (!jsIsObj(container)) return;
    const ins_fn = jsGetProp(ctx, container, "insertBefore");
    const rm_fn = jsGetProp(ctx, container, "removeChild");
    defer {
        JS_FreeValue(ctx, ins_fn);
        JS_FreeValue(ctx, rm_fn);
    }
    if (!JS_IsFunction(ctx, ins_fn) || !JS_IsFunction(ctx, rm_fn)) return;

    let changed = true;
    let guard: u32 = 0;
    while (changed && guard < 100) : (guard += 1) {
        changed = false;
        const cn = getChildNodesProp(ctx, container);
        const len = getArrayLen(ctx, cn);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
            if (jsIsObj(k) && getNodeType(ctx, k) == 1) {
                let kbuf: [64]u8 = [0; 64];
                const klen = getLowerTagNameLen(ctx, k, &kbuf);
                if (cfIsOrphanTableTag(kbuf[0..klen])) {
                    let g_guard: u32 = 0;
                    while (g_guard < 10000) : (g_guard += 1) {
                        const gk = getFirstChild(ctx, k);
                        if (!jsIsObj(gk)) {
                            JS_FreeValue(ctx, gk);
                            break;
                        }
                        let iargs: [2]JSValue = [gk, k];
                        const ir = jsClearException(ctx, JS_Call(ctx, ins_fn, container, 2, unsafe { @ptrCast(&iargs[0]) }));
                        JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, gk);
                    }
                    let rargs: [1]JSValue = [k];
                    const rr = jsClearException(ctx, JS_Call(ctx, rm_fn, container, 1, unsafe { @ptrCast(&rargs[0]) }));
                    JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, k);
                    changed = true;
                    break;
                }
            }
            JS_FreeValue(ctx, k);
        }
        JS_FreeValue(ctx, cn);
    }
}

fn cfMaybeDemandFontOutlines(ctx: *JSContext, global: JSValue, ctx_tag: []const u8, markup: []const u8) {
    if (!cfAsciiContainsIgnoreCase(markup, "<text")) return;
    if (!std.mem.eql(u8, ctx_tag, "svg") && !cfAsciiContainsIgnoreCase(markup, "<svg")) return;

    const sym_ctor = jsGetProp(ctx, global, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    if (!JS_IsFunction(ctx, sym_ctor)) return;
    const for_fn = jsGetProp(ctx, sym_ctor, "for");
    defer JS_FreeValue(ctx, for_fn);
    if (!JS_IsFunction(ctx, for_fn)) return;

    const key_s = jsNewString(ctx, "kitesurf.internals");
    let fargs: [1]JSValue = [key_s];
    const sym = jsClearException(ctx, JS_Call(ctx, for_fn, sym_ctor, 1, unsafe { @ptrCast(&fargs[0]) }));
    JS_FreeValue(ctx, key_s);
    defer JS_FreeValue(ctx, sym);
    if (jsIsNull(sym) || jsIsUndefined(sym)) return;

    const reflect_obj = jsGetProp(ctx, global, "Reflect");
    defer JS_FreeValue(ctx, reflect_obj);
    if (!jsIsObj(reflect_obj)) return;
    const get_fn = jsGetProp(ctx, reflect_obj, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return;

    let gargs: [2]JSValue = [global, sym];
    const internals = jsClearException(ctx, JS_Call(ctx, get_fn, reflect_obj, 2, unsafe { @ptrCast(&gargs[0]) }));
    defer JS_FreeValue(ctx, internals);
    if (!jsIsObj(internals)) return;

    const dfo = jsGetProp(ctx, internals, "demandFontOutlines");
    defer JS_FreeValue(ctx, dfo);
    if (JS_IsFunction(ctx, dfo)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = jsClearException(ctx, JS_Call(ctx, dfo, internals, 0, unsafe { @ptrCast(&dummy[0]) }));
        JS_FreeValue(ctx, res);
    }
}

fn cfGetCeRegistryForDoc(ctx: *JSContext, doc: JSValue): JSValue {
    if (!jsIsObj(doc)) return jsUndefined();
    const dv = jsGetProp(ctx, doc, "defaultView");
    defer JS_FreeValue(ctx, dv);
    if (!jsIsObj(dv)) return jsUndefined();
    const ce = jsGetProp(ctx, dv, "customElements");
    if (!jsIsObj(ce)) {
        JS_FreeValue(ctx, ce);
        return jsUndefined();
    }
    return ce;
}

fn cfStampCeRegistryOnSubtree(ctx: *JSContext, node: JSValue, reg: JSValue) {
    if (!jsIsObj(node)) return;
    if (getNodeType(ctx, node) == 1) {
        const has_v = jsGetProp(ctx, node, "_hasCustomElementRegistry");
        const already = jsToBool(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (!already) {
            if (unsafe { JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) } < 0) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            if (unsafe { JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", JS_DupValue(ctx, reg), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) } < 0) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
    }
    let child = getFirstChild(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(child) && guard < 100000) : (guard += 1) {
        const next = getNextSibling(ctx, child);
        cfStampCeRegistryOnSubtree(ctx, child, reg);
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn cfUpgradeCustomElementsInSubtree(
    ctx: *JSContext,
    node: JSValue,
    get_def: JSValue,
    upgrade_fn: JSValue,
    global: JSValue,
    reg: JSValue,
) {
    if (!jsIsObj(node)) return;
    const nt = getNodeType(ctx, node);
    if (nt == 1) {
        let ns_v = jsGetProp(ctx, node, "_namespaceURI");
        if (jsIsUndefined(ns_v)) {
            JS_FreeValue(ctx, ns_v);
            ns_v = jsGetProp(ctx, node, "namespaceURI");
        }
        let is_html_ns = true;
        if (!jsIsUndefined(ns_v) && !jsIsNull(ns_v)) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, ns_v, 0);
            if (nptr != null) {
                const ns = unsafe { nptr.?[0..nlen] };
                is_html_ns = ns.len == 0 || std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
                JS_FreeCString(ctx, nptr);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, ns_v);

        if (is_html_ns) {
            let tag_buf: [64]u8 = [0; 64];
            const tag_len = getLowerTagNameLen(ctx, node, &tag_buf);
            const tag_str = tag_buf[0..tag_len];

            let is_attr = jsNull();
            const ga_fn = jsGetProp(ctx, node, "getAttribute");
            if (JS_IsFunction(ctx, ga_fn)) {
                const is_key = jsNewString(ctx, "is");
                let gargs: [1]JSValue = [is_key];
                is_attr = jsClearException(ctx, JS_Call(ctx, ga_fn, node, 1, unsafe { @ptrCast(&gargs[0]) }));
                JS_FreeValue(ctx, is_key);
            }
            JS_FreeValue(ctx, ga_fn);
            defer JS_FreeValue(ctx, is_attr);

            let def_val = jsNull();
            if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr)) {
                let args: [2]JSValue = [is_attr, reg];
                const ext_def = jsClearException(ctx, JS_Call(ctx, get_def, global, 2, unsafe { @ptrCast(&args[0]) }));
                if (jsIsObj(ext_def)) {
                    const et = jsGetProp(ctx, ext_def, "extendsTag");
                    let elen: usize = 0;
                    const eptr = JS_ToCStringLen2(ctx, &elen, et, 0);
                    if (eptr != null) {
                        if (std.mem.eql(u8, unsafe { eptr.?[0..elen] }, tag_str)) {
                            def_val = JS_DupValue(ctx, ext_def);
                        }
                        JS_FreeCString(ctx, eptr);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                    JS_FreeValue(ctx, et);
                }
                JS_FreeValue(ctx, ext_def);
            } else {
                const tv = jsNewString(ctx, tag_str);
                let args: [2]JSValue = [tv, reg];
                const auto_def = jsClearException(ctx, JS_Call(ctx, get_def, global, 2, unsafe { @ptrCast(&args[0]) }));
                JS_FreeValue(ctx, tv);
                if (jsIsObj(auto_def)) {
                    const et = jsGetProp(ctx, auto_def, "extendsTag");
                    if (!jsToBool(ctx, et)) {
                        def_val = JS_DupValue(ctx, auto_def);
                    }
                    JS_FreeValue(ctx, et);
                }
                JS_FreeValue(ctx, auto_def);
            }

            if (jsIsObj(def_val)) {
                const ctor = jsGetProp(ctx, def_val, "constructor");
                const dname = jsGetProp(ctx, def_val, "name");
                if (JS_IsFunction(ctx, ctor)) {
                    const cproto = jsGetProp(ctx, ctor, "prototype");
                    let already = false;
                    if (jsIsObj(cproto)) {
                        const ip_fn = jsGetProp(ctx, cproto, "isPrototypeOf");
                        if (JS_IsFunction(ctx, ip_fn)) {
                            let iargs: [1]JSValue = [node];
                            const ip = jsClearException(ctx, JS_Call(ctx, ip_fn, cproto, 1, unsafe { @ptrCast(&iargs[0]) }));
                            already = jsToBool(ctx, ip);
                            JS_FreeValue(ctx, ip);
                        }
                        JS_FreeValue(ctx, ip_fn);
                    }
                    JS_FreeValue(ctx, cproto);
                    if (!already) {
                        const opts = JS_NewObject(ctx);
                        const tn_val = if (jsToBool(ctx, dname)) JS_DupValue(ctx, dname) else jsNewString(ctx, tag_str);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, opts, "tagName", tn_val);
                            * = JS_SetPropertyStr(ctx, opts, "fireConnectedCallback", jsBool(false));
                        }
                        let uargs: [3]JSValue = [node, ctor, opts];
                        const ur = jsClearException(ctx, JS_Call(ctx, upgrade_fn, global, 3, unsafe { @ptrCast(&uargs[0]) }));
                        JS_FreeValue(ctx, ur);
                        JS_FreeValue(ctx, opts);
                    }
                }
                JS_FreeValue(ctx, dname);
                JS_FreeValue(ctx, ctor);
            }
            JS_FreeValue(ctx, def_val);
        }
    }

    let child = getFirstChild(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(child) && guard < 100000) : (guard += 1) {
        const next = getNextSibling(ctx, child);
        cfUpgradeCustomElementsInSubtree(ctx, child, get_def, upgrade_fn, global, reg);
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

@c fn qjs_range_create_contextual_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createContextualFragment' on 'Range': 1 argument required, but only 0 present.");
    }
    const raw_val = unsafe { argv[0] };
    const markup_val = ttRequireHtml(ctx, raw_val, "Range createContextualFragment");
    if (jsIsException(markup_val)) return jsException();
    defer JS_FreeValue(ctx, markup_val);
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const node = data.start_container;
    let doc = jsNull();
    if (jsIsObj(node)) {
        const od = jsGetProp(ctx, node, "ownerDocument");
        if (jsIsObj(od) && getNodeType(ctx, od) == 9) {
            doc = od;
        } else {
            JS_FreeValue(ctx, od);
            if (getNodeType(ctx, node) == 9) {
                doc = JS_DupValue(ctx, node);
            }
        }
    }
    if (!jsIsObj(doc)) {
        const gdoc = jsGetProp(ctx, global, "document");
        if (jsIsObj(gdoc)) {
            JS_FreeValue(ctx, doc);
            doc = gdoc;
        } else {
            JS_FreeValue(ctx, gdoc);
        }
    }
    defer JS_FreeValue(ctx, doc);
    if (!jsIsObj(doc)) {
        return webidlThrowTypeError(ctx, "createContextualFragment: start container has no document");
    }

    let element = jsNull();
    const nt = getNodeType(ctx, node);
    if (nt == 1) {
        element = JS_DupValue(ctx, node);
    } else if (nt == 3 || nt == 8) {
        const pe = getParentNode(ctx, node);
        if (jsIsObj(pe) && getNodeType(ctx, pe) == 1) {
            element = pe;
        } else {
            JS_FreeValue(ctx, pe);
        }
    }

    let tag_buf: [64]u8 = [0; 64];
    let tag_len = getLowerTagNameLen(ctx, element, &tag_buf);
    if (!jsIsObj(element) || std.mem.eql(u8, tag_buf[0..tag_len], "html")) {
        JS_FreeValue(ctx, element);
        const body = jsGetProp(ctx, doc, "body");
        if (jsIsObj(body)) {
            element = body;
        } else {
            JS_FreeValue(ctx, body);
            element = jsGetProp(ctx, doc, "documentElement");
        }
        tag_len = getLowerTagNameLen(ctx, element, &tag_buf);
    }
    defer JS_FreeValue(ctx, element);
    const tag = if (tag_len == 0) "body" else tag_buf[0..tag_len];

    let prefix: []const u8 = "";
    let suffix: []const u8 = "";
    let depth: u32 = 0;
    if (std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tfoot")) {
        prefix = if (std.mem.eql(u8, tag, "tbody")) "<table><tbody>" else if (std.mem.eql(u8, tag, "thead")) "<table><thead>" else "<table><tfoot>";
        suffix = if (std.mem.eql(u8, tag, "tbody")) "</tbody></table>" else if (std.mem.eql(u8, tag, "thead")) "</thead></table>" else "</tfoot></table>";
        depth = 2;
    } else if (std.mem.eql(u8, tag, "tr")) {
        prefix = "<table><tbody><tr>";
        suffix = "</tr></tbody></table>";
        depth = 3;
    } else if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) {
        prefix = if (std.mem.eql(u8, tag, "td")) "<table><tbody><tr><td>" else "<table><tbody><tr><th>";
        suffix = if (std.mem.eql(u8, tag, "td")) "</td></tr></tbody></table>" else "</th></tr></tbody></table>";
        depth = 4;
    } else if (std.mem.eql(u8, tag, "col")) {
        prefix = "<table><colgroup>";
        suffix = "</colgroup></table>";
        depth = 2;
    } else if (std.mem.eql(u8, tag, "colgroup") || std.mem.eql(u8, tag, "caption")) {
        prefix = "<table>";
        suffix = "</table>";
        depth = 1;
    } else if (std.mem.eql(u8, tag, "template")) {
        prefix = "<template>";
        suffix = "</template>";
        depth = 1;
    } else if (std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "optgroup")) {
        prefix = "<select>";
        suffix = "</select>";
        depth = 1;
    } else if (std.mem.eql(u8, tag, "svg")) {
        prefix = "<svg>";
        suffix = "</svg>";
        depth = 1;
    }

    let markup_str_val = if (jsIsNull(markup_val)) jsNewString(ctx, "null") else JS_DupValue(ctx, markup_val);
    defer JS_FreeValue(ctx, markup_str_val);

    let mlen: usize = 0;
    const mcstr = JS_ToCStringLen2(ctx, &mlen, markup_str_val, 0);
    if (mcstr == null) return jsException();
    defer JS_FreeCString(ctx, mcstr);
    const markup = unsafe { mcstr.?[0..mlen] };

    let full_buf = OwnedBytes.init(std.heap.c_allocator);
    * = full_buf.appendSlice(prefix) catch return jsException();
    * = full_buf.appendSlice(markup) catch return jsException();
    * = full_buf.appendSlice(suffix) catch return jsException();

    const ce_fn = jsGetProp(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    let temp = jsNull();
    if (JS_IsFunction(ctx, ce_fn)) {
        const div_s = jsNewString(ctx, "div");
        let args: [1]JSValue = [div_s];
        const ce_res = JS_Call(ctx, ce_fn, doc, 1, unsafe { @ptrCast(&args[0]) });
        temp = jsClearException(ctx, ce_res);
        JS_FreeValue(ctx, div_s);
    }
    defer JS_FreeValue(ctx, temp);

    if (jsIsObj(temp)) {
        const html_val = jsNewString(ctx, full_buf.items);
        defer JS_FreeValue(ctx, html_val);
        const raw_set = jsGetProp(ctx, global, "__capsurf_raw_setInnerHTML");
        defer JS_FreeValue(ctx, raw_set);
        if (JS_IsFunction(ctx, raw_set)) {
            let args: [1]JSValue = [html_val];
            const raw_res = JS_Call(ctx, raw_set, temp, 1, unsafe { @ptrCast(&args[0]) });
            const r = jsClearException(ctx, raw_res);
            JS_FreeValue(ctx, r);
        } else {
            const html_dup = JS_DupValue(ctx, html_val);
            if (unsafe { JS_SetPropertyStr(ctx, temp, "innerHTML", html_dup) } < 0) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        if (depth == 0 && !cfIsTableCtxTag(tag)) {
            cfUnwrapOrphanTableChildren(ctx, temp);
        }
    }

    let target = JS_DupValue(ctx, temp);
    let d: u32 = 0;
    while (d < depth && jsIsObj(target)) : (d += 1) {
        const fec = jsGetProp(ctx, target, "firstElementChild");
        const next_t = if (jsIsObj(fec)) fec else getFirstChild(ctx, target);
        if (!jsIsObj(fec)) JS_FreeValue(ctx, fec);
        JS_FreeValue(ctx, target);
        target = next_t;
    }
    if (!jsIsObj(target)) {
        JS_FreeValue(ctx, target);
        target = JS_DupValue(ctx, temp);
    }
    defer JS_FreeValue(ctx, target);

    let tbuf: [64]u8 = [0; 64];
    let source = JS_DupValue(ctx, target);
    const tlen = getLowerTagNameLen(ctx, target, &tbuf);
    if (std.mem.eql(u8, tbuf[0..tlen], "template")) {
        const content = jsGetProp(ctx, target, "content");
        const cfc = getFirstChild(ctx, content);
        if (jsIsObj(cfc)) {
            JS_FreeValue(ctx, source);
            source = JS_DupValue(ctx, content);
        }
        JS_FreeValue(ctx, cfc);
        JS_FreeValue(ctx, content);
    }
    defer JS_FreeValue(ctx, source);

    const frag = newDocumentFragment(ctx);
    if (!jsIsObj(frag)) return frag;
    const doc_dup = JS_DupValue(ctx, doc);
    if (unsafe { JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", doc_dup, JS_PROP_C_W_E) } < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    const rm_fn = jsGetProp(ctx, source, "removeChild");
    const app_fn = jsGetProp(ctx, frag, "appendChild");
    const upg_fn = jsGetProp(ctx, global, "upgradeElement");
    defer {
        JS_FreeValue(ctx, rm_fn);
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, upg_fn);
    }

    let guard: usize = 0;
    while (jsIsObj(source) && guard < 100000) : (guard += 1) {
        const ch = getFirstChild(ctx, source);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            break;
        }
        if (JS_IsFunction(ctx, rm_fn)) {
            let rargs: [1]JSValue = [ch];
            const rm_res = JS_Call(ctx, rm_fn, source, 1, unsafe { @ptrCast(&rargs[0]) });
            const r = jsClearException(ctx, rm_res);
            JS_FreeValue(ctx, r);
        }
        let to_add = JS_DupValue(ctx, ch);
        if (JS_IsFunction(ctx, upg_fn)) {
            let uargs: [1]JSValue = [ch];
            const upg_res = JS_Call(ctx, upg_fn, jsUndefined(), 1, unsafe { @ptrCast(&uargs[0]) });
            const u = jsClearException(ctx, upg_res);
            if (jsIsObj(u)) {
                JS_FreeValue(ctx, to_add);
                to_add = u;
            } else {
                JS_FreeValue(ctx, u);
            }
        }
        if (JS_IsFunction(ctx, app_fn)) {
            let aargs: [1]JSValue = [to_add];
            const app_res = JS_Call(ctx, app_fn, frag, 1, unsafe { @ptrCast(&aargs[0]) });
            const ar = jsClearException(ctx, app_res);
            JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, to_add);
        JS_FreeValue(ctx, ch);
    }

    let has_cer = false;
    let reg = jsUndefined();
    if (std.mem.eql(u8, tag, "template")) {
        has_cer = true;
        reg = jsNull();
    } else if (jsIsObj(element)) {
        const has_cer_v = jsGetProp(ctx, element, "_hasCustomElementRegistry");
        has_cer = jsToBool(ctx, has_cer_v);
        JS_FreeValue(ctx, has_cer_v);
        if (has_cer) {
            const cer_v = jsGetProp(ctx, element, "_customElementRegistry");
            if (jsIsNull(cer_v) || jsIsUndefined(cer_v)) {
                JS_FreeValue(ctx, cer_v);
                reg = jsNull();
            } else {
                reg = cer_v;
            }
        }
    }
    if (!has_cer) {
        reg = cfGetCeRegistryForDoc(ctx, doc);
    }
    defer JS_FreeValue(ctx, reg);
    if (has_cer) {
        cfStampCeRegistryOnSubtree(ctx, frag, reg);
    }

    const upgrade_ce_fn = jsGetProp(ctx, global, "upgradeCustomElement");
    const get_def_fn = jsGetProp(ctx, global, "__capsurf_getCustomElementDefinition");
    if (jsIsObj(reg) && JS_IsFunction(ctx, upgrade_ce_fn) && JS_IsFunction(ctx, get_def_fn)) {
        cfUpgradeCustomElementsInSubtree(ctx, frag, get_def_fn, upgrade_ce_fn, global, reg);
    }
    JS_FreeValue(ctx, get_def_fn);
    JS_FreeValue(ctx, upgrade_ce_fn);

    markScriptsExecutable(ctx, frag);
    cfMaybeDemandFontOutlines(ctx, global, tag, markup);
    return frag;
}

// ---- Geometry: getClientRects & getBoundingClientRect ----

fn makeDOMRect(ctx: *JSContext, x: f64, y: f64, w: f64, h: f64): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = jsGetProp(ctx, global, "DOMRect");
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [4]JSValue = [jsFloat(x), jsFloat(y), jsFloat(w), jsFloat(h)];
        const r = jsClearException(ctx, JS_CallConstructor(ctx, ctor, 4, unsafe { @ptrCast(&args[0]) }));
        if (jsIsObj(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(x));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(y));
        * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(w));
        * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(h));
        * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(y));
        * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(x));
        * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(y + h));
        * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(x + w));
    }
    return obj;
}

fn wrapRectList(ctx: *JSContext, arr: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wrap_fn = jsGetProp(ctx, global, "__capsurf_createDOMRectList");
    defer JS_FreeValue(ctx, wrap_fn);
    if (JS_IsFunction(ctx, wrap_fn)) {
        let args: [1]JSValue = [arr];
        const res = jsClearException(ctx, JS_Call(ctx, wrap_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
        if (!jsIsUndefined(res)) {
            JS_FreeValue(ctx, arr);
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return arr;
}

fn callGetBoundingClientRect(ctx: *JSContext, node: JSValue): JSValue {
    const fn_val = jsGetProp(ctx, node, "getBoundingClientRect");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    let dummy: [1]JSValue = [jsUndefined()];
    return jsClearException(ctx, JS_Call(ctx, fn_val, node, 0, unsafe { @ptrCast(&dummy[0]) }));
}

fn isDisplayNone(ctx: *JSContext, node: JSValue): bool {
    const st = jsGetProp(ctx, node, "style");
    defer JS_FreeValue(ctx, st);
    if (jsIsObj(st)) {
        const disp = jsGetProp(ctx, st, "display");
        defer JS_FreeValue(ctx, disp);
        if (disp.tag == JS_TAG_STRING) {
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, disp, 0);
            if (cstr != null) {
                const is_none = std.mem.eql(u8, unsafe { cstr.?[0..len] }, "none");
                JS_FreeCString(ctx, cstr);
                if (is_none) return true;
            }
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = jsGetProp(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (JS_IsFunction(ctx, gcs)) {
        let args: [1]JSValue = [node];
        const cs = jsClearException(ctx, JS_Call(ctx, gcs, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
        defer JS_FreeValue(ctx, cs);
        if (jsIsObj(cs)) {
            const disp = jsGetProp(ctx, cs, "display");
            defer JS_FreeValue(ctx, disp);
            if (disp.tag == JS_TAG_STRING) {
                let len: usize = 0;
                const cstr = JS_ToCStringLen2(ctx, &len, disp, 0);
                if (cstr != null) {
                    const is_none = std.mem.eql(u8, unsafe { cstr.?[0..len] }, "none");
                    JS_FreeCString(ctx, cstr);
                    if (is_none) return true;
                }
            }
        }
    }
    return false;
}

struct RangeTextSliceMetrics {
    prefix_w: f64 = 0.0,
    slice_w: f64 = 0.0,
    total_w: f64 = 0.0,
    visual_rtl: bool = false,
}

struct RangeTextStyle {
    font_size: f64 = 16.0,
    letter_spacing: f64 = 0.0,
    is_rtl: bool = false,
}

fn parseRangeCssPx(ctx: *JSContext, val: JSValue, default_val: f64): f64 {
    if (val.tag != JS_TAG_STRING) return default_val;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return default_val;
    defer JS_FreeCString(ctx, cstr);
    let slice = std.mem.trim(u8, unsafe { cstr.?[0..len] }, " \t\r\n");
    if (slice.len == 0 || std.mem.eql(u8, slice, "normal")) return default_val;
    if (slice.len >= 2 && (slice[slice.len - 2] == 'p' || slice[slice.len - 2] == 'P') && (slice[slice.len - 1] == 'x' || slice[slice.len - 1] == 'X')) {
        slice = slice[0..(slice.len - 2)];
    }
    return std.fmt.parseFloat(f64, slice) catch return default_val;
}

fn getElementTextStyle(ctx: *JSContext, elem: JSValue): RangeTextStyle {
    let out = RangeTextStyle{};
    if (!jsIsObj(elem)) return out;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = jsGetProp(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return out;
    let args: [1]JSValue = [elem];
    const cs = jsClearException(ctx, JS_Call(ctx, gcs, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
    defer JS_FreeValue(ctx, cs);
    if (!jsIsObj(cs)) return out;

    const fs = jsGetProp(ctx, cs, "fontSize");
    const parsed_fs = parseRangeCssPx(ctx, fs, 16.0);
    JS_FreeValue(ctx, fs);
    if (parsed_fs > 0.0) out.font_size = parsed_fs;

    const ls = jsGetProp(ctx, cs, "letterSpacing");
    out.letter_spacing = parseRangeCssPx(ctx, ls, 0.0);
    JS_FreeValue(ctx, ls);

    const dir = jsGetProp(ctx, cs, "direction");
    if (dir.tag == JS_TAG_STRING) {
        let dlen: usize = 0;
        const dcstr = JS_ToCStringLen2(ctx, &dlen, dir, 0);
        if (dcstr != null) {
            const ds = std.mem.trim(u8, unsafe { dcstr.?[0..dlen] }, " \t\r\n");
            out.is_rtl = std.ascii.eqlIgnoreCase(ds, "rtl");
            JS_FreeCString(ctx, dcstr);
        }
    }
    JS_FreeValue(ctx, dir);
    return out;
}

fn utf8SeqLen(b0: u8): usize {
    if (b0 < 0x80) return 1;
    if ((b0 & 0xE0) == 0xC0) return 2;
    if ((b0 & 0xF0) == 0xE0) return 3;
    if ((b0 & 0xF8) == 0xF0) return 4;
    return 1;
}

fn decodeUtf8Cp(bytes: []const u8, idx: usize, seq_len: usize): u32 {
    if (seq_len == 1) return @as(u32, bytes[idx]);
    if (seq_len == 2 && idx + 1 < bytes.len) {
        return (@as(u32, bytes[idx] & 0x1F) << 6) | @as(u32, bytes[idx + 1] & 0x3F);
    }
    if (seq_len == 3 && idx + 2 < bytes.len) {
        return (@as(u32, bytes[idx] & 0x0F) << 12) | (@as(u32, bytes[idx + 1] & 0x3F) << 6) | @as(u32, bytes[idx + 2] & 0x3F);
    }
    if (seq_len == 4 && idx + 3 < bytes.len) {
        return (@as(u32, bytes[idx] & 0x07) << 18) | (@as(u32, bytes[idx + 1] & 0x3F) << 12) | (@as(u32, bytes[idx + 2] & 0x3F) << 6) | @as(u32, bytes[idx + 3] & 0x3F);
    }
    return @as(u32, bytes[idx]);
}

fn isRangeEmojiCp(cp: u32): bool {
    if (cp >= 0x1F300 && cp <= 0x1FAFF) return true;
    if (cp >= 0x2600 && cp <= 0x27BF) return true;
    return false;
}

fn isRangeCjkCp(cp: u32): bool {
    if (cp >= 0x1100 && cp <= 0x11FF) return true;
    if (cp >= 0x2E80 && cp <= 0x9FFF) return true;
    if (cp >= 0xAC00 && cp <= 0xD7AF) return true;
    if (cp >= 0xF900 && cp <= 0xFAFF) return true;
    if (cp >= 0xFE10 && cp <= 0xFE1F) return true;
    if (cp >= 0xFE30 && cp <= 0xFE6F) return true;
    if (cp >= 0xFF00 && cp <= 0xFFEF) return true;
    if (cp >= 0x20000 && cp <= 0x2FA1F) return true;
    return false;
}

fn isRangeBidiControl(cp: u32): bool {
    if (cp == 0x061C || cp == 0x200E || cp == 0x200F) return true;
    if (cp >= 0x202A && cp <= 0x202E) return true;
    if (cp >= 0x2066 && cp <= 0x2069) return true;
    return false;
}

fn isRangeKerningPair(a: u8, b: u8): bool {
    if (a == 'T' && (b == 'A' || b == 'o' || b == 'r' || b == 'u' || b == 'y' || b == 'a' || b == 'e')) return true;
    if (a == 'A' && (b == 'W' || b == 'V' || b == 'T' || b == 'Y')) return true;
    if (a == 'W' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'V' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'Y' && (b == 'A' || b == 'a' || b == 'o')) return true;
    if (a == 'L' && (b == 'T' || b == 'V' || b == 'W' || b == 'Y')) return true;
    if (a == 'P' && b == 'A') return true;
    if (a == 'F' && b == 'A') return true;
    return false;
}

fn isRangeBytesVisualRtl(bytes: []const u8, is_rtl: bool): bool {
    let has_rtl = false;
    let has_ltr = false;
    let i: usize = 0;
    while (i < bytes.len) {
        const slen = utf8SeqLen(bytes[i]);
        const step_bytes = if (i + slen <= bytes.len) slen else 1;
        const cp = decodeUtf8Cp(bytes, i, step_bytes);
        if (cp == 0x202E) return true;
        if (cp == 0x202D) return false;
        if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFC)) {
            has_rtl = true;
        } else if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
            has_ltr = true;
        }
        i += step_bytes;
    }
    if (!is_rtl) return false;
    if (has_rtl) return true;
    if (has_ltr) return false;
    return true;
}

fn measureRangeTextSliceMetrics(ctx: *JSContext, txt: JSValue, start_u16: u32, end_u16: u32, style: RangeTextStyle): RangeTextSliceMetrics {
    let out = RangeTextSliceMetrics{};
    if (txt.tag != JS_TAG_STRING || end_u16 <= start_u16) return out;
    let blen: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &blen, txt, 0);
    if (cstr == null) return out;
    defer JS_FreeCString(ctx, cstr);
    const bytes = unsafe { cstr.?[0..blen] };

    out.visual_rtl = isRangeBytesVisualRtl(bytes, style.is_rtl);
    let prev_cp: u32 = 0;
    let has_prev = false;
    let i: usize = 0;
    let u16_pos: u32 = 0;
    while (i < bytes.len) {
        const slen = utf8SeqLen(bytes[i]);
        const step_bytes = if (i + slen <= bytes.len) slen else 1;
        const cp = decodeUtf8Cp(bytes, i, step_bytes);
        const u16_step: u32 = if (cp > 0xFFFF) 2 else 1;
        let adv: f64 = 0.0;
        let is_zero_width = false;
        if (cp == 0 || cp == 0x200D || cp == 0xFE0E || isRangeBidiControl(cp)) {
            is_zero_width = true;
            if (cp == 0) has_prev = false;
        } else if (cp == 0xFE0F) {
            is_zero_width = true;
            if (has_prev) adv = style.font_size * 0.4;
        } else {
            adv = style.font_size * 0.6;
            if (has_prev && prev_cp < 128 && cp < 128) {
                if (isRangeKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) {
                    adv -= style.font_size * 0.04;
                }
            }
            if (has_prev && prev_cp == 'f' && cp == 'i') {
                adv -= style.font_size * 0.05;
            }
            adv += style.letter_spacing;
        }
        out.total_w += adv;
        if (u16_pos < start_u16) {
            out.prefix_w += adv;
        } else if (u16_pos < end_u16) {
            out.slice_w += adv;
        }
        if (!is_zero_width) {
            prev_cp = cp;
            has_prev = true;
        }
        u16_pos += u16_step;
        i += step_bytes;
    }
    return out;
}

fn collectClientRectsWalk(ctx: *JSContext, node: JSValue, data: *const RangeData, rects: JSValue, rect_count: *u32) {
    if (!jsIsObj(node)) return;
    const nt = getNodeType(ctx, node);
    if (nt == 3) {
        const txt = getNodeDataOrTextVal(ctx, node);
        defer JS_FreeValue(ctx, txt);
        const len = getJsStringLength(ctx, txt);
        if (len == 0) return;

        if (compareBoundaryPointsInternal(ctx, node, 0, data.end_container, data.end_offset) >= 0) return;
        if (compareBoundaryPointsInternal(ctx, node, len, data.start_container, data.start_offset) <= 0) return;

        let s: u32 = 0;
        let e: u32 = len;
        if (jsSameObj(node, data.start_container)) {
            s = @min(len, data.start_offset);
        }
        if (jsSameObj(node, data.end_container)) {
            e = @min(len, data.end_offset);
        }
        if (s < e) {
            let nrect = callGetBoundingClientRect(ctx, node);
            let need_parent = !jsIsObj(nrect);
            if (!need_parent) {
                const wv = jsGetProp(ctx, nrect, "width");
                const hv = jsGetProp(ctx, nrect, "height");
                const wf = jsToDoubleOr(ctx, wv, 0.0);
                const hf = jsToDoubleOr(ctx, hv, 0.0);
                JS_FreeValue(ctx, wv);
                JS_FreeValue(ctx, hv);
                if (wf == 0.0 && hf == 0.0) need_parent = true;
            }
            if (need_parent) {
                JS_FreeValue(ctx, nrect);
                const p = getParentNode(ctx, node);
                nrect = if (jsIsObj(p)) callGetBoundingClientRect(ctx, p) else jsNull();
                JS_FreeValue(ctx, p);
            }
            defer JS_FreeValue(ctx, nrect);
            if (jsIsObj(nrect)) {
                const lv = jsGetProp(ctx, nrect, "left");
                const xv = jsGetProp(ctx, nrect, "x");
                const tv = jsGetProp(ctx, nrect, "top");
                const yv = jsGetProp(ctx, nrect, "y");
                const wv2 = jsGetProp(ctx, nrect, "width");
                const hv = jsGetProp(ctx, nrect, "height");
                const base_x = if (!jsIsUndefined(lv)) jsToDoubleOr(ctx, lv, 0.0) else jsToDoubleOr(ctx, xv, 0.0);
                const base_y = if (!jsIsUndefined(tv)) jsToDoubleOr(ctx, tv, 0.0) else jsToDoubleOr(ctx, yv, 0.0);
                const base_w = jsToDoubleOr(ctx, wv2, 0.0);
                const base_h = jsToDoubleOr(ctx, hv, 0.0);
                JS_FreeValue(ctx, lv);
                JS_FreeValue(ctx, xv);
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, yv);
                JS_FreeValue(ctx, wv2);
                JS_FreeValue(ctx, hv);

                const p_elem = getParentNode(ctx, node);
                let is_svg_text = false;
                if (jsIsObj(p_elem) && getNodeType(ctx, p_elem) == 1) {
                    let pbuf: [64]u8 = [0; 64];
                    const plen = getLowerTagNameLen(ctx, p_elem, &pbuf);
                    const ptag = pbuf[0..plen];
                    if (std.mem.eql(u8, ptag, "text") || std.mem.eql(u8, ptag, "tspan")) {
                        const ns_v = jsGetProp(ctx, p_elem, "namespaceURI");
                        defer JS_FreeValue(ctx, ns_v);
                        if (ns_v.tag == JS_TAG_STRING) {
                            let nslen: usize = 0;
                            const nsptr = JS_ToCStringLen2(ctx, &nslen, ns_v, 0);
                            if (nsptr != null) {
                                const nss = unsafe { nsptr.?[0..nslen] };
                                if (std.mem.indexOf(u8, nss, "svg") != null) {
                                    is_svg_text = true;
                                }
                                JS_FreeCString(ctx, nsptr);
                            }
                        }
                    }
                }
                if (is_svg_text) {
                    JS_FreeValue(ctx, p_elem);
                    let rx = base_x;
                    let rw = base_w;
                    if ((s > 0 || e < len) && len > 0) {
                        const flen = @as(f64, @floatFromInt(len));
                        rx = base_x + base_w * (@as(f64, @floatFromInt(s)) / flen);
                        rw = base_w * (@as(f64, @floatFromInt(e - s)) / flen);
                    }
                    const mr = makeDOMRect(ctx, rx, base_y, rw, base_h);
                    * = JS_SetPropertyUint32(ctx, rects, rect_count.*, mr);
                    rect_count.* += 1;
                } else {
                    const style = getElementTextStyle(ctx, p_elem);
                    JS_FreeValue(ctx, p_elem);
                    const tm = measureRangeTextSliceMetrics(ctx, txt, s, e, style);
                    const rel_x = if (tm.visual_rtl) tm.total_w - tm.prefix_w - tm.slice_w else tm.prefix_w;
                    const rx = base_x + 2.0 + rel_x;
                    const ry = base_y + 2.0;
                    const rw = tm.slice_w;
                    const rh = if (base_h >= 10.0) base_h else 12.0;
                    const mr = makeDOMRect(ctx, rx, ry, rw, rh);
                    * = JS_SetPropertyUint32(ctx, rects, rect_count.*, mr);
                    rect_count.* += 1;
                }
            }
        }
        return;
    }

    if (nt == 1) {
        if (isDisplayNone(ctx, node)) return;
        let tbuf: [64]u8 = [0; 64];
        const tlen = getLowerTagNameLen(ctx, node, &tbuf);
        if (std.mem.eql(u8, tbuf[0..tlen], "details")) {
            const has_attr = jsGetProp(ctx, node, "hasAttribute");
            defer JS_FreeValue(ctx, has_attr);
            let is_open = false;
            if (JS_IsFunction(ctx, has_attr)) {
                const open_s = jsNewString(ctx, "open");
                let args: [1]JSValue = [open_s];
                const res = jsClearException(ctx, JS_Call(ctx, has_attr, node, 1, unsafe { @ptrCast(&args[0]) }));
                is_open = jsToBool(ctx, res);
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, open_s);
            }
            if (!is_open) {
                const cn = getChildNodesProp(ctx, node);
                defer JS_FreeValue(ctx, cn);
                const clen = getArrayLen(ctx, cn);
                let i: u32 = 0;
                while (i < clen) : (i += 1) {
                    const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
                    let cbuf: [64]u8 = [0; 64];
                    const clen_tag = getLowerTagNameLen(ctx, ch, &cbuf);
                    if (getNodeType(ctx, ch) == 1 && std.mem.eql(u8, cbuf[0..clen_tag], "summary")) {
                        collectClientRectsWalk(ctx, ch, data, rects, rect_count);
                        JS_FreeValue(ctx, ch);
                        break;
                    }
                    JS_FreeValue(ctx, ch);
                }
                return;
            }
        }
    }

    const cn = getChildNodesProp(ctx, node);
    defer JS_FreeValue(ctx, cn);
    const clen = getArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = jsClearException(ctx, JS_GetPropertyUint32(ctx, cn, i));
        collectClientRectsWalk(ctx, ch, data, rects, rect_count);
        JS_FreeValue(ctx, ch);
    }
}

fn computeClientRectsArray(ctx: *JSContext, data: *const RangeData): JSValue {
    const rects = JS_NewArray(ctx);
    let rect_count: u32 = 0;
    if (!jsIsObj(data.start_container) || !jsIsObj(data.end_container)) return rects;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let doc = jsGetProp(ctx, data.start_container, "ownerDocument");
    if (!jsIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        if (getNodeType(ctx, data.start_container) == 9) {
            doc = JS_DupValue(ctx, data.start_container);
        } else {
            doc = jsGetProp(ctx, global, "document");
        }
    }
    defer JS_FreeValue(ctx, doc);

    let root = jsNull();
    if (jsIsObj(doc)) {
        const body = jsGetProp(ctx, doc, "body");
        if (jsIsObj(body)) {
            root = body;
        } else {
            JS_FreeValue(ctx, body);
            root = jsGetProp(ctx, doc, "documentElement");
        }
    }
    if (!jsIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = jsNull();
        const gdoc = jsGetProp(ctx, global, "document");
        if (jsIsObj(gdoc)) {
            const gbody = jsGetProp(ctx, gdoc, "body");
            if (jsIsObj(gbody)) {
                root = gbody;
            } else {
                JS_FreeValue(ctx, gbody);
                root = jsGetProp(ctx, gdoc, "documentElement");
            }
        }
        JS_FreeValue(ctx, gdoc);
    }
    if (!jsIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = computeCommonAncestor(ctx, data.start_container, data.end_container);
    }
    defer JS_FreeValue(ctx, root);
    if (!jsIsObj(root)) return rects;

    if (!data.collapsed) {
        collectClientRectsWalk(ctx, root, data, rects, &rect_count);
        if (rect_count == 0 && isInclusiveAncestorNode(ctx, data.start_container, data.end_container)) {
            collectClientRectsWalk(ctx, data.start_container, data, rects, &rect_count);
        }
    }
    if (rect_count == 0 && getNodeType(ctx, data.start_container) == 1) {
        const r = callGetBoundingClientRect(ctx, data.start_container);
        if (jsIsObj(r)) {
            const wv = jsGetProp(ctx, r, "width");
            const hv = jsGetProp(ctx, r, "height");
            const wf = jsToDoubleOr(ctx, wv, 0.0);
            const hf = jsToDoubleOr(ctx, hv, 0.0);
            JS_FreeValue(ctx, wv);
            JS_FreeValue(ctx, hv);
            if (wf > 0.0 || hf > 0.0) {
                * = JS_SetPropertyUint32(ctx, rects, 0, r);
                rect_count = 1;
            } else {
                JS_FreeValue(ctx, r);
            }
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    return rects;
}

@c fn qjs_range_get_client_rects(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const arr = computeClientRectsArray(ctx, data);
    return wrapRectList(ctx, arr);
}

@c fn qjs_range_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_range_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RangeData, @ptrCast(ptr.?)) };
    const rects = computeClientRectsArray(ctx, data);
    defer JS_FreeValue(ctx, rects);

    const len = getArrayLen(ctx, rects);
    if (len == 0) {
        return makeDOMRect(ctx, 0.0, 0.0, 0.0, 0.0);
    }

    let min_x = std.math.inf(f64);
    let min_y = std.math.inf(f64);
    let max_x = -std.math.inf(f64);
    let max_y = -std.math.inf(f64);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const r = jsClearException(ctx, JS_GetPropertyUint32(ctx, rects, i));
        if (jsIsObj(r)) {
            const lv = jsGetProp(ctx, r, "left");
            const tv = jsGetProp(ctx, r, "top");
            const rv = jsGetProp(ctx, r, "right");
            const bv = jsGetProp(ctx, r, "bottom");
            const l = jsToDoubleOr(ctx, lv, min_x);
            const t = jsToDoubleOr(ctx, tv, min_y);
            const ri = jsToDoubleOr(ctx, rv, max_x);
            const b = jsToDoubleOr(ctx, bv, max_y);
            JS_FreeValue(ctx, lv);
            JS_FreeValue(ctx, tv);
            JS_FreeValue(ctx, rv);
            JS_FreeValue(ctx, bv);
            if (l < min_x) min_x = l;
            if (t < min_y) min_y = t;
            if (ri > max_x) max_x = ri;
            if (b > max_y) max_y = b;
        }
        JS_FreeValue(ctx, r);
    }
    const w = @max(0.0, max_x - min_x);
    const h = @max(0.0, max_y - min_y);
    return makeDOMRect(ctx, min_x, min_y, w, h);
}

// ---- Live Range Mutation Hooks ----

@c fn qjs_range_on_replace_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    if (g_live_ranges.items.len == 0) return jsUndefined();
    const node = unsafe { argv[0] };
    const node_key = jsObjKey(node);
    if (node_key == 0) return jsUndefined();
    const bucket = g_ranges_by_container.getPtr(node_key);
    if (bucket == null) return jsUndefined();

    const off = jsToUint32(ctx, unsafe { argv[1] });
    const count = jsToUint32(ctx, unsafe { argv[2] });
    const inserted = jsToUint32(ctx, unsafe { argv[3] });
    const ctx_addr = unsafe { @intFromPtr(ctx) };

    for (data of bucket.?.items) {
        if (data.ctx_ptr != ctx_addr) continue;
        let changed = false;
        if (jsSameObj(data.start_container, node)) {
            if (data.start_offset > off && data.start_offset <= off + count) {
                data.start_offset = off;
                changed = true;
            } else if (data.start_offset > off + count) {
                data.start_offset = data.start_offset + inserted - count;
                changed = true;
            }
        }
        if (jsSameObj(data.end_container, node)) {
            if (data.end_offset > off && data.end_offset <= off + count) {
                data.end_offset = off;
                changed = true;
            } else if (data.end_offset > off + count) {
                data.end_offset = data.end_offset + inserted - count;
                changed = true;
            }
        }
        if (changed) updateRangeCollapsed(data);
    }
    return jsUndefined();
}

@c fn qjs_range_on_split_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) return jsUndefined();
    if (g_live_ranges.items.len == 0) return jsUndefined();
    const old_node = unsafe { argv[0] };
    const new_node = unsafe { argv[1] };
    const off = jsToUint32(ctx, unsafe { argv[2] });
    const parent = unsafe { argv[3] };
    let node_idx: i32 = -1;
    * = JS_ToInt32(ctx, &node_idx, unsafe { argv[4] });
    const ctx_addr = unsafe { @intFromPtr(ctx) };
    const has_parent = jsIsObj(parent) && node_idx >= 0;

    // 1. Update ranges anchored at old_node (copy bucket first since moving to new_node mutates the map).
    const old_key = jsObjKey(old_node);
    if (old_key != 0) {
        if (bucket := g_ranges_by_container.getPtr(old_key)) {
            let affected = ManagedVec<*RangeData>.init(std.heap.c_allocator);
            for (data of bucket.items) {
                if (data.ctx_ptr == ctx_addr) {
                    * = affected.push(data) catch continue;
                }
            }
            for (data of affected.items) {
                let changed = false;
                if (has_parent) {
                    if (jsSameObj(data.start_container, old_node) && data.start_offset > off) {
                        JS_FreeValue(ctx, data.start_container);
                        data.start_container = JS_DupValue(ctx, new_node);
                        data.start_offset -= off;
                        changed = true;
                    }
                    if (jsSameObj(data.end_container, old_node) && data.end_offset > off) {
                        JS_FreeValue(ctx, data.end_container);
                        data.end_container = JS_DupValue(ctx, new_node);
                        data.end_offset -= off;
                        changed = true;
                    }
                } else {
                    if (jsSameObj(data.start_container, old_node) && data.start_offset > off) {
                        data.start_offset = off;
                        changed = true;
                    }
                    if (jsSameObj(data.end_container, old_node) && data.end_offset > off) {
                        data.end_offset = off;
                        changed = true;
                    }
                }
                if (changed) {
                    liveRangeSyncKeys(data);
                    updateRangeCollapsed(data);
                }
            }
        }
    }

    // 2. Update ranges anchored at parent (offsets only, no map mutation).
    if (has_parent) {
        const parent_key = jsObjKey(parent);
        if (parent_key != 0) {
            if (pbucket := g_ranges_by_container.getPtr(parent_key)) {
                const thresh: u32 = @intCast(node_idx + 1);
                for (data of pbucket.items) {
                    if (data.ctx_ptr != ctx_addr) continue;
                    let changed = false;
                    if (jsSameObj(data.start_container, parent) && data.start_offset >= thresh) {
                        data.start_offset += 1;
                        changed = true;
                    }
                    if (jsSameObj(data.end_container, parent) && data.end_offset >= thresh) {
                        data.end_offset += 1;
                        changed = true;
                    }
                    if (changed) updateRangeCollapsed(data);
                }
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_range_on_node_inserted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    if (g_live_ranges.items.len == 0) return jsUndefined();
    const parent = unsafe { argv[0] };
    const parent_key = jsObjKey(parent);
    if (parent_key == 0) return jsUndefined();
    const bucket = g_ranges_by_container.getPtr(parent_key);
    if (bucket == null) return jsUndefined();

    const insert_idx = jsToUint32(ctx, unsafe { argv[1] });
    const delta: u32 = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) jsToUint32(ctx, unsafe { argv[2] }) else 1;
    const ctx_addr = unsafe { @intFromPtr(ctx) };

    for (data of bucket.?.items) {
        if (data.ctx_ptr != ctx_addr) continue;
        let changed = false;
        if (jsSameObj(data.start_container, parent) && data.start_offset > insert_idx) {
            data.start_offset += delta;
            changed = true;
        }
        if (jsSameObj(data.end_container, parent) && data.end_offset > insert_idx) {
            data.end_offset += delta;
            changed = true;
        }
        if (changed) updateRangeCollapsed(data);
    }
    return jsUndefined();
}

@c fn qjs_range_on_node_removed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const parent = unsafe { argv[0] };
    const removed = unsafe { argv[1] };
    const removed_idx = jsToUint32(ctx, unsafe { argv[2] });

    if (g_live_ranges.items.len > 0) {
        const ctx_addr = unsafe { @intFromPtr(ctx) };

        // 1. Update ranges anchored at parent (offsets only, no map mutation).
        const parent_key = jsObjKey(parent);
        if (parent_key != 0) {
            if (pbucket := g_ranges_by_container.getPtr(parent_key)) {
                for (data of pbucket.items) {
                    if (data.ctx_ptr != ctx_addr) continue;
                    let changed = false;
                    if (jsSameObj(data.start_container, parent) && data.start_offset > removed_idx) {
                        data.start_offset -= 1;
                        changed = true;
                    }
                    if (jsSameObj(data.end_container, parent) && data.end_offset > removed_idx) {
                        data.end_offset -= 1;
                        changed = true;
                    }
                    if (changed) updateRangeCollapsed(data);
                }
            }
        }

        // 2. Reparent ranges whose boundary container is removed or a descendant of removed.
        let reparent_start = ManagedVec<*RangeData>.init(std.heap.c_allocator);
        let reparent_end = ManagedVec<*RangeData>.init(std.heap.c_allocator);

        const rem_nt = getNodeType(ctx, removed);
        let rem_is_leaf = (rem_nt == 3 || rem_nt == 4 || rem_nt == 7 || rem_nt == 8 || rem_nt == 10);
        if (!rem_is_leaf) {
            const fc = getFirstChild(ctx, removed);
            rem_is_leaf = !jsIsObj(fc);
            JS_FreeValue(ctx, fc);
        }

        if (rem_is_leaf) {
            const rem_key = jsObjKey(removed);
            if (rem_key != 0) {
                if (rbucket := g_ranges_by_container.getPtr(rem_key)) {
                    for (data of rbucket.items) {
                        if (data.ctx_ptr != ctx_addr) continue;
                        if (jsSameObj(data.start_container, removed)) {
                            * = reparent_start.push(data) catch continue;
                        }
                        if (jsSameObj(data.end_container, removed)) {
                            * = reparent_end.push(data) catch continue;
                        }
                    }
                }
            }
        } else if (g_live_ranges.items.len <= 8) {
            for (data of g_live_ranges.items) {
                if (data.ctx_ptr != ctx_addr) continue;
                const sc = data.start_container;
                const ec = data.end_container;
                if (jsIsObj(sc) && !jsSameObj(sc, parent) && isInclusiveAncestorNode(ctx, removed, sc)) {
                    * = reparent_start.push(data) catch continue;
                }
                if (jsIsObj(ec) && !jsSameObj(ec, parent)) {
                    if (jsSameObj(sc, ec)) {
                        if (reparent_start.items.len > 0 && reparent_start.items[reparent_start.items.len - 1] == data) {
                            * = reparent_end.push(data) catch continue;
                        }
                    } else if (isInclusiveAncestorNode(ctx, removed, ec)) {
                        * = reparent_end.push(data) catch continue;
                    }
                }
            }
        } else {
            // Walk removed subtree iteratively and look up each node in g_ranges_by_container in O(1).
            let stack = ManagedVec<JSValue>.init(std.heap.c_allocator);
            defer {
                for (sv of stack.items) {
                    JS_FreeValue(ctx, sv);
                }
            }
            * = stack.push(JS_DupValue(ctx, removed)) catch {};
            let visited: usize = 0;
            while (stack.items.len > 0 && visited < 100000) : (visited += 1) {
                const cur = stack.pop().?;
                const cur_key = jsObjKey(cur);
                if (cur_key != 0) {
                    if (cbucket := g_ranges_by_container.getPtr(cur_key)) {
                        for (data of cbucket.items) {
                            if (data.ctx_ptr != ctx_addr) continue;
                            if (jsSameObj(data.start_container, cur)) {
                                * = reparent_start.push(data) catch continue;
                            }
                            if (jsSameObj(data.end_container, cur)) {
                                * = reparent_end.push(data) catch continue;
                            }
                        }
                    }
                }
                let child = getFirstChild(ctx, cur);
                let sib_guard: usize = 0;
                while (jsIsObj(child) && sib_guard < 100000) : (sib_guard += 1) {
                    const next = getNextSibling(ctx, child);
                    * = stack.push(child) catch {
                        JS_FreeValue(ctx, child);
                        JS_FreeValue(ctx, next);
                        break;
                    };
                    child = next;
                }
                JS_FreeValue(ctx, child);
                JS_FreeValue(ctx, cur);
            }
        }

        for (data of reparent_start.items) {
            JS_FreeValue(ctx, data.start_container);
            data.start_container = JS_DupValue(ctx, parent);
            data.start_offset = removed_idx;
            liveRangeSyncKeys(data);
            updateRangeCollapsed(data);
        }
        for (data of reparent_end.items) {
            JS_FreeValue(ctx, data.end_container);
            data.end_container = JS_DupValue(ctx, parent);
            data.end_offset = removed_idx;
            liveRangeSyncKeys(data);
            updateRangeCollapsed(data);
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sel_cb = jsGetProp(ctx, global, "selOnNodeRemoved");
    defer JS_FreeValue(ctx, sel_cb);
    if (JS_IsFunction(ctx, sel_cb)) {
        let sargs: [3]JSValue = [parent, removed, jsInt(@intCast(removed_idx))];
        const sr = jsClearException(ctx, JS_Call(ctx, sel_cb, jsUndefined(), 3, unsafe { @ptrCast(&sargs[0]) }));
        JS_FreeValue(ctx, sr);
    }
    return jsUndefined();
}

// ---- Registration ----

pub fn registerRangeClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_abstract_range_class_id == 0) * = JS_NewClassID(rt, &g_abstract_range_class_id);
    let ar_def = JSClassDef{
        class_name: "AbstractRange",
        finalizer: qjs_range_finalizer,
        gc_mark: qjs_range_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_abstract_range_class_id, &ar_def);
    webidlRegisterDescriptor(g_abstract_range_class_id, 0, "AbstractRange");

    const ar_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ar_proto, "startContainer", qjs_ar_get_start_container, null);
    webidlDefineGetterSetter(ctx, ar_proto, "startOffset", qjs_ar_get_start_offset, null);
    webidlDefineGetterSetter(ctx, ar_proto, "endContainer", qjs_ar_get_end_container, null);
    webidlDefineGetterSetter(ctx, ar_proto, "endOffset", qjs_ar_get_end_offset, null);
    webidlDefineGetterSetter(ctx, ar_proto, "collapsed", qjs_ar_get_collapsed, null);
    webidlDefineToStringTag(ctx, ar_proto, "AbstractRange");
    JS_SetClassProto(ctx, g_abstract_range_class_id, JS_DupValue(ctx, ar_proto));
    const ar_ctor = unsafe { JS_NewCFunction2(ctx, qjs_abstract_range_ctor, "AbstractRange", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ar_ctor, ar_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "AbstractRange", JS_DupValue(ctx, ar_ctor), JS_PROP_C_W_E); }
    defer JS_FreeValue(ctx, ar_ctor);

    // StaticRange
    if (g_static_range_class_id == 0) * = JS_NewClassID(rt, &g_static_range_class_id);
    let sr_def = JSClassDef{
        class_name: "StaticRange",
        finalizer: qjs_range_finalizer,
        gc_mark: qjs_range_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_static_range_class_id, &sr_def);
    webidlRegisterDescriptor(g_static_range_class_id, g_abstract_range_class_id, "StaticRange");

    const sr_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, sr_proto, ar_proto);
    webidlDefineToStringTag(ctx, sr_proto, "StaticRange");
    JS_SetClassProto(ctx, g_static_range_class_id, JS_DupValue(ctx, sr_proto));
    const sr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_static_range_ctor, "StaticRange", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetPrototype(ctx, sr_ctor, ar_ctor);
    * = JS_SetConstructor(ctx, sr_ctor, sr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "StaticRange", sr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sr_proto);

    // Range
    if (g_range_class_id == 0) * = JS_NewClassID(rt, &g_range_class_id);
    let r_def = JSClassDef{
        class_name: "Range",
        finalizer: qjs_range_finalizer,
        gc_mark: qjs_range_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_range_class_id, &r_def);
    webidlRegisterDescriptor(g_range_class_id, g_abstract_range_class_id, "Range");

    const r_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, r_proto, ar_proto);
    webidlDefineGetterSetter(ctx, r_proto, "commonAncestorContainer", qjs_range_get_common_ancestor, null);
    webidlDefineMethod(ctx, r_proto, "setStart", qjs_range_set_start, 2);
    webidlDefineMethod(ctx, r_proto, "setEnd", qjs_range_set_end, 2);
    webidlDefineMethod(ctx, r_proto, "setStartBefore", qjs_range_set_start_before, 1);
    webidlDefineMethod(ctx, r_proto, "setStartAfter", qjs_range_set_start_after, 1);
    webidlDefineMethod(ctx, r_proto, "setEndBefore", qjs_range_set_end_before, 1);
    webidlDefineMethod(ctx, r_proto, "setEndAfter", qjs_range_set_end_after, 1);
    webidlDefineMethod(ctx, r_proto, "collapse", qjs_range_collapse, 0);
    webidlDefineMethod(ctx, r_proto, "selectNode", qjs_range_select_node, 1);
    webidlDefineMethod(ctx, r_proto, "selectNodeContents", qjs_range_select_node_contents, 1);
    webidlDefineMethod(ctx, r_proto, "compareBoundaryPoints", qjs_range_compare_boundary_points, 2);
    webidlDefineMethod(ctx, r_proto, "cloneRange", qjs_range_clone_range, 0);
    webidlDefineMethod(ctx, r_proto, "detach", qjs_range_detach, 0);
    webidlDefineMethod(ctx, r_proto, "toString", qjs_range_to_string, 0);
    webidlDefineMethod(ctx, r_proto, "comparePoint", qjs_range_compare_point, 2);
    webidlDefineMethod(ctx, r_proto, "isPointInRange", qjs_range_is_point_in_range, 2);
    webidlDefineMethod(ctx, r_proto, "intersectsNode", qjs_range_intersects_node, 1);
    webidlDefineMethod(ctx, r_proto, "deleteContents", qjs_range_delete_contents, 0);
    webidlDefineMethod(ctx, r_proto, "extractContents", qjs_range_extract_contents, 0);
    webidlDefineMethod(ctx, r_proto, "cloneContents", qjs_range_clone_contents, 0);
    webidlDefineMethod(ctx, r_proto, "insertNode", qjs_range_insert_node, 1);
    webidlDefineMethod(ctx, r_proto, "surroundContents", qjs_range_surround_contents, 1);
    webidlDefineMethod(ctx, r_proto, "createContextualFragment", qjs_range_create_contextual_fragment, 1);
    webidlDefineMethod(ctx, r_proto, "getClientRects", qjs_range_get_client_rects, 0);
    webidlDefineMethod(ctx, r_proto, "getBoundingClientRect", qjs_range_get_bounding_client_rect, 0);
    webidlDefineToStringTag(ctx, r_proto, "Range");
    JS_SetClassProto(ctx, g_range_class_id, JS_DupValue(ctx, r_proto));

    const r_ctor = unsafe { JS_NewCFunction2(ctx, qjs_range_ctor, "Range", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetPrototype(ctx, r_ctor, ar_ctor);
    * = JS_SetConstructor(ctx, r_ctor, r_proto);
    webidlDefineConstant(ctx, r_ctor, r_proto, "START_TO_START", 0);
    webidlDefineConstant(ctx, r_ctor, r_proto, "START_TO_END", 1);
    webidlDefineConstant(ctx, r_ctor, r_proto, "END_TO_END", 2);
    webidlDefineConstant(ctx, r_ctor, r_proto, "END_TO_START", 3);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Range", r_ctor, JS_PROP_C_W_E); }

    JS_FreeValue(ctx, r_proto);
    JS_FreeValue(ctx, ar_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_rangeOnReplaceData", qjs_range_on_replace_data, 4);
    webidlDefineMethod(ctx, global_obj, "__capsurf_rangeOnSplitText", qjs_range_on_split_text, 5);
    webidlDefineMethod(ctx, global_obj, "__capsurf_rangeOnNodeInserted", qjs_range_on_node_inserted, 3);
    webidlDefineMethod(ctx, global_obj, "__capsurf_rangeOnNodeRemoved", qjs_range_on_node_removed, 3);
}
