// src/js/impl/editing/editing_insert_html_hr_lb.cp
// W3C Editing insertion commands: insertImage, insertNode, insertHorizontalRule, insertLineBreak, insertHTML

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_GetGlobalObject,
    JS_GetPropertyStr, JS_GetPropertyUint32, JS_IsFunction, JS_SetPropertyStr, jsBool,
    jsIsException, jsIsNull, jsIsUndefined, jsNewString, jsNull, jsToBool, jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    callSetAttribute, collectNodeChildren, collectRangeTextNodes, extractElemInlineColor,
    freeJSValueList, getEditingHost, getNodeTagLower, getNodeTextLen, isAllAsciiWhitespace,
    isBlockNodeForEditing, isNodeEditable, setRangeEndpoints, utf16LenOfUtf8,
    utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import { delMergeBlocks, delPruneEmptyInlineAncestors } from "./editing_delete_helpers.cp";
import {
    callRangeDeleteContents, delAppendChild, delGetChildAt, delGetChildCount, delGetIndexInParent,
    delIsBrNode, delIsVoidLeafTag, delRemoveChild, fbInsertBefore,
    hasFollowingVisibleContentInBlock, hrDeleteSelectionNoMerge, hrFindAncestorCell, hrGetNodeLen,
    ihHasAncestorTag, ipFindLeadingInlineText, lbCreateBr, lbGetWhiteSpaceMode,
    lbIsStyleInlineCandidate, listIsInSubtree, pushInsertUndoEntry, rfCloneShallowWithoutId,
    rfSplitParentAroundNode,
} from "./editing_dom_utils.cp";
import { wrapNodeWithStyleOverride } from "./editing_inline_value.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

fn imgFindOuterDirectChild(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


fn imgPruneEmptyAncestorsUpTo(ctx: *JSContext, start_node: JSValue, stop_host: JSValue) {
    let cur = JS_DupValue(ctx, start_node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, stop_host) && g < 64) : (g += 1) {
        if (delGetChildCount(ctx, cur) > 0) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        delRemoveChild(ctx, p, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
}


fn imgRemoveEmptyTextChildren(ctx: *JSContext, elem: JSValue) {
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) == 3 && getNodeTextLen(ctx, ch) == 0) {
            delRemoveChild(ctx, elem, ch);
        }
    }
}


pub fn performInsertImage(ctx: *JSContext, doc: JSValue, range: JSValue, src_s: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (src_s.len == 0) return false;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc0);
    defer JS_FreeValue(ctx, ec0);
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const host0 = getEditingHost(ctx, sc0);
    defer JS_FreeValue(ctx, host0);
    if (!jsIsObj(host0)) return true;

    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    if (non_collapsed) {
        const start_blk = lbFindNearestBlockInHost(ctx, sc0, host0);
        const end_blk = lbFindNearestBlockInHost(ctx, ec0, host0);
        defer JS_FreeValue(ctx, start_blk);
        defer JS_FreeValue(ctx, end_blk);

        callRangeDeleteContents(ctx, range);

        // Clean up 0-length text node at range start
        const cur_s0 = getPropCStr(ctx, range, "startContainer");
        if (jsIsObj(cur_s0) && getPropInt(ctx, cur_s0, "nodeType", 0) == 3 && getNodeTextLen(ctx, cur_s0) == 0) {
            const p_t = getPropCStr(ctx, cur_s0, "parentNode");
            if (jsIsObj(p_t)) {
                const idx_t = delGetIndexInParent(ctx, cur_s0, p_t);
                delRemoveChild(ctx, p_t, cur_s0);
                setRangeEndpoints(ctx, range, p_t, idx_t, p_t, idx_t);
            }
            JS_FreeValue(ctx, p_t);
        }
        JS_FreeValue(ctx, cur_s0);

        const has_sb = jsIsObj(start_blk) && listIsInSubtree(ctx, host0, start_blk) && lbIsMergeableBlock(ctx, start_blk, alloc);
        const has_eb = jsIsObj(end_blk) && listIsInSubtree(ctx, host0, end_blk) && lbIsMergeableBlock(ctx, end_blk, alloc);

        if (has_sb && has_eb && !jsStrictEq(start_blk, end_blk)) {
            const eb_tag = getNodeTagLower(ctx, end_blk, alloc);
            const eb_color = ihExtractInlineColor(ctx, end_blk, eb_tag, alloc);
            if (eb_tag.len > 0) unsafe { alloc.free(eb_tag); }
            if (col_val := eb_color) {
                ihApplyColorToChildTextNodes(ctx, doc, end_blk, col_val, style_with_css);
                unsafe { alloc.free(col_val); }
            }
            const eb_parent = getPropCStr(ctx, end_blk, "parentNode");
            defer JS_FreeValue(ctx, eb_parent);
            delMergeBlocks(ctx, doc, range, start_blk, end_blk, host0, style_with_css, alloc);
            if (jsIsObj(eb_parent) && !jsStrictEq(eb_parent, host0)) {
                imgPruneEmptyAncestorsUpTo(ctx, eb_parent, host0);
            }
        } else if (!has_sb && has_eb) {
            const eb_tag = getNodeTagLower(ctx, end_blk, alloc);
            const eb_color = ihExtractInlineColor(ctx, end_blk, eb_tag, alloc);
            if (eb_tag.len > 0) unsafe { alloc.free(eb_tag); }
            if (col_val := eb_color) {
                ihApplyColorToChildTextNodes(ctx, doc, end_blk, col_val, style_with_css);
                unsafe { alloc.free(col_val); }
            }
            const outer_end = imgFindOuterDirectChild(ctx, end_blk, host0);
            defer JS_FreeValue(ctx, outer_end);
            if (jsIsObj(outer_end)) {
                let first_line = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &first_line);
                let hit_br = false;
                let hit_blk = false;
                let ekids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &ekids);
                collectNodeChildren(ctx, end_blk, &ekids);
                let ei: usize = 0;
                while (ei < ekids.items.len) : (ei += 1) {
                    const ch = ekids.items[ei];
                    if (delIsBrNode(ctx, ch, alloc)) {
                        delRemoveChild(ctx, end_blk, ch);
                        hit_br = true;
                        break;
                    }
                    if (getPropInt(ctx, ch, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, ch)) {
                        hit_blk = true;
                        break;
                    }
                    first_line.push(JS_DupValue(ctx, ch)) catch {};
                }
                const ins_idx = delGetIndexInParent(ctx, outer_end, host0);
                let fi: usize = 0;
                while (fi < first_line.items.len) : (fi += 1) {
                    fbInsertBefore(ctx, host0, first_line.items[fi], outer_end);
                }
                if (delGetChildCount(ctx, end_blk) == 0) {
                    imgPruneEmptyAncestorsUpTo(ctx, end_blk, host0);
                }
                const outer_removed = !listIsInSubtree(ctx, host0, outer_end);
                if (outer_removed && !hit_br && !hit_blk && first_line.items.len > 0) {
                    const last_moved = first_line.items[first_line.items.len - 1];
                    const after_moved = getPropCStr(ctx, last_moved, "nextSibling");
                    if (jsIsObj(after_moved)) {
                        const ant = getPropInt(ctx, after_moved, "nodeType", 0);
                        const after_is_inline = (ant == 3) || (ant == 1 && !isBlockNodeForEditing(ctx, after_moved));
                        if (after_is_inline) {
                            const br_sep = lbCreateBr(ctx, doc, ce_fn);
                            if (jsIsObj(br_sep)) {
                                fbInsertBefore(ctx, host0, br_sep, after_moved);
                                JS_FreeValue(ctx, br_sep);
                            }
                        }
                    }
                    JS_FreeValue(ctx, after_moved);
                }
                const hcnt = delGetChildCount(ctx, host0);
                const cidx = if (ins_idx < 0) @as(i32, 0) else if (ins_idx > hcnt) hcnt else ins_idx;
                setRangeEndpoints(ctx, range, host0, cidx, host0, cidx);
            }
        } else if (has_sb && !has_eb) {
            const outer_start = imgFindOuterDirectChild(ctx, start_blk, host0);
            defer JS_FreeValue(ctx, outer_start);
            if (jsIsObj(outer_start)) {
                const sb_last = getPropCStr(ctx, start_blk, "lastChild");
                if (delIsBrNode(ctx, sb_last, alloc)) {
                    delRemoveChild(ctx, start_blk, sb_last);
                }
                JS_FreeValue(ctx, sb_last);
                const ins_pos = delGetChildCount(ctx, start_blk);
                let sib = getPropCStr(ctx, outer_start, "nextSibling");
                let guard_s: usize = 0;
                while (jsIsObj(sib) && guard_s < 256) : (guard_s += 1) {
                    if (delIsBrNode(ctx, sib, alloc)) {
                        delRemoveChild(ctx, host0, sib);
                        break;
                    }
                    if (getPropInt(ctx, sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, sib)) {
                        break;
                    }
                    const next_s = getPropCStr(ctx, sib, "nextSibling");
                    delAppendChild(ctx, start_blk, sib);
                    JS_FreeValue(ctx, sib);
                    sib = next_s;
                }
                JS_FreeValue(ctx, sib);
                setRangeEndpoints(ctx, range, start_blk, ins_pos, start_blk, ins_pos);
            }
        }

        lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
    }

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    if (!jsIsObj(cur_sc) || (!isNodeEditable(ctx, cur_sc) && !jsStrictEq(cur_sc, host0))) {
        return true;
    }

    // If range's startContainer is a block node whose sole child is <br> and startOffset == 0, remove <br>
    if (getPropInt(ctx, cur_sc, "nodeType", 0) == 1 && cur_so == 0 &&
        (jsStrictEq(cur_sc, host0) || isBlockNodeForEditing(ctx, cur_sc)) &&
        delGetChildCount(ctx, cur_sc) == 1)
    {
        const only_ch = delGetChildAt(ctx, cur_sc, 0);
        if (delIsBrNode(ctx, only_ch, alloc)) {
            delRemoveChild(ctx, cur_sc, only_ch);
        }
        JS_FreeValue(ctx, only_ch);
    }

    const ij = jsNewString(ctx, "img");
    let ca: [1]JSValue = [ij];
    const img = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, ij);
    if (jsIsException(img)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, img);
    callSetAttribute(ctx, img, "src", src_s);

    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [img];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }

    // Split editable inline ancestors around img so <img> is not nested inside inline wrappers
    let split_guard: usize = 0;
    while (split_guard < 32) : (split_guard += 1) {
        const ip = getPropCStr(ctx, img, "parentNode");
        if (!jsIsObj(ip) || jsStrictEq(ip, host0) || getPropInt(ctx, ip, "nodeType", 0) != 1 ||
            isBlockNodeForEditing(ctx, ip) || !isNodeEditable(ctx, ip))
        {
            JS_FreeValue(ctx, ip);
            break;
        }
        imgRemoveEmptyTextChildren(ctx, ip);
        rfSplitParentAroundNode(ctx, img);
        JS_FreeValue(ctx, ip);
    }

    const final_p = getPropCStr(ctx, img, "parentNode");
    if (jsIsObj(final_p)) {
        const fidx = delGetIndexInParent(ctx, img, final_p);
        setRangeEndpoints(ctx, range, final_p, fidx + 1, final_p, fidx + 1);
    }
    JS_FreeValue(ctx, final_p);
    return true;
}


