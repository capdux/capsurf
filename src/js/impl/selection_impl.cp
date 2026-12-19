// src/js/impl/selection_impl.cp
// Native CP implementation for DOM Selection API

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
    JS_NewArray,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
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
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsException,
} from "../qjs_engine.cp";
import { getRangeClassId } from "./range_impl.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_selection_class_id: u32 = 0;
let g_sel_suppress_depth: i32 = 0;

const DIR_NONE: u8 = 0;
const DIR_FORWARD: u8 = 1;
const DIR_BACKWARD: u8 = 2;

struct SelectionData {
    doc: JSValue,
    range: JSValue,
    direction: u8,
    composed_start_node: JSValue,
    composed_start_offset: u32,
    composed_end_node: JSValue,
    composed_end_offset: u32,
    has_composed: bool,
    ctx_ptr: usize = 0,
}

@tls let g_live_selections: std.ArrayListUnmanaged(*SelectionData) = .empty;

// ---- Small JS Helpers ----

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

fn jsStrEq(ctx: *JSContext, val: JSValue, target: []const u8): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    if (len != target.len) return false;
    const slice = unsafe { ptr.?[0..len] };
    return std.mem.eql(u8, slice, target);
}

fn jsStrEqIgnoreCase(ctx: *JSContext, val: JSValue, target_lower: []const u8): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    if (len != target_lower.len) return false;
    const slice = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(slice, target_lower);
}

fn getJsStringLength(ctx: *JSContext, s_val: JSValue): u32 {
    if (s_val.tag != JS_TAG_STRING) return 0;
    const len_v = unsafe { JS_GetPropertyStr(ctx, s_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    return jsToUint32(ctx, len_v);
}

fn jsStringSlice(ctx: *JSContext, s_val: JSValue, start: u32, end_opt: u32?): JSValue {
    if (s_val.tag != JS_TAG_STRING && !jsIsObj(s_val)) return jsNewString(ctx, "");
    const slice_fn = jsClearException(ctx, unsafe { JS_GetPropertyStr(ctx, s_val, "slice") });
    defer JS_FreeValue(ctx, slice_fn);
    if (!JS_IsFunction(ctx, slice_fn)) return jsNewString(ctx, "");
    if (end_v := end_opt) {
        let args: [2]JSValue = [jsInt(@intCast(start)), jsInt(@intCast(end_v))];
        return jsClearException(ctx, JS_Call(ctx, slice_fn, s_val, 2, unsafe { @ptrCast(&args[0]) }));
    }
    let args: [1]JSValue = [jsInt(@intCast(start))];
    return jsClearException(ctx, JS_Call(ctx, slice_fn, s_val, 1, unsafe { @ptrCast(&args[0]) }));
}

fn appendJsString(ctx: *JSContext, buf: *std.ArrayListUnmanaged(u8), s_val: JSValue) {
    if (s_val.tag != JS_TAG_STRING) return;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, s_val, 0);
    if (ptr == null) return;
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) {
        * = buf.appendSlice(std.heap.c_allocator, unsafe { ptr.?[0..len] }) catch {};
    }
}

