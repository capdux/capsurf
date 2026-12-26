// src/js/impl/editing/editing_insert_text_para.cp
// W3C Editing insertion commands: insertParagraph, insertText

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_GetPropertyUint32,
    JS_IsFunction, JS_SetPropertyStr, jsBool, jsInt, jsIsException, jsIsNull, jsIsUndefined,
    jsNewString, jsNull, jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    callGetAttributeExact, callRemoveAttribute, callSetAttribute, collectNodeChildren,
    collectRangeTextNodes, extractStyleAttrPropLower, freeJSValueList, getComputedStyleProp,
    getEditingHost, getNodeTagLower, getNodeTextLen, isAllAsciiWhitespace, isBlockNodeForEditing,
    isNodeEditable, isNodeStyledForCommand, setRangeEndpoints, utf16LenOfUtf8,
    utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import {
    delCanonicalizeSpacesAfterDelete, delFindAdjacentTextInBlock, delFindEnclosingBlock,
    delMergeBlocks, delPruneEmptyInlineAncestors,
} from "./editing_delete_helpers.cp";
import {
    callRangeDeleteContents, clearAllStyleOverrides, clearAllValueOverrides, delAppendChild,
    delGetChildAt, delGetChildCount, delGetIndexInParent, delInsertBefore, delIsAncestorOrSelf,
    delIsBrNode, delIsTableBoundaryElem, delRemoveChild, fbCollectCellsRecursive, fbCreateElem,
    fbInsertBefore, fbMoveAllChildren, findDirectChildIndexForJustify,
    getInnerFontSizeOverrideSlice, getValueOverrideSlice, hasAnyBoolStyleOverride,
    hrDeleteSelectionNoMerge, hrFindAncestorCell, hrGetNodeLen, ipIsFlexOrGridDisplay,
    isElemEmptyOrEmptyTextOnly, itCountCollapsedSpaces, itFirstTextAtRangeStart,
    itHasLeadingSpaceOrNbsp, itHasTrailingSpaceOrNbsp, itHasVisibleAfterInBlock,
    itHasVisibleBeforeInBlock, itInlineElemHasVisibleBoxStyle, itIsAllAsciiSpaces,
    itIsFlexOrGridItem, itOnlyEmptyInlineAfter, lbCreateBr, lbGetWhiteSpaceMode, listIsInSubtree,
    pruneEmptyInlineSubtree, rfCloneShallowWithoutId, syncOverridesWithRange,
} from "./editing_dom_utils.cp";
import { applyBoolStyleOverridesToNode } from "./editing_inline_bool.cp";
import { wrapNodeWithLinkOverride, wrapNodeWithStyleOverride } from "./editing_inline_value.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

fn nodeHasOwnContentEditableTrue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const get_attr = getPropCStr(ctx, node, "getAttribute");
    if (!JS_IsFunction(ctx, get_attr)) {
        JS_FreeValue(ctx, get_attr);
        return false;
    }
    const ce_key = jsNewString(ctx, "contenteditable");
    let args: [1]JSValue = [ce_key];
    const ce_val = unsafe { JS_Call(ctx, get_attr, node, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, ce_key);
    JS_FreeValue(ctx, get_attr);
    if (jsIsException(ce_val)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ce_val);
    if (jsIsNull(ce_val) || jsIsUndefined(ce_val)) return false;
    if (s := valueToLowerSlice(ctx, ce_val, alloc)) {
        defer unsafe { alloc.free(s); }
        return !std.mem.eql(u8, s, "false");
    }
    return true;
}


fn itCanonicalizeInsertedSpace(
    ctx: *JSContext,
    tn: JSValue,
    host: JSValue,
    full_buf: []const u8,
    ins_byte_start: usize,
    ins_byte_end: usize,
    alloc: std.mem.Allocator,
): i32 {
    // Expand [run_start, run_end) across contiguous ' ' and U+00A0 (\xC2\xA0)
    let run_start = ins_byte_start;
    while (run_start > 0) {
        if (full_buf[run_start - 1] == ' ') {
            run_start -= 1;
        } else if (run_start >= 2 && full_buf[run_start - 2] == 0xC2 && full_buf[run_start - 1] == 0xA0) {
            run_start -= 2;
        } else {
            break;
        }
    }
    let run_end = ins_byte_end;
    while (run_end < full_buf.len) {
        if (full_buf[run_end] == ' ') {
            run_end += 1;
        } else if (run_end + 1 < full_buf.len && full_buf[run_end] == 0xC2 && full_buf[run_end + 1] == 0xA0) {
            run_end += 2;
        } else {
            break;
        }
    }

    let at_inline_start = false;
    if (run_start == 0 && ins_byte_start == 0 && ins_byte_end == 1) {
        const ps = getPropCStr(ctx, tn, "previousSibling");
        if (!jsIsObj(ps)) {
            const par = getPropCStr(ctx, tn, "parentNode");
            if (jsIsObj(par) && !(jsIsObj(host) && jsStrictEq(par, host)) && !isBlockNodeForEditing(ctx, par)) {
                at_inline_start = true;
            }
            JS_FreeValue(ctx, par);
        }
        JS_FreeValue(ctx, ps);
    }
    const nb_start = (run_start == 0) && (at_inline_start || !itHasVisibleBeforeInBlock(ctx, tn, host, alloc));
    const nb_end = (run_end == full_buf.len) && !itHasVisibleAfterInBlock(ctx, tn, host, alloc);

    let before_has_nbsp = false;
    let after_has_nbsp = false;
    let before_cnt = itCountCollapsedSpaces(full_buf[run_start..ins_byte_start], &before_has_nbsp);
    let after_cnt = itCountCollapsedSpaces(full_buf[ins_byte_end..run_end], &after_has_nbsp);

    // Collapse invisible leading/trailing ASCII spaces at block boundaries
    if (nb_start && !before_has_nbsp) {
        before_cnt = 0;
        if (!after_has_nbsp) after_cnt = 0;
    }
    if (nb_end && !after_has_nbsp) {
        after_cnt = 0;
        if (!before_has_nbsp) before_cnt = 0;
    }

    let ins_has_nbsp = false;
    const ins_cnt = if (itIsAllAsciiSpaces(full_buf[ins_byte_start..ins_byte_end]))
        ins_byte_end - ins_byte_start
    else
        itCountCollapsedSpaces(full_buf[ins_byte_start..ins_byte_end], &ins_has_nbsp);
    const total_n = before_cnt + ins_cnt + after_cnt;

    let out = OwnedBytes.init(std.heap.c_allocator);
    defer out.deinit();
    out.appendSlice(full_buf[0..run_start]) catch return utf16LenOfUtf8(full_buf[0..ins_byte_end]);

    if (total_n == 1) {
        if (nb_start || nb_end) {
            out.appendSlice("\xC2\xA0") catch {};
        } else {
            out.appendByte(' ') catch {};
        }
    } else if (total_n >= 2) {
        let rem = total_n;
        if (nb_start) {
            out.appendSlice("\xC2\xA0") catch {};
            rem -= 1;
        }
        const body_n = if (nb_end && rem > 0) rem - 1 else rem;
        let k: usize = 0;
        while (k < body_n) : (k += 1) {
            if ((k & 1) == 0) {
                out.appendByte(' ') catch {};
            } else {
                out.appendSlice("\xC2\xA0") catch {};
            }
        }
        if (nb_end) {
            out.appendSlice("\xC2\xA0") catch {};
        }
    }

    out.appendSlice(full_buf[run_end..full_buf.len]) catch {};
    unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out.items)); }
    return utf16LenOfUtf8(full_buf[0..run_start]) + @as(i32, @intCast(before_cnt + ins_cnt));
}


fn ipIsProhibitedParagraphChildTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") || std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "caption") || std.mem.eql(u8, tag, "center") ||
        std.mem.eql(u8, tag, "col") || std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "dd") || std.mem.eql(u8, tag, "details") ||
        std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "fieldset") || std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "figure") || std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "form") || std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") || std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") || std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "menu") || std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section") || std.mem.eql(u8, tag, "summary") ||
        std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "th") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tr") || std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "xmp");
}


fn ipIsProhibitedParagraphChildNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const res = ipIsProhibitedParagraphChildTag(tag);
    if (tag.len > 0) unsafe { alloc.free(tag); }
    return res;
}


fn ipIsSingleLineContainerTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "listing") || std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "dd");
}


fn ipIsBrNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_br = std.mem.eql(u8, tag, "br");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    return is_br;
}


fn ipIsSingleLineContainerNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const res = ipIsSingleLineContainerTag(tag);
    const is_void = std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "wbr");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (res) return true;
    if (is_void) return false;
    const p = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (jsIsObj(p) && !jsStrictEq(p, host) && ipIsFlexOrGridDisplay(ctx, p, alloc)) {
        return true;
    }
    return false;
}


fn ipIsHeadingTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6");
}


fn ipIsAllowedChildOfP(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 9 || nt == 10 || nt == 11) return false;
    if (nt != 1) return true;
    return !ipIsProhibitedParagraphChildNode(ctx, node, alloc);
}


fn ipIsTableOrListStructParent(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "colgroup") || std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "plaintext") ||
        std.mem.eql(u8, tag, "xmp");
}


fn ipIsAllowedChildTagOfNode(ctx: *JSContext, child_tag: []const u8, parent: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(parent)) return false;
    const pnt = getPropInt(ctx, parent, "nodeType", 0);
    if (pnt != 1) return false;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    const bad_p = ipIsTableOrListStructParent(ptag);
    if (ptag.len > 0) unsafe { alloc.free(ptag); }
    if (bad_p) return false;
    if (ipIsProhibitedParagraphChildTag(child_tag)) {
        let cur = JS_DupValue(ctx, parent);
        let g: usize = 0;
        while (jsIsObj(cur) && g < 64) : (g += 1) {
            if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
                const ct = getNodeTagLower(ctx, cur, alloc);
                const inline_only = std.mem.eql(u8, ct, "p") || ipIsHeadingTag(ct) ||
                    std.mem.eql(u8, ct, "pre") || std.mem.eql(u8, ct, "address") ||
                    std.mem.eql(u8, ct, "listing") || std.mem.eql(u8, ct, "span") ||
                    std.mem.eql(u8, ct, "a") || std.mem.eql(u8, ct, "b") ||
                    std.mem.eql(u8, ct, "i") || std.mem.eql(u8, ct, "u") ||
                    std.mem.eql(u8, ct, "em") || std.mem.eql(u8, ct, "strong") ||
                    std.mem.eql(u8, ct, "font") || std.mem.eql(u8, ct, "code") ||
                    std.mem.eql(u8, ct, "dt");
                if (ct.len > 0) unsafe { alloc.free(ct); }
                if (inline_only) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    return true;
}


fn ipIsNodeVisibleDepth(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth > 32) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        let s: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (sv := valueToSlice(ctx, dv, alloc)) s = sv;
        }
        JS_FreeValue(ctx, dv);
        defer if (s.len > 0) unsafe { alloc.free(s); }
        if (s.len == 0) return false;
        if (!isAllAsciiWhitespace(s)) return true;
        const ws = lbGetWhiteSpaceMode(ctx, node, alloc);
        return ws == 1 || ws == 2;
    }
    if (nt == 1) {
        if (disp := getComputedStyleProp(ctx, node, "display", alloc)) {
            const is_none = std.ascii.eqlIgnoreCase(disp, "none");
            unsafe { alloc.free(disp); }
            if (is_none) return false;
        }
        const tag = getNodeTagLower(ctx, node, alloc);
        const is_leaf_vis = std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") ||
            std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "input") ||
            std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "iframe") ||
            std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "audio") ||
            std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "svg") ||
            std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "embed");
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_leaf_vis) return true;
        if (isBlockNodeForEditing(ctx, node)) return true;
        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (ipIsNodeVisibleDepth(ctx, kids.items[i], alloc, depth + 1)) return true;
        }
    }
    return false;
}


