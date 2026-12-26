// src/js/impl/editing/editing_lists.cp
// W3C Editing list commands: insertOrderedList, insertUnorderedList

import {
    JSContext, JSValue, JS_DupValue, JS_FreeValue, JS_GetPropertyUint32, JS_IsFunction, jsNull,
} from "../../qjs_engine.cp";
import { ManagedVec } from "cap:col";
import {
    callGetAttributeLower, callSetAttribute, collectNodeChildren, collectRangeTextNodes,
    freeJSValueList, getEditingHost, getNodeTagLower, isBlockNodeForEditing,
    isInvisibleWhitespaceTextNode, isNodeEditable, isNodeInShadowRoot, setRangeEndpoints,
} from "./editing_common.cp";
import {
    delAppendChild, delGetChildAt, delGetChildCount, delIsBrNode, delRemoveChild, elemAttrCount,
    fbCreateElem, fbInsertBefore, fbMoveAllChildren, findDirectChildIndexForJustify, lbCreateBr,
    listFindNearestAncestorLi, listIsInSubtree, outdentExtractStyleColor,
    outdentWrapLiChildrenWithColor, rfCloneShallowWithoutId, rfNodeContainsAny,
} from "./editing_dom_utils.cp";
import {
    indentFindCommonAncestor, indentIsListTag, indentIsWhitespaceText, outdentFixDisallowedLi,
    outdentIsLiElem, performOutdent,
} from "./editing_indent_outdent.cp";
import { getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToSlice } from "../model_context_impl.cp";

pub fn listCmdTargetTag(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "insertorderedlist")) return "ol";
    if (std.mem.eql(u8, cmd, "insertunorderedlist")) return "ul";
    return "";
}


pub fn isToggleListCommand(cmd: []const u8): bool {
    return std.mem.eql(u8, cmd, "insertorderedlist") || std.mem.eql(u8, cmd, "insertunorderedlist");
}


pub fn isNodeInListTag(ctx: *JSContext, node: JSValue, target_tag: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 128) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_l = indentIsListTag(tag);
            const matches = std.mem.eql(u8, tag, target_tag);
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_l) {
                JS_FreeValue(ctx, cur);
                return matches;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn listIsSectionBoundary(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return true;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "dt") || std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "blockquote");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    return ok;
}


fn listMergeWithAdjacentSameTag(ctx: *JSContext, list_el: JSValue, target_tag: []const u8, alloc: std.mem.Allocator) {
    const parent = getPropCStr(ctx, list_el, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    // Merge into previous sibling of same tag (moving intervening whitespace into list)
    let ws_prev = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &ws_prev);
    let prev = getPropCStr(ctx, list_el, "previousSibling");
    while (jsIsObj(prev) && indentIsWhitespaceText(ctx, prev, alloc)) {
        const pp = getPropCStr(ctx, prev, "previousSibling");
        ws_prev.push(prev) catch JS_FreeValue(ctx, prev);
        prev = pp;
    }
    defer JS_FreeValue(ctx, prev);
    let active_list = JS_DupValue(ctx, list_el);
    defer JS_FreeValue(ctx, active_list);

    if (jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1) {
        const pt = getNodeTagLower(ctx, prev, alloc);
        const same_p = std.mem.eql(u8, pt, target_tag);
        if (pt.len > 0) unsafe { alloc.free(pt); }
        if (same_p) {
            let wpi = ws_prev.items.len;
            while (wpi > 0) {
                wpi -= 1;
                delAppendChild(ctx, prev, ws_prev.items[wpi]);
            }
            fbMoveAllChildren(ctx, list_el, prev);
            delRemoveChild(ctx, parent, list_el);
            JS_FreeValue(ctx, active_list);
            active_list = JS_DupValue(ctx, prev);
        }
    }

    // Merge next sibling of same tag into active_list (moving intervening whitespace into list)
    let ws_next = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &ws_next);
    let next = getPropCStr(ctx, active_list, "nextSibling");
    while (jsIsObj(next) && indentIsWhitespaceText(ctx, next, alloc)) {
        const nn = getPropCStr(ctx, next, "nextSibling");
        ws_next.push(next) catch JS_FreeValue(ctx, next);
        next = nn;
    }
    defer JS_FreeValue(ctx, next);

    if (jsIsObj(next) && getPropInt(ctx, next, "nodeType", 0) == 1) {
        const nt = getNodeTagLower(ctx, next, alloc);
        const same_n = std.mem.eql(u8, nt, target_tag);
        if (nt.len > 0) unsafe { alloc.free(nt); }
        if (same_n) {
            let wni: usize = 0;
            while (wni < ws_next.items.len) : (wni += 1) {
                delAppendChild(ctx, active_list, ws_next.items[wni]);
            }
            fbMoveAllChildren(ctx, next, active_list);
            delRemoveChild(ctx, parent, next);
        }
    }
}


fn listRestoreRangeIfConnected(ctx: *JSContext, range: JSValue, host: JSValue, sc: JSValue, so: i32, ec: JSValue, eo: i32) {
    if (listIsInSubtree(ctx, host, sc) && listIsInSubtree(ctx, host, ec)) {
        setRangeEndpoints(ctx, range, sc, so, ec, eo);
    }
}


fn listNormalizeAllSublists(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(list_el)) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        const is_sub_l = indentIsListTag(tag);
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_sub_l) {
            listNormalizeAllSublists(ctx, doc, ce_fn, ch, alloc, depth + 1);
            continue;
        }
        if (!is_li) continue;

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
                listNormalizeAllSublists(ctx, doc, ce_fn, lkids.items[m], alloc, depth + 1);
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


fn listNormalizeSublistsForRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    endpoints: []const JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(list_el)) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (kids.items.len == 0) return;

    let lo: usize = 0;
    let hi: usize = kids.items.len - 1;
    if (endpoints.len >= 2) {
        const si = findDirectChildIndexForJustify(ctx, list_el, kids.items, endpoints[0]);
        const ei = findDirectChildIndexForJustify(ctx, list_el, kids.items, endpoints[1]);
        if (si >= 0 && ei >= 0) {
            lo = @intCast(if (ei < si) ei else si);
            hi = @intCast(if (ei > si) ei else si);
        } else if (si >= 0) {
            lo = @intCast(si);
            hi = @intCast(si);
        } else if (ei >= 0) {
            lo = @intCast(ei);
            hi = @intCast(ei);
        }
    }

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const in_span = (i >= lo && i <= hi) || rfNodeContainsAny(ctx, ch, endpoints);
        if (!in_span) continue;

        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        const is_sub_l = indentIsListTag(tag);
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_sub_l) {
            listNormalizeSublistsForRange(ctx, doc, ce_fn, ch, endpoints, alloc, depth + 1);
            continue;
        }
        if (!is_li) continue;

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
                listNormalizeSublistsForRange(ctx, doc, ce_fn, lkids.items[m], endpoints, alloc, depth + 1);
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


fn listReplaceTagInPlace(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, target_tag: []const u8): JSValue {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsNull();
    const rep = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(rep)) return jsNull();
    fbInsertBefore(ctx, parent, rep, elem);
    fbMoveAllChildren(ctx, elem, rep);
    delRemoveChild(ctx, parent, elem);
    return rep;
}


fn listConvertSublistsTouchingRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    root: JSValue,
    target_tag: []const u8,
    endpoints: []const JSValue,
    all_selected: bool,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(root)) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, root, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const touches = all_selected || rfNodeContainsAny(ctx, ch, endpoints);
        if (!touches) continue;

        const ctag = getNodeTagLower(ctx, ch, alloc);
        const is_l = indentIsListTag(ctag);
        const is_opp = is_l && !std.mem.eql(u8, ctag, target_tag);
        if (ctag.len > 0) unsafe { alloc.free(ctag); }

        if (is_opp) {
            const rep = listReplaceTagInPlace(ctx, doc, ce_fn, ch, target_tag);
            if (jsIsObj(rep)) {
                listConvertSublistsTouchingRange(ctx, doc, ce_fn, rep, target_tag, endpoints, all_selected, alloc, depth + 1);
                JS_FreeValue(ctx, rep);
            }
        } else {
            listConvertSublistsTouchingRange(ctx, doc, ce_fn, ch, target_tag, endpoints, all_selected, alloc, depth + 1);
        }
    }
}


fn listHasSingleNonWsChild(ctx: *JSContext, parent: JSValue, child: JSValue, alloc: std.mem.Allocator): bool {
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    let non_ws_cnt: usize = 0;
    let found_child = false;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (indentIsWhitespaceText(ctx, kids.items[i], alloc)) continue;
        non_ws_cnt += 1;
        if (jsStrictEq(kids.items[i], child)) found_child = true;
    }
    return non_ws_cnt == 1 && found_child;
}


fn listOutdentSingleLiOneLevel(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    li: JSValue,
    default_sep: []const u8,
    alloc: std.mem.Allocator,
) {
    const lp = getPropCStr(ctx, li, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp) || getPropInt(ctx, lp, "nodeType", 0) != 1) return;
    const lpt = getNodeTagLower(ctx, lp, alloc);
    const lp_is_list = indentIsListTag(lpt);
    if (lpt.len > 0) unsafe { alloc.free(lpt); }
    if (!lp_is_list) return;

    const gp = getPropCStr(ctx, lp, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let gp_is_list = false;
    let gp_is_cell = false;
    if (getPropInt(ctx, gp, "nodeType", 0) == 1) {
        const gpt = getNodeTagLower(ctx, gp, alloc);
        gp_is_list = indentIsListTag(gpt);
        gp_is_cell = std.mem.eql(u8, gpt, "td") || std.mem.eql(u8, gpt, "th");
        if (gpt.len > 0) unsafe { alloc.free(gpt); }
    }

    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, lp, &kids);
    const idx = findDirectChildIndexForJustify(ctx, lp, kids.items, li);
    if (idx < 0) return;
    const uidx: usize = @intCast(idx);

    if (gp_is_cell && uidx == 0 && kids.items.len == 1 && elemAttrCount(ctx, li) == 0 && listHasSingleNonWsChild(ctx, gp, lp, alloc)) {
        let li_kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
        defer freeJSValueList(ctx, &li_kids);
        collectNodeChildren(ctx, li, &li_kids);
        let ci: usize = 0;
        while (ci < li_kids.items.len) : (ci += 1) {
            fbInsertBefore(ctx, gp, li_kids.items[ci], lp);
        }
        delRemoveChild(ctx, lp, li);
        delRemoveChild(ctx, gp, lp);
        return;
    }

    if (uidx == 0) {
        fbInsertBefore(ctx, gp, li, lp);
        if (!gp_is_list) {
            outdentFixDisallowedLi(ctx, doc, ce_fn, li, default_sep);
        }
    } else {
        const l_next = getPropCStr(ctx, lp, "nextSibling");
        defer JS_FreeValue(ctx, l_next);
        fbInsertBefore(ctx, gp, li, l_next);
        if (!gp_is_list) {
            outdentFixDisallowedLi(ctx, doc, ce_fn, li, default_sep);
        }
        if (uidx + 1 < kids.items.len) {
            const tail_list = rfCloneShallowWithoutId(ctx, lp);
            if (jsIsObj(tail_list)) {
                let t: usize = uidx + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, tail_list, kids.items[t]);
                }
                fbInsertBefore(ctx, gp, tail_list, l_next);
                JS_FreeValue(ctx, tail_list);
            }
        }
    }

    const rem_fc = getPropCStr(ctx, lp, "firstChild");
    const empty_lp = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_lp) delRemoveChild(ctx, gp, lp);
}


fn listCollectDescendantLis(ctx: *JSContext, node: JSValue, out: *ManagedVec<JSValue>, alloc: std.mem.Allocator, depth: usize) {
    if (depth >= 16 || !jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) == 1) {
        const tag = getNodeTagLower(ctx, node, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_li) {
            let dup = false;
            let di: usize = 0;
            while (di < out.items.len) : (di += 1) {
                if (jsStrictEq(out.items[di], node)) {
                    dup = true;
                    break;
                }
            }
            if (!dup) out.push(JS_DupValue(ctx, node)) catch {};
            return;
        }
    }
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        listCollectDescendantLis(ctx, kids.items[i], out, alloc, depth + 1);
    }
}


