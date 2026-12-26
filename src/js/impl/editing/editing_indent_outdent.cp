// src/js/impl/editing/editing_indent_outdent.cp
// W3C Editing indentation commands: outdent, indent

import {
    JSContext, JSValue, JS_DupValue, JS_FreeValue, JS_GetPropertyUint32, JS_IsFunction, jsNull,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    callGetAttributeExact, callGetAttributeLower, callRemoveAttribute, callSetAttribute,
    collectNodeChildren, collectRangeTextNodes, freeJSValueList, getEditingHost, getNodeTagLower,
    isBlockNodeForEditing, isNodeEditable, setRangeEndpoints, unwrapPreservingChildren,
} from "./editing_common.cp";
import {
    delAppendChild, delGetChildCount, delIsBrNode, delRemoveChild, fbCreateElem, fbInsertBefore,
    fbMoveAllChildren, findDirectChildIndexForJustify, outdentExtractStyleColor,
    outdentWrapLiChildrenWithColor, rfCloneShallowWithoutId,
} from "./editing_dom_utils.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

fn outdentIsIndentCssProp(prop_raw: []const u8): bool {
    const p = std.mem.trim(u8, prop_raw, " \t\r\n");
    if (p.len == 0) return true;
    let s = p;
    if (s.len > 8 && std.ascii.eqlIgnoreCase(s[0..8], "-webkit-")) s = s[8..];
    else if (s.len > 5 && std.ascii.eqlIgnoreCase(s[0..5], "-moz-")) s = s[5..];
    if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "margin")) return true;
    if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "border")) return true;
    if (s.len >= 7 && std.ascii.eqlIgnoreCase(s[0..7], "padding")) return true;
    return false;
}


fn outdentStyleHasMargin(style_str: []const u8): bool {
    let it = std.mem.splitScalar(u8, style_str, ';');
    while (decl := it.next()) {
        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
            const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
            let s = prop;
            if (s.len > 8 && std.ascii.eqlIgnoreCase(s[0..8], "-webkit-")) s = s[8..];
            if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "margin")) return true;
        }
    }
    return false;
}


pub fn outdentIsIndentationElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (std.mem.eql(u8, tag, "blockquote")) return true;
    if (!std.mem.eql(u8, tag, "div")) return false;
    if (st := callGetAttributeLower(ctx, node, "style", alloc)) {
        defer unsafe { alloc.free(st); }
        return outdentStyleHasMargin(st);
    }
    return false;
}


pub fn outdentIsSimpleIndentationElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!outdentIsIndentationElem(ctx, node, alloc)) return false;
    const attrs = getPropCStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const nm = getPropCStr(ctx, attr, "name");
                let ok = false;
                if (ns := valueToLowerSlice(ctx, nm, alloc)) {
                    ok = std.mem.eql(u8, ns, "style") || std.mem.eql(u8, ns, "dir");
                    unsafe { alloc.free(ns); }
                }
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, attr);
                if (!ok) return false;
            } else {
                JS_FreeValue(ctx, attr);
            }
        }
    }
    if (st := callGetAttributeLower(ctx, node, "style", alloc)) {
        defer unsafe { alloc.free(st); }
        let it = std.mem.splitScalar(u8, st, ';');
        while (decl := it.next()) {
            const trimmed = std.mem.trim(u8, decl, " \t\r\n");
            if (trimmed.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
                if (!outdentIsIndentCssProp(trimmed[0..colon])) return false;
            }
        }
    }
    return true;
}


fn outdentStripIndentPropsAndMakeDiv(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, alloc: std.mem.Allocator) {
    callRemoveAttribute(ctx, elem, "dir");
    if (st_raw := callGetAttributeExact(ctx, elem, "style", alloc)) {
        defer unsafe { alloc.free(st_raw); }
        let kept = OwnedBytes.init(alloc);
        defer kept.deinit();
        let it = std.mem.splitScalar(u8, st_raw, ';');
        while (decl := it.next()) {
            const trimmed = std.mem.trim(u8, decl, " \t\r\n");
            if (trimmed.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
                if (!outdentIsIndentCssProp(trimmed[0..colon])) {
                    if (kept.items.len > 0) kept.appendSlice("; ") catch {};
                    kept.appendSlice(trimmed) catch {};
                }
            }
        }
        if (kept.items.len == 0) {
            callRemoveAttribute(ctx, elem, "style");
        } else {
            callSetAttribute(ctx, elem, "style", kept.items);
        }
    }
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const div_el = fbCreateElem(ctx, doc, ce_fn, "div");
    if (!jsIsObj(div_el)) return;
    defer JS_FreeValue(ctx, div_el);
    // Copy all remaining attributes from elem to div_el
    const attrs = getPropCStr(ctx, elem, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const nm = getPropCStr(ctx, attr, "name");
                const vl = getPropCStr(ctx, attr, "value");
                if (ns := valueToSlice(ctx, nm, alloc)) {
                    if (vs := valueToSlice(ctx, vl, alloc)) {
                        callSetAttribute(ctx, div_el, ns, vs);
                        unsafe { alloc.free(vs); }
                    }
                    unsafe { alloc.free(ns); }
                }
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, vl);
            }
            JS_FreeValue(ctx, attr);
        }
    }
    fbInsertBefore(ctx, parent, div_el, elem);
    fbMoveAllChildren(ctx, elem, div_el);
    delRemoveChild(ctx, parent, elem);
}


fn outdentWrapSiblingsInBlockquote(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, parent: JSValue, sibs: []const JSValue) {
    if (sibs.len == 0) return;
    const bq = fbCreateElem(ctx, doc, ce_fn, "blockquote");
    if (!jsIsObj(bq)) return;
    defer JS_FreeValue(ctx, bq);
    fbInsertBefore(ctx, parent, bq, sibs[0]);
    let i: usize = 0;
    while (i < sibs.len) : (i += 1) {
        delAppendChild(ctx, bq, sibs[i]);
    }
}


pub fn outdentSingleBlockNode(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, node: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || !isNodeEditable(ctx, node)) return;
    if (outdentIsSimpleIndentationElem(ctx, node, alloc)) {
        unwrapPreservingChildren(ctx, node);
        return;
    }
    if (outdentIsIndentationElem(ctx, node, alloc)) {
        outdentStripIndentPropsAndMakeDiv(ctx, doc, ce_fn, node, alloc);
        return;
    }

    let anc_list = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &anc_list);

    // First pass: look for simple indentation element
    let cur = getPropCStr(ctx, node, "parentNode");
    let found_simple = false;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_list = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_list) break;
        if (outdentIsSimpleIndentationElem(ctx, cur, alloc)) {
            found_simple = true;
            break;
        }
        anc_list.push(JS_DupValue(ctx, cur)) catch {};
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }

    // Second pass: if no simple indentation element, look for any indentation element
    if (!found_simple) {
        JS_FreeValue(ctx, cur);
        freeJSValueList(ctx, &anc_list);
        cur = getPropCStr(ctx, node, "parentNode");
        while (jsIsObj(cur) && !jsStrictEq(cur, host) && getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_list = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_list) break;
            if (outdentIsIndentationElem(ctx, cur, alloc)) break;
            anc_list.push(JS_DupValue(ctx, cur)) catch {};
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
    }
    defer JS_FreeValue(ctx, cur);

    if (!jsIsObj(cur) || jsStrictEq(cur, host) || !isNodeEditable(ctx, cur) || !outdentIsIndentationElem(ctx, cur, alloc)) {
        return;
    }

    const orig_anc = JS_DupValue(ctx, cur);
    defer JS_FreeValue(ctx, orig_anc);
    anc_list.push(JS_DupValue(ctx, cur)) catch {};

    while (anc_list.items.len > 0) {
        const cur_anc = anc_list.pop().?;
        defer JS_FreeValue(ctx, cur_anc);
        const target_node = if (anc_list.items.len == 0) node else anc_list.items[anc_list.items.len - 1];

        let kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, cur_anc, &kids);
        let t_idx_opt: usize? = null;
        let ki: usize = 0;
        while (ki < kids.items.len) : (ki += 1) {
            if (jsStrictEq(kids.items[ki], target_node)) {
                t_idx_opt = ki;
                break;
            }
        }
        if (t_idx := t_idx_opt) {
            if (t_idx > 0) {
                let all_ws = true;
                let wi: usize = 0;
                while (wi < t_idx) : (wi += 1) {
                    if (!indentIsWhitespaceText(ctx, kids.items[wi], alloc)) {
                        all_ws = false;
                        break;
                    }
                }
                if (!all_ws) {
                    outdentWrapSiblingsInBlockquote(ctx, doc, ce_fn, cur_anc, kids.items[0..t_idx]);
                }
            }
            if (t_idx + 1 < kids.items.len) {
                let all_ws = true;
                let wi: usize = t_idx + 1;
                while (wi < kids.items.len) : (wi += 1) {
                    if (!indentIsWhitespaceText(ctx, kids.items[wi], alloc)) {
                        all_ws = false;
                        break;
                    }
                }
                if (!all_ws) {
                    outdentWrapSiblingsInBlockquote(ctx, doc, ce_fn, cur_anc, kids.items[t_idx + 1 ..]);
                }
            }
        }
    }

    if (outdentIsSimpleIndentationElem(ctx, orig_anc, alloc)) {
        unwrapPreservingChildren(ctx, orig_anc);
    } else {
        outdentStripIndentPropsAndMakeDiv(ctx, doc, ce_fn, orig_anc, alloc);
    }
}


fn outdentIsListOnlyAttr(attr_name: []const u8): bool {
    return std.ascii.eqlIgnoreCase(attr_name, "start") ||
        std.ascii.eqlIgnoreCase(attr_name, "reversed") ||
        std.ascii.eqlIgnoreCase(attr_name, "type");
}