fn performInsertNodeAtRange(ctx: *JSContext, range: JSValue, new_node: JSValue) {
    callRangeDeleteContents(ctx, range);
    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [new_node];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }
    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
    const col = getPropCStr(ctx, range, "collapse");
    defer JS_FreeValue(ctx, sa_fn);
    defer JS_FreeValue(ctx, col);
    if (JS_IsFunction(ctx, sa_fn)) {
        let a: [1]JSValue = [new_node];
        const r = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
    if (JS_IsFunction(ctx, col)) {
        let a: [1]JSValue = [jsBool(true)];
        const r = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}


fn hrIsDisallowedParentTag(tag: []const u8): bool {
    if (std.mem.eql(u8, tag, "p")) return true;
    if (std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6")) return true;
    if (std.mem.eql(u8, tag, "hgroup") || std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "listing") || std.mem.eql(u8, tag, "xmp")) return true;
    if (std.mem.eql(u8, tag, "script") || std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "plaintext")) return true;
    if (std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "dl")) return true;
    if (std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "tr") || std.mem.eql(u8, tag, "colgroup")) return true;
    if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "blink") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "label") || std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "marquee") ||
        std.mem.eql(u8, tag, "nobr") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "rp") ||
        std.mem.eql(u8, tag, "rt") || std.mem.eql(u8, tag, "ruby") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var")) return true;
    return false;
}


fn hrFixDisallowedAncestors(ctx: *JSContext, hr: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    let guard: usize = 0;
    while (guard < 64) : (guard += 1) {
        const parent = getPropCStr(ctx, hr, "parentNode");
        if (!jsIsObj(parent) || jsStrictEq(parent, host)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        if (getPropInt(ctx, parent, "nodeType", 0) != 1 || !isNodeEditable(ctx, parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const disallowed = hrIsDisallowedParentTag(ptag);
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (!disallowed) {
            JS_FreeValue(ctx, parent);
            break;
        }

        const gp = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(gp)) {
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }

        let pkids = ManagedVec<JSValue>.init(alloc);
        collectNodeChildren(ctx, parent, &pkids);
        const idx = delGetIndexInParent(ctx, hr, parent);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }
        const uidx: usize = @intCast(idx);
        const p_next = getPropCStr(ctx, parent, "nextSibling");

        if (uidx == 0) {
            fbInsertBefore(ctx, gp, hr, parent);
        } else if (uidx + 1 >= pkids.items.len) {
            fbInsertBefore(ctx, gp, hr, p_next);
        } else {
            const right_clone = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(right_clone)) {
                let k: usize = uidx + 1;
                while (k < pkids.items.len) : (k += 1) {
                    delAppendChild(ctx, right_clone, pkids.items[k]);
                }
                fbInsertBefore(ctx, gp, hr, p_next);
                fbInsertBefore(ctx, gp, right_clone, p_next);
                JS_FreeValue(ctx, right_clone);
            } else {
                fbInsertBefore(ctx, gp, hr, p_next);
            }
        }

        // Remove parent if it became completely empty
        const p_fc = getPropCStr(ctx, parent, "firstChild");
        const p_empty = !jsIsObj(p_fc);
        JS_FreeValue(ctx, p_fc);
        if (p_empty) delRemoveChild(ctx, gp, parent);

        JS_FreeValue(ctx, p_next);
        freeJSValueList(ctx, &pkids);
        JS_FreeValue(ctx, gp);
        JS_FreeValue(ctx, parent);
    }
}


pub fn performInsertHorizontalRule(ctx: *JSContext, doc: JSValue, range: JSValue, ce_fn: JSValue, alloc: std.mem.Allocator): bool {
    let sc = getPropCStr(ctx, range, "startContainer");
    let ec = getPropCStr(ctx, range, "endContainer");
    let so = getPropInt(ctx, range, "startOffset", 0);
    let eo = getPropInt(ctx, range, "endOffset", 0);
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return true;
    }

    // Expand start/end endpoints outward within editing host
    let eg1: usize = 0;
    while (so == 0 && !jsStrictEq(sc, host) && eg1 < 64) : (eg1 += 1) {
        const p = getPropCStr(ctx, sc, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const idx = delGetIndexInParent(ctx, sc, p);
        if (idx < 0) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, sc);
        sc = p;
        so = idx;
    }
    let eg2: usize = 0;
    while (eo == hrGetNodeLen(ctx, ec) && !jsStrictEq(ec, host) && eg2 < 64) : (eg2 += 1) {
        const p = getPropCStr(ctx, ec, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const idx = delGetIndexInParent(ctx, ec, p);
        if (idx < 0) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ec);
        ec = p;
        eo = idx + 1;
    }
    setRangeEndpoints(ctx, range, sc, so, ec, eo);
    JS_FreeValue(ctx, sc);
    JS_FreeValue(ctx, ec);

    // Delete selection without block merging
    hrDeleteSelectionNoMerge(ctx, range, host, alloc);

    // Re-read collapsed endpoint
    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    if (!jsIsObj(cur_sc)) return true;
    if (!isNodeEditable(ctx, cur_sc) && !jsStrictEq(cur_sc, host)) return true;

    // Normalize collapsed text node boundaries (offset 0 or offset == len)
    if (getPropInt(ctx, cur_sc, "nodeType", 0) == 3) {
        const tlen = getNodeTextLen(ctx, cur_sc);
        if (cur_so == 0 || cur_so >= tlen) {
            const tp = getPropCStr(ctx, cur_sc, "parentNode");
            if (jsIsObj(tp)) {
                const tidx = delGetIndexInParent(ctx, cur_sc, tp);
                if (tidx >= 0) {
                    const noff = if (cur_so == 0) tidx else tidx + 1;
                    setRangeEndpoints(ctx, range, tp, noff, tp, noff);
                }
            }
            JS_FreeValue(ctx, tp);
        }
    }

    const hj = jsNewString(ctx, "hr");
    let ca: [1]JSValue = [hj];
    const hr = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, hj);
    if (jsIsException(hr)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, hr);

    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [hr];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }

    hrFixDisallowedAncestors(ctx, hr, host, alloc);

    const hr_p = getPropCStr(ctx, hr, "parentNode");
    if (jsIsObj(hr_p)) {
        const hidx = delGetIndexInParent(ctx, hr, hr_p);
        if (hidx >= 0) {
            setRangeEndpoints(ctx, range, hr_p, hidx + 1, hr_p, hidx + 1);
        }
    }
    JS_FreeValue(ctx, hr_p);
    return true;
}