fn listPerformToggleOff(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    range: JSValue,
    host: JSValue,
    sc: JSValue,
    so: i32,
    ec: JSValue,
    eo: i32,
    default_sep: []const u8,
    alloc: std.mem.Allocator,
): bool {
    // 1. Find outermost ancestor list of sc inside host and normalize all sublists
    let outer_list = jsNull();
    {
        let cur = JS_DupValue(ctx, sc);
        let g: usize = 0;
        while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
            if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
                const t = getNodeTagLower(ctx, cur, alloc);
                const is_l = indentIsListTag(t);
                if (t.len > 0) unsafe { alloc.free(t); }
                if (is_l) {
                    JS_FreeValue(ctx, outer_list);
                    outer_list = JS_DupValue(ctx, cur);
                }
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    defer JS_FreeValue(ctx, outer_list);

    if (jsIsObj(outer_list)) {
        let epair_off: [2]JSValue = [sc, ec];
        listNormalizeSublistsForRange(ctx, doc, ce_fn, outer_list, epair_off[0..2], alloc, 0);
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    }

    // 2. Collect all leaf <li> elements touched by the selection in document order
    let lis = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &lis);

    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const sc_is_list = indentIsListTag(stag);
        if (stag.len > 0) unsafe { alloc.free(stag); }
        if (sc_is_list) {
            let sk = ManagedVec<JSValue>.init(std.heap.c_allocator);
            defer freeJSValueList(ctx, &sk);
            collectNodeChildren(ctx, sc, &sk);
            const lo_s: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi_s: usize = @intCast(eo - 1);
            let k: usize = lo_s;
            while (k <= hi_s && k < sk.items.len) : (k += 1) {
                listCollectDescendantLis(ctx, sk.items[k], &lis, alloc, 0);
            }
        }
    }

    if (lis.items.len == 0) {
        let sel_texts = ManagedVec<JSValue>.init(std.heap.c_allocator);
        defer freeJSValueList(ctx, &sel_texts);
        collectRangeTextNodes(ctx, range, &sel_texts);
        if (sel_texts.items.len > 0) {
            let ti: usize = 0;
            while (ti < sel_texts.items.len) : (ti += 1) {
                if (!isNodeEditable(ctx, sel_texts.items[ti])) continue;
                if (isInvisibleWhitespaceTextNode(ctx, sel_texts.items[ti])) continue;
                const li = listFindNearestAncestorLi(ctx, sel_texts.items[ti], host, alloc);
                if (jsIsObj(li)) {
                    let dup = false;
                    let di: usize = 0;
                    while (di < lis.items.len) : (di += 1) {
                        if (jsStrictEq(lis.items[di], li)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        lis.push(li) catch JS_FreeValue(ctx, li);
                    } else {
                        JS_FreeValue(ctx, li);
                    }
                }
            }
        }
        if (lis.items.len == 0) {
            const li = listFindNearestAncestorLi(ctx, sc, host, alloc);
            if (jsIsObj(li)) {
                lis.push(li) catch JS_FreeValue(ctx, li);
            }
        }
    }

    if (lis.items.len == 0) {
        const res = performOutdent(ctx, doc, range, default_sep, false);
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
        return res;
    }

    // 3. Outdent each selected <li> by one level
    if (isNodeInShadowRoot(ctx, host)) {
        let li_s: usize = 0;
        while (li_s < lis.items.len) : (li_s += 1) {
            const cur_li = lis.items[li_s];
            const lp = getPropCStr(ctx, cur_li, "parentNode");
            if (!jsIsObj(lp) || getPropInt(ctx, lp, "nodeType", 0) != 1) {
                JS_FreeValue(ctx, lp);
                continue;
            }
            const gp = getPropCStr(ctx, lp, "parentNode");
            if (!jsIsObj(gp)) {
                JS_FreeValue(ctx, gp);
                JS_FreeValue(ctx, lp);
                continue;
            }
            let lkids = ManagedVec<JSValue>.init(std.heap.c_allocator);
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, cur_li, &lkids);
            let ci: usize = 0;
            while (ci < lkids.items.len) : (ci += 1) {
                fbInsertBefore(ctx, gp, lkids.items[ci], lp);
            }
            const next_li = getPropCStr(ctx, cur_li, "nextSibling");
            const has_more = jsIsObj(next_li) || (li_s + 1 < lis.items.len);
            JS_FreeValue(ctx, next_li);
            if (has_more) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    fbInsertBefore(ctx, gp, br, lp);
                    JS_FreeValue(ctx, br);
                }
            }
            delRemoveChild(ctx, lp, cur_li);
            const rem_fc = getPropCStr(ctx, lp, "firstChild");
            const lp_empty = !jsIsObj(rem_fc);
            JS_FreeValue(ctx, rem_fc);
            if (lp_empty) delRemoveChild(ctx, gp, lp);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, lp);
        }
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
        return true;
    }

    let li_i: usize = 0;
    while (li_i < lis.items.len) : (li_i += 1) {
        listOutdentSingleLiOneLevel(ctx, doc, ce_fn, lis.items[li_i], default_sep, alloc);
    }

    // 4. Restore range endpoints so queryCommandState / queryCommandIndeterm stay accurate
    listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    return true;
}


fn listConvertItemsRangeToTag(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    src_list: JSValue,
    lo: usize,
    hi: usize,
    target_tag: []const u8,
    sc: JSValue,
    ec: JSValue,
    style_with_css: bool,
    alloc: std.mem.Allocator,
): bool {
    const lp = getPropCStr(ctx, src_list, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp)) return false;

    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, src_list, &kids);
    if (lo > hi || hi >= kids.items.len) return false;

    // Preserve inherited inline color from src_list (e.g. <ul style="color:blue">)
    // onto converted <li> items before detaching them from src_list.
    const src_color = outdentExtractStyleColor(ctx, src_list, alloc);
    defer if (src_color.len > 0) unsafe { alloc.free(src_color); }
    if (src_color.len > 0) {
        let ck: usize = lo;
        while (ck <= hi) : (ck += 1) {
            if (outdentIsLiElem(ctx, kids.items[ck], alloc)) {
                const own_col = outdentExtractStyleColor(ctx, kids.items[ck], alloc);
                const has_own_col = own_col.len > 0;
                if (own_col.len > 0) unsafe { alloc.free(own_col); }
                if (!has_own_col) {
                    outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, kids.items[ck], src_color, style_with_css, alloc);
                }
            }
        }
    }

    const new_list = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(new_list)) return false;
    defer JS_FreeValue(ctx, new_list);

    let epair: [2]JSValue = [sc, ec];

    if (lo == 0) {
        fbInsertBefore(ctx, lp, new_list, src_list);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
    } else {
        const l_next = getPropCStr(ctx, src_list, "nextSibling");
        defer JS_FreeValue(ctx, l_next);
        fbInsertBefore(ctx, lp, new_list, l_next);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
        if (hi + 1 < kids.items.len) {
            const tail_list = rfCloneShallowWithoutId(ctx, src_list);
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

    // Also convert any nested opposite-tag sublists inside moved items touched by selection
    let moved_kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &moved_kids);
    collectNodeChildren(ctx, new_list, &moved_kids);
    let mk: usize = 0;
    while (mk < moved_kids.items.len) : (mk += 1) {
        const mc = moved_kids.items[mk];
        const mid_full = mk > 0 && mk + 1 < moved_kids.items.len;
        if (getPropInt(ctx, mc, "nodeType", 0) == 1) {
            const mct = getNodeTagLower(ctx, mc, alloc);
            const mc_is_l = indentIsListTag(mct);
            const mc_is_opp = mc_is_l && !std.mem.eql(u8, mct, target_tag);
            if (mct.len > 0) unsafe { alloc.free(mct); }
            if (mc_is_opp && (mid_full || rfNodeContainsAny(ctx, mc, epair[0..2]))) {
                const rep = listReplaceTagInPlace(ctx, doc, ce_fn, mc, target_tag);
                if (jsIsObj(rep)) {
                    listConvertSublistsTouchingRange(ctx, doc, ce_fn, rep, target_tag, epair[0..2], mid_full, alloc, 0);
                    JS_FreeValue(ctx, rep);
                }
                continue;
            }
        }
        listConvertSublistsTouchingRange(ctx, doc, ce_fn, mc, target_tag, epair[0..2], mid_full, alloc, 0);
    }

    const rem_fc = getPropCStr(ctx, src_list, "firstChild");
    const empty_src = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_src) delRemoveChild(ctx, lp, src_list);

    // If the entire src_list was converted and its parent is an opposite list with only new_list
    // as its sole non-whitespace child (e.g. <ul><ul><li>[foo]</ul></ul>), convert ancestor lists too.
    let cur_el = JS_DupValue(ctx, new_list);
    defer JS_FreeValue(ctx, cur_el);
    if (empty_src) {
        let up_g: usize = 0;
        while (up_g < 16) : (up_g += 1) {
            const cur_p = getPropCStr(ctx, cur_el, "parentNode");
            if (!jsIsObj(cur_p) || getPropInt(ctx, cur_p, "nodeType", 0) != 1) {
                JS_FreeValue(ctx, cur_p);
                break;
            }
            const cpt = getNodeTagLower(ctx, cur_p, alloc);
            const cp_is_opp = indentIsListTag(cpt) && !std.mem.eql(u8, cpt, target_tag);
            if (cpt.len > 0) unsafe { alloc.free(cpt); }
            if (!cp_is_opp || !listHasSingleNonWsChild(ctx, cur_p, cur_el, alloc)) {
                JS_FreeValue(ctx, cur_p);
                break;
            }
            const rep_p = listReplaceTagInPlace(ctx, doc, ce_fn, cur_p, target_tag);
            JS_FreeValue(ctx, cur_p);
            if (!jsIsObj(rep_p)) break;
            JS_FreeValue(ctx, cur_el);
            cur_el = rep_p;
        }
    }

    // Check if any moved <li> retains a direct nested <ol>/<ul> child
    let moved_li_has_sublist = false;
    {
        let chk_i: usize = 0;
        while (chk_i < moved_kids.items.len && !moved_li_has_sublist) : (chk_i += 1) {
            const mc = moved_kids.items[chk_i];
            if (getPropInt(ctx, mc, "nodeType", 0) != 1) continue;
            const mct = getNodeTagLower(ctx, mc, alloc);
            const mc_is_li = std.mem.eql(u8, mct, "li");
            if (mct.len > 0) unsafe { alloc.free(mct); }
            if (!mc_is_li) continue;
            let li_kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
            defer freeJSValueList(ctx, &li_kids);
            collectNodeChildren(ctx, mc, &li_kids);
            let lk_i: usize = 0;
            while (lk_i < li_kids.items.len) : (lk_i += 1) {
                if (getPropInt(ctx, li_kids.items[lk_i], "nodeType", 0) == 1) {
                    const lkt = getNodeTagLower(ctx, li_kids.items[lk_i], alloc);
                    const lk_is_l = indentIsListTag(lkt);
                    if (lkt.len > 0) unsafe { alloc.free(lkt); }
                    if (lk_is_l) {
                        moved_li_has_sublist = true;
                        break;
                    }
                }
            }
        }
    }

    listMergeWithAdjacentSameTag(ctx, cur_el, target_tag, alloc);
    return moved_li_has_sublist;
}