fn outdentListHasNonListAttrs(ctx: *JSContext, src: JSValue, alloc: std.mem.Allocator): bool {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return false;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        let keep = false;
        if (jsIsObj(attr)) {
            const nm = getPropCStr(ctx, attr, "name");
            if (ns := valueToSlice(ctx, nm, alloc)) {
                if (!outdentIsListOnlyAttr(ns)) keep = true;
                unsafe { alloc.free(ns); }
            }
            JS_FreeValue(ctx, nm);
        }
        JS_FreeValue(ctx, attr);
        if (keep) return true;
    }
    return false;
}


fn outdentCopyNonListAttrs(ctx: *JSContext, src: JSValue, dst: JSValue, alloc: std.mem.Allocator) {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        if (jsIsObj(attr)) {
            const nm = getPropCStr(ctx, attr, "name");
            const vl = getPropCStr(ctx, attr, "value");
            if (ns := valueToSlice(ctx, nm, alloc)) {
                if (!outdentIsListOnlyAttr(ns)) {
                    if (vs := valueToSlice(ctx, vl, alloc)) {
                        callSetAttribute(ctx, dst, ns, vs);
                        unsafe { alloc.free(vs); }
                    }
                }
                unsafe { alloc.free(ns); }
            }
            JS_FreeValue(ctx, nm);
            JS_FreeValue(ctx, vl);
        }
        JS_FreeValue(ctx, attr);
    }
}


fn outdentCopyAllAttrs(ctx: *JSContext, src: JSValue, dst: JSValue, alloc: std.mem.Allocator) {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        if (jsIsObj(attr)) {
            const nm = getPropCStr(ctx, attr, "name");
            const vl = getPropCStr(ctx, attr, "value");
            if (ns := valueToSlice(ctx, nm, alloc)) {
                if (vs := valueToSlice(ctx, vl, alloc)) {
                    callSetAttribute(ctx, dst, ns, vs);
                    unsafe { alloc.free(vs); }
                }
                unsafe { alloc.free(ns); }
            }
            JS_FreeValue(ctx, nm);
            JS_FreeValue(ctx, vl);
        }
        JS_FreeValue(ctx, attr);
    }
}


pub fn outdentIsListElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const t = getNodeTagLower(ctx, node, alloc);
    const ok = std.mem.eql(u8, t, "ol") || std.mem.eql(u8, t, "ul");
    if (t.len > 0) unsafe { alloc.free(t); }
    return ok;
}


pub fn outdentIsLiElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const t = getNodeTagLower(ctx, node, alloc);
    const ok = std.mem.eql(u8, t, "li");
    if (t.len > 0) unsafe { alloc.free(t); }
    return ok;
}


fn outdentAllNodesWs(ctx: *JSContext, nodes: []const JSValue, alloc: std.mem.Allocator): bool {
    let i: usize = 0;
    while (i < nodes.len) : (i += 1) {
        if (!indentIsWhitespaceText(ctx, nodes[i], alloc)) return false;
    }
    return true;
}


fn outdentMergeListChildren(ctx: *JSContext, dst_list: JSValue, src_list: JSValue) {
    let sk = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &sk);
    collectNodeChildren(ctx, src_list, &sk);
    let i: usize = 0;
    while (i < sk.items.len) : (i += 1) {
        delAppendChild(ctx, dst_list, sk.items[i]);
    }
}


fn outdentNodeEqualsOrContains(ctx: *JSContext, container: JSValue, target: JSValue): bool {
    if (!jsIsObj(container) || !jsIsObj(target)) return false;
    let cur = JS_DupValue(ctx, target);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsStrictEq(cur, container)) {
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


pub fn outdentFixDisallowedLi(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, li: JSValue, default_sep: []const u8) {
    const alloc = std.heap.c_allocator;
    const sep = if (std.mem.eql(u8, default_sep, "p")) "p" else "div";
    const parent = getPropCStr(ctx, li, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, li, &kids);

    let has_block = false;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (isBlockNodeForEditing(ctx, kids.items[i])) {
            has_block = true;
            break;
        }
    }

    if (!has_block) {
        const nb = fbCreateElem(ctx, doc, ce_fn, sep);
        if (!jsIsObj(nb)) return;
        defer JS_FreeValue(ctx, nb);
        outdentCopyAllAttrs(ctx, li, nb, alloc);
        fbInsertBefore(ctx, parent, nb, li);
        fbMoveAllChildren(ctx, li, nb);
        delRemoveChild(ctx, parent, li);
        return;
    }

    // Has block children (e.g. <li><div>foo</div>bar</li>): unwrap li and wrap inline runs in sep
    let k: usize = 0;
    while (k < kids.items.len) {
        if (isBlockNodeForEditing(ctx, kids.items[k])) {
            fbInsertBefore(ctx, parent, kids.items[k], li);
            k += 1;
        } else {
            const nb = fbCreateElem(ctx, doc, ce_fn, sep);
            if (jsIsObj(nb)) {
                fbInsertBefore(ctx, parent, nb, li);
                while (k < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[k])) : (k += 1) {
                    delAppendChild(ctx, nb, kids.items[k]);
                }
                JS_FreeValue(ctx, nb);
            } else {
                k += 1;
            }
        }
    }
    delRemoveChild(ctx, parent, li);
}