fn lbIsRawTextTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "xmp") || std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "title") || std.mem.eql(u8, tag, "noscript") ||
        std.mem.eql(u8, tag, "plaintext");
}


fn lbIsTableContainerTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr");
}


fn lbIsTableContainerNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return lbIsTableContainerTag(tag);
}


fn lbHasRawTextAncestor(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const raw = lbIsRawTextTag(tag);
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (raw) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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

// 0 = normal/nowrap, 1 = pre/pre-wrap/break-spaces, 2 = pre-line


fn lbIsInFlexOrGridPre(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    const ws_mode = lbGetWhiteSpaceMode(ctx, node, alloc);
    if (ws_mode == 0) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const st_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st_obj)) {
                const dv = getPropCStr(ctx, st_obj, "display");
                if (ds := valueToLowerSlice(ctx, dv, alloc)) {
                    const tr = std.mem.trim(u8, ds, " \t\r\n");
                    const is_fg = std.mem.eql(u8, tr, "flex") || std.mem.eql(u8, tr, "inline-flex") ||
                        std.mem.eql(u8, tr, "grid") || std.mem.eql(u8, tr, "inline-grid");
                    unsafe { alloc.free(ds); }
                    JS_FreeValue(ctx, dv);
                    JS_FreeValue(ctx, st_obj);
                    if (is_fg) {
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                } else {
                    JS_FreeValue(ctx, dv);
                    JS_FreeValue(ctx, st_obj);
                }
            } else {
                JS_FreeValue(ctx, st_obj);
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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


fn lbFindNearestBlockInHost(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, cur)) {
            return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


fn lbIsEmptyInlineElemDepth(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 16) return false;
    if (jsIsObj(host) && jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (isBlockNodeForEditing(ctx, node)) return false;
    if (delIsVoidLeafTag(ctx, node, alloc)) return false;
    if (!isNodeEditable(ctx, node)) return false;
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, ch) > 0) return false;
        } else if (nt == 1) {
            if (!lbIsEmptyInlineElemDepth(ctx, ch, host, alloc, depth + 1)) return false;
        } else {
            return false;
        }
    }
    return true;
}


fn lbIsEmptyInlineElem(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    return lbIsEmptyInlineElemDepth(ctx, node, host, alloc, 0);
}


fn lbPruneEmptyInlinesAroundRange(ctx: *JSContext, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    // First remove empty text node if range is collapsed inside one
    const sc0 = getPropCStr(ctx, range, "startContainer");
    if (jsIsObj(sc0) && getPropInt(ctx, sc0, "nodeType", 0) == 3 && getNodeTextLen(ctx, sc0) == 0) {
        const p0 = getPropCStr(ctx, sc0, "parentNode");
        if (jsIsObj(p0)) {
            const idx0 = delGetIndexInParent(ctx, sc0, p0);
            delRemoveChild(ctx, p0, sc0);
            setRangeEndpoints(ctx, range, p0, idx0, p0, idx0);
        }
        JS_FreeValue(ctx, p0);
    }
    JS_FreeValue(ctx, sc0);

    let pass: usize = 0;
    while (pass < 16) : (pass += 1) {
        const sc = getPropCStr(ctx, range, "startContainer");
        const so = getPropInt(ctx, range, "startOffset", 0);
        if (!jsIsObj(sc)) {
            JS_FreeValue(ctx, sc);
            break;
        }
        const sc_nt = getPropInt(ctx, sc, "nodeType", 0);
        if (sc_nt == 3) {
            let removed_adj = false;
            const p_t = getPropCStr(ctx, sc, "parentNode");
            if (jsIsObj(p_t)) {
                if (so == 0) {
                    const ps = getPropCStr(ctx, sc, "previousSibling");
                    if (lbIsEmptyInlineElem(ctx, ps, host, alloc)) {
                        delRemoveChild(ctx, p_t, ps);
                        removed_adj = true;
                    }
                    JS_FreeValue(ctx, ps);
                } else if (so >= getNodeTextLen(ctx, sc)) {
                    const ns = getPropCStr(ctx, sc, "nextSibling");
                    if (lbIsEmptyInlineElem(ctx, ns, host, alloc)) {
                        delRemoveChild(ctx, p_t, ns);
                        removed_adj = true;
                    }
                    JS_FreeValue(ctx, ns);
                }
            }
            JS_FreeValue(ctx, p_t);
            JS_FreeValue(ctx, sc);
            if (!removed_adj) break;
            continue;
        }
        if (sc_nt != 1) {
            JS_FreeValue(ctx, sc);
            break;
        }
        let changed = false;
        let kids = ManagedVec<JSValue>.init(alloc);
        collectNodeChildren(ctx, sc, &kids);
        if (so >= 0) {
            const uso: usize = @intCast(so);
            if (uso < kids.items.len && lbIsEmptyInlineElem(ctx, kids.items[uso], host, alloc)) {
                delRemoveChild(ctx, sc, kids.items[uso]);
                changed = true;
            } else if (uso > 0 && uso - 1 < kids.items.len && lbIsEmptyInlineElem(ctx, kids.items[uso - 1], host, alloc)) {
                delRemoveChild(ctx, sc, kids.items[uso - 1]);
                setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                changed = true;
            }
        }
        freeJSValueList(ctx, &kids);
        if (!changed && lbIsEmptyInlineElem(ctx, sc, host, alloc)) {
            let skids = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &skids);
            collectNodeChildren(ctx, sc, &skids);
            let ski: usize = 0;
            while (ski < skids.items.len) : (ski += 1) {
                delRemoveChild(ctx, sc, skids.items[ski]);
            }
            delPruneEmptyInlineAncestors(ctx, range, sc, host);
            JS_FreeValue(ctx, sc);
            changed = true;
            continue;
        }
        JS_FreeValue(ctx, sc);
        if (!changed) break;
    }
}


fn lbIsMergeableBlock(ctx: *JSContext, blk: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(blk) || getPropInt(ctx, blk, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, blk, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (lbIsTableContainerTag(tag)) return false;
    if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "dl"))
    {
        return false;
    }
    return true;
}