fn ipContainerHasVisibleChild(ctx: *JSContext, container: JSValue, alloc: std.mem.Allocator): bool {
    if (jsIsObj(container) && getPropInt(ctx, container, "nodeType", 0) == 1) {
        if (disp := getComputedStyleProp(ctx, container, "display", alloc)) {
            const is_none = std.ascii.eqlIgnoreCase(disp, "none");
            unsafe { alloc.free(disp); }
            if (is_none) return false;
        }
    }
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (ipIsNodeVisibleDepth(ctx, kids.items[i], alloc, 0)) return true;
    }
    return false;
}


fn ipCopyAttributesWithoutId(ctx: *JSContext, src: JSValue, dst: JSValue, alloc: std.mem.Allocator) {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        if (jsIsObj(attr)) {
            const name_v = getPropCStr(ctx, attr, "name");
            const val_v = getPropCStr(ctx, attr, "value");
            if (ns := valueToSlice(ctx, name_v, alloc)) {
                defer unsafe { alloc.free(ns); }
                if (!std.ascii.eqlIgnoreCase(ns, "id")) {
                    if (vs := valueToSlice(ctx, val_v, alloc)) {
                        defer unsafe { alloc.free(vs); }
                        callSetAttribute(ctx, dst, ns, vs);
                    }
                }
            }
            JS_FreeValue(ctx, name_v);
            JS_FreeValue(ctx, val_v);
        }
        JS_FreeValue(ctx, attr);
    }
}


fn ipSubtreeHasId(ctx: *JSContext, root: JSValue, want_id: []const u8, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(root) || depth > 32) return false;
    if (getPropInt(ctx, root, "nodeType", 0) == 1) {
        if (id_s := callGetAttributeExact(ctx, root, "id", alloc)) {
            const matched = std.mem.eql(u8, id_s, want_id);
            unsafe { alloc.free(id_s); }
            if (matched) return true;
        }
        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, root, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (ipSubtreeHasId(ctx, kids.items[i], want_id, alloc, depth + 1)) return true;
        }
    }
    return false;
}


fn ipStripDuplicateIdsInFrag(ctx: *JSContext, frag_node: JSValue, orig_container: JSValue, alloc: std.mem.Allocator, depth: usize) {
    if (!jsIsObj(frag_node) || depth > 32) return;
    const nt = getPropInt(ctx, frag_node, "nodeType", 0);
    if (nt == 1) {
        if (id_s := callGetAttributeExact(ctx, frag_node, "id", alloc)) {
            const dup = ipSubtreeHasId(ctx, orig_container, id_s, alloc, 0);
            unsafe { alloc.free(id_s); }
            if (dup) callRemoveAttribute(ctx, frag_node, "id");
        }
    }
    if (nt == 1 || nt == 11) {
        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, frag_node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            ipStripDuplicateIdsInFrag(ctx, kids.items[i], orig_container, alloc, depth + 1);
        }
    }
}


fn ipReplaceTagKeepAttrs(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, new_tag: []const u8, alloc: std.mem.Allocator): JSValue {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return JS_DupValue(ctx, elem);
    const nb = fbCreateElem(ctx, doc, ce_fn, new_tag);
    if (!jsIsObj(nb)) return JS_DupValue(ctx, elem);
    const attrs = getPropCStr(ctx, elem, "attributes");
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const name_v = getPropCStr(ctx, attr, "name");
                const val_v = getPropCStr(ctx, attr, "value");
                if (ns := valueToSlice(ctx, name_v, alloc)) {
                    defer unsafe { alloc.free(ns); }
                    if (vs := valueToSlice(ctx, val_v, alloc)) {
                        defer unsafe { alloc.free(vs); }
                        callSetAttribute(ctx, nb, ns, vs);
                    }
                }
                JS_FreeValue(ctx, name_v);
                JS_FreeValue(ctx, val_v);
            }
            JS_FreeValue(ctx, attr);
        }
    }
    JS_FreeValue(ctx, attrs);
    fbInsertBefore(ctx, parent, nb, elem);
    fbMoveAllChildren(ctx, elem, nb);
    delRemoveChild(ctx, parent, elem);
    return nb;
}


fn ipDeleteSelection(ctx: *JSContext, doc: JSValue, range: JSValue, host: JSValue, ce_fn: JSValue, alloc: std.mem.Allocator) {
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    if (jsStrictEq(sc, ec) && so == eo) return;

    // Special case: selection directly selects rows inside tbody/thead/tfoot/table
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const is_tbl_sec = std.mem.eql(u8, stag, "tbody") || std.mem.eql(u8, stag, "thead") ||
            std.mem.eql(u8, stag, "tfoot") || std.mem.eql(u8, stag, "table");
        if (stag.len > 0) unsafe { alloc.free(stag); }
        if (is_tbl_sec) {
            let skids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &skids);
            collectNodeChildren(ctx, sc, &skids);
            let lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            let hi: usize = @intCast(eo);
            if (hi > skids.items.len) hi = skids.items.len;
            while (lo < hi) : (lo += 1) {
                let cells = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &cells);
                fbCollectCellsRecursive(ctx, skids.items[lo], &cells, alloc);
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    const cell = cells.items[ci];
                    let ckids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &ckids);
                    collectNodeChildren(ctx, cell, &ckids);
                    let ki: usize = 0;
                    while (ki < ckids.items.len) : (ki += 1) {
                        delRemoveChild(ctx, cell, ckids.items[ki]);
                    }
                    const br = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br)) {
                        delAppendChild(ctx, cell, br);
                        JS_FreeValue(ctx, br);
                    }
                }
            }
            setRangeEndpoints(ctx, range, sc, so, sc, so);
            return;
        }
    }

    const sc_cell = hrFindAncestorCell(ctx, sc, host, alloc);
    const ec_cell = hrFindAncestorCell(ctx, ec, host, alloc);
    defer JS_FreeValue(ctx, sc_cell);
    defer JS_FreeValue(ctx, ec_cell);
    const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);

    if (diff_cells) {
        // Collect all cells touched by text nodes in range before deletion
        let touched_cells = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &touched_cells);
        if (jsIsObj(sc_cell)) touched_cells.push(JS_DupValue(ctx, sc_cell)) catch {};
        if (jsIsObj(ec_cell)) touched_cells.push(JS_DupValue(ctx, ec_cell)) catch {};
        {
            let texts = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &texts);
            collectRangeTextNodes(ctx, range, &texts);
            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                const c = hrFindAncestorCell(ctx, texts.items[ti], host, alloc);
                if (jsIsObj(c)) {
                    let dup = false;
                    let ci: usize = 0;
                    while (ci < touched_cells.items.len) : (ci += 1) {
                        if (jsStrictEq(touched_cells.items[ci], c)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) touched_cells.push(c) catch JS_FreeValue(ctx, c) else JS_FreeValue(ctx, c);
                } else {
                    JS_FreeValue(ctx, c);
                }
            }
        }
        hrDeleteSelectionNoMerge(ctx, range, host, alloc);
        let ci: usize = 0;
        while (ci < touched_cells.items.len) : (ci += 1) {
            const cell = touched_cells.items[ci];
            if (!ipContainerHasVisibleChild(ctx, cell, alloc)) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    delAppendChild(ctx, cell, br);
                    JS_FreeValue(ctx, br);
                }
            }
        }
        if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host, sc_cell)) {
            const cur_sc = getPropCStr(ctx, range, "startContainer");
            const cur_in_cell = listIsInSubtree(ctx, sc_cell, cur_sc);
            JS_FreeValue(ctx, cur_sc);
            if (!cur_in_cell) {
                setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
            }
        }
        return;
    }

    const start_block = delFindEnclosingBlock(ctx, sc, host);
    const end_block = delFindEnclosingBlock(ctx, ec, host);
    defer JS_FreeValue(ctx, start_block);
    defer JS_FreeValue(ctx, end_block);

    callRangeDeleteContents(ctx, range);
    const new_sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, new_sc);
    if (jsIsObj(new_sc)) {
        if (getPropInt(ctx, new_sc, "nodeType", 0) == 3 && getNodeTextLen(ctx, new_sc) == 0) {
            const p = getPropCStr(ctx, new_sc, "parentNode");
            defer JS_FreeValue(ctx, p);
            if (jsIsObj(p)) {
                const idx = delGetIndexInParent(ctx, new_sc, p);
                delRemoveChild(ctx, p, new_sc);
                setRangeEndpoints(ctx, range, p, idx, p, idx);
                delPruneEmptyInlineAncestors(ctx, range, p, host);
            }
        } else {
            delPruneEmptyInlineAncestors(ctx, range, new_sc, host);
        }
    }
    // Prune empty inline formatting siblings immediately adjacent to the collapsed deletion point
    {
        const ps_sc = getPropCStr(ctx, range, "startContainer");
        let ps_off = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(ps_sc) && getPropInt(ctx, ps_sc, "nodeType", 0) == 1) {
            let changed = false;
            let guard_f: usize = 0;
            while (guard_f < 16) : (guard_f += 1) {
                const ch = delGetChildAt(ctx, ps_sc, ps_off);
                if (!jsIsObj(ch)) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                let is_emp_fmt = false;
                if (getPropInt(ctx, ch, "nodeType", 0) == 1 && delGetChildCount(ctx, ch) == 0 && !isBlockNodeForEditing(ctx, ch)) {
                    const ctag_f = getNodeTagLower(ctx, ch, alloc);
                    is_emp_fmt = ipIsInlineFormatWrapTag(ctag_f);
                    if (ctag_f.len > 0) unsafe { alloc.free(ctag_f); }
                }
                if (!is_emp_fmt) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                delRemoveChild(ctx, ps_sc, ch);
                JS_FreeValue(ctx, ch);
                changed = true;
            }
            let guard_b: usize = 0;
            while (ps_off > 0 && guard_b < 16) : (guard_b += 1) {
                const ch = delGetChildAt(ctx, ps_sc, ps_off - 1);
                if (!jsIsObj(ch)) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                let is_emp_fmt = false;
                if (getPropInt(ctx, ch, "nodeType", 0) == 1 && delGetChildCount(ctx, ch) == 0 && !isBlockNodeForEditing(ctx, ch)) {
                    const ctag_b = getNodeTagLower(ctx, ch, alloc);
                    is_emp_fmt = ipIsInlineFormatWrapTag(ctag_b);
                    if (ctag_b.len > 0) unsafe { alloc.free(ctag_b); }
                }
                if (!is_emp_fmt) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                delRemoveChild(ctx, ps_sc, ch);
                JS_FreeValue(ctx, ch);
                ps_off -= 1;
                changed = true;
            }
            if (changed) {
                setRangeEndpoints(ctx, range, ps_sc, ps_off, ps_sc, ps_off);
            }
        }
        JS_FreeValue(ctx, ps_sc);
    }
    // Bottom-up prune any empty inline formatting elements remaining in the affected block(s)
    {
        const p_root1 = if (jsIsObj(start_block)) start_block else host;
        if (jsIsObj(p_root1)) {
            pruneEmptyInlineSubtree(ctx, range, p_root1, jsNull(), alloc);
        }
        if (jsIsObj(end_block) && (!jsIsObj(p_root1) || !jsStrictEq(end_block, p_root1))) {
            pruneEmptyInlineSubtree(ctx, range, end_block, jsNull(), alloc);
        }
    }

    if (jsIsObj(start_block) && jsIsObj(end_block) && !jsStrictEq(start_block, end_block)) {
        const sp = getPropCStr(ctx, start_block, "parentNode");
        const ep = getPropCStr(ctx, end_block, "parentNode");
        const can_merge = jsIsObj(sp) && jsIsObj(ep) &&
            !delIsAncestorOrSelf(ctx, start_block, end_block) &&
            !delIsAncestorOrSelf(ctx, end_block, start_block) &&
            !delIsTableBoundaryElem(ctx, start_block, alloc) &&
            !delIsTableBoundaryElem(ctx, end_block, alloc) &&
            isNodeEditable(ctx, start_block) && isNodeEditable(ctx, end_block) &&
            (!jsIsObj(host) || (delIsAncestorOrSelf(ctx, host, start_block) && delIsAncestorOrSelf(ctx, host, end_block)));
        JS_FreeValue(ctx, sp);
        JS_FreeValue(ctx, ep);
        if (can_merge) {
            delMergeBlocks(ctx, doc, range, start_block, end_block, host, false, alloc);
        }
    }
    // If deleting emptied an editing host or td/th, insert placeholder <br> so insertParagraph produces two lines
    const after_sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, after_sc);
    if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1) {
        const atag = getNodeTagLower(ctx, after_sc, alloc);
        const is_host_or_cell = jsStrictEq(after_sc, host) || std.mem.eql(u8, atag, "td") || std.mem.eql(u8, atag, "th");
        if (atag.len > 0) unsafe { alloc.free(atag); }
        if (is_host_or_cell && delGetChildCount(ctx, after_sc) == 0) {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, after_sc, br);
                JS_FreeValue(ctx, br);
            }
            setRangeEndpoints(ctx, range, after_sc, 0, after_sc, 0);
        }
    }
}


