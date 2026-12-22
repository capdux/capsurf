// src/js/impl/traversal_impl.cp
import { ManagedVec } from "cap:col";
// Native CP implementation for NodeFilter, TreeWalker & NodeIterator

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    jsInt,
    jsFloat,
    jsBool,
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
    webidlToBoolean,
} from "../webidl_runtime.cp";

pub const FILTER_ACCEPT: i32 = 1;
pub const FILTER_REJECT: i32 = 2;
pub const FILTER_SKIP: i32 = 3;

pub const SHOW_ALL: u32 = 0xFFFFFFFF;
pub const SHOW_ELEMENT: u32 = 0x00000001;
pub const SHOW_ATTRIBUTE: u32 = 0x00000002;
pub const SHOW_TEXT: u32 = 0x00000004;
pub const SHOW_CDATA_SECTION: u32 = 0x00000008;
pub const SHOW_ENTITY_REFERENCE: u32 = 0x00000010;
pub const SHOW_ENTITY: u32 = 0x00000020;
pub const SHOW_PROCESSING_INSTRUCTION: u32 = 0x00000040;
pub const SHOW_COMMENT: u32 = 0x00000080;
pub const SHOW_DOCUMENT: u32 = 0x00000100;
pub const SHOW_DOCUMENT_TYPE: u32 = 0x00000200;
pub const SHOW_DOCUMENT_FRAGMENT: u32 = 0x00000400;
pub const SHOW_NOTATION: u32 = 0x00000800;

pub let g_tree_walker_class_id: u32 = 0;
pub let g_node_iterator_class_id: u32 = 0;

struct TreeWalkerData {
    root: JSValue,
    what_to_show: u32,
    filter: JSValue,
    filter_realm: JSValue,
    current_node: JSValue,
    active: bool,
}

struct NodeIteratorData {
    root: JSValue,
    what_to_show: u32,
    filter: JSValue,
    filter_realm: JSValue,
    reference_node: JSValue,
    pointer_before_ref: bool,
    active: bool,
}

let g_live_iterators: ManagedVec<*NodeIteratorData> = ManagedVec<*NodeIteratorData>{ alloc: std.heap.c_allocator };

fn liveIteratorAdd(ptr: *NodeIteratorData) {
    * = g_live_iterators.push(ptr) catch return;
}

fn liveIteratorRemove(ptr: *NodeIteratorData) {
    let i: usize = 0;
    while (i < g_live_iterators.items.len) : (i += 1) {
        if (g_live_iterators.items[i] == ptr) {
            * = g_live_iterators.swapRemove(i);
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

fn jsUint32(n: u32): JSValue {
    if (n <= 0x7FFFFFFF) {
        return jsInt(@intCast(n));
    }
    return jsFloat(@floatFromInt(n));
}

fn jsToUint32Checked(ctx: *JSContext, val: JSValue, ok: *bool): u32 {
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        ok.* = false;
        return 0;
    }
    ok.* = true;
    if (!std.math.isFinite(d) || d == 0.0) return 0;
    const trunc = @trunc(d);
    const mod_val = @mod(trunc, 4294967296.0);
    const u64_val: u64 = if (mod_val < 0.0) @as(u64, @intFromFloat(mod_val + 4294967296.0)) else @as(u64, @intFromFloat(mod_val));
    return @truncate(u64_val);
}

fn getNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObj(node)) return -1;
    const nt = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    if (jsIsException(nt)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    defer JS_FreeValue(ctx, nt);
    if (nt.tag == JS_TAG_INT) {
        return @as(i32, @bitCast(@as(u32, @truncate(nt.u.uint64))));
    }
    if (nt.tag == JS_TAG_FLOAT64) {
        const d = @as(f64, @bitCast(nt.u.uint64));
        if (!std.math.isFinite(d)) return -1;
        return @intFromFloat(d);
    }
    return -1;
}

fn getPropRaw(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!jsIsObj(obj)) return jsNull();
    return unsafe { JS_GetPropertyStr(ctx, obj, name) };
}

fn getFirstOrLastChild(ctx: *JSContext, node: JSValue, is_first: bool): JSValue {
    if (is_first) return getPropRaw(ctx, node, "firstChild");
    return getPropRaw(ctx, node, "lastChild");
}

fn getNextOrPrevSibling(ctx: *JSContext, node: JSValue, is_next: bool): JSValue {
    if (is_next) return getPropRaw(ctx, node, "nextSibling");
    return getPropRaw(ctx, node, "previousSibling");
}

fn getParentNode(ctx: *JSContext, node: JSValue): JSValue {
    const p = getPropRaw(ctx, node, "parentNode");
    if (jsIsException(p)) return p;
    if (jsIsObj(p)) return p;
    JS_FreeValue(ctx, p);
    return getPropRaw(ctx, node, "parentElement");
}

