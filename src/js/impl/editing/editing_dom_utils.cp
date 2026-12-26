// src/js/impl/editing/editing_dom_utils.cp
// W3C Editing shared DOM primitives, whitespace/visibility/placeholder-BR utilities, and style override state

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_GetPropertyUint32,
    JS_IsFunction, JS_NewArray, JS_NewObject, JS_SetPropertyStr, JS_SetPropertyUint32, JS_TAG_BOOL,
    jsBool, jsInt, jsIsException, jsIsNull, jsIsUndefined, jsNewString, jsNull, jsToBool,
    jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    CssRgba, callGetAttributeExact, callRemoveAttribute, callSetAttribute, collectNodeChildren,
    collectRangeTextNodes, extractStyleAttrPropExact, fbIsTableStructTag, formatCssColorHexLower,
    formatCssColorRgba, freeJSValueList, getActiveEditingRange, getNodeTagLower, getNodeTextLen,
    isAllAsciiWhitespace, isBlockNodeForEditing, isInvisibleWhitespaceTextNode, isNodeEditable,
    parseCssColorRgba, setRangeEndpoints, utf16LenOfUtf8, utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

pub fn findDirectChildIndexForJustify(ctx: *JSContext, parent: JSValue, kids: []const JSValue, node: JSValue): i32 {
    if (!jsIsObj(node)) return -1;
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (jsStrictEq(p, parent)) {
            JS_FreeValue(ctx, p);
            let i: usize = 0;
            while (i < kids.len) : (i += 1) {
                if (jsStrictEq(kids[i], cur)) {
                    JS_FreeValue(ctx, cur);
                    return @as(i32, @intCast(i));
                }
            }
            JS_FreeValue(ctx, cur);
            return -1;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return -1;
}


pub fn isNodeStillConnectedForJustify(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const ic = getPropCStr(ctx, node, "isConnected");
    defer JS_FreeValue(ctx, ic);
    if (!jsIsUndefined(ic)) {
        return jsToBool(ctx, ic);
    }
    const pn = getPropCStr(ctx, node, "parentNode");
    const ok = jsIsObj(pn);
    JS_FreeValue(ctx, pn);
    return ok;
}


pub fn getNodeMaxOffsetForJustify(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObj(node)) return 0;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3 || nt == 4 || nt == 7 || nt == 8) {
        return getPropInt(ctx, node, "length", 0);
    }
    const cn = getPropCStr(ctx, node, "childNodes");
    const len = getPropInt(ctx, cn, "length", 0);
    JS_FreeValue(ctx, cn);
    return len;
}


fn styleOverridePropName(cmd: []const u8): ([*:0]const u8)? {
    if (std.mem.eql(u8, cmd, "bold")) return "override_bold";
    if (std.mem.eql(u8, cmd, "italic")) return "override_italic";
    if (std.mem.eql(u8, cmd, "underline")) return "override_underline";
    if (std.mem.eql(u8, cmd, "strikethrough")) return "override_strikethrough";
    if (std.mem.eql(u8, cmd, "subscript")) return "override_subscript";
    if (std.mem.eql(u8, cmd, "superscript")) return "override_superscript";
    return null;
}


fn appendBoolOverrideOrder(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st) || cmd.len == 0) return;
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    const cur_v = getPropCStr(ctx, st, "override_bool_order");
    if (!jsIsNull(cur_v) && !jsIsUndefined(cur_v) && !jsIsException(cur_v)) {
        if (cur_s := valueToSlice(ctx, cur_v, alloc)) {
            let it = std.mem.splitScalar(u8, cur_s, ',');
            while (tok := it.next()) {
                if (tok.len == 0 || std.mem.eql(u8, tok, cmd)) continue;
                if (out.items.len > 0) out.appendByte(',') catch {};
                out.appendSlice(tok) catch {};
            }
            unsafe { alloc.free(cur_s); }
        }
    }
    JS_FreeValue(ctx, cur_v);
    if (out.items.len > 0) out.appendByte(',') catch {};
    out.appendSlice(cmd) catch {};
    unsafe { * = JS_SetPropertyStr(ctx, st, "override_bool_order", jsNewString(ctx, out.items)); }
}


fn removeBoolOverrideOrder(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st) || cmd.len == 0) return;
    const alloc = std.heap.c_allocator;
    const cur_v = getPropCStr(ctx, st, "override_bool_order");
    defer JS_FreeValue(ctx, cur_v);
    if (jsIsNull(cur_v) || jsIsUndefined(cur_v) || jsIsException(cur_v)) return;
    if (cur_s := valueToSlice(ctx, cur_v, alloc)) {
        let out = OwnedBytes.init(alloc);
        defer out.deinit();
        let it = std.mem.splitScalar(u8, cur_s, ',');
        while (tok := it.next()) {
            if (tok.len == 0 || std.mem.eql(u8, tok, cmd)) continue;
            if (out.items.len > 0) out.appendByte(',') catch {};
            out.appendSlice(tok) catch {};
        }
        unsafe { alloc.free(cur_s); }
        if (out.items.len > 0) {
            unsafe { * = JS_SetPropertyStr(ctx, st, "override_bool_order", jsNewString(ctx, out.items)); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, st, "override_bool_order", jsNull()); }
        }
    }
}


pub fn setStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8, val: bool) {
    if (!jsIsObj(st)) return;
    if (prop := styleOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsBool(val)); }
    }
    if (val) {
        appendBoolOverrideOrder(ctx, st, cmd);
        if (std.mem.eql(u8, cmd, "subscript")) {
            clearStyleOverride(ctx, st, "superscript");
        } else if (std.mem.eql(u8, cmd, "superscript")) {
            clearStyleOverride(ctx, st, "subscript");
        }
    } else {
        removeBoolOverrideOrder(ctx, st, cmd);
    }
}


pub fn clearStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := styleOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNull()); }
    }
    removeBoolOverrideOrder(ctx, st, cmd);
    if (std.mem.eql(u8, cmd, "bold")) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "override_bold_explicit", jsNull()); }
    }
}


pub fn getStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8): bool? {
    if (!jsIsObj(st)) return null;
    const prop = styleOverridePropName(cmd) orelse return null;
    const v = getPropCStr(ctx, st, prop);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_BOOL) {
        return jsToBool(ctx, v);
    }
    return null;
}


fn valueOverridePropName(cmd: []const u8): ([*:0]const u8)? {
    if (std.mem.eql(u8, cmd, "fontname")) return "override_fontname";
    if (std.mem.eql(u8, cmd, "fontsize")) return "override_fontsize";
    if (std.mem.eql(u8, cmd, "forecolor")) return "override_forecolor";
    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) return "override_backcolor";
    if (std.mem.eql(u8, cmd, "createlink")) return "override_createlink";
    return null;
}