fn outdentListItemsRange(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, list_el: JSValue, lo_in: usize, hi_in: usize, default_sep: []const u8, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    const lp = getPropCStr(ctx, list_el, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp)) return;

    let lp_is_list = false;
    if (getPropInt(ctx, lp, "nodeType", 0) == 1) {
        const lpt = getNodeTagLower(ctx, lp, alloc);
        lp_is_list = indentIsListTag(lpt);
        if (lpt.len > 0) unsafe { alloc.free(lpt); }
    }

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (lo_in > hi_in || hi_in >= kids.items.len) return;

    let lo = lo_in;
    let hi = hi_in;
    while (lo > 0 && indentIsWhitespaceText(ctx, kids.items[lo - 1], alloc)) {
        lo -= 1;
    }
    while (hi + 1 < kids.items.len && indentIsWhitespaceText(ctx, kids.items[hi + 1], alloc)) {
        hi += 1;
    }

    let lead_all_ws = true;
    let lw: usize = 0;
    while (lw < lo) : (lw += 1) {
        if (!indentIsWhitespaceText(ctx, kids.items[lw], alloc)) {
            lead_all_ws = false;
            break;
        }
    }
    let trail_all_ws = true;
    let tw: usize = hi + 1;
    while (tw < kids.items.len) : (tw += 1) {
        if (!indentIsWhitespaceText(ctx, kids.items[tw], alloc)) {
            trail_all_ws = false;
            break;
        }
    }

    // If list is directly inside an indentation element (e.g. <blockquote><ol><li>[foo]</ol></blockquote>)
    // and the whole list is selected, outdent the list element itself out of the blockquote.
    if (!lp_is_list && lead_all_ws && trail_all_ws && !jsStrictEq(lp, host) && outdentIsIndentationElem(ctx, lp, alloc)) {
        outdentSingleBlockNode(ctx, doc, ce_fn, list_el, host, alloc);
        return;
    }

    // If a single nested <ol>/<ul> child inside <ol>/<ul> is selected (e.g. <ol><li>foo</li>{<ol><li>bar</ol>}<li>baz</ol>),
    // unwrap it in place so its <li> items become direct children of list_el.
    if (lo == hi && outdentIsListElem(ctx, kids.items[lo], alloc)) {
        const sub_list = kids.items[lo];
        const sub_color = outdentExtractStyleColor(ctx, sub_list, alloc);
        defer if (sub_color.len > 0) unsafe { alloc.free(sub_color); }
        let sk = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &sk);
        collectNodeChildren(ctx, sub_list, &sk);
        let si: usize = 0;
        while (si < sk.items.len) : (si += 1) {
            if (sub_color.len > 0 && outdentIsLiElem(ctx, sk.items[si], alloc)) {
                outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, sk.items[si], sub_color, style_with_css, alloc);
            }
            fbInsertBefore(ctx, list_el, sk.items[si], sub_list);
        }
        delRemoveChild(ctx, list_el, sub_list);
        return;
    }

    const list_color = outdentExtractStyleColor(ctx, list_el, alloc);
    defer if (list_color.len > 0) unsafe { alloc.free(list_color); }

    // If outdenting a nested list directly inside an outer <li> of an <ol>/<ul>
    // (e.g. <ol><li>foo<ol><li>[bar]<li>baz</ol><li>quz</ol>),
    // promote the selected <li> items directly into the outer list after that <li>.
    if (!lp_is_list && getPropInt(ctx, lp, "nodeType", 0) == 1 && outdentIsLiElem(ctx, lp, alloc)) {
        const outer_list = getPropCStr(ctx, lp, "parentNode");
        if (jsIsObj(outer_list) && outdentIsListElem(ctx, outer_list, alloc)) {
            let okids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &okids);
            collectNodeChildren(ctx, lp, &okids);
            const li_idx_i = findDirectChildIndexForJustify(ctx, lp, okids.items, list_el);
            if (li_idx_i >= 0) {
                const li_idx: usize = @intCast(li_idx_i);
                const outer_next = getPropCStr(ctx, lp, "nextSibling");
                defer JS_FreeValue(ctx, outer_next);
                if (lo > 0 && !lead_all_ws) {
                    fbInsertBefore(ctx, outer_list, list_el, outer_next);
                }
                let k: usize = lo;
                while (k <= hi) : (k += 1) {
                    if (list_color.len > 0 && outdentIsLiElem(ctx, kids.items[k], alloc)) {
                        outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, kids.items[k], list_color, style_with_css, alloc);
                    }
                    fbInsertBefore(ctx, outer_list, kids.items[k], outer_next);
                }
                if (hi + 1 < kids.items.len && !trail_all_ws) {
                    const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                    if (jsIsObj(tail_list)) {
                        let t: usize = hi + 1;
                        while (t < kids.items.len) : (t += 1) {
                            delAppendChild(ctx, tail_list, kids.items[t]);
                        }
                        fbInsertBefore(ctx, outer_list, tail_list, outer_next);
                        JS_FreeValue(ctx, tail_list);
                    }
                }
                if (li_idx + 1 < okids.items.len && !outdentAllNodesWs(ctx, okids.items[li_idx + 1 ..], alloc)) {
                    const after_li = fbCreateElem(ctx, doc, ce_fn, "li");
                    if (jsIsObj(after_li)) {
                        let ai: usize = li_idx + 1;
                        while (ai < okids.items.len) : (ai += 1) {
                            delAppendChild(ctx, after_li, okids.items[ai]);
                        }
                        fbInsertBefore(ctx, outer_list, after_li, outer_next);
                        JS_FreeValue(ctx, after_li);
                    }
                }
                if (lead_all_ws) {
                    const rem_fc = getPropCStr(ctx, list_el, "firstChild");
                    const empty_list = !jsIsObj(rem_fc);
                    JS_FreeValue(ctx, rem_fc);
                    if (empty_list) delRemoveChild(ctx, lp, list_el);
                }
                let rem_okids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &rem_okids);
                collectNodeChildren(ctx, lp, &rem_okids);
                if (outdentAllNodesWs(ctx, rem_okids.items, alloc)) {
                    delRemoveChild(ctx, outer_list, lp);
                }
                JS_FreeValue(ctx, outer_list);
                return;
            }
        }
        JS_FreeValue(ctx, outer_list);
    }

    // If outdenting a nested list inside a bare <div> inside an outer <li> of an <ol>/<ul>,
    // promote the selected <li> items directly into the outer list after that <li>.
    if (!lp_is_list && getPropInt(ctx, lp, "nodeType", 0) == 1) {
        const lpt2 = getNodeTagLower(ctx, lp, alloc);
        const lp_is_div = std.mem.eql(u8, lpt2, "div");
        if (lpt2.len > 0) unsafe { alloc.free(lpt2); }
        if (lp_is_div) {
            const lp_attrs = getPropCStr(ctx, lp, "attributes");
            const lp_attrs_len = getPropInt(ctx, lp_attrs, "length", 0);
            JS_FreeValue(ctx, lp_attrs);
            if (lp_attrs_len == 0) {
                const outer_li = getPropCStr(ctx, lp, "parentNode");
                if (jsIsObj(outer_li) && getPropInt(ctx, outer_li, "nodeType", 0) == 1) {
                    const olt = getNodeTagLower(ctx, outer_li, alloc);
                    const is_outer_li = std.mem.eql(u8, olt, "li");
                    if (olt.len > 0) unsafe { alloc.free(olt); }
                    if (is_outer_li) {
                        const outer_list = getPropCStr(ctx, outer_li, "parentNode");
                        if (jsIsObj(outer_list) && getPropInt(ctx, outer_list, "nodeType", 0) == 1) {
                            const olist_t = getNodeTagLower(ctx, outer_list, alloc);
                            const is_outer_list = indentIsListTag(olist_t);
                            if (olist_t.len > 0) unsafe { alloc.free(olist_t); }
                            if (is_outer_list) {
                                const lp_fc = getPropCStr(ctx, lp, "firstChild");
                                const lp_lc = getPropCStr(ctx, lp, "lastChild");
                                const only_list = jsStrictEq(lp_fc, list_el) && jsStrictEq(lp_lc, list_el);
                                JS_FreeValue(ctx, lp_fc);
                                JS_FreeValue(ctx, lp_lc);
                                if (only_list) {
                                    const outer_next = getPropCStr(ctx, outer_li, "nextSibling");
                                    let k: usize = lo;
                                    while (k <= hi) : (k += 1) {
                                        if (list_color.len > 0 && outdentIsLiElem(ctx, kids.items[k], alloc)) {
                                            outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, kids.items[k], list_color, style_with_css, alloc);
                                        }
                                        fbInsertBefore(ctx, outer_list, kids.items[k], outer_next);
                                    }
                                    JS_FreeValue(ctx, outer_next);
                                    if (hi + 1 < kids.items.len && !trail_all_ws) {
                                        const l_next_in = getPropCStr(ctx, list_el, "nextSibling");
                                        const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                                        if (jsIsObj(tail_list)) {
                                            let t: usize = hi + 1;
                                            while (t < kids.items.len) : (t += 1) {
                                                delAppendChild(ctx, tail_list, kids.items[t]);
                                            }
                                            fbInsertBefore(ctx, lp, tail_list, l_next_in);
                                            JS_FreeValue(ctx, tail_list);
                                        }
                                        JS_FreeValue(ctx, l_next_in);
                                    }
                                    const rem_fc = getPropCStr(ctx, list_el, "firstChild");
                                    const empty_list = !jsIsObj(rem_fc);
                                    JS_FreeValue(ctx, rem_fc);
                                    if (empty_list) delRemoveChild(ctx, lp, list_el);
                                    const lp_rem_fc = getPropCStr(ctx, lp, "firstChild");
                                    const empty_lp = !jsIsObj(lp_rem_fc);
                                    JS_FreeValue(ctx, lp_rem_fc);
                                    if (empty_lp) delRemoveChild(ctx, outer_li, lp);
                                    JS_FreeValue(ctx, outer_list);
                                    JS_FreeValue(ctx, outer_li);
                                    return;
                                }
                            }
                        }
                        JS_FreeValue(ctx, outer_list);
                    }
                }
                JS_FreeValue(ctx, outer_li);
            }
        }
    }

    // Check if we should wrap outdented items of a top-level list that has non-list attributes (e.g. <ol id=abc><li>[bar]</ol>).
    // Skip list-specific attributes like start/reversed/type (e.g. <ol start=5><li>[bar]</ol> -> <div>[bar]</div>).
    let wrap_div = jsNull();
    if (!lp_is_list && lead_all_ws && trail_all_ws && outdentListHasNonListAttrs(ctx, list_el, alloc)) {
        wrap_div = fbCreateElem(ctx, doc, ce_fn, "div");
        if (jsIsObj(wrap_div)) {
            outdentCopyNonListAttrs(ctx, list_el, wrap_div, alloc);
            fbInsertBefore(ctx, lp, wrap_div, list_el);
        }
    }
    defer JS_FreeValue(ctx, wrap_div);
    const out_parent = if (jsIsObj(wrap_div)) wrap_div else lp;

    const l_next = getPropCStr(ctx, list_el, "nextSibling");
    defer JS_FreeValue(ctx, l_next);

    let last_moved_list = jsNull();
    defer JS_FreeValue(ctx, last_moved_list);

    if (lo == 0) {
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            const item = kids.items[k];
            const item_is_li = outdentIsLiElem(ctx, item, alloc);
            const item_is_list = outdentIsListElem(ctx, item, alloc);
            if (lp_is_list && list_color.len > 0 && item_is_li) {
                outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, item, list_color, style_with_css, alloc);
            }
            if (jsIsObj(wrap_div)) {
                delAppendChild(ctx, wrap_div, item);
            } else {
                fbInsertBefore(ctx, out_parent, item, list_el);
            }
            if (!lp_is_list && item_is_li) {
                outdentFixDisallowedLi(ctx, doc, ce_fn, item, default_sep);
            }
            JS_FreeValue(ctx, last_moved_list);
            last_moved_list = if (item_is_list) JS_DupValue(ctx, item) else jsNull();
        }
        if (hi + 1 < kids.items.len && trail_all_ws) {
            let t: usize = hi + 1;
            while (t < kids.items.len) : (t += 1) {
                fbInsertBefore(ctx, lp, kids.items[t], l_next);
            }
        } else if (hi + 1 < kids.items.len && !trail_all_ws && jsIsObj(last_moved_list)) {
            const list_tag = getNodeTagLower(ctx, list_el, alloc);
            const last_tag = getNodeTagLower(ctx, last_moved_list, alloc);
            const same_tag = list_tag.len > 0 && std.mem.eql(u8, list_tag, last_tag);
            if (list_tag.len > 0) unsafe { alloc.free(list_tag); }
            if (last_tag.len > 0) unsafe { alloc.free(last_tag); }
            if (same_tag) {
                let t: usize = hi + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, last_moved_list, kids.items[t]);
                }
            }
        }
    } else {
        if (lead_all_ws) {
            let b: usize = 0;
            while (b < lo) : (b += 1) {
                fbInsertBefore(ctx, lp, kids.items[b], list_el);
            }
        }
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            const item = kids.items[k];
            const item_is_li = outdentIsLiElem(ctx, item, alloc);
            const item_is_list = outdentIsListElem(ctx, item, alloc);
            if (lp_is_list && list_color.len > 0 && item_is_li) {
                outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, item, list_color, style_with_css, alloc);
            }
            if (jsIsObj(wrap_div)) {
                delAppendChild(ctx, wrap_div, item);
            } else {
                fbInsertBefore(ctx, out_parent, item, l_next);
            }
            if (!lp_is_list && item_is_li) {
                outdentFixDisallowedLi(ctx, doc, ce_fn, item, default_sep);
            }
            JS_FreeValue(ctx, last_moved_list);
            last_moved_list = if (item_is_list) JS_DupValue(ctx, item) else jsNull();
        }
        if (hi + 1 < kids.items.len) {
            if (trail_all_ws) {
                let t: usize = hi + 1;
                while (t < kids.items.len) : (t += 1) {
                    fbInsertBefore(ctx, lp, kids.items[t], l_next);
                }
            } else if (jsIsObj(last_moved_list)) {
                const list_tag = getNodeTagLower(ctx, list_el, alloc);
                const last_tag = getNodeTagLower(ctx, last_moved_list, alloc);
                const same_tag = list_tag.len > 0 && std.mem.eql(u8, list_tag, last_tag);
                if (list_tag.len > 0) unsafe { alloc.free(list_tag); }
                if (last_tag.len > 0) unsafe { alloc.free(last_tag); }
                if (same_tag) {
                    let t: usize = hi + 1;
                    while (t < kids.items.len) : (t += 1) {
                        delAppendChild(ctx, last_moved_list, kids.items[t]);
                    }
                } else {
                    const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                    if (jsIsObj(tail_list)) {
                        let t: usize = hi + 1;
                        while (t < kids.items.len) : (t += 1) {
                            delAppendChild(ctx, tail_list, kids.items[t]);
                        }
                        fbInsertBefore(ctx, lp, tail_list, l_next);
                        JS_FreeValue(ctx, tail_list);
                    }
                }
            } else {
                const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                if (jsIsObj(tail_list)) {
                    let t: usize = hi + 1;
                    while (t < kids.items.len) : (t += 1) {
                        delAppendChild(ctx, tail_list, kids.items[t]);
                    }
                    fbInsertBefore(ctx, lp, tail_list, l_next);
                    JS_FreeValue(ctx, tail_list);
                }
            }
        }
    }
    const rem_fc = getPropCStr(ctx, list_el, "firstChild");
    const empty_list = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_list) delRemoveChild(ctx, lp, list_el);
}