fn ipHasDescendantAfterInSubtree(ctx: *JSContext, node: JSValue, root: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, root) && g < 64) : (g += 1) {
        const ns = getPropCStr(ctx, cur, "nextSibling");
        if (jsIsObj(ns)) {
            JS_FreeValue(ctx, ns);
            JS_FreeValue(ctx, cur);
            return true;
        }
        JS_FreeValue(ctx, ns);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn ipIsNewLineRangeEndOfLine(ctx: *JSContext, start_n: JSValue, start_o: i32, container: JSValue, alloc: std.mem.Allocator): bool {
    if (jsStrictEq(start_n, container)) {
        const cnt = delGetChildCount(ctx, container);
        if (start_o >= cnt) return true;
        if (start_o + 1 == cnt) {
            const ch = delGetChildAt(ctx, container, start_o);
            const is_br = delIsBrNode(ctx, ch, alloc);
            JS_FreeValue(ctx, ch);
            return is_br;
        }
        return false;
    }
    // Check if there is any non-br content after (start_n, start_o) inside container
    let cur = JS_DupValue(ctx, start_n);
    let cur_o = start_o;
    let br_count: usize = 0;
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        const cnt = delGetChildCount(ctx, cur);
        let idx = cur_o;
        while (idx < cnt) : (idx += 1) {
            const ch = delGetChildAt(ctx, cur, idx);
            if (delIsBrNode(ctx, ch, alloc)) {
                br_count += 1;
                JS_FreeValue(ctx, ch);
                if (br_count > 1) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            } else {
                JS_FreeValue(ctx, ch);
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        if (jsStrictEq(cur, container)) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const pidx = delGetIndexInParent(ctx, cur, p);
        JS_FreeValue(ctx, cur);
        cur = p;
        cur_o = pidx + 1;
    }
    JS_FreeValue(ctx, cur);
    return true;
}


fn ipSplitParentAroundContainer(ctx: *JSContext, container: JSValue) {
    const parent = getPropCStr(ctx, container, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    const gp = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    const idx = findDirectChildIndexForJustify(ctx, parent, kids.items, container);
    if (idx < 0) return;
    const uidx: usize = @intCast(idx);

    if (uidx == 0) {
        fbInsertBefore(ctx, gp, container, parent);
    } else {
        const p_next = getPropCStr(ctx, parent, "nextSibling");
        defer JS_FreeValue(ctx, p_next);
        fbInsertBefore(ctx, gp, container, p_next);
        if (uidx + 1 < kids.items.len) {
            const tail_p = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(tail_p)) {
                let t: usize = uidx + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, tail_p, kids.items[t]);
                }
                fbInsertBefore(ctx, gp, tail_p, p_next);
                JS_FreeValue(ctx, tail_p);
            }
        }
    }

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const empty_p = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_p) delRemoveChild(ctx, gp, parent);
}


fn ipIsInlineFormatWrapTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "span");
}


fn ipIsAtAnchorEndAfterNbsp(ctx: *JSContext, node: JSValue, offset: i32, anchor: JSValue, alloc: std.mem.Allocator): bool {
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const data_v = getPropCStr(ctx, node, "data");
        if (jsIsUndefined(data_v) || jsIsNull(data_v)) {
            JS_FreeValue(ctx, data_v);
            return false;
        }
        let data_s: []const u8 = "";
        if (s := valueToSlice(ctx, data_v, alloc)) data_s = s;
        JS_FreeValue(ctx, data_v);
        defer if (data_s.len > 0) unsafe { alloc.free(data_s); }
        const byte_off = utf16OffsetToUtf8Byte(data_s, offset);
        if (byte_off != data_s.len || byte_off < 2) return false;
        if (data_s[byte_off - 2] != 0xC2 || data_s[byte_off - 1] != 0xA0) return false;
    } else if (nt == 1) {
        const ccnt = delGetChildCount(ctx, node);
        if (offset <= 0 || offset != ccnt) return false;
        let prev = delGetChildAt(ctx, node, offset - 1);
        let pg: usize = 0;
        while (jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1 && pg < 32) : (pg += 1) {
            const lc = getPropCStr(ctx, prev, "lastChild");
            JS_FreeValue(ctx, prev);
            prev = lc;
        }
        if (!jsIsObj(prev) || getPropInt(ctx, prev, "nodeType", 0) != 3) {
            JS_FreeValue(ctx, prev);
            return false;
        }
        const data_v = getPropCStr(ctx, prev, "data");
        JS_FreeValue(ctx, prev);
        if (jsIsUndefined(data_v) || jsIsNull(data_v)) {
            JS_FreeValue(ctx, data_v);
            return false;
        }
        let data_s: []const u8 = "";
        if (s := valueToSlice(ctx, data_v, alloc)) data_s = s;
        JS_FreeValue(ctx, data_v);
        defer if (data_s.len > 0) unsafe { alloc.free(data_s); }
        if (data_s.len < 2) return false;
        if (data_s[data_s.len - 2] != 0xC2 || data_s[data_s.len - 1] != 0xA0) return false;
    } else {
        return false;
    }
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, anchor) && g < 32) : (g += 1) {
        const ns = getPropCStr(ctx, cur, "nextSibling");
        if (jsIsObj(ns)) {
            JS_FreeValue(ctx, ns);
            JS_FreeValue(ctx, cur);
            return false;
        }
        JS_FreeValue(ctx, ns);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    const reached = jsIsObj(cur) && jsStrictEq(cur, anchor);
    JS_FreeValue(ctx, cur);
    return reached;
}


fn ipIsAnchorBrOnlyChain(ctx: *JSContext, root: JSValue, alloc: std.mem.Allocator): bool {
    let has_anchor = false;
    let cur = JS_DupValue(ctx, root);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 32) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_br = std.mem.eql(u8, tag, "br");
        const is_a = std.mem.eql(u8, tag, "a");
        const is_fmt = ipIsInlineFormatWrapTag(tag);
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_br) {
            JS_FreeValue(ctx, cur);
            return has_anchor;
        }
        if (is_a) {
            has_anchor = true;
        } else if (!is_fmt) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (delGetChildCount(ctx, cur) != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const ch = delGetChildAt(ctx, cur, 0);
        JS_FreeValue(ctx, cur);
        cur = ch;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn ipIsInlineWrappedSingleBr(ctx: *JSContext, root: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, root);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 32) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_br = std.mem.eql(u8, tag, "br");
        const is_fmt = ipIsInlineFormatWrapTag(tag);
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_br) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (!is_fmt) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const cnt = delGetChildCount(ctx, cur);
        if (cnt == 1) {
            const ch = delGetChildAt(ctx, cur, 0);
            JS_FreeValue(ctx, cur);
            cur = ch;
        } else {
            let vis_idx: i32 = -1;
            let vis_cnt: i32 = 0;
            let ci: i32 = 0;
            while (ci < cnt) : (ci += 1) {
                const ch = delGetChildAt(ctx, cur, ci);
                const is_vis = ipIsNodeVisibleDepth(ctx, ch, alloc, 0);
                JS_FreeValue(ctx, ch);
                if (is_vis) {
                    vis_idx = ci;
                    vis_cnt += 1;
                    if (vis_cnt > 1) break;
                }
            }
            if (vis_cnt != 1) {
                JS_FreeValue(ctx, cur);
                return false;
            }
            const ch = delGetChildAt(ctx, cur, vis_idx);
            JS_FreeValue(ctx, cur);
            cur = ch;
        }
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn ipClearOnlyAsciiWhitespace(ctx: *JSContext, container: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(container)) return;
    if (ipContainerHasVisibleChild(ctx, container, alloc)) return;
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0) return;
    let has_ws_text = false;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 1) return;
        if (nt == 3) {
            const dv = getPropCStr(ctx, ch, "data");
            let is_ws = true;
            if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
                if (sv := valueToSlice(ctx, dv, alloc)) {
                    is_ws = isAllAsciiWhitespace(sv);
                    unsafe { alloc.free(sv); }
                }
            }
            JS_FreeValue(ctx, dv);
            if (!is_ws) return;
            has_ws_text = true;
        }
    }
    if (!has_ws_text) return;
    i = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) == 3) {
            delRemoveChild(ctx, container, ch);
        }
    }
}


fn ipBuildEmptyLineWithInlineChain(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    target_container: JSValue,
    inline_chain: []const JSValue,
    alloc: std.mem.Allocator,
): JSValue {
    let cur = JS_DupValue(ctx, target_container);
    let i: usize = 0;
    while (i < inline_chain.len) : (i += 1) {
        const src = inline_chain[i];
        const tag = getNodeTagLower(ctx, src, alloc);
        if (tag.len == 0) continue;
        const clone_el = fbCreateElem(ctx, doc, ce_fn, tag);
        unsafe { alloc.free(tag); }
        if (!jsIsObj(clone_el)) break;
        ipCopyAttributesWithoutId(ctx, src, clone_el, alloc);
        delAppendChild(ctx, cur, clone_el);
        JS_FreeValue(ctx, cur);
        cur = clone_el;
    }
    const br = lbCreateBr(ctx, doc, ce_fn);
    if (jsIsObj(br)) {
        delAppendChild(ctx, cur, br);
        JS_FreeValue(ctx, br);
    }
    return cur;
}


