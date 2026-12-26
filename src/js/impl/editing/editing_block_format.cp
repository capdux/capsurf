// src/js/impl/editing/editing_block_format.cp
// W3C Editing block/link/format commands: justify*, unlink, createLink, formatBlock, removeFormat

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_GetPropertyUint32,
    JS_IsFunction, JS_SetPropertyStr, jsIsException, jsIsUndefined, jsNewString, jsNull, jsToBool,
    jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    callGetAttributeExact, callGetAttributeLower, callRemoveAttribute, callSetAttribute,
    canHostContainBlock, collectAnchorAncestors, collectNodeChildren, collectRangeTextNodes,
    freeJSValueList, getEditingHost, getNodeAlignmentValue, getNodeTagLower, isAllowedChildOfDiv,
    isBlockNodeForEditing, isBlockTagForAlign, isFormattableBlockTag,
    isInvisibleWhitespaceTextNode, isNodeEditable, mergeAdjacentAnchors,
    setRangeAroundSelectedNodes, setRangeEndpoints, splitTextNodeBoundary,
    unwrapPreservingChildren,
} from "./editing_common.cp";
import {
    clearAllStyleOverrides, clearAllValueOverrides, delAppendChild, delGetIndexInParent,
    delRemoveChild, fbCollectCellsRecursive, fbCreateElem, fbInsertBefore, fbIsCellOrLiTag,
    fbMoveAllChildren, fbNodeHasVisibleContent, findDirectChildIndexForJustify,
    getNodeMaxOffsetForJustify, isNodeStillConnectedForJustify, rfNodeContainsAny,
    rfSplitParentAroundNode,
} from "./editing_dom_utils.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

fn isBrElementForJustify(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "br");
}


fn unwrapBlockElemPreservingBreaks(ctx: *JSContext, node: JSValue) {
    if (!jsIsObj(node)) return;
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const lc = getPropCStr(ctx, node, "lastChild");
    const next = getPropCStr(ctx, node, "nextSibling");
    const need_after_br = jsIsObj(lc) &&
        !isBlockNodeForEditing(ctx, lc) &&
        !isBrElementForJustify(ctx, lc) &&
        getPropInt(ctx, lc, "nodeType", 0) != 8 &&
        jsIsObj(next) &&
        !isBlockNodeForEditing(ctx, next) &&
        !isBrElementForJustify(ctx, next) &&
        getPropInt(ctx, next, "nodeType", 0) != 8 &&
        !isInvisibleWhitespaceTextNode(ctx, next);
    JS_FreeValue(ctx, lc);
    if (need_after_br) {
        const doc = getPropCStr(ctx, node, "ownerDocument");
        const ce_fn = if (jsIsObj(doc)) getPropCStr(ctx, doc, "createElement") else jsUndefined();
        const ins_fn = getPropCStr(ctx, parent, "insertBefore");
        if (jsIsObj(doc) && JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_fn)) {
            const br_tag = jsNewString(ctx, "br");
            let ca: [1]JSValue = [br_tag];
            const br = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, br_tag);
            if (!jsIsException(br) && jsIsObj(br)) {
                let ia: [2]JSValue = [br, next];
                const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                JS_FreeValue(ctx, br);
            } else if (jsIsException(br)) {
                * = JS_GetException(ctx);
            }
        }
        JS_FreeValue(ctx, ins_fn);
        JS_FreeValue(ctx, ce_fn);
        JS_FreeValue(ctx, doc);
    }
    JS_FreeValue(ctx, next);
    unwrapPreservingChildren(ctx, node);
}


fn stripAlignmentFromSubtree(ctx: *JSContext, node: JSValue) {
    if (!jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const alloc = std.heap.c_allocator;

    // Collect children first so unwrapping does not invalidate iteration
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        stripAlignmentFromSubtree(ctx, kids.items[i]);
    }

    if (!isNodeEditable(ctx, node)) return;

    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }

    let had_align = false;
    if (aa := callGetAttributeLower(ctx, node, "align", alloc)) {
        unsafe { alloc.free(aa); }
        callRemoveAttribute(ctx, node, "align");
        had_align = true;
    }

    let had_ta = false;
    const style_obj = getPropCStr(ctx, node, "style");
    if (jsIsObj(style_obj)) {
        const ta = getPropCStr(ctx, style_obj, "textAlign");
        let has_ta = false;
        if (ts := valueToLowerSlice(ctx, ta, alloc)) {
            has_ta = std.mem.trim(u8, ts, " \t\r\n").len > 0;
            unsafe { alloc.free(ts); }
        }
        JS_FreeValue(ctx, ta);
        if (has_ta) {
            had_ta = true;
            unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textAlign", jsNewString(ctx, "")); }
            if (sv := callGetAttributeLower(ctx, node, "style", alloc)) {
                const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
                unsafe { alloc.free(sv); }
                if (empty_s) callRemoveAttribute(ctx, node, "style");
            }
        }
    }
    JS_FreeValue(ctx, style_obj);

    const is_center = std.mem.eql(u8, tag, "center");
    const is_div_or_span = std.mem.eql(u8, tag, "div") || std.mem.eql(u8, tag, "span");
    if (is_center || (is_div_or_span && (had_align || had_ta))) {
        const attrs = getPropCStr(ctx, node, "attributes");
        const attrs_len = getPropInt(ctx, attrs, "length", 0);
        JS_FreeValue(ctx, attrs);
        if (attrs_len == 0) {
            if (is_center || std.mem.eql(u8, tag, "div")) {
                unwrapBlockElemPreservingBreaks(ctx, node);
            } else {
                unwrapPreservingChildren(ctx, node);
            }
        }
    }
}


fn isDivWithOnlyAlign(ctx: *JSContext, node: JSValue, alignment: []const u8): bool {
    if (!jsIsObj(node)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_div = std.mem.eql(u8, tag, "div");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!is_div) return false;

    const attrs = getPropCStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    const attrs_len = getPropInt(ctx, attrs, "length", 0);
    if (attrs_len == 0) return false;
    let i: i32 = 0;
    while (i < attrs_len) : (i += 1) {
        const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
        const aname_v = getPropCStr(ctx, at, "name");
        const aval_v = getPropCStr(ctx, at, "value");
        JS_FreeValue(ctx, at);
        let ok = false;
        if (an := valueToLowerSlice(ctx, aname_v, alloc)) {
            if (std.mem.eql(u8, an, "align")) {
                if (av := valueToLowerSlice(ctx, aval_v, alloc)) {
                    ok = std.mem.eql(u8, std.mem.trim(u8, av, " \t\r\n"), alignment);
                    unsafe { alloc.free(av); }
                }
            } else if (std.mem.eql(u8, an, "style")) {
                const style_obj = getPropCStr(ctx, node, "style");
                if (jsIsObj(style_obj)) {
                    const slen = getPropInt(ctx, style_obj, "length", 0);
                    const ta = getPropCStr(ctx, style_obj, "textAlign");
                    if (ts := valueToLowerSlice(ctx, ta, alloc)) {
                        ok = (slen == 1) && std.mem.eql(u8, std.mem.trim(u8, ts, " \t\r\n"), alignment);
                        unsafe { alloc.free(ts); }
                    }
                    JS_FreeValue(ctx, ta);
                }
                JS_FreeValue(ctx, style_obj);
            }
            unsafe { alloc.free(an); }
        }
        JS_FreeValue(ctx, aname_v);
        JS_FreeValue(ctx, aval_v);
        if (!ok) return false;
    }
    return true;
}


fn isInlineOnlyBlockTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "plaintext") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "legend");
}


fn stripAlignFromSingleElem(ctx: *JSContext, node: JSValue, allow_unwrap: bool): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }

    let had_align = false;
    if (aa := callGetAttributeLower(ctx, node, "align", alloc)) {
        unsafe { alloc.free(aa); }
        callRemoveAttribute(ctx, node, "align");
        had_align = true;
    }

    let had_ta = false;
    const style_obj = getPropCStr(ctx, node, "style");
    if (jsIsObj(style_obj)) {
        const ta = getPropCStr(ctx, style_obj, "textAlign");
        let has_ta = false;
        if (ts := valueToLowerSlice(ctx, ta, alloc)) {
            has_ta = std.mem.trim(u8, ts, " \t\r\n").len > 0;
            unsafe { alloc.free(ts); }
        }
        JS_FreeValue(ctx, ta);
        if (has_ta) {
            had_ta = true;
            unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textAlign", jsNewString(ctx, "")); }
            if (sv := callGetAttributeLower(ctx, node, "style", alloc)) {
                const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
                unsafe { alloc.free(sv); }
                if (empty_s) callRemoveAttribute(ctx, node, "style");
            }
        }
    }
    JS_FreeValue(ctx, style_obj);

    if (allow_unwrap) {
        const is_center = std.mem.eql(u8, tag, "center");
        const is_div = std.mem.eql(u8, tag, "div");
        if (is_center || (is_div && (had_align || had_ta))) {
            const attrs = getPropCStr(ctx, node, "attributes");
            const attrs_len = getPropInt(ctx, attrs, "length", 0);
            JS_FreeValue(ctx, attrs);
            if (attrs_len == 0) {
                unwrapBlockElemPreservingBreaks(ctx, node);
                return true;
            }
        }
    }
    return false;
}


fn isTableWrapperOrSectionTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot");
}


fn isTableCellTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}