fn getFilterRealm(ctx: *JSContext, filter: JSValue): JSValue {
    if (jsIsNull(filter) || jsIsUndefined(filter)) return jsNull();
    if (jsIsObj(filter)) {
        const r = unsafe { JS_GetPropertyStr(ctx, filter, "__capsurf_realm") };
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            if (jsIsObj(r)) return r;
            JS_FreeValue(ctx, r);
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const stack = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    if (jsIsException(stack)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return jsNull();
    }
    defer JS_FreeValue(ctx, stack);
    if (JS_IsArray(stack)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, stack, "length") };
        if (!jsIsException(len_val)) {
            defer JS_FreeValue(ctx, len_val);
            if (len_val.tag == JS_TAG_INT) {
                const len_i = @as(i32, @bitCast(@as(u32, @truncate(len_val.u.uint64))));
                if (len_i > 0) {
                    const last = JS_GetPropertyUint32(ctx, stack, @intCast(len_i - 1));
                    if (!jsIsException(last) && jsIsObj(last)) return last;
                    if (jsIsException(last)) {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                    } else {
                        JS_FreeValue(ctx, last);
                    }
                }
            }
        } else {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
    }
    return jsNull();
}

fn isRealmDetached(ctx: *JSContext, realm: JSValue): bool {
    if (!jsIsObj(realm)) return false;
    const doc = unsafe { JS_GetPropertyStr(ctx, realm, "document") };
    if (jsIsException(doc)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else {
        defer JS_FreeValue(ctx, doc);
        if (jsIsObj(doc)) {
            const fe = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
            if (jsIsException(fe)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            } else {
                defer JS_FreeValue(ctx, fe);
                if (jsIsObj(fe)) {
                    const is_conn = unsafe { JS_GetPropertyStr(ctx, fe, "isConnected") };
                    let connected = false;
                    if (!jsIsException(is_conn)) {
                        connected = webidlToBoolean(ctx, is_conn);
                        JS_FreeValue(ctx, is_conn);
                    } else {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                    }
                    const disc = unsafe { JS_GetPropertyStr(ctx, fe, "_capsurf_disconnected") };
                    let disconnected = false;
                    if (!jsIsException(disc)) {
                        disconnected = webidlToBoolean(ctx, disc);
                        JS_FreeValue(ctx, disc);
                    } else {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                    }
                    if (!connected || disconnected) return true;
                }
            }
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!jsSameObj(realm, global)) {
        const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
        let same_win = false;
        if (!jsIsException(win)) {
            same_win = jsSameObj(realm, win);
            JS_FreeValue(ctx, win);
        } else {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        if (!same_win) {
            const rp = unsafe { JS_GetPropertyStr(ctx, realm, "parent") };
            if (!jsIsException(rp)) {
                const is_null = jsIsNull(rp);
                JS_FreeValue(ctx, rp);
                if (is_null) return true;
            } else {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
        }
    }
    return false;
}

fn filterNode(
    ctx: *JSContext,
    node: JSValue,
    what_to_show: u32,
    filter: JSValue,
    filter_realm: JSValue,
    active: *bool,
): i32 {
    if (active.*) {
        * = webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
        return -1;
    }
    const nt = getNodeType(ctx, node);
    let bit: u32 = 0;
    if (nt >= 1 && nt <= 32) {
        bit = @as(u32, 1) << @as(u5, @intCast(nt - 1));
    }
    if ((what_to_show & bit) == 0) {
        return FILTER_SKIP;
    }
    if (jsIsNull(filter) || jsIsUndefined(filter)) {
        return FILTER_ACCEPT;
    }

    let chosen_realm = jsNull();
    if (jsIsObj(filter)) {
        const own_r = unsafe { JS_GetPropertyStr(ctx, filter, "__capsurf_realm") };
        if (jsIsException(own_r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            if (jsIsObj(own_r)) {
                chosen_realm = own_r;
            } else {
                JS_FreeValue(ctx, own_r);
            }
        }
    }
    if (!jsIsObj(chosen_realm) && jsIsObj(filter_realm)) {
        chosen_realm = JS_DupValue(ctx, filter_realm);
    }
    defer JS_FreeValue(ctx, chosen_realm);
    if (isRealmDetached(ctx, chosen_realm)) {
        * = webidlThrowTypeError(ctx, "Cannot execute NodeFilter callback from a detached browsing context.");
        return -1;
    }

    active.* = true;
    defer active.* = false;

    let res = jsUndefined();
    if (JS_IsFunction(ctx, filter)) {
        let args: [1]JSValue = [node];
        res = JS_Call(ctx, filter, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    } else {
        const accept_fn = unsafe { JS_GetPropertyStr(ctx, filter, "acceptNode") };
        if (jsIsException(accept_fn)) return -1;
        defer JS_FreeValue(ctx, accept_fn);
        if (!JS_IsFunction(ctx, accept_fn)) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'acceptNode' on 'NodeFilter': The provided value is not a function.");
            return -1;
        }
        let args: [1]JSValue = [node];
        res = JS_Call(ctx, accept_fn, filter, 1, unsafe { @ptrCast(&args[0]) });
    }
    if (jsIsException(res)) return -1;
    defer JS_FreeValue(ctx, res);

    let ok = false;
    const num = jsToUint32Checked(ctx, res, &ok);
    if (!ok) return -1;
    return @as(i32, @intCast(num & 0xFFFF));
}

// ---- TreeWalker ----

@c fn qjs_tw_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_tree_walker_class_id)) {
        const data = unsafe { @as(*TreeWalkerData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.root);
        JS_FreeValueRT(rt, data.filter);
        JS_FreeValueRT(rt, data.filter_realm);
        JS_FreeValueRT(rt, data.current_node);
        // QuickJS opaque state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_tw_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_tree_walker_class_id)) {
        const data = unsafe { @as(*TreeWalkerData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.root, mark_func);
        JS_MarkValue(rt, data.filter, mark_func);
        JS_MarkValue(rt, data.filter_realm, mark_func);
        JS_MarkValue(rt, data.current_node, mark_func);
    }
}

fn checkTreeWalker(ctx: *JSContext, this_val: JSValue): (*TreeWalkerData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_tree_walker_class_id) orelse return null;
    return unsafe { @as(*TreeWalkerData, @ptrCast(ptr)) };
}

@c fn qjs_tw_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TreeWalker': Please use the 'new' operator.");
    }
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(root) || getNodeType(ctx, root) < 0) {
        return webidlThrowTypeError(ctx, "Root node required");
    }
    let what_to_show: u32 = SHOW_ALL;
    if (argc >= 2) {
        const wts_val = unsafe { argv[1] };
        if (!jsIsUndefined(wts_val)) {
            let ok = false;
            what_to_show = jsToUint32Checked(ctx, wts_val, &ok);
            if (!ok) return jsException();
        }
    }
    let filter = jsNull();
    if (argc >= 3) {
        const f_val = unsafe { argv[2] };
        if (!jsIsUndefined(f_val) && !jsIsNull(f_val)) {
            filter = JS_DupValue(ctx, f_val);
        }
    }
    const filter_realm = getFilterRealm(ctx, filter);

    // QuickJS opaque state owned by JS object and freed by qjs_tw_finalizer.
    let data = unsafe { std.heap.c_allocator.create(TreeWalkerData) } catch {
        JS_FreeValue(ctx, filter);
        JS_FreeValue(ctx, filter_realm);
        return jsException();
    };
    data.* = TreeWalkerData{
        root: JS_DupValue(ctx, root),
        what_to_show: what_to_show,
        filter: filter,
        filter_realm: filter_realm,
        current_node: JS_DupValue(ctx, root),
        active: false,
    };

    const obj = JS_NewObjectClass(ctx, @intCast(g_tree_walker_class_id));
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.root);
        JS_FreeValue(ctx, data.filter);
        JS_FreeValue(ctx, data.filter_realm);
        JS_FreeValue(ctx, data.current_node);
        unsafe { std.heap.c_allocator.destroy(data); }
        return jsException();
    }
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_tw_get_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.root);
}