pub fn performInsertParagraph(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep_in: []const u8, alloc: std.mem.Allocator): bool {
    const default_sep: []const u8 = if (std.mem.eql(u8, default_sep_in, "p")) "p" else "div";
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    const sc_init = getPropCStr(ctx, range, "startContainer");
    const ec_init = getPropCStr(ctx, range, "endContainer");
    const range_was_non_collapsed = !jsStrictEq(sc_init, ec_init) || getPropInt(ctx, range, "startOffset", 0) != getPropInt(ctx, range, "endOffset", 0);
    const host_init = getEditingHost(ctx, sc_init);
    JS_FreeValue(ctx, sc_init);
    JS_FreeValue(ctx, ec_init);
    defer JS_FreeValue(ctx, host_init);
    if (!jsIsObj(host_init)) return true;

    // 1. Delete the selection
    ipDeleteSelection(ctx, doc, range, host_init, ce_fn, alloc);

    // 2. Check active range start node is editable or editing host
    let node = getPropCStr(ctx, range, "startContainer");
    let offset = getPropInt(ctx, range, "startOffset", 0);
    if (!jsIsObj(node) || !isNodeEditable(ctx, node)) {
        JS_FreeValue(ctx, node);
        return true;
    }
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) {
        JS_FreeValue(ctx, node);
        return true;
    }

    // Special case (WPT insertparagraph): deleting all content in the sole bare <div>
    // inside the editing host unwraps it to <br>, then creates a new default_sep block after it.
    if (range_was_non_collapsed && !jsStrictEq(node, host) && getPropInt(ctx, node, "nodeType", 0) == 1 && delGetChildCount(ctx, node) == 0 && delGetChildCount(ctx, host) == 1) {
        const np_chk = getPropCStr(ctx, node, "parentNode");
        const parent_is_host = jsStrictEq(np_chk, host);
        JS_FreeValue(ctx, np_chk);
        if (parent_is_host) {
            const ntag_chk = getNodeTagLower(ctx, node, alloc);
            const is_div_chk = std.mem.eql(u8, ntag_chk, "div");
            if (ntag_chk.len > 0) unsafe { alloc.free(ntag_chk); }
            if (is_div_chk) {
                const attrs_chk = getPropCStr(ctx, node, "attributes");
                const attrs_len_chk = getPropInt(ctx, attrs_chk, "length", 0);
                JS_FreeValue(ctx, attrs_chk);
                if (attrs_len_chk == 0) {
                    delRemoveChild(ctx, host, node);
                    JS_FreeValue(ctx, node);
                    const br0 = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br0)) {
                        delAppendChild(ctx, host, br0);
                        JS_FreeValue(ctx, br0);
                    }
                    const nb = fbCreateElem(ctx, doc, ce_fn, default_sep);
                    if (!jsIsObj(nb)) return true;
                    delAppendChild(ctx, host, nb);
                    const br1 = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br1)) {
                        delAppendChild(ctx, nb, br1);
                        JS_FreeValue(ctx, br1);
                    }
                    setRangeEndpoints(ctx, range, nb, 0, nb, 0);
                    JS_FreeValue(ctx, nb);
                    return true;
                }
            }
        }
    }

    // 3. Split Text node if offset is strictly inside, then normalize (node, offset) to Element
    const nt0 = getPropInt(ctx, node, "nodeType", 0);
    if (nt0 == 3) {
        const tlen = getNodeTextLen(ctx, node);
        if (offset > 0 && offset < tlen) {
            const st_fn = getPropCStr(ctx, node, "splitText");
            if (JS_IsFunction(ctx, st_fn)) {
                let sa: [1]JSValue = [jsInt(offset)];
                const sr = unsafe { JS_Call(ctx, st_fn, node, 1, @ptrCast(&sa[0])) };
                if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, st_fn);
        }
        const cur_len = getNodeTextLen(ctx, node);
        const p = getPropCStr(ctx, node, "parentNode");
        if (jsIsObj(p)) {
            const nidx = delGetIndexInParent(ctx, node, p);
            if (offset >= cur_len) {
                offset = 1 + nidx;
            } else {
                offset = nidx;
            }
            JS_FreeValue(ctx, node);
            node = p;
        } else {
            JS_FreeValue(ctx, p);
        }
    } else if (nt0 == 8) {
        const p = getPropCStr(ctx, node, "parentNode");
        if (jsIsObj(p)) {
            offset = delGetIndexInParent(ctx, node, p);
            JS_FreeValue(ctx, node);
            node = p;
        } else {
            JS_FreeValue(ctx, p);
        }
    }
    defer JS_FreeValue(ctx, node);

    setRangeEndpoints(ctx, range, node, offset, node, offset);

    // 4. Find container (editable single-line container strictly inside host)
    let container = JS_DupValue(ctx, node);
    defer JS_FreeValue(ctx, container);
    {
        let g: usize = 0;
        while (!ipIsSingleLineContainerNode(ctx, container, host, alloc) && !jsStrictEq(container, host) && g < 64) : (g += 1) {
            const p = getPropCStr(ctx, container, "parentNode");
            if (!jsIsObj(p) || !isNodeEditable(ctx, p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            if (jsStrictEq(p, host)) {
                JS_FreeValue(ctx, p);
                break;
            }
            JS_FreeValue(ctx, container);
            container = p;
        }
    }

    // If container is editable p/div inside host, check for outer dd/dt/li ancestor in same host
    if (!jsStrictEq(container, host) && ipIsSingleLineContainerNode(ctx, container, host, alloc)) {
        const ctag0 = getNodeTagLower(ctx, container, alloc);
        const is_p_div = std.mem.eql(u8, ctag0, "p") || std.mem.eql(u8, ctag0, "div");
        if (ctag0.len > 0) unsafe { alloc.free(ctag0); }
        if (is_p_div) {
            let outer = JS_DupValue(ctx, container);
            let g: usize = 0;
            while (!jsStrictEq(outer, host) && g < 64) : (g += 1) {
                const otag = getNodeTagLower(ctx, outer, alloc);
                const is_item = std.mem.eql(u8, otag, "dd") || std.mem.eql(u8, otag, "dt") || std.mem.eql(u8, otag, "li");
                if (otag.len > 0) unsafe { alloc.free(otag); }
                if (is_item) {
                    JS_FreeValue(ctx, container);
                    container = JS_DupValue(ctx, outer);
                    break;
                }
                const op = getPropCStr(ctx, outer, "parentNode");
                if (!jsIsObj(op) || !isNodeEditable(ctx, op) || jsStrictEq(op, host)) {
                    JS_FreeValue(ctx, op);
                    break;
                }
                JS_FreeValue(ctx, outer);
                outer = op;
            }
            JS_FreeValue(ctx, outer);
        }
    }

    // 5. If container is NOT an editable single-line container strictly inside host, wrap inline run in default_sep
    if (jsStrictEq(container, host) || !isNodeEditable(ctx, container) || !ipIsSingleLineContainerNode(ctx, container, host, alloc)) {
        // Find nearest block/host parent of node
        let blk_parent = JS_DupValue(ctx, node);
        let child_anchor = jsNull();
        {
            let g: usize = 0;
            while (!jsStrictEq(blk_parent, host) && ipIsAllowedChildOfP(ctx, blk_parent, alloc) && g < 64) : (g += 1) {
                const p = getPropCStr(ctx, blk_parent, "parentNode");
                if (!jsIsObj(p)) {
                    JS_FreeValue(ctx, p);
                    break;
                }
                JS_FreeValue(ctx, child_anchor);
                child_anchor = blk_parent;
                blk_parent = p;
            }
        }
        defer JS_FreeValue(ctx, blk_parent);
        defer JS_FreeValue(ctx, child_anchor);

        let bkids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &bkids);
        collectNodeChildren(ctx, blk_parent, &bkids);

        let anchor_idx: i32 = -1;
        if (jsIsObj(child_anchor)) {
            anchor_idx = findDirectChildIndexForJustify(ctx, blk_parent, bkids.items, child_anchor);
        } else if (jsStrictEq(blk_parent, node)) {
            if (bkids.items.len > 0) {
                if (offset >= 0 && offset < @as(i32, @intCast(bkids.items.len)) && ipIsAllowedChildOfP(ctx, bkids.items[@as(usize, @intCast(offset))], alloc)) {
                    anchor_idx = offset;
                } else if (offset > 0 && offset <= @as(i32, @intCast(bkids.items.len)) && ipIsAllowedChildOfP(ctx, bkids.items[@as(usize, @intCast(offset - 1))], alloc)) {
                    anchor_idx = offset - 1;
                }
            }
        }

        if (anchor_idx < 0) {
            if (!ipIsAllowedChildTagOfNode(ctx, default_sep, node, alloc)) {
                return true;
            }
            const nb = fbCreateElem(ctx, doc, ce_fn, default_sep);
            if (!jsIsObj(nb)) return true;
            defer JS_FreeValue(ctx, nb);
            const ref_ch = delGetChildAt(ctx, node, offset);
            fbInsertBefore(ctx, node, nb, ref_ch);
            JS_FreeValue(ctx, ref_ch);
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, nb, br);
                JS_FreeValue(ctx, br);
            }
            setRangeEndpoints(ctx, range, nb, 0, nb, 0);
            return true;
        }

        // Expand contiguous allowed-child-of-p run around anchor_idx
        let run_lo: usize = @intCast(anchor_idx);
        let run_hi: usize = @intCast(anchor_idx);
        while (run_lo > 0 && ipIsAllowedChildOfP(ctx, bkids.items[run_lo - 1], alloc) && !ipIsBrNode(ctx, bkids.items[run_lo - 1], alloc)) {
            run_lo -= 1;
        }
        while (run_hi + 1 < bkids.items.len && ipIsAllowedChildOfP(ctx, bkids.items[run_hi + 1], alloc) && !isBlockNodeForEditing(ctx, bkids.items[run_hi + 1])) {
            run_hi += 1;
        }

        if (!ipIsAllowedChildTagOfNode(ctx, default_sep, blk_parent, alloc)) {
            const br1 = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br1)) {
                const ref1 = delGetChildAt(ctx, node, offset);
                fbInsertBefore(ctx, node, br1, ref1);
                JS_FreeValue(ctx, ref1);
                setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
                if (!ipHasDescendantAfterInSubtree(ctx, br1, blk_parent)) {
                    const br2 = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br2)) {
                        const ref2 = delGetChildAt(ctx, node, offset + 1);
                        fbInsertBefore(ctx, node, br2, ref2);
                        JS_FreeValue(ctx, ref2);
                        JS_FreeValue(ctx, br2);
                    }
                    setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
                }
                JS_FreeValue(ctx, br1);
            }
            return true;
        }

        const wrap_el = fbCreateElem(ctx, doc, ce_fn, default_sep);
        if (!jsIsObj(wrap_el)) return true;
        fbInsertBefore(ctx, blk_parent, wrap_el, bkids.items[run_lo]);
        let wi: usize = run_lo;
        while (wi <= run_hi) : (wi += 1) {
            delAppendChild(ctx, wrap_el, bkids.items[wi]);
        }
        if (jsStrictEq(node, blk_parent)) {
            JS_FreeValue(ctx, node);
            node = JS_DupValue(ctx, wrap_el);
            offset = offset - @as(i32, @intCast(run_lo));
            if (offset < 0) offset = 0;
            const wcnt = delGetChildCount(ctx, wrap_el);
            if (offset > wcnt) offset = wcnt;
            setRangeEndpoints(ctx, range, node, offset, node, offset);
        }
        JS_FreeValue(ctx, container);
        container = wrap_el;
    }

    const ctag = getNodeTagLower(ctx, container, alloc);
    defer if (ctag.len > 0) unsafe { alloc.free(ctag); }

    // 6. If container is address, listing, or pre: insert <br>
    if (std.mem.eql(u8, ctag, "address") || std.mem.eql(u8, ctag, "listing") || std.mem.eql(u8, ctag, "pre")) {
        const br1 = lbCreateBr(ctx, doc, ce_fn);
        if (jsIsObj(br1)) {
            const ref1 = delGetChildAt(ctx, node, offset);
            fbInsertBefore(ctx, node, br1, ref1);
            JS_FreeValue(ctx, ref1);
            setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
            let prev_ends_nl = false;
            if ((std.mem.eql(u8, ctag, "pre") || std.mem.eql(u8, ctag, "listing")) && offset > 0) {
                const prev_ch = delGetChildAt(ctx, node, offset - 1);
                if (jsIsObj(prev_ch) && getPropInt(ctx, prev_ch, "nodeType", 0) == 3) {
                    const pdv = getPropCStr(ctx, prev_ch, "data");
                    if (!jsIsUndefined(pdv) && !jsIsNull(pdv)) {
                        if (ps := valueToSlice(ctx, pdv, alloc)) {
                            if (ps.len > 0 && ps[ps.len - 1] == '\n') prev_ends_nl = true;
                            unsafe { alloc.free(ps); }
                        }
                    }
                    JS_FreeValue(ctx, pdv);
                }
                JS_FreeValue(ctx, prev_ch);
            }
            if (!prev_ends_nl && !ipHasDescendantAfterInSubtree(ctx, br1, container)) {
                const br2 = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br2)) {
                    const ref2 = delGetChildAt(ctx, node, offset + 1);
                    fbInsertBefore(ctx, node, br2, ref2);
                    JS_FreeValue(ctx, ref2);
                    JS_FreeValue(ctx, br2);
                }
                setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
            }
            JS_FreeValue(ctx, br1);
        }
        return true;
    }

    // 7. If container is li, dt, or dd and is empty or has a single <br> child: break out of list
    if (std.mem.eql(u8, ctag, "li") || std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) {
        const ccnt = delGetChildCount(ctx, container);
        let is_empty_item = (ccnt == 0);
        if (!is_empty_item && ccnt == 1) {
            const fc = delGetChildAt(ctx, container, 0);
            is_empty_item = delIsBrNode(ctx, fc, alloc);
            JS_FreeValue(ctx, fc);
        }
        if (is_empty_item) {
            const cp_host_chk = getPropCStr(ctx, container, "parentNode");
            const parent_is_host = !jsIsObj(cp_host_chk) || jsStrictEq(cp_host_chk, host) || !isNodeEditable(ctx, cp_host_chk) || nodeHasOwnContentEditableTrue(ctx, cp_host_chk, alloc);
            JS_FreeValue(ctx, cp_host_chk);
            if (parent_is_host) {
                if (delGetChildCount(ctx, container) == 0) {
                    const br_h = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br_h)) {
                        delAppendChild(ctx, container, br_h);
                        JS_FreeValue(ctx, br_h);
                    }
                }
                setRangeEndpoints(ctx, range, container, 0, container, 0);
                return true;
            }
            ipSplitParentAroundContainer(ctx, container);
            if (std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) {
                let sg: usize = 0;
                while (sg < 32) : (sg += 1) {
                    const np = getPropCStr(ctx, container, "parentNode");
                    if (!jsIsObj(np) || jsStrictEq(np, host) || !isNodeEditable(ctx, np) || getPropInt(ctx, np, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, np);
                        break;
                    }
                    const npt = getNodeTagLower(ctx, np, alloc);
                    const np_is_dt_dd = std.mem.eql(u8, npt, "dt") || std.mem.eql(u8, npt, "dd");
                    if (npt.len > 0) unsafe { alloc.free(npt); }
                    if (!np_is_dt_dd) {
                        JS_FreeValue(ctx, np);
                        break;
                    }
                    const gp = getPropCStr(ctx, np, "parentNode");
                    let gp_is_dl = false;
                    if (jsIsObj(gp) && isNodeEditable(ctx, gp) && getPropInt(ctx, gp, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp, alloc);
                        gp_is_dl = std.mem.eql(u8, gpt, "dl");
                        if (gpt.len > 0) unsafe { alloc.free(gpt); }
                    }
                    JS_FreeValue(ctx, gp);
                    JS_FreeValue(ctx, np);
                    if (!gp_is_dl) break;
                    ipSplitParentAroundContainer(ctx, container);
                }
            }
            if (delGetChildCount(ctx, container) == 0) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    delAppendChild(ctx, container, br);
                    JS_FreeValue(ctx, br);
                }
            }
            const new_p = getPropCStr(ctx, container, "parentNode");
            let new_p_is_list = false;
            let new_p_is_dl = false;
            if (jsIsObj(new_p) && getPropInt(ctx, new_p, "nodeType", 0) == 1) {
                const npt = getNodeTagLower(ctx, new_p, alloc);
                new_p_is_list = std.mem.eql(u8, npt, "ol") || std.mem.eql(u8, npt, "ul");
                new_p_is_dl = std.mem.eql(u8, npt, "dl");
                if (npt.len > 0) unsafe { alloc.free(npt); }
            }
            JS_FreeValue(ctx, new_p);

            if ((std.mem.eql(u8, ctag, "li") && !new_p_is_list) ||
                ((std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) && !new_p_is_dl))
            {
                const replaced = ipReplaceTagKeepAttrs(ctx, doc, ce_fn, container, default_sep, alloc);
                JS_FreeValue(ctx, container);
                container = replaced;
            }
            setRangeEndpoints(ctx, range, container, 0, container, 0);
            return true;
        }
    }

    // 8. Split container using newLineRange
    // Record outermost formatting inline element chain (stopping at non-formatting tags like <a>)
    let ip_inline_chain = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &ip_inline_chain);
    if (!jsStrictEq(node, container)) {
        let rev_chain = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &rev_chain);
        let anc = JS_DupValue(ctx, node);
        let ag: usize = 0;
        while (jsIsObj(anc) && !jsStrictEq(anc, container) && ag < 32) : (ag += 1) {
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                rev_chain.push(JS_DupValue(ctx, anc)) catch {};
            }
            const ap = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = ap;
        }
        JS_FreeValue(ctx, anc);
        let ri: usize = rev_chain.items.len;
        while (ri > 0) {
            ri -= 1;
            const elem = rev_chain.items[ri];
            const etag = getNodeTagLower(ctx, elem, alloc);
            const is_fmt = ipIsInlineFormatWrapTag(etag);
            const is_a = std.mem.eql(u8, etag, "a");
            if (etag.len > 0) unsafe { alloc.free(etag); }
            if (!is_fmt) {
                if (is_a && ipIsAtAnchorEndAfterNbsp(ctx, node, offset, elem, alloc)) {
                    freeJSValueList(ctx, &ip_inline_chain);
                }
                break;
            }
            ip_inline_chain.push(JS_DupValue(ctx, elem)) catch {};
        }
    }

    let nl_start = JS_DupValue(ctx, node);
    let nl_off = offset;
    {
        let g: usize = 0;
        while (nl_off == 0 && !jsStrictEq(nl_start, container) && !ipIsProhibitedParagraphChildNode(ctx, nl_start, alloc) && g < 64) : (g += 1) {
            const p = getPropCStr(ctx, nl_start, "parentNode");
            if (!jsIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            nl_off = delGetIndexInParent(ctx, nl_start, p);
            JS_FreeValue(ctx, nl_start);
            nl_start = p;
        }
    }
    {
        let g: usize = 0;
        while (!jsStrictEq(nl_start, container) && !ipIsProhibitedParagraphChildNode(ctx, nl_start, alloc) && g < 64) : (g += 1) {
            const nlen = hrGetNodeLen(ctx, nl_start);
            if (nl_off != nlen) break;
            const p = getPropCStr(ctx, nl_start, "parentNode");
            if (!jsIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            nl_off = 1 + delGetIndexInParent(ctx, nl_start, p);
            JS_FreeValue(ctx, nl_start);
            nl_start = p;
        }
    }
    defer JS_FreeValue(ctx, nl_start);

    const end_of_line = ipIsNewLineRangeEndOfLine(ctx, nl_start, nl_off, container, alloc);
    let new_tag: []const u8 = ctag;
    if (ipIsHeadingTag(ctag) && end_of_line) {
        new_tag = default_sep;
    } else if (std.mem.eql(u8, ctag, "dt") && end_of_line) {
        new_tag = "dd";
    } else if (std.mem.eql(u8, ctag, "dd") && end_of_line) {
        new_tag = "dt";
    }

    let new_container = fbCreateElem(ctx, doc, ce_fn, new_tag);
    if (!jsIsObj(new_container)) return true;
    defer JS_FreeValue(ctx, new_container);
    ipCopyAttributesWithoutId(ctx, container, new_container, alloc);

    const c_parent = getPropCStr(ctx, container, "parentNode");
    const c_next = getPropCStr(ctx, container, "nextSibling");
    if (jsIsObj(c_parent)) {
        fbInsertBefore(ctx, c_parent, new_container, c_next);
    }
    JS_FreeValue(ctx, c_parent);
    JS_FreeValue(ctx, c_next);

    // Extract contents from (nl_start, nl_off) to (container, container.childNodes.length)
    const cr_fn = getPropCStr(ctx, doc, "createRange");
    defer JS_FreeValue(ctx, cr_fn);
    if (JS_IsFunction(ctx, cr_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const nl_range = unsafe { JS_Call(ctx, cr_fn, doc, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(nl_range)) {
            * = JS_GetException(ctx);
        } else if (jsIsObj(nl_range)) {
            defer JS_FreeValue(ctx, nl_range);
            const c_end_len = delGetChildCount(ctx, container);
            setRangeEndpoints(ctx, nl_range, nl_start, nl_off, container, c_end_len);
            const ext_fn = getPropCStr(ctx, nl_range, "extractContents");
            if (JS_IsFunction(ctx, ext_fn)) {
                let d2: [1]JSValue = [jsUndefined()];
                const frag = unsafe { JS_Call(ctx, ext_fn, nl_range, 0, @ptrCast(&d2[0])) };
                if (jsIsException(frag)) {
                    * = JS_GetException(ctx);
                } else if (jsIsObj(frag)) {
                    ipStripDuplicateIdsInFrag(ctx, frag, container, alloc, 0);
                    delAppendChild(ctx, new_container, frag);
                    JS_FreeValue(ctx, frag);
                } else {
                    JS_FreeValue(ctx, frag);
                }
            }
            JS_FreeValue(ctx, ext_fn);
        } else {
            JS_FreeValue(ctx, nl_range);
        }
    }

    if (delGetChildCount(ctx, new_container) == 1) {
        const nc_first = delGetChildAt(ctx, new_container, 0);
        if (jsIsObj(nc_first) && ipIsAnchorBrOnlyChain(ctx, nc_first, alloc)) {
            delRemoveChild(ctx, new_container, nc_first);
            freeJSValueList(ctx, &ip_inline_chain);
        }
        JS_FreeValue(ctx, nc_first);
    }

    // Descend into trailing prohibited paragraph child if present
    {
        let g: usize = 0;
        while (g < 32) : (g += 1) {
            const lc = getPropCStr(ctx, container, "lastChild");
            if (!ipIsProhibitedParagraphChildNode(ctx, lc, alloc)) {
                JS_FreeValue(ctx, lc);
                break;
            }
            JS_FreeValue(ctx, container);
            container = lc;
        }
    }
    {
        let g: usize = 0;
        while (g < 32) : (g += 1) {
            const lc = getPropCStr(ctx, new_container, "lastChild");
            if (!ipIsProhibitedParagraphChildNode(ctx, lc, alloc)) {
                JS_FreeValue(ctx, lc);
                break;
            }
            JS_FreeValue(ctx, new_container);
            new_container = lc;
        }
    }

    // Clear containers that contain only ASCII whitespace text nodes before space canonicalization
    ipClearOnlyAsciiWhitespace(ctx, container, alloc);
    ipClearOnlyAsciiWhitespace(ctx, new_container, alloc);

    // Canonicalize trailing whitespace in container and leading whitespace in new_container
    // only when both sides have visible content (avoid turning spaces into &nbsp; next to an empty block).
    const c_has_vis_sp = ipContainerHasVisibleChild(ctx, container, alloc);
    const nc_has_vis_sp = ipContainerHasVisibleChild(ctx, new_container, alloc);
    if (c_has_vis_sp && nc_has_vis_sp) {
        const c_cnt = delGetChildCount(ctx, container);
        const left_tn = delFindAdjacentTextInBlock(ctx, container, c_cnt, container, true, alloc);
        if (jsIsObj(left_tn) && lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1) {
            const lv = getPropCStr(ctx, left_tn, "data");
            if (!jsIsUndefined(lv)) {
                if (ls := valueToSlice(ctx, lv, alloc)) {
                    if (ls.len > 0 && ls[ls.len - 1] == ' ') {
                        * = delCanonicalizeSpacesAfterDelete(ctx, left_tn, container, ls, ls.len, alloc);
                    }
                    unsafe { alloc.free(ls); }
                }
            }
            JS_FreeValue(ctx, lv);
        }
        JS_FreeValue(ctx, left_tn);

        const right_tn = delFindAdjacentTextInBlock(ctx, new_container, 0, new_container, false, alloc);
        if (jsIsObj(right_tn) && lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1) {
            const rv = getPropCStr(ctx, right_tn, "data");
            if (!jsIsUndefined(rv)) {
                if (rs := valueToSlice(ctx, rv, alloc)) {
                    if (rs.len > 0 && rs[0] == ' ') {
                        * = delCanonicalizeSpacesAfterDelete(ctx, right_tn, new_container, rs, 0, alloc);
                    }
                    unsafe { alloc.free(rs); }
                }
            }
            JS_FreeValue(ctx, rv);
        }
        JS_FreeValue(ctx, right_tn);
    }

    if (!ipContainerHasVisibleChild(ctx, container, alloc)) {
        if (ip_inline_chain.items.len > 0) {
            const inner_c = ipBuildEmptyLineWithInlineChain(ctx, doc, ce_fn, container, ip_inline_chain.items, alloc);
            JS_FreeValue(ctx, inner_c);
        } else {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, container, br);
                JS_FreeValue(ctx, br);
            }
        }
    }
    let caret_container = JS_DupValue(ctx, new_container);
    defer JS_FreeValue(ctx, caret_container);
    const nc_has_vis = ipContainerHasVisibleChild(ctx, new_container, alloc);
    let nc_only_single_br = false;
    if (nc_has_vis && ip_inline_chain.items.len > 0 && delGetChildCount(ctx, new_container) == 1) {
        const nc_fc = delGetChildAt(ctx, new_container, 0);
        if (ipIsInlineWrappedSingleBr(ctx, nc_fc, alloc)) {
            nc_only_single_br = true;
            delRemoveChild(ctx, new_container, nc_fc);
        }
        JS_FreeValue(ctx, nc_fc);
    }
    if (!nc_has_vis || nc_only_single_br) {
        if (ip_inline_chain.items.len > 0) {
            const inner_nc = ipBuildEmptyLineWithInlineChain(ctx, doc, ce_fn, new_container, ip_inline_chain.items, alloc);
            JS_FreeValue(ctx, caret_container);
            caret_container = inner_nc;
        } else {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, new_container, br);
                JS_FreeValue(ctx, br);
            }
        }
    }

    setRangeEndpoints(ctx, range, caret_container, 0, caret_container, 0);
    return true;
}