pub fn setValueOverride(ctx: *JSContext, st: JSValue, cmd: []const u8, val: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := valueOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNewString(ctx, val)); }
    }
}


pub fn clearValueOverride(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := valueOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNull()); }
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "override_fontsize_inner", jsNull()); }
    }
}


pub fn clearAllValueOverrides(ctx: *JSContext, st: JSValue) {
    if (!jsIsObj(st)) return;
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_fontname", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_fontsize", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_fontsize_inner", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_forecolor", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_backcolor", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_createlink", jsNull());
    }
}


pub fn clearAllStyleOverrides(ctx: *JSContext, st: JSValue) {
    if (!jsIsObj(st)) return;
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_bold", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_bold_explicit", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_italic", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_underline", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_strikethrough", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_subscript", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_superscript", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_bool_order", jsNull());
    }
}


pub fn hasAnyBoolStyleOverride(ctx: *JSContext, st: JSValue): bool {
    if (!jsIsObj(st)) return false;
    return getStyleOverride(ctx, st, "bold") != null ||
        getStyleOverride(ctx, st, "italic") != null ||
        getStyleOverride(ctx, st, "underline") != null ||
        getStyleOverride(ctx, st, "strikethrough") != null ||
        getStyleOverride(ctx, st, "subscript") != null ||
        getStyleOverride(ctx, st, "superscript") != null;
}


pub fn isOverridePropActive(ctx: *JSContext, st: JSValue, prop: [*:0]const u8): bool {
    const v = getPropCStr(ctx, st, prop);
    const active = !jsIsNull(v) && !jsIsUndefined(v) && !jsIsException(v);
    JS_FreeValue(ctx, v);
    return active;
}


fn hasAnyValueOverride(ctx: *JSContext, st: JSValue): bool {
    if (!jsIsObj(st)) return false;
    return isOverridePropActive(ctx, st, "override_fontname") ||
        isOverridePropActive(ctx, st, "override_fontsize") ||
        isOverridePropActive(ctx, st, "override_fontsize_inner") ||
        isOverridePropActive(ctx, st, "override_forecolor") ||
        isOverridePropActive(ctx, st, "override_backcolor") ||
        isOverridePropActive(ctx, st, "override_createlink");
}


pub fn hasAnyActiveOverride(ctx: *JSContext, st: JSValue): bool {
    return hasAnyBoolStyleOverride(ctx, st) || hasAnyValueOverride(ctx, st);
}


pub fn refreshOverrideRangeIfActive(ctx: *JSContext, this_val: JSValue, st: JSValue, fallback_range: JSValue) {
    if (!jsIsObj(st)) return;
    const cur_range = getActiveEditingRange(ctx, this_val);
    if (jsIsObj(cur_range)) {
        recordOverrideRange(ctx, st, cur_range);
        JS_FreeValue(ctx, cur_range);
    } else {
        JS_FreeValue(ctx, cur_range);
        recordOverrideRange(ctx, st, fallback_range);
    }
}


fn isTrailingRedundantBrInBlock(ctx: *JSContext, br_node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!itOnlyEmptyInlineAfter(ctx, br_node, host, alloc)) return false;
    let anc = getPropCStr(ctx, br_node, "parentNode");
    let g: usize = 0;
    while (jsIsObj(anc) && g < 16) : (g += 1) {
        if ((jsIsObj(host) && jsStrictEq(anc, host)) || isBlockNodeForEditing(ctx, anc)) {
            break;
        }
        if (!itOnlyEmptyInlineAfter(ctx, anc, host, alloc)) {
            JS_FreeValue(ctx, anc);
            return false;
        }
        const up = getPropCStr(ctx, anc, "parentNode");
        JS_FreeValue(ctx, anc);
        anc = up;
    }
    JS_FreeValue(ctx, anc);
    return true;
}


pub fn removeTrailingRedundantBrAfterNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && (!jsIsObj(host) || !jsStrictEq(cur, host)) && g < 16) : (g += 1) {
        const ns = getPropCStr(ctx, cur, "nextSibling");
        if (jsIsObj(ns)) {
            if (getPropInt(ctx, ns, "nodeType", 0) == 1) {
                const ntag = getNodeTagLower(ctx, ns, alloc);
                const is_br = std.mem.eql(u8, ntag, "br");
                if (ntag.len > 0) unsafe { alloc.free(ntag); }
                if (is_br && isTrailingRedundantBrInBlock(ctx, ns, host, alloc)) {
                    const p_ns = getPropCStr(ctx, ns, "parentNode");
                    if (jsIsObj(p_ns)) delRemoveChild(ctx, p_ns, ns);
                    JS_FreeValue(ctx, p_ns);
                }
            }
            JS_FreeValue(ctx, ns);
            break;
        }
        JS_FreeValue(ctx, ns);
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p) || (jsIsObj(host) && jsStrictEq(p, host)) || isBlockNodeForEditing(ctx, p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
}


pub fn recordOverrideRange(ctx: *JSContext, st: JSValue, range: JSValue) {
    if (!jsIsObj(st) || !jsIsObj(range)) return;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_sc", sc);
        * = JS_SetPropertyStr(ctx, st, "override_ec", ec);
        * = JS_SetPropertyStr(ctx, st, "override_so", jsInt(so));
        * = JS_SetPropertyStr(ctx, st, "override_eo", jsInt(eo));
    }
}


pub fn syncOverridesWithRange(ctx: *JSContext, st: JSValue, range: JSValue) {
    if (!jsIsObj(st) || !jsIsObj(range)) return;
    const prev_sc = getPropCStr(ctx, st, "override_sc");
    const prev_ec = getPropCStr(ctx, st, "override_ec");
    defer JS_FreeValue(ctx, prev_sc);
    defer JS_FreeValue(ctx, prev_ec);
    if (!jsIsObj(prev_sc) || !jsIsObj(prev_ec)) return;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    const prev_so = getPropInt(ctx, st, "override_so", -1);
    const prev_eo = getPropInt(ctx, st, "override_eo", -1);
    if (!jsStrictEq(sc, prev_sc) || !jsStrictEq(ec, prev_ec) || so != prev_so || eo != prev_eo) {
        clearAllStyleOverrides(ctx, st);
        clearAllValueOverrides(ctx, st);
        unsafe {
            * = JS_SetPropertyStr(ctx, st, "override_sc", jsNull());
            * = JS_SetPropertyStr(ctx, st, "override_ec", jsNull());
        }
    }
}