pub fn performInsertLineBreak(ctx: *JSContext, doc: JSValue, range: JSValue, st: JSValue, alloc: std.mem.Allocator): bool {
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc0);
    defer JS_FreeValue(ctx, ec0);
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const host0 = getEditingHost(ctx, sc0);
    defer JS_FreeValue(ctx, host0);

    if (lbHasRawTextAncestor(ctx, sc0, host0, alloc)) return true;

    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    if (non_collapsed) {
        const sc_cell = hrFindAncestorCell(ctx, sc0, host0, alloc);
        const ec_cell = hrFindAncestorCell(ctx, ec0, host0, alloc);
        defer JS_FreeValue(ctx, sc_cell);
        defer JS_FreeValue(ctx, ec_cell);
        const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);
        const is_tbl_sel = diff_cells || lbIsTableContainerNode(ctx, sc0, alloc) || lbIsTableContainerNode(ctx, ec0, alloc);

        if (is_tbl_sel) {
            const sc0_parent = getPropCStr(ctx, sc0, "parentNode");
            defer JS_FreeValue(ctx, sc0_parent);
            const sc0_idx = if (jsIsObj(sc0_parent)) delGetIndexInParent(ctx, sc0, sc0_parent) else @as(i32, 0);

            let texts = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &texts);
            collectRangeTextNodes(ctx, range, &texts);

            let affected_cells = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &affected_cells);

            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                const tn = texts.items[ti];
                if (!isNodeEditable(ctx, tn)) continue;
                const t_cell = hrFindAncestorCell(ctx, tn, host0, alloc);
                if (jsIsObj(t_cell)) {
                    let seen = false;
                    let ci: usize = 0;
                    while (ci < affected_cells.items.len) : (ci += 1) {
                        if (jsStrictEq(affected_cells.items[ci], t_cell)) {
                            seen = true;
                            break;
                        }
                    }
                    if (!seen) {
                        affected_cells.push(JS_DupValue(ctx, t_cell)) catch {};
                    }
                }
                JS_FreeValue(ctx, t_cell);

                const is_s = jsStrictEq(tn, sc0);
                const is_e = jsStrictEq(tn, ec0);
                if (is_s || is_e) {
                    const data_v = getPropCStr(ctx, tn, "data");
                    let full_s: []u8 = [];
                    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
                    }
                    JS_FreeValue(ctx, data_v);
                    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

                    const tlen = utf16LenOfUtf8(full_s);
                    let keep_prefix_end: i32 = if (is_s) so0 else 0;
                    let keep_suffix_start: i32 = if (is_e) eo0 else tlen;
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

            // Fill empty affected cells (except sc_cell which will receive <br>) with placeholder <br>
            let aci: usize = 0;
            while (aci < affected_cells.items.len) : (aci += 1) {
                const cell = affected_cells.items[aci];
                if (jsIsObj(sc_cell) && jsStrictEq(cell, sc_cell)) continue;
                if (delGetChildCount(ctx, cell) == 0) {
                    const ph = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(ph)) {
                        delAppendChild(ctx, cell, ph);
                        JS_FreeValue(ctx, ph);
                    }
                }
            }

            if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host0, sc_cell)) {
                if (listIsInSubtree(ctx, host0, sc0)) {
                    const clen = hrGetNodeLen(ctx, sc0);
                    const cso = if (so0 > clen) clen else so0;
                    setRangeEndpoints(ctx, range, sc0, cso, sc0, cso);
                } else {
                    setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
                }
            } else if (!lbIsTableContainerNode(ctx, sc0, alloc)) {
                if (listIsInSubtree(ctx, host0, sc0)) {
                    const clen = hrGetNodeLen(ctx, sc0);
                    const cso = if (so0 > clen) clen else so0;
                    setRangeEndpoints(ctx, range, sc0, cso, sc0, cso);
                } else if (jsIsObj(sc0_parent) && listIsInSubtree(ctx, host0, sc0_parent) && !lbIsTableContainerNode(ctx, sc0_parent, alloc)) {
                    const pcnt = delGetChildCount(ctx, sc0_parent);
                    const cidx = if (sc0_idx > pcnt) pcnt else if (sc0_idx < 0) @as(i32, 0) else sc0_idx;
                    setRangeEndpoints(ctx, range, sc0_parent, cidx, sc0_parent, cidx);
                } else {
                    return true;
                }
            } else {
                // Selection started on table/tbody/tr outside any cell: do not insert <br> into table container
                return true;
            }
        } else {
            const start_blk = lbFindNearestBlockInHost(ctx, sc0, host0);
            const end_blk = lbFindNearestBlockInHost(ctx, ec0, host0);
            defer JS_FreeValue(ctx, start_blk);
            defer JS_FreeValue(ctx, end_blk);

            let keep_inline = jsNull();
            let keep_inline_orig = jsNull();
            let keep_inline_clone = jsNull();
            defer JS_FreeValue(ctx, keep_inline);
            defer JS_FreeValue(ctx, keep_inline_orig);
            defer JS_FreeValue(ctx, keep_inline_clone);

            const sc0_nt = getPropInt(ctx, sc0, "nodeType", 0);
            if (sc0_nt == 3) {
                const p_sc0 = getPropCStr(ctx, sc0, "parentNode");
                if (lbIsStyleInlineCandidate(ctx, p_sc0, host0, alloc)) {
                    keep_inline = JS_DupValue(ctx, p_sc0);
                }
                JS_FreeValue(ctx, p_sc0);
            } else if (sc0_nt == 1) {
                if (lbIsStyleInlineCandidate(ctx, sc0, host0, alloc)) {
                    keep_inline = JS_DupValue(ctx, sc0);
                } else if (so0 == 0) {
                    const cand_ch = delGetChildAt(ctx, sc0, so0);
                    if (lbIsStyleInlineCandidate(ctx, cand_ch, host0, alloc) && !lbIsEmptyInlineElem(ctx, cand_ch, host0, alloc)) {
                        keep_inline_orig = JS_DupValue(ctx, cand_ch);
                        keep_inline_clone = rfCloneShallowWithoutId(ctx, cand_ch);
                    }
                    JS_FreeValue(ctx, cand_ch);
                }
            }

            callRangeDeleteContents(ctx, range);

            // Merge blocks if selection spanned two distinct non-table blocks
            if (jsIsObj(start_blk) && jsIsObj(end_blk) && !jsStrictEq(start_blk, end_blk) &&
                listIsInSubtree(ctx, host0, start_blk) && listIsInSubtree(ctx, host0, end_blk) &&
                lbIsMergeableBlock(ctx, start_blk, alloc) && lbIsMergeableBlock(ctx, end_blk, alloc))
            {
                const swc_lb_v = getPropCStr(ctx, st, "styleWithCSS");
                const swc_lb = jsToBool(ctx, swc_lb_v);
                JS_FreeValue(ctx, swc_lb_v);
                delMergeBlocks(ctx, doc, range, start_blk, end_blk, host0, swc_lb, alloc);
            }

            // Clean up empty text node at range start
            const cur_s0 = getPropCStr(ctx, range, "startContainer");
            if (jsIsObj(cur_s0) && getPropInt(ctx, cur_s0, "nodeType", 0) == 3 && getNodeTextLen(ctx, cur_s0) == 0) {
                const p_t = getPropCStr(ctx, cur_s0, "parentNode");
                if (jsIsObj(p_t)) {
                    const idx_t = delGetIndexInParent(ctx, cur_s0, p_t);
                    delRemoveChild(ctx, p_t, cur_s0);
                    setRangeEndpoints(ctx, range, p_t, idx_t, p_t, idx_t);
                }
                JS_FreeValue(ctx, p_t);
            }
            JS_FreeValue(ctx, cur_s0);

            if (jsIsObj(keep_inline) && listIsInSubtree(ctx, host0, keep_inline)) {
                // Prune any empty inline element immediately following keep_inline
                let nxt = getPropCStr(ctx, keep_inline, "nextSibling");
                let guard_n: usize = 0;
                while (jsIsObj(nxt) && guard_n < 16) : (guard_n += 1) {
                    if (lbIsEmptyInlineElem(ctx, nxt, host0, alloc)) {
                        const nxt2 = getPropCStr(ctx, nxt, "nextSibling");
                        const kp = getPropCStr(ctx, keep_inline, "parentNode");
                        if (jsIsObj(kp)) delRemoveChild(ctx, kp, nxt);
                        JS_FreeValue(ctx, kp);
                        JS_FreeValue(ctx, nxt);
                        nxt = nxt2;
                    } else {
                        break;
                    }
                }
                JS_FreeValue(ctx, nxt);

                if (lbIsEmptyInlineElem(ctx, keep_inline, host0, alloc)) {
                    let kkids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &kkids);
                    collectNodeChildren(ctx, keep_inline, &kkids);
                    let kki: usize = 0;
                    while (kki < kkids.items.len) : (kki += 1) {
                        delRemoveChild(ctx, keep_inline, kkids.items[kki]);
                    }
                    setRangeEndpoints(ctx, range, keep_inline, 0, keep_inline, 0);
                }
            } else if (jsIsObj(keep_inline_clone) && !listIsInSubtree(ctx, host0, keep_inline_orig)) {
                lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
                performInsertNodeAtRange(ctx, range, keep_inline_clone);
                setRangeEndpoints(ctx, range, keep_inline_clone, 0, keep_inline_clone, 0);
            } else {
                lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
            }
        }
    }

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    const host_lb = getEditingHost(ctx, cur_sc);
    defer JS_FreeValue(ctx, host_lb);

    // Handle white-space: pre* inside display: flex/inline-flex/grid/inline-grid -> insert "\n"
    if (lbIsInFlexOrGridPre(ctx, cur_sc, host_lb, alloc)) {
        const sc_nt_fg = getPropInt(ctx, cur_sc, "nodeType", 0);
        if (sc_nt_fg == 3) {
            const data_v = getPropCStr(ctx, cur_sc, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
            const flen = utf16LenOfUtf8(full_s);
            const c_so = if (cur_so < 0) @as(i32, 0) else if (cur_so > flen) flen else cur_so;
            const byte_off = utf16OffsetToUtf8Byte(full_s, c_so);
            let nbuf = OwnedBytes.init(alloc);
            defer nbuf.deinit();
            nbuf.appendSlice(full_s[0..byte_off]) catch return false;
            nbuf.appendByte('\n') catch return false;
            nbuf.appendSlice(full_s[byte_off..full_s.len]) catch return false;
            unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, nbuf.items)); }
            if (c_so >= flen && !hasFollowingVisibleContentInBlock(ctx, cur_sc, host_lb)) {
                const p_fg = getPropCStr(ctx, cur_sc, "parentNode");
                if (jsIsObj(p_fg)) {
                    const br_fg = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br_fg)) {
                        const ns_fg = getPropCStr(ctx, cur_sc, "nextSibling");
                        fbInsertBefore(ctx, p_fg, br_fg, ns_fg);
                        JS_FreeValue(ctx, ns_fg);
                        JS_FreeValue(ctx, br_fg);
                    }
                }
                JS_FreeValue(ctx, p_fg);
            }
            setRangeEndpoints(ctx, range, cur_sc, c_so + 1, cur_sc, c_so + 1);
            return true;
        }
    }

    let parent_lb = jsNull();
    let next_sib_lb = jsNull();
    const sc_nt = getPropInt(ctx, cur_sc, "nodeType", 0);
    if (sc_nt == 3) {
        parent_lb = getPropCStr(ctx, cur_sc, "parentNode");
        const data_v = getPropCStr(ctx, cur_sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
        const flen = utf16LenOfUtf8(full_s);
        if (cur_so <= 0) {
            next_sib_lb = JS_DupValue(ctx, cur_sc);
        } else if (cur_so >= flen) {
            next_sib_lb = getPropCStr(ctx, cur_sc, "nextSibling");
        } else if (jsIsObj(parent_lb) && JS_IsFunction(ctx, ct_fn)) {
            const byte_off = utf16OffsetToUtf8Byte(full_s, cur_so);
            const prefix = full_s[0..byte_off];
            const suffix = full_s[byte_off..full_s.len];
            unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, prefix)); }
            const sj = jsNewString(ctx, suffix);
            let sa: [1]JSValue = [sj];
            const after_t = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
            JS_FreeValue(ctx, sj);
            if (!jsIsException(after_t)) {
                const old_next = getPropCStr(ctx, cur_sc, "nextSibling");
                const ins_p = getPropCStr(ctx, parent_lb, "insertBefore");
                if (JS_IsFunction(ctx, ins_p)) {
                    let ia: [2]JSValue = [after_t, old_next];
                    const ir = unsafe { JS_Call(ctx, ins_p, parent_lb, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                }
                JS_FreeValue(ctx, ins_p);
                JS_FreeValue(ctx, old_next);
                next_sib_lb = after_t;
            } else {
                * = JS_GetException(ctx);
                next_sib_lb = getPropCStr(ctx, cur_sc, "nextSibling");
            }
        }
    } else if (sc_nt == 1) {
        parent_lb = JS_DupValue(ctx, cur_sc);
        const cn = getPropCStr(ctx, cur_sc, "childNodes");
        if (jsIsObj(cn)) {
            const clen = getPropInt(ctx, cn, "length", 0);
            if (cur_so >= 0 && cur_so < clen) {
                next_sib_lb = unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(cur_so))) };
            }
        }
        JS_FreeValue(ctx, cn);
    }
    defer JS_FreeValue(ctx, parent_lb);
    defer JS_FreeValue(ctx, next_sib_lb);

    if (jsIsObj(parent_lb)) {
        const ins_fn = getPropCStr(ctx, parent_lb, "insertBefore");
        defer JS_FreeValue(ctx, ins_fn);
        if (JS_IsFunction(ctx, ins_fn)) {
            const br1 = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br1)) {
                defer JS_FreeValue(ctx, br1);
                let ia1: [2]JSValue = [br1, next_sib_lb];
                const ir1 = unsafe { JS_Call(ctx, ins_fn, parent_lb, 2, @ptrCast(&ia1[0])) };
                if (jsIsException(ir1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir1);

                // Canonicalize collapsible ASCII spaces around br1 when white-space is normal
                const ws_lb = lbGetWhiteSpaceMode(ctx, parent_lb, alloc);
                if (ws_lb == 0) {
                    const prev_s = getPropCStr(ctx, br1, "previousSibling");
                    if (jsIsObj(prev_s) && getPropInt(ctx, prev_s, "nodeType", 0) == 3) {
                        const dv = getPropCStr(ctx, prev_s, "data");
                        let ps: []u8 = [];
                        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
                            if (s := valueToSlice(ctx, dv, alloc)) ps = s;
                        }
                        JS_FreeValue(ctx, dv);
                        defer if (ps.len > 0) unsafe { alloc.free(ps); }
                        let end_i = ps.len;
                        while (end_i > 0 && ps[end_i - 1] == ' ') : (end_i -= 1) {}
                        if (end_i == 0 && ps.len > 0) {
                            delRemoveChild(ctx, parent_lb, prev_s);
                        } else if (end_i < ps.len) {
                            unsafe { * = JS_SetPropertyStr(ctx, prev_s, "data", jsNewString(ctx, ps[0..end_i])); }
                        }
                    }
                    JS_FreeValue(ctx, prev_s);

                    const next_s = getPropCStr(ctx, br1, "nextSibling");
                    if (jsIsObj(next_s) && getPropInt(ctx, next_s, "nodeType", 0) == 3) {
                        const dv2 = getPropCStr(ctx, next_s, "data");
                        let ns_str: []u8 = [];
                        if (!jsIsUndefined(dv2) && !jsIsNull(dv2)) {
                            if (s := valueToSlice(ctx, dv2, alloc)) ns_str = s;
                        }
                        JS_FreeValue(ctx, dv2);
                        defer if (ns_str.len > 0) unsafe { alloc.free(ns_str); }

                        let all_spaces = ns_str.len > 0;
                        let si: usize = 0;
                        while (si < ns_str.len) : (si += 1) {
                            if (ns_str[si] != ' ') {
                                all_spaces = false;
                                break;
                            }
                        }
                        if (all_spaces && !hasFollowingVisibleContentInBlock(ctx, next_s, host_lb)) {
                            const updated_next = getPropCStr(ctx, next_s, "nextSibling");
                            delRemoveChild(ctx, parent_lb, next_s);
                            JS_FreeValue(ctx, next_sib_lb);
                            next_sib_lb = updated_next;
                        } else if (ns_str.len >= 2 && ns_str[0] == ' ' && ns_str[1] != ' ') {
                            const prev_after = getPropCStr(ctx, br1, "previousSibling");
                            const prev_is_elem = jsIsObj(prev_after) && getPropInt(ctx, prev_after, "nodeType", 0) == 1;
                            JS_FreeValue(ctx, prev_after);
                            if (prev_is_elem) {
                                let nb = OwnedBytes.init(alloc);
                                defer nb.deinit();
                                nb.appendSlice("\xc2\xa0") catch {};
                                nb.appendSlice(ns_str[1..ns_str.len]) catch {};
                                unsafe { * = JS_SetPropertyStr(ctx, next_s, "data", jsNewString(ctx, nb.items)); }
                            }
                        }
                    }
                    JS_FreeValue(ctx, next_s);
                }

                let inserted_buf: [2]JSValue = [br1, jsUndefined()];
                let inserted_cnt: usize = 1;
                if (!hasFollowingVisibleContentInBlock(ctx, br1, host_lb)) {
                    const br2 = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br2)) {
                        const after_br1 = getPropCStr(ctx, br1, "nextSibling");
                        let ia2: [2]JSValue = [br2, after_br1];
                        const ir2 = unsafe { JS_Call(ctx, ins_fn, parent_lb, 2, @ptrCast(&ia2[0])) };
                        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                        JS_FreeValue(ctx, after_br1);
                        inserted_buf[1] = br2;
                        inserted_cnt = 2;
                    }
                }
                pushInsertUndoEntry(ctx, st, parent_lb, inserted_buf[0..inserted_cnt], next_sib_lb);
                if (inserted_cnt == 2) JS_FreeValue(ctx, inserted_buf[1]);

                const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                const col_fn = getPropCStr(ctx, range, "collapse");
                if (JS_IsFunction(ctx, sa_fn)) {
                    let saa: [1]JSValue = [br1];
                    const sar = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&saa[0])) };
                    if (jsIsException(sar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sar);
                }
                if (JS_IsFunction(ctx, col_fn)) {
                    let ca_c: [1]JSValue = [jsBool(true)];
                    const cr = unsafe { JS_Call(ctx, col_fn, range, 1, @ptrCast(&ca_c[0])) };
                    if (jsIsException(cr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, cr);
                }
                JS_FreeValue(ctx, sa_fn);
                JS_FreeValue(ctx, col_fn);
                if (non_collapsed) {
                    const ns_br = getPropCStr(ctx, br1, "nextSibling");
                    if (jsIsObj(ns_br) && getPropInt(ctx, ns_br, "nodeType", 0) == 1) {
                        const lead_lb = ipFindLeadingInlineText(ctx, ns_br, host_lb, alloc);
                        if (jsIsObj(lead_lb)) {
                            setRangeEndpoints(ctx, range, lead_lb, 0, lead_lb, 0);
                            JS_FreeValue(ctx, lead_lb);
                        }
                    }
                    JS_FreeValue(ctx, ns_br);
                }
                return true;
            }
        }
    }
    return false;
}