fn wrapCellChildrenForJustify(ctx: *JSContext, doc: JSValue, cell: JSValue, alignment: []const u8, style_str: []const u8): bool {
    let ckids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &ckids);
    collectNodeChildren(ctx, cell, &ckids);
    if (ckids.items.len == 0) return false;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_fn = getPropCStr(ctx, cell, "insertBefore");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_fn)) return false;

    let mutated = false;
    let ci: usize = 0;
    while (ci < ckids.items.len) {
        const cch = ckids.items[ci];
        if (!isNodeEditable(ctx, cch) || !isAllowedChildOfDiv(ctx, cch) || std.mem.eql(u8, getNodeAlignmentValue(ctx, cch), alignment)) {
            ci += 1;
            continue;
        }
        let run_end = ci + 1;
        while (run_end < ckids.items.len) {
            const nxt = ckids.items[run_end];
            if (!isNodeEditable(ctx, nxt) || !isAllowedChildOfDiv(ctx, nxt) || std.mem.eql(u8, getNodeAlignmentValue(ctx, nxt), alignment)) {
                break;
            }
            run_end += 1;
        }
        const div_tag = jsNewString(ctx, "div");
        let ce_args: [1]JSValue = [div_tag];
        const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
        JS_FreeValue(ctx, div_tag);
        if (jsIsException(wrapper)) {
            * = JS_GetException(ctx);
            break;
        }
        callSetAttribute(ctx, wrapper, "style", style_str);
        let ins_args: [2]JSValue = [wrapper, cch];
        const ir = unsafe { JS_Call(ctx, ins_fn, cell, 2, @ptrCast(&ins_args[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);

        const app_fn = getPropCStr(ctx, wrapper, "appendChild");
        if (JS_IsFunction(ctx, app_fn)) {
            let ri = ci;
            while (ri < run_end) : (ri += 1) {
                let aa: [1]JSValue = [ckids.items[ri]];
                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                mutated = true;
            }
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, wrapper);
        ci = run_end;
    }
    return mutated;
}


pub fn performJustify(ctx: *JSContext, doc: JSValue, range: JSValue, alignment: []const u8) {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    let saved_sc = JS_DupValue(ctx, sc);
    let saved_so = so;
    let saved_ec = JS_DupValue(ctx, ec);
    let saved_eo = eo;
    defer JS_FreeValue(ctx, saved_sc);
    defer JS_FreeValue(ctx, saved_ec);
    let dom_mutated = false;

    // Resolve start/end boundary nodes as direct children of a common container
    let parent = jsNull();
    let start_idx: i32 = 0;
    let end_idx: i32 = 0;

    if (jsStrictEq(sc, ec) && jsIsObj(sc)) {
        const snt = getPropInt(ctx, sc, "nodeType", 0);
        if (snt == 3) {
            // Text node: operate on its parent container around this inline run
            parent = getPropCStr(ctx, sc, "parentNode");
        } else if (snt == 1) {
            parent = JS_DupValue(ctx, sc);
            start_idx = so;
            end_idx = if (eo > so) eo else so + 1;
        }
    } else {
        let anc = getPropCStr(ctx, range, "commonAncestorContainer");
        if (!jsIsObj(anc)) {
            JS_FreeValue(ctx, anc);
            anc = if (jsIsObj(sc)) getPropCStr(ctx, sc, "parentNode") else jsNull();
        }
        parent = anc;
    }
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    // If parent itself is not a block container (e.g. inside <span>/<b>), walk up
    while (jsIsObj(parent)) {
        if (getPropInt(ctx, parent, "nodeType", 0) != 1) break;
        if (isBlockNodeForEditing(ctx, parent)) break;
        const p2 = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(p2) || !isNodeEditable(ctx, p2)) {
            JS_FreeValue(ctx, p2);
            break;
        }
        JS_FreeValue(ctx, parent);
        parent = p2;
    }

    // If parent is an inline-only block tag (like <p>, <h1>..<h6>) that cannot contain <div>,
    // lift operation to parent's parent targeting parent itself.
    const host = getEditingHost(ctx, parent);
    defer JS_FreeValue(ctx, host);
    let lifted_child = jsNull();
    defer JS_FreeValue(ctx, lifted_child);
    if (jsIsObj(parent) && getPropInt(ctx, parent, "nodeType", 0) == 1 && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const is_iob = isInlineOnlyBlockTag(ptag);
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (is_iob) {
            const gp = getPropCStr(ctx, parent, "parentNode");
            if (jsIsObj(gp) && getPropInt(ctx, gp, "nodeType", 0) == 1 && isNodeEditable(ctx, gp)) {
                lifted_child = JS_DupValue(ctx, parent);
                JS_FreeValue(ctx, parent);
                parent = gp;
            } else {
                JS_FreeValue(ctx, gp);
            }
        }
    }

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    if (kids.items.len == 0) return;

    // Find range [start_idx, end_idx) of children overlapping the selection
    if (jsIsObj(lifted_child)) {
        let found_i: i32 = -1;
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (jsStrictEq(kids.items[i], lifted_child)) {
                found_i = @as(i32, @intCast(i));
                break;
            }
        }
        if (found_i < 0) return;
        start_idx = found_i;
        end_idx = found_i + 1;
    } else if (jsStrictEq(sc, ec)) {
        if (jsStrictEq(sc, parent)) {
            start_idx = so;
            end_idx = if (eo > so) eo else so + 1;
        } else {
            const found_i = findDirectChildIndexForJustify(ctx, parent, kids.items, sc);
            if (found_i < 0) return;
            start_idx = found_i;
            end_idx = found_i + 1;
        }
    } else {
        let si_found: i32 = -1;
        if (jsStrictEq(sc, parent)) {
            si_found = so;
        } else {
            si_found = findDirectChildIndexForJustify(ctx, parent, kids.items, sc);
        }
        let ei_found: i32 = -1;
        if (jsStrictEq(ec, parent)) {
            ei_found = eo;
        } else {
            const ei_raw = findDirectChildIndexForJustify(ctx, parent, kids.items, ec);
            if (ei_raw >= 0) ei_found = ei_raw + 1;
        }
        if (si_found >= 0 && ei_found >= 0) {
            start_idx = si_found;
            end_idx = ei_found;
        } else {
            start_idx = 0;
            end_idx = @as(i32, @intCast(kids.items.len));
        }
    }

    let klen = @as(i32, @intCast(kids.items.len));
    if (start_idx < 0) start_idx = 0;
    if (start_idx >= klen) start_idx = klen - 1;
    if (end_idx <= start_idx) end_idx = start_idx + 1;
    if (end_idx > klen) end_idx = klen;

    // Block-extend: if start_idx points at an inline node, expand left/right to adjacent inline nodes
    const s_node = kids.items[@as(usize, @intCast(start_idx))];
    if (!isBlockNodeForEditing(ctx, s_node)) {
        while (start_idx > 0) {
            const prev_n = kids.items[@as(usize, @intCast(start_idx - 1))];
            if (isBlockNodeForEditing(ctx, prev_n)) break;
            start_idx -= 1;
        }
    }
    const e_node = kids.items[@as(usize, @intCast(end_idx - 1))];
    if (!isBlockNodeForEditing(ctx, e_node)) {
        while (end_idx < klen) {
            const next_n = kids.items[@as(usize, @intCast(end_idx))];
            if (isBlockNodeForEditing(ctx, next_n)) break;
            end_idx += 1;
        }
    }

    // If all children of a <table>/<tbody>/<thead>/<tfoot> are selected, lift operation
    // to target the enclosing <table> in its editable parent (so <table> gets wrapped).
    if (start_idx == 0 && end_idx == klen && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const p_tag = getNodeTagLower(ctx, parent, alloc);
        const p_is_tbl = isTableWrapperOrSectionTag(p_tag);
        const p_is_table_el = std.mem.eql(u8, p_tag, "table");
        if (p_tag.len > 0) unsafe { alloc.free(p_tag); }
        if (p_is_tbl) {
            let target_tbl = JS_DupValue(ctx, parent);
            let reached_table = p_is_table_el;
            while (!reached_table && jsIsObj(target_tbl)) {
                const tp = getPropCStr(ctx, target_tbl, "parentNode");
                if (!jsIsObj(tp) || getPropInt(ctx, tp, "nodeType", 0) != 1 || !isNodeEditable(ctx, tp) || (jsIsObj(host) && jsStrictEq(tp, host))) {
                    JS_FreeValue(ctx, tp);
                    break;
                }
                const tp_tag = getNodeTagLower(ctx, tp, alloc);
                const tp_is_table = std.mem.eql(u8, tp_tag, "table");
                const tp_is_sec = isTableWrapperOrSectionTag(tp_tag);
                if (tp_tag.len > 0) unsafe { alloc.free(tp_tag); }
                if (!tp_is_sec) {
                    JS_FreeValue(ctx, tp);
                    break;
                }
                JS_FreeValue(ctx, target_tbl);
                target_tbl = tp;
                if (tp_is_table) reached_table = true;
            }
            if (reached_table && (!jsIsObj(host) || !jsStrictEq(target_tbl, host))) {
                const tbl_gp = getPropCStr(ctx, target_tbl, "parentNode");
                if (jsIsObj(tbl_gp) && getPropInt(ctx, tbl_gp, "nodeType", 0) == 1 && isNodeEditable(ctx, tbl_gp)) {
                    const tbl_idx = delGetIndexInParent(ctx, target_tbl, tbl_gp);
                    if (tbl_idx >= 0) {
                        JS_FreeValue(ctx, parent);
                        parent = tbl_gp;
                        freeJSValueList(ctx, &kids);
                        collectNodeChildren(ctx, parent, &kids);
                        if (kids.items.len == 0) {
                            JS_FreeValue(ctx, target_tbl);
                            return;
                        }
                        start_idx = tbl_idx;
                        end_idx = tbl_idx + 1;
                        klen = @as(i32, @intCast(kids.items.len));
                    } else {
                        JS_FreeValue(ctx, tbl_gp);
                    }
                } else {
                    JS_FreeValue(ctx, tbl_gp);
                }
            }
            JS_FreeValue(ctx, target_tbl);
        }
    }

    // If all children of parent are selected and parent is an editable non-host ancestor,
    // strip alignment from parent (and unwrap bare <center>/<div>) as well as enclosing table ancestors.
    if (start_idx == 0 && end_idx == klen && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const gp = getPropCStr(ctx, parent, "parentNode");
        if (jsIsObj(gp) && getPropInt(ctx, gp, "nodeType", 0) == 1) {
            const p_idx = delGetIndexInParent(ctx, parent, gp);
            const moved_cnt = klen;
            const unwrapped = stripAlignFromSingleElem(ctx, parent, true);
            if (unwrapped) {
                dom_mutated = true;
                if (jsStrictEq(saved_sc, parent)) {
                    JS_FreeValue(ctx, saved_sc);
                    saved_sc = JS_DupValue(ctx, gp);
                    saved_so = p_idx + saved_so;
                }
                if (jsStrictEq(saved_ec, parent)) {
                    JS_FreeValue(ctx, saved_ec);
                    saved_ec = JS_DupValue(ctx, gp);
                    saved_eo = p_idx + saved_eo;
                }
                JS_FreeValue(ctx, parent);
                parent = gp;
                freeJSValueList(ctx, &kids);
                collectNodeChildren(ctx, parent, &kids);
                if (kids.items.len == 0) return;
                start_idx = p_idx;
                end_idx = p_idx + moved_cnt;
                const nk = @as(i32, @intCast(kids.items.len));
                if (end_idx > nk) end_idx = nk;
            } else {
                // Promote editable <div dir="rtl"> so alignment wrapper encloses the dir container
                // rather than wrapping its children inside it.
                let promoted_rtl = false;
                const ptag_rtl = getNodeTagLower(ctx, parent, alloc);
                let is_rtl_div = false;
                if (std.mem.eql(u8, ptag_rtl, "div")) {
                    if (dv := callGetAttributeLower(ctx, parent, "dir", alloc)) {
                        is_rtl_div = std.mem.eql(u8, std.mem.trim(u8, dv, " \t\r\n"), "rtl");
                        unsafe { alloc.free(dv); }
                    }
                }
                if (ptag_rtl.len > 0) unsafe { alloc.free(ptag_rtl); }
                const should_promote = is_rtl_div || !isBlockNodeForEditing(ctx, parent);
                if (should_promote && isNodeEditable(ctx, gp) && isAllowedChildOfDiv(ctx, parent) && p_idx >= 0) {
                    dom_mutated = true;
                    JS_FreeValue(ctx, parent);
                    parent = gp;
                    freeJSValueList(ctx, &kids);
                    collectNodeChildren(ctx, parent, &kids);
                    if (kids.items.len == 0) return;
                    start_idx = p_idx;
                    end_idx = p_idx + 1;
                    const nk_rtl = @as(i32, @intCast(kids.items.len));
                    if (end_idx > nk_rtl) end_idx = nk_rtl;
                    promoted_rtl = true;
                }
                if (!promoted_rtl) {
                    // Also strip align from enclosing sole-child editable ancestors (e.g. <table align=left> around <tbody>)
                    let cur_anc = gp;
                    while (jsIsObj(cur_anc) && getPropInt(ctx, cur_anc, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_anc) && (!jsIsObj(host) || !jsStrictEq(cur_anc, host))) {
                        const atag = getNodeTagLower(ctx, cur_anc, alloc);
                        const is_tbl = std.mem.eql(u8, atag, "table") || std.mem.eql(u8, atag, "tbody") || std.mem.eql(u8, atag, "thead") || std.mem.eql(u8, atag, "tfoot");
                        if (atag.len > 0) unsafe { alloc.free(atag); }
                        if (!is_tbl) break;
                        * = stripAlignFromSingleElem(ctx, cur_anc, false);
                        const next_anc = getPropCStr(ctx, cur_anc, "parentNode");
                        JS_FreeValue(ctx, cur_anc);
                        cur_anc = next_anc;
                    }
                    JS_FreeValue(ctx, cur_anc);
                }
            }
        } else {
            JS_FreeValue(ctx, gp);
        }
    }

    const orig_klen = @as(i32, @intCast(kids.items.len));
    const tail_after_end = orig_klen - end_idx;

    // Pass 1: strip existing align/style.text-align/center within selected nodes
    let si: i32 = start_idx;
    while (si < end_idx) : (si += 1) {
        stripAlignmentFromSubtree(ctx, kids.items[@as(usize, @intCast(si))]);
    }

    // Re-collect children after possible unwraps
    freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    if (kids.items.len == 0) return;

    // Adjust end_idx to preserve the exact number of trailing unselected siblings
    const nklen = @as(i32, @intCast(kids.items.len));
    if (nklen >= tail_after_end) {
        end_idx = nklen - tail_after_end;
    }
    if (start_idx >= nklen) return;
    if (end_idx > nklen) end_idx = nklen;
    if (end_idx < start_idx) end_idx = start_idx;

    // Extend across adjacent editable whitespace-only text nodes so surrounding
    // align-only <div>/<center> wrappers can merge cleanly per W3C editing block-extend.
    while (start_idx > 0) {
        const prev_ws = kids.items[@as(usize, @intCast(start_idx - 1))];
        if (!isNodeEditable(ctx, prev_ws) || !isInvisibleWhitespaceTextNode(ctx, prev_ws)) break;
        start_idx -= 1;
    }
    while (end_idx < nklen) {
        const next_ws = kids.items[@as(usize, @intCast(end_idx))];
        if (!isNodeEditable(ctx, next_ws) || !isInvisibleWhitespaceTextNode(ctx, next_ws)) break;
        end_idx += 1;
    }

    // Pass 2: wrap contiguous editable allowed children whose alignment != target
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_fn)) return;

    let style_buf: [64]u8 = undefined;
    const style_str = std.fmt.bufPrint(&style_buf, "text-align: {s}", .{alignment}) catch "text-align: left";

    const parent_editable = isNodeEditable(ctx, parent);
    let idx: i32 = start_idx;
    while (idx < end_idx) {
        const ch = kids.items[@as(usize, @intCast(idx))];
        if (isNodeEditable(ctx, ch) && getPropInt(ctx, ch, "nodeType", 0) == 1) {
            const ctag = getNodeTagLower(ctx, ch, alloc);
            const is_cell = isTableCellTag(ctag);
            if (ctag.len > 0) unsafe { alloc.free(ctag); }
            if (is_cell) {
                if (wrapCellChildrenForJustify(ctx, doc, ch, alignment, style_str)) {
                    dom_mutated = true;
                }
                idx += 1;
                continue;
            }
        }
        if (!isNodeEditable(ctx, ch) || !isAllowedChildOfDiv(ctx, ch) || std.mem.eql(u8, getNodeAlignmentValue(ctx, ch), alignment)) {
            idx += 1;
            continue;
        }
        let run_end = idx + 1;
        while (run_end < end_idx) {
            const nxt = kids.items[@as(usize, @intCast(run_end))];
            const nxt_ok = isNodeEditable(ctx, nxt) || (parent_editable && !isBlockNodeForEditing(ctx, nxt));
            if (!nxt_ok || !isAllowedChildOfDiv(ctx, nxt) || std.mem.eql(u8, getNodeAlignmentValue(ctx, nxt), alignment)) {
                break;
            }
            run_end += 1;
        }

        // Reuse previous sibling if it's already a matching align-only div
        let reused_div = jsNull();
        let reused_next = false;
        const prev_sib = getPropCStr(ctx, ch, "previousSibling");
        if (jsIsObj(prev_sib) && isDivWithOnlyAlign(ctx, prev_sib, alignment)) {
            reused_div = prev_sib;
        } else {
            JS_FreeValue(ctx, prev_sib);
            const last_run_n = kids.items[@as(usize, @intCast(run_end - 1))];
            const after_sib = getPropCStr(ctx, last_run_n, "nextSibling");
            if (jsIsObj(after_sib) && isNodeEditable(ctx, after_sib) && isDivWithOnlyAlign(ctx, after_sib, alignment)) {
                reused_div = after_sib;
                reused_next = true;
            } else {
                JS_FreeValue(ctx, after_sib);
            }
        }

        let wrapper = reused_div;
        const is_new = !jsIsObj(wrapper);
        let base_len: i32 = 0;
        if (!is_new && !reused_next) {
            const wcn = getPropCStr(ctx, wrapper, "childNodes");
            base_len = getPropInt(ctx, wcn, "length", 0);
            JS_FreeValue(ctx, wcn);
        }
        if (is_new) {
            const div_tag = jsNewString(ctx, "div");
            let ce_args: [1]JSValue = [div_tag];
            wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
            JS_FreeValue(ctx, div_tag);
            if (jsIsException(wrapper)) {
                * = JS_GetException(ctx);
                break;
            }
            callSetAttribute(ctx, wrapper, "style", style_str);
            let ins_args: [2]JSValue = [wrapper, ch];
            const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        }

        const app_fn = getPropCStr(ctx, wrapper, "appendChild");
        if (JS_IsFunction(ctx, app_fn)) {
            if (reused_next) {
                const wins_fn = getPropCStr(ctx, wrapper, "insertBefore");
                const orig_fc = getPropCStr(ctx, wrapper, "firstChild");
                if (JS_IsFunction(ctx, wins_fn)) {
                    let ri = idx;
                    while (ri < run_end) : (ri += 1) {
                        const move_n = kids.items[@as(usize, @intCast(ri))];
                        let ia: [2]JSValue = [move_n, orig_fc];
                        const ir = unsafe { JS_Call(ctx, wins_fn, wrapper, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        dom_mutated = true;
                    }
                    const last_moved = kids.items[@as(usize, @intCast(run_end - 1))];
                    if (jsIsObj(orig_fc) &&
                        !isBlockNodeForEditing(ctx, last_moved) &&
                        !isBrElementForJustify(ctx, last_moved) &&
                        !isBlockNodeForEditing(ctx, orig_fc) &&
                        !isBrElementForJustify(ctx, orig_fc))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let bia: [2]JSValue = [br_el, orig_fc];
                            const bir = unsafe { JS_Call(ctx, wins_fn, wrapper, 2, @ptrCast(&bia[0])) };
                            if (jsIsException(bir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bir);
                            JS_FreeValue(ctx, br_el);
                        }
                    }
                }
                JS_FreeValue(ctx, orig_fc);
                JS_FreeValue(ctx, wins_fn);
            } else {
                if (!is_new) {
                    const wlc = getPropCStr(ctx, wrapper, "lastChild");
                    if (jsIsObj(wlc) &&
                        !isBlockNodeForEditing(ctx, wlc) &&
                        !isBrElementForJustify(ctx, wlc) &&
                        !isBlockNodeForEditing(ctx, ch) &&
                        !isBrElementForJustify(ctx, ch))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let baa: [1]JSValue = [br_el];
                            const bar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&baa[0])) };
                            if (jsIsException(bar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bar);
                            JS_FreeValue(ctx, br_el);
                            base_len += 1;
                        }
                    }
                    JS_FreeValue(ctx, wlc);
                }
                let ri = idx;
                while (ri < run_end) : (ri += 1) {
                    const move_n = kids.items[@as(usize, @intCast(ri))];
                    let aa: [1]JSValue = [move_n];
                    const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    dom_mutated = true;
                }
                // Merge adjacent following align-only div with identical alignment into wrapper
                const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                if (jsIsObj(next_sib) && isNodeEditable(ctx, next_sib) && isDivWithOnlyAlign(ctx, next_sib, alignment)) {
                    const wlc2 = getPropCStr(ctx, wrapper, "lastChild");
                    const nfc0 = getPropCStr(ctx, next_sib, "firstChild");
                    if (jsIsObj(wlc2) && jsIsObj(nfc0) &&
                        !isBlockNodeForEditing(ctx, wlc2) &&
                        !isBrElementForJustify(ctx, wlc2) &&
                        !isBlockNodeForEditing(ctx, nfc0) &&
                        !isBrElementForJustify(ctx, nfc0))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let baa: [1]JSValue = [br_el];
                            const bar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&baa[0])) };
                            if (jsIsException(bar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bar);
                            JS_FreeValue(ctx, br_el);
                        }
                    }
                    JS_FreeValue(ctx, wlc2);
                    JS_FreeValue(ctx, nfc0);
                    const rem_p = getPropCStr(ctx, parent, "removeChild");
                    while (true) {
                        const nfc = getPropCStr(ctx, next_sib, "firstChild");
                        if (!jsIsObj(nfc)) {
                            JS_FreeValue(ctx, nfc);
                            break;
                        }
                        let maa: [1]JSValue = [nfc];
                        const mar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&maa[0])) };
                        if (jsIsException(mar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, mar);
                        JS_FreeValue(ctx, nfc);
                    }
                    if (JS_IsFunction(ctx, rem_p)) {
                        let rna: [1]JSValue = [next_sib];
                        const rnr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&rna[0])) };
                        if (jsIsException(rnr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rnr);
                    }
                    JS_FreeValue(ctx, rem_p);
                    dom_mutated = true;
                }
                JS_FreeValue(ctx, next_sib);
            }
        }
        if (jsStrictEq(saved_sc, parent)) {
            if (saved_so >= idx && saved_so <= run_end) {
                JS_FreeValue(ctx, saved_sc);
                saved_sc = JS_DupValue(ctx, wrapper);
                saved_so = base_len + (saved_so - idx);
            } else if (saved_so > run_end) {
                const delta = (run_end - idx) - (if (is_new) @as(i32, 1) else @as(i32, 0));
                saved_so -= delta;
            }
        }
        if (jsStrictEq(saved_ec, parent)) {
            if (saved_eo >= idx && saved_eo <= run_end) {
                JS_FreeValue(ctx, saved_ec);
                saved_ec = JS_DupValue(ctx, wrapper);
                saved_eo = base_len + (saved_eo - idx);
            } else if (saved_eo > run_end) {
                const delta = (run_end - idx) - (if (is_new) @as(i32, 1) else @as(i32, 0));
                saved_eo -= delta;
            }
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, wrapper);

        idx = run_end;
    }

    if (dom_mutated && isNodeStillConnectedForJustify(ctx, saved_sc) && isNodeStillConnectedForJustify(ctx, saved_ec)) {
        let s_off = saved_so;
        if (s_off < 0) s_off = 0;
        const sc_max = getNodeMaxOffsetForJustify(ctx, saved_sc);
        if (s_off > sc_max) s_off = sc_max;
        let e_off = saved_eo;
        if (e_off < 0) e_off = 0;
        const ec_max = getNodeMaxOffsetForJustify(ctx, saved_ec);
        if (e_off > ec_max) e_off = ec_max;
        setRangeEndpoints(ctx, range, saved_sc, s_off, saved_ec, e_off);
    }
}