pub fn rangeHasEditableTextNodes(ctx: *JSContext, range: JSValue): bool {
    if (!jsIsObj(range)) return false;
    let texts = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
        return true;
    }
    return false;
}


pub fn getValueOverrideSlice(ctx: *JSContext, st: JSValue, cmd: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(st)) return null;
    const prop = valueOverridePropName(cmd) orelse return null;
    const v = getPropCStr(ctx, st, prop);
    defer JS_FreeValue(ctx, v);
    if (!jsIsObj(v) && !jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := valueToSlice(ctx, v, alloc)) {
            if (s.len > 0) return s;
            unsafe { alloc.free(s); }
        }
    }
    return null;
}


pub fn getInnerFontSizeOverrideSlice(ctx: *JSContext, st: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(st)) return null;
    const v = getPropCStr(ctx, st, "override_fontsize_inner");
    defer JS_FreeValue(ctx, v);
    if (!jsIsObj(v) && !jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := valueToSlice(ctx, v, alloc)) {
            if (s.len > 0) return s;
            unsafe { alloc.free(s); }
        }
    }
    return null;
}


pub fn elemAttrCount(ctx: *JSContext, elem: JSValue): i32 {
    const attrs = getPropCStr(ctx, elem, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return 0;
    return getPropInt(ctx, attrs, "length", 0);
}


pub fn fbIsCellOrLiTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "li");
}


pub fn fbCollectCellsRecursive(ctx: *JSContext, node: JSValue, out: *ManagedVec<JSValue>, alloc: std.mem.Allocator) {
    if (!jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_cell = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
    const is_tbl = fbIsTableStructTag(tag);
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (is_cell) {
        out.push(JS_DupValue(ctx, node)) catch {};
        return;
    }
    if (!is_tbl) return;
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        fbCollectCellsRecursive(ctx, kids.items[i], out, alloc);
    }
}


pub fn fbNodeHasVisibleContent(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const nv = getPropCStr(ctx, node, "nodeValue");
        defer JS_FreeValue(ctx, nv);
        if (s := valueToSlice(ctx, nv, alloc)) {
            defer unsafe { alloc.free(s); }
            return !isAllAsciiWhitespace(s);
        }
        return false;
    }
    if (nt != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_void = std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "input");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (is_void) return true;
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (fbNodeHasVisibleContent(ctx, kids.items[i], alloc)) return true;
    }
    return false;
}


pub fn fbCreateElem(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, tag_name: []const u8): JSValue {
    const tj = jsNewString(ctx, tag_name);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    return el;
}


pub fn fbInsertBefore(ctx: *JSContext, parent: JSValue, child: JSValue, ref_node: JSValue) {
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ins_fn)) return;
    let ia: [2]JSValue = [child, ref_node];
    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
}


