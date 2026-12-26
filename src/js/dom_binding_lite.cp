// src/js/dom_binding_lite.cp
// Lightweight QuickJS-NG DOM Binding for CapSurf Lite Profile.
// Directly binds Document + Matcher + LayoutTree with zero `src/js/impl/*`,
// zero `src/cdp/*`, and zero `std.crypto` dependencies.

import { OwnedBytes } from "cap:col";
import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { Matcher } from "../css/matcher.cp";
import { LayoutTree } from "../layout/layout.cp";
import {
    JsContext, JSContext, JSValue, JSClassDef,
    JS_NewClassID, JS_NewClass, JS_NewObjectClass, JS_SetClassProto,
    JS_SetOpaque, JS_GetOpaque, JS_SetContextOpaque, JS_GetContextOpaque, JS_GetRuntime,
    JS_NewObject, JS_NewArray, JS_SetPropertyStr, JS_SetPropertyUint32,
    JS_GetGlobalObject, JS_FreeValue, JS_ToCStringLen2, JS_FreeCString,
    jsNull, jsUndefined, jsFloat, jsNewString, defineMethod, defineGetterSetter,
} from "./qjs_engine.cp";

let g_lite_elem_class_id: u32 = 0;

pub struct LiteDomState {
    doc: *Document;
    layout: *LayoutTree;
    elem_class_id: u32 = 0;
}

fn liteGetState(ctx: *JSContext): (*LiteDomState)? {
    const raw = JS_GetContextOpaque(ctx);
    if (raw == null) return null;
    const st: *LiteDomState = unsafe { @ptrCast(@alignCast(raw.?)) };
    return st;
}
fn liteGetElemNodeId(ctx: *JSContext, this_val: JSValue): NodeId {
    const st = liteGetState(ctx) ?? return NULL_NODE;
    const op = JS_GetOpaque(this_val, st.elem_class_id);
    if (op == null) return NULL_NODE;
    const raw_id = unsafe { @intFromPtr(op.?) };
    if (raw_id == 0 || raw_id >= st.doc.nodes.items.len) return NULL_NODE;
    return @as(NodeId, @intCast(raw_id));
}
fn liteWrapElement(ctx: *JSContext, nid: NodeId): JSValue {
    const st = liteGetState(ctx) ?? return jsNull();
    if (nid == NULL_NODE || @as(usize, nid) >= st.doc.nodes.items.len) return jsNull();
    const obj = JS_NewObjectClass(ctx, st.elem_class_id);
    const ptr: *!? = unsafe { @ptrFromInt(@as(usize, nid)) };
    * = JS_SetOpaque(obj, ptr);
    return obj;
}
fn liteCollectText(doc: *const Document, nid: NodeId, out: *OwnedBytes) {
    if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) return;
    const node = &doc.nodes.items[@as(usize, nid)];
    if (node.node_type == NodeType.Text) { * = out.appendSlice(node.text_content) catch {}; return; }
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        liteCollectText(doc, child, out);
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
}

fn liteSerializeNode(doc: *const Document, nid: NodeId, out: *OwnedBytes) {
    if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) return;
    const node = &doc.nodes.items[@as(usize, nid)];
    if (node.node_type == NodeType.Text) { * = out.appendSlice(node.text_content) catch {}; return; }
    if (node.node_type == NodeType.Comment) {
        * = out.appendSlice("<!--") catch {}; * = out.appendSlice(node.text_content) catch {}; * = out.appendSlice("-->") catch {};
        return;
    }
    if (node.node_type != NodeType.Element) return;
    * = out.appendByte('<') catch {}; * = out.appendSlice(node.tag_name) catch {};
    let ai: usize = 0;
    while (ai < node.attr_count) : (ai += 1) {
        * = out.appendByte(' ') catch {}; * = out.appendSlice(node.attrs[ai].name) catch {};
        * = out.appendSlice("=\"") catch {}; * = out.appendSlice(node.attrs[ai].value) catch {}; * = out.appendByte('"') catch {};
    }
    * = out.appendByte('>') catch {};
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        liteSerializeNode(doc, child, out);
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
    * = out.appendSlice("</") catch {}; * = out.appendSlice(node.tag_name) catch {}; * = out.appendByte('>') catch {};
}

fn liteFindFirstTag(doc: *const Document, tag: []const u8): NodeId {
    let i: usize = 1;
    while (i < doc.nodes.items.len) : (i += 1) {
        const n = &doc.nodes.items[i];
        if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, tag)) return @as(NodeId, @intCast(i));
    }
    return NULL_NODE;
}

@c fn jsLiteConsoleLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        if (i > 0) std.debug.print(" ", .{});
        let slen: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[@as(usize, @intCast(i))] }, 0);
        if (ptr != null) { defer JS_FreeCString(ctx, ptr); std.debug.print("{s}", .{unsafe { ptr.?[0..slen] }}); }
    }
    std.debug.print("\n", .{});
    return jsUndefined();
}