fn listCopyAttrsFromBlockToLi(ctx: *JSContext, src: JSValue, li: JSValue, list_el: JSValue, alloc: std.mem.Allocator) {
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
                if (vs := valueToSlice(ctx, val_v, alloc)) {
                    defer unsafe { alloc.free(vs); }
                    if (std.ascii.eqlIgnoreCase(ns, "dir")) {
                        const existing = callGetAttributeLower(ctx, list_el, "dir", alloc);
                        if (existing == null) {
                            callSetAttribute(ctx, list_el, "dir", vs);
                        } else {
                            unsafe { alloc.free(existing.?); }
                        }
                    } else {
                        callSetAttribute(ctx, li, ns, vs);
                    }
                }
            }
            JS_FreeValue(ctx, name_v);
            JS_FreeValue(ctx, val_v);
        }
        JS_FreeValue(ctx, attr);
    }
}


fn listNodeIsAtStartOfBlock(ctx: *JSContext, target: JSValue, off: i32, block: JSValue): bool {
    if (off != 0) return false;
    if (jsStrictEq(target, block)) return true;
    let cur = JS_DupValue(ctx, target);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, block) && g < 32) : (g += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return false;
        }
        const fc = getPropCStr(ctx, p, "firstChild");
        const is_first = jsIsObj(fc) && jsStrictEq(fc, cur);
        JS_FreeValue(ctx, fc);
        if (!is_first) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (jsStrictEq(p, block)) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return true;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn listSplitInlineChildrenAroundBr(
    ctx: *JSContext,
    container: JSValue,
    sc: JSValue,
    ec: JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 8 || !jsIsObj(container)) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        if (isBlockNodeForEditing(ctx, ch) || delIsBrNode(ctx, ch, alloc)) continue;
        if (jsStrictEq(ch, sc) || jsStrictEq(ch, ec)) continue;

        listSplitInlineChildrenAroundBr(ctx, ch, sc, ec, alloc, depth + 1);

        let cur_el = JS_DupValue(ctx, ch);
        let guard: usize = 0;
        while (jsIsObj(cur_el) && guard < 64) : (guard += 1) {
            let ck = ManagedVec<JSValue>.init(std.heap.c_allocator);
            defer freeJSValueList(ctx, &ck);
            collectNodeChildren(ctx, cur_el, &ck);

            let br_idx: usize = ck.items.len;
            let j: usize = 0;
            while (j < ck.items.len) : (j += 1) {
                if (delIsBrNode(ctx, ck.items[j], alloc)) {
                    br_idx = j;
                    break;
                }
            }
            if (br_idx >= ck.items.len) break;

            const br_node = ck.items[br_idx];
            if (br_idx == 0) {
                fbInsertBefore(ctx, container, br_node, cur_el);
                if (ck.items.len == 1) {
                    delRemoveChild(ctx, container, cur_el);
                    JS_FreeValue(ctx, cur_el);
                    cur_el = jsNull();
                    break;
                }
            } else if (br_idx + 1 == ck.items.len) {
                const nxt = getPropCStr(ctx, cur_el, "nextSibling");
                fbInsertBefore(ctx, container, br_node, nxt);
                JS_FreeValue(ctx, nxt);
                break;
            } else {
                const right_clone = rfCloneShallowWithoutId(ctx, cur_el);
                if (!jsIsObj(right_clone)) break;
                let m: usize = br_idx + 1;
                while (m < ck.items.len) : (m += 1) {
                    delAppendChild(ctx, right_clone, ck.items[m]);
                }
                const nxt = getPropCStr(ctx, cur_el, "nextSibling");
                fbInsertBefore(ctx, container, br_node, nxt);
                fbInsertBefore(ctx, container, right_clone, nxt);
                JS_FreeValue(ctx, nxt);
                JS_FreeValue(ctx, cur_el);
                cur_el = right_clone;
            }
        }
        JS_FreeValue(ctx, cur_el);
    }
}