pub fn fbMoveAllChildren(ctx: *JSContext, src: JSValue, dst: JSValue) {
    const app_fn = getPropCStr(ctx, dst, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (!JS_IsFunction(ctx, app_fn)) return;
    while (true) {
        const fc = getPropCStr(ctx, src, "firstChild");
        if (!jsIsObj(fc)) {
            JS_FreeValue(ctx, fc);
            break;
        }
        let aa: [1]JSValue = [fc];
        const ar = unsafe { JS_Call(ctx, app_fn, dst, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, fc);
    }
}


pub fn rfCloneShallowWithoutId(ctx: *JSContext, elem: JSValue): JSValue {
    const clone_fn = getPropCStr(ctx, elem, "cloneNode");
    defer JS_FreeValue(ctx, clone_fn);
    if (!JS_IsFunction(ctx, clone_fn)) return jsNull();
    let ca: [1]JSValue = [jsBool(false)];
    const cloned = unsafe { JS_Call(ctx, clone_fn, elem, 1, @ptrCast(&ca[0])) };
    if (jsIsException(cloned)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    if (jsIsObj(cloned)) {
        callRemoveAttribute(ctx, cloned, "id");
    }
    return cloned;
}


pub fn rfSplitParentAroundNode(ctx: *JSContext, node: JSValue) {
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const gp = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let sibs = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &sibs);
    collectNodeChildren(ctx, parent, &sibs);

    let idx_opt: usize? = null;
    let i: usize = 0;
    while (i < sibs.items.len) : (i += 1) {
        if (jsStrictEq(sibs.items[i], node)) {
            idx_opt = i;
            break;
        }
    }
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else return;

    if (idx == 0 && sibs.items.len == 1) {
        fbInsertBefore(ctx, gp, node, parent);
        delRemoveChild(ctx, gp, parent);
        return;
    }
    if (idx == 0) {
        fbInsertBefore(ctx, gp, node, parent);
        return;
    }
    if (idx + 1 == sibs.items.len) {
        const p_next = getPropCStr(ctx, parent, "nextSibling");
        defer JS_FreeValue(ctx, p_next);
        fbInsertBefore(ctx, gp, node, p_next);
        return;
    }

    // Both left and right siblings exist: keep left in parent, move node out, clone parent (without id) for right
    const p_next = getPropCStr(ctx, parent, "nextSibling");
    defer JS_FreeValue(ctx, p_next);
    fbInsertBefore(ctx, gp, node, p_next);
    const right_clone = rfCloneShallowWithoutId(ctx, parent);
    if (jsIsObj(right_clone)) {
        let r: usize = idx + 1;
        while (r < sibs.items.len) : (r += 1) {
            delAppendChild(ctx, right_clone, sibs.items[r]);
        }
        fbInsertBefore(ctx, gp, right_clone, p_next);
        JS_FreeValue(ctx, right_clone);
    }
}


pub fn rfNodeContainsAny(ctx: *JSContext, root: JSValue, nodes: []const JSValue): bool {
    let i: usize = 0;
    while (i < nodes.len) : (i += 1) {
        let cur = JS_DupValue(ctx, nodes[i]);
        let guard: usize = 0;
        while (jsIsObj(cur) && guard < 128) : (guard += 1) {
            if (jsStrictEq(cur, root)) {
                JS_FreeValue(ctx, cur);
                return true;
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    return false;
}


pub fn outdentExtractStyleColor(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): []u8 {
    return extractStyleAttrPropExact(ctx, elem, "color", alloc) orelse [];
}

pub fn outdentWrapLiChildrenWithColor(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    li: JSValue,
    color_val: []const u8,
    style_with_css: bool,
    alloc: std.mem.Allocator,
) {
    if (color_val.len == 0 || !jsIsObj(li)) return;
    let c_opt: CssRgba? = parseCssColorRgba(color_val);
    let wrapper = jsNull();
    if (style_with_css) {
        wrapper = fbCreateElem(ctx, doc, ce_fn, "span");
        if (jsIsObj(wrapper)) {
            if (c := c_opt) {
                const rgb_s = formatCssColorRgba(&c, alloc);
                defer if (rgb_s.len > 0) unsafe { alloc.free(rgb_s); }
                const st_s = unsafe { std.fmt.allocPrint(alloc, "color:{s}", .{rgb_s}) } catch [];
                defer if (st_s.len > 0) unsafe { alloc.free(st_s); }
                if (st_s.len > 0) callSetAttribute(ctx, wrapper, "style", st_s);
            } else {
                const st_s = unsafe { std.fmt.allocPrint(alloc, "color:{s}", .{color_val}) } catch [];
                defer if (st_s.len > 0) unsafe { alloc.free(st_s); }
                if (st_s.len > 0) callSetAttribute(ctx, wrapper, "style", st_s);
            }
        }
    } else {
        wrapper = fbCreateElem(ctx, doc, ce_fn, "font");
        if (jsIsObj(wrapper)) {
            if (c := c_opt) {
                const hex_s = formatCssColorHexLower(&c, alloc);
                defer if (hex_s.len > 0) unsafe { alloc.free(hex_s); }
                if (hex_s.len > 0) callSetAttribute(ctx, wrapper, "color", hex_s);
            } else {
                callSetAttribute(ctx, wrapper, "color", color_val);
            }
        }
    }
    if (!jsIsObj(wrapper)) return;
    defer JS_FreeValue(ctx, wrapper);
    fbMoveAllChildren(ctx, li, wrapper);
    delAppendChild(ctx, li, wrapper);
}


pub fn listIsInSubtree(ctx: *JSContext, root: JSValue, node: JSValue): bool {
    if (!jsIsObj(root) || !jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 128) : (g += 1) {
        if (jsStrictEq(cur, root)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn listFindNearestAncestorLi(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_li = std.mem.eql(u8, tag, "li");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_li) return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn callRangeDeleteContents(ctx: *JSContext, range: JSValue) {
    const dc = getPropCStr(ctx, range, "deleteContents");
    defer JS_FreeValue(ctx, dc);
    if (JS_IsFunction(ctx, dc)) {
        let d: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, dc, range, 0, @ptrCast(&d[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}


pub fn delRemoveChild(ctx: *JSContext, parent: JSValue, child: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const rem_fn = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        let ra: [1]JSValue = [child];
        const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}


pub fn delAppendChild(ctx: *JSContext, parent: JSValue, child: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const app_fn = getPropCStr(ctx, parent, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, app_fn)) {
        let aa: [1]JSValue = [child];
        const ar = unsafe { JS_Call(ctx, app_fn, parent, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
}


pub fn delGetChildCount(ctx: *JSContext, parent: JSValue): i32 {
    if (!jsIsObj(parent)) return 0;
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return 0;
    return getPropInt(ctx, cn, "length", 0);
}


pub fn delGetChildAt(ctx: *JSContext, parent: JSValue, idx: i32): JSValue {
    if (!jsIsObj(parent) || idx < 0) return jsNull();
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return jsNull();
    const len = getPropInt(ctx, cn, "length", 0);
    if (idx >= len) return jsNull();
    return unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(idx))) };
}


pub fn delGetIndexInParent(ctx: *JSContext, node: JSValue, parent: JSValue): i32 {
    if (!jsIsObj(node) || !jsIsObj(parent)) return 0;
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return 0;
    const len = getPropInt(ctx, cn, "length", 0);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const ch = unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(i))) };
        const eq = jsStrictEq(ch, node);
        JS_FreeValue(ctx, ch);
        if (eq) return i;
    }
    return 0;
}


pub fn delInsertBefore(ctx: *JSContext, parent: JSValue, child: JSValue, ref_node: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ins_fn);
    if (JS_IsFunction(ctx, ins_fn)) {
        let ia: [2]JSValue = [child, ref_node];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }
}


pub fn delHasAttr(ctx: *JSContext, elem: JSValue, attr_name: []const u8): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const has_fn = getPropCStr(ctx, elem, "hasAttribute");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const aj = jsNewString(ctx, attr_name);
    let args: [1]JSValue = [aj];
    const rv = unsafe { JS_Call(ctx, has_fn, elem, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, aj);
    if (jsIsException(rv)) {
        * = JS_GetException(ctx);
        return false;
    }
    const res = jsToBool(ctx, rv);
    JS_FreeValue(ctx, rv);
    return res;
}


pub fn delIsVoidLeafTag(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "wbr") ||
        std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "meter") ||
        std.mem.eql(u8, tag, "progress") || std.mem.eql(u8, tag, "video"))
    {
        return true;
    }
    if (std.mem.eql(u8, tag, "audio")) {
        return delHasAttr(ctx, node, "controls");
    }
    if (std.mem.eql(u8, tag, "object")) {
        if (dv := callGetAttributeExact(ctx, node, "data", alloc)) {
            defer unsafe { alloc.free(dv); }
            return std.mem.trim(u8, dv, " \t\r\n").len > 0;
        }
        return false;
    }
    return false;
}


pub fn delIsBrNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "br");
}


pub fn delIsTableBoundaryElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") || std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "table");
}


pub fn delIsSkippableTextNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (getNodeTextLen(ctx, node) == 0) return true;
    if (lbGetWhiteSpaceMode(ctx, node, alloc) == 1) return false;
    const tv = getPropCStr(ctx, node, "data");
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv)) return false;
    let is_ws = false;
    if (ts := valueToSlice(ctx, tv, alloc)) {
        let all_ws = true;
        let wi: usize = 0;
        while (wi < ts.len) : (wi += 1) {
            const ch = ts[wi];
            if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
                all_ws = false;
                break;
            }
        }
        is_ws = all_ws;
        unsafe { alloc.free(ts); }
    }
    return is_ws;
}