@c fn jsLiteDocQuerySelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const st = liteGetState(ctx) ?? return jsNull();
    if (argc < 1) return jsNull();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull(); defer JS_FreeCString(ctx, ptr);
    return liteWrapElement(ctx, Matcher.querySelector(st.doc, unsafe { ptr.?[0..slen] }));
}

@c fn jsLiteDocQuerySelectorAll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    const st = liteGetState(ctx) ?? return arr;
    if (argc < 1) return arr;
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return arr; defer JS_FreeCString(ctx, ptr);
    let out_ids: [1024]NodeId = [NULL_NODE; 1024];
    const count = Matcher.querySelectorAll(st.doc, unsafe { ptr.?[0..slen] }, out_ids[0..]);
    let i: usize = 0;
    while (i < count) : (i += 1) { * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), liteWrapElement(ctx, out_ids[i])); }
    return arr;
}

@c fn jsLiteDocGetElementById(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const st = liteGetState(ctx) ?? return jsNull();
    if (argc < 1) return jsNull();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull(); defer JS_FreeCString(ctx, ptr);
    return liteWrapElement(ctx, st.doc.getElementById(unsafe { ptr.?[0..slen] }));
}

@c fn jsLiteDocGetTitle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNewString(ctx, "");
    const tid = liteFindFirstTag(st.doc, "title");
    if (tid == NULL_NODE) return jsNewString(ctx, "");
    let buf = OwnedBytes.init(st.doc.allocator);
    liteCollectText(st.doc, tid, &buf);
    return jsNewString(ctx, buf.asSlice());
}
@c fn jsLiteDocGetBody(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNull();
    return liteWrapElement(ctx, liteFindFirstTag(st.doc, "body"));
}
@c fn jsLiteDocGetDocumentElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNull();
    let root = st.doc.root_element;
    if (root == NULL_NODE) root = liteFindFirstTag(st.doc, "html");
    return liteWrapElement(ctx, root);
}
@c fn jsLiteElemGetTagName(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNewString(ctx, "");
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE) return jsNewString(ctx, "");
    const raw = st.doc.getTagName(nid);
    let up: [128]u8 = [0; 128];
    const n = @min(raw.len, up.len);
    let i: usize = 0;
    while (i < n) : (i += 1) { up[i] = std.ascii.toUpper(raw[i]); }
    return jsNewString(ctx, up[0..n]);
}
@c fn jsLiteElemGetId(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNewString(ctx, "");
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE) return jsNewString(ctx, "");
    return jsNewString(ctx, st.doc.getAttribute(nid, "id") ?? "");
}
@c fn jsLiteElemSetId(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = liteGetState(ctx) ?? return jsUndefined();
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE || argc < 1) return jsUndefined();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsUndefined(); defer JS_FreeCString(ctx, ptr);
    const val = st.doc.allocString(unsafe { ptr.?[0..slen] }) catch return jsUndefined();
    st.doc.setAttribute(nid, "id", val);
    return jsUndefined();
}
@c fn jsLiteElemGetTextContent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNewString(ctx, "");
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE) return jsNewString(ctx, "");
    let buf = OwnedBytes.init(st.doc.allocator);
    liteCollectText(st.doc, nid, &buf);
    return jsNewString(ctx, buf.asSlice());
}
@c fn jsLiteElemSetTextContent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = liteGetState(ctx) ?? return jsUndefined();
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE || argc < 1) return jsUndefined();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsUndefined(); defer JS_FreeCString(ctx, ptr);
    while (st.doc.nodes.items[@as(usize, nid)].first_child != NULL_NODE) { st.doc.removeChild(st.doc.nodes.items[@as(usize, nid)].first_child); }
    const text = st.doc.allocString(unsafe { ptr.?[0..slen] }) catch return jsUndefined();
    if (text.len > 0) { const tn = st.doc.createTextNode(text) catch return jsUndefined(); st.doc.appendChild(nid, tn); }
    return jsUndefined();
}
@c fn jsLiteElemGetInnerHtml(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const st = liteGetState(ctx) ?? return jsNewString(ctx, "");
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE) return jsNewString(ctx, "");
    let buf = OwnedBytes.init(st.doc.allocator);
    let child = st.doc.nodes.items[@as(usize, nid)].first_child;
    while (child != NULL_NODE && @as(usize, child) < st.doc.nodes.items.len) {
        liteSerializeNode(st.doc, child, &buf);
        child = st.doc.nodes.items[@as(usize, child)].next_sibling;
    }
    return jsNewString(ctx, buf.asSlice());
}
@c fn jsLiteElemSetInnerHtml(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = liteGetState(ctx) ?? return jsUndefined();
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE || argc < 1) return jsUndefined();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsUndefined(); defer JS_FreeCString(ctx, ptr);
    * = st.doc.setInnerHtml(nid, unsafe { ptr.?[0..slen] }) catch {};
    return jsUndefined();
}
@c fn jsLiteElemGetAttribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = liteGetState(ctx) ?? return jsNull();
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE || argc < 1) return jsNull();
    let slen: usize = 0; const ptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull(); defer JS_FreeCString(ctx, ptr);
    if (val := st.doc.getAttribute(nid, unsafe { ptr.?[0..slen] })) return jsNewString(ctx, val);
    return jsNull();
}
@c fn jsLiteElemSetAttribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = liteGetState(ctx) ?? return jsUndefined();
    const nid = liteGetElemNodeId(ctx, this_val);
    if (nid == NULL_NODE || argc < 2) return jsUndefined();
    let klen: usize = 0; const kptr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
    if (kptr == null) return jsUndefined(); defer JS_FreeCString(ctx, kptr);
    let vlen: usize = 0; const vptr = JS_ToCStringLen2(ctx, &vlen, unsafe { argv[1] }, 0);
    if (vptr == null) return jsUndefined(); defer JS_FreeCString(ctx, vptr);
    const k = st.doc.allocString(unsafe { kptr.?[0..klen] }) catch return jsUndefined();
    const v = st.doc.allocString(unsafe { vptr.?[0..vlen] }) catch return jsUndefined();
    st.doc.setAttribute(nid, k, v);
    return jsUndefined();
}
@c fn jsLiteElemGetBoundingClientRect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const obj = JS_NewObject(ctx);
    const st = liteGetState(ctx) ?? return obj;
    const r = st.layout.getBoundingClientRect(liteGetElemNodeId(ctx, this_val));
    const rx = @as(f64, r.x); const ry = @as(f64, r.y); const rw = @as(f64, r.width); const rh = @as(f64, r.height);
    * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(rx)); * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(ry));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(rw)); * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(rh));
    * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(rx)); * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(ry));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(rx + rw)); * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(ry + rh));
    return obj;
}