pub fn performUnlink(ctx: *JSContext, doc: JSValue, range: JSValue, style_with_css: bool) {
    const alloc = std.heap.c_allocator;
    let anchors = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &anchors);

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);

    collectAnchorAncestors(ctx, sc, &anchors);
    collectAnchorAncestors(ctx, ec, &anchors);

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        collectAnchorAncestors(ctx, texts.items[i], &anchors);
    }

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);

    let j: usize = 0;
    while (j < anchors.items.len) : (j += 1) {
        const a = anchors.items[j];
        const parent = getPropCStr(ctx, a, "parentNode");
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            continue;
        }
        const attrs = getPropCStr(ctx, a, "attributes");
        const attrs_len = getPropInt(ctx, attrs, "length", 0);
        let has_semantic_attr = false;
        let has_style_attr = false;
        if (jsIsObj(attrs)) {
            let k: i32 = 0;
            while (k < attrs_len) : (k += 1) {
                const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(k)));
                const aname = getPropCStr(ctx, at, "name");
                JS_FreeValue(ctx, at);
                if (s := valueToLowerSlice(ctx, aname, alloc)) {
                    if (std.mem.eql(u8, s, "href") || std.mem.eql(u8, s, "class")) {
                        // non-semantic for unlink
                    } else if (std.mem.eql(u8, s, "style")) {
                        has_style_attr = true;
                    } else {
                        has_semantic_attr = true;
                    }
                    unsafe { alloc.free(s); }
                }
                JS_FreeValue(ctx, aname);
            }
        }
        JS_FreeValue(ctx, attrs);

        if (has_semantic_attr) {
            const rem_attr = getPropCStr(ctx, a, "removeAttribute");
            if (JS_IsFunction(ctx, rem_attr)) {
                const href_s = jsNewString(ctx, "href");
                let ra_args: [1]JSValue = [href_s];
                const r = unsafe { JS_Call(ctx, rem_attr, a, 1, @ptrCast(&ra_args[0])) };
                if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, href_s);
            }
            JS_FreeValue(ctx, rem_attr);
        } else if (has_style_attr && JS_IsFunction(ctx, ce_fn)) {
            let repl_tag: []const u8 = "span";
            let copy_style = true;
            if (!style_with_css) {
                const st_obj = getPropCStr(ctx, a, "style");
                if (jsIsObj(st_obj)) {
                    const slen = getPropInt(ctx, st_obj, "length", 0);
                    if (slen == 1) {
                        const fw = getPropCStr(ctx, st_obj, "fontWeight");
                        if (fws := valueToLowerSlice(ctx, fw, alloc)) {
                            const fwt = std.mem.trim(u8, fws, " \t\r\n");
                            if (std.mem.eql(u8, fwt, "bold") || std.mem.eql(u8, fwt, "700") || std.mem.eql(u8, fwt, "800") || std.mem.eql(u8, fwt, "900")) {
                                repl_tag = "b";
                                copy_style = false;
                            }
                            unsafe { alloc.free(fws); }
                        }
                        JS_FreeValue(ctx, fw);
                        if (copy_style) {
                            const fi = getPropCStr(ctx, st_obj, "fontStyle");
                            if (fis := valueToLowerSlice(ctx, fi, alloc)) {
                                const fit = std.mem.trim(u8, fis, " \t\r\n");
                                if (std.mem.eql(u8, fit, "italic") || std.mem.eql(u8, fit, "oblique")) {
                                    repl_tag = "i";
                                    copy_style = false;
                                }
                                unsafe { alloc.free(fis); }
                            }
                            JS_FreeValue(ctx, fi);
                        }
                    }
                }
                JS_FreeValue(ctx, st_obj);
            }
            const tj = jsNewString(ctx, repl_tag);
            let ca: [1]JSValue = [tj];
            const repl = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, tj);
            if (!jsIsException(repl)) {
                if (copy_style) {
                    if (sv := callGetAttributeExact(ctx, a, "style", alloc)) {
                        callSetAttribute(ctx, repl, "style", sv);
                        unsafe { alloc.free(sv); }
                    }
                }
                const ins_fn = getPropCStr(ctx, parent, "insertBefore");
                const app_fn = getPropCStr(ctx, repl, "appendChild");
                const rem_fn = getPropCStr(ctx, parent, "removeChild");
                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn) && JS_IsFunction(ctx, rem_fn)) {
                    let ia: [2]JSValue = [repl, a];
                    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    while (true) {
                        const fc = getPropCStr(ctx, a, "firstChild");
                        if (!jsIsObj(fc)) {
                            JS_FreeValue(ctx, fc);
                            break;
                        }
                        let aa: [1]JSValue = [fc];
                        const ar = unsafe { JS_Call(ctx, app_fn, repl, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, fc);
                    }
                    let ra: [1]JSValue = [a];
                    const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }
                JS_FreeValue(ctx, ins_fn);
                JS_FreeValue(ctx, app_fn);
                JS_FreeValue(ctx, rem_fn);
                JS_FreeValue(ctx, repl);
            } else {
                * = JS_GetException(ctx);
            }
        } else {
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            if (JS_IsFunction(ctx, ins_fn)) {
                while (true) {
                    const fc = getPropCStr(ctx, a, "firstChild");
                    if (!jsIsObj(fc)) {
                        JS_FreeValue(ctx, fc);
                        break;
                    }
                    let ins_args: [2]JSValue = [fc, a];
                    const r = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
                    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, fc);
                }
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let rem_args: [1]JSValue = [a];
                const r = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&rem_args[0])) };
                if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
        }
        JS_FreeValue(ctx, parent);
    }
}