@c fn qjs_tw_get_what_to_show(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return jsUint32(data.what_to_show);
}

@c fn qjs_tw_get_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.filter);
}

@c fn qjs_tw_get_current_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.current_node);
}

@c fn qjs_tw_set_current_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(v) || getNodeType(ctx, v) < 0) {
        return webidlThrowTypeError(ctx, "Failed to set 'currentNode': value is not of type 'Node'.");
    }
    JS_FreeValue(ctx, data.current_node);
    data.current_node = JS_DupValue(ctx, v);
    return jsUndefined();
}

@c fn qjs_tw_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    let node = JS_DupValue(ctx, data.current_node);
    while (!jsSameObj(node, data.root)) {
        const parent = getParentNode(ctx, node);
        if (jsIsException(parent)) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        JS_FreeValue(ctx, node);
        node = parent;
        const res = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (res < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (res == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.current_node);
            data.current_node = JS_DupValue(ctx, node);
            return node;
        }
    }
    JS_FreeValue(ctx, node);
    return jsNull();
}

fn twTraverseChildren(ctx: *JSContext, data: *TreeWalkerData, is_first: bool): JSValue {
    let node = getFirstOrLastChild(ctx, data.current_node, is_first);
    if (jsIsException(node)) return jsException();

    while (jsIsObj(node)) {
        const result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (result < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (result == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.current_node);
            data.current_node = JS_DupValue(ctx, node);
            return node;
        }
        if (result == FILTER_SKIP) {
            const child = getFirstOrLastChild(ctx, node, is_first);
            if (jsIsException(child)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (jsIsObj(child)) {
                JS_FreeValue(ctx, node);
                node = child;
                continue;
            }
            JS_FreeValue(ctx, child);
        }
        while (jsIsObj(node)) {
            const sibling = getNextOrPrevSibling(ctx, node, is_first);
            if (jsIsException(sibling)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (jsIsObj(sibling)) {
                JS_FreeValue(ctx, node);
                node = sibling;
                break;
            }
            JS_FreeValue(ctx, sibling);
            const parent = getParentNode(ctx, node);
            if (jsIsException(parent)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (!jsIsObj(parent) || jsSameObj(parent, data.root) || jsSameObj(parent, data.current_node)) {
                JS_FreeValue(ctx, parent);
                JS_FreeValue(ctx, node);
                return jsNull();
            }
            JS_FreeValue(ctx, node);
            node = parent;
        }
    }
    JS_FreeValue(ctx, node);
    return jsNull();
}

fn twTraverseSiblings(ctx: *JSContext, data: *TreeWalkerData, is_next: bool): JSValue {
    let node = JS_DupValue(ctx, data.current_node);
    if (jsSameObj(node, data.root)) {
        JS_FreeValue(ctx, node);
        return jsNull();
    }

    while (true) {
        let sibling = getNextOrPrevSibling(ctx, node, is_next);
        if (jsIsException(sibling)) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        while (jsIsObj(sibling)) {
            JS_FreeValue(ctx, node);
            node = sibling;
            const result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
            if (result < 0) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (result == FILTER_ACCEPT) {
                JS_FreeValue(ctx, data.current_node);
                data.current_node = JS_DupValue(ctx, node);
                return node;
            }
            sibling = getFirstOrLastChild(ctx, node, is_next);
            if (jsIsException(sibling)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (result == FILTER_REJECT || !jsIsObj(sibling)) {
                JS_FreeValue(ctx, sibling);
                sibling = getNextOrPrevSibling(ctx, node, is_next);
                if (jsIsException(sibling)) {
                    JS_FreeValue(ctx, node);
                    return jsException();
                }
            }
        }
        JS_FreeValue(ctx, sibling);

        const parent = getParentNode(ctx, node);
        if (jsIsException(parent)) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        JS_FreeValue(ctx, node);
        node = parent;
        if (!jsIsObj(node) || jsSameObj(node, data.root)) {
            JS_FreeValue(ctx, node);
            return jsNull();
        }
        const p_res = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (p_res < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (p_res == FILTER_ACCEPT) {
            JS_FreeValue(ctx, node);
            return jsNull();
        }
    }
}

@c fn qjs_tw_first_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return twTraverseChildren(ctx, data, true);
}

@c fn qjs_tw_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return twTraverseChildren(ctx, data, false);
}

@c fn qjs_tw_previous_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return twTraverseSiblings(ctx, data, false);
}

@c fn qjs_tw_next_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    return twTraverseSiblings(ctx, data, true);
}

@c fn qjs_tw_next_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    let node = JS_DupValue(ctx, data.current_node);
    let result: i32 = FILTER_ACCEPT;

    while (true) {
        while (result != FILTER_REJECT) {
            const fc = getPropRaw(ctx, node, "firstChild");
            if (jsIsException(fc)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (!jsIsObj(fc)) {
                JS_FreeValue(ctx, fc);
                break;
            }
            JS_FreeValue(ctx, node);
            node = fc;
            result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
            if (result < 0) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (result == FILTER_ACCEPT) {
                JS_FreeValue(ctx, data.current_node);
                data.current_node = JS_DupValue(ctx, node);
                return node;
            }
        }

        let following = jsNull();
        while (jsIsObj(node)) {
            if (jsSameObj(node, data.root)) {
                JS_FreeValue(ctx, node);
                return jsNull();
            }
            const ns = getPropRaw(ctx, node, "nextSibling");
            if (jsIsException(ns)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            if (jsIsObj(ns)) {
                following = ns;
                break;
            }
            JS_FreeValue(ctx, ns);
            const parent = getParentNode(ctx, node);
            if (jsIsException(parent)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            JS_FreeValue(ctx, node);
            node = parent;
        }
        if (!jsIsObj(following)) {
            JS_FreeValue(ctx, following);
            JS_FreeValue(ctx, node);
            return jsNull();
        }
        JS_FreeValue(ctx, node);
        node = following;
        result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (result < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (result == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.current_node);
            data.current_node = JS_DupValue(ctx, node);
            return node;
        }
    }
}

@c fn qjs_tw_previous_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkTreeWalker(ctx, this_val) orelse return jsException();
    let node = JS_DupValue(ctx, data.current_node);

    while (!jsSameObj(node, data.root)) {
        let sibling = getPropRaw(ctx, node, "previousSibling");
        if (jsIsException(sibling)) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        while (jsIsObj(sibling)) {
            JS_FreeValue(ctx, node);
            node = sibling;
            let result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
            if (result < 0) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
            while (result != FILTER_REJECT) {
                const lc = getPropRaw(ctx, node, "lastChild");
                if (jsIsException(lc)) {
                    JS_FreeValue(ctx, node);
                    return jsException();
                }
                if (!jsIsObj(lc)) {
                    JS_FreeValue(ctx, lc);
                    break;
                }
                JS_FreeValue(ctx, node);
                node = lc;
                result = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
                if (result < 0) {
                    JS_FreeValue(ctx, node);
                    return jsException();
                }
            }
            if (result == FILTER_ACCEPT) {
                JS_FreeValue(ctx, data.current_node);
                data.current_node = JS_DupValue(ctx, node);
                return node;
            }
            sibling = getPropRaw(ctx, node, "previousSibling");
            if (jsIsException(sibling)) {
                JS_FreeValue(ctx, node);
                return jsException();
            }
        }
        JS_FreeValue(ctx, sibling);
        if (jsSameObj(node, data.root)) {
            JS_FreeValue(ctx, node);
            return jsNull();
        }
        const parent = getParentNode(ctx, node);
        if (jsIsException(parent)) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        JS_FreeValue(ctx, node);
        node = parent;
        if (!jsIsObj(node)) {
            JS_FreeValue(ctx, node);
            return jsNull();
        }
        const p_res = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (p_res < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (p_res == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.current_node);
            data.current_node = JS_DupValue(ctx, node);
            return node;
        }
    }
    JS_FreeValue(ctx, node);
    return jsNull();
}

// ---- NodeIterator ----

@c fn qjs_ni_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_node_iterator_class_id)) {
        const data = unsafe { @as(*NodeIteratorData, @ptrCast(ptr)) };
        liveIteratorRemove(data);
        JS_FreeValueRT(rt, data.root);
        JS_FreeValueRT(rt, data.filter);
        JS_FreeValueRT(rt, data.filter_realm);
        JS_FreeValueRT(rt, data.reference_node);
        // QuickJS opaque state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_ni_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_node_iterator_class_id)) {
        const data = unsafe { @as(*NodeIteratorData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.root, mark_func);
        JS_MarkValue(rt, data.filter, mark_func);
        JS_MarkValue(rt, data.filter_realm, mark_func);
        JS_MarkValue(rt, data.reference_node, mark_func);
    }
}