fn listWrapSingleContainerRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    container: JSValue,
    host: JSValue,
    lo_in: usize,
    hi_in: usize,
    target_tag: []const u8,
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

    // Remove boundary <br> around inline run
    if (!isBlockNodeForEditing(ctx, kids.items[lo])) {
        let removed_br = false;
        if (hi + 1 < kids.items.len && delIsBrNode(ctx, kids.items[hi + 1], alloc)) {
            delRemoveChild(ctx, container, kids.items[hi + 1]);
            removed_br = true;
        }
        if (lo > 0 && delIsBrNode(ctx, kids.items[lo - 1], alloc)) {
            if (lo >= 2 && !delIsBrNode(ctx, kids.items[lo - 2], alloc) && !isBlockNodeForEditing(ctx, kids.items[lo - 2])) {
                delRemoveChild(ctx, container, kids.items[lo - 1]);
                removed_br = true;
            }
        }
        if (removed_br) {
            const fn0 = JS_DupValue(ctx, kids.items[lo]);
            const ln0 = JS_DupValue(ctx, kids.items[hi]);
            defer JS_FreeValue(ctx, fn0);
            defer JS_FreeValue(ctx, ln0);
            freeJSValueList(ctx, &kids);
            collectNodeChildren(ctx, container, &kids);
            const nlo = findDirectChildIndexForJustify(ctx, container, kids.items, fn0);
            const nhi = findDirectChildIndexForJustify(ctx, container, kids.items, ln0);
            if (nlo < 0 || nhi < nlo) return;
            lo = @intCast(nlo);
            hi = @intCast(nhi);
        }
    }

    const list_el = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(list_el)) return;
    defer JS_FreeValue(ctx, list_el);
    fbInsertBefore(ctx, container, list_el, kids.items[lo]);

    let first_li = jsNull();
    defer JS_FreeValue(ctx, first_li);

    let k: usize = lo;
    while (k <= hi) {
        const ch = kids.items[k];
        if (getPropInt(ctx, ch, "nodeType", 0) == 1) {
            const ctag = getNodeTagLower(ctx, ch, alloc);
            const is_l = indentIsListTag(ctag);
            const is_div = std.mem.eql(u8, ctag, "div");
            const is_p_div = std.mem.eql(u8, ctag, "p") || is_div;
            const is_bq = std.mem.eql(u8, ctag, "blockquote");
            if (ctag.len > 0) unsafe { alloc.free(ctag); }

            if (is_l) {
                fbMoveAllChildren(ctx, ch, list_el);
                delRemoveChild(ctx, container, ch);
                k += 1;
                continue;
            }
            if (is_p_div) {
                let keep_div_wrap = false;
                if (is_div && lo == hi) {
                    const fc_pd = getPropCStr(ctx, ch, "firstChild");
                    const lc_pd = getPropCStr(ctx, ch, "lastChild");
                    if (!jsIsObj(fc_pd) || (jsStrictEq(fc_pd, lc_pd) && delIsBrNode(ctx, fc_pd, alloc))) {
                        keep_div_wrap = true;
                    }
                    JS_FreeValue(ctx, fc_pd);
                    JS_FreeValue(ctx, lc_pd);
                }
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    if (!keep_div_wrap) {
                        listCopyAttrsFromBlockToLi(ctx, ch, li, list_el, alloc);
                    }
                    fbMoveAllChildren(ctx, ch, li);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                }
                if (keep_div_wrap) {
                    delAppendChild(ctx, ch, list_el);
                } else {
                    delRemoveChild(ctx, container, ch);
                }
                k += 1;
                continue;
            }
            if (is_bq) {
                const sub_list = fbCreateElem(ctx, doc, ce_fn, target_tag);
                if (jsIsObj(sub_list)) {
                    let bkids = ManagedVec<JSValue>.init(std.heap.c_allocator);
                    defer freeJSValueList(ctx, &bkids);
                    collectNodeChildren(ctx, ch, &bkids);
                    let bi: usize = 0;
                    let moved_any = false;
                    let epair: [2]JSValue = [sc, ec];
                    while (bi < bkids.items.len) : (bi += 1) {
                        const bc = bkids.items[bi];
                        if (rfNodeContainsAny(ctx, bc, epair[0..2]) || (k > lo && k < hi)) {
                            const sli = fbCreateElem(ctx, doc, ce_fn, "li");
                            if (jsIsObj(sli)) {
                                if (getPropInt(ctx, bc, "nodeType", 0) == 1) {
                                    const bt = getNodeTagLower(ctx, bc, alloc);
                                    const b_is_p = std.mem.eql(u8, bt, "p") || std.mem.eql(u8, bt, "div");
                                    if (bt.len > 0) unsafe { alloc.free(bt); }
                                    if (b_is_p) {
                                        fbMoveAllChildren(ctx, bc, sli);
                                        delRemoveChild(ctx, ch, bc);
                                    } else {
                                        delAppendChild(ctx, sli, bc);
                                    }
                                } else {
                                    delAppendChild(ctx, sli, bc);
                                }
                                delAppendChild(ctx, sub_list, sli);
                                JS_FreeValue(ctx, sli);
                                moved_any = true;
                            }
                        }
                    }
                    if (!moved_any) {
                        const sli = fbCreateElem(ctx, doc, ce_fn, "li");
                        if (jsIsObj(sli)) {
                            fbMoveAllChildren(ctx, ch, sli);
                            delAppendChild(ctx, sub_list, sli);
                            JS_FreeValue(ctx, sli);
                        }
                    }
                    delAppendChild(ctx, list_el, sub_list);
                    JS_FreeValue(ctx, sub_list);
                }
                const rem_fc_br = getPropCStr(ctx, ch, "firstChild");
                if (jsIsObj(rem_fc_br) && delIsBrNode(ctx, rem_fc_br, alloc)) {
                    delRemoveChild(ctx, ch, rem_fc_br);
                }
                JS_FreeValue(ctx, rem_fc_br);
                const rem_fc = getPropCStr(ctx, ch, "firstChild");
                const bq_empty = !jsIsObj(rem_fc);
                JS_FreeValue(ctx, rem_fc);
                if (bq_empty) delRemoveChild(ctx, container, ch);
                k += 1;
                continue;
            }
            if (isBlockNodeForEditing(ctx, ch)) {
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    delAppendChild(ctx, li, ch);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                }
                k += 1;
                continue;
            }
        }

        // Inline run (possibly separated by <br> into multiple <li>s)
        if (delIsBrNode(ctx, ch, alloc)) {
            if (lo == hi) {
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    delAppendChild(ctx, li, ch);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                    k += 1;
                    continue;
                }
            }
            delRemoveChild(ctx, container, ch);
            k += 1;
            continue;
        }
        const li = fbCreateElem(ctx, doc, ce_fn, "li");
        if (jsIsObj(li)) {
            if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
            while (k <= hi && !isBlockNodeForEditing(ctx, kids.items[k]) && !delIsBrNode(ctx, kids.items[k], alloc)) : (k += 1) {
                delAppendChild(ctx, li, kids.items[k]);
            }
            delAppendChild(ctx, list_el, li);
            JS_FreeValue(ctx, li);
        } else {
            k += 1;
        }
    }

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && eo > so && jsIsObj(first_li)) {
        const cnt: i32 = delGetChildCount(ctx, first_li);
        setRangeEndpoints(ctx, range, first_li, 0, first_li, cnt);
    } else if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && eo == so && jsIsObj(first_li)) {
        setRangeEndpoints(ctx, range, first_li, 0, first_li, 0);
    } else if (jsIsObj(first_li) && (!listIsInSubtree(ctx, container, sc) || !listIsInSubtree(ctx, container, ec))) {
        const cnt: i32 = delGetChildCount(ctx, first_li);
        if (jsStrictEq(sc, ec) && so == eo) {
            setRangeEndpoints(ctx, range, first_li, 0, first_li, 0);
        } else {
            setRangeEndpoints(ctx, range, first_li, 0, first_li, cnt);
        }
    }

    listMergeWithAdjacentSameTag(ctx, list_el, target_tag, alloc);

    if (!jsStrictEq(container, host) && getPropInt(ctx, container, "nodeType", 0) == 1 && isNodeEditable(ctx, container)) {
        const ctag_post = getNodeTagLower(ctx, container, alloc);
        const c_is_bq = std.mem.eql(u8, ctag_post, "blockquote");
        const c_is_div = std.mem.eql(u8, ctag_post, "div");
        if (ctag_post.len > 0) unsafe { alloc.free(ctag_post); }

        if (c_is_bq && elemAttrCount(ctx, container) == 0) {
            const list_parent_now = getPropCStr(ctx, list_el, "parentNode");
            const still_in_bq = jsIsObj(list_parent_now) && jsStrictEq(list_parent_now, container);
            JS_FreeValue(ctx, list_parent_now);
            if (still_in_bq) {
                let prev_in_bq = getPropCStr(ctx, list_el, "previousSibling");
                while (jsIsObj(prev_in_bq) && indentIsWhitespaceText(ctx, prev_in_bq, alloc)) {
                    const pp = getPropCStr(ctx, prev_in_bq, "previousSibling");
                    JS_FreeValue(ctx, prev_in_bq);
                    prev_in_bq = pp;
                }
                const is_first_in_bq = !jsIsObj(prev_in_bq);
                JS_FreeValue(ctx, prev_in_bq);
                if (is_first_in_bq) {
                    const bq_parent = getPropCStr(ctx, container, "parentNode");
                    if (jsIsObj(bq_parent)) {
                        let bq_prev = getPropCStr(ctx, container, "previousSibling");
                        while (jsIsObj(bq_prev) && indentIsWhitespaceText(ctx, bq_prev, alloc)) {
                            const bp = getPropCStr(ctx, bq_prev, "previousSibling");
                            JS_FreeValue(ctx, bq_prev);
                            bq_prev = bp;
                        }
                        if (jsIsObj(bq_prev) && getPropInt(ctx, bq_prev, "nodeType", 0) == 1) {
                            const bpt = getNodeTagLower(ctx, bq_prev, alloc);
                            const prev_matches = std.mem.eql(u8, bpt, target_tag);
                            if (bpt.len > 0) unsafe { alloc.free(bpt); }
                            if (prev_matches) {
                                delAppendChild(ctx, bq_prev, list_el);
                                const rem_bq_fc = getPropCStr(ctx, container, "firstChild");
                                const bq_now_empty = !jsIsObj(rem_bq_fc);
                                JS_FreeValue(ctx, rem_bq_fc);
                                if (bq_now_empty) {
                                    delRemoveChild(ctx, bq_parent, container);
                                }
                            }
                        }
                        JS_FreeValue(ctx, bq_prev);
                    }
                    JS_FreeValue(ctx, bq_parent);
                }
            }
        } else if (c_is_div && elemAttrCount(ctx, container) == 0 && kids.items.len > 1) {
            if (delGetChildCount(ctx, container) == 1) {
                const only_ch = delGetChildAt(ctx, container, 0);
                if (jsIsObj(only_ch) && getPropInt(ctx, only_ch, "nodeType", 0) == 1) {
                    const ot = getNodeTagLower(ctx, only_ch, alloc);
                    const only_is_target = std.mem.eql(u8, ot, target_tag);
                    if (ot.len > 0) unsafe { alloc.free(ot); }
                    if (only_is_target) {
                        const div_parent = getPropCStr(ctx, container, "parentNode");
                        if (jsIsObj(div_parent)) {
                            fbInsertBefore(ctx, div_parent, only_ch, container);
                            delRemoveChild(ctx, div_parent, container);
                            listMergeWithAdjacentSameTag(ctx, only_ch, target_tag, alloc);
                        }
                        JS_FreeValue(ctx, div_parent);
                    }
                }
                JS_FreeValue(ctx, only_ch);
            }
        }
    }
}