fn itSplitParagraphAtRange(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep: []const u8, alloc: std.mem.Allocator) {
    * = performInsertParagraph(ctx, doc, range, default_sep, alloc);
}


fn itExtractSpanColorFromNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 32) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (isBlockNodeForEditing(ctx, cur)) break;
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_span = std.mem.eql(u8, tag, "span");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_span) {
                if (col := extractStyleAttrPropLower(ctx, cur, "color", alloc)) {
                    JS_FreeValue(ctx, cur);
                    return col;
                }
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return null;
}


fn itExtractSpanColorAtRangeStart(ctx: *JSContext, sc: JSValue, so: i32, host: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(sc)) return null;
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    if (nt == 3) {
        return itExtractSpanColorFromNode(ctx, sc, host, alloc);
    }
    if (nt == 1) {
        const ch = delGetChildAt(ctx, sc, so);
        if (jsIsObj(ch)) {
            const res = itExtractSpanColorFromNode(ctx, ch, host, alloc);
            JS_FreeValue(ctx, ch);
            return res;
        }
        JS_FreeValue(ctx, ch);
    }
    return null;
}


fn itFindEnclosingFlexOrGridItemWalk(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 32) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (itIsFlexOrGridItem(ctx, cur, host, alloc)) return cur;
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


fn itShouldSaveInlineWrapper(ctx: *JSContext, elem: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    if (jsIsObj(host) && jsStrictEq(elem, host)) return false;
    if (isBlockNodeForEditing(ctx, elem)) return false;
    if (itIsFlexOrGridItem(ctx, elem, host, alloc)) return false;
    const tag = getNodeTagLower(ctx, elem, alloc);
    if (tag.len == 0) return false;
    defer unsafe { alloc.free(tag); }
    if (std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del") ||
        std.mem.eql(u8, tag, "ins") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "font")) {
        return true;
    }
    if (std.mem.eql(u8, tag, "span")) {
        const ga = getPropCStr(ctx, elem, "getAttribute");
        defer JS_FreeValue(ctx, ga);
        if (!JS_IsFunction(ctx, ga)) return false;
        const sk = jsNewString(ctx, "style");
        let sa: [1]JSValue = [sk];
        const sv = unsafe { JS_Call(ctx, ga, elem, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sk);
        if (jsIsException(sv)) {
            * = JS_GetException(ctx);
            return false;
        }
        defer JS_FreeValue(ctx, sv);
        if (jsIsNull(sv) || jsIsUndefined(sv)) return false;
        if (ss := valueToSlice(ctx, sv, alloc)) {
            const tr = std.mem.trim(u8, ss, " \t\r\n");
            const ok = tr.len > 0;
            unsafe { alloc.free(ss); }
            return ok;
        }
        return false;
    }
    return false;
}