pub fn delIsAncestorOrSelf(ctx: *JSContext, anc: JSValue, node: JSValue): bool {
    if (!jsIsObj(anc) || !jsIsObj(node)) return false;
    let cur = unsafe { JS_DupValue(ctx, node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsStrictEq(cur, anc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn itIsAsciiSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}


fn itNodeHasVisibleContent(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 16) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        let s: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (sv := valueToSlice(ctx, dv, alloc)) s = sv;
        }
        JS_FreeValue(ctx, dv);
        defer if (s.len > 0) unsafe { alloc.free(s); }
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            if (!itIsAsciiSpace(s[i])) return true;
        }
        return false;
    }
    if (nt == 1) {
        const tag = getNodeTagLower(ctx, node, alloc);
        defer if (tag.len > 0) unsafe { alloc.free(tag); }
        if (std.mem.eql(u8, tag, "br")) return false;
        if (delIsVoidLeafTag(ctx, node, alloc)) return true;
        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (itNodeHasVisibleContent(ctx, kids.items[i], alloc, depth + 1)) return true;
        }
        return false;
    }
    return false;
}


pub fn itHasVisibleBeforeInBlock(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        const cur_p = getPropCStr(ctx, cur, "parentNode");
        const cur_is_fg_item = jsIsObj(cur_p) && ipIsFlexOrGridDisplay(ctx, cur_p, alloc);
        JS_FreeValue(ctx, cur_p);
        if (cur_is_fg_item) break;
        let sib = getPropCStr(ctx, cur, "previousSibling");
        let guard: usize = 0;
        while (jsIsObj(sib) && guard < 256) : (guard += 1) {
            if (getPropInt(ctx, sib, "nodeType", 0) == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                const tag = getNodeTagLower(ctx, sib, alloc);
                const is_br = std.mem.eql(u8, tag, "br");
                if (tag.len > 0) unsafe { alloc.free(tag); }
                if (is_br) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            if (itNodeHasVisibleContent(ctx, sib, alloc, 0)) {
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const prev = getPropCStr(ctx, sib, "previousSibling");
            JS_FreeValue(ctx, sib);
            sib = prev;
        }
        JS_FreeValue(ctx, sib);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
        if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host)) || isBlockNodeForEditing(ctx, cur) || ipIsFlexOrGridDisplay(ctx, cur, alloc)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn itHasVisibleAfterInBlock(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        const cur_p = getPropCStr(ctx, cur, "parentNode");
        const cur_is_fg_item = jsIsObj(cur_p) && ipIsFlexOrGridDisplay(ctx, cur_p, alloc);
        JS_FreeValue(ctx, cur_p);
        if (cur_is_fg_item) break;
        let sib = getPropCStr(ctx, cur, "nextSibling");
        let guard: usize = 0;
        while (jsIsObj(sib) && guard < 256) : (guard += 1) {
            if (getPropInt(ctx, sib, "nodeType", 0) == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                const tag = getNodeTagLower(ctx, sib, alloc);
                const is_br = std.mem.eql(u8, tag, "br");
                if (tag.len > 0) unsafe { alloc.free(tag); }
                if (is_br) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            if (itNodeHasVisibleContent(ctx, sib, alloc, 0)) {
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const nxt = getPropCStr(ctx, sib, "nextSibling");
            JS_FreeValue(ctx, sib);
            sib = nxt;
        }
        JS_FreeValue(ctx, sib);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
        if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host)) || isBlockNodeForEditing(ctx, cur) || ipIsFlexOrGridDisplay(ctx, cur, alloc)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn itCountCollapsedSpaces(s: []const u8, has_nbsp: *bool): usize {
    let cnt: usize = 0;
    let prev_ascii = false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == ' ') {
            if (!prev_ascii) {
                cnt += 1;
                prev_ascii = true;
            }
            i += 1;
        } else if (i + 1 < s.len && s[i] == 0xC2 && s[i + 1] == 0xA0) {
            cnt += 1;
            prev_ascii = false;
            has_nbsp.* = true;
            i += 2;
        } else {
            prev_ascii = false;
            i += 1;
        }
    }
    return cnt;
}


pub fn itIsAllAsciiSpaces(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] != ' ') return false;
    }
    return true;
}


pub fn itHasTrailingSpaceOrNbsp(buf: []const u8, pos: usize): bool {
    if (pos > 0 && buf[pos - 1] == ' ') return true;
    if (pos >= 2 && buf[pos - 2] == 0xC2 && buf[pos - 1] == 0xA0) return true;
    return false;
}


pub fn itHasLeadingSpaceOrNbsp(buf: []const u8, pos: usize): bool {
    if (pos < buf.len && buf[pos] == ' ') return true;
    if (pos + 1 < buf.len && buf[pos] == 0xC2 && buf[pos + 1] == 0xA0) return true;
    return false;
}