fn jsToStringVal(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const str_ctor = jsGetProp(ctx, global, "String");
    defer JS_FreeValue(ctx, str_ctor);
    if (JS_IsFunction(ctx, str_ctor)) {
        let args: [1]JSValue = [val];
        const res = jsClearException(ctx, JS_Call(ctx, str_ctor, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
        if (res.tag == JS_TAG_STRING) return res;
        JS_FreeValue(ctx, res);
    }
    return jsNewString(ctx, "");
}

// ---- DOM Traversal Helpers ----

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

fn getParentNode(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    const p = jsGetProp(ctx, node, "parentNode");
    if (jsIsObj(p)) return p;
    JS_FreeValue(ctx, p);
    const pe = jsGetProp(ctx, node, "parentElement");
    if (jsIsObj(pe)) return pe;
    JS_FreeValue(ctx, pe);
    return jsNull();
}

fn getFirstChild(ctx: *JSContext, node: JSValue): JSValue {
    return jsGetProp(ctx, node, "firstChild");
}

fn getNextSibling(ctx: *JSContext, node: JSValue): JSValue {
    return jsGetProp(ctx, node, "nextSibling");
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

fn getNodeTextString(ctx: *JSContext, node: JSValue): JSValue {
    const d = jsGetProp(ctx, node, "data");
    if (!jsIsUndefined(d) && !jsIsNull(d)) {
        const s = jsToStringVal(ctx, d);
        JS_FreeValue(ctx, d);
        return s;
    }
    JS_FreeValue(ctx, d);
    const tc = jsGetProp(ctx, node, "textContent");
    if (!jsIsUndefined(tc) && !jsIsNull(tc)) {
        const s = jsToStringVal(ctx, tc);
        JS_FreeValue(ctx, tc);
        return s;
    }
    JS_FreeValue(ctx, tc);
    return jsNewString(ctx, "");
}

fn getNodeRoot(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    let cur = JS_DupValue(ctx, node);
    let guard: usize = 0;
    while (guard < 4096) : (guard += 1) {
        const p = getParentNode(ctx, cur);
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

fn resolveDoc(ctx: *JSContext, data_doc: JSValue): JSValue {
    if (jsIsObj(data_doc)) return JS_DupValue(ctx, data_doc);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const d = jsGetProp(ctx, global, "document");
    if (jsIsObj(d)) return d;
    JS_FreeValue(ctx, d);
    return jsNull();
}

fn isNodeInDocument(ctx: *JSContext, node: JSValue, doc_opt: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const doc = resolveDoc(ctx, doc_opt);
    defer JS_FreeValue(ctx, doc);
    if (!jsIsObj(doc)) return true;
    if (jsSameObj(node, doc)) return true;

    let curr = JS_DupValue(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(curr) && guard < 4096) : (guard += 1) {
        if (jsSameObj(curr, doc)) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        let next = getParentNode(ctx, curr);
        if (!jsIsObj(next)) {
            JS_FreeValue(ctx, next);
            if (getNodeType(ctx, curr) == 11) {
                next = jsGetProp(ctx, curr, "host");
            } else {
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return false;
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
        const next = getParentNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn findChildUnderAncestor(ctx: *JSContext, ancestor: JSValue, descendant: JSValue): JSValue {
    let child = JS_DupValue(ctx, descendant);
    let guard: usize = 0;
    while (jsIsObj(child) && guard < 4096) : (guard += 1) {
        const p = getParentNode(ctx, child);
        if (jsSameObj(p, ancestor)) {
            JS_FreeValue(ctx, p);
            return child;
        }
        JS_FreeValue(ctx, child);
        child = p;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn childIndexBySibling(ctx: *JSContext, parent: JSValue, child: JSValue): u32 {
    let idx: u32 = 0;
    let sib = getFirstChild(ctx, parent);
    let guard: usize = 0;
    while (jsIsObj(sib) && guard < 100000) : (guard += 1) {
        if (jsSameObj(sib, child)) {
            JS_FreeValue(ctx, sib);
            return idx;
        }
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

    let ancestorsA: std.ArrayListUnmanaged(JSValue) = .empty;
    defer {
        for (anc of ancestorsA.items) {
            JS_FreeValue(ctx, anc);
        }
        ancestorsA.deinit(std.heap.c_allocator);
    }

    let cur = JS_DupValue(ctx, nodeA);
    let guardA: usize = 0;
    while (jsIsObj(cur) && guardA < 4096) : (guardA += 1) {
        * = ancestorsA.append(std.heap.c_allocator, cur) catch {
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

fn isShadowRootObj(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    if (getNodeType(ctx, node) != 11) return false;
    const h = jsGetProp(ctx, node, "host");
    const ok = jsIsObj(h);
    JS_FreeValue(ctx, h);
    return ok;
}

fn getShadowIncludingParent(ctx: *JSContext, node: JSValue): JSValue {
    const p = getParentNode(ctx, node);
    if (jsIsObj(p)) return p;
    JS_FreeValue(ctx, p);
    if (getNodeType(ctx, node) == 11) {
        const h = jsGetProp(ctx, node, "host");
        if (jsIsObj(h)) return h;
        JS_FreeValue(ctx, h);
    }
    return jsNull();
}

fn isShadowIncludingInclusiveAncestor(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (jsSameObj(a, b)) return true;
    let cur = getShadowIncludingParent(ctx, b);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 4096) : (guard += 1) {
        if (jsSameObj(cur, a)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getShadowIncludingParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn compareShadowIncludingBoundaryPoints(ctx: *JSContext, nodeA: JSValue, offsetA: u32, nodeB: JSValue, offsetB: u32): i32 {
    if (jsSameObj(nodeA, nodeB)) {
        if (offsetA == offsetB) return 0;
        return if (offsetA < offsetB) -1 else 1;
    }

    let ancA: std.ArrayListUnmanaged(JSValue) = .empty;
    let ancB: std.ArrayListUnmanaged(JSValue) = .empty;
    defer {
        for (x of ancA.items) JS_FreeValue(ctx, x);
        ancA.deinit(std.heap.c_allocator);
        for (x of ancB.items) JS_FreeValue(ctx, x);
        ancB.deinit(std.heap.c_allocator);
    }

    let ca = JS_DupValue(ctx, nodeA);
    let ga: usize = 0;
    while (jsIsObj(ca) && ga < 4096) : (ga += 1) {
        * = ancA.append(std.heap.c_allocator, ca) catch {
            JS_FreeValue(ctx, ca);
            break;
        };
        ca = getShadowIncludingParent(ctx, ca);
    }
    if (!jsIsObj(ca)) JS_FreeValue(ctx, ca);

    let cb = JS_DupValue(ctx, nodeB);
    let gb: usize = 0;
    while (jsIsObj(cb) && gb < 4096) : (gb += 1) {
        * = ancB.append(std.heap.c_allocator, cb) catch {
            JS_FreeValue(ctx, cb);
            break;
        };
        cb = getShadowIncludingParent(ctx, cb);
    }
    if (!jsIsObj(cb)) JS_FreeValue(ctx, cb);

    // Case 1: nodeA is a shadow-including ancestor of nodeB
    let kb: usize = 1;
    while (kb < ancB.items.len) : (kb += 1) {
        if (jsSameObj(ancB.items[kb], nodeA)) {
            const child = ancB.items[kb - 1];
            if (isShadowRootObj(ctx, child)) return 1;
            const idx = childIndexBySibling(ctx, nodeA, child);
            return if (idx < offsetA) 1 else -1;
        }
    }

    // Case 2: nodeB is a shadow-including ancestor of nodeA
    let ka: usize = 1;
    while (ka < ancA.items.len) : (ka += 1) {
        if (jsSameObj(ancA.items[ka], nodeB)) {
            const child = ancA.items[ka - 1];
            if (isShadowRootObj(ctx, child)) return -1;
            const idx = childIndexBySibling(ctx, nodeB, child);
            return if (offsetB <= idx) 1 else -1;
        }
    }

    // Case 3: Find lowest common shadow-including ancestor
    if (ancA.items.len > 0 && ancB.items.len > 0) {
        let ia = ancA.items.len;
        let ib = ancB.items.len;
        if (jsSameObj(ancA.items[ia - 1], ancB.items[ib - 1])) {
            while (ia > 0 && ib > 0 && jsSameObj(ancA.items[ia - 1], ancB.items[ib - 1])) {
                ia -= 1;
                ib -= 1;
            }
            const childA = ancA.items[ia - 1];
            const childB = ancB.items[ib - 1];
            if (isShadowRootObj(ctx, childA)) return -1;
            if (isShadowRootObj(ctx, childB)) return 1;
            let s = getNextSibling(ctx, childA);
            let sguard: usize = 0;
            while (jsIsObj(s) && sguard < 100000) : (sguard += 1) {
                if (jsSameObj(s, childB)) {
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
    }

    return compareBoundaryPointsInternal(ctx, nodeA, offsetA, nodeB, offsetB);
}

// ---- Selection Change Event Scheduling ----

@c fn qjs_selection_fire_change(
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
    const target_doc = unsafe { func_data[0] };
    if (!jsIsObj(target_doc)) return jsUndefined();

    * = unsafe { JS_SetPropertyStr(ctx, target_doc, "__capsurf_sel_pending", jsBool(false)) };

    const disp_fn = jsGetProp(ctx, target_doc, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_ctor = jsGetProp(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return jsUndefined();

    const ev_name = jsNewString(ctx, "selectionchange");
    defer JS_FreeValue(ctx, ev_name);
    let ctor_args: [1]JSValue = [ev_name];
    const ev = jsClearException(ctx, JS_CallConstructor(ctx, ev_ctor, 1, unsafe { @ptrCast(&ctor_args[0]) }));
    defer JS_FreeValue(ctx, ev);
    if (!jsIsObj(ev)) return jsUndefined();

    let call_args: [1]JSValue = [ev];
    const res = jsClearException(ctx, JS_Call(ctx, disp_fn, target_doc, 1, unsafe { @ptrCast(&call_args[0]) }));
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn scheduleDocumentSelectionChange(ctx: *JSContext, doc_opt: JSValue) {
    const target_doc = resolveDoc(ctx, doc_opt);
    defer JS_FreeValue(ctx, target_doc);
    if (!jsIsObj(target_doc)) return;

    const disp_fn = jsGetProp(ctx, target_doc, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return;

    const pending = jsGetProp(ctx, target_doc, "__capsurf_sel_pending");
    const is_pending = jsToBool(ctx, pending);
    JS_FreeValue(ctx, pending);
    if (is_pending) return;

    * = unsafe { JS_SetPropertyStr(ctx, target_doc, "__capsurf_sel_pending", jsBool(true)) };

    let fdata: [1]JSValue = [target_doc];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_selection_fire_change, "selectionchange", 0, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, cb);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const st_fn = jsGetProp(ctx, global, "setTimeout");
    if (JS_IsFunction(ctx, st_fn)) {
        let args: [2]JSValue = [cb, jsInt(0)];
        const res = jsClearException(ctx, JS_Call(ctx, st_fn, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, st_fn);
        return;
    }
    JS_FreeValue(ctx, st_fn);

    const qm_fn = jsGetProp(ctx, global, "queueMicrotask");
    if (JS_IsFunction(ctx, qm_fn)) {
        let args: [1]JSValue = [cb];
        const res = jsClearException(ctx, JS_Call(ctx, qm_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, qm_fn);
        return;
    }
    JS_FreeValue(ctx, qm_fn);

    let args: [1]JSValue = [jsUndefined()];
    const res = jsClearException(ctx, JS_Call(ctx, cb, jsUndefined(), 0, unsafe { @ptrCast(&args[0]) }));
    JS_FreeValue(ctx, res);
}

fn selScheduleChange(ctx: *JSContext, data: *const SelectionData) {
    scheduleDocumentSelectionChange(ctx, data.doc);
}

// ---- Finalizer & GC Mark ----

@c fn qjs_selection_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_selection_class_id);
    if (p := ptr) {
        const data = unsafe { @as(*SelectionData, @ptrCast(p)) };
        let i: usize = 0;
        while (i < g_live_selections.items.len) : (i += 1) {
            if (g_live_selections.items[i] == data) {
                * = g_live_selections.swapRemove(i);
                break;
            }
        }
        JS_FreeValueRT(rt, data.doc);
        JS_FreeValueRT(rt, data.range);
        JS_FreeValueRT(rt, data.composed_start_node);
        JS_FreeValueRT(rt, data.composed_end_node);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_selection_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_selection_class_id);
    if (p := ptr) {
        const data = unsafe { @as(*SelectionData, @ptrCast(p)) };
        JS_MarkValue(rt, data.doc, mark_func);
        JS_MarkValue(rt, data.range, mark_func);
        JS_MarkValue(rt, data.composed_start_node, mark_func);
        JS_MarkValue(rt, data.composed_end_node, mark_func);
    }
}

fn clearComposedRange(ctx: *JSContext, data: *SelectionData) {
    JS_FreeValue(ctx, data.composed_start_node);
    JS_FreeValue(ctx, data.composed_end_node);
    data.composed_start_node = jsNull();
    data.composed_start_offset = 0;
    data.composed_end_node = jsNull();
    data.composed_end_offset = 0;
    data.has_composed = false;
}

fn setComposedRange(ctx: *JSContext, data: *SelectionData, sc: JSValue, so: u32, ec: JSValue, eo: u32) {
    const new_sc = JS_DupValue(ctx, sc);
    const new_ec = JS_DupValue(ctx, ec);
    JS_FreeValue(ctx, data.composed_start_node);
    JS_FreeValue(ctx, data.composed_end_node);
    data.composed_start_node = new_sc;
    data.composed_start_offset = so;
    data.composed_end_node = new_ec;
    data.composed_end_offset = eo;
    data.has_composed = true;
}

fn selEnsureComposedLive(ctx: *JSContext, data: *SelectionData): bool {
    if (!data.has_composed || !jsIsObj(data.composed_start_node) || !jsIsObj(data.composed_end_node)) {
        clearComposedRange(ctx, data);
        return false;
    }
    if (!isNodeInDocument(ctx, data.composed_start_node, data.doc) || !isNodeInDocument(ctx, data.composed_end_node, data.doc)) {
        clearComposedRange(ctx, data);
        return false;
    }
    return true;
}

// ---- Internal Selection State Helpers ----

fn createSelectionObject(ctx: *JSContext, proto_override: JSValue?, doc: JSValue): JSValue {
    let data = std.heap.c_allocator.create(SelectionData) catch return webidlThrowDOMException(ctx, "Out of memory", "UnknownError");
    if (jsIsObj(doc)) {
        data.doc = JS_DupValue(ctx, doc);
    } else {
        const global = JS_GetGlobalObject(ctx);
        const gdoc = jsGetProp(ctx, global, "document");
        JS_FreeValue(ctx, global);
        if (jsIsObj(gdoc)) {
            data.doc = gdoc;
        } else {
            JS_FreeValue(ctx, gdoc);
            data.doc = jsNull();
        }
    }
    data.range = jsNull();
    data.direction = DIR_NONE;
    data.composed_start_node = jsNull();
    data.composed_start_offset = 0;
    data.composed_end_node = jsNull();
    data.composed_end_offset = 0;
    data.has_composed = false;
    data.ctx_ptr = unsafe { @intFromPtr(ctx) };
    * = g_live_selections.append(std.heap.c_allocator, data) catch {};

    const obj = JS_NewObjectClass(ctx, g_selection_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.doc);
        std.heap.c_allocator.destroy(data);
        return obj;
    }
    if (po := proto_override) {
        if (jsIsObj(po)) {
            * = unsafe { JS_SetPropertyStr(ctx, obj, "__proto__", JS_DupValue(ctx, po)) };
        }
    }
    JS_SetOpaque(obj, data);
    return obj;
}

fn detachRangeSelection(ctx: *JSContext, sel_obj: JSValue, range_obj: JSValue) {
    if (!jsIsObj(range_obj)) return;
    const cur_sel = jsGetProp(ctx, range_obj, "_selection");
    const same = jsSameObj(cur_sel, sel_obj);
    JS_FreeValue(ctx, cur_sel);
    if (same) {
        * = unsafe { JS_SetPropertyStr(ctx, range_obj, "_selection", jsNull()) };
    }
}

fn attachRangeSelection(ctx: *JSContext, sel_obj: JSValue, range_obj: JSValue) {
    if (!jsIsObj(range_obj)) return;
    * = unsafe { JS_SetPropertyStr(ctx, range_obj, "_selection", JS_DupValue(ctx, sel_obj)) };
}

fn selEnsureLive(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData): bool {
    if (!jsIsObj(data.range)) return false;

    const sc = jsGetProp(ctx, data.range, "startContainer");
    const sc_ok = !jsIsObj(sc) || isNodeInDocument(ctx, sc, data.doc);
    JS_FreeValue(ctx, sc);
    if (!sc_ok) {
        detachRangeSelection(ctx, sel_obj, data.range);
        JS_FreeValue(ctx, data.range);
        data.range = jsNull();
        data.direction = DIR_NONE;
        clearComposedRange(ctx, data);
        return false;
    }

    const ec = jsGetProp(ctx, data.range, "endContainer");
    const ec_ok = !jsIsObj(ec) || isNodeInDocument(ctx, ec, data.doc);
    JS_FreeValue(ctx, ec);
    if (!ec_ok) {
        detachRangeSelection(ctx, sel_obj, data.range);
        JS_FreeValue(ctx, data.range);
        data.range = jsNull();
        data.direction = DIR_NONE;
        clearComposedRange(ctx, data);
        return false;
    }

    return true;
}

fn createNewRange(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const range_ctor = jsGetProp(ctx, global, "Range");
    defer JS_FreeValue(ctx, range_ctor);
    if (!JS_IsFunction(ctx, range_ctor)) return jsNull();
    let args: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, range_ctor, 0, unsafe { @ptrCast(&args[0]) });
}

fn callRangeSetPoint(ctx: *JSContext, range_obj: JSValue, method_name: [*c]const u8, node: JSValue, offset: u32): bool {
    const fn_val = jsGetProp(ctx, range_obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    let args: [2]JSValue = [node, jsInt(@intCast(offset))];
    const res = JS_Call(ctx, fn_val, range_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    JS_FreeValue(ctx, res);
    return true;
}

fn getAnchorNodeInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData): JSValue {
    if (!selEnsureLive(ctx, sel_obj, data)) return jsNull();
    if (data.direction == DIR_BACKWARD) return jsGetProp(ctx, data.range, "endContainer");
    return jsGetProp(ctx, data.range, "startContainer");
}

fn getAnchorOffsetInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData): u32 {
    if (!selEnsureLive(ctx, sel_obj, data)) return 0;
    const prop_v = if (data.direction == DIR_BACKWARD) jsGetProp(ctx, data.range, "endOffset") else jsGetProp(ctx, data.range, "startOffset");
    defer JS_FreeValue(ctx, prop_v);
    return jsToUint32(ctx, prop_v);
}

fn getFocusNodeInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData): JSValue {
    if (!selEnsureLive(ctx, sel_obj, data)) return jsNull();
    if (data.direction == DIR_BACKWARD) return jsGetProp(ctx, data.range, "startContainer");
    return jsGetProp(ctx, data.range, "endContainer");
}

fn getFocusOffsetInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData): u32 {
    if (!selEnsureLive(ctx, sel_obj, data)) return 0;
    const prop_v = if (data.direction == DIR_BACKWARD) jsGetProp(ctx, data.range, "startOffset") else jsGetProp(ctx, data.range, "endOffset");
    defer JS_FreeValue(ctx, prop_v);
    return jsToUint32(ctx, prop_v);
}

fn clearLastSelControl(ctx: *JSContext, doc_opt: JSValue) {
    const doc = resolveDoc(ctx, doc_opt);
    defer JS_FreeValue(ctx, doc);
    if (jsIsObj(doc)) {
        * = unsafe { JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", jsNull()) };
    }
}

fn removeAllRangesInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData) {
    const had_range = jsIsObj(data.range) || data.has_composed;
    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, sel_obj, data.range);
        JS_FreeValue(ctx, data.range);
        data.range = jsNull();
    }
    clearComposedRange(ctx, data);
    clearLastSelControl(ctx, data.doc);
    data.direction = DIR_NONE;
    if (had_range) {
        selScheduleChange(ctx, data);
    }
}

fn selFocusEditingHostIfNeeded(ctx: *JSContext, data: *const SelectionData, node: JSValue) {
    let cur = if (getNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else getParentNode(ctx, node);
    defer JS_FreeValue(ctx, cur);
    if (!jsIsObj(cur) || getNodeType(ctx, cur) != 1) return;

    const ice_init = jsGetProp(ctx, cur, "isContentEditable");
    const is_ed = jsToBool(ctx, ice_init);
    JS_FreeValue(ctx, ice_init);
    if (!is_ed) return;

    let host = JS_DupValue(ctx, cur);
    defer JS_FreeValue(ctx, host);
    let guard: usize = 0;
    while (guard < 256) : (guard += 1) {
        const p = getParentNode(ctx, host);
        if (!jsIsObj(p) || getNodeType(ctx, p) != 1) {
            JS_FreeValue(ctx, p);
            break;
        }
        const p_ice = jsGetProp(ctx, p, "isContentEditable");
        const p_ed = jsToBool(ctx, p_ice);
        JS_FreeValue(ctx, p_ice);
        if (!p_ed) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, host);
        host = p;
    }

    const doc = resolveDoc(ctx, data.doc);
    defer JS_FreeValue(ctx, doc);
    if (jsIsObj(doc)) {
        const ae = jsGetProp(ctx, doc, "activeElement");
        const already = jsSameObj(ae, host);
        JS_FreeValue(ctx, ae);
        if (already) return;
    }
    const focus_fn = jsGetProp(ctx, host, "focus");
    defer JS_FreeValue(ctx, focus_fn);
    if (JS_IsFunction(ctx, focus_fn)) {
        let args: [1]JSValue = [jsUndefined()];
        const res = jsClearException(ctx, JS_Call(ctx, focus_fn, host, 0, unsafe { @ptrCast(&args[0]) }));
        JS_FreeValue(ctx, res);
    }
}

fn collapseInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData, node: JSValue, offset_val: JSValue): JSValue {
    if (jsIsNull(node) || jsIsUndefined(node)) {
        removeAllRangesInternal(ctx, sel_obj, data);
        return jsUndefined();
    }
    if (!jsIsObj(node)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'collapse' on 'Selection': parameter 1 is not of type 'Node'.");
    }
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "collapse: node is a DocumentType", "InvalidNodeTypeError");
    }
    const o_f = if (jsIsUndefined(offset_val)) 0.0 else jsToDoubleOr(ctx, offset_val, 0.0);
    if (o_f < 0.0) {
        return webidlThrowDOMException(ctx, "collapse: offset out of bounds", "IndexSizeError");
    }
    const max_len = getNodeLength(ctx, node);
    if (o_f > @as(f64, @floatFromInt(max_len))) {
        return webidlThrowDOMException(ctx, "collapse: offset out of bounds", "IndexSizeError");
    }
    const o: u32 = @intFromFloat(o_f);
    if (!isNodeInDocument(ctx, node, data.doc)) {
        return jsUndefined();
    }
    const r = createNewRange(ctx);
    if (!jsIsObj(r)) {
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    * = callRangeSetPoint(ctx, r, "setStart", node, o);
    * = callRangeSetPoint(ctx, r, "setEnd", node, o);

    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, sel_obj, data.range);
        JS_FreeValue(ctx, data.range);
    }
    data.range = r;
    attachRangeSelection(ctx, sel_obj, r);
    setComposedRange(ctx, data, node, o, node, o);
    clearLastSelControl(ctx, data.doc);
    data.direction = DIR_NONE;
    selFocusEditingHostIfNeeded(ctx, data, node);
    selScheduleChange(ctx, data);
    return jsUndefined();
}

fn extendInternal(ctx: *JSContext, sel_obj: JSValue, data: *SelectionData, node: JSValue, offset_val: JSValue): JSValue {
    if (!jsIsObj(node)) {
        return webidlThrowTypeError(ctx, "extend: node required");
    }
    if (!isNodeInDocument(ctx, node, data.doc)) {
        return jsUndefined();
    }
    if (!selEnsureLive(ctx, sel_obj, data)) {
        return webidlThrowDOMException(ctx, "extend: there is no selection", "InvalidStateError");
    }
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "extend: node is a DocumentType", "InvalidNodeTypeError");
    }
    const o_f = if (jsIsUndefined(offset_val)) 0.0 else jsToDoubleOr(ctx, offset_val, 0.0);
    if (o_f < 0.0) {
        return webidlThrowDOMException(ctx, "extend: offset out of bounds", "IndexSizeError");
    }
    const max_len = getNodeLength(ctx, node);
    if (o_f > @as(f64, @floatFromInt(max_len))) {
        return webidlThrowDOMException(ctx, "extend: offset out of bounds", "IndexSizeError");
    }
    const o: u32 = @intFromFloat(o_f);

    const anchor_node = getAnchorNodeInternal(ctx, sel_obj, data);
    defer JS_FreeValue(ctx, anchor_node);
    const anchor_offset = getAnchorOffsetInternal(ctx, sel_obj, data);
    if (!jsIsObj(anchor_node)) return jsUndefined();

    const cmp = compareShadowIncludingBoundaryPoints(ctx, anchor_node, anchor_offset, node, o);
    const is_backward = cmp > 0;
    const start_node = if (is_backward) node else anchor_node;
    const start_offset = if (is_backward) o else anchor_offset;
    const end_node = if (is_backward) anchor_node else node;
    const end_offset = if (is_backward) anchor_offset else o;

    setComposedRange(ctx, data, start_node, start_offset, end_node, end_offset);

    const r_anchor = getNodeRoot(ctx, anchor_node);
    const r_focus = getNodeRoot(ctx, node);
    const same_root = jsSameObj(r_anchor, r_focus);
    JS_FreeValue(ctx, r_anchor);
    JS_FreeValue(ctx, r_focus);

    const new_range = createNewRange(ctx);
    if (!jsIsObj(new_range)) {
        JS_FreeValue(ctx, new_range);
        return jsUndefined();
    }

    g_sel_suppress_depth += 1;
    if (same_root) {
        * = callRangeSetPoint(ctx, new_range, "setStart", start_node, start_offset);
        * = callRangeSetPoint(ctx, new_range, "setEnd", end_node, end_offset);
    } else {
        * = callRangeSetPoint(ctx, new_range, "setStart", node, o);
        * = callRangeSetPoint(ctx, new_range, "setEnd", node, o);
    }
    g_sel_suppress_depth -= 1;

    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, sel_obj, data.range);
        JS_FreeValue(ctx, data.range);
    }
    data.range = new_range;
    attachRangeSelection(ctx, sel_obj, new_range);
    clearLastSelControl(ctx, data.doc);

    if (jsSameObj(start_node, end_node) && start_offset == end_offset) {
        data.direction = DIR_NONE;
    } else if (is_backward) {
        data.direction = DIR_BACKWARD;
    } else {
        data.direction = DIR_FORWARD;
    }
    selScheduleChange(ctx, data);
    return jsUndefined();
}

// ---- Constructor ----

@c fn qjs_selection_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// ---- Getters ----

@c fn qjs_sel_get_range_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    return jsInt(if (selEnsureLive(ctx, this_val, data)) 1 else 0);
}

@c fn qjs_sel_get_is_collapsed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) return jsBool(true);
    const col_v = jsGetProp(ctx, data.range, "collapsed");
    defer JS_FreeValue(ctx, col_v);
    return jsBool(jsToBool(ctx, col_v));
}

@c fn qjs_sel_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) return jsNewString(ctx, "None");
    const col_v = jsGetProp(ctx, data.range, "collapsed");
    const is_col = jsToBool(ctx, col_v);
    JS_FreeValue(ctx, col_v);
    return jsNewString(ctx, if (is_col) "Caret" else "Range");
}

@c fn qjs_sel_get_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) return jsNewString(ctx, "none");
    if (data.direction == DIR_FORWARD) return jsNewString(ctx, "forward");
    if (data.direction == DIR_BACKWARD) return jsNewString(ctx, "backward");
    return jsNewString(ctx, "none");
}

@c fn qjs_sel_get_anchor_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    return getAnchorNodeInternal(ctx, this_val, data);
}

@c fn qjs_sel_get_anchor_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    return jsInt(@intCast(getAnchorOffsetInternal(ctx, this_val, data)));
}