fn outdentFindBlockTarget(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(node)) return jsNull();
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p) || jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const is_blk = isBlockNodeForEditing(ctx, cur);
        const p_is_indent = outdentIsIndentationElem(ctx, p, alloc);
        if (is_blk || p_is_indent) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}


pub fn performOutdent(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep: []const u8, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    // Case 1: selection directly on <ol>/<ul> element (e.g. <ol data-start=1 data-end=2>)
    // or directly on a nested <ol>/<ul> inside an <li> (e.g. <ol><li>foo{<ol><li>bar</ol>}<li>baz</ol>)
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const is_list = std.mem.eql(u8, stag, "ol") || std.mem.eql(u8, stag, "ul");
        const is_li = std.mem.eql(u8, stag, "li");
        if (stag.len > 0) unsafe { alloc.free(stag); }
        if (is_list) {
            const lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi: usize = @intCast(eo - 1);
            outdentListItemsRange(ctx, doc, ce_fn, sc, lo, hi, default_sep, host, style_with_css, alloc);
            return true;
        }
        if (is_li) {
            let sk = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &sk);
            collectNodeChildren(ctx, sc, &sk);
            const lo_s: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi_s: usize = @intCast(eo - 1);
            if (lo_s <= hi_s && hi_s < sk.items.len) {
                let single_list = jsNull();
                let other_non_ws = false;
                let si: usize = lo_s;
                while (si <= hi_s) : (si += 1) {
                    if (indentIsWhitespaceText(ctx, sk.items[si], alloc)) continue;
                    if (outdentIsListElem(ctx, sk.items[si], alloc) && !jsIsObj(single_list)) {
                        single_list = JS_DupValue(ctx, sk.items[si]);
                    } else {
                        other_non_ws = true;
                        break;
                    }
                }
                defer JS_FreeValue(ctx, single_list);
                if (!other_non_ws && jsIsObj(single_list)) {
                    let sub_kids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &sub_kids);
                    collectNodeChildren(ctx, single_list, &sub_kids);
                    if (sub_kids.items.len > 0) {
                        outdentListItemsRange(ctx, doc, ce_fn, single_list, 0, sub_kids.items.len - 1, default_sep, host, style_with_css, alloc);
                        return true;
                    }
                }
            }
        }
    }

    // Case 2: selection inside <li> of <ol>/<ul>
    let li_cur = if (getPropInt(ctx, sc, "nodeType", 0) == 1) JS_DupValue(ctx, sc) else getPropCStr(ctx, sc, "parentNode");
    let found_li = jsNull();
    while (jsIsObj(li_cur) && !jsStrictEq(li_cur, host)) {
        const lt = getNodeTagLower(ctx, li_cur, alloc);
        const is_li = std.mem.eql(u8, lt, "li");
        if (lt.len > 0) unsafe { alloc.free(lt); }
        if (is_li) {
            found_li = JS_DupValue(ctx, li_cur);
            break;
        }
        const next = getPropCStr(ctx, li_cur, "parentNode");
        JS_FreeValue(ctx, li_cur);
        li_cur = next;
    }
    JS_FreeValue(ctx, li_cur);
    defer JS_FreeValue(ctx, found_li);
    if (jsIsObj(found_li)) {
        const lp = getPropCStr(ctx, found_li, "parentNode");
        defer JS_FreeValue(ctx, lp);
        if (jsIsObj(lp) && !jsStrictEq(lp, host)) {
            const lpt = getNodeTagLower(ctx, lp, alloc);
            const p_is_list = std.mem.eql(u8, lpt, "ol") || std.mem.eql(u8, lpt, "ul");
            if (lpt.len > 0) unsafe { alloc.free(lpt); }
            if (p_is_list) {
                let lkids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &lkids);
                collectNodeChildren(ctx, lp, &lkids);
                const si_l = findDirectChildIndexForJustify(ctx, lp, lkids.items, found_li);
                let ei_l = findDirectChildIndexForJustify(ctx, lp, lkids.items, ec);

                // Cross-level range: start inside inner <ol><li>... and end inside outer <ol><li>...
                // (e.g. <ol><li>foo<ol><li>b[ar</ol><li>b]az</ol> or <ol><li>foo</li><ol><li>b[ar</ol><li>b]az</ol>)
                if (si_l >= 0 && ei_l < 0) {
                    const lpp = getPropCStr(ctx, lp, "parentNode");
                    defer JS_FreeValue(ctx, lpp);
                    let outer_list = jsNull();
                    if (jsIsObj(lpp) && outdentIsListElem(ctx, lpp, alloc)) {
                        outer_list = JS_DupValue(ctx, lpp);
                    } else if (jsIsObj(lpp) && outdentIsLiElem(ctx, lpp, alloc)) {
                        const lppp = getPropCStr(ctx, lpp, "parentNode");
                        if (jsIsObj(lppp) && outdentIsListElem(ctx, lppp, alloc)) {
                            outer_list = JS_DupValue(ctx, lppp);
                        }
                        JS_FreeValue(ctx, lppp);
                    }
                    defer JS_FreeValue(ctx, outer_list);
                    if (jsIsObj(outer_list) && !jsStrictEq(outer_list, host)) {
                        let okids_x = ManagedVec<JSValue>.init(alloc);
                        defer freeJSValueList(ctx, &okids_x);
                        collectNodeChildren(ctx, outer_list, &okids_x);
                        const outer_ei = findDirectChildIndexForJustify(ctx, outer_list, okids_x.items, ec);
                        if (outer_ei >= 0) {
                            const ec_anchor = JS_DupValue(ctx, okids_x.items[@as(usize, @intCast(outer_ei))]);
                            defer JS_FreeValue(ctx, ec_anchor);
                            const lo_in: usize = @intCast(si_l);
                            const hi_in: usize = lkids.items.len - 1;
                            outdentListItemsRange(ctx, doc, ce_fn, lp, lo_in, hi_in, default_sep, host, style_with_css, alloc);
                            let okids_after = ManagedVec<JSValue>.init(alloc);
                            defer freeJSValueList(ctx, &okids_after);
                            collectNodeChildren(ctx, outer_list, &okids_after);
                            const ec_idx_after = findDirectChildIndexForJustify(ctx, outer_list, okids_after.items, ec_anchor);
                            if (ec_idx_after >= 0) {
                                const ei_a: usize = @intCast(ec_idx_after);
                                outdentListItemsRange(ctx, doc, ce_fn, outer_list, ei_a, ei_a, default_sep, host, style_with_css, alloc);
                            }
                            return true;
                        }
                    }
                }

                if (ei_l < 0) ei_l = si_l;
                if (si_l >= 0) {
                    const lo_l: usize = @intCast(if (ei_l < si_l) ei_l else si_l);
                    const hi_l: usize = @intCast(if (ei_l > si_l) ei_l else si_l);

                    // If a single <li> contains a nested <ol>/<ul> child, split the <li> around it
                    // so only the selected portion is outdented and the nested list stays in the outer <ol>/<ul>.
                    if (lo_l == hi_l) {
                        let fkids = ManagedVec<JSValue>.init(alloc);
                        defer freeJSValueList(ctx, &fkids);
                        collectNodeChildren(ctx, found_li, &fkids);
                        let nl_idx_opt: usize? = null;
                        let fi_n: usize = 0;
                        while (fi_n < fkids.items.len) : (fi_n += 1) {
                            if (outdentIsListElem(ctx, fkids.items[fi_n], alloc)) {
                                nl_idx_opt = fi_n;
                                break;
                            }
                        }
                        if (nl_idx := nl_idx_opt) {
                            const nl = fkids.items[nl_idx];
                            let sc_before = false;
                            let sc_after = false;
                            let sc_in_nl = outdentNodeEqualsOrContains(ctx, nl, sc);
                            let ec_before = false;
                            let ec_after = false;
                            let ec_in_nl = outdentNodeEqualsOrContains(ctx, nl, ec);
                            let ci: usize = 0;
                            while (ci < fkids.items.len) : (ci += 1) {
                                if (ci < nl_idx) {
                                    if (outdentNodeEqualsOrContains(ctx, fkids.items[ci], sc)) sc_before = true;
                                    if (outdentNodeEqualsOrContains(ctx, fkids.items[ci], ec)) ec_before = true;
                                } else if (ci > nl_idx) {
                                    if (outdentNodeEqualsOrContains(ctx, fkids.items[ci], sc)) sc_after = true;
                                    if (outdentNodeEqualsOrContains(ctx, fkids.items[ci], ec)) ec_after = true;
                                }
                            }
                            if ((sc_before && ec_before) || (sc_after && ec_after) || (sc_before && ec_in_nl)) {
                                const has_before = nl_idx > 0 && !outdentAllNodesWs(ctx, fkids.items[0..nl_idx], alloc);
                                const has_after = nl_idx + 1 < fkids.items.len && !outdentAllNodesWs(ctx, fkids.items[nl_idx + 1 ..], alloc);
                                let before_li = jsNull();
                                let after_li = jsNull();
                                defer JS_FreeValue(ctx, before_li);
                                defer JS_FreeValue(ctx, after_li);
                                if (has_before) {
                                    before_li = fbCreateElem(ctx, doc, ce_fn, "li");
                                    if (jsIsObj(before_li)) {
                                        let bi: usize = 0;
                                        while (bi < nl_idx) : (bi += 1) {
                                            delAppendChild(ctx, before_li, fkids.items[bi]);
                                        }
                                        fbInsertBefore(ctx, lp, before_li, found_li);
                                    }
                                }
                                fbInsertBefore(ctx, lp, nl, found_li);
                                if (has_after) {
                                    after_li = fbCreateElem(ctx, doc, ce_fn, "li");
                                    if (jsIsObj(after_li)) {
                                        let ai: usize = nl_idx + 1;
                                        while (ai < fkids.items.len) : (ai += 1) {
                                            delAppendChild(ctx, after_li, fkids.items[ai]);
                                        }
                                        fbInsertBefore(ctx, lp, after_li, found_li);
                                    }
                                }
                                delRemoveChild(ctx, lp, found_li);

                                if (sc_before && ec_in_nl) {
                                    // Unwrap nested list into outer list
                                    let nl_kids = ManagedVec<JSValue>.init(alloc);
                                    defer freeJSValueList(ctx, &nl_kids);
                                    collectNodeChildren(ctx, nl, &nl_kids);
                                    let ni: usize = 0;
                                    while (ni < nl_kids.items.len) : (ni += 1) {
                                        fbInsertBefore(ctx, lp, nl_kids.items[ni], nl);
                                    }
                                    delRemoveChild(ctx, lp, nl);
                                }

                                const target_li = if (sc_after && ec_after) after_li else before_li;
                                if (jsIsObj(target_li)) {
                                    let lkids2 = ManagedVec<JSValue>.init(alloc);
                                    defer freeJSValueList(ctx, &lkids2);
                                    collectNodeChildren(ctx, lp, &lkids2);
                                    const t_idx = findDirectChildIndexForJustify(ctx, lp, lkids2.items, target_li);
                                    if (t_idx >= 0) {
                                        const ut: usize = @intCast(t_idx);
                                        outdentListItemsRange(ctx, doc, ce_fn, lp, ut, ut, default_sep, host, style_with_css, alloc);
                                        return true;
                                    }
                                }
                            }
                        }
                    }

                    outdentListItemsRange(ctx, doc, ce_fn, lp, lo_l, hi_l, default_sep, host, style_with_css, alloc);
                    return true;
                }
            }
        }
    }

    // Case 3: outdent block targets inside blockquote / indentation elements
    let targets = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &targets);

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    if (texts.items.len > 0) {
        let ti: usize = 0;
        while (ti < texts.items.len) : (ti += 1) {
            if (!isNodeEditable(ctx, texts.items[ti])) continue;
            const bt = outdentFindBlockTarget(ctx, texts.items[ti], host, alloc);
            if (jsIsObj(bt)) {
                let dup = false;
                let di: usize = 0;
                while (di < targets.items.len) : (di += 1) {
                    if (jsStrictEq(targets.items[di], bt)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    targets.push(bt) catch JS_FreeValue(ctx, bt);
                } else {
                    JS_FreeValue(ctx, bt);
                }
            }
        }
    } else {
        const bt = outdentFindBlockTarget(ctx, sc, host, alloc);
        if (jsIsObj(bt)) targets.push(bt) catch JS_FreeValue(ctx, bt);
    }

    let ui: usize = 0;
    while (ui < targets.items.len) : (ui += 1) {
        const tgt = targets.items[ui];
        // If tgt is an inline wrapper (e.g. <span>foo<br>[bar]</span>) directly inside an
        // indentation element, lift unselected leading siblings before <br> out into the parent.
        if (texts.items.len > 0 && getPropInt(ctx, tgt, "nodeType", 0) == 1 && !isBlockNodeForEditing(ctx, tgt)) {
            const tp = getPropCStr(ctx, tgt, "parentNode");
            if (jsIsObj(tp) && !jsStrictEq(tp, host) && outdentIsIndentationElem(ctx, tp, alloc)) {
                const first_t = texts.items[0];
                const fp = getPropCStr(ctx, first_t, "parentNode");
                if (jsStrictEq(fp, tgt)) {
                    let tkids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &tkids);
                    collectNodeChildren(ctx, tgt, &tkids);
                    let fi_opt: usize? = null;
                    let fi: usize = 0;
                    while (fi < tkids.items.len) : (fi += 1) {
                        if (jsStrictEq(tkids.items[fi], first_t)) {
                            fi_opt = fi;
                            break;
                        }
                    }
                    if (f_idx := fi_opt) {
                        if (f_idx > 0 && delIsBrNode(ctx, tkids.items[f_idx - 1], alloc)) {
                            let li: usize = 0;
                            while (li < f_idx - 1) : (li += 1) {
                                fbInsertBefore(ctx, tp, tkids.items[li], tgt);
                            }
                            delRemoveChild(ctx, tgt, tkids.items[f_idx - 1]);
                        }
                    }
                }
                JS_FreeValue(ctx, fp);
            }
            JS_FreeValue(ctx, tp);
        }
        outdentSingleBlockNode(ctx, doc, ce_fn, tgt, host, alloc);
    }
    return true;
}