pub fn ipIsFlexOrGridDisplay(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const st_obj = getPropCStr(ctx, node, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (jsIsObj(st_obj)) {
        const dv = getPropCStr(ctx, st_obj, "display");
        defer JS_FreeValue(ctx, dv);
        if (ds := valueToLowerSlice(ctx, dv, alloc)) {
            const tr = std.mem.trim(u8, ds, " \t\r\n");
            const is_fg = std.mem.eql(u8, tr, "flex") || std.mem.eql(u8, tr, "inline-flex") ||
                std.mem.eql(u8, tr, "grid") || std.mem.eql(u8, tr, "inline-grid");
            unsafe { alloc.free(ds); }
            return is_fg;
        }
    }
    return false;
}


fn ipIsDisplayContents(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const st_obj = getPropCStr(ctx, node, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (jsIsObj(st_obj)) {
        const dv = getPropCStr(ctx, st_obj, "display");
        defer JS_FreeValue(ctx, dv);
        if (ds := valueToLowerSlice(ctx, dv, alloc)) {
            const tr = std.mem.trim(u8, ds, " \t\r\n");
            const is_c = std.mem.eql(u8, tr, "contents");
            unsafe { alloc.free(ds); }
            return is_c;
        }
    }
    return false;
}


pub fn ipFindEnclosingFlexOrGridContainer(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(node)) return jsNull();
    let cur = getPropCStr(ctx, node, "parentNode");
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (ipIsFlexOrGridDisplay(ctx, cur, alloc)) {
            return cur;
        }
        if ((jsIsObj(host) && jsStrictEq(cur, host)) || !ipIsDisplayContents(ctx, cur, alloc)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        const nxt = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn ipFindAdjacentFlexOrGridItem(ctx: *JSContext, item: JSValue, fg_container: JSValue, is_next: bool, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(item) || !jsIsObj(fg_container)) return jsNull();
    let walk = unsafe { JS_DupValue(ctx, item) };
    let sib = jsNull();
    let cguard: usize = 0;
    while (jsIsObj(walk) && cguard < 32) : (cguard += 1) {
        let s = getPropCStr(ctx, walk, if (is_next) "nextSibling" else "previousSibling");
        let sguard: usize = 0;
        while (jsIsObj(s) && sguard < 64) : (sguard += 1) {
            const snt = getPropInt(ctx, s, "nodeType", 0);
            if (snt == 8 || (snt == 3 && delIsSkippableTextNode(ctx, s, alloc))) {
                const sn = getPropCStr(ctx, s, if (is_next) "nextSibling" else "previousSibling");
                JS_FreeValue(ctx, s);
                s = sn;
                continue;
            }
            break;
        }
        if (jsIsObj(s)) {
            sib = s;
            break;
        }
        JS_FreeValue(ctx, s);
        const wp = getPropCStr(ctx, walk, "parentNode");
        JS_FreeValue(ctx, walk);
        walk = wp;
        if (!jsIsObj(walk) || jsStrictEq(walk, fg_container) || !ipIsDisplayContents(ctx, walk, alloc)) {
            break;
        }
    }
    JS_FreeValue(ctx, walk);
    if (!jsIsObj(sib)) return sib;

    let dguard: usize = 0;
    while (jsIsObj(sib) && ipIsDisplayContents(ctx, sib, alloc) && dguard < 32) : (dguard += 1) {
        let ch = getPropCStr(ctx, sib, if (is_next) "firstChild" else "lastChild");
        let kguard: usize = 0;
        while (jsIsObj(ch) && kguard < 64) : (kguard += 1) {
            const cnt = getPropInt(ctx, ch, "nodeType", 0);
            if (cnt == 8 || (cnt == 3 && delIsSkippableTextNode(ctx, ch, alloc))) {
                const cn = getPropCStr(ctx, ch, if (is_next) "nextSibling" else "previousSibling");
                JS_FreeValue(ctx, ch);
                ch = cn;
                continue;
            }
            break;
        }
        if (jsIsObj(ch) &&
            getPropInt(ctx, ch, "nodeType", 0) == 1 &&
            isNodeEditable(ctx, ch) &&
            !delIsTableBoundaryElem(ctx, ch, alloc) &&
            !delIsVoidLeafTag(ctx, ch, alloc))
        {
            JS_FreeValue(ctx, sib);
            sib = ch;
            continue;
        }
        JS_FreeValue(ctx, ch);
        break;
    }
    return sib;
}


fn isPrunableEmptyInlineTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "b") ||
        std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") ||
        std.mem.eql(u8, tag, "del") ||
        std.mem.eql(u8, tag, "ins") ||
        std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "a") ||
        std.mem.eql(u8, tag, "small") ||
        std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "code") ||
        std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "samp") ||
        std.mem.eql(u8, tag, "var") ||
        std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "abbr") ||
        std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "mark") ||
        std.mem.eql(u8, tag, "tt");
}


pub fn isElemEmptyOrEmptyTextOnly(ctx: *JSContext, elem: JSValue): bool {
    let c = getPropCStr(ctx, elem, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(c) && guard < 128) : (guard += 1) {
        if (getPropInt(ctx, c, "nodeType", 0) != 3 || getNodeTextLen(ctx, c) != 0) {
            JS_FreeValue(ctx, c);
            return false;
        }
        const next = getPropCStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = next;
    }
    const reached_end = !jsIsObj(c);
    JS_FreeValue(ctx, c);
    return reached_end;
}


fn pruneEmptyInlineSubtreeDepth(
    ctx: *JSContext,
    range: JSValue,
    container: JSValue,
    skip_node: JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (!jsIsObj(container) || depth > 64) return;
    if (getPropInt(ctx, container, "nodeType", 0) != 1) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (!jsIsObj(ch)) continue;
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        pruneEmptyInlineSubtreeDepth(ctx, range, ch, skip_node, alloc, depth + 1);
        if (jsIsObj(skip_node) && delIsAncestorOrSelf(ctx, ch, skip_node)) continue;
        const ctag = getNodeTagLower(ctx, ch, alloc);
        const is_inline = isPrunableEmptyInlineTag(ctag);
        if (ctag.len > 0) unsafe { alloc.free(ctag); }
        if (!is_inline) continue;
        if (ipIsFlexOrGridDisplay(ctx, container, alloc)) continue;
        if (!isElemEmptyOrEmptyTextOnly(ctx, ch)) continue;
        if (jsIsObj(range)) {
            const cur_sc = getPropCStr(ctx, range, "startContainer");
            const cur_ec = getPropCStr(ctx, range, "endContainer");
            const cur_so = getPropInt(ctx, range, "startOffset", 0);
            const cur_eo = getPropInt(ctx, range, "endOffset", 0);
            const sc_in_ch = delIsAncestorOrSelf(ctx, ch, cur_sc);
            const ec_in_ch = delIsAncestorOrSelf(ctx, ch, cur_ec);
            const idx = delGetIndexInParent(ctx, ch, container);
            let new_sc = cur_sc;
            let new_ec = cur_ec;
            let new_so = cur_so;
            let new_eo = cur_eo;
            let upd_range = false;
            if (sc_in_ch) {
                JS_FreeValue(ctx, new_sc);
                new_sc = JS_DupValue(ctx, container);
                new_so = idx;
                upd_range = true;
            } else if (jsStrictEq(cur_sc, container) && cur_so > idx) {
                new_so = cur_so - 1;
                upd_range = true;
            }
            if (ec_in_ch) {
                JS_FreeValue(ctx, new_ec);
                new_ec = JS_DupValue(ctx, container);
                new_eo = idx;
                upd_range = true;
            } else if (jsStrictEq(cur_ec, container) && cur_eo > idx) {
                new_eo = cur_eo - 1;
                upd_range = true;
            }
            if (upd_range) {
                setRangeEndpoints(ctx, range, new_sc, new_so, new_ec, new_eo);
            }
            JS_FreeValue(ctx, new_sc);
            JS_FreeValue(ctx, new_ec);
        }
        delRemoveChild(ctx, container, ch);
    }
}


pub fn pruneEmptyInlineSubtree(
    ctx: *JSContext,
    range: JSValue,
    container: JSValue,
    skip_node: JSValue,
    alloc: std.mem.Allocator,
) {
    pruneEmptyInlineSubtreeDepth(ctx, range, container, skip_node, alloc, 0);
}