@c fn qjs_sel_get_focus_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    return getFocusNodeInternal(ctx, this_val, data);
}

@c fn qjs_sel_get_focus_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    return jsInt(@intCast(getFocusOffsetInternal(ctx, this_val, data)));
}

// ---- Methods ----

@c fn qjs_sel_get_range_at(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "getRangeAt")) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) {
        return webidlThrowDOMException(ctx, "Selection.getRangeAt: index out of range", "IndexSizeError");
    }
    const idx = jsToUint32(ctx, unsafe { argv[0] });
    if (idx != 0) {
        return webidlThrowDOMException(ctx, "Selection.getRangeAt: index out of range", "IndexSizeError");
    }
    if (data.has_composed && jsIsObj(data.composed_start_node) && jsIsObj(data.composed_end_node)) {
        const rs = getNodeRoot(ctx, data.composed_start_node);
        const re = getNodeRoot(ctx, data.composed_end_node);
        const same = jsSameObj(rs, re);
        JS_FreeValue(ctx, rs);
        JS_FreeValue(ctx, re);
        if (!same) {
            const col_v = jsGetProp(ctx, data.range, "collapsed");
            const is_col = jsToBool(ctx, col_v);
            JS_FreeValue(ctx, col_v);
            if (!is_col) {
                return webidlThrowDOMException(ctx, "Selection.getRangeAt: index out of range", "IndexSizeError");
            }
        }
    }
    return JS_DupValue(ctx, data.range);
}

@c fn qjs_sel_delete_from_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (selEnsureLive(ctx, this_val, data)) {
        g_sel_suppress_depth += 1;
        const del_fn = jsGetProp(ctx, data.range, "deleteContents");
        if (JS_IsFunction(ctx, del_fn)) {
            let args: [1]JSValue = [jsUndefined()];
            const res = jsClearException(ctx, JS_Call(ctx, del_fn, data.range, 0, unsafe { @ptrCast(&args[0]) }));
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, del_fn);
        g_sel_suppress_depth -= 1;
        selScheduleChange(ctx, data);
    }
    return jsUndefined();
}

@c fn qjs_sel_add_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "addRange")) return jsException();
    const range_obj = unsafe { argv[0] };
    if (!jsIsObj(range_obj) || JS_GetOpaque(range_obj, getRangeClassId()) == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'addRange' on 'Selection': parameter 1 is not of type 'Range'.");
    }
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };

    const sc = jsGetProp(ctx, range_obj, "startContainer");
    const ec = jsGetProp(ctx, range_obj, "endContainer");
    const in_doc = isNodeInDocument(ctx, sc, data.doc) && isNodeInDocument(ctx, ec, data.doc);
    JS_FreeValue(ctx, sc);
    JS_FreeValue(ctx, ec);
    if (!in_doc) return jsUndefined();

    if (selEnsureLive(ctx, this_val, data)) return jsUndefined();

    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, this_val, data.range);
        JS_FreeValue(ctx, data.range);
    }
    data.range = JS_DupValue(ctx, range_obj);
    attachRangeSelection(ctx, this_val, range_obj);

    const sc_c = jsGetProp(ctx, range_obj, "startContainer");
    const so_v = jsGetProp(ctx, range_obj, "startOffset");
    const ec_c = jsGetProp(ctx, range_obj, "endContainer");
    const eo_v = jsGetProp(ctx, range_obj, "endOffset");
    setComposedRange(ctx, data, sc_c, jsToUint32(ctx, so_v), ec_c, jsToUint32(ctx, eo_v));
    JS_FreeValue(ctx, sc_c);
    JS_FreeValue(ctx, so_v);
    JS_FreeValue(ctx, ec_c);
    JS_FreeValue(ctx, eo_v);

    const col_v = jsGetProp(ctx, range_obj, "collapsed");
    const is_col = jsToBool(ctx, col_v);
    JS_FreeValue(ctx, col_v);
    clearLastSelControl(ctx, data.doc);
    data.direction = if (is_col) DIR_NONE else DIR_FORWARD;
    selScheduleChange(ctx, data);
    return jsUndefined();
}

@c fn qjs_sel_remove_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "removeRange")) return jsException();
    const range_obj = unsafe { argv[0] };
    if (!jsIsObj(range_obj) || JS_GetOpaque(range_obj, getRangeClassId()) == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeRange' on 'Selection': parameter 1 is not of type 'Range'.");
    }
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data) || !jsSameObj(data.range, range_obj)) {
        return webidlThrowDOMException(ctx, "removeRange: the given Range is not in the selection", "NotFoundError");
    }
    detachRangeSelection(ctx, this_val, data.range);
    JS_FreeValue(ctx, data.range);
    data.range = jsNull();
    clearComposedRange(ctx, data);
    data.direction = DIR_NONE;
    selScheduleChange(ctx, data);
    return jsUndefined();
}

@c fn qjs_sel_remove_all_ranges(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    removeAllRangesInternal(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_sel_empty(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    removeAllRangesInternal(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_sel_collapse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "collapse")) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    const node = unsafe { argv[0] };
    const off_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return collapseInternal(ctx, this_val, data, node, off_v);
}

@c fn qjs_sel_set_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "setPosition")) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    const node = unsafe { argv[0] };
    const off_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return collapseInternal(ctx, this_val, data, node, off_v);
}

@c fn qjs_sel_collapse_to_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) {
        return webidlThrowDOMException(ctx, "collapseToStart: there is no selection", "InvalidStateError");
    }
    const sc = jsGetProp(ctx, data.range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = jsGetProp(ctx, data.range, "startOffset");
    defer JS_FreeValue(ctx, so);
    return collapseInternal(ctx, this_val, data, sc, so);
}

@c fn qjs_sel_collapse_to_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) {
        return webidlThrowDOMException(ctx, "collapseToEnd: there is no selection", "InvalidStateError");
    }
    const ec = jsGetProp(ctx, data.range, "endContainer");
    defer JS_FreeValue(ctx, ec);
    const eo = jsGetProp(ctx, data.range, "endOffset");
    defer JS_FreeValue(ctx, eo);
    return collapseInternal(ctx, this_val, data, ec, eo);
}

@c fn qjs_sel_extend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "extend")) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    const node = unsafe { argv[0] };
    const off_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return extendInternal(ctx, this_val, data, node, off_v);
}

@c fn qjs_sel_set_base_and_extent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 4, "Selection", "setBaseAndExtent")) return jsException();
    const anchor_node = unsafe { argv[0] };
    const anchor_off_v = unsafe { argv[1] };
    const focus_node = unsafe { argv[2] };
    const focus_off_v = unsafe { argv[3] };
    if (!jsIsObj(anchor_node) || !jsIsObj(focus_node)) {
        return webidlThrowTypeError(ctx, "setBaseAndExtent: nodes required");
    }
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };

    const ao_f = if (jsIsUndefined(anchor_off_v)) 0.0 else jsToDoubleOr(ctx, anchor_off_v, 0.0);
    const fo_f = if (jsIsUndefined(focus_off_v)) 0.0 else jsToDoubleOr(ctx, focus_off_v, 0.0);
    if (ao_f < 0.0 || ao_f > @as(f64, @floatFromInt(getNodeLength(ctx, anchor_node)))) {
        return webidlThrowDOMException(ctx, "setBaseAndExtent: anchor offset out of bounds", "IndexSizeError");
    }
    if (fo_f < 0.0 || fo_f > @as(f64, @floatFromInt(getNodeLength(ctx, focus_node)))) {
        return webidlThrowDOMException(ctx, "setBaseAndExtent: focus offset out of bounds", "IndexSizeError");
    }
    const ao: u32 = @intFromFloat(ao_f);
    const fo: u32 = @intFromFloat(fo_f);

    if (!isNodeInDocument(ctx, anchor_node, data.doc) || !isNodeInDocument(ctx, focus_node, data.doc)) {
        return jsUndefined();
    }

    const cmp = compareShadowIncludingBoundaryPoints(ctx, anchor_node, ao, focus_node, fo);
    const is_backward = cmp > 0;
    const start_node = if (is_backward) focus_node else anchor_node;
    const start_offset = if (is_backward) fo else ao;
    const end_node = if (is_backward) anchor_node else focus_node;
    const end_offset = if (is_backward) ao else fo;

    setComposedRange(ctx, data, start_node, start_offset, end_node, end_offset);

    const r = createNewRange(ctx);
    if (!jsIsObj(r)) {
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }

    const r_anchor = getNodeRoot(ctx, anchor_node);
    const r_focus = getNodeRoot(ctx, focus_node);
    const same_root = jsSameObj(r_anchor, r_focus);
    if (same_root) {
        * = callRangeSetPoint(ctx, r, "setStart", start_node, start_offset);
        * = callRangeSetPoint(ctx, r, "setEnd", end_node, end_offset);
    } else {
        const doc = resolveDoc(ctx, data.doc);
        const anchor_in_doc = jsIsObj(doc) && jsSameObj(r_anchor, doc);
        const focus_in_doc = jsIsObj(doc) && jsSameObj(r_focus, doc);
        JS_FreeValue(ctx, doc);
        if (anchor_in_doc && !focus_in_doc) {
            * = callRangeSetPoint(ctx, r, "setStart", anchor_node, ao);
            * = callRangeSetPoint(ctx, r, "setEnd", anchor_node, ao);
        } else {
            * = callRangeSetPoint(ctx, r, "setStart", focus_node, fo);
            * = callRangeSetPoint(ctx, r, "setEnd", focus_node, fo);
        }
    }
    JS_FreeValue(ctx, r_anchor);
    JS_FreeValue(ctx, r_focus);

    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, this_val, data.range);
        JS_FreeValue(ctx, data.range);
    }
    data.range = r;
    attachRangeSelection(ctx, this_val, r);
    if (jsSameObj(start_node, end_node) && start_offset == end_offset) {
        data.direction = DIR_NONE;
    } else if (is_backward) {
        data.direction = DIR_BACKWARD;
    } else {
        data.direction = DIR_FORWARD;
    }
    selScheduleChange(ctx, data);
    return jsUndefined();
}