fn checkNodeIterator(ctx: *JSContext, this_val: JSValue): (*NodeIteratorData)? {
    const ptr = webidlCheckBrand(ctx, this_val, g_node_iterator_class_id) orelse return null;
    return unsafe { @as(*NodeIteratorData, @ptrCast(ptr)) };
}

@c fn qjs_ni_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'NodeIterator': Please use the 'new' operator.");
    }
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(root)) {
        return webidlThrowTypeError(ctx, "Root node required");
    }
    let what_to_show: u32 = SHOW_ALL;
    if (argc >= 2) {
        const wts_val = unsafe { argv[1] };
        if (!jsIsUndefined(wts_val)) {
            let ok = false;
            what_to_show = jsToUint32Checked(ctx, wts_val, &ok);
            if (!ok) return jsException();
        }
    }
    let filter = jsNull();
    if (argc >= 3) {
        const f_val = unsafe { argv[2] };
        if (!jsIsUndefined(f_val) && !jsIsNull(f_val)) {
            filter = JS_DupValue(ctx, f_val);
        }
    }
    const filter_realm = getFilterRealm(ctx, filter);

    // QuickJS opaque state owned by JS object and freed by qjs_ni_finalizer.
    let data = unsafe { std.heap.c_allocator.create(NodeIteratorData) } catch {
        JS_FreeValue(ctx, filter);
        JS_FreeValue(ctx, filter_realm);
        return jsException();
    };
    data.* = NodeIteratorData{
        root: JS_DupValue(ctx, root),
        what_to_show: what_to_show,
        filter: filter,
        filter_realm: filter_realm,
        reference_node: JS_DupValue(ctx, root),
        pointer_before_ref: true,
        active: false,
    };

    const obj = JS_NewObjectClass(ctx, @intCast(g_node_iterator_class_id));
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.root);
        JS_FreeValue(ctx, data.filter);
        JS_FreeValue(ctx, data.filter_realm);
        JS_FreeValue(ctx, data.reference_node);
        unsafe { std.heap.c_allocator.destroy(data); }
        return jsException();
    }
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    liveIteratorAdd(data);
    return obj;
}