pub fn indentIsListTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
}


fn indentIsCellTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}


fn indentIsBoundaryContainer(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return true;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_cell = indentIsCellTag(tag);
    if (tag.len > 0) unsafe { alloc.free(tag); }
    return is_cell;
}


pub fn indentIsWhitespaceText(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 3) return false;
    const dv = getPropCStr(ctx, node, "data");
    defer JS_FreeValue(ctx, dv);
    if (ds := valueToSlice(ctx, dv, alloc)) {
        defer unsafe { alloc.free(ds); }
        let i: usize = 0;
        while (i < ds.len) : (i += 1) {
            const c = ds[i];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return false;
        }
        return true;
    }
    return false;
}


fn indentIsSimpleBlockquote(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_bq = std.mem.eql(u8, tag, "blockquote");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!is_bq) return false;
    return outdentIsSimpleIndentationElem(ctx, node, alloc);
}


fn indentCreateBlockquote(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, style_with_css: bool): JSValue {
    const bq = fbCreateElem(ctx, doc, ce_fn, "blockquote");
    if (jsIsObj(bq) && style_with_css) {
        callSetAttribute(ctx, bq, "style", "margin: 0 0 0 40px; border: none; padding: 0px;");
    }
    return bq;
}


fn indentNeedBrBetween(ctx: *JSContext, a: JSValue, b: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (isBlockNodeForEditing(ctx, a) || isBlockNodeForEditing(ctx, b)) return false;
    if (delIsBrNode(ctx, a, alloc) || delIsBrNode(ctx, b, alloc)) return false;
    if (indentIsWhitespaceText(ctx, a, alloc) || indentIsWhitespaceText(ctx, b, alloc)) return false;
    return true;
}


pub fn indentFindCommonAncestor(ctx: *JSContext, a: JSValue, b: JSValue, host: JSValue): JSValue {
    if (!jsIsObj(a) || !jsIsObj(b)) return JS_DupValue(ctx, host);
    if (jsStrictEq(a, b)) {
        if (getPropInt(ctx, a, "nodeType", 0) == 1) return JS_DupValue(ctx, a);
        const p = getPropCStr(ctx, a, "parentNode");
        if (jsIsObj(p)) return p;
        JS_FreeValue(ctx, p);
        return JS_DupValue(ctx, host);
    }
    let anc_a = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &anc_a);
    let cur = JS_DupValue(ctx, a);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 128) : (g += 1) {
        anc_a.push(cur) catch {
            JS_FreeValue(ctx, cur);
            break;
        };
        if (jsStrictEq(cur, host)) break;
        cur = getPropCStr(ctx, cur, "parentNode");
    }
    let cur_b = JS_DupValue(ctx, b);
    let gb: usize = 0;
    while (jsIsObj(cur_b) && gb < 128) : (gb += 1) {
        let i: usize = 0;
        while (i < anc_a.items.len) : (i += 1) {
            if (jsStrictEq(anc_a.items[i], cur_b)) {
                return cur_b;
            }
        }
        if (jsStrictEq(cur_b, host)) break;
        const next_b = getPropCStr(ctx, cur_b, "parentNode");
        JS_FreeValue(ctx, cur_b);
        cur_b = next_b;
    }
    JS_FreeValue(ctx, cur_b);
    return JS_DupValue(ctx, host);
}


fn indentNodeIsAfterSublistInLi(ctx: *JSContext, li: JSValue, node: JSValue, alloc: std.mem.Allocator): bool {
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, li, &kids);
    const idx = findDirectChildIndexForJustify(ctx, li, kids.items, node);
    if (idx <= 0) return false;
    let i: usize = 0;
    const uidx: usize = @intCast(idx);
    while (i < uidx) : (i += 1) {
        if (getPropInt(ctx, kids.items[i], "nodeType", 0) == 1) {
            const t = getNodeTagLower(ctx, kids.items[i], alloc);
            const is_l = indentIsListTag(t);
            if (t.len > 0) unsafe { alloc.free(t); }
            if (is_l) return true;
        }
    }
    return false;
}