@c fn qjs_sel_select_all_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "selectAllChildren")) return jsException();
    const node = unsafe { argv[0] };
    if (!jsIsObj(node)) {
        return webidlThrowTypeError(ctx, "selectAllChildren: node required");
    }
    if (getNodeType(ctx, node) == 10) {
        return webidlThrowDOMException(ctx, "selectAllChildren: node is a DocumentType", "InvalidNodeTypeError");
    }
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!isNodeInDocument(ctx, node, data.doc)) return jsUndefined();

    const cn = getChildNodesProp(ctx, node);
    const child_count = getArrayLen(ctx, cn);
    JS_FreeValue(ctx, cn);

    const r = createNewRange(ctx);
    if (!jsIsObj(r)) {
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    * = callRangeSetPoint(ctx, r, "setStart", node, 0);
    * = callRangeSetPoint(ctx, r, "setEnd", node, child_count);

    if (jsIsObj(data.range)) {
        detachRangeSelection(ctx, this_val, data.range);
        JS_FreeValue(ctx, data.range);
    }
    data.range = r;
    attachRangeSelection(ctx, this_val, r);
    setComposedRange(ctx, data, node, 0, node, child_count);
    data.direction = DIR_FORWARD;
    selScheduleChange(ctx, data);
    return jsUndefined();
}

@c fn qjs_sel_contains_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Selection", "containsNode")) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data) || !jsIsObj(unsafe { argv[0] })) {
        return jsBool(false);
    }
    const node = unsafe { argv[0] };
    const allow_partial = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
    if (!isNodeInDocument(ctx, node, data.doc)) return jsBool(false);

    const parent = jsGetProp(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsBool(false);

    const kids = getChildNodesProp(ctx, parent);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let idx: i32 = -1;
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const kid = jsClearException(ctx, JS_GetPropertyUint32(ctx, kids, i));
        const is_match = jsSameObj(kid, node);
        JS_FreeValue(ctx, kid);
        if (is_match) {
            idx = @intCast(i);
            break;
        }
    }
    if (idx < 0) return jsBool(false);
    const uidx: u32 = @intCast(idx);

    const sc = jsGetProp(ctx, data.range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const ec = jsGetProp(ctx, data.range, "endContainer");
    defer JS_FreeValue(ctx, ec);
    const so_v = jsGetProp(ctx, data.range, "startOffset");
    const so = jsToUint32(ctx, so_v);
    JS_FreeValue(ctx, so_v);
    const eo_v = jsGetProp(ctx, data.range, "endOffset");
    const eo = jsToUint32(ctx, eo_v);
    JS_FreeValue(ctx, eo_v);

    if (allow_partial) {
        const col_v = jsGetProp(ctx, data.range, "collapsed");
        const is_col = jsToBool(ctx, col_v);
        JS_FreeValue(ctx, col_v);
        const cmp1 = compareBoundaryPointsInternal(ctx, parent, uidx, ec, eo);
        const start_before_end = cmp1 < 0 || (cmp1 == 0 && is_col);
        const cmp2 = compareBoundaryPointsInternal(ctx, parent, uidx + 1, sc, so);
        const end_after_start = cmp2 > 0 || (cmp2 == 0 && is_col);
        return jsBool(start_before_end && end_after_start);
    }

    const c_start = compareBoundaryPointsInternal(ctx, parent, uidx, sc, so);
    const c_end = compareBoundaryPointsInternal(ctx, parent, uidx + 1, ec, eo);
    return jsBool(c_start >= 0 && c_end <= 0);
}

// ---- modify() ----

fn selIsElementEditable(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node) || getNodeType(ctx, node) != 1) return false;
    const ed_v = jsGetProp(ctx, node, "isContentEditable");
    defer JS_FreeValue(ctx, ed_v);
    return jsToBool(ctx, ed_v);
}

fn selFindEditingHost(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    let cur = if (getNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else getParentNode(ctx, node);
    if (!selIsElementEditable(ctx, cur)) {
        JS_FreeValue(ctx, cur);
        return jsNull();
    }
    let guard: usize = 0;
    while (guard < 256) : (guard += 1) {
        const p = getParentNode(ctx, cur);
        if (!selIsElementEditable(ctx, p)) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

fn collectTextNodesWalk(ctx: *JSContext, n: JSValue, list: *std.ArrayListUnmanaged(JSValue), depth: usize, skip_non_editable: bool) {
    if (!jsIsObj(n) || depth > 512) return;
    const nt = getNodeType(ctx, n);
    if (nt == 3) {
        * = list.append(std.heap.c_allocator, JS_DupValue(ctx, n)) catch {};
        return;
    }
    if (skip_non_editable && depth > 0 && nt == 1 && !selIsElementEditable(ctx, n)) {
        return;
    }
    const kids = getChildNodesProp(ctx, n);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const kid = jsClearException(ctx, JS_GetPropertyUint32(ctx, kids, i));
        collectTextNodesWalk(ctx, kid, list, depth + 1, skip_non_editable);
        JS_FreeValue(ctx, kid);
    }
}

fn isAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c || c == 0x0b;
}

fn selIsTagIgnoreCase(ctx: *JSContext, node: JSValue, target_lower: []const u8): bool {
    if (!jsIsObj(node) || getNodeType(ctx, node) != 1) return false;
    let tag_v = jsGetProp(ctx, node, "localName");
    if (tag_v.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, tag_v);
        tag_v = jsGetProp(ctx, node, "tagName");
    }
    defer JS_FreeValue(ctx, tag_v);
    return jsStrEqIgnoreCase(ctx, tag_v, target_lower);
}

fn selIsBlockElement(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node) || getNodeType(ctx, node) != 1) return false;
    let tag_v = jsGetProp(ctx, node, "localName");
    if (tag_v.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, tag_v);
        tag_v = jsGetProp(ctx, node, "tagName");
    }
    defer JS_FreeValue(ctx, tag_v);
    return jsStrEqIgnoreCase(ctx, tag_v, "p") ||
        jsStrEqIgnoreCase(ctx, tag_v, "div") ||
        jsStrEqIgnoreCase(ctx, tag_v, "li") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h1") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h2") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h3") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h4") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h5") ||
        jsStrEqIgnoreCase(ctx, tag_v, "h6") ||
        jsStrEqIgnoreCase(ctx, tag_v, "blockquote") ||
        jsStrEqIgnoreCase(ctx, tag_v, "pre") ||
        jsStrEqIgnoreCase(ctx, tag_v, "section") ||
        jsStrEqIgnoreCase(ctx, tag_v, "article") ||
        jsStrEqIgnoreCase(ctx, tag_v, "header") ||
        jsStrEqIgnoreCase(ctx, tag_v, "footer") ||
        jsStrEqIgnoreCase(ctx, tag_v, "main") ||
        jsStrEqIgnoreCase(ctx, tag_v, "nav") ||
        jsStrEqIgnoreCase(ctx, tag_v, "aside") ||
        jsStrEqIgnoreCase(ctx, tag_v, "dd") ||
        jsStrEqIgnoreCase(ctx, tag_v, "dt") ||
        jsStrEqIgnoreCase(ctx, tag_v, "td") ||
        jsStrEqIgnoreCase(ctx, tag_v, "th") ||
        jsStrEqIgnoreCase(ctx, tag_v, "body");
}