@c fn qjs_ni_get_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.root);
}

@c fn qjs_ni_get_what_to_show(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    return jsUint32(data.what_to_show);
}

@c fn qjs_ni_get_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.filter);
}

@c fn qjs_ni_get_reference_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, data.reference_node);
}

@c fn qjs_ni_get_pointer_before_ref(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    return jsBool(data.pointer_before_ref);
}

fn niNextInTree(ctx: *JSContext, root: JSValue, node: JSValue): JSValue {
    const fc = getPropRaw(ctx, node, "firstChild");
    if (jsIsException(fc)) return jsException();
    if (jsIsObj(fc)) return fc;
    JS_FreeValue(ctx, fc);

    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur) && !jsSameObj(cur, root)) {
        const ns = getPropRaw(ctx, cur, "nextSibling");
        if (jsIsException(ns)) {
            JS_FreeValue(ctx, cur);
            return jsException();
        }
        if (jsIsObj(ns)) {
            JS_FreeValue(ctx, cur);
            return ns;
        }
        JS_FreeValue(ctx, ns);
        const parent = getParentNode(ctx, cur);
        if (jsIsException(parent)) {
            JS_FreeValue(ctx, cur);
            return jsException();
        }
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn niPrevInTree(ctx: *JSContext, root: JSValue, node: JSValue): JSValue {
    if (jsSameObj(node, root)) return jsNull();
    const ps = getPropRaw(ctx, node, "previousSibling");
    if (jsIsException(ps)) return jsException();
    if (jsIsObj(ps)) {
        let cur = ps;
        while (true) {
            const lc = getPropRaw(ctx, cur, "lastChild");
            if (jsIsException(lc)) {
                JS_FreeValue(ctx, cur);
                return jsException();
            }
            if (!jsIsObj(lc)) {
                JS_FreeValue(ctx, lc);
                return cur;
            }
            JS_FreeValue(ctx, cur);
            cur = lc;
        }
    }
    JS_FreeValue(ctx, ps);
    return getParentNode(ctx, node);
}

@c fn qjs_ni_next_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    let node = JS_DupValue(ctx, data.reference_node);
    let before_node = data.pointer_before_ref;

    while (true) {
        if (!before_node) {
            const nxt = niNextInTree(ctx, data.root, node);
            JS_FreeValue(ctx, node);
            if (jsIsException(nxt)) return jsException();
            if (!jsIsObj(nxt)) {
                JS_FreeValue(ctx, nxt);
                return jsNull();
            }
            node = nxt;
        } else {
            before_node = false;
        }
        const res = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (res < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (res == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.reference_node);
            data.reference_node = JS_DupValue(ctx, node);
            data.pointer_before_ref = false;
            return node;
        }
    }
}