pub fn performCreateLink(ctx: *JSContext, doc: JSValue, range: JSValue, href_val: []const u8): bool {
    if (href_val.len == 0) return false;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && so == eo) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    // Case A: Single text node selection
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && eo > so) {
        // Check if already inside an <a>
        const host = getEditingHost(ctx, sc);
        defer JS_FreeValue(ctx, host);
        let anc = getPropCStr(ctx, sc, "parentNode");
        while (jsIsObj(anc)) {
            if (jsIsObj(host) && jsStrictEq(anc, host)) break;
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                const tag = getNodeTagLower(ctx, anc, alloc);
                const is_a = std.mem.eql(u8, tag, "a");
                if (tag.len > 0) unsafe { alloc.free(tag); }
                if (is_a) {
                    if (existing_href := callGetAttributeExact(ctx, anc, "href", alloc)) {
                        unsafe { alloc.free(existing_href); }
                        callSetAttribute(ctx, anc, "href", href_val);
                        mergeAdjacentAnchors(ctx, anc, href_val);
                        JS_FreeValue(ctx, anc);
                        return true;
                    }
                    // <a name="..."> without href: replace with <span name="..."> preserving children
                    const anc_parent = getPropCStr(ctx, anc, "parentNode");
                    if (jsIsObj(anc_parent)) {
                        const sp_tag = jsNewString(ctx, "span");
                        let sca: [1]JSValue = [sp_tag];
                        const sp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sca[0])) };
                        JS_FreeValue(ctx, sp_tag);
                        if (!jsIsException(sp)) {
                            if (nm := callGetAttributeExact(ctx, anc, "name", alloc)) {
                                callSetAttribute(ctx, sp, "name", nm);
                                unsafe { alloc.free(nm); }
                            }
                            if (id_v := callGetAttributeExact(ctx, anc, "id", alloc)) {
                                callSetAttribute(ctx, sp, "id", id_v);
                                unsafe { alloc.free(id_v); }
                            }
                            if (st_v := callGetAttributeExact(ctx, anc, "style", alloc)) {
                                callSetAttribute(ctx, sp, "style", st_v);
                                unsafe { alloc.free(st_v); }
                            }
                            const ins_ap = getPropCStr(ctx, anc_parent, "insertBefore");
                            const rem_ap = getPropCStr(ctx, anc_parent, "removeChild");
                            const app_sp = getPropCStr(ctx, sp, "appendChild");
                            if (JS_IsFunction(ctx, ins_ap) && JS_IsFunction(ctx, app_sp)) {
                                let ia: [2]JSValue = [sp, anc];
                                const ir = unsafe { JS_Call(ctx, ins_ap, anc_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                while (true) {
                                    const afc = getPropCStr(ctx, anc, "firstChild");
                                    if (!jsIsObj(afc)) {
                                        JS_FreeValue(ctx, afc);
                                        break;
                                    }
                                    let aa: [1]JSValue = [afc];
                                    const ar = unsafe { JS_Call(ctx, app_sp, sp, 1, @ptrCast(&aa[0])) };
                                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                    JS_FreeValue(ctx, afc);
                                }
                                if (JS_IsFunction(ctx, rem_ap)) {
                                    let ra: [1]JSValue = [anc];
                                    const rr = unsafe { JS_Call(ctx, rem_ap, anc_parent, 1, @ptrCast(&ra[0])) };
                                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                }
                            }
                            JS_FreeValue(ctx, ins_ap);
                            JS_FreeValue(ctx, rem_ap);
                            JS_FreeValue(ctx, app_sp);
                            JS_FreeValue(ctx, sp);
                        } else {
                            * = JS_GetException(ctx);
                        }
                    }
                    JS_FreeValue(ctx, anc_parent);
                    JS_FreeValue(ctx, anc);
                    anc = jsNull();
                    break;
                }
            }
            const next = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = next;
        }
        JS_FreeValue(ctx, anc);

        const parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, parent);
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

        const flen = @as(i32, @intCast(full_s.len));
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
        if (c_eo > c_so && jsIsObj(parent)) {
            const u_so = @as(usize, @intCast(c_so));
            const u_eo = @as(usize, @intCast(c_eo));
            const before = full_s[0..u_so];
            const selected = full_s[u_so..u_eo];
            const after = full_s[u_eo..full_s.len];

            const a_tag = jsNewString(ctx, "a");
            let ca: [1]JSValue = [a_tag];
            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, a_tag);
            if (jsIsException(a_elem)) {
                * = JS_GetException(ctx);
                return false;
            }
            defer JS_FreeValue(ctx, a_elem);
            callSetAttribute(ctx, a_elem, "href", href_val);
            unsafe { * = JS_SetPropertyStr(ctx, a_elem, "textContent", jsNewString(ctx, selected)); }

            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            defer JS_FreeValue(ctx, ins_fn);
            defer JS_FreeValue(ctx, rem_fn);

            if (before.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const bj = jsNewString(ctx, before);
                let ba: [1]JSValue = [bj];
                const bn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ba[0])) };
                JS_FreeValue(ctx, bj);
                if (!jsIsException(bn)) {
                    let ia: [2]JSValue = [bn, sc];
                    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    JS_FreeValue(ctx, bn);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, ins_fn)) {
                let ia2: [2]JSValue = [a_elem, sc];
                const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
            }
            if (after.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const aj = jsNewString(ctx, after);
                let aa: [1]JSValue = [aj];
                const an = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&aa[0])) };
                JS_FreeValue(ctx, aj);
                if (!jsIsException(an)) {
                    let ia3: [2]JSValue = [an, sc];
                    const ir3 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia3[0])) };
                    if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                    JS_FreeValue(ctx, an);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let ra: [1]JSValue = [sc];
                const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            const fc = getPropCStr(ctx, a_elem, "firstChild");
            defer JS_FreeValue(ctx, fc);
            mergeAdjacentAnchors(ctx, a_elem, href_val);
            if (jsIsObj(fc)) {
                setRangeEndpoints(ctx, range, fc, 0, fc, @as(i32, @intCast(selected.len)));
            }
            return true;
        }
    }

    // Case B: Element container selecting direct children (e.g. {<img ...>} or {<a ...>...</a>})
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, sc, &kids);
        const u_so = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
        const u_eo = @min(@as(usize, @intCast(eo)), kids.items.len);
        if (u_eo == u_so + 1 && getPropInt(ctx, kids.items[u_so], "nodeType", 0) == 1) {
            const stag = getNodeTagLower(ctx, kids.items[u_so], alloc);
            const is_single_a = std.mem.eql(u8, stag, "a");
            if (stag.len > 0) unsafe { alloc.free(stag); }
            if (is_single_a) {
                callSetAttribute(ctx, kids.items[u_so], "href", href_val);
                mergeAdjacentAnchors(ctx, kids.items[u_so], href_val);
                return true;
            }
        }
        if (u_eo > u_so) {
            let has_block = false;
            let k: usize = u_so;
            while (k < u_eo) : (k += 1) {
                const kn = kids.items[k];
                if (getPropInt(ctx, kn, "nodeType", 0) == 1) {
                    const ktag = getNodeTagLower(ctx, kn, alloc);
                    const is_img = std.mem.eql(u8, ktag, "img");
                    const is_blk = !is_img && isBlockTagForAlign(ktag);
                    if (ktag.len > 0) unsafe { alloc.free(ktag); }
                    if (is_blk) {
                        has_block = true;
                        break;
                    }
                }
            }
            if (!has_block) {
                const a_tag = jsNewString(ctx, "a");
                let ca: [1]JSValue = [a_tag];
                const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, a_tag);
                if (!jsIsException(a_elem)) {
                    defer JS_FreeValue(ctx, a_elem);
                    callSetAttribute(ctx, a_elem, "href", href_val);
                    const ins_fn = getPropCStr(ctx, sc, "insertBefore");
                    const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                    defer JS_FreeValue(ctx, ins_fn);
                    defer JS_FreeValue(ctx, app_fn);
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [a_elem, kids.items[u_so]];
                        const ir = unsafe { JS_Call(ctx, ins_fn, sc, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let m: usize = u_so;
                        while (m < u_eo) : (m += 1) {
                            let aa: [1]JSValue = [kids.items[m]];
                            const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        }
                        mergeAdjacentAnchors(ctx, a_elem, href_val);
                        return true;
                    }
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
    }

    // Case C: Multi-node range -> wrap editable text nodes (and standalone <br> in empty blocks)
    const host_c = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_c);

    // Check if sc/ec spans an empty block containing only <br> (e.g. <p>[foo<p><br><p>bar])
    if (jsIsObj(host_c)) {
        const sc_blk = getPropCStr(ctx, sc, "parentNode");
        const ec_blk = getPropCStr(ctx, ec, "parentNode");
        if (jsIsObj(sc_blk) && jsIsObj(ec_blk) && !jsStrictEq(sc_blk, ec_blk)) {
            let sib = getPropCStr(ctx, sc_blk, "nextSibling");
            while (jsIsObj(sib) && !jsStrictEq(sib, ec_blk)) {
                if (getPropInt(ctx, sib, "nodeType", 0) == 1 && isNodeEditable(ctx, sib)) {
                    const fc = getPropCStr(ctx, sib, "firstChild");
                    const lc = getPropCStr(ctx, sib, "lastChild");
                    if (jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc) && getPropInt(ctx, fc, "nodeType", 0) == 1) {
                        const ftag = getNodeTagLower(ctx, fc, alloc);
                        const is_br = std.mem.eql(u8, ftag, "br");
                        if (ftag.len > 0) unsafe { alloc.free(ftag); }
                        if (is_br) {
                            const a_tag = jsNewString(ctx, "a");
                            let ca: [1]JSValue = [a_tag];
                            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                            JS_FreeValue(ctx, a_tag);
                            if (!jsIsException(a_elem)) {
                                callSetAttribute(ctx, a_elem, "href", href_val);
                                const ins_fn = getPropCStr(ctx, sib, "insertBefore");
                                const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                                    let ia: [2]JSValue = [a_elem, fc];
                                    const ir = unsafe { JS_Call(ctx, ins_fn, sib, 2, @ptrCast(&ia[0])) };
                                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                    let aa: [1]JSValue = [fc];
                                    const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                }
                                JS_FreeValue(ctx, ins_fn);
                                JS_FreeValue(ctx, app_fn);
                                JS_FreeValue(ctx, a_elem);
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                    }
                    JS_FreeValue(ctx, fc);
                    JS_FreeValue(ctx, lc);
                }
                const nsib = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nsib;
            }
            JS_FreeValue(ctx, sib);
        }
        JS_FreeValue(ctx, sc_blk);
        JS_FreeValue(ctx, ec_blk);
    }

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;

        // Check if any ancestor up to host is already an <a>
        let found_a = jsNull();
        let anc = getPropCStr(ctx, t, "parentNode");
        while (jsIsObj(anc)) {
            if (jsIsObj(host_c) && jsStrictEq(anc, host_c)) break;
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                const atag = getNodeTagLower(ctx, anc, alloc);
                const is_a = std.mem.eql(u8, atag, "a");
                if (atag.len > 0) unsafe { alloc.free(atag); }
                if (is_a) {
                    found_a = JS_DupValue(ctx, anc);
                    break;
                }
            }
            const next_a = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = next_a;
        }
        JS_FreeValue(ctx, anc);
        if (jsIsObj(found_a)) {
            callSetAttribute(ctx, found_a, "href", href_val);
            mergeAdjacentAnchors(ctx, found_a, href_val);
            JS_FreeValue(ctx, found_a);
            continue;
        }

        const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        defer JS_FreeValue(ctx, sel_t);
        const was_split = !jsStrictEq(sel_t, t);

        // If sel_t is sole child of a plain <span> and not split, wrap the <span>
        let wrap_target = JS_DupValue(ctx, sel_t);
        const t_parent = getPropCStr(ctx, sel_t, "parentNode");
        if (!was_split && jsIsObj(t_parent) && (!jsIsObj(host_c) || !jsStrictEq(t_parent, host_c))) {
            const ptag = getNodeTagLower(ctx, t_parent, alloc);
            const is_span = std.mem.eql(u8, ptag, "span");
            if (ptag.len > 0) unsafe { alloc.free(ptag); }
            if (is_span) {
                const pfc = getPropCStr(ctx, t_parent, "firstChild");
                const plc = getPropCStr(ctx, t_parent, "lastChild");
                const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                JS_FreeValue(ctx, pfc);
                JS_FreeValue(ctx, plc);
                if (sole) {
                    JS_FreeValue(ctx, wrap_target);
                    wrap_target = JS_DupValue(ctx, t_parent);
                }
            }
        }
        JS_FreeValue(ctx, t_parent);
        defer JS_FreeValue(ctx, wrap_target);

        const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
        if (jsIsObj(wt_parent)) {
            const a_tag = jsNewString(ctx, "a");
            let ca: [1]JSValue = [a_tag];
            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, a_tag);
            if (!jsIsException(a_elem)) {
                callSetAttribute(ctx, a_elem, "href", href_val);
                const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                    let ia: [2]JSValue = [a_elem, wrap_target];
                    const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    let aa: [1]JSValue = [wrap_target];
                    const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, ins_fn);
                JS_FreeValue(ctx, app_fn);
                mergeAdjacentAnchors(ctx, a_elem, href_val);
                JS_FreeValue(ctx, a_elem);
            } else {
                * = JS_GetException(ctx);
            }
        }
        JS_FreeValue(ctx, wt_parent);
    }
    return true;
}