fn selNearestBlock(ctx: *JSContext, node: JSValue): JSValue {
    let cur = getParentNode(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 256) : (guard += 1) {
        if (selIsBlockElement(ctx, cur)) return cur;
        const p = getParentNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn selIsNodeInside(ctx: *JSContext, node: JSValue, ancestor: JSValue): bool {
    if (!jsIsObj(node) || !jsIsObj(ancestor)) return false;
    let cur = JS_DupValue(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 256) : (guard += 1) {
        if (jsSameObj(cur, ancestor)) {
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

fn selIsWhitespaceOnlyText(ctx: *JSContext, tn: JSValue): bool {
    const tv = getNodeTextString(ctx, tn);
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return true;
    defer JS_FreeCString(ctx, ptr);
    const bytes = unsafe { ptr.?[0..len] };
    let i: usize = 0;
    while (i < len) : (i += 1) {
        if (!isAsciiSpace(bytes[i])) return false;
    }
    return true;
}

fn selHasBrBetween(ctx: *JSContext, left_node: JSValue, right_node: JSValue): bool {
    const ns = jsGetProp(ctx, left_node, "nextSibling");
    const ns_br = selIsTagIgnoreCase(ctx, ns, "br");
    JS_FreeValue(ctx, ns);
    if (ns_br) return true;
    const ps = jsGetProp(ctx, right_node, "previousSibling");
    const ps_br = selIsTagIgnoreCase(ctx, ps, "br");
    JS_FreeValue(ctx, ps);
    return ps_br;
}

fn selHasAtomicBreakBetween(ctx: *JSContext, left_node: JSValue, right_node: JSValue, skip_non_editable: bool): bool {
    if (selHasBrBetween(ctx, left_node, right_node)) return true;
    if (skip_non_editable) {
        const ns = jsGetProp(ctx, left_node, "nextSibling");
        const ns_ne = jsIsObj(ns) && getNodeType(ctx, ns) == 1 && !selIsElementEditable(ctx, ns);
        JS_FreeValue(ctx, ns);
        if (ns_ne) return true;
        const ps = jsGetProp(ctx, right_node, "previousSibling");
        const ps_ne = jsIsObj(ps) && getNodeType(ctx, ps) == 1 && !selIsElementEditable(ctx, ps);
        JS_FreeValue(ctx, ps);
        if (ps_ne) return true;
    }
    return false;
}

fn selIsNodeRtl(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    let cur = if (getNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else getParentNode(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 256) : (guard += 1) {
        if (getNodeType(ctx, cur) == 1) {
            const dir_v = jsGetProp(ctx, cur, "dir");
            const is_rtl = jsStrEqIgnoreCase(ctx, dir_v, "rtl");
            const is_ltr = jsStrEqIgnoreCase(ctx, dir_v, "ltr");
            JS_FreeValue(ctx, dir_v);
            if (is_rtl) {
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (is_ltr) {
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        const p = getParentNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    const el = if (getNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else getParentNode(ctx, node);
    defer JS_FreeValue(ctx, el);
    if (jsIsObj(el) && getNodeType(ctx, el) == 1) {
        const cs = selGetComputedStyleObj(ctx, el);
        defer JS_FreeValue(ctx, cs);
        const dv = selGetStyleProp(ctx, cs, "direction");
        defer JS_FreeValue(ctx, dv);
        return jsStrEqIgnoreCase(ctx, dv, "rtl");
    }
    return false;
}

fn selIsNodePreWhitespace(ctx: *JSContext, node: JSValue): bool {
    const el = if (getNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else getParentNode(ctx, node);
    defer JS_FreeValue(ctx, el);
    if (!jsIsObj(el) || getNodeType(ctx, el) != 1) return false;
    const cs = selGetComputedStyleObj(ctx, el);
    defer JS_FreeValue(ctx, cs);
    const ws = selGetStyleProp(ctx, cs, "white-space");
    defer JS_FreeValue(ctx, ws);
    return jsStrEqIgnoreCase(ctx, ws, "pre") || jsStrEqIgnoreCase(ctx, ws, "pre-wrap") || jsStrEqIgnoreCase(ctx, ws, "break-spaces");
}

fn selSameInlineRun(ctx: *JSContext, left_tn: JSValue, right_tn: JSValue, skip_non_editable: bool): bool {
    if (selHasAtomicBreakBetween(ctx, left_tn, right_tn, skip_non_editable)) return false;
    const lb = selNearestBlock(ctx, left_tn);
    const rb = selNearestBlock(ctx, right_tn);
    const same = jsSameObj(lb, rb);
    JS_FreeValue(ctx, lb);
    JS_FreeValue(ctx, rb);
    return same;
}

fn selDecodeUtf8At(bytes: []const u8, idx: usize): struct { cp: u32, byte_len: usize, u16_len: u32 } {
    if (idx >= bytes.len) return .{ cp: 0, byte_len: 0, u16_len: 0 };
    const b0 = bytes[idx];
    if (b0 < 0x80) return .{ cp: @as(u32, b0), byte_len: 1, u16_len: 1 };
    if ((b0 & 0xE0) == 0xC0 && idx + 1 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, bytes[idx + 1] & 0x3F);
        return .{ cp: cp, byte_len: 2, u16_len: 1 };
    }
    if ((b0 & 0xF0) == 0xE0 && idx + 2 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x0F)) << 12) | ((@as(u32, bytes[idx + 1] & 0x3F)) << 6) | @as(u32, bytes[idx + 2] & 0x3F);
        return .{ cp: cp, byte_len: 3, u16_len: 1 };
    }
    if ((b0 & 0xF8) == 0xF0 && idx + 3 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, bytes[idx + 1] & 0x3F)) << 12) | ((@as(u32, bytes[idx + 2] & 0x3F)) << 6) | @as(u32, bytes[idx + 3] & 0x3F);
        return .{ cp: cp, byte_len: 4, u16_len: 2 };
    }
    return .{ cp: @as(u32, b0), byte_len: 1, u16_len: 1 };
}

fn selWordCharClass(cp: u32): u8 {
    if (cp <= 0x20 && isAsciiSpace(@intCast(cp))) return 0;
    if (cp == 0x00A0) return 0;
    if ((cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0x1100 && cp <= 0x11FF) ||
        (cp >= 0x3130 && cp <= 0x318F) ||
        (cp >= 0xA960 && cp <= 0xA97F) ||
        (cp >= 0xD7B0 && cp <= 0xD7FF))
    {
        return 1;
    }
    return 2;
}

fn selU16OffsetToByteIdx(bytes: []const u8, target_u16: u32): usize {
    let bidx: usize = 0;
    let u16_pos: u32 = 0;
    while (bidx < bytes.len && u16_pos < target_u16) {
        const d = selDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        bidx += d.byte_len;
        u16_pos += d.u16_len;
    }
    return bidx;
}

fn selWordStepFwd(bytes: []const u8, start_u16: u32): u32 {
    let bidx = selU16OffsetToByteIdx(bytes, start_u16);
    let u16_pos = start_u16;
    while (bidx < bytes.len) {
        const d = selDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        if (selWordCharClass(d.cp) != 0) break;
        bidx += d.byte_len;
        u16_pos += d.u16_len;
    }
    if (bidx < bytes.len) {
        const first = selDecodeUtf8At(bytes, bidx);
        const cls = selWordCharClass(first.cp);
        while (bidx < bytes.len) {
            const d = selDecodeUtf8At(bytes, bidx);
            if (d.byte_len == 0) break;
            if (selWordCharClass(d.cp) != cls) break;
            bidx += d.byte_len;
            u16_pos += d.u16_len;
        }
    }
    return u16_pos;
}

fn selWordStepBwd(bytes: []const u8, start_u16: u32): u32 {
    let cur_u16: u32 = 0;
    let bidx: usize = 0;
    let starts: std.ArrayListUnmanaged(u32) = .empty;
    defer starts.deinit(std.heap.c_allocator);
    let classes: std.ArrayListUnmanaged(u8) = .empty;
    defer classes.deinit(std.heap.c_allocator);
    while (bidx < bytes.len && cur_u16 < start_u16) {
        const d = selDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        * = starts.append(std.heap.c_allocator, cur_u16) catch {};
        * = classes.append(std.heap.c_allocator, selWordCharClass(d.cp)) catch {};
        bidx += d.byte_len;
        cur_u16 += d.u16_len;
    }
    let idx = starts.items.len;
    while (idx > 0 && classes.items[idx - 1] == 0) {
        idx -= 1;
    }
    if (idx > 0) {
        const cls = classes.items[idx - 1];
        while (idx > 0 && classes.items[idx - 1] == cls) {
            idx -= 1;
        }
    }
    return if (idx < starts.items.len) starts.items[idx] else start_u16;
}

fn selTextEndsWithAsciiSpace(ctx: *JSContext, tn: JSValue): bool {
    const tv = getNodeTextString(ctx, tn);
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return false;
    return isAsciiSpace(unsafe { ptr.?[len - 1] });
}

fn selTextIsAsciiSpaceAtU16(ctx: *JSContext, tn: JSValue, u16_off: u32): bool {
    const tv = getNodeTextString(ctx, tn);
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const bytes = unsafe { ptr.?[0..len] };
    const bidx = selU16OffsetToByteIdx(bytes, u16_off);
    if (bidx >= len) return false;
    return isAsciiSpace(bytes[bidx]);
}

@c fn qjs_sel_modify(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };
    if (!selEnsureLive(ctx, this_val, data)) return jsUndefined();

    const alt_s = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) jsToStringVal(ctx, unsafe { argv[0] }) else jsNewString(ctx, "move");
    defer JS_FreeValue(ctx, alt_s);
    const dir_s = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) jsToStringVal(ctx, unsafe { argv[1] }) else jsNewString(ctx, "forward");
    defer JS_FreeValue(ctx, dir_s);
    const gran_s = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] }) && !jsIsNull(unsafe { argv[2] })) jsToStringVal(ctx, unsafe { argv[2] }) else jsNewString(ctx, "character");
    defer JS_FreeValue(ctx, gran_s);

    const is_extend = jsStrEqIgnoreCase(ctx, alt_s, "extend");
    const is_visual_dir = jsStrEqIgnoreCase(ctx, dir_s, "left") || jsStrEqIgnoreCase(ctx, dir_s, "right");
    const is_fwd_raw = jsStrEqIgnoreCase(ctx, dir_s, "forward") || jsStrEqIgnoreCase(ctx, dir_s, "right");

    let cur_node = getFocusNodeInternal(ctx, this_val, data);
    if (!jsIsObj(cur_node)) {
        JS_FreeValue(ctx, cur_node);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, cur_node);
    let cur_offset = getFocusOffsetInternal(ctx, this_val, data);

    const is_boundary_gran = jsStrEqIgnoreCase(ctx, gran_s, "paragraphboundary") || jsStrEqIgnoreCase(ctx, gran_s, "lineboundary");
    const is_fwd = if (is_boundary_gran && is_visual_dir && selIsNodeRtl(ctx, cur_node)) !is_fwd_raw else is_fwd_raw;

    const editing_host = selFindEditingHost(ctx, cur_node);
    defer JS_FreeValue(ctx, editing_host);
    const has_editing_host = jsIsObj(editing_host);

    const doc = resolveDoc(ctx, data.doc);
    defer JS_FreeValue(ctx, doc);
    let root = jsNull();
    if (has_editing_host) {
        root = JS_DupValue(ctx, editing_host);
    } else if (jsIsObj(doc)) {
        const body = jsGetProp(ctx, doc, "body");
        if (jsIsObj(body)) {
            root = body;
        } else {
            JS_FreeValue(ctx, body);
            const de = jsGetProp(ctx, doc, "documentElement");
            if (jsIsObj(de)) {
                root = de;
            } else {
                JS_FreeValue(ctx, de);
            }
        }
    }
    if (!jsIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = getNodeRoot(ctx, cur_node);
    }
    defer JS_FreeValue(ctx, root);

    let text_nodes: std.ArrayListUnmanaged(JSValue) = .empty;
    defer {
        for (tn of text_nodes.items) {
            JS_FreeValue(ctx, tn);
        }
        text_nodes.deinit(std.heap.c_allocator);
    }
    collectTextNodesWalk(ctx, root, &text_nodes, 0, has_editing_host);

    // Handle element-positioned caret directly before/after <br> on character move
    if (getNodeType(ctx, cur_node) == 1 && jsStrEqIgnoreCase(ctx, gran_s, "character")) {
        const kids = getChildNodesProp(ctx, cur_node);
        defer JS_FreeValue(ctx, kids);
        const klen = getArrayLen(ctx, kids);
        if (is_fwd && cur_offset < klen) {
            const kid = jsClearException(ctx, JS_GetPropertyUint32(ctx, kids, cur_offset));
            const is_br = selIsTagIgnoreCase(ctx, kid, "br");
            JS_FreeValue(ctx, kid);
            if (is_br) {
                let i: usize = 0;
                while (i < text_nodes.items.len) : (i += 1) {
                    const tn = text_nodes.items[i];
                    if (getNodeLength(ctx, tn) == 0) continue;
                    if (compareBoundaryPointsInternal(ctx, tn, 0, cur_node, cur_offset + 1) >= 0) {
                        const off_js = jsInt(0);
                        if (is_extend) return extendInternal(ctx, this_val, data, tn, off_js);
                        return collapseInternal(ctx, this_val, data, tn, off_js);
                    }
                }
            }
        } else if (!is_fwd && cur_offset > 0 && cur_offset <= klen) {
            const kid = jsClearException(ctx, JS_GetPropertyUint32(ctx, kids, cur_offset - 1));
            const is_br = selIsTagIgnoreCase(ctx, kid, "br");
            JS_FreeValue(ctx, kid);
            if (is_br) {
                let i: usize = text_nodes.items.len;
                while (i > 0) {
                    i -= 1;
                    const tn = text_nodes.items[i];
                    const tlen = getNodeLength(ctx, tn);
                    if (tlen == 0) continue;
                    if (compareBoundaryPointsInternal(ctx, tn, tlen, cur_node, cur_offset - 1) <= 0) {
                        const off_js = jsInt(@intCast(tlen));
                        if (is_extend) return extendInternal(ctx, this_val, data, tn, off_js);
                        return collapseInternal(ctx, this_val, data, tn, off_js);
                    }
                }
            }
        }
    }

    if (getNodeType(ctx, cur_node) != 3) {
        let found_tn = jsNull();
        let i: usize = 0;
        while (i < text_nodes.items.len) : (i += 1) {
            const tn = if (is_fwd) text_nodes.items[i] else text_nodes.items[text_nodes.items.len - 1 - i];
            const tlen = getNodeLength(ctx, tn);
            if (tlen == 0) continue;
            if (is_fwd) {
                if (compareBoundaryPointsInternal(ctx, tn, 0, cur_node, cur_offset) >= 0) {
                    found_tn = JS_DupValue(ctx, tn);
                    break;
                }
            } else {
                if (compareBoundaryPointsInternal(ctx, tn, tlen, cur_node, cur_offset) <= 0) {
                    found_tn = JS_DupValue(ctx, tn);
                    break;
                }
            }
        }
        if (!jsIsObj(found_tn)) {
            JS_FreeValue(ctx, found_tn);
            return jsUndefined();
        }
        JS_FreeValue(ctx, cur_node);
        cur_node = found_tn;
        cur_offset = if (is_fwd) 0 else getNodeLength(ctx, cur_node);
    }

    const txt_val = getNodeTextString(ctx, cur_node);
    defer JS_FreeValue(ctx, txt_val);
    let txt_len: usize = 0;
    const txt_cptr = JS_ToCStringLen2(ctx, &txt_len, txt_val, 0);
    defer if (txt_cptr != null) JS_FreeCString(ctx, txt_cptr);
    const txt_js_len: u32 = getJsStringLength(ctx, txt_val);

    let new_node = JS_DupValue(ctx, cur_node);
    defer JS_FreeValue(ctx, new_node);
    let new_offset: u32 = cur_offset;

    let cur_idx: usize = text_nodes.items.len;
    let ti: usize = 0;
    while (ti < text_nodes.items.len) : (ti += 1) {
        if (jsSameObj(text_nodes.items[ti], cur_node)) {
            cur_idx = ti;
            break;
        }
    }

    if (jsStrEqIgnoreCase(ctx, gran_s, "character")) {
        const is_pre_ws = selIsNodePreWhitespace(ctx, cur_node);
        if (!is_pre_ws && cur_idx < text_nodes.items.len) {
            if (is_fwd) {
                let ni = cur_idx;
                let off = cur_offset;
                let prev_is_space = false;
                if (off > 0) {
                    prev_is_space = selTextIsAsciiSpaceAtU16(ctx, text_nodes.items[ni], off - 1);
                } else if (ni > 0 && selSameInlineRun(ctx, text_nodes.items[ni - 1], text_nodes.items[ni], has_editing_host)) {
                    prev_is_space = selTextEndsWithAsciiSpace(ctx, text_nodes.items[ni - 1]);
                }
                let done_char = false;
                while (!done_char) {
                    const tn_len = getNodeLength(ctx, text_nodes.items[ni]);
                    while (off < tn_len) {
                        const ch_is_sp = selTextIsAsciiSpaceAtU16(ctx, text_nodes.items[ni], off);
                        if (ch_is_sp && prev_is_space) {
                            off += 1;
                            continue;
                        }
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, text_nodes.items[ni]);
                        new_offset = off + 1;
                        done_char = true;
                        break;
                    }
                    if (done_char) break;
                    let j = ni + 1;
                    let found_next = false;
                    while (j < text_nodes.items.len) : (j += 1) {
                        const next_tn = text_nodes.items[j];
                        if (getNodeLength(ctx, next_tn) > 0) {
                            if (selHasAtomicBreakBetween(ctx, text_nodes.items[ni], next_tn, has_editing_host)) {
                                JS_FreeValue(ctx, new_node);
                                new_node = JS_DupValue(ctx, next_tn);
                                new_offset = 0;
                                done_char = true;
                            } else {
                                if (!selSameInlineRun(ctx, text_nodes.items[ni], next_tn, has_editing_host)) {
                                    prev_is_space = false;
                                }
                                ni = j;
                                off = 0;
                            }
                            found_next = true;
                            break;
                        }
                    }
                    if (!found_next) break;
                }
            } else {
                let ni = cur_idx;
                let off = cur_offset;
                let done_char = false;
                while (!done_char) {
                    while (off > 0) {
                        off -= 1;
                        let is_collapsed_sp = false;
                        if (selTextIsAsciiSpaceAtU16(ctx, text_nodes.items[ni], off)) {
                            if (off > 0) {
                                is_collapsed_sp = selTextIsAsciiSpaceAtU16(ctx, text_nodes.items[ni], off - 1);
                            } else if (ni > 0 && selSameInlineRun(ctx, text_nodes.items[ni - 1], text_nodes.items[ni], has_editing_host)) {
                                is_collapsed_sp = selTextEndsWithAsciiSpace(ctx, text_nodes.items[ni - 1]);
                            }
                        }
                        if (is_collapsed_sp) continue;
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, text_nodes.items[ni]);
                        new_offset = off;
                        done_char = true;
                        break;
                    }
                    if (done_char) break;
                    let j = ni;
                    let found_prev = false;
                    while (j > 0) {
                        j -= 1;
                        const prev_tn = text_nodes.items[j];
                        const l = getNodeLength(ctx, prev_tn);
                        if (l > 0) {
                            if (selHasAtomicBreakBetween(ctx, prev_tn, text_nodes.items[ni], has_editing_host)) {
                                JS_FreeValue(ctx, new_node);
                                new_node = JS_DupValue(ctx, prev_tn);
                                new_offset = l;
                                done_char = true;
                            } else {
                                ni = j;
                                off = l;
                            }
                            found_prev = true;
                            break;
                        }
                    }
                    if (!found_prev) break;
                }
            }
        } else {
            if (is_fwd) {
                if (cur_offset < txt_js_len) {
                    new_offset = cur_offset + 1;
                } else if (cur_idx < text_nodes.items.len) {
                    let j = cur_idx + 1;
                    while (j < text_nodes.items.len) : (j += 1) {
                        const next_tn = text_nodes.items[j];
                        if (getNodeLength(ctx, next_tn) > 0) {
                            JS_FreeValue(ctx, new_node);
                            new_node = JS_DupValue(ctx, next_tn);
                            new_offset = if (selHasAtomicBreakBetween(ctx, cur_node, next_tn, has_editing_host)) 0 else 1;
                            break;
                        }
                    }
                }
            } else {
                if (cur_offset > 0) {
                    new_offset = cur_offset - 1;
                } else if (cur_idx < text_nodes.items.len && cur_idx > 0) {
                    let j = cur_idx;
                    while (j > 0) {
                        j -= 1;
                        const prev_tn = text_nodes.items[j];
                        const l = getNodeLength(ctx, prev_tn);
                        if (l > 0) {
                            JS_FreeValue(ctx, new_node);
                            new_node = JS_DupValue(ctx, prev_tn);
                            new_offset = if (selHasAtomicBreakBetween(ctx, prev_tn, cur_node, has_editing_host)) l else l - 1;
                            break;
                        }
                    }
                }
            }
        }
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "word")) {
        if (txt_cptr != null) {
            const bytes = unsafe { txt_cptr.?[0..txt_len] };
            if (is_fwd) {
                const next_u16 = selWordStepFwd(bytes, @min(cur_offset, txt_js_len));
                if (next_u16 == cur_offset && cur_offset >= txt_js_len && cur_idx < text_nodes.items.len) {
                    let j = cur_idx + 1;
                    while (j < text_nodes.items.len) : (j += 1) {
                        const nt_val = getNodeTextString(ctx, text_nodes.items[j]);
                        let nt_len: usize = 0;
                        const nt_ptr = JS_ToCStringLen2(ctx, &nt_len, nt_val, 0);
                        if (nt_len > 0 && nt_ptr != null) {
                            const nb = unsafe { nt_ptr.?[0..nt_len] };
                            const k = selWordStepFwd(nb, 0);
                            JS_FreeValue(ctx, new_node);
                            new_node = JS_DupValue(ctx, text_nodes.items[j]);
                            new_offset = k;
                            JS_FreeCString(ctx, nt_ptr);
                            JS_FreeValue(ctx, nt_val);
                            break;
                        }
                        if (nt_ptr != null) JS_FreeCString(ctx, nt_ptr);
                        JS_FreeValue(ctx, nt_val);
                    }
                } else {
                    new_offset = next_u16;
                }
            } else {
                new_offset = selWordStepBwd(bytes, @min(cur_offset, txt_js_len));
            }
        }
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "line")) {
        const cur_block = selNearestBlock(ctx, cur_node);
        defer JS_FreeValue(ctx, cur_block);
        let moved = false;
        if (cur_idx < text_nodes.items.len && jsIsObj(cur_block)) {
            if (is_fwd) {
                let j = cur_idx + 1;
                while (j < text_nodes.items.len) : (j += 1) {
                    const tn = text_nodes.items[j];
                    if (selIsWhitespaceOnlyText(ctx, tn)) continue;
                    const blk = selNearestBlock(ctx, tn);
                    const same = jsSameObj(blk, cur_block);
                    JS_FreeValue(ctx, blk);
                    const has_br = selHasBrBetween(ctx, text_nodes.items[j - 1], tn);
                    if (!same || has_br) {
                        const tl = getNodeLength(ctx, tn);
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = @min(cur_offset, tl);
                        moved = true;
                        break;
                    }
                }
            } else {
                let j = cur_idx;
                while (j > 0) {
                    j -= 1;
                    const tn = text_nodes.items[j];
                    if (selIsWhitespaceOnlyText(ctx, tn)) continue;
                    const blk = selNearestBlock(ctx, tn);
                    const same = jsSameObj(blk, cur_block);
                    JS_FreeValue(ctx, blk);
                    const has_br = selHasBrBetween(ctx, tn, text_nodes.items[j + 1]);
                    if (!same || has_br) {
                        const tl = getNodeLength(ctx, tn);
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = @min(cur_offset, tl);
                        moved = true;
                        break;
                    }
                }
            }
        }
        if (!moved) {
            new_offset = if (is_fwd) txt_js_len else 0;
        }
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "paragraph")) {
        const cur_block = selNearestBlock(ctx, cur_node);
        defer JS_FreeValue(ctx, cur_block);
        let moved = false;
        if (cur_idx < text_nodes.items.len && jsIsObj(cur_block)) {
            if (is_fwd) {
                let j = cur_idx + 1;
                while (j < text_nodes.items.len) : (j += 1) {
                    const tn = text_nodes.items[j];
                    if (selIsWhitespaceOnlyText(ctx, tn)) continue;
                    if (selHasBrBetween(ctx, text_nodes.items[j - 1], tn) && selIsNodeInside(ctx, tn, cur_block)) {
                        const tl = getNodeLength(ctx, tn);
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = @min(cur_offset, tl);
                        moved = true;
                        break;
                    }
                    if (selIsNodeInside(ctx, tn, cur_block)) continue;
                    JS_FreeValue(ctx, new_node);
                    new_node = JS_DupValue(ctx, tn);
                    new_offset = 0;
                    moved = true;
                    break;
                }
            } else {
                let j = cur_idx;
                while (j > 0) {
                    j -= 1;
                    const tn = text_nodes.items[j];
                    if (selIsWhitespaceOnlyText(ctx, tn)) continue;
                    if (selHasBrBetween(ctx, tn, text_nodes.items[j + 1]) && selIsNodeInside(ctx, tn, cur_block)) {
                        const tl = getNodeLength(ctx, tn);
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = @min(cur_offset, tl);
                        moved = true;
                        break;
                    }
                    if (selIsNodeInside(ctx, tn, cur_block)) continue;
                    JS_FreeValue(ctx, new_node);
                    new_node = JS_DupValue(ctx, tn);
                    new_offset = getNodeLength(ctx, tn);
                    moved = true;
                    break;
                }
            }
        }
        if (!moved) {
            new_offset = if (is_fwd) txt_js_len else 0;
        }
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "paragraphboundary") || jsStrEqIgnoreCase(ctx, gran_s, "lineboundary")) {
        const is_line_boundary = jsStrEqIgnoreCase(ctx, gran_s, "lineboundary");
        let cur_block = selNearestBlock(ctx, cur_node);
        if (has_editing_host && (!jsIsObj(cur_block) || !selIsNodeInside(ctx, cur_block, editing_host))) {
            JS_FreeValue(ctx, cur_block);
            cur_block = JS_DupValue(ctx, editing_host);
        }
        defer JS_FreeValue(ctx, cur_block);
        let moved = false;
        if (is_line_boundary && cur_idx < text_nodes.items.len && jsIsObj(cur_block)) {
            if (is_fwd) {
                let j = cur_idx;
                while (j + 1 < text_nodes.items.len) : (j += 1) {
                    const next_tn = text_nodes.items[j + 1];
                    if (!selIsNodeInside(ctx, next_tn, cur_block)) break;
                    if (selHasBrBetween(ctx, text_nodes.items[j], next_tn)) break;
                }
                const end_tn = text_nodes.items[j];
                JS_FreeValue(ctx, new_node);
                new_node = JS_DupValue(ctx, end_tn);
                new_offset = getNodeLength(ctx, end_tn);
                moved = true;
            } else {
                let j = cur_idx;
                while (j > 0) {
                    const prev_tn = text_nodes.items[j - 1];
                    if (!selIsNodeInside(ctx, prev_tn, cur_block)) break;
                    if (selHasBrBetween(ctx, prev_tn, text_nodes.items[j])) break;
                    j -= 1;
                }
                const start_tn = text_nodes.items[j];
                JS_FreeValue(ctx, new_node);
                new_node = JS_DupValue(ctx, start_tn);
                new_offset = 0;
                moved = true;
            }
        } else if (jsIsObj(cur_block)) {
            if (is_fwd) {
                let j = text_nodes.items.len;
                while (j > 0) {
                    j -= 1;
                    const tn = text_nodes.items[j];
                    if (getNodeLength(ctx, tn) == 0) continue;
                    if (selIsNodeInside(ctx, tn, cur_block)) {
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = getNodeLength(ctx, tn);
                        moved = true;
                        break;
                    }
                }
            } else {
                let j: usize = 0;
                while (j < text_nodes.items.len) : (j += 1) {
                    const tn = text_nodes.items[j];
                    if (getNodeLength(ctx, tn) == 0) continue;
                    if (selIsNodeInside(ctx, tn, cur_block)) {
                        JS_FreeValue(ctx, new_node);
                        new_node = JS_DupValue(ctx, tn);
                        new_offset = 0;
                        moved = true;
                        break;
                    }
                }
            }
        }
        if (!moved) {
            new_offset = if (is_fwd) txt_js_len else 0;
        }
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "sentence")) {
        new_offset = if (is_fwd) txt_js_len else 0;
    } else if (jsStrEqIgnoreCase(ctx, gran_s, "documentboundary")) {
        if (text_nodes.items.len > 0) {
            const target_tn = if (is_fwd) text_nodes.items[text_nodes.items.len - 1] else text_nodes.items[0];
            JS_FreeValue(ctx, new_node);
            new_node = JS_DupValue(ctx, target_tn);
            new_offset = if (is_fwd) getNodeLength(ctx, target_tn) else 0;
        }
    }

    const off_js = jsInt(@intCast(new_offset));
    if (is_extend) {
        return extendInternal(ctx, this_val, data, new_node, off_js);
    }
    return collapseInternal(ctx, this_val, data, new_node, off_js);
}