fn ihIsHeadingTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6");
}


fn ihIsInlineTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "blink") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "label") || std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "marquee") ||
        std.mem.eql(u8, tag, "nobr") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "rp") ||
        std.mem.eql(u8, tag, "rt") || std.mem.eql(u8, tag, "ruby") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var");
}


fn ihIsBlockChildTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "p") || std.mem.eql(u8, tag, "div") || ihIsHeadingTag(tag) ||
        std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "address");
}


fn ihIsDisallowedParentForChild(parent_tag: []const u8, child_tag: []const u8): bool {
    if (std.mem.eql(u8, child_tag, "hr")) return hrIsDisallowedParentTag(parent_tag);
    if (std.mem.eql(u8, child_tag, "a")) return std.mem.eql(u8, parent_tag, "a");
    if (std.mem.eql(u8, child_tag, "nobr")) return std.mem.eql(u8, parent_tag, "nobr");
    if (std.mem.eql(u8, child_tag, "li")) return std.mem.eql(u8, parent_tag, "li");
    if (std.mem.eql(u8, child_tag, "dt") || std.mem.eql(u8, child_tag, "dd")) {
        return std.mem.eql(u8, parent_tag, "dt") || std.mem.eql(u8, parent_tag, "dd");
    }
    if (ihIsBlockChildTag(child_tag)) {
        if (std.mem.eql(u8, parent_tag, "p") || ihIsHeadingTag(parent_tag) || ihIsInlineTag(parent_tag)) return true;
        if (std.mem.eql(u8, parent_tag, "ol") || std.mem.eql(u8, parent_tag, "ul") || std.mem.eql(u8, parent_tag, "dir")) return true;
    }
    return false;
}