pub fn performFormatBlock(ctx: *JSContext, doc: JSValue, range: JSValue, raw_val: []const u8): bool {
    const alloc = std.heap.c_allocator;
    let target = raw_val;
    if (target.len >= 2 && target[0] == '<' && target[target.len - 1] == '>') {
        target = target[1 .. target.len - 1];
    }
    if (!isFormattableBlockTag(target)) return false;

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return false;

    const host_tag = getNodeTagLower(ctx, host, alloc);
    const can_contain = canHostContainBlock(host_tag);
    if (host_tag.len > 0) unsafe { alloc.free(host_tag); }
    if (!can_contain) return false;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    // Special case: selection directly selects table / tbody / tr / td children
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        let sc_kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &sc_kids);
        collectNodeChildren(ctx, sc, &sc_kids);
        const s_idx: usize = @intCast(if (so < 0) @as(i32, 0) else so);
        const e_idx: usize = @min(@as(usize, @intCast(eo)), sc_kids.items.len);
        if (s_idx < e_idx) {
            let cells = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &cells);
            let k: usize = s_idx;
            while (k < e_idx) : (k += 1) {
                fbCollectCellsRecursive(ctx, sc_kids.items[k], &cells, alloc);
            }
            if (cells.items.len > 0) {
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    const cell = cells.items[ci];
                    const nb = fbCreateElem(ctx, doc, ce_fn, target);
                    if (jsIsObj(nb)) {
                        fbMoveAllChildren(ctx, cell, nb);
                        delAppendChild(ctx, cell, nb);
                        JS_FreeValue(ctx, nb);
                    }
                }
                setRangeEndpoints(ctx, range, sc, so, ec, eo);
                return true;
            }
        }
    }

    // Look for an existing formattable block ancestor or td/th/li container strictly inside editing host
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, sc) else getPropCStr(ctx, sc, "parentNode");
    let existing_block = jsNull();
    let local_container = jsNull();
    let direct_block_span = jsNull();
    while (jsIsObj(cur)) {
        if (jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_fb = isFormattableBlockTag(tag);
        const is_cell_li = fbIsCellOrLiTag(tag);
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_fb) {
            existing_block = JS_DupValue(ctx, cur);
            break;
        }
        if (is_cell_li) {
            local_container = JS_DupValue(ctx, cur);
            break;
        }
        // Check if cur is a direct child of host with display:block
        const p = getPropCStr(ctx, cur, "parentNode");
        const is_host_child = jsIsObj(p) && jsStrictEq(p, host);
        JS_FreeValue(ctx, p);
        if (is_host_child && !jsIsObj(direct_block_span)) {
            const st = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st)) {
                const disp = getPropCStr(ctx, st, "display");
                if (jsToBool(ctx, disp)) {
                    if (ds := valueToLowerSlice(ctx, disp, alloc)) {
                        if (std.mem.eql(u8, ds, "block")) {
                            direct_block_span = JS_DupValue(ctx, cur);
                        }
                        unsafe { alloc.free(ds); }
                    }
                }
                JS_FreeValue(ctx, disp);
            }
            JS_FreeValue(ctx, st);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    defer JS_FreeValue(ctx, existing_block);
    defer JS_FreeValue(ctx, local_container);
    defer JS_FreeValue(ctx, direct_block_span);

    if (jsIsObj(existing_block)) {
        const parent = getPropCStr(ctx, existing_block, "parentNode");
        defer JS_FreeValue(ctx, parent);
        if (!jsIsObj(parent)) return false;

        // Special case: converting <dt>/<dd> inside <dl> to a non-dt/dd block splits <dl>
        const eb_tag = getNodeTagLower(ctx, existing_block, alloc);
        const is_dt_dd = std.mem.eql(u8, eb_tag, "dt") || std.mem.eql(u8, eb_tag, "dd");
        if (eb_tag.len > 0) unsafe { alloc.free(eb_tag); }
        const target_is_dt_dd = std.mem.eql(u8, target, "dt") || std.mem.eql(u8, target, "dd");
        if (is_dt_dd && !target_is_dt_dd) {
            const p_tag = getNodeTagLower(ctx, parent, alloc);
            const parent_is_dl = std.mem.eql(u8, p_tag, "dl");
            if (p_tag.len > 0) unsafe { alloc.free(p_tag); }
            if (parent_is_dl) {
                const dl_parent = getPropCStr(ctx, parent, "parentNode");
                defer JS_FreeValue(ctx, dl_parent);
                if (jsIsObj(dl_parent)) {
                    let dl_kids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &dl_kids);
                    collectNodeChildren(ctx, parent, &dl_kids);
                    const si_dl = findDirectChildIndexForJustify(ctx, parent, dl_kids.items, existing_block);
                    let ei_dl = findDirectChildIndexForJustify(ctx, parent, dl_kids.items, ec);
                    if (ei_dl < 0) ei_dl = si_dl;
                    if (si_dl >= 0) {
                        const lo_dl: usize = @intCast(if (ei_dl < si_dl) ei_dl else si_dl);
                        const hi_dl: usize = @intCast(if (ei_dl > si_dl) ei_dl else si_dl);
                        let new_sc = sc;
                        let new_ec = ec;
                        let converted = ManagedVec<JSValue>.init(alloc);
                        defer freeJSValueList(ctx, &converted);
                        let k_dl: usize = lo_dl;
                        while (k_dl <= hi_dl) : (k_dl += 1) {
                            const item = dl_kids.items[k_dl];
                            const nb = fbCreateElem(ctx, doc, ce_fn, target);
                            if (jsIsObj(nb)) {
                                if (st_attr := callGetAttributeLower(ctx, item, "style", alloc)) {
                                    if (st_attr.len > 0) callSetAttribute(ctx, nb, "style", st_attr);
                                    unsafe { alloc.free(st_attr); }
                                }
                                fbMoveAllChildren(ctx, item, nb);
                                delRemoveChild(ctx, parent, item);
                                if (jsStrictEq(sc, item)) new_sc = nb;
                                if (jsStrictEq(ec, item)) new_ec = nb;
                                converted.push(nb) catch JS_FreeValue(ctx, nb);
                            }
                        }
                        if (lo_dl == 0) {
                            let j_dl: usize = 0;
                            while (j_dl < converted.items.len) : (j_dl += 1) {
                                fbInsertBefore(ctx, dl_parent, converted.items[j_dl], parent);
                            }
                        } else {
                            const dl_next = getPropCStr(ctx, parent, "nextSibling");
                            defer JS_FreeValue(ctx, dl_next);
                            let j_dl: usize = 0;
                            while (j_dl < converted.items.len) : (j_dl += 1) {
                                fbInsertBefore(ctx, dl_parent, converted.items[j_dl], dl_next);
                            }
                            if (hi_dl + 1 < dl_kids.items.len) {
                                const tail_dl = fbCreateElem(ctx, doc, ce_fn, "dl");
                                if (jsIsObj(tail_dl)) {
                                    let t_dl: usize = hi_dl + 1;
                                    while (t_dl < dl_kids.items.len) : (t_dl += 1) {
                                        delAppendChild(ctx, tail_dl, dl_kids.items[t_dl]);
                                    }
                                    fbInsertBefore(ctx, dl_parent, tail_dl, dl_next);
                                    JS_FreeValue(ctx, tail_dl);
                                }
                            }
                        }
                        const rem_fc = getPropCStr(ctx, parent, "firstChild");
                        const dl_empty = !jsIsObj(rem_fc);
                        JS_FreeValue(ctx, rem_fc);
                        if (dl_empty) delRemoveChild(ctx, dl_parent, parent);
                        setRangeEndpoints(ctx, range, new_sc, so, new_ec, eo);
                        return true;
                    }
                }
            }
        }

        // Check if selection spans multiple sibling formattable blocks under parent
        if (!jsStrictEq(sc, ec)) {
            let p_kids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &p_kids);
            collectNodeChildren(ctx, parent, &p_kids);
            const si_mb = findDirectChildIndexForJustify(ctx, parent, p_kids.items, existing_block);
            const ei_mb = findDirectChildIndexForJustify(ctx, parent, p_kids.items, ec);
            if (si_mb >= 0 && ei_mb >= 0 && si_mb != ei_mb) {
                const lo_mb: usize = @intCast(if (ei_mb < si_mb) ei_mb else si_mb);
                const hi_mb: usize = @intCast(if (ei_mb > si_mb) ei_mb else si_mb);
                let all_fb_mb = true;
                let ci_mb: usize = lo_mb;
                while (ci_mb <= hi_mb) : (ci_mb += 1) {
                    const item_c = p_kids.items[ci_mb];
                    if (getPropInt(ctx, item_c, "nodeType", 0) != 1) {
                        all_fb_mb = false;
                        break;
                    }
                    const ct_mb = getNodeTagLower(ctx, item_c, alloc);
                    const is_fb_c = isFormattableBlockTag(ct_mb);
                    if (ct_mb.len > 0) unsafe { alloc.free(ct_mb); }
                    if (!is_fb_c) {
                        all_fb_mb = false;
                        break;
                    }
                }
                if (all_fb_mb) {
                    let new_sc_mb = sc;
                    let new_ec_mb = ec;
                    let created_dl = false;
                    if (target_is_dt_dd) {
                        const pt_mb = getNodeTagLower(ctx, parent, alloc);
                        const p_is_dl_mb = std.mem.eql(u8, pt_mb, "dl");
                        if (pt_mb.len > 0) unsafe { alloc.free(pt_mb); }
                        created_dl = !p_is_dl_mb;
                    }
                    let dl_wrap = if (created_dl) fbCreateElem(ctx, doc, ce_fn, "dl") else jsNull();
                    defer JS_FreeValue(ctx, dl_wrap);
                    if (created_dl && jsIsObj(dl_wrap)) {
                        fbInsertBefore(ctx, parent, dl_wrap, p_kids.items[lo_mb]);
                    }
                    let k_mb: usize = lo_mb;
                    while (k_mb <= hi_mb) : (k_mb += 1) {
                        const item_m = p_kids.items[k_mb];
                        const nb_m = fbCreateElem(ctx, doc, ce_fn, target);
                        if (!jsIsObj(nb_m)) continue;
                        if (st_attr := callGetAttributeLower(ctx, item_m, "style", alloc)) {
                            if (st_attr.len > 0) callSetAttribute(ctx, nb_m, "style", st_attr);
                            unsafe { alloc.free(st_attr); }
                        }
                        if (created_dl && jsIsObj(dl_wrap)) {
                            delAppendChild(ctx, dl_wrap, nb_m);
                        } else {
                            fbInsertBefore(ctx, parent, nb_m, item_m);
                        }
                        fbMoveAllChildren(ctx, item_m, nb_m);
                        delRemoveChild(ctx, parent, item_m);
                        if (jsStrictEq(sc, item_m)) new_sc_mb = nb_m;
                        if (jsStrictEq(ec, item_m)) new_ec_mb = nb_m;
                        JS_FreeValue(ctx, nb_m);
                    }
                    setRangeEndpoints(ctx, range, new_sc_mb, so, new_ec_mb, eo);
                    return true;
                }
                // Mixed formattable blocks and inline/text siblings (e.g. <p>[foo</p>bar] or <div>[foo</div>bar])
                if (!target_is_dt_dd) {
                    let all_fb_or_inline = true;
                    let has_fb_mb = false;
                    let has_inline_mb = false;
                    let mi_mb: usize = lo_mb;
                    while (mi_mb <= hi_mb) : (mi_mb += 1) {
                        const item_m = p_kids.items[mi_mb];
                        const nt_m = getPropInt(ctx, item_m, "nodeType", 0);
                        if (nt_m == 1) {
                            const ct_m = getNodeTagLower(ctx, item_m, alloc);
                            const is_fb_m = isFormattableBlockTag(ct_m);
                            const is_blk_m = isBlockNodeForEditing(ctx, item_m);
                            if (ct_m.len > 0) unsafe { alloc.free(ct_m); }
                            if (is_fb_m) {
                                has_fb_mb = true;
                            } else if (is_blk_m) {
                                all_fb_or_inline = false;
                                break;
                            } else {
                                has_inline_mb = true;
                            }
                        } else if (nt_m == 3) {
                            has_inline_mb = true;
                        }
                    }
                    if (all_fb_or_inline && has_fb_mb && has_inline_mb) {
                        if (std.mem.eql(u8, target, "div")) {
                            // <div>[foo</div>bar] -> <div>foo</div><div>bar</div>
                            let new_sc_d = sc;
                            let new_ec_d = ec;
                            let idx_d: usize = lo_mb;
                            while (idx_d <= hi_mb) {
                                const item_d = p_kids.items[idx_d];
                                const nt_d = getPropInt(ctx, item_d, "nodeType", 0);
                                let is_fb_d = false;
                                if (nt_d == 1) {
                                    const ct_d = getNodeTagLower(ctx, item_d, alloc);
                                    is_fb_d = isFormattableBlockTag(ct_d);
                                    if (ct_d.len > 0) unsafe { alloc.free(ct_d); }
                                }
                                if (is_fb_d) {
                                    const ct_d2 = getNodeTagLower(ctx, item_d, alloc);
                                    const already_div = std.mem.eql(u8, ct_d2, "div");
                                    if (ct_d2.len > 0) unsafe { alloc.free(ct_d2); }
                                    if (!already_div) {
                                        const nb_d = fbCreateElem(ctx, doc, ce_fn, target);
                                        if (jsIsObj(nb_d)) {
                                            if (st_attr := callGetAttributeLower(ctx, item_d, "style", alloc)) {
                                                if (st_attr.len > 0) callSetAttribute(ctx, nb_d, "style", st_attr);
                                                unsafe { alloc.free(st_attr); }
                                            }
                                            fbInsertBefore(ctx, parent, nb_d, item_d);
                                            fbMoveAllChildren(ctx, item_d, nb_d);
                                            delRemoveChild(ctx, parent, item_d);
                                            if (jsStrictEq(sc, item_d)) new_sc_d = nb_d;
                                            if (jsStrictEq(ec, item_d)) new_ec_d = nb_d;
                                            JS_FreeValue(ctx, nb_d);
                                        }
                                    }
                                    idx_d += 1;
                                } else {
                                    const run_start = idx_d;
                                    while (idx_d <= hi_mb) {
                                        const cur_d = p_kids.items[idx_d];
                                        let cur_is_fb = false;
                                        if (getPropInt(ctx, cur_d, "nodeType", 0) == 1) {
                                            const ct_c = getNodeTagLower(ctx, cur_d, alloc);
                                            cur_is_fb = isFormattableBlockTag(ct_c);
                                            if (ct_c.len > 0) unsafe { alloc.free(ct_c); }
                                        }
                                        if (cur_is_fb) break;
                                        idx_d += 1;
                                    }
                                    const nb_r = fbCreateElem(ctx, doc, ce_fn, target);
                                    if (jsIsObj(nb_r)) {
                                        fbInsertBefore(ctx, parent, nb_r, p_kids.items[run_start]);
                                        let r_k: usize = run_start;
                                        while (r_k < idx_d) : (r_k += 1) {
                                            delAppendChild(ctx, nb_r, p_kids.items[r_k]);
                                        }
                                        JS_FreeValue(ctx, nb_r);
                                    }
                                }
                            }
                            setRangeEndpoints(ctx, range, new_sc_d, so, new_ec_d, eo);
                            return true;
                        } else {
                            // <p>[foo</p>bar] -> <h1>foo<br>bar</h1>
                            const merged_mb = fbCreateElem(ctx, doc, ce_fn, target);
                            if (jsIsObj(merged_mb)) {
                                defer JS_FreeValue(ctx, merged_mb);
                                let new_sc_mg = sc;
                                let new_ec_mg = ec;
                                fbInsertBefore(ctx, parent, merged_mb, p_kids.items[lo_mb]);
                                let prev_was_blk = false;
                                let k_mg: usize = lo_mb;
                                while (k_mg <= hi_mb) : (k_mg += 1) {
                                    const item_mg = p_kids.items[k_mg];
                                    let is_fb_mg = false;
                                    if (getPropInt(ctx, item_mg, "nodeType", 0) == 1) {
                                        const ct_mg = getNodeTagLower(ctx, item_mg, alloc);
                                        is_fb_mg = isFormattableBlockTag(ct_mg);
                                        if (ct_mg.len > 0) unsafe { alloc.free(ct_mg); }
                                    }
                                    if (k_mg > lo_mb && (prev_was_blk || is_fb_mg)) {
                                        const br_el = fbCreateElem(ctx, doc, ce_fn, "br");
                                        if (jsIsObj(br_el)) {
                                            delAppendChild(ctx, merged_mb, br_el);
                                            JS_FreeValue(ctx, br_el);
                                        }
                                    }
                                    if (is_fb_mg) {
                                        fbMoveAllChildren(ctx, item_mg, merged_mb);
                                        delRemoveChild(ctx, parent, item_mg);
                                        if (jsStrictEq(sc, item_mg)) new_sc_mg = merged_mb;
                                        if (jsStrictEq(ec, item_mg)) new_ec_mg = merged_mb;
                                    } else {
                                        delAppendChild(ctx, merged_mb, item_mg);
                                    }
                                    prev_was_blk = is_fb_mg;
                                }
                                setRangeEndpoints(ctx, range, new_sc_mg, so, new_ec_mg, eo);
                                return true;
                            }
                        }
                    }
                }
            }
        }

        // Special case: selection covers a strict subset of <br>-separated lines inside existing_block
        if (!target_is_dt_dd && !jsStrictEq(sc, existing_block) && !jsStrictEq(ec, existing_block)) {
            let eb_kids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &eb_kids);
            collectNodeChildren(ctx, existing_block, &eb_kids);
            let br_count: usize = 0;
            let bki: usize = 0;
            while (bki < eb_kids.items.len) : (bki += 1) {
                const kt = getNodeTagLower(ctx, eb_kids.items[bki], alloc);
                const is_br_k = std.mem.eql(u8, kt, "br");
                if (kt.len > 0) unsafe { alloc.free(kt); }
                if (is_br_k) br_count += 1;
            }
            if (br_count > 0) {
                const si_br = findDirectChildIndexForJustify(ctx, existing_block, eb_kids.items, sc);
                const ei_br = findDirectChildIndexForJustify(ctx, existing_block, eb_kids.items, ec);
                if (si_br >= 0 && ei_br >= 0) {
                    let lo_br: usize = @intCast(if (ei_br < si_br) ei_br else si_br);
                    let hi_br: usize = @intCast(if (ei_br > si_br) ei_br else si_br);
                    while (lo_br > 0) {
                        const kt_l = getNodeTagLower(ctx, eb_kids.items[lo_br - 1], alloc);
                        const is_br_l = std.mem.eql(u8, kt_l, "br");
                        if (kt_l.len > 0) unsafe { alloc.free(kt_l); }
                        if (is_br_l) break;
                        lo_br -= 1;
                    }
                    while (hi_br + 1 < eb_kids.items.len) {
                        const kt_r = getNodeTagLower(ctx, eb_kids.items[hi_br + 1], alloc);
                        const is_br_r = std.mem.eql(u8, kt_r, "br");
                        if (kt_r.len > 0) unsafe { alloc.free(kt_r); }
                        if (is_br_r) break;
                        hi_br += 1;
                    }
                    if (lo_br > 0 || hi_br + 1 < eb_kids.items.len) {
                        const orig_tag = getNodeTagLower(ctx, existing_block, alloc);
                        defer if (orig_tag.len > 0) unsafe { alloc.free(orig_tag); }
                        const orig_style = callGetAttributeLower(ctx, existing_block, "style", alloc);
                        defer if (orig_style != null) unsafe { alloc.free(orig_style.?); }
                        const mid_blk = fbCreateElem(ctx, doc, ce_fn, target);
                        if (jsIsObj(mid_blk) && orig_tag.len > 0) {
                            defer JS_FreeValue(ctx, mid_blk);
                            if (st_a := orig_style) {
                                if (st_a.len > 0) callSetAttribute(ctx, mid_blk, "style", st_a);
                            }
                            if (lo_br > 0) {
                                const head_blk = fbCreateElem(ctx, doc, ce_fn, orig_tag);
                                if (jsIsObj(head_blk)) {
                                    if (st_a := orig_style) {
                                        if (st_a.len > 0) callSetAttribute(ctx, head_blk, "style", st_a);
                                    }
                                    let hk: usize = 0;
                                    while (hk + 1 < lo_br) : (hk += 1) {
                                        delAppendChild(ctx, head_blk, eb_kids.items[hk]);
                                    }
                                    fbInsertBefore(ctx, parent, head_blk, existing_block);
                                    JS_FreeValue(ctx, head_blk);
                                }
                            }
                            let mk: usize = lo_br;
                            while (mk <= hi_br) : (mk += 1) {
                                delAppendChild(ctx, mid_blk, eb_kids.items[mk]);
                            }
                            fbInsertBefore(ctx, parent, mid_blk, existing_block);
                            if (hi_br + 1 < eb_kids.items.len) {
                                const tail_blk = fbCreateElem(ctx, doc, ce_fn, orig_tag);
                                if (jsIsObj(tail_blk)) {
                                    if (st_a := orig_style) {
                                        if (st_a.len > 0) callSetAttribute(ctx, tail_blk, "style", st_a);
                                    }
                                    let tk: usize = hi_br + 2;
                                    while (tk < eb_kids.items.len) : (tk += 1) {
                                        delAppendChild(ctx, tail_blk, eb_kids.items[tk]);
                                    }
                                    fbInsertBefore(ctx, parent, tail_blk, existing_block);
                                    JS_FreeValue(ctx, tail_blk);
                                }
                            }
                            delRemoveChild(ctx, parent, existing_block);
                            setRangeEndpoints(ctx, range, sc, so, ec, eo);
                            return true;
                        }
                    }
                }
            }
        }

        // Special case: <div>[foo<p>bar]</p></div> -> <p>foo</p><div><p>bar</p></div>
        if (!target_is_dt_dd && !std.mem.eql(u8, target, "div")) {
            const eb_t2 = getNodeTagLower(ctx, existing_block, alloc);
            const eb_is_div = std.mem.eql(u8, eb_t2, "div");
            if (eb_t2.len > 0) unsafe { alloc.free(eb_t2); }
            if (eb_is_div) {
                let eb_kids_d = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &eb_kids_d);
                collectNodeChildren(ctx, existing_block, &eb_kids_d);
                let first_blk_d: usize = eb_kids_d.items.len;
                let di_k: usize = 0;
                while (di_k < eb_kids_d.items.len) : (di_k += 1) {
                    if (isBlockNodeForEditing(ctx, eb_kids_d.items[di_k])) {
                        first_blk_d = di_k;
                        break;
                    }
                }
                if (first_blk_d > 0 && first_blk_d < eb_kids_d.items.len) {
                    const nb_lead = fbCreateElem(ctx, doc, ce_fn, target);
                    if (jsIsObj(nb_lead)) {
                        defer JS_FreeValue(ctx, nb_lead);
                        fbInsertBefore(ctx, parent, nb_lead, existing_block);
                        let lk: usize = 0;
                        while (lk < first_blk_d) : (lk += 1) {
                            delAppendChild(ctx, nb_lead, eb_kids_d.items[lk]);
                        }
                        setRangeEndpoints(ctx, range, sc, so, ec, eo);
                        return true;
                    }
                }
            }
        }

        const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
        if (!jsIsObj(new_blk)) return false;
        defer JS_FreeValue(ctx, new_blk);
        // Preserve style attribute if present
        if (st_attr := callGetAttributeLower(ctx, existing_block, "style", alloc)) {
            if (st_attr.len > 0) callSetAttribute(ctx, new_blk, "style", st_attr);
            unsafe { alloc.free(st_attr); }
        }
        let wrap_node = JS_DupValue(ctx, new_blk);
        if (target_is_dt_dd) {
            const pt_dl = getNodeTagLower(ctx, parent, alloc);
            const p_is_dl = std.mem.eql(u8, pt_dl, "dl");
            if (pt_dl.len > 0) unsafe { alloc.free(pt_dl); }
            if (!p_is_dl) {
                const dl_el = fbCreateElem(ctx, doc, ce_fn, "dl");
                if (jsIsObj(dl_el)) {
                    delAppendChild(ctx, dl_el, new_blk);
                    JS_FreeValue(ctx, wrap_node);
                    wrap_node = dl_el;
                }
            }
        }
        fbInsertBefore(ctx, parent, wrap_node, existing_block);
        JS_FreeValue(ctx, wrap_node);
        fbMoveAllChildren(ctx, existing_block, new_blk);
        delRemoveChild(ctx, parent, existing_block);
        const new_sc = if (jsStrictEq(sc, existing_block)) new_blk else sc;
        const new_ec = if (jsStrictEq(ec, existing_block)) new_blk else ec;
        setRangeEndpoints(ctx, range, new_sc, so, new_ec, eo);
        return true;
    }

    if (jsIsObj(direct_block_span)) {
        const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
        if (!jsIsObj(new_blk)) return false;
        defer JS_FreeValue(ctx, new_blk);
        fbInsertBefore(ctx, host, new_blk, direct_block_span);
        delAppendChild(ctx, new_blk, direct_block_span);
        if (jsStrictEq(sc, host) && jsStrictEq(ec, host)) {
            setRangeEndpoints(ctx, range, new_blk, 0, new_blk, 1);
        } else {
            setRangeEndpoints(ctx, range, sc, so, ec, eo);
        }
        return true;
    }

    // Wrap direct children of container (local td/th/li or editing host)
    if (jsIsObj(local_container)) {
        const lc_tag = getNodeTagLower(ctx, local_container, alloc);
        const lc_is_li = std.mem.eql(u8, lc_tag, "li");
        if (lc_tag.len > 0) unsafe { alloc.free(lc_tag); }
        if (lc_is_li && std.mem.eql(u8, target, "div")) {
            let anc = getPropCStr(ctx, local_container, "parentNode");
            let has_div_anc = false;
            while (jsIsObj(anc)) {
                if (jsStrictEq(anc, host)) break;
                if (getPropInt(ctx, anc, "nodeType", 0) != 1) break;
                const atag = getNodeTagLower(ctx, anc, alloc);
                const is_div_a = std.mem.eql(u8, atag, "div");
                if (atag.len > 0) unsafe { alloc.free(atag); }
                if (is_div_a) {
                    has_div_anc = true;
                    break;
                }
                const next_a = getPropCStr(ctx, anc, "parentNode");
                JS_FreeValue(ctx, anc);
                anc = next_a;
            }
            JS_FreeValue(ctx, anc);
            if (has_div_anc) {
                setRangeEndpoints(ctx, range, sc, so, ec, eo);
                return true;
            }
        }
    }
    const container = if (jsIsObj(local_container)) local_container else host;
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0) return false;

    let start_idx: usize = 0;
    let end_idx: usize = kids.items.len;
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container)) {
        if (eo > so) {
            start_idx = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
            end_idx = @min(@as(usize, @intCast(eo)), kids.items.len);
        } else {
            // Collapsed cursor directly in container: wrap surrounding inline run only
            let anchor: usize = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
            if (anchor >= kids.items.len) anchor = kids.items.len - 1;
            start_idx = anchor;
            end_idx = anchor + 1;
            while (start_idx > 0 && !isBlockNodeForEditing(ctx, kids.items[start_idx - 1])) {
                start_idx -= 1;
            }
            while (end_idx < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[end_idx])) {
                end_idx += 1;
            }
        }
    } else {
        const si = findDirectChildIndexForJustify(ctx, container, kids.items, sc);
        const ei = findDirectChildIndexForJustify(ctx, container, kids.items, ec);
        if (si >= 0) {
            let lo_i = si;
            let hi_i = si;
            if (ei >= 0) {
                if (ei < lo_i) lo_i = ei;
                if (ei > hi_i) hi_i = ei;
            }
            start_idx = @as(usize, @intCast(lo_i));
            end_idx = @as(usize, @intCast(hi_i + 1));
            while (start_idx > 0 && !isBlockNodeForEditing(ctx, kids.items[start_idx - 1])) {
                start_idx -= 1;
            }
            while (end_idx < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[end_idx])) {
                end_idx += 1;
            }
        }
    }
    if (start_idx >= end_idx) return false;

    // Special case: all selected direct children are formattable blocks (e.g. {<p><p> <p>foo</p>})
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container) && eo > so) {
        let all_fb = true;
        let chk: usize = start_idx;
        while (chk < end_idx) : (chk += 1) {
            if (getPropInt(ctx, kids.items[chk], "nodeType", 0) != 1) {
                all_fb = false;
                break;
            }
            const kt = getNodeTagLower(ctx, kids.items[chk], alloc);
            const is_fb_k = isFormattableBlockTag(kt);
            if (kt.len > 0) unsafe { alloc.free(kt); }
            if (!is_fb_k) {
                all_fb = false;
                break;
            }
        }
        if (all_fb) {
            let pending_ws = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &pending_ws);
            let created_cnt: i32 = 0;
            let bi: usize = start_idx;
            while (bi < end_idx) : (bi += 1) {
                const blk = kids.items[bi];
                if (!fbNodeHasVisibleContent(ctx, blk, alloc)) {
                    let bkids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &bkids);
                    collectNodeChildren(ctx, blk, &bkids);
                    let wk: usize = 0;
                    while (wk < bkids.items.len) : (wk += 1) {
                        pending_ws.push(JS_DupValue(ctx, bkids.items[wk])) catch {};
                    }
                    delRemoveChild(ctx, container, blk);
                } else {
                    const nb = fbCreateElem(ctx, doc, ce_fn, target);
                    if (jsIsObj(nb)) {
                        if (st_attr := callGetAttributeLower(ctx, blk, "style", alloc)) {
                            if (st_attr.len > 0) callSetAttribute(ctx, nb, "style", st_attr);
                            unsafe { alloc.free(st_attr); }
                        }
                        fbInsertBefore(ctx, container, nb, blk);
                        let pw: usize = 0;
                        while (pw < pending_ws.items.len) : (pw += 1) {
                            delAppendChild(ctx, nb, pending_ws.items[pw]);
                        }
                        freeJSValueList(ctx, &pending_ws);
                        fbMoveAllChildren(ctx, blk, nb);
                        delRemoveChild(ctx, container, blk);
                        JS_FreeValue(ctx, nb);
                        created_cnt += 1;
                    }
                }
            }
            if (created_cnt > 0) {
                const s_off: i32 = @intCast(start_idx);
                setRangeEndpoints(ctx, range, container, s_off, container, s_off + created_cnt);
                return true;
            }
        }
    }

    const target_is_dt_dd_w = std.mem.eql(u8, target, "dt") || std.mem.eql(u8, target, "dd");
    // Mixed inline/text + formattable blocks (e.g. [foo<p>bar]</p> or {<p>foo</p>ba]r)
    if (!target_is_dt_dd_w && !std.mem.eql(u8, target, "div")) {
        let all_fb_or_inline_w = true;
        let has_fb_w = false;
        let has_inline_w = false;
        let wi: usize = start_idx;
        while (wi < end_idx) : (wi += 1) {
            const item_w = kids.items[wi];
            const nt_w = getPropInt(ctx, item_w, "nodeType", 0);
            if (nt_w == 1) {
                const ct_w = getNodeTagLower(ctx, item_w, alloc);
                const is_fb_w = isFormattableBlockTag(ct_w);
                const is_blk_w = isBlockNodeForEditing(ctx, item_w);
                if (ct_w.len > 0) unsafe { alloc.free(ct_w); }
                if (is_fb_w) {
                    has_fb_w = true;
                } else if (is_blk_w) {
                    all_fb_or_inline_w = false;
                    break;
                } else {
                    has_inline_w = true;
                }
            } else if (nt_w == 3) {
                has_inline_w = true;
            }
        }
        if (all_fb_or_inline_w && has_fb_w && has_inline_w) {
            const merged_w = fbCreateElem(ctx, doc, ce_fn, target);
            if (jsIsObj(merged_w)) {
                defer JS_FreeValue(ctx, merged_w);
                let new_sc_w = sc;
                let new_ec_w = ec;
                fbInsertBefore(ctx, container, merged_w, kids.items[start_idx]);
                let prev_was_blk_w = false;
                let kw: usize = start_idx;
                while (kw < end_idx) : (kw += 1) {
                    const item_mw = kids.items[kw];
                    let is_fb_mw = false;
                    if (getPropInt(ctx, item_mw, "nodeType", 0) == 1) {
                        const ct_mw = getNodeTagLower(ctx, item_mw, alloc);
                        is_fb_mw = isFormattableBlockTag(ct_mw);
                        if (ct_mw.len > 0) unsafe { alloc.free(ct_mw); }
                    }
                    if (kw > start_idx && (prev_was_blk_w || is_fb_mw)) {
                        const br_w = fbCreateElem(ctx, doc, ce_fn, "br");
                        if (jsIsObj(br_w)) {
                            delAppendChild(ctx, merged_w, br_w);
                            JS_FreeValue(ctx, br_w);
                        }
                    }
                    if (is_fb_mw) {
                        fbMoveAllChildren(ctx, item_mw, merged_w);
                        delRemoveChild(ctx, container, item_mw);
                        if (jsStrictEq(sc, item_mw)) new_sc_w = merged_w;
                        if (jsStrictEq(ec, item_mw)) new_ec_w = merged_w;
                    } else {
                        delAppendChild(ctx, merged_w, item_mw);
                    }
                    prev_was_blk_w = is_fb_mw;
                }
                setRangeEndpoints(ctx, range, new_sc_w, so, new_ec_w, eo);
                return true;
            }
        }
    }

    const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
    if (!jsIsObj(new_blk)) return false;
    defer JS_FreeValue(ctx, new_blk);

    fbInsertBefore(ctx, container, new_blk, kids.items[start_idx]);
    let m: usize = start_idx;
    while (m < end_idx) : (m += 1) {
        delAppendChild(ctx, new_blk, kids.items[m]);
    }
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container)) {
        if (eo > so) {
            setRangeEndpoints(ctx, range, new_blk, 0, new_blk, @as(i32, @intCast(end_idx - start_idx)));
        } else {
            const rel_off: i32 = so - @as(i32, @intCast(start_idx));
            setRangeEndpoints(ctx, range, new_blk, rel_off, new_blk, rel_off);
        }
    } else {
        setRangeEndpoints(ctx, range, sc, so, ec, eo);
    }
    return true;
}


fn isRemoveFormatCandidateTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "abbr") ||
        std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") ||
        std.mem.eql(u8, tag, "bdi") ||
        std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "blink") ||
        std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") ||
        std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "ins") ||
        std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "mark") ||
        std.mem.eql(u8, tag, "nobr") ||
        std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") ||
        std.mem.eql(u8, tag, "small") ||
        std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") ||
        std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "tt") ||
        std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var");
}


fn isRemoveFormatCandidateNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok = isRemoveFormatCandidateTag(tag);
    if (tag.len > 0) unsafe { alloc.free(tag); }
    return ok;
}


fn rfIsPushableInlineProp(prop_lower: []const u8): bool {
    return std.mem.eql(u8, prop_lower, "font-weight") ||
        std.mem.eql(u8, prop_lower, "font-style") ||
        std.mem.eql(u8, prop_lower, "text-decoration") ||
        std.mem.eql(u8, prop_lower, "text-decoration-line") ||
        std.mem.eql(u8, prop_lower, "color") ||
        std.mem.eql(u8, prop_lower, "font-family") ||
        std.mem.eql(u8, prop_lower, "font-size");
}


pub fn rfPushDownBlockInlineStyles(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    block: JSValue,
    selected: []const JSValue,
    style_with_css: bool,
    alloc: std.mem.Allocator,
) {
    let st_raw: []u8 = [];
    if (s := callGetAttributeExact(ctx, block, "style", alloc)) {
        st_raw = s;
    } else return;
    defer unsafe { alloc.free(st_raw); }

    let kept = OwnedBytes.init(std.heap.c_allocator);
    defer kept.deinit();
    let pushed = OwnedBytes.init(std.heap.c_allocator);
    defer pushed.deinit();

    let pushed_count: usize = 0;
    let only_bold = false;
    let only_italic = false;
    let only_underline = false;
    let only_strike = false;

    let it = std.mem.splitScalar(u8, st_raw, ';');
    while (decl := it.next()) {
        const trimmed = std.mem.trim(u8, decl, " \t\r\n");
        if (trimmed.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
            const prop_raw = std.mem.trim(u8, trimmed[0..colon], " \t\r\n");
            const val_raw = std.mem.trim(u8, trimmed[colon + 1 ..], " \t\r\n");
            let prop_buf: [64]u8 = undefined;
            const plen = if (prop_raw.len < prop_buf.len) prop_raw.len else prop_buf.len;
            let pi: usize = 0;
            while (pi < plen) : (pi += 1) {
                prop_buf[pi] = std.ascii.toLower(prop_raw[pi]);
            }
            const prop_lower = prop_buf[0..plen];
            if (rfIsPushableInlineProp(prop_lower)) {
                if (pushed.items.len > 0) pushed.appendSlice("; ") catch {};
                pushed.appendSlice(prop_lower) catch {};
                pushed.appendSlice(":") catch {};
                pushed.appendSlice(val_raw) catch {};
                pushed_count += 1;
                if (pushed_count == 1) {
                    if (std.mem.eql(u8, prop_lower, "font-weight")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "bold") || std.ascii.eqlIgnoreCase(val_raw, "bolder") ||
                            std.mem.eql(u8, val_raw, "700") || std.mem.eql(u8, val_raw, "800") || std.mem.eql(u8, val_raw, "900"))
                        {
                            only_bold = true;
                        }
                    } else if (std.mem.eql(u8, prop_lower, "font-style")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "italic")) {
                            only_italic = true;
                        }
                    } else if (std.mem.eql(u8, prop_lower, "text-decoration") || std.mem.eql(u8, prop_lower, "text-decoration-line")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "underline")) {
                            only_underline = true;
                        } else if (std.ascii.eqlIgnoreCase(val_raw, "line-through")) {
                            only_strike = true;
                        }
                    }
                } else {
                    only_bold = false;
                    only_italic = false;
                    only_underline = false;
                    only_strike = false;
                }
                continue;
            }
        }
        if (kept.items.len > 0) kept.appendSlice("; ") catch {};
        kept.appendSlice(trimmed) catch {};
    }

    if (pushed_count == 0) return;

    if (kept.items.len == 0) {
        callRemoveAttribute(ctx, block, "style");
    } else {
        callSetAttribute(ctx, block, "style", kept.items);
    }

    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, block, &kids);

    let ki: usize = 0;
    while (ki < kids.items.len) : (ki += 1) {
        const ch = kids.items[ki];
        if (rfNodeContainsAny(ctx, ch, selected)) continue;
        let wrapper = jsNull();
        if (!style_with_css && only_bold) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "b");
        } else if (!style_with_css && only_italic) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "i");
        } else if (!style_with_css && only_underline) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "u");
        } else if (!style_with_css && only_strike) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "s");
        } else {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "span");
            if (jsIsObj(wrapper)) {
                callSetAttribute(ctx, wrapper, "style", pushed.items);
            }
        }
        if (jsIsObj(wrapper)) {
            fbInsertBefore(ctx, block, wrapper, ch);
            delAppendChild(ctx, wrapper, ch);
            JS_FreeValue(ctx, wrapper);
        }
    }
}