// ---- toString() ----

fn isElementInert(ctx: *JSContext, el: JSValue): bool {
    if (getNodeType(ctx, el) != 1) return false;
    const ns = jsGetProp(ctx, el, "namespaceURI");
    const ns_ok = jsIsNull(ns) || jsIsUndefined(ns) || jsStrEq(ctx, ns, "http://www.w3.org/1999/xhtml");
    JS_FreeValue(ctx, ns);
    if (!ns_ok) return false;
    const has_fn = jsGetProp(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const attr_name = jsNewString(ctx, "inert");
    defer JS_FreeValue(ctx, attr_name);
    let args: [1]JSValue = [attr_name];
    const res = jsClearException(ctx, JS_Call(ctx, has_fn, el, 1, unsafe { @ptrCast(&args[0]) }));
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn isHtmlInert(ctx: *JSContext, node: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 4096) : (guard += 1) {
        if (isElementInert(ctx, cur)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const p = jsGetProp(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

struct SelElemStyleFlags {
    skip_subtree: bool,
    user_select_none: bool,
    block_newlines: u8,
    is_pre: bool,
}

fn selGetComputedStyleObj(ctx: *JSContext, el: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = jsGetProp(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsUndefined();
    let args: [1]JSValue = [el];
    return jsClearException(ctx, JS_Call(ctx, gcs, global, 1, unsafe { @ptrCast(&args[0]) }));
}

fn selGetStyleProp(ctx: *JSContext, cs: JSValue, prop: [*:0]const u8): JSValue {
    if (!jsIsObj(cs)) return jsUndefined();
    const gpv = jsGetProp(ctx, cs, "getPropertyValue");
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return jsUndefined();
    const k = jsNewString(ctx, std.mem.span(prop));
    defer JS_FreeValue(ctx, k);
    let args: [1]JSValue = [k];
    return jsClearException(ctx, JS_Call(ctx, gpv, cs, 1, unsafe { @ptrCast(&args[0]) }));
}

fn selGetElementStyleFlags(ctx: *JSContext, el: JSValue, parent_us_none: bool, parent_pre: bool): SelElemStyleFlags {
    let res = SelElemStyleFlags{
        skip_subtree: false,
        user_select_none: parent_us_none,
        block_newlines: 0,
        is_pre: parent_pre,
    };
    const cs = selGetComputedStyleObj(ctx, el);
    defer JS_FreeValue(ctx, cs);
    if (jsIsObj(cs)) {
        const disp = selGetStyleProp(ctx, cs, "display");
        defer JS_FreeValue(ctx, disp);
        if (jsStrEqIgnoreCase(ctx, disp, "none")) {
            res.skip_subtree = true;
            return res;
        }
        const cv = selGetStyleProp(ctx, cs, "content-visibility");
        defer JS_FreeValue(ctx, cv);
        if (jsStrEqIgnoreCase(ctx, cv, "hidden")) {
            res.skip_subtree = true;
            return res;
        }
        const us = selGetStyleProp(ctx, cs, "user-select");
        defer JS_FreeValue(ctx, us);
        if (jsStrEqIgnoreCase(ctx, us, "none")) {
            res.user_select_none = true;
        } else if (jsStrEqIgnoreCase(ctx, us, "text") || jsStrEqIgnoreCase(ctx, us, "all") || jsStrEqIgnoreCase(ctx, us, "contain")) {
            res.user_select_none = false;
        }
        const ws = selGetStyleProp(ctx, cs, "white-space");
        defer JS_FreeValue(ctx, ws);
        if (jsStrEqIgnoreCase(ctx, ws, "pre") || jsStrEqIgnoreCase(ctx, ws, "pre-wrap") || jsStrEqIgnoreCase(ctx, ws, "break-spaces")) {
            res.is_pre = true;
        } else if (jsStrEqIgnoreCase(ctx, ws, "normal") || jsStrEqIgnoreCase(ctx, ws, "nowrap")) {
            res.is_pre = false;
        } else if (selIsTagIgnoreCase(ctx, el, "pre")) {
            res.is_pre = true;
        }
        if (selIsTagIgnoreCase(ctx, el, "p") || selIsTagIgnoreCase(ctx, el, "pre")) {
            res.block_newlines = 2;
        } else if (jsStrEqIgnoreCase(ctx, disp, "block") || jsStrEqIgnoreCase(ctx, disp, "flex") ||
            jsStrEqIgnoreCase(ctx, disp, "grid") || jsStrEqIgnoreCase(ctx, disp, "list-item") ||
            jsStrEqIgnoreCase(ctx, disp, "table-row") || jsStrEqIgnoreCase(ctx, disp, "flow-root"))
        {
            res.block_newlines = 1;
        }
    } else if (selIsTagIgnoreCase(ctx, el, "script") || selIsTagIgnoreCase(ctx, el, "style")) {
        res.skip_subtree = true;
    } else if (selIsTagIgnoreCase(ctx, el, "p") || selIsTagIgnoreCase(ctx, el, "pre")) {
        res.block_newlines = 2;
        if (selIsTagIgnoreCase(ctx, el, "pre")) res.is_pre = true;
    } else if (selIsBlockElement(ctx, el)) {
        res.block_newlines = 1;
    }
    return res;
}

fn selStrIsAllAsciiSpace(ctx: *JSContext, s: JSValue): bool {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, s, 0);
    if (ptr == null) return true;
    defer JS_FreeCString(ctx, ptr);
    const bytes = unsafe { ptr.?[0..len] };
    let i: usize = 0;
    while (i < len) : (i += 1) {
        if (!isAsciiSpace(bytes[i])) return false;
    }
    return true;
}

fn selTrimTrailingSpaces(buf: *std.ArrayListUnmanaged(u8)) {
    while (buf.items.len > 0 && buf.items[buf.items.len - 1] == ' ') {
        * = buf.pop();
    }
}

fn selAppendCollapsedWs(ctx: *JSContext, buf: *std.ArrayListUnmanaged(u8), s_val: JSValue, trim_leading: bool): bool {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, s_val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const bytes = unsafe { ptr.?[0..len] };
    let emitted = false;
    let pending_sp = false;
    let i: usize = 0;
    while (i < len) : (i += 1) {
        const ch = bytes[i];
        if (isAsciiSpace(ch)) {
            if (!trim_leading || emitted) {
                pending_sp = true;
            }
        } else {
            if (pending_sp) {
                * = buf.append(std.heap.c_allocator, ' ') catch {};
                pending_sp = false;
                emitted = true;
            }
            * = buf.append(std.heap.c_allocator, ch) catch {};
            emitted = true;
        }
    }
    if (pending_sp) {
        * = buf.append(std.heap.c_allocator, ' ') catch {};
        emitted = true;
    }
    return emitted;
}

fn selFlushPendingNl(buf: *std.ArrayListUnmanaged(u8), pending_nl: *u8) {
    if (pending_nl.* > 0) {
        let k: u8 = 0;
        while (k < pending_nl.*) : (k += 1) {
            * = buf.append(std.heap.c_allocator, '\n') catch {};
        }
        pending_nl.* = 0;
    }
}

fn walkNonInert(
    ctx: *JSContext,
    n: JSValue,
    sc: JSValue,
    so: u32,
    ec: JSValue,
    eo: u32,
    buf: *std.ArrayListUnmanaged(u8),
    has_emitted: *bool,
    pending_nl: *u8,
    at_block_start: *bool,
    in_selected_block: bool,
    us_none: bool,
    in_pre: bool,
    depth: usize,
) {
    if (!jsIsObj(n) || depth > 512) return;
    const nt = getNodeType(ctx, n);
    let next_us_none = us_none;
    let next_pre = in_pre;
    let next_in_sel_blk = in_selected_block;
    let blk_nl: u8 = 0;
    if (nt == 1) {
        if (isElementInert(ctx, n)) return;
        const flags = selGetElementStyleFlags(ctx, n, us_none, in_pre);
        if (flags.skip_subtree) return;
        next_us_none = flags.user_select_none;
        next_pre = flags.is_pre;
        blk_nl = flags.block_newlines;
        if (blk_nl > 0) {
            const in_range = depth > 0 &&
                compareBoundaryPointsInternal(ctx, n, 0, sc, so) >= 0 &&
                compareBoundaryPointsInternal(ctx, n, 0, ec, eo) < 0;
            if (has_emitted.*) {
                if (blk_nl > pending_nl.*) {
                    pending_nl.* = blk_nl;
                }
            } else if (in_selected_block && in_range && pending_nl.* == 0) {
                pending_nl.* = 1;
            }
            if (in_range) {
                next_in_sel_blk = true;
            }
            at_block_start.* = true;
        }
        if (selIsTagIgnoreCase(ctx, n, "br")) {
            if (!next_us_none &&
                compareBoundaryPointsInternal(ctx, n, 0, sc, so) >= 0 &&
                compareBoundaryPointsInternal(ctx, n, 0, ec, eo) < 0)
            {
                selFlushPendingNl(buf, pending_nl);
                * = buf.append(std.heap.c_allocator, '\n') catch {};
                has_emitted.* = true;
                at_block_start.* = true;
            }
            return;
        }
    }
    if (nt == 3) {
        if (us_none || isHtmlInert(ctx, n)) return;
        const txt = getNodeTextString(ctx, n);
        defer JS_FreeValue(ctx, txt);
        const same_s = jsSameObj(n, sc);
        const same_e = jsSameObj(n, ec);
        let seg = jsUndefined();
        if (same_s && same_e) {
            seg = jsStringSlice(ctx, txt, so, eo);
        } else if (same_s) {
            seg = jsStringSlice(ctx, txt, so, null);
        } else if (same_e) {
            seg = jsStringSlice(ctx, txt, 0, eo);
        } else {
            const tlen = getJsStringLength(ctx, txt);
            if (compareBoundaryPointsInternal(ctx, n, tlen, sc, so) > 0 &&
                compareBoundaryPointsInternal(ctx, n, 0, ec, eo) < 0)
            {
                seg = JS_DupValue(ctx, txt);
            }
        }
        if (seg.tag == JS_TAG_STRING) {
            defer JS_FreeValue(ctx, seg);
            if (getJsStringLength(ctx, seg) > 0) {
                if (!in_pre && (pending_nl.* > 0 || at_block_start.*) && selStrIsAllAsciiSpace(ctx, seg)) {
                    return;
                }
                selFlushPendingNl(buf, pending_nl);
                if (in_pre) {
                    appendJsString(ctx, buf, seg);
                    has_emitted.* = true;
                    at_block_start.* = false;
                } else {
                    const trim_lead = at_block_start.* && !(same_s && so > 0);
                    if (selAppendCollapsedWs(ctx, buf, seg, trim_lead)) {
                        has_emitted.* = true;
                        at_block_start.* = false;
                    }
                }
            }
        } else {
            JS_FreeValue(ctx, seg);
        }
        return;
    }

    const kids = getChildNodesProp(ctx, n);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const kid = jsClearException(ctx, JS_GetPropertyUint32(ctx, kids, i));
        walkNonInert(ctx, kid, sc, so, ec, eo, buf, has_emitted, pending_nl, at_block_start, next_in_sel_blk, next_us_none, next_pre, depth + 1);
        JS_FreeValue(ctx, kid);
    }
    if (nt == 1 && blk_nl > 0) {
        if (!next_pre && has_emitted.*) {
            selTrimTrailingSpaces(buf);
        }
        if (has_emitted.* && blk_nl > pending_nl.*) {
            pending_nl.* = blk_nl;
        }
        at_block_start.* = true;
    }
}

@c fn qjs_sel_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };

    if (selEnsureLive(ctx, this_val, data)) {
        const col_v = jsGetProp(ctx, data.range, "collapsed");
        const is_col = jsToBool(ctx, col_v);
        JS_FreeValue(ctx, col_v);
        if (!is_col) {
            const root = jsGetProp(ctx, data.range, "commonAncestorContainer");
            defer JS_FreeValue(ctx, root);
            if (jsIsObj(root)) {
                const sc = jsGetProp(ctx, data.range, "startContainer");
                defer JS_FreeValue(ctx, sc);
                const ec = jsGetProp(ctx, data.range, "endContainer");
                defer JS_FreeValue(ctx, ec);
                const so_v = jsGetProp(ctx, data.range, "startOffset");
                const so = jsToUint32(ctx, so_v);
                JS_FreeValue(ctx, so_v);
                const eo_v = jsGetProp(ctx, data.range, "endOffset");
                const eo = jsToUint32(ctx, eo_v);
                JS_FreeValue(ctx, eo_v);

                // Inherit user-select & white-space from ancestors above root
                let init_us_none = false;
                let init_pre = false;
                if (getNodeType(ctx, root) == 3) {
                    const p = getParentNode(ctx, root);
                    defer JS_FreeValue(ctx, p);
                    if (jsIsObj(p) && getNodeType(ctx, p) == 1) {
                        const pf = selGetElementStyleFlags(ctx, p, false, false);
                        if (pf.skip_subtree) return jsNewString(ctx, "");
                        init_us_none = pf.user_select_none;
                        init_pre = pf.is_pre;
                    }
                } else if (getNodeType(ctx, root) == 1) {
                    const p = getParentNode(ctx, root);
                    defer JS_FreeValue(ctx, p);
                    if (jsIsObj(p) && getNodeType(ctx, p) == 1) {
                        const pf = selGetElementStyleFlags(ctx, p, false, false);
                        init_us_none = pf.user_select_none;
                        init_pre = pf.is_pre;
                    }
                }

                let buf: std.ArrayListUnmanaged(u8) = .empty;
                defer buf.deinit(std.heap.c_allocator);
                let has_emitted = false;
                let pending_nl: u8 = 0;
                let at_block_start = getNodeType(ctx, sc) == 1;
                walkNonInert(ctx, root, sc, so, ec, eo, &buf, &has_emitted, &pending_nl, &at_block_start, false, init_us_none, init_pre, 0);
                if (buf.items.len == 0) return jsNewString(ctx, "");
                let start_idx: usize = 0;
                let end_idx: usize = buf.items.len;
                if (!init_pre && getNodeType(ctx, sc) == 1) {
                    while (start_idx < end_idx && (buf.items[start_idx] == ' ' || buf.items[start_idx] == '\t')) : (start_idx += 1) {}
                }
                if (!init_pre && getNodeType(ctx, ec) == 1) {
                    while (end_idx > start_idx && isAsciiSpace(buf.items[end_idx - 1])) : (end_idx -= 1) {}
                }
                if (end_idx <= start_idx) return jsNewString(ctx, "");
                return unsafe { JS_NewStringLen(ctx, buf.items.ptr + start_idx, end_idx - start_idx) };
            }
            const ts_fn = jsGetProp(ctx, data.range, "toString");
            defer JS_FreeValue(ctx, ts_fn);
            if (JS_IsFunction(ctx, ts_fn)) {
                let args: [1]JSValue = [jsUndefined()];
                return jsClearException(ctx, JS_Call(ctx, ts_fn, data.range, 0, unsafe { @ptrCast(&args[0]) }));
            }
            return jsNewString(ctx, "");
        }
    }

    const doc = resolveDoc(ctx, data.doc);
    defer JS_FreeValue(ctx, doc);
    if (jsIsObj(doc)) {
        const ae = jsGetProp(ctx, doc, "activeElement");
        defer JS_FreeValue(ctx, ae);
        let ctrl_el = jsNull();
        defer JS_FreeValue(ctx, ctrl_el);
        let ae_is_text_ctrl = false;
        if (jsIsObj(ae) && getNodeType(ctx, ae) == 1) {
            let tag_v = jsGetProp(ctx, ae, "tagName");
            if (tag_v.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, tag_v);
                tag_v = jsGetProp(ctx, ae, "localName");
            }
            ae_is_text_ctrl = jsStrEqIgnoreCase(ctx, tag_v, "input") || jsStrEqIgnoreCase(ctx, tag_v, "textarea");
            JS_FreeValue(ctx, tag_v);
            if (ae_is_text_ctrl) {
                ctrl_el = JS_DupValue(ctx, ae);
            }
        }
        if (!ae_is_text_ctrl) {
            const last_ctrl = jsGetProp(ctx, doc, "_capsurfLastSelControl");
            if (jsIsObj(last_ctrl) && isNodeInDocument(ctx, last_ctrl, doc)) {
                ctrl_el = last_ctrl;
            } else {
                JS_FreeValue(ctx, last_ctrl);
            }
        }
        if (jsIsObj(ctrl_el)) {
            const sv = jsGetProp(ctx, ctrl_el, "_selectionStart");
            const s = jsToUint32(ctx, sv);
            JS_FreeValue(ctx, sv);
            const ev = jsGetProp(ctx, ctrl_el, "_selectionEnd");
            const e = jsToUint32(ctx, ev);
            JS_FreeValue(ctx, ev);
            if (e > s) {
                const global = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, global);
                const gvr = jsGetProp(ctx, global, "getValueRaw");
                let raw_val = jsUndefined();
                if (JS_IsFunction(ctx, gvr)) {
                    let args: [1]JSValue = [ctrl_el];
                    raw_val = jsClearException(ctx, JS_Call(ctx, gvr, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) }));
                } else {
                    raw_val = jsGetProp(ctx, ctrl_el, "_value");
                    if (jsIsUndefined(raw_val)) {
                        JS_FreeValue(ctx, raw_val);
                        raw_val = jsGetProp(ctx, ctrl_el, "value");
                    }
                }
                JS_FreeValue(ctx, gvr);
                defer JS_FreeValue(ctx, raw_val);
                const s_val = if (jsIsNull(raw_val) || jsIsUndefined(raw_val)) jsNewString(ctx, "") else jsToStringVal(ctx, raw_val);
                defer JS_FreeValue(ctx, s_val);
                return jsStringSlice(ctx, s_val, s, e);
            }
        }
    }

    return jsNewString(ctx, "");
}