fn indentNormalizeSublistsOfList(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    sc: JSValue,
    ec: JSValue,
    alloc: std.mem.Allocator,
) {
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (!is_li) continue;

        if (indentNodeIsAfterSublistInLi(ctx, ch, sc, alloc) && indentNodeIsAfterSublistInLi(ctx, ch, ec, alloc)) {
            continue;
        }

        let lkids = ManagedVec<JSValue>.init(std.heap.c_allocator);
        defer freeJSValueList(ctx, &lkids);
        collectNodeChildren(ctx, ch, &lkids);

        let first_sub_opt: usize? = null;
        let k: usize = 0;
        while (k < lkids.items.len) : (k += 1) {
            if (getPropInt(ctx, lkids.items[k], "nodeType", 0) == 1) {
                const kt = getNodeTagLower(ctx, lkids.items[k], alloc);
                const is_l = indentIsListTag(kt);
                if (kt.len > 0) unsafe { alloc.free(kt); }
                if (is_l) {
                    first_sub_opt = k;
                    break;
                }
            }
        }
        let first_sub: usize = 0;
        if (v := first_sub_opt) {
            first_sub = v;
        } else continue;

        const next_sib = getPropCStr(ctx, ch, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);

        let m: usize = first_sub;
        while (m < lkids.items.len) {
            let m_is_list = false;
            if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                const mt = getNodeTagLower(ctx, lkids.items[m], alloc);
                m_is_list = indentIsListTag(mt);
                if (mt.len > 0) unsafe { alloc.free(mt); }
            }
            if (m_is_list) {
                fbInsertBefore(ctx, list_el, lkids.items[m], next_sib);
                m += 1;
            } else {
                const new_li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(new_li)) {
                    fbInsertBefore(ctx, list_el, new_li, next_sib);
                    while (m < lkids.items.len) {
                        let cur_is_list = false;
                        if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                            const ct = getNodeTagLower(ctx, lkids.items[m], alloc);
                            cur_is_list = indentIsListTag(ct);
                            if (ct.len > 0) unsafe { alloc.free(ct); }
                        }
                        if (cur_is_list) break;
                        delAppendChild(ctx, new_li, lkids.items[m]);
                        m += 1;
                    }
                    JS_FreeValue(ctx, new_li);
                } else {
                    m += 1;
                }
            }
        }
        if (first_sub == 0) {
            delRemoveChild(ctx, list_el, ch);
        }
    }
}


fn indentWrapListItemsRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    lo: usize,
    hi: usize,
    range: JSValue,
    sc: JSValue,
    ec: JSValue,
    so: i32,
    eo: i32,
    alloc: std.mem.Allocator,
) {
    const ltag = getNodeTagLower(ctx, list_el, alloc);
    defer if (ltag.len > 0) unsafe { alloc.free(ltag); }
    if (!indentIsListTag(ltag)) return;

    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (lo > hi || hi >= kids.items.len) return;

    // Look for adjacent sibling list of the same tag (skipping whitespace text nodes)
    let prev_list_idx_opt: usize? = null;
    if (lo > 0) {
        let p: usize = lo;
        while (p > 0) {
            p -= 1;
            if (indentIsWhitespaceText(ctx, kids.items[p], alloc)) continue;
            if (getPropInt(ctx, kids.items[p], "nodeType", 0) == 1) {
                const pt = getNodeTagLower(ctx, kids.items[p], alloc);
                const same = std.mem.eql(u8, pt, ltag);
                if (pt.len > 0) unsafe { alloc.free(pt); }
                if (same) prev_list_idx_opt = p;
            }
            break;
        }
    }

    let next_list_idx_opt: usize? = null;
    if (hi + 1 < kids.items.len) {
        let n: usize = hi + 1;
        while (n < kids.items.len) : (n += 1) {
            if (indentIsWhitespaceText(ctx, kids.items[n], alloc)) continue;
            if (getPropInt(ctx, kids.items[n], "nodeType", 0) == 1) {
                const nt = getNodeTagLower(ctx, kids.items[n], alloc);
                const same = std.mem.eql(u8, nt, ltag);
                if (nt.len > 0) unsafe { alloc.free(nt); }
                if (same) next_list_idx_opt = n;
            }
            break;
        }
    }

    let target_list = jsNull();
    let inserted_start_off: i32 = 0;

    if (p_idx := prev_list_idx_opt) {
        const prev_list = kids.items[p_idx];
        target_list = JS_DupValue(ctx, prev_list);
        inserted_start_off = delGetChildCount(ctx, prev_list);
        let k: usize = p_idx + 1;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, prev_list, kids.items[k]);
        }
        if (n_idx := next_list_idx_opt) {
            let w: usize = hi + 1;
            while (w < n_idx) : (w += 1) {
                delAppendChild(ctx, prev_list, kids.items[w]);
            }
            fbMoveAllChildren(ctx, kids.items[n_idx], prev_list);
            delRemoveChild(ctx, list_el, kids.items[n_idx]);
        }
    } else if (n_idx := next_list_idx_opt) {
        const next_list = kids.items[n_idx];
        target_list = JS_DupValue(ctx, next_list);
        const first_ch = getPropCStr(ctx, next_list, "firstChild");
        defer JS_FreeValue(ctx, first_ch);
        let k: usize = lo;
        while (k < n_idx) : (k += 1) {
            fbInsertBefore(ctx, next_list, kids.items[k], first_ch);
        }
    } else {
        const new_list = fbCreateElem(ctx, doc, ce_fn, ltag);
        if (!jsIsObj(new_list)) return;
        target_list = new_list;
        fbInsertBefore(ctx, list_el, new_list, kids.items[lo]);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
    }
    defer JS_FreeValue(ctx, target_list);

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, list_el) && eo > so && jsIsObj(target_list)) {
        const cnt: i32 = @intCast(hi - lo + 1);
        setRangeEndpoints(ctx, range, target_list, inserted_start_off, target_list, inserted_start_off + cnt);
    }
}


fn indentWrapChildrenInBlockquote(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    container: JSValue,
    lo_in: usize,
    hi_in: usize,
    style_with_css: bool,
    range: JSValue,
    sc: JSValue,
    ec: JSValue,
    so: i32,
    eo: i32,
    alloc: std.mem.Allocator,
) {
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0 || lo_in > hi_in || hi_in >= kids.items.len) return;

    let lo = lo_in;
    let hi = hi_in;

    // Remove collapsed boundary <br> around an inline run
    const run_is_inline = !isBlockNodeForEditing(ctx, kids.items[lo]);
    let removed_trailing_br = false;
    let removed_leading_br = false;
    if (run_is_inline) {
        if (hi + 1 < kids.items.len && delIsBrNode(ctx, kids.items[hi + 1], alloc)) {
            delRemoveChild(ctx, container, kids.items[hi + 1]);
            removed_trailing_br = true;
        }
        if (lo > 0 && delIsBrNode(ctx, kids.items[lo - 1], alloc)) {
            if (lo >= 2 && !delIsBrNode(ctx, kids.items[lo - 2], alloc) && !isBlockNodeForEditing(ctx, kids.items[lo - 2])) {
                delRemoveChild(ctx, container, kids.items[lo - 1]);
                removed_leading_br = true;
            }
        }
    }

    // Re-collect if we removed a boundary <br>
    if (removed_trailing_br || removed_leading_br) {
        const first_n = JS_DupValue(ctx, kids.items[lo]);
        const last_n = JS_DupValue(ctx, kids.items[hi]);
        defer JS_FreeValue(ctx, first_n);
        defer JS_FreeValue(ctx, last_n);
        freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, container, &kids);
        const new_lo = findDirectChildIndexForJustify(ctx, container, kids.items, first_n);
        const new_hi = findDirectChildIndexForJustify(ctx, container, kids.items, last_n);
        if (new_lo < 0 || new_hi < new_lo) return;
        lo = @intCast(new_lo);
        hi = @intCast(new_hi);
    }

    // Don't merge into neighbor if we are indenting a blockquote itself
    let target_has_bq = false;
    let chk: usize = lo;
    while (chk <= hi) : (chk += 1) {
        if (getPropInt(ctx, kids.items[chk], "nodeType", 0) == 1) {
            const ct = getNodeTagLower(ctx, kids.items[chk], alloc);
            const is_bq = std.mem.eql(u8, ct, "blockquote");
            if (ct.len > 0) unsafe { alloc.free(ct); }
            if (is_bq) {
                target_has_bq = true;
                break;
            }
        }
    }

    let prev_bq_idx_opt: usize? = null;
    let next_bq_idx_opt: usize? = null;
    if (!target_has_bq) {
        if (lo > 0) {
            let p: usize = lo;
            while (p > 0) {
                p -= 1;
                if (indentIsWhitespaceText(ctx, kids.items[p], alloc)) continue;
                if (indentIsSimpleBlockquote(ctx, kids.items[p], alloc)) prev_bq_idx_opt = p;
                break;
            }
        }
        if (hi + 1 < kids.items.len) {
            let n: usize = hi + 1;
            while (n < kids.items.len) : (n += 1) {
                if (indentIsWhitespaceText(ctx, kids.items[n], alloc)) continue;
                if (indentIsSimpleBlockquote(ctx, kids.items[n], alloc)) next_bq_idx_opt = n;
                break;
            }
        }
    }

    let bq = jsNull();
    let base_off: i32 = 0;

    if (p_idx := prev_bq_idx_opt) {
        const prev_bq = kids.items[p_idx];
        bq = JS_DupValue(ctx, prev_bq);
        const prev_last = getPropCStr(ctx, prev_bq, "lastChild");
        if (indentNeedBrBetween(ctx, prev_last, kids.items[lo], alloc)) {
            const br = fbCreateElem(ctx, doc, ce_fn, "br");
            if (jsIsObj(br)) {
                delAppendChild(ctx, prev_bq, br);
                JS_FreeValue(ctx, br);
            }
        }
        JS_FreeValue(ctx, prev_last);
        base_off = delGetChildCount(ctx, prev_bq);
        let k: usize = p_idx + 1;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, prev_bq, kids.items[k]);
        }
        if (n_idx := next_bq_idx_opt) {
            const next_bq = kids.items[n_idx];
            const next_first = getPropCStr(ctx, next_bq, "firstChild");
            if (indentNeedBrBetween(ctx, kids.items[hi], next_first, alloc)) {
                const br2 = fbCreateElem(ctx, doc, ce_fn, "br");
                if (jsIsObj(br2)) {
                    delAppendChild(ctx, prev_bq, br2);
                    JS_FreeValue(ctx, br2);
                }
            }
            JS_FreeValue(ctx, next_first);
            let w: usize = hi + 1;
            while (w < n_idx) : (w += 1) {
                delAppendChild(ctx, prev_bq, kids.items[w]);
            }
            fbMoveAllChildren(ctx, next_bq, prev_bq);
            delRemoveChild(ctx, container, next_bq);
        }
    } else if (n_idx := next_bq_idx_opt) {
        const next_bq = kids.items[n_idx];
        bq = JS_DupValue(ctx, next_bq);
        const first_ch = getPropCStr(ctx, next_bq, "firstChild");
        defer JS_FreeValue(ctx, first_ch);
        let k: usize = lo;
        while (k < n_idx) : (k += 1) {
            fbInsertBefore(ctx, next_bq, kids.items[k], first_ch);
        }
        if (indentNeedBrBetween(ctx, kids.items[hi], first_ch, alloc)) {
            const br = fbCreateElem(ctx, doc, ce_fn, "br");
            if (jsIsObj(br)) {
                fbInsertBefore(ctx, next_bq, br, first_ch);
                JS_FreeValue(ctx, br);
            }
        }
    } else {
        const new_bq = indentCreateBlockquote(ctx, doc, ce_fn, style_with_css);
        if (!jsIsObj(new_bq)) return;
        bq = new_bq;
        fbInsertBefore(ctx, container, new_bq, kids.items[lo]);
        let track_sc = false;
        let track_ec = false;
        const sc_cand = jsIsObj(sc) && !jsStrictEq(sc, container);
        const ec_cand = jsIsObj(ec) && !jsStrictEq(ec, container);
        if (sc_cand || ec_cand) {
            let ck: usize = lo;
            while (ck <= hi) : (ck += 1) {
                if (sc_cand && !track_sc && outdentNodeEqualsOrContains(ctx, kids.items[ck], sc)) {
                    track_sc = true;
                }
                if (ec_cand && !track_ec && outdentNodeEqualsOrContains(ctx, kids.items[ck], ec)) {
                    track_ec = true;
                }
                if ((!sc_cand || track_sc) && (!ec_cand || track_ec)) break;
            }
        }
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_bq, kids.items[k]);
        }
        if (track_sc || track_ec) {
            const cur_sc = getPropCStr(ctx, range, "startContainer");
            const cur_ec = getPropCStr(ctx, range, "endContainer");
            const cur_so = getPropInt(ctx, range, "startOffset", 0);
            const cur_eo = getPropInt(ctx, range, "endOffset", 0);
            const sc_changed = track_sc && (!jsStrictEq(cur_sc, sc) || cur_so != so);
            const ec_changed = track_ec && (!jsStrictEq(cur_ec, ec) || cur_eo != eo);
            if (sc_changed || ec_changed) {
                const use_sc = if (track_sc) sc else cur_sc;
                const use_so = if (track_sc) so else cur_so;
                const use_ec = if (track_ec) ec else cur_ec;
                const use_eo = if (track_ec) eo else cur_eo;
                setRangeEndpoints(ctx, range, use_sc, use_so, use_ec, use_eo);
            }
            JS_FreeValue(ctx, cur_sc);
            JS_FreeValue(ctx, cur_ec);
        }
    }
    defer JS_FreeValue(ctx, bq);

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && jsIsObj(bq)) {
        if (eo > so) {
            const cnt: i32 = @intCast(hi - lo + 1);
            setRangeEndpoints(ctx, range, bq, base_off, bq, base_off + cnt);
        } else {
            const rel: i32 = so - @as(i32, @intCast(lo));
            const clamped: i32 = if (rel < 0) 0 else rel;
            setRangeEndpoints(ctx, range, bq, base_off + clamped, bq, base_off + clamped);
        }
    }
}