fn ihExtractInlineColor(ctx: *JSContext, elem: JSValue, tag: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    return extractElemInlineColor(ctx, elem, tag, alloc);
}

fn ihApplyColorToChildTextNodes(ctx: *JSContext, doc: JSValue, elem: JSValue, color_val: []const u8, style_with_css: bool) {
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, ch) > 0) {
                wrapNodeWithStyleOverride(ctx, doc, ch, "forecolor", color_val, style_with_css);
            }
        } else if (nt == 1 && !isBlockNodeForEditing(ctx, ch)) {
            wrapNodeWithStyleOverride(ctx, doc, ch, "forecolor", color_val, style_with_css);
        }
    }
}


fn ihFixDisallowedAncestors(ctx: *JSContext, doc: JSValue, node: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const ctag = getNodeTagLower(ctx, node, alloc);
    defer if (ctag.len > 0) unsafe { alloc.free(ctag); }
    if (ctag.len == 0) return;

    let guard: usize = 0;
    while (guard < 64) : (guard += 1) {
        const parent = getPropCStr(ctx, node, "parentNode");
        if (!jsIsObj(parent) || (jsIsObj(host) && jsStrictEq(parent, host))) {
            JS_FreeValue(ctx, parent);
            break;
        }
        if (getPropInt(ctx, parent, "nodeType", 0) != 1 || !isNodeEditable(ctx, parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const disallowed = ihIsDisallowedParentForChild(ptag, ctag);
        if (!disallowed) {
            if (ptag.len > 0) unsafe { alloc.free(ptag); }
            JS_FreeValue(ctx, parent);
            break;
        }

        const gp = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(gp)) {
            if (ptag.len > 0) unsafe { alloc.free(ptag); }
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }

        // Propagate inline color from split <font color> / <span style=color> into block child
        if (ihIsBlockChildTag(ctag) && (std.mem.eql(u8, ptag, "font") || std.mem.eql(u8, ptag, "span"))) {
            if (col_val := ihExtractInlineColor(ctx, parent, ptag, alloc)) {
                ihApplyColorToChildTextNodes(ctx, doc, node, col_val, style_with_css);
                unsafe { alloc.free(col_val); }
            }
        }
        if (ptag.len > 0) unsafe { alloc.free(ptag); }

        let pkids = ManagedVec<JSValue>.init(alloc);
        collectNodeChildren(ctx, parent, &pkids);
        const idx = delGetIndexInParent(ctx, node, parent);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }
        const uidx: usize = @intCast(idx);
        const p_next = getPropCStr(ctx, parent, "nextSibling");

        if (uidx == 0) {
            fbInsertBefore(ctx, gp, node, parent);
        } else if (uidx + 1 >= pkids.items.len) {
            fbInsertBefore(ctx, gp, node, p_next);
        } else {
            const right_clone = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(right_clone)) {
                let k: usize = uidx + 1;
                while (k < pkids.items.len) : (k += 1) {
                    delAppendChild(ctx, right_clone, pkids.items[k]);
                }
                fbInsertBefore(ctx, gp, node, p_next);
                fbInsertBefore(ctx, gp, right_clone, p_next);
                JS_FreeValue(ctx, right_clone);
            } else {
                fbInsertBefore(ctx, gp, node, p_next);
            }
        }

        const p_fc = getPropCStr(ctx, parent, "firstChild");
        const p_empty = !jsIsObj(p_fc);
        JS_FreeValue(ctx, p_fc);
        if (p_empty) delRemoveChild(ctx, gp, parent);

        JS_FreeValue(ctx, p_next);
        freeJSValueList(ctx, &pkids);
        JS_FreeValue(ctx, gp);
        JS_FreeValue(ctx, parent);
    }
}


fn ihHasEditableListAncestor(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_l = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") ||
                std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "menu");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_l) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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


fn ihNodeIsVisible(ctx: *JSContext, node: JSValue, ws_mode: u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 1) return true;
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        defer JS_FreeValue(ctx, dv);
        if (s := valueToSlice(ctx, dv, alloc)) {
            defer unsafe { alloc.free(s); }
            if (ws_mode != 0) return s.len > 0;
            return !isAllAsciiWhitespace(s);
        }
    }
    return false;
}


fn ihListHasVisibleContent(ctx: *JSContext, kids: *const ManagedVec<JSValue>, ws_mode: u8, alloc: std.mem.Allocator): bool {
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (ihNodeIsVisible(ctx, kids.items[i], ws_mode, alloc)) return true;
    }
    return false;
}

// Find a single placeholder <br> inside `blk` (possibly wrapped in a single inline element like <span><br></span>)
// Returns null if `blk` has any other visible content or more than one <br>.