fn isShadowRootAllowed(ctx: *JSContext, root: JSValue, list: []const JSValue): bool {
    for (item of list) {
        if (jsSameObj(root, item) || isShadowIncludingInclusiveAncestor(ctx, root, item)) return true;
    }
    return false;
}

@c fn qjs_sel_get_composed_ranges(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_selection_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SelectionData, @ptrCast(ptr.?)) };

    let allowed_roots: std.ArrayListUnmanaged(JSValue) = .empty;
    defer {
        for (sr of allowed_roots.items) JS_FreeValue(ctx, sr);
        allowed_roots.deinit(std.heap.c_allocator);
    }

    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        const opts = unsafe { argv[0] };
        if (!jsIsObj(opts)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'getComposedRanges' on 'Selection': parameter 1 ('options') is not an object.");
        }
        const sr_list = unsafe { JS_GetPropertyStr(ctx, opts, "shadowRoots") };
        if (jsIsException(sr_list)) return sr_list;
        defer JS_FreeValue(ctx, sr_list);
        if (!jsIsUndefined(sr_list)) {
            if (!jsIsObj(sr_list)) {
                return webidlThrowTypeError(ctx, "Failed to execute 'getComposedRanges' on 'Selection': Failed to read the 'shadowRoots' property from 'GetComposedRangesOptions': Value is not iterable.");
            }
            const len = getArrayLen(ctx, sr_list);
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const item = unsafe { JS_GetPropertyUint32(ctx, sr_list, i) };
                if (jsIsException(item)) return item;
                if (!isShadowRootObj(ctx, item)) {
                    JS_FreeValue(ctx, item);
                    return webidlThrowTypeError(ctx, "Failed to execute 'getComposedRanges' on 'Selection': Failed to convert value to 'ShadowRoot'.");
                }
                * = allowed_roots.append(std.heap.c_allocator, item) catch {
                    JS_FreeValue(ctx, item);
                };
            }
        }
    }

    if (!selEnsureComposedLive(ctx, data)) {
        return JS_NewArray(ctx);
    }

    let s_node = JS_DupValue(ctx, data.composed_start_node);
    let s_off = data.composed_start_offset;
    let guard_s: usize = 0;
    while (guard_s < 256) : (guard_s += 1) {
        const root = getNodeRoot(ctx, s_node);
        if (!isShadowRootObj(ctx, root) || isShadowRootAllowed(ctx, root, allowed_roots.items)) {
            JS_FreeValue(ctx, root);
            break;
        }
        const host = jsGetProp(ctx, root, "host");
        JS_FreeValue(ctx, root);
        if (!jsIsObj(host)) {
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, s_node);
            return JS_NewArray(ctx);
        }
        const parent = getParentNode(ctx, host);
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, s_node);
            return JS_NewArray(ctx);
        }
        s_off = childIndexBySibling(ctx, parent, host);
        JS_FreeValue(ctx, host);
        JS_FreeValue(ctx, s_node);
        s_node = parent;
    }

    let e_node = JS_DupValue(ctx, data.composed_end_node);
    let e_off = data.composed_end_offset;
    let guard_e: usize = 0;
    while (guard_e < 256) : (guard_e += 1) {
        const root = getNodeRoot(ctx, e_node);
        if (!isShadowRootObj(ctx, root) || isShadowRootAllowed(ctx, root, allowed_roots.items)) {
            JS_FreeValue(ctx, root);
            break;
        }
        const host = jsGetProp(ctx, root, "host");
        JS_FreeValue(ctx, root);
        if (!jsIsObj(host)) {
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, s_node);
            JS_FreeValue(ctx, e_node);
            return JS_NewArray(ctx);
        }
        const parent = getParentNode(ctx, host);
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, s_node);
            JS_FreeValue(ctx, e_node);
            return JS_NewArray(ctx);
        }
        e_off = childIndexBySibling(ctx, parent, host) + 1;
        JS_FreeValue(ctx, host);
        JS_FreeValue(ctx, e_node);
        e_node = parent;
    }

    const global = JS_GetGlobalObject(ctx);
    const sr_ctor = jsGetProp(ctx, global, "StaticRange");
    JS_FreeValue(ctx, global);
    if (!JS_IsFunction(ctx, sr_ctor)) {
        JS_FreeValue(ctx, sr_ctor);
        JS_FreeValue(ctx, s_node);
        JS_FreeValue(ctx, e_node);
        return JS_NewArray(ctx);
    }

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "startContainer", s_node) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "startOffset", jsInt(@intCast(s_off))) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "endContainer", e_node) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "endOffset", jsInt(@intCast(e_off))) };

    let cargs: [1]JSValue = [init_obj];
    const static_range = unsafe { JS_CallConstructor(ctx, sr_ctor, 1, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, init_obj);
    JS_FreeValue(ctx, sr_ctor);
    if (jsIsException(static_range)) return static_range;

    const arr = JS_NewArray(ctx);
    * = unsafe { JS_SetPropertyUint32(ctx, arr, 0, static_range) };
    return arr;
}