/// Mount lightweight `document`, `Element` prototype, and `console.log` onto a QuickJS context.
pub fn mountDomLite(ctx: *JsContext, doc: *Document, layout: *LayoutTree, state: *LiteDomState)! {
    const raw_ctx = ctx.raw_ctx;
    const rt = JS_GetRuntime(raw_ctx);
    const cid = JS_NewClassID(rt, &g_lite_elem_class_id);
    state.doc = doc; state.layout = layout; state.elem_class_id = cid;
    const class_def = JSClassDef{ class_name: "Element", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, cid, &class_def);
    const elem_proto = JS_NewObject(raw_ctx);
    defineGetterSetter(raw_ctx, elem_proto, "tagName", jsLiteElemGetTagName, null);
    defineGetterSetter(raw_ctx, elem_proto, "id", jsLiteElemGetId, jsLiteElemSetId);
    defineGetterSetter(raw_ctx, elem_proto, "textContent", jsLiteElemGetTextContent, jsLiteElemSetTextContent);
    defineGetterSetter(raw_ctx, elem_proto, "innerHTML", jsLiteElemGetInnerHtml, jsLiteElemSetInnerHtml);
    defineMethod(raw_ctx, elem_proto, "getAttribute", jsLiteElemGetAttribute, 1);
    defineMethod(raw_ctx, elem_proto, "setAttribute", jsLiteElemSetAttribute, 2);
    defineMethod(raw_ctx, elem_proto, "getBoundingClientRect", jsLiteElemGetBoundingClientRect, 0);
    JS_SetClassProto(raw_ctx, cid, elem_proto);
    unsafe { JS_SetContextOpaque(raw_ctx, @ptrCast(state)); }
    const global_obj = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global_obj);
    const doc_obj = JS_NewObject(raw_ctx);
    defineMethod(raw_ctx, doc_obj, "querySelector", jsLiteDocQuerySelector, 1);
    defineMethod(raw_ctx, doc_obj, "querySelectorAll", jsLiteDocQuerySelectorAll, 1);
    defineMethod(raw_ctx, doc_obj, "getElementById", jsLiteDocGetElementById, 1);
    defineGetterSetter(raw_ctx, doc_obj, "title", jsLiteDocGetTitle, null);
    defineGetterSetter(raw_ctx, doc_obj, "body", jsLiteDocGetBody, null);
    defineGetterSetter(raw_ctx, doc_obj, "documentElement", jsLiteDocGetDocumentElement, null);
    * = JS_SetPropertyStr(raw_ctx, global_obj, "document", doc_obj);
    const console_obj = JS_NewObject(raw_ctx);
    defineMethod(raw_ctx, console_obj, "log", jsLiteConsoleLog, 1);
    * = JS_SetPropertyStr(raw_ctx, global_obj, "console", console_obj);
}