@c fn qjs_ni_previous_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const data = checkNodeIterator(ctx, this_val) orelse return jsException();
    let node = JS_DupValue(ctx, data.reference_node);
    let before_node = data.pointer_before_ref;

    while (true) {
        if (before_node) {
            const prv = niPrevInTree(ctx, data.root, node);
            JS_FreeValue(ctx, node);
            if (jsIsException(prv)) return jsException();
            if (!jsIsObj(prv)) {
                JS_FreeValue(ctx, prv);
                return jsNull();
            }
            node = prv;
        } else {
            before_node = true;
        }
        const res = filterNode(ctx, node, data.what_to_show, data.filter, data.filter_realm, &data.active);
        if (res < 0) {
            JS_FreeValue(ctx, node);
            return jsException();
        }
        if (res == FILTER_ACCEPT) {
            JS_FreeValue(ctx, data.reference_node);
            data.reference_node = JS_DupValue(ctx, node);
            data.pointer_before_ref = true;
            return node;
        }
    }
}

@c fn qjs_ni_detach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_node_iterator_class_id) == null) return jsException();
    return jsUndefined();
}

fn niIsSameNode(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (jsSameObj(a, b)) return true;
    if (!jsIsObj(a) || !jsIsObj(b)) return false;

    const nid_a = unsafe { JS_GetPropertyStr(ctx, a, "_nid") };
    if (jsIsException(nid_a)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, nid_a);
    if (jsIsUndefined(nid_a)) return false;

    const nid_b = unsafe { JS_GetPropertyStr(ctx, b, "_nid") };
    if (jsIsException(nid_b)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, nid_b);
    if (jsIsUndefined(nid_b)) return false;

    if (nid_a.tag != nid_b.tag || nid_a.u.uint64 != nid_b.u.uint64) return false;

    const doc_a = unsafe { JS_GetPropertyStr(ctx, a, "ownerDocument") };
    if (jsIsException(doc_a)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, doc_a);

    const doc_b = unsafe { JS_GetPropertyStr(ctx, b, "ownerDocument") };
    if (jsIsException(doc_b)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, doc_b);

    return jsSameObj(doc_a, doc_b);
}