// ---- Global Hooks ----

@c fn qjs_sel_on_range_mutated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_sel_suppress_depth > 0 || argc < 2) return jsUndefined();
    const sel_obj = unsafe { argv[0] };
    const range_obj = unsafe { argv[1] };
    const ptr = JS_GetOpaque(sel_obj, g_selection_class_id);
    if (p := ptr) {
        const data = unsafe { @as(*SelectionData, @ptrCast(p)) };
        if (jsSameObj(range_obj, data.range)) {
            if (argc >= 6) {
                const p_sc = unsafe { argv[2] };
                const p_so = jsToUint32(ctx, unsafe { argv[3] });
                const p_ec = unsafe { argv[4] };
                const p_eo = jsToUint32(ctx, unsafe { argv[5] });
                if (!isNodeInDocument(ctx, p_sc, data.doc) || !isNodeInDocument(ctx, p_ec, data.doc)) {
                    detachRangeSelection(ctx, sel_obj, data.range);
                    JS_FreeValue(ctx, data.range);
                    data.range = jsNull();
                    clearComposedRange(ctx, data);
                    data.direction = DIR_NONE;
                } else {
                    const cmp = compareShadowIncludingBoundaryPoints(ctx, p_sc, p_so, p_ec, p_eo);
                    if (cmp > 0) {
                        const is_set_start = argc >= 7 && jsToBool(ctx, unsafe { argv[6] });
                        if (is_set_start) {
                            setComposedRange(ctx, data, p_sc, p_so, p_sc, p_so);
                        } else {
                            setComposedRange(ctx, data, p_ec, p_eo, p_ec, p_eo);
                        }
                    } else {
                        setComposedRange(ctx, data, p_sc, p_so, p_ec, p_eo);
                    }
                }
            } else {
                if (selEnsureLive(ctx, sel_obj, data)) {
                    const sc = jsGetProp(ctx, data.range, "startContainer");
                    const so_v = jsGetProp(ctx, data.range, "startOffset");
                    const ec = jsGetProp(ctx, data.range, "endContainer");
                    const eo_v = jsGetProp(ctx, data.range, "endOffset");
                    setComposedRange(ctx, data, sc, jsToUint32(ctx, so_v), ec, jsToUint32(ctx, eo_v));
                    JS_FreeValue(ctx, sc);
                    JS_FreeValue(ctx, so_v);
                    JS_FreeValue(ctx, ec);
                    JS_FreeValue(ctx, eo_v);
                }
            }
            selScheduleChange(ctx, data);
        }
    }
    return jsUndefined();
}

@c fn qjs_sel_on_node_removed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const parent = unsafe { argv[0] };
    const removed = unsafe { argv[1] };
    const removed_idx = jsToUint32(ctx, unsafe { argv[2] });

    for (data of g_live_selections.items) {
        if (data.ctx_ptr != unsafe { @intFromPtr(ctx) }) continue;
        if (jsIsObj(data.range)) {
            const r_sc = jsGetProp(ctx, data.range, "startContainer");
            const r_ec = jsGetProp(ctx, data.range, "endContainer");
            const sc_in_removed_shadow = jsIsObj(r_sc) &&
                isShadowIncludingInclusiveAncestor(ctx, removed, r_sc) &&
                !isInclusiveAncestorNode(ctx, removed, r_sc);
            const ec_in_removed_shadow = jsIsObj(r_ec) &&
                isShadowIncludingInclusiveAncestor(ctx, removed, r_ec) &&
                !isInclusiveAncestorNode(ctx, removed, r_ec);
            JS_FreeValue(ctx, r_sc);
            JS_FreeValue(ctx, r_ec);
            if (sc_in_removed_shadow || ec_in_removed_shadow) {
                * = unsafe { JS_SetPropertyStr(ctx, data.range, "_selection", jsNull()) };
                JS_FreeValue(ctx, data.range);
                data.range = jsNull();
                data.direction = DIR_NONE;
            }
        }
        if (!data.has_composed) continue;
        let changed = false;
        if (jsIsObj(data.composed_start_node) && isShadowIncludingInclusiveAncestor(ctx, removed, data.composed_start_node)) {
            JS_FreeValue(ctx, data.composed_start_node);
            data.composed_start_node = JS_DupValue(ctx, parent);
            data.composed_start_offset = removed_idx;
            changed = true;
        } else if (jsSameObj(data.composed_start_node, parent) && data.composed_start_offset > removed_idx) {
            data.composed_start_offset -= 1;
            changed = true;
        }
        if (jsIsObj(data.composed_end_node) && isShadowIncludingInclusiveAncestor(ctx, removed, data.composed_end_node)) {
            JS_FreeValue(ctx, data.composed_end_node);
            data.composed_end_node = JS_DupValue(ctx, parent);
            data.composed_end_offset = removed_idx;
            changed = true;
        } else if (jsSameObj(data.composed_end_node, parent) && data.composed_end_offset > removed_idx) {
            data.composed_end_offset -= 1;
            changed = true;
        }
        if (changed && jsIsObj(data.composed_start_node) && jsIsObj(data.composed_end_node)) {
            if (compareShadowIncludingBoundaryPoints(ctx, data.composed_start_node, data.composed_start_offset, data.composed_end_node, data.composed_end_offset) > 0) {
                JS_FreeValue(ctx, data.composed_end_node);
                data.composed_end_node = JS_DupValue(ctx, data.composed_start_node);
                data.composed_end_offset = data.composed_start_offset;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_sel_set_directionless(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1 && jsIsObj(unsafe { argv[0] })) {
        const ptr = JS_GetOpaque(unsafe { argv[0] }, g_selection_class_id);
        if (p := ptr) {
            const data = unsafe { @as(*SelectionData, @ptrCast(p)) };
            data.direction = DIR_NONE;
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_get_selection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let target_doc = if (argc >= 1 && jsIsObj(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    if (!jsIsObj(target_doc)) {
        const global = JS_GetGlobalObject(ctx);
        const gdoc = jsGetProp(ctx, global, "document");
        JS_FreeValue(ctx, global);
        if (jsIsObj(gdoc)) {
            target_doc = gdoc;
        } else {
            JS_FreeValue(ctx, gdoc);
        }
    }
    defer JS_FreeValue(ctx, target_doc);

    if (jsIsObj(target_doc)) {
        const existing = jsGetProp(ctx, target_doc, "_selection");
        if (jsIsObj(existing) && JS_GetOpaque(existing, g_selection_class_id) != null) {
            return existing;
        }
        JS_FreeValue(ctx, existing);
        const sel = createSelectionObject(ctx, null, target_doc);
        if (jsIsObj(sel)) {
            * = unsafe { JS_SetPropertyStr(ctx, target_doc, "_selection", JS_DupValue(ctx, sel)) };
        }
        return sel;
    }

    return createSelectionObject(ctx, null, jsNull());
}

// ---- Registration ----

pub fn registerSelectionClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_selection_class_id == 0) * = JS_NewClassID(rt, &g_selection_class_id);
    let sel_def = JSClassDef{
        class_name: "Selection",
        finalizer: qjs_selection_finalizer,
        gc_mark: qjs_selection_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_selection_class_id, &sel_def);
    webidlRegisterDescriptor(g_selection_class_id, 0, "Selection");

    const sel_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, sel_proto, "anchorNode", qjs_sel_get_anchor_node, null);
    webidlDefineGetterSetter(ctx, sel_proto, "anchorOffset", qjs_sel_get_anchor_offset, null);
    webidlDefineGetterSetter(ctx, sel_proto, "focusNode", qjs_sel_get_focus_node, null);
    webidlDefineGetterSetter(ctx, sel_proto, "focusOffset", qjs_sel_get_focus_offset, null);
    webidlDefineGetterSetter(ctx, sel_proto, "isCollapsed", qjs_sel_get_is_collapsed, null);
    webidlDefineGetterSetter(ctx, sel_proto, "rangeCount", qjs_sel_get_range_count, null);
    webidlDefineGetterSetter(ctx, sel_proto, "type", qjs_sel_get_type, null);
    webidlDefineGetterSetter(ctx, sel_proto, "direction", qjs_sel_get_direction, null);

    webidlDefineMethod(ctx, sel_proto, "getRangeAt", qjs_sel_get_range_at, 1);
    webidlDefineMethod(ctx, sel_proto, "getComposedRanges", qjs_sel_get_composed_ranges, 0);
    webidlDefineMethod(ctx, sel_proto, "addRange", qjs_sel_add_range, 1);
    webidlDefineMethod(ctx, sel_proto, "removeRange", qjs_sel_remove_range, 1);
    webidlDefineMethod(ctx, sel_proto, "removeAllRanges", qjs_sel_remove_all_ranges, 0);
    webidlDefineMethod(ctx, sel_proto, "empty", qjs_sel_empty, 0);
    webidlDefineMethod(ctx, sel_proto, "collapse", qjs_sel_collapse, 1);
    webidlDefineMethod(ctx, sel_proto, "setPosition", qjs_sel_set_position, 1);
    webidlDefineMethod(ctx, sel_proto, "collapseToStart", qjs_sel_collapse_to_start, 0);
    webidlDefineMethod(ctx, sel_proto, "collapseToEnd", qjs_sel_collapse_to_end, 0);
    webidlDefineMethod(ctx, sel_proto, "extend", qjs_sel_extend, 1);
    webidlDefineMethod(ctx, sel_proto, "setBaseAndExtent", qjs_sel_set_base_and_extent, 4);
    webidlDefineMethod(ctx, sel_proto, "selectAllChildren", qjs_sel_select_all_children, 1);
    webidlDefineMethod(ctx, sel_proto, "containsNode", qjs_sel_contains_node, 1);
    webidlDefineMethod(ctx, sel_proto, "deleteFromDocument", qjs_sel_delete_from_document, 0);
    webidlDefineMethod(ctx, sel_proto, "modify", qjs_sel_modify, 0);
    webidlDefineMethod(ctx, sel_proto, "toString", qjs_sel_to_string, 0);

    webidlDefineToStringTag(ctx, sel_proto, "Selection");
    JS_SetClassProto(ctx, g_selection_class_id, JS_DupValue(ctx, sel_proto));

    const sel_ctor = unsafe { JS_NewCFunction2(ctx, qjs_selection_ctor, "Selection", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sel_ctor, sel_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Selection", sel_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sel_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_getSelection", qjs_capsurf_get_selection, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_sel_set_directionless", qjs_capsurf_sel_set_directionless, 1);
    webidlDefineMethod(ctx, global_obj, "selOnRangeMutated", qjs_sel_on_range_mutated, 2);
    webidlDefineMethod(ctx, global_obj, "selOnNodeRemoved", qjs_sel_on_node_removed, 3);
}