pub fn performIndent(ctx: *JSContext, doc: JSValue, range: JSValue, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    // Special Case 1: collapsed caret adjacent to <br> inside <p> or inline element (e.g. <p>{}<br>foo</p>, <p>foo<br>{}</p>, <span>{}<br>foo</span>bar, <span>foo<br>{}</span>bar)
    if (jsStrictEq(sc, ec) && so == eo && getPropInt(ctx, sc, "nodeType", 0) == 1 && !jsStrictEq(sc, host)) {
        let skids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &skids);
        collectNodeChildren(ctx, sc, &skids);
        const s_parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, s_parent);
        const sc_is_block = isBlockNodeForEditing(ctx, sc);
        if (jsIsObj(s_parent) && isNodeEditable(ctx, sc)) {
            const uso: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            if (uso < skids.items.len && delIsBrNode(ctx, skids.items[uso], alloc) && uso + 1 < skids.items.len && uso == 0) {
                const bq = indentCreateBlockquote(ctx, doc, ce_fn, style_with_css);
                if (jsIsObj(bq)) {
                    fbInsertBefore(ctx, s_parent, bq, sc);
                    delAppendChild(ctx, bq, skids.items[uso]);
                    setRangeEndpoints(ctx, range, bq, 0, bq, 0);
                    JS_FreeValue(ctx, bq);
                    return true;
                }
            }
            if (uso > 0 && uso == skids.items.len && delIsBrNode(ctx, skids.items[uso - 1], alloc)) {
                delRemoveChild(ctx, sc, skids.items[uso - 1]);
                if (!sc_is_block) {
                    // e.g. <span>foo<br>{}</span>bar -> <span>foo{}</span><blockquote>bar</blockquote>
                    let pkids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &pkids);
                    collectNodeChildren(ctx, s_parent, &pkids);
                    const sc_idx = findDirectChildIndexForJustify(ctx, s_parent, pkids.items, sc);
                    if (sc_idx >= 0) {
                        const next_i: usize = @intCast(sc_idx + 1);
                        if (next_i < pkids.items.len && !isBlockNodeForEditing(ctx, pkids.items[next_i])) {
                            let end_i = next_i;
                            while (end_i + 1 < pkids.items.len && !isBlockNodeForEditing(ctx, pkids.items[end_i + 1]) && !delIsBrNode(ctx, pkids.items[end_i + 1], alloc)) : (end_i += 1) {}
                            indentWrapChildrenInBlockquote(ctx, doc, ce_fn, s_parent, next_i, end_i, style_with_css, range, sc, ec, so - 1, eo - 1, alloc);
                            setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                            return true;
                        }
                    }
                    setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                    return true;
                }
                setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
            }
        }
    }

    // Special Case 2: Table structural selections (<tr>, <tbody>, <table>)
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        defer if (stag.len > 0) unsafe { alloc.free(stag); }
        if (std.mem.eql(u8, stag, "tr")) {
            let tr_kids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &tr_kids);
            collectNodeChildren(ctx, sc, &tr_kids);
            const lo_t: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi_t: usize = @intCast(eo - 1);
            let k: usize = lo_t;
            while (k <= hi_t && k < tr_kids.items.len) : (k += 1) {
                let ckids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &ckids);
                collectNodeChildren(ctx, tr_kids.items[k], &ckids);
                if (ckids.items.len > 0) {
                    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, tr_kids.items[k], 0, ckids.items.len - 1, style_with_css, range, sc, ec, so, eo, alloc);
                }
            }
            return true;
        }
        if (std.mem.eql(u8, stag, "tbody") || std.mem.eql(u8, stag, "thead") || std.mem.eql(u8, stag, "tfoot") || std.mem.eql(u8, stag, "table")) {
            let tbl = JS_DupValue(ctx, sc);
            if (!std.mem.eql(u8, stag, "table")) {
                const tp = getPropCStr(ctx, sc, "parentNode");
                JS_FreeValue(ctx, tbl);
                tbl = tp;
            }
            defer JS_FreeValue(ctx, tbl);
            const tbl_p = getPropCStr(ctx, tbl, "parentNode");
            defer JS_FreeValue(ctx, tbl_p);
            if (jsIsObj(tbl_p) && isNodeEditable(ctx, tbl)) {
                let pkids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &pkids);
                collectNodeChildren(ctx, tbl_p, &pkids);
                const ti = findDirectChildIndexForJustify(ctx, tbl_p, pkids.items, tbl);
                if (ti >= 0) {
                    const uti: usize = @intCast(ti);
                    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, tbl_p, uti, uti, style_with_css, range, sc, ec, so, eo, alloc);
                    return true;
                }
            }
        }
    }

    // Special Case 3: List indentation (<ol> / <ul> / <li>)
    // First find common ancestor of sc and ec
    let ca = indentFindCommonAncestor(ctx, sc, ec, host);
    // Walk up if ca is an inline element
    while (jsIsObj(ca) && !indentIsBoundaryContainer(ctx, ca, host, alloc) && !isBlockNodeForEditing(ctx, ca)) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
    }

    // Check if ca is <ol>/<ul> or <li>
    if (jsIsObj(ca) && !jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ca_tag = getNodeTagLower(ctx, ca, alloc);
        const ca_is_li = std.mem.eql(u8, ca_tag, "li");
        const ca_is_list = indentIsListTag(ca_tag);
        if (ca_tag.len > 0) unsafe { alloc.free(ca_tag); }

        let list_target = jsNull();
        let norm_parent = jsNull();
        if (ca_is_list) {
            list_target = JS_DupValue(ctx, ca);
            norm_parent = getPropCStr(ctx, ca, "parentNode");
        } else if (ca_is_li) {
            const lp = getPropCStr(ctx, ca, "parentNode");
            if (jsIsObj(lp) && getPropInt(ctx, lp, "nodeType", 0) == 1) {
                const lpt = getNodeTagLower(ctx, lp, alloc);
                if (indentIsListTag(lpt)) {
                    list_target = JS_DupValue(ctx, lp);
                    norm_parent = getPropCStr(ctx, lp, "parentNode");
                }
                if (lpt.len > 0) unsafe { alloc.free(lpt); }
            }
            JS_FreeValue(ctx, lp);
        } else {
            // Check if ca is a block inside an <li> (e.g. <li><div>[foo]</div>bar</li>)
            let up = getPropCStr(ctx, ca, "parentNode");
            let up_g: usize = 0;
            while (jsIsObj(up) && !indentIsBoundaryContainer(ctx, up, host, alloc) && up_g < 16) : (up_g += 1) {
                const ut = getNodeTagLower(ctx, up, alloc);
                const is_li_u = std.mem.eql(u8, ut, "li");
                if (ut.len > 0) unsafe { alloc.free(ut); }
                if (is_li_u) {
                    const lp2 = getPropCStr(ctx, up, "parentNode");
                    if (jsIsObj(lp2) && getPropInt(ctx, lp2, "nodeType", 0) == 1) {
                        const lpt2 = getNodeTagLower(ctx, lp2, alloc);
                        if (indentIsListTag(lpt2)) {
                            list_target = JS_DupValue(ctx, lp2);
                            norm_parent = getPropCStr(ctx, lp2, "parentNode");
                        }
                        if (lpt2.len > 0) unsafe { alloc.free(lpt2); }
                    }
                    JS_FreeValue(ctx, lp2);
                    break;
                }
                const next_u = getPropCStr(ctx, up, "parentNode");
                JS_FreeValue(ctx, up);
                up = next_u;
            }
            JS_FreeValue(ctx, up);
        }
        defer JS_FreeValue(ctx, list_target);
        defer JS_FreeValue(ctx, norm_parent);

        if (jsIsObj(list_target) && !jsStrictEq(list_target, host)) {
            // If selection is directly on a <li> selecting nested <ol>/<ul> children
            // (e.g. <ol><li>foo{<ol><li>bar</ol>}<li>baz</ol>), remember the first/last
            // selected child before normalizing sublists lifts them into list_target.
            let li_sel_first = jsNull();
            let li_sel_last = jsNull();
            defer JS_FreeValue(ctx, li_sel_first);
            defer JS_FreeValue(ctx, li_sel_last);
            if (ca_is_li && jsStrictEq(sc, ec) && jsStrictEq(sc, ca) && eo > so) {
                let sk = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &sk);
                collectNodeChildren(ctx, sc, &sk);
                const s_lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
                const s_hi: usize = @intCast(eo - 1);
                if (s_lo <= s_hi && s_hi < sk.items.len) {
                    let has_sublist_sel = false;
                    let sk_i: usize = s_lo;
                    while (sk_i <= s_hi) : (sk_i += 1) {
                        if (getPropInt(ctx, sk.items[sk_i], "nodeType", 0) == 1) {
                            const skt = getNodeTagLower(ctx, sk.items[sk_i], alloc);
                            const is_sl = indentIsListTag(skt);
                            if (skt.len > 0) unsafe { alloc.free(skt); }
                            if (is_sl) {
                                has_sublist_sel = true;
                                break;
                            }
                        }
                    }
                    if (has_sublist_sel) {
                        li_sel_first = JS_DupValue(ctx, sk.items[s_lo]);
                        li_sel_last = JS_DupValue(ctx, sk.items[s_hi]);
                    }
                }
            }

            // Normalize any parent list first if list_target is nested inside an <li> (e.g. <ol><li>foo<ol><li>[bar]</ol><li>baz</ol>)
            if (jsIsObj(norm_parent) && getPropInt(ctx, norm_parent, "nodeType", 0) == 1) {
                const npt = getNodeTagLower(ctx, norm_parent, alloc);
                const np_is_li = std.mem.eql(u8, npt, "li");
                if (npt.len > 0) unsafe { alloc.free(npt); }
                if (np_is_li) {
                    const gp_list = getPropCStr(ctx, norm_parent, "parentNode");
                    if (jsIsObj(gp_list) && getPropInt(ctx, gp_list, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp_list, alloc);
                        if (indentIsListTag(gpt)) {
                            indentNormalizeSublistsOfList(ctx, doc, ce_fn, gp_list, sc, ec, alloc);
                        }
                        if (gpt.len > 0) unsafe { alloc.free(gpt); }
                    }
                    JS_FreeValue(ctx, gp_list);
                }
            }
            // Normalize sublists inside list_target itself
            indentNormalizeSublistsOfList(ctx, doc, ce_fn, list_target, sc, ec, alloc);

            // Recompute list_target if sc & ec now live in a promoted sublist or same list_target
            let lkids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, list_target, &lkids);
            if (lkids.items.len > 0) {
                let lo_l: usize = 0;
                let hi_l: usize = 0;
                let valid_l = false;
                if (jsIsObj(li_sel_first) && jsIsObj(li_sel_last)) {
                    const si_s = findDirectChildIndexForJustify(ctx, list_target, lkids.items, li_sel_first);
                    let ei_s = findDirectChildIndexForJustify(ctx, list_target, lkids.items, li_sel_last);
                    if (ei_s < 0) ei_s = si_s;
                    if (si_s >= 0) {
                        lo_l = @intCast(if (ei_s < si_s) ei_s else si_s);
                        hi_l = @intCast(if (ei_s > si_s) ei_s else si_s);
                        valid_l = true;
                    }
                } else if (jsStrictEq(sc, ec) && jsStrictEq(sc, list_target) && eo > so) {
                    lo_l = @intCast(if (so < 0) @as(i32, 0) else so);
                    hi_l = @intCast(eo - 1);
                    if (hi_l < lkids.items.len && lo_l <= hi_l) valid_l = true;
                } else {
                    const si_l = findDirectChildIndexForJustify(ctx, list_target, lkids.items, sc);
                    let ei_l = findDirectChildIndexForJustify(ctx, list_target, lkids.items, ec);
                    if (ei_l < 0) ei_l = si_l;
                    if (si_l >= 0) {
                        lo_l = @intCast(if (ei_l < si_l) ei_l else si_l);
                        hi_l = @intCast(if (ei_l > si_l) ei_l else si_l);
                        valid_l = true;
                    }
                }
                if (valid_l) {
                    // Check if ALL items (multiple) of a top-level list are selected -> wrap list_target in <blockquote>
                    let list_p_is_list = false;
                    const lp_cur = getPropCStr(ctx, list_target, "parentNode");
                    if (jsIsObj(lp_cur) && getPropInt(ctx, lp_cur, "nodeType", 0) == 1) {
                        const lpct = getNodeTagLower(ctx, lp_cur, alloc);
                        list_p_is_list = indentIsListTag(lpct);
                        if (lpct.len > 0) unsafe { alloc.free(lpct); }
                    }
                    if (lo_l == 0 && hi_l + 1 == lkids.items.len && hi_l > lo_l && !list_p_is_list && jsIsObj(lp_cur)) {
                        let pkids = ManagedVec<JSValue>.init(alloc);
                        defer freeJSValueList(ctx, &pkids);
                        collectNodeChildren(ctx, lp_cur, &pkids);
                        const li_idx = findDirectChildIndexForJustify(ctx, lp_cur, pkids.items, list_target);
                        if (li_idx >= 0) {
                            const uli: usize = @intCast(li_idx);
                            indentWrapChildrenInBlockquote(ctx, doc, ce_fn, lp_cur, uli, uli, style_with_css, range, sc, ec, so, eo, alloc);
                            JS_FreeValue(ctx, lp_cur);
                            JS_FreeValue(ctx, ca);
                            return true;
                        }
                    }
                    JS_FreeValue(ctx, lp_cur);
                    indentWrapListItemsRange(ctx, doc, ce_fn, list_target, lo_l, hi_l, range, sc, ec, so, eo, alloc);
                    JS_FreeValue(ctx, ca);
                    return true;
                }
            }
        }
    }

    // General Block / Inline indentation with <blockquote>
    defer JS_FreeValue(ctx, ca);
    if (!jsIsObj(ca)) return true;

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, ca, &kids);
    if (kids.items.len == 0) return true;

    let lo: usize = 0;
    let hi: usize = 0;

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, ca)) {
        if (eo > so) {
            lo = @intCast(if (so < 0) @as(i32, 0) else so);
            hi = @intCast(eo - 1);
            if (hi >= kids.items.len) hi = kids.items.len - 1;
            if (lo > hi) return true;
        } else {
            const uso_raw: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const uso: usize = if (uso_raw > kids.items.len) kids.items.len else uso_raw;
            let anchor_opt: usize? = null;
            if (uso < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[uso]) && !delIsBrNode(ctx, kids.items[uso], alloc)) {
                anchor_opt = uso;
            } else if (uso > 0 && !isBlockNodeForEditing(ctx, kids.items[uso - 1]) && !delIsBrNode(ctx, kids.items[uso - 1], alloc)) {
                anchor_opt = uso - 1;
            }
            if (a_idx := anchor_opt) {
                lo = a_idx;
                hi = a_idx;
                while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
                while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
            } else {
                // Collapsed between block nodes (e.g. <p>foo</p>{}<p>bar</p>): no-op
                return true;
            }
        }
    } else {
        const si = findDirectChildIndexForJustify(ctx, ca, kids.items, sc);
        let ei = findDirectChildIndexForJustify(ctx, ca, kids.items, ec);
        if (si < 0 && ei < 0) return true;
        const s_eff = if (si >= 0) si else ei;
        const e_eff = if (ei >= 0) ei else si;
        lo = @intCast(if (e_eff < s_eff) e_eff else s_eff);
        hi = @intCast(if (e_eff > s_eff) e_eff else s_eff);

        if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
            while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
        }
        if (!isBlockNodeForEditing(ctx, kids.items[hi]) && !delIsBrNode(ctx, kids.items[hi], alloc)) {
            while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
        }
    }

    // Promote container if ALL children of a non-boundary container are selected
    let promo_guard: usize = 0;
    while (!indentIsBoundaryContainer(ctx, ca, host, alloc) && lo == 0 && hi + 1 == kids.items.len && promo_guard < 32) : (promo_guard += 1) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p) || !isNodeEditable(ctx, ca)) {
            JS_FreeValue(ctx, p);
            break;
        }
        let pkids = ManagedVec<JSValue>.init(alloc);
        collectNodeChildren(ctx, p, &pkids);
        const idx = findDirectChildIndexForJustify(ctx, p, pkids.items, ca);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
        freeJSValueList(ctx, &kids);
        kids = pkids;
        lo = @intCast(idx);
        hi = @intCast(idx);
    }

    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, ca, lo, hi, style_with_css, range, sc, ec, so, eo, alloc);
    return true;
}