fn niIsInclusiveAncestor(ctx: *JSContext, ancestor: JSValue, node: JSValue): bool {
    if (!jsIsObj(ancestor) || !jsIsObj(node)) return false;
    if (niIsSameNode(ctx, ancestor, node)) return true;

    const contains_fn = unsafe { JS_GetPropertyStr(ctx, ancestor, "contains") };
    if (jsIsException(contains_fn)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, contains_fn);
    if (!JS_IsFunction(ctx, contains_fn)) return false;

    let args: [1]JSValue = [node];
    const res = JS_Call(ctx, contains_fn, ancestor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return webidlToBoolean(ctx, res);
}

@c fn qjs_ni_on_node_removed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const parent = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const removed_node = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const prev_sibling = if (argc >= 3) unsafe { argv[2] } else jsNull();
    const next_sibling = if (argc >= 4) unsafe { argv[3] } else jsNull();

    for (data of g_live_iterators.items) {
        if (!niIsInclusiveAncestor(ctx, removed_node, data.reference_node) ||
            niIsInclusiveAncestor(ctx, removed_node, data.root)) {
            continue;
        }
        if (data.pointer_before_ref) {
            let next_node = if (jsIsObj(next_sibling)) JS_DupValue(ctx, next_sibling) else jsNull();
            if (!jsIsObj(next_node)) {
                let cur = JS_DupValue(ctx, parent);
                while (jsIsObj(cur) && !niIsSameNode(ctx, cur, data.root)) {
                    const ns = getPropRaw(ctx, cur, "nextSibling");
                    if (jsIsException(ns)) {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                        break;
                    }
                    if (jsIsObj(ns)) {
                        JS_FreeValue(ctx, next_node);
                        next_node = ns;
                        break;
                    }
                    JS_FreeValue(ctx, ns);
                    const p = getParentNode(ctx, cur);
                    if (jsIsException(p)) {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                        break;
                    }
                    JS_FreeValue(ctx, cur);
                    cur = p;
                }
                JS_FreeValue(ctx, cur);
            }
            if (jsIsObj(next_node)) {
                JS_FreeValue(ctx, data.reference_node);
                data.reference_node = next_node;
                continue;
            }
            JS_FreeValue(ctx, next_node);
        }

        let prev = if (jsIsObj(prev_sibling)) JS_DupValue(ctx, prev_sibling) else jsNull();
        if (jsIsObj(prev)) {
            while (true) {
                const lc = getPropRaw(ctx, prev, "lastChild");
                if (jsIsException(lc)) {
                    const ex = JS_GetException(ctx);
                    JS_FreeValue(ctx, ex);
                    break;
                }
                if (!jsIsObj(lc)) {
                    JS_FreeValue(ctx, lc);
                    break;
                }
                JS_FreeValue(ctx, prev);
                prev = lc;
            }
        } else {
            JS_FreeValue(ctx, prev);
            prev = JS_DupValue(ctx, parent);
        }
        JS_FreeValue(ctx, data.reference_node);
        data.reference_node = prev;
        data.pointer_before_ref = false;
    }
    return jsUndefined();
}

// ---- Registration ----

fn defineNodeFilterConst(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, val: u32) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, obj, name, jsUint32(val), JS_PROP_ENUMERABLE);
    }
}

@c fn qjs_node_filter_illegal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