pub fn performRemoveFormat(ctx: *JSContext, doc: JSValue, range: JSValue, st: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const swc_v = getPropCStr(ctx, st, "styleWithCSS");
    const style_with_css = jsToBool(ctx, swc_v);
    JS_FreeValue(ctx, swc_v);

    clearAllStyleOverrides(ctx, st);
    clearAllValueOverrides(ctx, st);

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && so == eo) return true;

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    if (texts.items.len == 0) return true;

    let selected = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &selected);
    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const t = texts.items[ti];
        if (!isNodeEditable(ctx, t)) continue;
        const part = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        if (jsIsObj(part)) {
            selected.push(part) catch JS_FreeValue(ctx, part);
        }
    }
    if (selected.items.len == 0) return true;

    let si: usize = 0;
    while (si < selected.items.len) : (si += 1) {
        const node = selected.items[si];
        let guard: usize = 0;
        while (guard < 64) : (guard += 1) {
            const p = getPropCStr(ctx, node, "parentNode");
            const is_cand = isRemoveFormatCandidateNode(ctx, p, host, alloc);
            JS_FreeValue(ctx, p);
            if (!is_cand) break;
            rfSplitParentAroundNode(ctx, node);
        }
        // Also unwrap any removeFormat candidate ancestor above non-candidate blocks (e.g. <b><p ...>...</p></b>)
        // and push down pushable inline styles on non-candidate block ancestors (e.g. <p style="font-weight: bold">).
        let outer_guard: usize = 0;
        while (outer_guard < 32) : (outer_guard += 1) {
            let split_any = false;
            let child_on_path = JS_DupValue(ctx, node);
            let anc = getPropCStr(ctx, node, "parentNode");
            let walk_guard: usize = 0;
            while (jsIsObj(anc) && !jsStrictEq(anc, host) && walk_guard < 64) : (walk_guard += 1) {
                if (isRemoveFormatCandidateNode(ctx, anc, host, alloc)) {
                    rfSplitParentAroundNode(ctx, child_on_path);
                    split_any = true;
                    break;
                }
                if (JS_IsFunction(ctx, ce_fn) && getPropInt(ctx, anc, "nodeType", 0) == 1 && isNodeEditable(ctx, anc)) {
                    rfPushDownBlockInlineStyles(ctx, doc, ce_fn, anc, selected.items, style_with_css, alloc);
                }
                const next_anc = getPropCStr(ctx, anc, "parentNode");
                JS_FreeValue(ctx, child_on_path);
                child_on_path = anc;
                anc = next_anc;
            }
            JS_FreeValue(ctx, child_on_path);
            JS_FreeValue(ctx, anc);
            if (!split_any) break;
        }
    }

    setRangeAroundSelectedNodes(ctx, range, selected.items[0], selected.items[selected.items.len - 1]);
    return true;
}