fn ihFindSinglePlaceholderBr(ctx: *JSContext, blk: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(blk)) return jsNull();
    let found = jsNull();
    let count: usize = 0;

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, blk, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 8) continue; // comment
        if (nt == 3) {
            const dv = getPropCStr(ctx, ch, "data");
            let all_ws = true;
            if (s := valueToSlice(ctx, dv, alloc)) {
                all_ws = isAllAsciiWhitespace(s);
                unsafe { alloc.free(s); }
            }
            JS_FreeValue(ctx, dv);
            if (!all_ws) {
                JS_FreeValue(ctx, found);
                return jsNull();
            }
            continue;
        }
        if (nt == 1) {
            if (delIsBrNode(ctx, ch, alloc)) {
                count += 1;
                if (count > 1) {
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                found = JS_DupValue(ctx, ch);
                continue;
            }
            if (!isBlockNodeForEditing(ctx, ch) && !delIsVoidLeafTag(ctx, ch, alloc)) {
                const inner_br = ihFindSinglePlaceholderBr(ctx, ch, alloc);
                if (!jsIsObj(inner_br)) {
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                count += 1;
                if (count > 1) {
                    JS_FreeValue(ctx, inner_br);
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                found = inner_br;
                continue;
            }
            JS_FreeValue(ctx, found);
            return jsNull();
        }
    }
    return found;
}


fn ihBlockHasAnyVisibleContent(ctx: *JSContext, blk: JSValue, ws_mode: u8, alloc: std.mem.Allocator): bool {
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, blk, &kids);
    return ihListHasVisibleContent(ctx, &kids, ws_mode, alloc);
}