pub fn ipFindLeadingInlineText(ctx: *JSContext, start_el: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(start_el) || getPropInt(ctx, start_el, "nodeType", 0) != 1) return jsNull();
    if (!lbIsStyleInlineCandidate(ctx, start_el, host, alloc)) return jsNull();
    let cur = JS_DupValue(ctx, start_el);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 32) : (g += 1) {
        const fc = getPropCStr(ctx, cur, "firstChild");
        JS_FreeValue(ctx, cur);
        if (!jsIsObj(fc)) {
            JS_FreeValue(ctx, fc);
            return jsNull();
        }
        const nt = getPropInt(ctx, fc, "nodeType", 0);
        if (nt == 3) {
            if (isNodeEditable(ctx, fc) && getNodeTextLen(ctx, fc) > 0) {
                return fc;
            }
            JS_FreeValue(ctx, fc);
            return jsNull();
        }
        if (nt == 1 && lbIsStyleInlineCandidate(ctx, fc, host, alloc)) {
            cur = fc;
            continue;
        }
        JS_FreeValue(ctx, fc);
        return jsNull();
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn itIsFlexOrGridItem(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (jsIsObj(host) && jsStrictEq(node, host)) return false;
    const fg = ipFindEnclosingFlexOrGridContainer(ctx, node, host, alloc);
    const res = jsIsObj(fg);
    JS_FreeValue(ctx, fg);
    return res;
}


fn itFirstNonEmptyTextForward(ctx: *JSContext, start_node: JSValue, host: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, start_node);
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 128) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        const nt = getPropInt(ctx, cur, "nodeType", 0);
        if (nt == 3 && getNodeTextLen(ctx, cur) > 0) {
            return cur;
        }
        if (nt == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_replaced = std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "br") ||
                std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "input") ||
                std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "audio") ||
                std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "iframe") ||
                std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "embed") ||
                std.mem.eql(u8, tag, "svg");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_replaced) {
                JS_FreeValue(ctx, cur);
                return jsNull();
            }
            const fc = getPropCStr(ctx, cur, "firstChild");
            if (jsIsObj(fc)) {
                JS_FreeValue(ctx, cur);
                cur = fc;
                continue;
            }
            JS_FreeValue(ctx, fc);
        }
        // Advance to nextSibling or ancestor's nextSibling
        let next = getPropCStr(ctx, cur, "nextSibling");
        while (!jsIsObj(next)) {
            JS_FreeValue(ctx, next);
            const p = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = p;
            if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host))) {
                JS_FreeValue(ctx, cur);
                return jsNull();
            }
            next = getPropCStr(ctx, cur, "nextSibling");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn itFirstTextAtRangeStart(ctx: *JSContext, sc: JSValue, so: i32, host: JSValue): JSValue {
    if (!jsIsObj(sc)) return jsNull();
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    if (nt == 3) {
        const tlen = getNodeTextLen(ctx, sc);
        if (so < tlen) return JS_DupValue(ctx, sc);
        // Selection starts at end of this text node; advance to next node in doc order
        let next = getPropCStr(ctx, sc, "nextSibling");
        let cur = JS_DupValue(ctx, sc);
        while (!jsIsObj(next)) {
            JS_FreeValue(ctx, next);
            const p = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = p;
            if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host))) {
                JS_FreeValue(ctx, cur);
                return jsNull();
            }
            next = getPropCStr(ctx, cur, "nextSibling");
        }
        JS_FreeValue(ctx, cur);
        const res = itFirstNonEmptyTextForward(ctx, next, host);
        JS_FreeValue(ctx, next);
        return res;
    }
    if (nt == 1) {
        const ch = delGetChildAt(ctx, sc, so);
        if (jsIsObj(ch)) {
            const res = itFirstNonEmptyTextForward(ctx, ch, host);
            JS_FreeValue(ctx, ch);
            return res;
        }
        JS_FreeValue(ctx, ch);
    }
    return jsNull();
}


fn itStyleValIsNonZero(ctx: *JSContext, st_obj: JSValue, prop: [*:0]const u8, alloc: std.mem.Allocator): bool {
    const v = getPropCStr(ctx, st_obj, prop);
    defer JS_FreeValue(ctx, v);
    if (s := valueToLowerSlice(ctx, v, alloc)) {
        defer unsafe { alloc.free(s); }
        const tr = std.mem.trim(u8, s, " \t\r\n");
        if (tr.len == 0 || std.mem.eql(u8, tr, "0") || std.mem.eql(u8, tr, "0px") || std.mem.eql(u8, tr, "none")) {
            return false;
        }
        return true;
    }
    return false;
}


pub fn itInlineElemHasVisibleBoxStyle(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const st_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (!jsIsObj(st_obj)) return false;
    return itStyleValIsNonZero(ctx, st_obj, "padding", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "paddingTop", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "paddingRight", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "paddingBottom", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "paddingLeft", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "border", alloc) ||
        itStyleValIsNonZero(ctx, st_obj, "borderWidth", alloc);
}


pub fn itOnlyEmptyInlineAfter(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let sib = getPropCStr(ctx, node, "nextSibling");
    let guard: usize = 0;
    while (jsIsObj(sib) && guard < 128) : (guard += 1) {
        const nt = getPropInt(ctx, sib, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, sib) > 0) {
                JS_FreeValue(ctx, sib);
                return false;
            }
        } else if (nt == 1) {
            if (isBlockNodeForEditing(ctx, sib)) {
                JS_FreeValue(ctx, sib);
                return false;
            }
            const tag = getNodeTagLower(ctx, sib, alloc);
            const is_br = std.mem.eql(u8, tag, "br");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_br || !isElemEmptyOrEmptyTextOnly(ctx, sib) || itInlineElemHasVisibleBoxStyle(ctx, sib, alloc)) {
                JS_FreeValue(ctx, sib);
                return false;
            }
        }
        const next = getPropCStr(ctx, sib, "nextSibling");
        JS_FreeValue(ctx, sib);
        sib = next;
    }
    JS_FreeValue(ctx, sib);
    return true;
}


pub fn hrFindAncestorCell(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_cell = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_cell) return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn hrGetNodeLen(ctx: *JSContext, node: JSValue): i32 {
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) return getNodeTextLen(ctx, node);
    return delGetChildCount(ctx, node);
}