fn itCollectInlineWrapperClones(
    ctx: *JSContext,
    doc: JSValue,
    node: JSValue,
    host: JSValue,
    out_wrappers: *ManagedVec<JSValue>,
    alloc: std.mem.Allocator,
) {
    if (!jsIsObj(node)) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (isBlockNodeForEditing(ctx, cur) || itIsFlexOrGridItem(ctx, cur, host, alloc)) break;
            if (itShouldSaveInlineWrapper(ctx, cur, host, alloc)) {
                const tag = getNodeTagLower(ctx, cur, alloc);
                if (tag.len > 0) {
                    const clone_el = fbCreateElem(ctx, doc, ce_fn, tag);
                    unsafe { alloc.free(tag); }
                    if (jsIsObj(clone_el)) {
                        ipCopyAttributesWithoutId(ctx, cur, clone_el, alloc);
                        out_wrappers.push(clone_el) catch JS_FreeValue(ctx, clone_el);
                    }
                }
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}


fn itStepIntoMatchingInlineWrappers(
    ctx: *JSContext,
    range: JSValue,
    wrappers: []const JSValue,
    alloc: std.mem.Allocator,
): bool {
    if (wrappers.len == 0) return false;
    const sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = getPropInt(ctx, range, "startOffset", 0);
    if (!jsIsObj(sc)) return false;
    let cand = jsNull();
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    if (nt == 1) {
        cand = delGetChildAt(ctx, sc, so);
    } else if (nt == 3 && so >= getNodeTextLen(ctx, sc)) {
        cand = getPropCStr(ctx, sc, "nextSibling");
    }
    if (!jsIsObj(cand)) {
        JS_FreeValue(ctx, cand);
        return false;
    }
    // Match wrappers from outermost (len-1) to innermost (0) down firstChild chain
    let cur = cand;
    let wi: usize = wrappers.len;
    while (wi > 0) {
        wi -= 1;
        if (!jsIsObj(cur) || getPropInt(ctx, cur, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const wt = getNodeTagLower(ctx, wrappers[wi], alloc);
        const ct = getNodeTagLower(ctx, cur, alloc);
        const same = wt.len > 0 && std.mem.eql(u8, wt, ct);
        if (wt.len > 0) unsafe { alloc.free(wt); }
        if (ct.len > 0) unsafe { alloc.free(ct); }
        if (!same) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const fc = getPropCStr(ctx, cur, "firstChild");
        JS_FreeValue(ctx, cur);
        cur = fc;
    }
    if (jsIsObj(cur) && getPropInt(ctx, cur, "nodeType", 0) == 3) {
        setRangeEndpoints(ctx, range, cur, 0, cur, 0);
        JS_FreeValue(ctx, cur);
        return true;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn itNodeAlreadyWrappedByTag(ctx: *JSContext, node: JSValue, host: JSValue, wrapper: JSValue, alloc: std.mem.Allocator): bool {
    const wt = getNodeTagLower(ctx, wrapper, alloc);
    if (wt.len == 0) return false;
    defer unsafe { alloc.free(wt); }
    let cur = getPropCStr(ctx, node, "parentNode");
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (isBlockNodeForEditing(ctx, cur) || itIsFlexOrGridItem(ctx, cur, host, alloc)) break;
            const ct = getNodeTagLower(ctx, cur, alloc);
            const same = std.mem.eql(u8, ct, wt);
            if (ct.len > 0) unsafe { alloc.free(ct); }
            if (same) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn itWrapNodeWithSavedWrappers(
    ctx: *JSContext,
    target_node: JSValue,
    wrappers: []const JSValue,
    host: JSValue,
    alloc: std.mem.Allocator,
) {
    if (wrappers.len == 0 || !jsIsObj(target_node)) return;
    // Build chain from innermost (0) to outermost (len-1), skipping already-present tags
    let chain = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer chain.deinit();
    let i: usize = 0;
    while (i < wrappers.len) : (i += 1) {
        if (!itNodeAlreadyWrappedByTag(ctx, target_node, host, wrappers[i], alloc)) {
            chain.push(wrappers[i]) catch {};
        }
    }
    if (chain.items.len == 0) return;
    const parent = getPropCStr(ctx, target_node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const outer = chain.items[chain.items.len - 1];
    delInsertBefore(ctx, parent, outer, target_node);
    let k: usize = chain.items.len - 1;
    while (k > 0) {
        k -= 1;
        delAppendChild(ctx, chain.items[k + 1], chain.items[k]);
    }
    delAppendChild(ctx, chain.items[0], target_node);
}


fn itFindNextBlockAfterEmptyInlines(ctx: *JSContext, container: JSValue, start_idx: i32, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let idx: i32 = start_idx;
    let guard: usize = 0;
    while (guard < 128) : (guard += 1) {
        const ch = delGetChildAt(ctx, container, idx);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            return jsNull();
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, ch) > 0) {
                JS_FreeValue(ctx, ch);
                return jsNull();
            }
        } else if (nt == 1) {
            if (isBlockNodeForEditing(ctx, ch)) {
                if (isNodeEditable(ctx, ch) && (!jsIsObj(host) || listIsInSubtree(ctx, host, ch))) {
                    return ch;
                }
                JS_FreeValue(ctx, ch);
                return jsNull();
            }
            const tag = getNodeTagLower(ctx, ch, alloc);
            const is_br = std.mem.eql(u8, tag, "br");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_br || !isElemEmptyOrEmptyTextOnly(ctx, ch) || itInlineElemHasVisibleBoxStyle(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                return jsNull();
            }
        }
        JS_FreeValue(ctx, ch);
        idx += 1;
    }
    return jsNull();
}


pub fn performInsertText(ctx: *JSContext, doc: JSValue, range: JSValue, text_val: []const u8, st: JSValue, style_with_css: bool, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    syncOverridesWithRange(ctx, st, range);
    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    let saved_fg: ([]u8)? = null;
    defer if (saved_fg != null) unsafe { alloc.free(saved_fg.?); }
    let saved_wrappers = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &saved_wrappers);
    let stepped_into_wrappers = false;
    if (non_collapsed) {
        const pt_host0 = getEditingHost(ctx, sc0);
        const pt_sb = delFindEnclosingBlock(ctx, sc0, pt_host0);
        const pt_eb = delFindEnclosingBlock(ctx, ec0, pt_host0);
        const pt_sc_cell = hrFindAncestorCell(ctx, sc0, pt_host0, alloc);
        const pt_ec_cell = hrFindAncestorCell(ctx, ec0, pt_host0, alloc);
        const pt_flex_item = itFindEnclosingFlexOrGridItemWalk(ctx, sc0, pt_host0, alloc);
        const diff_cells = (jsIsObj(pt_sc_cell) || jsIsObj(pt_ec_cell)) && !jsStrictEq(pt_sc_cell, pt_ec_cell);
        if (text_val.len > 0) {
            const first_txt = itFirstTextAtRangeStart(ctx, sc0, so0, pt_host0);
            if (jsIsObj(first_txt)) {
                itCollectInlineWrapperClones(ctx, doc, first_txt, pt_host0, &saved_wrappers, alloc);
                JS_FreeValue(ctx, first_txt);
            }
            if (saved_wrappers.items.len == 0) {
                saved_fg = itExtractSpanColorAtRangeStart(ctx, sc0, so0, pt_host0, alloc);
            }
        }
        JS_FreeValue(ctx, sc0);
        JS_FreeValue(ctx, ec0);
        if (diff_cells) {
            const ce_fn_pt = getPropCStr(ctx, doc, "createElement");
            let touched_cells = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &touched_cells);
            if (jsIsObj(pt_sc_cell)) touched_cells.push(JS_DupValue(ctx, pt_sc_cell)) catch {};
            if (jsIsObj(pt_ec_cell)) touched_cells.push(JS_DupValue(ctx, pt_ec_cell)) catch {};
            {
                let texts = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &texts);
                collectRangeTextNodes(ctx, range, &texts);
                let ti: usize = 0;
                while (ti < texts.items.len) : (ti += 1) {
                    const c = hrFindAncestorCell(ctx, texts.items[ti], pt_host0, alloc);
                    if (jsIsObj(c)) {
                        let dup = false;
                        let ci: usize = 0;
                        while (ci < touched_cells.items.len) : (ci += 1) {
                            if (jsStrictEq(touched_cells.items[ci], c)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup) touched_cells.push(c) catch JS_FreeValue(ctx, c) else JS_FreeValue(ctx, c);
                    } else {
                        JS_FreeValue(ctx, c);
                    }
                }
            }
            hrDeleteSelectionNoMerge(ctx, range, pt_host0, alloc);
            if (jsIsObj(pt_sc_cell) && listIsInSubtree(ctx, pt_host0, pt_sc_cell)) {
                const cur_sc = getPropCStr(ctx, range, "startContainer");
                const cur_in_cell = listIsInSubtree(ctx, pt_sc_cell, cur_sc);
                JS_FreeValue(ctx, cur_sc);
                if (!cur_in_cell) {
                    setRangeEndpoints(ctx, range, pt_sc_cell, 0, pt_sc_cell, 0);
                }
            }
            let ci: usize = 0;
            while (ci < touched_cells.items.len) : (ci += 1) {
                const cell = touched_cells.items[ci];
                const cur_sc_c = getPropCStr(ctx, range, "startContainer");
                pruneEmptyInlineSubtree(ctx, range, cell, cur_sc_c, alloc);
                JS_FreeValue(ctx, cur_sc_c);
                if (!ipContainerHasVisibleChild(ctx, cell, alloc)) {
                    const br = lbCreateBr(ctx, doc, ce_fn_pt);
                    if (jsIsObj(br)) {
                        delAppendChild(ctx, cell, br);
                        JS_FreeValue(ctx, br);
                    }
                }
            }
            JS_FreeValue(ctx, ce_fn_pt);
        } else {
            callRangeDeleteContents(ctx, range);
            const pt_sc = getPropCStr(ctx, range, "startContainer");
            const pt_host = getEditingHost(ctx, pt_sc);
            const pt_block = delFindEnclosingBlock(ctx, pt_sc, pt_host);
            const prune_root = if (jsIsObj(pt_block)) pt_block else pt_host;
            if (jsIsObj(prune_root)) {
                pruneEmptyInlineSubtree(ctx, range, prune_root, pt_sc, alloc);
            }
            if (saved_fg != null) {
                const pt_sc_after = getPropCStr(ctx, range, "startContainer");
                if (existing_col := itExtractSpanColorFromNode(ctx, pt_sc_after, pt_host, alloc)) {
                    unsafe { alloc.free(existing_col); }
                    unsafe { alloc.free(saved_fg.?); }
                    saved_fg = null;
                }
                JS_FreeValue(ctx, pt_sc_after);
            }
            JS_FreeValue(ctx, pt_block);
            JS_FreeValue(ctx, pt_host);
            JS_FreeValue(ctx, pt_sc);
            if (jsIsObj(pt_sb) && jsIsObj(pt_eb) && !jsStrictEq(pt_sb, pt_eb)) {
                const sp = getPropCStr(ctx, pt_sb, "parentNode");
                const ep = getPropCStr(ctx, pt_eb, "parentNode");
                const can_merge = jsIsObj(sp) && jsIsObj(ep) &&
                    !delIsAncestorOrSelf(ctx, pt_sb, pt_eb) &&
                    !delIsAncestorOrSelf(ctx, pt_eb, pt_sb) &&
                    !delIsTableBoundaryElem(ctx, pt_sb, alloc) &&
                    !delIsTableBoundaryElem(ctx, pt_eb, alloc) &&
                    isNodeEditable(ctx, pt_sb) && isNodeEditable(ctx, pt_eb) &&
                    (!jsIsObj(pt_host0) || (delIsAncestorOrSelf(ctx, pt_host0, pt_sb) && delIsAncestorOrSelf(ctx, pt_host0, pt_eb)));
                JS_FreeValue(ctx, sp);
                JS_FreeValue(ctx, ep);
                if (can_merge) {
                    delMergeBlocks(ctx, doc, range, pt_sb, pt_eb, pt_host0, style_with_css, alloc);
                }
            }
            // Keep caret inside the start flex/grid item or start block if deleteContents pulled it outside
            if (jsIsObj(pt_flex_item) && (!jsIsObj(pt_host0) || delIsAncestorOrSelf(ctx, pt_host0, pt_flex_item))) {
                const cur_sc2 = getPropCStr(ctx, range, "startContainer");
                const inside_fi = delIsAncestorOrSelf(ctx, pt_flex_item, cur_sc2);
                JS_FreeValue(ctx, cur_sc2);
                if (!inside_fi) {
                    setRangeEndpoints(ctx, range, pt_flex_item, 0, pt_flex_item, 0);
                }
            } else if (jsIsObj(pt_sb) && (!jsIsObj(pt_host0) || (!jsStrictEq(pt_sb, pt_host0) && delIsAncestorOrSelf(ctx, pt_host0, pt_sb)))) {
                const cur_sc2 = getPropCStr(ctx, range, "startContainer");
                const inside_sb = delIsAncestorOrSelf(ctx, pt_sb, cur_sc2);
                JS_FreeValue(ctx, cur_sc2);
                if (!inside_sb) {
                    setRangeEndpoints(ctx, range, pt_sb, 0, pt_sb, 0);
                }
            }
            if (saved_wrappers.items.len > 0) {
                stepped_into_wrappers = itStepIntoMatchingInlineWrappers(ctx, range, saved_wrappers.items, alloc);
            }
        }
        JS_FreeValue(ctx, pt_flex_item);
        JS_FreeValue(ctx, pt_sc_cell);
        JS_FreeValue(ctx, pt_ec_cell);
        JS_FreeValue(ctx, pt_sb);
        JS_FreeValue(ctx, pt_eb);
        JS_FreeValue(ctx, pt_host0);
    } else {
        JS_FreeValue(ctx, sc0);
        JS_FreeValue(ctx, ec0);
    }

    // Handle '\n' in normal/nowrap white-space by splitting into paragraphs
    if (std.mem.indexOfScalar(u8, text_val, '\n') != null) {
        const sc_nl = getPropCStr(ctx, range, "startContainer");
        const ws_nl = lbGetWhiteSpaceMode(ctx, sc_nl, alloc);
        JS_FreeValue(ctx, sc_nl);
        if (ws_nl == 0) {
            let pos: usize = 0;
            while (pos <= text_val.len) {
                const nl_opt = std.mem.indexOfScalarPos(u8, text_val, pos, '\n');
                let seg_end: usize = text_val.len;
                if (nl_i := nl_opt) {
                    seg_end = nl_i;
                }
                if (seg_end > pos) {
                    * = performInsertText(ctx, doc, range, text_val[pos..seg_end], st, style_with_css, default_sep);
                }
                if (nl_opt == null) break;
                itSplitParagraphAtRange(ctx, doc, range, default_sep, alloc);
                pos = seg_end + 1;
            }
            return true;
        }
    }

    const ov_fn = getValueOverrideSlice(ctx, st, "fontname", alloc);
    const ov_fs = getValueOverrideSlice(ctx, st, "fontsize", alloc);
    const ov_fs_inner = getInnerFontSizeOverrideSlice(ctx, st, alloc);
    const ov_fg = getValueOverrideSlice(ctx, st, "forecolor", alloc);
    const ov_bg = getValueOverrideSlice(ctx, st, "backcolor", alloc);
    const ov_link = getValueOverrideSlice(ctx, st, "createlink", alloc);
    defer if (ov_fn != null) unsafe { alloc.free(ov_fn.?); }
    defer if (ov_fs != null) unsafe { alloc.free(ov_fs.?); }
    defer if (ov_fs_inner != null) unsafe { alloc.free(ov_fs_inner.?); }
    defer if (ov_fg != null) unsafe { alloc.free(ov_fg.?); }
    defer if (ov_bg != null) unsafe { alloc.free(ov_bg.?); }
    defer if (ov_link != null) unsafe { alloc.free(ov_link.?); }
    const has_saved_wrappers = saved_wrappers.items.len > 0 && !stepped_into_wrappers;
    const has_bool_overrides = hasAnyBoolStyleOverride(ctx, st);
    const has_overrides = ov_fn != null || ov_fs != null || ov_fs_inner != null || ov_fg != null || ov_bg != null || ov_link != null || has_bool_overrides || saved_fg != null || has_saved_wrappers;

    // If range is in an Element, remove trailing/placeholder <br> or step into adjacent Text node
    {
        const sc_pre = getPropCStr(ctx, range, "startContainer");
        let so_pre = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(sc_pre) && getPropInt(ctx, sc_pre, "nodeType", 0) == 1 && text_val.len > 0) {
            const host_pre = getEditingHost(ctx, sc_pre);
            let removed_br = false;
            const cur_ch = delGetChildAt(ctx, sc_pre, so_pre);
            if (jsIsObj(cur_ch) && getPropInt(ctx, cur_ch, "nodeType", 0) == 1) {
                const tag_ch = getNodeTagLower(ctx, cur_ch, alloc);
                const is_br_ch = std.mem.eql(u8, tag_ch, "br");
                if (tag_ch.len > 0) unsafe { alloc.free(tag_ch); }
                if (is_br_ch && itOnlyEmptyInlineAfter(ctx, cur_ch, host_pre, alloc)) {
                    delRemoveChild(ctx, sc_pre, cur_ch);
                    removed_br = true;
                }
            }
            JS_FreeValue(ctx, cur_ch);
            let moved_into_block = false;
            if (!removed_br && so_pre > 0) {
                const prev_br = delGetChildAt(ctx, sc_pre, so_pre - 1);
                if (jsIsObj(prev_br) && getPropInt(ctx, prev_br, "nodeType", 0) == 1) {
                    const tag_pb = getNodeTagLower(ctx, prev_br, alloc);
                    const is_pb = std.mem.eql(u8, tag_pb, "br");
                    if (tag_pb.len > 0) unsafe { alloc.free(tag_pb); }
                    if (is_pb) {
                        if (itOnlyEmptyInlineAfter(ctx, prev_br, host_pre, alloc)) {
                            delRemoveChild(ctx, sc_pre, prev_br);
                            so_pre -= 1;
                            setRangeEndpoints(ctx, range, sc_pre, so_pre, sc_pre, so_pre);
                        } else {
                            const next_blk = itFindNextBlockAfterEmptyInlines(ctx, sc_pre, so_pre, host_pre, alloc);
                            if (jsIsObj(next_blk)) {
                                setRangeEndpoints(ctx, range, next_blk, 0, next_blk, 0);
                                if (!has_overrides) {
                                    const blk_fc = delGetChildAt(ctx, next_blk, 0);
                                    if (jsIsObj(blk_fc) && getPropInt(ctx, blk_fc, "nodeType", 0) == 3 && isNodeEditable(ctx, blk_fc)) {
                                        setRangeEndpoints(ctx, range, blk_fc, 0, blk_fc, 0);
                                    }
                                    JS_FreeValue(ctx, blk_fc);
                                }
                                moved_into_block = true;
                            }
                            JS_FreeValue(ctx, next_blk);
                        }
                    }
                }
                JS_FreeValue(ctx, prev_br);
            }
            JS_FreeValue(ctx, host_pre);
            if (!has_overrides && !moved_into_block) {
                if (so_pre > 0) {
                    const prev_ch = delGetChildAt(ctx, sc_pre, so_pre - 1);
                    if (jsIsObj(prev_ch) && getPropInt(ctx, prev_ch, "nodeType", 0) == 3 && isNodeEditable(ctx, prev_ch)) {
                        const plen = getNodeTextLen(ctx, prev_ch);
                        setRangeEndpoints(ctx, range, prev_ch, plen, prev_ch, plen);
                    }
                    JS_FreeValue(ctx, prev_ch);
                } else {
                    const next_ch = delGetChildAt(ctx, sc_pre, 0);
                    if (jsIsObj(next_ch) && getPropInt(ctx, next_ch, "nodeType", 0) == 3 && isNodeEditable(ctx, next_ch)) {
                        setRangeEndpoints(ctx, range, next_ch, 0, next_ch, 0);
                    }
                    JS_FreeValue(ctx, next_ch);
                }
            }
        }
        JS_FreeValue(ctx, sc_pre);
    }

    const sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const host_it = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_it);
    const ws_it = lbGetWhiteSpaceMode(ctx, sc, alloc);

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
        const utf16_len = utf16LenOfUtf8(full_s);
        const c_so = if (so < 0) @as(i32, 0) else if (so > utf16_len) utf16_len else so;
        const u_so = utf16OffsetToUtf8Byte(full_s, c_so);

        if (has_overrides && text_val.len > 0) {
            const parent = getPropCStr(ctx, sc, "parentNode");
            const ct_fn = getPropCStr(ctx, doc, "createTextNode");
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            defer JS_FreeValue(ctx, parent);
            defer JS_FreeValue(ctx, ct_fn);
            defer JS_FreeValue(ctx, ins_fn);
            defer JS_FreeValue(ctx, rem_fn);
            if (jsIsObj(parent) && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const before = full_s[0..u_so];
                const after = full_s[u_so..full_s.len];
                if (before.len > 0) {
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
                const tj = jsNewString(ctx, text_val);
                let ta: [1]JSValue = [tj];
                const tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ta[0])) };
                JS_FreeValue(ctx, tj);
                if (!jsIsException(tn)) {
                    let ia2: [2]JSValue = [tn, sc];
                    const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    if (after.len > 0) {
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
                    if (has_saved_wrappers) {
                        itWrapNodeWithSavedWrappers(ctx, tn, saved_wrappers.items, host_it, alloc);
                    }
                    if (ov_link != null) wrapNodeWithLinkOverride(ctx, doc, tn, ov_link.?);
                    if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                    if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                    if (ov_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                    } else if (saved_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                    }
                    if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                    if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                    if (ov_fs_inner != null && ov_fs == null &&
                        (isNodeStyledForCommand(ctx, tn, "subscript") || isNodeStyledForCommand(ctx, tn, "superscript")))
                    {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs_inner.?, style_with_css);
                    }
                    const end_off = utf16LenOfUtf8(text_val);
                    setRangeEndpoints(ctx, range, tn, end_off, tn, end_off);
                    JS_FreeValue(ctx, tn);
                    clearAllValueOverrides(ctx, st);
                    clearAllStyleOverrides(ctx, st);
                    return true;
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }

        // Remove empty-block placeholder '\n' in white-space: pre / pre-line
        if (text_val.len > 0 && (ws_it == 1 || ws_it == 2) && c_so == 0 && std.mem.eql(u8, full_s, "\n") &&
            !itHasVisibleBeforeInBlock(ctx, sc, host_it, alloc) && !itHasVisibleAfterInBlock(ctx, sc, host_it, alloc)) {
            unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, text_val)); }
            const end_off_pre = utf16LenOfUtf8(text_val);
            setRangeEndpoints(ctx, range, sc, end_off_pre, sc, end_off_pre);
            return true;
        }

        // In white-space: pre-line, collapse trailing spaces before '\n' when inserting text right before '\n'
        let eff_before = full_s[0..u_so];
        let eff_so = u_so;
        if (ws_it == 2 && text_val.len > 0 && !itIsAllAsciiSpaces(text_val) &&
            u_so < full_s.len && full_s[u_so] == '\n' && u_so > 0 && full_s[u_so - 1] == ' ') {
            let trim_pos = u_so;
            while (trim_pos > 0 && full_s[trim_pos - 1] == ' ') {
                trim_pos -= 1;
            }
            eff_before = full_s[0..trim_pos];
            eff_so = trim_pos;
        }

        let buf = OwnedBytes.init(alloc);
        defer buf.deinit();
        buf.appendSlice(eff_before) catch return true;
        buf.appendSlice(text_val) catch return true;
        buf.appendSlice(full_s[u_so..full_s.len]) catch return true;
        let new_off = utf16LenOfUtf8(eff_before) + utf16LenOfUtf8(text_val);
        if ((ws_it == 0 || ws_it == 2) && itIsAllAsciiSpaces(text_val)) {
            new_off = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, eff_so, eff_so + text_val.len, alloc);
        } else {
            const after_ins = eff_so + text_val.len;
            const need_left = (ws_it == 0 || ws_it == 2) && text_val.len > 0 && itHasTrailingSpaceOrNbsp(buf.items, eff_so);
            const need_right = (ws_it == 0 || ws_it == 2) && text_val.len > 0 && itHasLeadingSpaceOrNbsp(buf.items, after_ins);
            if (need_left) {
                const left_end_off = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, eff_so, eff_so, alloc);
                new_off = left_end_off + utf16LenOfUtf8(text_val);
                if (need_right) {
                    const updated_v = getPropCStr(ctx, sc, "data");
                    if (!jsIsUndefined(updated_v)) {
                        if (updated_s := valueToSlice(ctx, updated_v, alloc)) {
                            const updated_after = utf16OffsetToUtf8Byte(updated_s, new_off);
                            if (itHasLeadingSpaceOrNbsp(updated_s, updated_after)) {
                                * = itCanonicalizeInsertedSpace(ctx, sc, host_it, updated_s, updated_after, updated_after, alloc);
                            }
                            unsafe { alloc.free(updated_s); }
                        }
                    }
                    JS_FreeValue(ctx, updated_v);
                }
            } else if (need_right) {
                * = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, after_ins, after_ins, alloc);
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, buf.items)); }
            }
        }
        setRangeEndpoints(ctx, range, sc, new_off, sc, new_off);
        return true;
    }

    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, ct_fn);
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, in_fn)) {
        const tj = jsNewString(ctx, text_val);
        let ca: [1]JSValue = [tj];
        const tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ca[0])) };
        JS_FreeValue(ctx, tj);
        if (!jsIsException(tn)) {
            let ia: [1]JSValue = [tn];
            const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            if ((ws_it == 0 || ws_it == 2) && itIsAllAsciiSpaces(text_val)) {
                const new_off = itCanonicalizeInsertedSpace(ctx, tn, host_it, text_val, 0, text_val.len, alloc);
                if (has_overrides) {
                    if (has_saved_wrappers) {
                        itWrapNodeWithSavedWrappers(ctx, tn, saved_wrappers.items, host_it, alloc);
                    }
                    if (ov_link != null) wrapNodeWithLinkOverride(ctx, doc, tn, ov_link.?);
                    if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                    if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                    if (ov_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                    } else if (saved_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                    }
                    if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                    if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                    if (ov_fs_inner != null && ov_fs == null &&
                        (isNodeStyledForCommand(ctx, tn, "subscript") || isNodeStyledForCommand(ctx, tn, "superscript")))
                    {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs_inner.?, style_with_css);
                    }
                    clearAllValueOverrides(ctx, st);
                    clearAllStyleOverrides(ctx, st);
                }
                setRangeEndpoints(ctx, range, tn, new_off, tn, new_off);
                JS_FreeValue(ctx, tn);
                return true;
            }
            if (has_overrides && text_val.len > 0) {
                if (has_saved_wrappers) {
                    itWrapNodeWithSavedWrappers(ctx, tn, saved_wrappers.items, host_it, alloc);
                }
                if (ov_link != null) wrapNodeWithLinkOverride(ctx, doc, tn, ov_link.?);
                if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                if (ov_fg != null) {
                    wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                } else if (saved_fg != null) {
                    wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                }
                if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                if (ov_fs_inner != null && ov_fs == null &&
                    (isNodeStyledForCommand(ctx, tn, "subscript") || isNodeStyledForCommand(ctx, tn, "superscript")))
                {
                    wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs_inner.?, style_with_css);
                }
                clearAllValueOverrides(ctx, st);
                clearAllStyleOverrides(ctx, st);
                const end_off_el = utf16LenOfUtf8(text_val);
                setRangeEndpoints(ctx, range, tn, end_off_el, tn, end_off_el);
                JS_FreeValue(ctx, tn);
                return true;
            }
            const col = getPropCStr(ctx, range, "collapse");
            if (JS_IsFunction(ctx, col)) {
                let fa: [1]JSValue = [jsBool(false)];
                const cr = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&fa[0])) };
                if (jsIsException(cr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, cr);
            }
            JS_FreeValue(ctx, col);
            JS_FreeValue(ctx, tn);
        } else {
            * = JS_GetException(ctx);
        }
    }
    return true;
}