pub fn performInsertHtml(ctx: *JSContext, doc: JSValue, range: JSValue, html_val: []const u8, style_with_css: bool, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc_init = getPropCStr(ctx, range, "startContainer");
    const host_ih = getEditingHost(ctx, sc_init);
    JS_FreeValue(ctx, sc_init);
    defer JS_FreeValue(ctx, host_ih);

    callRangeDeleteContents(ctx, range);
    lbPruneEmptyInlinesAroundRange(ctx, range, host_ih, alloc);

    // If collapsed at start/end of an inline element adjacent to a non-editable child, step outside the inline element
    {
        const sc_e = getPropCStr(ctx, range, "startContainer");
        const so_e = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(sc_e) && getPropInt(ctx, sc_e, "nodeType", 0) == 1 &&
            !jsStrictEq(sc_e, host_ih) && !isBlockNodeForEditing(ctx, sc_e) && isNodeEditable(ctx, sc_e))
        {
            const p_e = getPropCStr(ctx, sc_e, "parentNode");
            if (jsIsObj(p_e)) {
                const cnt_e = delGetChildCount(ctx, sc_e);
                if (so_e == 0 && cnt_e > 0) {
                    const fc_e = delGetChildAt(ctx, sc_e, 0);
                    if (jsIsObj(fc_e) && !isNodeEditable(ctx, fc_e)) {
                        const idx_e = delGetIndexInParent(ctx, sc_e, p_e);
                        setRangeEndpoints(ctx, range, p_e, idx_e, p_e, idx_e);
                    }
                    JS_FreeValue(ctx, fc_e);
                } else if (so_e >= cnt_e && cnt_e > 0) {
                    const lc_e = delGetChildAt(ctx, sc_e, cnt_e - 1);
                    if (jsIsObj(lc_e) && !isNodeEditable(ctx, lc_e)) {
                        const idx_e = delGetIndexInParent(ctx, sc_e, p_e);
                        setRangeEndpoints(ctx, range, p_e, idx_e + 1, p_e, idx_e + 1);
                    }
                    JS_FreeValue(ctx, lc_e);
                }
            }
            JS_FreeValue(ctx, p_e);
        }
        JS_FreeValue(ctx, sc_e);
    }

    // Strip NUL bytes from html_val
    let clean_buf = OwnedBytes.init(alloc);
    defer clean_buf.deinit();
    let has_nul = false;
    let hi: usize = 0;
    while (hi < html_val.len) : (hi += 1) {
        if (html_val[hi] == 0) {
            has_nul = true;
            break;
        }
    }
    let eff_html = html_val;
    if (has_nul) {
        let hj: usize = 0;
        while (hj < html_val.len) : (hj += 1) {
            if (html_val[hj] != 0) clean_buf.appendByte(html_val[hj]) catch {};
        }
        eff_html = clean_buf.items;
    }

    const dj = jsNewString(ctx, "div");
    let ca: [1]JSValue = [dj];
    const tmp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, dj);
    if (jsIsException(tmp)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tmp);
    const ih_html_val = jsNewString(ctx, eff_html);
    defer JS_FreeValue(ctx, ih_html_val);
    const g_ih = JS_GetGlobalObject(ctx);
    const raw_set_ih = unsafe { JS_GetPropertyStr(ctx, g_ih, "__capsurf_raw_setInnerHTML") };
    JS_FreeValue(ctx, g_ih);
    if (JS_IsFunction(ctx, raw_set_ih)) {
        let sargs: [1]JSValue = [ih_html_val];
        const sr = unsafe { JS_Call(ctx, raw_set_ih, tmp, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, sr);
        }
    } else {
        if (unsafe { JS_SetPropertyStr(ctx, tmp, "innerHTML", JS_DupValue(ctx, ih_html_val)) } < 0) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    JS_FreeValue(ctx, raw_set_ih);

    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, tmp, &kids);

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    const ws_mode = lbGetWhiteSpaceMode(ctx, cur_sc, alloc);
    const kids_has_vis = ihListHasVisibleContent(ctx, &kids, ws_mode, alloc);
    const blk = lbFindNearestBlockInHost(ctx, cur_sc, host_ih);
    defer JS_FreeValue(ctx, blk);

    // Handle white-space: pre / pre-line placeholder "\n" and collapsible trailing space in pre-line
    if (kids_has_vis && (ws_mode == 1 || ws_mode == 2) && getPropInt(ctx, cur_sc, "nodeType", 0) == 3) {
        const dv = getPropCStr(ctx, cur_sc, "data");
        let ts: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (s := valueToSlice(ctx, dv, alloc)) ts = s;
        }
        JS_FreeValue(ctx, dv);
        defer if (ts.len > 0) unsafe { alloc.free(ts); }
        if (std.mem.eql(u8, ts, "\n") && cur_so == 0) {
            const p_t = getPropCStr(ctx, cur_sc, "parentNode");
            if (jsIsObj(p_t) && delGetChildCount(ctx, p_t) == 1) {
                delRemoveChild(ctx, p_t, cur_sc);
                setRangeEndpoints(ctx, range, p_t, 0, p_t, 0);
            }
            JS_FreeValue(ctx, p_t);
        } else if (ws_mode == 2 && cur_so > 0) {
            const byte_off = utf16OffsetToUtf8Byte(ts, cur_so);
            if (byte_off > 0 && byte_off <= ts.len && ts[byte_off - 1] == ' ' &&
                byte_off < ts.len && ts[byte_off] == '\n')
            {
                let nb = OwnedBytes.init(alloc);
                defer nb.deinit();
                nb.appendSlice(ts[0 .. byte_off - 1]) catch {};
                nb.appendSlice(ts[byte_off..ts.len]) catch {};
                unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, nb.items)); }
                setRangeEndpoints(ctx, range, cur_sc, cur_so - 1, cur_sc, cur_so - 1);
            }
        }
    }

    // Handle inserting <ul>/<ol> into an empty <li> inside <ul>/<ol> -> merge list items into outer list
    if (kids.items.len == 1 && getPropInt(ctx, kids.items[0], "nodeType", 0) == 1) {
        const ktag = getNodeTagLower(ctx, kids.items[0], alloc);
        const k_is_list = std.mem.eql(u8, ktag, "ul") || std.mem.eql(u8, ktag, "ol");
        if (ktag.len > 0) unsafe { alloc.free(ktag); }
        if (k_is_list && jsIsObj(blk)) {
            const btag = getNodeTagLower(ctx, blk, alloc);
            const b_is_li = std.mem.eql(u8, btag, "li");
            if (btag.len > 0) unsafe { alloc.free(btag); }
            if (b_is_li) {
                const ph_li = ihFindSinglePlaceholderBr(ctx, blk, alloc);
                const li_empty = delGetChildCount(ctx, blk) == 0 || jsIsObj(ph_li);
                JS_FreeValue(ctx, ph_li);
                if (li_empty) {
                    const outer_list = getPropCStr(ctx, blk, "parentNode");
                    defer JS_FreeValue(ctx, outer_list);
                    if (jsIsObj(outer_list) && getPropInt(ctx, outer_list, "nodeType", 0) == 1) {
                        const otag = getNodeTagLower(ctx, outer_list, alloc);
                        const o_is_list = std.mem.eql(u8, otag, "ul") || std.mem.eql(u8, otag, "ol");
                        if (otag.len > 0) unsafe { alloc.free(otag); }
                        if (o_is_list) {
                            let lkids = ManagedVec<JSValue>.init(alloc);
                            defer freeJSValueList(ctx, &lkids);
                            collectNodeChildren(ctx, kids.items[0], &lkids);
                            let li_i: usize = 0;
                            while (li_i < lkids.items.len) : (li_i += 1) {
                                fbInsertBefore(ctx, outer_list, lkids.items[li_i], blk);
                            }
                            delRemoveChild(ctx, outer_list, blk);
                            if (lkids.items.len > 0) {
                                const last_li = lkids.items[lkids.items.len - 1];
                                const lc_cnt = delGetChildCount(ctx, last_li);
                                setRangeEndpoints(ctx, range, last_li, lc_cnt, last_li, lc_cnt);
                            }
                            return true;
                        }
                    }
                }
            }
        }
    }

    // Handle single placeholder <br> in block
    if (jsIsObj(blk) && !jsStrictEq(blk, host_ih)) {
        const ph_br = ihFindSinglePlaceholderBr(ctx, blk, alloc);
        if (jsIsObj(ph_br)) {
            defer JS_FreeValue(ctx, ph_br);
            const ph_p = getPropCStr(ctx, ph_br, "parentNode");
            defer JS_FreeValue(ctx, ph_p);
            const cur_sc2 = getPropCStr(ctx, range, "startContainer");
            const cur_so2 = getPropInt(ctx, range, "startOffset", 0);
            defer JS_FreeValue(ctx, cur_sc2);

            // Check if caret is right after inline wrapper containing ph_br (e.g. <span><br></span>{})
            let inserted_into_wrap = false;
            if (jsIsObj(ph_p) && !jsStrictEq(ph_p, blk) && jsStrictEq(cur_sc2, blk) && cur_so2 > 0) {
                const prev_ch = delGetChildAt(ctx, blk, cur_so2 - 1);
                const is_after_wrap = jsIsObj(prev_ch) && jsStrictEq(prev_ch, ph_p);
                JS_FreeValue(ctx, prev_ch);
                if (is_after_wrap) {
                    let ki: usize = 0;
                    while (ki < kids.items.len) : (ki += 1) {
                        fbInsertBefore(ctx, ph_p, kids.items[ki], ph_br);
                    }
                    if (kids_has_vis) {
                        delRemoveChild(ctx, ph_p, ph_br);
                    }
                    inserted_into_wrap = true;
                }
            }
            if (inserted_into_wrap) return true;

            // Otherwise remove placeholder <br> (and its inline wrapper if wrapper != blk)
            if (jsIsObj(ph_p)) {
                if (!jsStrictEq(ph_p, blk)) {
                    const wp = getPropCStr(ctx, ph_p, "parentNode");
                    if (jsIsObj(wp)) {
                        const w_idx = delGetIndexInParent(ctx, ph_p, wp);
                        delRemoveChild(ctx, wp, ph_p);
                        if (jsStrictEq(cur_sc2, wp) && cur_so2 > w_idx && w_idx >= 0) {
                            setRangeEndpoints(ctx, range, wp, cur_so2 - 1, wp, cur_so2 - 1);
                        }
                    }
                    JS_FreeValue(ctx, wp);
                } else {
                    const b_idx = delGetIndexInParent(ctx, ph_br, blk);
                    delRemoveChild(ctx, blk, ph_br);
                    if (jsStrictEq(cur_sc2, blk) && cur_so2 > b_idx && b_idx >= 0) {
                        setRangeEndpoints(ctx, range, blk, cur_so2 - 1, blk, cur_so2 - 1);
                    }
                }
            }
        }
    }

    // Insert each child node with <pre> unwrapping, orphan <li>/<dt>/<dd> fixup, and disallowed ancestor splitting
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const kn = kids.items[i];
        const kn_nt = getPropInt(ctx, kn, "nodeType", 0);
        if (kn_nt == 1) {
            const ktag = getNodeTagLower(ctx, kn, alloc);
            defer if (ktag.len > 0) unsafe { alloc.free(ktag); }

            const r_sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, r_sc);

            if (std.mem.eql(u8, ktag, "pre") && ihHasAncestorTag(ctx, r_sc, false, host_ih, "pre", alloc)) {
                let pkids = ManagedVec<JSValue>.init(alloc);
                defer freeJSValueList(ctx, &pkids);
                collectNodeChildren(ctx, kn, &pkids);
                let pi: usize = 0;
                while (pi < pkids.items.len) : (pi += 1) {
                    performInsertNodeAtRange(ctx, range, pkids.items[pi]);
                }
                continue;
            }

            if (std.mem.eql(u8, ktag, "li") && !ihHasEditableListAncestor(ctx, r_sc, host_ih, alloc)) {
                const sep_tag: []const u8 = if (std.mem.eql(u8, default_sep, "p")) "p" else "div";
                const sj = jsNewString(ctx, sep_tag);
                let sa: [1]JSValue = [sj];
                const rep = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sa[0])) };
                JS_FreeValue(ctx, sj);
                if (!jsIsException(rep)) {
                    defer JS_FreeValue(ctx, rep);
                    let lkids = ManagedVec<JSValue>.init(alloc);
                    defer freeJSValueList(ctx, &lkids);
                    collectNodeChildren(ctx, kn, &lkids);
                    let li_k: usize = 0;
                    while (li_k < lkids.items.len) : (li_k += 1) {
                        delAppendChild(ctx, rep, lkids.items[li_k]);
                    }
                    performInsertNodeAtRange(ctx, range, rep);
                    ihFixDisallowedAncestors(ctx, doc, rep, host_ih, style_with_css, alloc);
                    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                    const col = getPropCStr(ctx, range, "collapse");
                    if (JS_IsFunction(ctx, sa_fn)) {
                        let a1: [1]JSValue = [rep];
                        const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
                    }
                    if (JS_IsFunction(ctx, col)) {
                        let a2: [1]JSValue = [jsBool(true)];
                        const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
                    }
                    JS_FreeValue(ctx, sa_fn);
                    JS_FreeValue(ctx, col);
                    continue;
                } else {
                    * = JS_GetException(ctx);
                }
            }

            if ((std.mem.eql(u8, ktag, "dt") || std.mem.eql(u8, ktag, "dd")) &&
                !ihHasAncestorTag(ctx, r_sc, true, host_ih, "dl", alloc))
            {
                const dlj = jsNewString(ctx, "dl");
                let dla: [1]JSValue = [dlj];
                const dl_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&dla[0])) };
                JS_FreeValue(ctx, dlj);
                if (!jsIsException(dl_el)) {
                    defer JS_FreeValue(ctx, dl_el);
                    delAppendChild(ctx, dl_el, kn);
                    performInsertNodeAtRange(ctx, range, dl_el);
                    ihFixDisallowedAncestors(ctx, doc, dl_el, host_ih, style_with_css, alloc);
                    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                    const col = getPropCStr(ctx, range, "collapse");
                    if (JS_IsFunction(ctx, sa_fn)) {
                        let a1: [1]JSValue = [dl_el];
                        const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
                    }
                    if (JS_IsFunction(ctx, col)) {
                        let a2: [1]JSValue = [jsBool(true)];
                        const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
                    }
                    JS_FreeValue(ctx, sa_fn);
                    JS_FreeValue(ctx, col);
                    continue;
                } else {
                    * = JS_GetException(ctx);
                }
            }

            performInsertNodeAtRange(ctx, range, kn);
            ihFixDisallowedAncestors(ctx, doc, kn, host_ih, style_with_css, alloc);
            const sa_fn = getPropCStr(ctx, range, "setStartAfter");
            const col = getPropCStr(ctx, range, "collapse");
            if (JS_IsFunction(ctx, sa_fn)) {
                let a1: [1]JSValue = [kn];
                const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
            }
            if (JS_IsFunction(ctx, col)) {
                let a2: [1]JSValue = [jsBool(true)];
                const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
            }
            JS_FreeValue(ctx, sa_fn);
            JS_FreeValue(ctx, col);
        } else {
            performInsertNodeAtRange(ctx, range, kn);
        }
    }

    // If we inserted only invisible content into a block that now has no visible content, append placeholder <br>
    if (!kids_has_vis && jsIsObj(blk) && !jsStrictEq(blk, host_ih) && listIsInSubtree(ctx, host_ih, blk)) {
        if (!ihBlockHasAnyVisibleContent(ctx, blk, ws_mode, alloc)) {
            const ph = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(ph)) {
                delAppendChild(ctx, blk, ph);
                JS_FreeValue(ctx, ph);
            }
        }
    }

    return true;
}