pub fn hrDeleteSelectionNoMerge(ctx: *JSContext, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    if (jsStrictEq(sc, ec) && so == eo) return;

    const sc_cell = hrFindAncestorCell(ctx, sc, host, alloc);
    const ec_cell = hrFindAncestorCell(ctx, ec, host, alloc);
    defer JS_FreeValue(ctx, sc_cell);
    defer JS_FreeValue(ctx, ec_cell);
    const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);

    let has_non_editable = false;
    let ti_chk: usize = 0;
    while (ti_chk < texts.items.len) : (ti_chk += 1) {
        if (!isNodeEditable(ctx, texts.items[ti_chk])) {
            has_non_editable = true;
            break;
        }
    }

    if (!diff_cells && !has_non_editable) {
        callRangeDeleteContents(ctx, range);
        return;
    }

    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const tn = texts.items[ti];
        if (!isNodeEditable(ctx, tn)) continue;
        const is_s = jsStrictEq(tn, sc);
        const is_e = jsStrictEq(tn, ec);
        if (is_s || is_e) {
            const data_v = getPropCStr(ctx, tn, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

            const tlen = utf16LenOfUtf8(full_s);
            let keep_prefix_end: i32 = if (is_s) so else 0;
            let keep_suffix_start: i32 = if (is_e) eo else tlen;
            if (keep_prefix_end < 0) keep_prefix_end = 0;
            if (keep_prefix_end > tlen) keep_prefix_end = tlen;
            if (keep_suffix_start < 0) keep_suffix_start = 0;
            if (keep_suffix_start > tlen) keep_suffix_start = tlen;

            if (keep_prefix_end == 0 && keep_suffix_start >= tlen) {
                const tp = getPropCStr(ctx, tn, "parentNode");
                if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
                JS_FreeValue(ctx, tp);
            } else {
                const pb = utf16OffsetToUtf8Byte(full_s, keep_prefix_end);
                const sb = utf16OffsetToUtf8Byte(full_s, keep_suffix_start);
                let out_buf = OwnedBytes.init(alloc);
                defer out_buf.deinit();
                if (pb > 0 && pb <= full_s.len) out_buf.appendSlice(full_s[0..pb]) catch {};
                if (sb < full_s.len) out_buf.appendSlice(full_s[sb..full_s.len]) catch {};
                unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out_buf.items)); }
            }
        } else {
            const tp = getPropCStr(ctx, tn, "parentNode");
            if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
            JS_FreeValue(ctx, tp);
        }
    }

    if (listIsInSubtree(ctx, host, sc)) {
        const cur_len = hrGetNodeLen(ctx, sc);
        const clamped_so = if (so > cur_len) cur_len else so;
        setRangeEndpoints(ctx, range, sc, clamped_so, sc, clamped_so);
    } else if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host, sc_cell)) {
        setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
    }
}


pub fn lbGetWhiteSpaceMode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): u8 {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const st_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st_obj)) {
                const ws_v = getPropCStr(ctx, st_obj, "whiteSpace");
                if (s := valueToLowerSlice(ctx, ws_v, alloc)) {
                    const tr = std.mem.trim(u8, s, " \t\r\n");
                    if (tr.len > 0) {
                        const mode: u8 = if (std.mem.eql(u8, tr, "pre") || std.mem.eql(u8, tr, "pre-wrap") || std.mem.eql(u8, tr, "break-spaces"))
                            @as(u8, 1)
                        else if (std.mem.eql(u8, tr, "pre-line"))
                            @as(u8, 2)
                        else
                            @as(u8, 0);
                        unsafe { alloc.free(s); }
                        JS_FreeValue(ctx, ws_v);
                        JS_FreeValue(ctx, st_obj);
                        JS_FreeValue(ctx, cur);
                        return mode;
                    }
                    unsafe { alloc.free(s); }
                }
                JS_FreeValue(ctx, ws_v);
            }
            JS_FreeValue(ctx, st_obj);

            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_pre_tag = std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
                std.mem.eql(u8, tag, "xmp") || std.mem.eql(u8, tag, "plaintext");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_pre_tag) {
                JS_FreeValue(ctx, cur);
                return 1;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 0;
}


pub fn lbIsStyleInlineCandidate(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    if (jsIsObj(host) && jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (isBlockNodeForEditing(ctx, node)) return false;
    if (delIsVoidLeafTag(ctx, node, alloc)) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "span") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup");
}


pub fn lbCreateBr(ctx: *JSContext, doc: JSValue, ce_fn: JSValue): JSValue {
    const bj = jsNewString(ctx, "br");
    let ca: [1]JSValue = [bj];
    const br = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    return br;
}


pub fn ihHasAncestorTag(ctx: *JSContext, node: JSValue, stop_at_host: bool, host: JSValue, want_tag: []const u8, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const matched = std.mem.eql(u8, tag, want_tag);
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (matched) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (stop_at_host && jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn getOrInitStackProp(ctx: *JSContext, st: JSValue, prop_name: [*:0]const u8): JSValue {
    const existing = getPropCStr(ctx, st, prop_name);
    if (jsIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);
    const arr = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, st, prop_name, JS_DupValue(ctx, arr)); }
    return arr;
}


pub fn hasFollowingVisibleContentInBlock(ctx: *JSContext, node: JSValue, host: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 256) : (steps += 1) {
        let sib = getPropCStr(ctx, cur, "nextSibling");
        while (jsIsObj(sib)) {
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (nt == 3) {
                const ws_m = lbGetWhiteSpaceMode(ctx, sib, std.heap.c_allocator);
                if (getNodeTextLen(ctx, sib) > 0 && (ws_m != 0 || !isInvisibleWhitespaceTextNode(ctx, sib))) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
            const ns = getPropCStr(ctx, sib, "nextSibling");
            JS_FreeValue(ctx, sib);
            sib = ns;
        }
        JS_FreeValue(ctx, sib);
        const parent = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = parent;
        if (!jsIsObj(cur)) break;
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (isBlockNodeForEditing(ctx, cur)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn pushInsertUndoEntry(ctx: *JSContext, st: JSValue, parent: JSValue, nodes: []const JSValue, next_sib: JSValue) {
    const undo_stack = getOrInitStackProp(ctx, st, "undoStack");
    defer JS_FreeValue(ctx, undo_stack);
    const entry = JS_NewObject(ctx);
    const arr = JS_NewArray(ctx);
    let idx: usize = 0;
    while (idx < nodes.len) : (idx += 1) {
        unsafe { * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), JS_DupValue(ctx, nodes[idx])); }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "parent", JS_DupValue(ctx, parent));
        * = JS_SetPropertyStr(ctx, entry, "nodes", arr);
        * = JS_SetPropertyStr(ctx, entry, "nextSibling", JS_DupValue(ctx, next_sib));
    }
    const push_fn = getPropCStr(ctx, undo_stack, "push");
    if (JS_IsFunction(ctx, push_fn)) {
        let pa: [1]JSValue = [entry];
        const pr = unsafe { JS_Call(ctx, push_fn, undo_stack, 1, @ptrCast(&pa[0])) };
        if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    JS_FreeValue(ctx, entry);
    // Clear redoStack on new edit
    const empty_redo = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, st, "redoStack", empty_redo); }
}