pub fn registerTraversalClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // NodeFilter (legacy callback interface object: must be a function without .prototype)
    const nf_obj = unsafe { JS_NewCFunction2(ctx, qjs_node_filter_illegal, "NodeFilter", 0, 0, 0) };
    defineNodeFilterConst(ctx, nf_obj, "SHOW_ALL", SHOW_ALL);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_ELEMENT", SHOW_ELEMENT);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_ATTRIBUTE", SHOW_ATTRIBUTE);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_TEXT", SHOW_TEXT);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_CDATA_SECTION", SHOW_CDATA_SECTION);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_ENTITY_REFERENCE", SHOW_ENTITY_REFERENCE);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_ENTITY", SHOW_ENTITY);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_PROCESSING_INSTRUCTION", SHOW_PROCESSING_INSTRUCTION);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_COMMENT", SHOW_COMMENT);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_DOCUMENT", SHOW_DOCUMENT);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_DOCUMENT_TYPE", SHOW_DOCUMENT_TYPE);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_DOCUMENT_FRAGMENT", SHOW_DOCUMENT_FRAGMENT);
    defineNodeFilterConst(ctx, nf_obj, "SHOW_NOTATION", SHOW_NOTATION);
    defineNodeFilterConst(ctx, nf_obj, "FILTER_ACCEPT", @intCast(FILTER_ACCEPT));
    defineNodeFilterConst(ctx, nf_obj, "FILTER_REJECT", @intCast(FILTER_REJECT));
    defineNodeFilterConst(ctx, nf_obj, "FILTER_SKIP", @intCast(FILTER_SKIP));
    webidlDefineToStringTag(ctx, nf_obj, "NodeFilter");
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "NodeFilter", nf_obj, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }

    // TreeWalker
    if (g_tree_walker_class_id == 0) * = JS_NewClassID(rt, &g_tree_walker_class_id);
    let tw_def = JSClassDef{
        class_name: "TreeWalker",
        finalizer: qjs_tw_finalizer,
        gc_mark: qjs_tw_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_tree_walker_class_id, &tw_def);
    webidlRegisterDescriptor(g_tree_walker_class_id, 0, "TreeWalker");

    const tw_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tw_proto, "root", qjs_tw_get_root, null);
    webidlDefineGetterSetter(ctx, tw_proto, "whatToShow", qjs_tw_get_what_to_show, null);
    webidlDefineGetterSetter(ctx, tw_proto, "filter", qjs_tw_get_filter, null);
    webidlDefineGetterSetter(ctx, tw_proto, "currentNode", qjs_tw_get_current_node, qjs_tw_set_current_node);
    webidlDefineMethod(ctx, tw_proto, "parentNode", qjs_tw_parent_node, 0);
    webidlDefineMethod(ctx, tw_proto, "firstChild", qjs_tw_first_child, 0);
    webidlDefineMethod(ctx, tw_proto, "lastChild", qjs_tw_last_child, 0);
    webidlDefineMethod(ctx, tw_proto, "previousSibling", qjs_tw_previous_sibling, 0);
    webidlDefineMethod(ctx, tw_proto, "nextSibling", qjs_tw_next_sibling, 0);
    webidlDefineMethod(ctx, tw_proto, "nextNode", qjs_tw_next_node, 0);
    webidlDefineMethod(ctx, tw_proto, "previousNode", qjs_tw_previous_node, 0);
    webidlDefineToStringTag(ctx, tw_proto, "TreeWalker");
    JS_SetClassProto(ctx, g_tree_walker_class_id, JS_DupValue(ctx, tw_proto));
    const tw_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tw_ctor, "TreeWalker", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tw_ctor, tw_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TreeWalker", tw_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tw_proto);

    // NodeIterator
    if (g_node_iterator_class_id == 0) * = JS_NewClassID(rt, &g_node_iterator_class_id);
    let ni_def = JSClassDef{
        class_name: "NodeIterator",
        finalizer: qjs_ni_finalizer,
        gc_mark: qjs_ni_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_node_iterator_class_id, &ni_def);
    webidlRegisterDescriptor(g_node_iterator_class_id, 0, "NodeIterator");

    const ni_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ni_proto, "root", qjs_ni_get_root, null);
    webidlDefineGetterSetter(ctx, ni_proto, "whatToShow", qjs_ni_get_what_to_show, null);
    webidlDefineGetterSetter(ctx, ni_proto, "filter", qjs_ni_get_filter, null);
    webidlDefineGetterSetter(ctx, ni_proto, "referenceNode", qjs_ni_get_reference_node, null);
    webidlDefineGetterSetter(ctx, ni_proto, "pointerBeforeReferenceNode", qjs_ni_get_pointer_before_ref, null);
    webidlDefineMethod(ctx, ni_proto, "nextNode", qjs_ni_next_node, 0);
    webidlDefineMethod(ctx, ni_proto, "previousNode", qjs_ni_previous_node, 0);
    webidlDefineMethod(ctx, ni_proto, "detach", qjs_ni_detach, 0);
    webidlDefineToStringTag(ctx, ni_proto, "NodeIterator");
    JS_SetClassProto(ctx, g_node_iterator_class_id, JS_DupValue(ctx, ni_proto));
    const ni_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ni_ctor, "NodeIterator", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ni_ctor, ni_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "NodeIterator", ni_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ni_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_onNodeRemovedForIterators", qjs_ni_on_node_removed, 4);
}