pub fn performToggleList(ctx: *JSContext, doc: JSValue, range: JSValue, target_tag: []const u8, default_sep: []const u8, style_with_css: bool): bool {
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

    // Step 1: Check if all editable content in range is already in target_tag -> toggle OFF via performOutdent
    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);

    let all_in_target = false;
    if (texts.items.len == 0) {
        if (isNodeEditable(ctx, sc) && isNodeInListTag(ctx, sc, target_tag, alloc)) {
            all_in_target = true;
        }
    } else {
        let any_ed = false;
        all_in_target = true;
        let ti: usize = 0;
        while (ti < texts.items.len) : (ti += 1) {
            if (!isNodeEditable(ctx, texts.items[ti])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[ti])) continue;
            any_ed = true;
            if (!isNodeInListTag(ctx, texts.items[ti], target_tag, alloc)) {
                all_in_target = false;
                break;
            }
        }
        if (!any_ed) all_in_target = false;
    }

    if (all_in_target) {
        return listPerformToggleOff(ctx, doc, ce_fn, range, host, sc, so, ec, eo, default_sep, alloc);
    }

    // Step 2: Check if selection spans multiple <td>/<th> or <dt>/<dd>
    let ca = indentFindCommonAncestor(ctx, sc, ec, host);
    while (jsIsObj(ca) && !listIsSectionBoundary(ctx, ca, host, alloc) && !isBlockNodeForEditing(ctx, ca)) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
    }
    defer JS_FreeValue(ctx, ca);
    if (!jsIsObj(ca)) return true;

    if (getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const cat = getNodeTagLower(ctx, ca, alloc);
        const is_table = std.mem.eql(u8, cat, "table");
        const is_table_or_dl = std.mem.eql(u8, cat, "tr") || std.mem.eql(u8, cat, "tbody") ||
            is_table || std.mem.eql(u8, cat, "dl");
        if (cat.len > 0) unsafe { alloc.free(cat); }
        if (is_table && jsStrictEq(sc, ca) && jsStrictEq(ec, ca) && so == 0 && eo >= delGetChildCount(ctx, ca)) {
            const tbl_parent = getPropCStr(ctx, ca, "parentNode");
            defer JS_FreeValue(ctx, tbl_parent);
            if (jsIsObj(tbl_parent) && isNodeEditable(ctx, ca)) {
                const list_t = fbCreateElem(ctx, doc, ce_fn, target_tag);
                const li_t = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(list_t) && jsIsObj(li_t)) {
                    fbInsertBefore(ctx, tbl_parent, list_t, ca);
                    delAppendChild(ctx, li_t, ca);
                    delAppendChild(ctx, list_t, li_t);
                    listMergeWithAdjacentSameTag(ctx, list_t, target_tag, alloc);
                    JS_FreeValue(ctx, li_t);
                    JS_FreeValue(ctx, list_t);
                    listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                    return true;
                }
                JS_FreeValue(ctx, li_t);
                JS_FreeValue(ctx, list_t);
            }
        }
        if (is_table_or_dl && texts.items.len > 0) {
            let cells = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &cells);
            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                let c = getPropCStr(ctx, texts.items[ti], "parentNode");
                let cg: usize = 0;
                while (jsIsObj(c) && !jsStrictEq(c, ca) && cg < 32) : (cg += 1) {
                    if (getPropInt(ctx, c, "nodeType", 0) == 1) {
                        const ct = getNodeTagLower(ctx, c, alloc);
                        const is_c = std.mem.eql(u8, ct, "td") || std.mem.eql(u8, ct, "th") ||
                            std.mem.eql(u8, ct, "dt") || std.mem.eql(u8, ct, "dd");
                        if (ct.len > 0) unsafe { alloc.free(ct); }
                        if (is_c) {
                            let dup = false;
                            let di: usize = 0;
                            while (di < cells.items.len) : (di += 1) {
                                if (jsStrictEq(cells.items[di], c)) {
                                    dup = true;
                                    break;
                                }
                            }
                            if (!dup) cells.push(JS_DupValue(ctx, c)) catch {};
                            break;
                        }
                    }
                    const nc = getPropCStr(ctx, c, "parentNode");
                    JS_FreeValue(ctx, c);
                    c = nc;
                }
                JS_FreeValue(ctx, c);
            }
            if (cells.items.len > 0) {
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    let ckids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &ckids);
                    collectNodeChildren(ctx, cells.items[ci], &ckids);
                    if (ckids.items.len > 0) {
                        listWrapSingleContainerRange(ctx, doc, ce_fn, cells.items[ci], host, 0, ckids.items.len - 1, target_tag, range, sc, ec, so, eo, alloc);
                    }
                }
                listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                return true;
            }
        }
    }

    // Step 3: Check if inside opposite list (<ol> vs <ul>) -> convert selected <li> range
    if (!jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ct = getNodeTagLower(ctx, ca, alloc);
        const ca_is_list = indentIsListTag(ct);
        let ca_is_li = std.mem.eql(u8, ct, "li");
        if (ct.len > 0) unsafe { alloc.free(ct); }
        let src_list = jsNull();
        if (ca_is_list) {
            src_list = JS_DupValue(ctx, ca);
        } else if (ca_is_li) {
            const lp = getPropCStr(ctx, ca, "parentNode");
            if (jsIsObj(lp) && getPropInt(ctx, lp, "nodeType", 0) == 1) {
                const lpt = getNodeTagLower(ctx, lp, alloc);
                if (indentIsListTag(lpt)) src_list = JS_DupValue(ctx, lp);
                if (lpt.len > 0) unsafe { alloc.free(lpt); }
            }
            JS_FreeValue(ctx, lp);
        } else {
            // Check if ca is a block inside an <li> (e.g. <ul><li><div>[foo]</div>bar<li>baz</ul>)
            let up = getPropCStr(ctx, ca, "parentNode");
            let up_g: usize = 0;
            while (jsIsObj(up) && !listIsSectionBoundary(ctx, up, host, alloc) && up_g < 16) : (up_g += 1) {
                if (getPropInt(ctx, up, "nodeType", 0) == 1) {
                    const ut = getNodeTagLower(ctx, up, alloc);
                    const is_li_u = std.mem.eql(u8, ut, "li");
                    if (ut.len > 0) unsafe { alloc.free(ut); }
                    if (is_li_u) {
                        const lp2 = getPropCStr(ctx, up, "parentNode");
                        if (jsIsObj(lp2) && getPropInt(ctx, lp2, "nodeType", 0) == 1) {
                            const lpt2 = getNodeTagLower(ctx, lp2, alloc);
                            if (indentIsListTag(lpt2)) {
                                src_list = JS_DupValue(ctx, lp2);
                                ca_is_li = true;
                            }
                            if (lpt2.len > 0) unsafe { alloc.free(lpt2); }
                        }
                        JS_FreeValue(ctx, lp2);
                        break;
                    }
                }
                const next_u = getPropCStr(ctx, up, "parentNode");
                JS_FreeValue(ctx, up);
                up = next_u;
            }
            JS_FreeValue(ctx, up);
        }
        defer JS_FreeValue(ctx, src_list);
        if (jsIsObj(src_list)) {
            // If src_list is nested inside an outer <li>, normalize the outer list first
            // (e.g. <ul><li>foo<ul><li>[bar]<li>baz</ul><li>quz</ul>)
            const sp_cur = getPropCStr(ctx, src_list, "parentNode");
            if (jsIsObj(sp_cur) && getPropInt(ctx, sp_cur, "nodeType", 0) == 1) {
                const spt = getNodeTagLower(ctx, sp_cur, alloc);
                const sp_is_li = std.mem.eql(u8, spt, "li");
                if (spt.len > 0) unsafe { alloc.free(spt); }
                if (sp_is_li) {
                    const gp_l = getPropCStr(ctx, sp_cur, "parentNode");
                    if (jsIsObj(gp_l) && getPropInt(ctx, gp_l, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp_l, alloc);
                        const gp_is_list = indentIsListTag(gpt);
                        if (gpt.len > 0) unsafe { alloc.free(gpt); }
                        if (gp_is_list) {
                            listNormalizeAllSublists(ctx, doc, ce_fn, gp_l, alloc, 0);
                            listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                        }
                    }
                    JS_FreeValue(ctx, gp_l);
                }
            }
            JS_FreeValue(ctx, sp_cur);

            // If selection spans multiple direct children of src_list (ca_is_list),
            // normalize sublists of src_list so cross-level ranges map cleanly to direct children.
            if (ca_is_list) {
                listNormalizeAllSublists(ctx, doc, ce_fn, src_list, alloc, 0);
                listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
            }

            let lkids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, src_list, &lkids);
            if (lkids.items.len > 0) {
                let lo_l: usize = 0;
                let hi_l: usize = 0;
                let valid_l = false;
                if (jsStrictEq(sc, ec) && jsStrictEq(sc, src_list) && eo > so) {
                    lo_l = @intCast(if (so < 0) @as(i32, 0) else so);
                    hi_l = @intCast(eo - 1);
                    if (hi_l < lkids.items.len && lo_l <= hi_l) valid_l = true;
                } else {
                    const si_l = findDirectChildIndexForJustify(ctx, src_list, lkids.items, sc);
                    let ei_l = findDirectChildIndexForJustify(ctx, src_list, lkids.items, ec);
                    if (ei_l < 0) ei_l = si_l;
                    if (si_l >= 0) {
                        lo_l = @intCast(if (ei_l < si_l) ei_l else si_l);
                        hi_l = @intCast(if (ei_l > si_l) ei_l else si_l);
                        valid_l = true;
                    }
                }
                if (valid_l) {
                    const has_sublist = listConvertItemsRangeToTag(ctx, doc, ce_fn, src_list, lo_l, hi_l, target_tag, sc, ec, style_with_css, alloc);
                    if (has_sublist) {
                        setRangeEndpoints(ctx, range, host, 0, host, 0);
                    } else {
                        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                    }
                    return true;
                }
            }
        }
    }

    // Step 4: Special case <p>[foo]<br>bar</p> -> split <p> around <br> so only first line becomes <ol><li>[foo]</li></ol><p>bar</p>
    if (!jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ct = getNodeTagLower(ctx, ca, alloc);
        const ca_is_p_div = std.mem.eql(u8, ct, "p") || std.mem.eql(u8, ct, "div");
        if (ct.len > 0) unsafe { alloc.free(ct); }
        if (ca_is_p_div) {
            let pkids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &pkids);
            collectNodeChildren(ctx, ca, &pkids);
            const si_p = findDirectChildIndexForJustify(ctx, ca, pkids.items, sc);
            let ei_p = findDirectChildIndexForJustify(ctx, ca, pkids.items, ec);
            if (ei_p < 0) ei_p = si_p;
            if (si_p >= 0 && ei_p >= 0) {
                let lo_p: usize = @intCast(if (ei_p < si_p) ei_p else si_p);
                let hi_p: usize = @intCast(if (ei_p > si_p) ei_p else si_p);
                while (lo_p > 0 && !delIsBrNode(ctx, pkids.items[lo_p - 1], alloc)) : (lo_p -= 1) {}
                while (hi_p + 1 < pkids.items.len && !delIsBrNode(ctx, pkids.items[hi_p + 1], alloc)) : (hi_p += 1) {}
                if (lo_p > 0 || hi_p + 1 < pkids.items.len) {
                    const ca_parent = getPropCStr(ctx, ca, "parentNode");
                    defer JS_FreeValue(ctx, ca_parent);
                    if (jsIsObj(ca_parent)) {
                        const list_el = fbCreateElem(ctx, doc, ce_fn, target_tag);
                        const li = fbCreateElem(ctx, doc, ce_fn, "li");
                        if (jsIsObj(list_el) && jsIsObj(li)) {
                            let m: usize = lo_p;
                            while (m <= hi_p) : (m += 1) {
                                delAppendChild(ctx, li, pkids.items[m]);
                            }
                            if (hi_p + 1 < pkids.items.len && delIsBrNode(ctx, pkids.items[hi_p + 1], alloc)) {
                                delRemoveChild(ctx, ca, pkids.items[hi_p + 1]);
                            }
                            delAppendChild(ctx, list_el, li);
                            if (lo_p == 0) {
                                fbInsertBefore(ctx, ca_parent, list_el, ca);
                            } else {
                                const ca_next = getPropCStr(ctx, ca, "nextSibling");
                                defer JS_FreeValue(ctx, ca_next);
                                fbInsertBefore(ctx, ca_parent, list_el, ca_next);
                            }
                            listMergeWithAdjacentSameTag(ctx, list_el, target_tag, alloc);
                            JS_FreeValue(ctx, li);
                            JS_FreeValue(ctx, list_el);
                            listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                            return true;
                        }
                        JS_FreeValue(ctx, li);
                        JS_FreeValue(ctx, list_el);
                    }
                }
            }
        }
    }

    // Step 5: General block/inline wrapping in <target_tag><li>...</li></target_tag>
    listSplitInlineChildrenAroundBr(ctx, ca, sc, ec, alloc, 0);
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, ca, &kids);
    if (kids.items.len == 0) {
        if (isNodeEditable(ctx, ca) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
            const cat_e = getNodeTagLower(ctx, ca, alloc);
            const ca_e_p = std.mem.eql(u8, cat_e, "p");
            const ca_e_div = std.mem.eql(u8, cat_e, "div");
            if (cat_e.len > 0) unsafe { alloc.free(cat_e); }
            if (jsStrictEq(ca, host) || ca_e_div) {
                const list_e = fbCreateElem(ctx, doc, ce_fn, target_tag);
                const li_e = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(list_e) && jsIsObj(li_e)) {
                    delAppendChild(ctx, list_e, li_e);
                    delAppendChild(ctx, ca, list_e);
                    listMergeWithAdjacentSameTag(ctx, list_e, target_tag, alloc);
                    setRangeEndpoints(ctx, range, li_e, 0, li_e, 0);
                    JS_FreeValue(ctx, li_e);
                    JS_FreeValue(ctx, list_e);
                    return true;
                }
                JS_FreeValue(ctx, li_e);
                JS_FreeValue(ctx, list_e);
            } else if (ca_e_p) {
                const ca_p = getPropCStr(ctx, ca, "parentNode");
                defer JS_FreeValue(ctx, ca_p);
                if (jsIsObj(ca_p)) {
                    const list_e = fbCreateElem(ctx, doc, ce_fn, target_tag);
                    const li_e = fbCreateElem(ctx, doc, ce_fn, "li");
                    if (jsIsObj(list_e) && jsIsObj(li_e)) {
                        listCopyAttrsFromBlockToLi(ctx, ca, li_e, list_e, alloc);
                        const br_e = lbCreateBr(ctx, doc, ce_fn);
                        if (jsIsObj(br_e)) {
                            delAppendChild(ctx, li_e, br_e);
                            JS_FreeValue(ctx, br_e);
                        }
                        delAppendChild(ctx, list_e, li_e);
                        fbInsertBefore(ctx, ca_p, list_e, ca);
                        delRemoveChild(ctx, ca_p, ca);
                        listMergeWithAdjacentSameTag(ctx, list_e, target_tag, alloc);
                        setRangeEndpoints(ctx, range, li_e, 0, li_e, 0);
                        JS_FreeValue(ctx, li_e);
                        JS_FreeValue(ctx, list_e);
                        return true;
                    }
                    JS_FreeValue(ctx, li_e);
                    JS_FreeValue(ctx, list_e);
                }
            }
        }
        return true;
    }

    let lo: usize = 0;
    let hi: usize = 0;
    if (jsStrictEq(sc, ec) && jsStrictEq(sc, ca)) {
        if (eo > so) {
            lo = @intCast(if (so < 0) @as(i32, 0) else so);
            hi = @intCast(eo - 1);
            if (hi >= kids.items.len) hi = kids.items.len - 1;
            if (lo > hi) return true;
        } else {
            const uso: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            if (uso < kids.items.len) {
                lo = uso;
                hi = uso;
            } else if (uso > 0) {
                lo = uso - 1;
                hi = uso - 1;
            }
            if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
                while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
                while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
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
        if (hi > lo && eo == 0 && e_eff >= s_eff && listNodeIsAtStartOfBlock(ctx, ec, eo, kids.items[hi])) {
            hi -= 1;
        } else if (hi > lo && so == 0 && s_eff > e_eff && listNodeIsAtStartOfBlock(ctx, sc, so, kids.items[hi])) {
            hi -= 1;
        }
        if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
            while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
        }
        if (!isBlockNodeForEditing(ctx, kids.items[hi]) && !delIsBrNode(ctx, kids.items[hi], alloc)) {
            while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
        }
    }

    // Promote <p>/<div> if all children are selected
    let work_ca = JS_DupValue(ctx, ca);
    defer JS_FreeValue(ctx, work_ca);
    let pg: usize = 0;
    while (!listIsSectionBoundary(ctx, work_ca, host, alloc) && lo == 0 && hi + 1 == kids.items.len && pg < 16) : (pg += 1) {
        const p = getPropCStr(ctx, work_ca, "parentNode");
        if (!jsIsObj(p) || !isNodeEditable(ctx, work_ca)) {
            JS_FreeValue(ctx, p);
            break;
        }
        let pkids = ManagedVec<JSValue>.init(alloc);
        collectNodeChildren(ctx, p, &pkids);
        const idx = findDirectChildIndexForJustify(ctx, p, pkids.items, work_ca);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, work_ca);
        work_ca = p;
        freeJSValueList(ctx, &kids);
        kids = pkids;
        lo = @intCast(idx);
        hi = @intCast(idx);
    }

    listWrapSingleContainerRange(ctx, doc, ce_fn, work_ca, host, lo, hi, target_tag, range, sc, ec, so, eo, alloc);
    let restored_keep_div = false;
    if (jsStrictEq(sc, ec) && so == eo && getPropInt(ctx, sc, "nodeType", 0) == 1) {
        const sct = getNodeTagLower(ctx, sc, alloc);
        const sc_is_div = std.mem.eql(u8, sct, "div");
        if (sct.len > 0) unsafe { alloc.free(sct); }
        if (sc_is_div) {
            const fc_kd = getPropCStr(ctx, sc, "firstChild");
            const lc_kd = getPropCStr(ctx, sc, "lastChild");
            if (jsIsObj(fc_kd) && jsIsObj(lc_kd) && jsStrictEq(fc_kd, lc_kd) && getPropInt(ctx, fc_kd, "nodeType", 0) == 1) {
                const lt_kd = getNodeTagLower(ctx, fc_kd, alloc);
                const is_tl_kd = std.mem.eql(u8, lt_kd, target_tag);
                if (lt_kd.len > 0) unsafe { alloc.free(lt_kd); }
                if (is_tl_kd) {
                    const li_kd = getPropCStr(ctx, fc_kd, "firstChild");
                    if (jsIsObj(li_kd)) {
                        setRangeEndpoints(ctx, range, li_kd, 0, li_kd, 0);
                        restored_keep_div = true;
                    }
                    JS_FreeValue(ctx, li_kd);
                }
            }
            JS_FreeValue(ctx, fc_kd);
            JS_FreeValue(ctx, lc_kd);
        }
    }
    if (!restored_keep_div && !(jsStrictEq(sc, ec) && jsStrictEq(sc, work_ca))) {
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    }
    return true;
}
