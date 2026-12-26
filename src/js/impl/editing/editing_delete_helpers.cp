// src/js/impl/editing/editing_delete_helpers.cp
// W3C Editing deletion pre-cleanup, text deletion, block merge/unwrap helpers

import {
    JSContext, JSValue, JS_Call, JS_CallConstructor, JS_DupValue, JS_FreeValue, JS_GetException,
    JS_GetGlobalObject, JS_IsFunction, JS_NewObject, JS_SetPropertyStr, JS_ToInt32, jsBool, jsInt,
    jsIsException, jsIsNull, jsIsUndefined, jsNewString, jsNull, jsToBool,
} from "../../qjs_engine.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import { rfPushDownBlockInlineStyles } from "./editing_block_format.cp";
import {
    callGetAttributeExact, callGetAttributeLower, callRemoveAttribute, callSetAttribute,
    colorsMatchCss, extractStyleAttrPropExact, freeJSValueList, getComputedStyleProp,
    getNodeTagLower, getNodeTextLen, isBlockNodeForEditing, isNodeEditable,
    normalizeColorForCommand, setRangeEndpoints, utf16LenOfUtf8, utf16OffsetToUtf8Byte,
    utf8NextCodepointEnd, utf8PrevCodepointStart,
} from "./editing_common.cp";
import {
    delAppendChild, delGetChildAt, delGetChildCount, delGetIndexInParent, delHasAttr,
    delInsertBefore, delIsAncestorOrSelf, delIsBrNode, delIsSkippableTextNode,
    delIsTableBoundaryElem, delIsVoidLeafTag, delRemoveChild, ipIsFlexOrGridDisplay,
    isElemEmptyOrEmptyTextOnly, itCountCollapsedSpaces, itHasVisibleAfterInBlock,
    itHasVisibleBeforeInBlock, lbGetWhiteSpaceMode, outdentExtractStyleColor,
    outdentWrapLiChildrenWithColor,
} from "./editing_dom_utils.cp";
import { outdentIsLiElem, outdentIsListElem } from "./editing_indent_outdent.cp";
import { getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToSlice } from "../model_context_impl.cp";

pub fn delIsTableCellElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}


pub fn delEnsureTableCellPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, container: JSValue, alloc: std.mem.Allocator) {
    if (!delIsTableCellElem(ctx, container, alloc)) return;
    if (delGetChildCount(ctx, container) != 0) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, container, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, container, 0, container, 0);
}


pub fn delEnsureEditingHostPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(host) || getPropInt(ctx, host, "nodeType", 0) != 1) return;
    if (!isBlockNodeForEditing(ctx, host)) return;
    if (delGetChildCount(ctx, host) != 0) return;
    if (delIsTableCellElem(ctx, host, alloc)) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, host, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, host, 0, host, 0);
}


fn delIsInlinePlaceholderBrDepth(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 12) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (delIsBrNode(ctx, node, alloc)) return true;
    if (isBlockNodeForEditing(ctx, node)) return false;
    const cnt = delGetChildCount(ctx, node);
    if (cnt == 0) return false;
    let found_br = false;
    let i: i32 = 0;
    const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
    while (i < limit) : (i += 1) {
        const ch = delGetChildAt(ctx, node, i);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return false;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (!found_br && delIsInlinePlaceholderBrDepth(ctx, ch, alloc, depth + 1)) {
                found_br = true;
                JS_FreeValue(ctx, ch);
                continue;
            }
            JS_FreeValue(ctx, ch);
            return false;
        }
        JS_FreeValue(ctx, ch);
    }
    return found_br;
}


pub fn delIsInlinePlaceholderBr(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    return delIsInlinePlaceholderBrDepth(ctx, node, alloc, 0);
}


pub fn delBlockHasOnlyPlaceholderBr(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(block) || getPropInt(ctx, block, "nodeType", 0) != 1) return false;
    const cnt = delGetChildCount(ctx, block);
    if (cnt == 0) return false;
    let found_br = false;
    let i: i32 = 0;
    const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
    while (i < limit) : (i += 1) {
        const ch = delGetChildAt(ctx, block, i);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return false;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (!found_br && delIsInlinePlaceholderBr(ctx, ch, alloc)) {
                found_br = true;
                JS_FreeValue(ctx, ch);
                continue;
            }
            JS_FreeValue(ctx, ch);
            return false;
        }
        JS_FreeValue(ctx, ch);
    }
    return found_br;
}


pub fn delDeepestFirstBlock(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = unsafe { JS_DupValue(ctx, block) };
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const cur_is_list = outdentIsListElem(ctx, cur, alloc);
        let first_vis = jsNull();
        let ch = getPropCStr(ctx, cur, "firstChild");
        let guard: usize = 0;
        while (jsIsObj(ch) && guard < 256) : (guard += 1) {
            const nxt_ch = getPropCStr(ctx, ch, "nextSibling");
            const nt = getPropInt(ctx, ch, "nodeType", 0);
            if (nt == 8) {
                JS_FreeValue(ctx, ch);
                ch = nxt_ch;
                continue;
            }
            if (nt == 3 && delIsSkippableTextNode(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                ch = nxt_ch;
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                ch = nxt_ch;
                continue;
            }
            if (nt == 1 && cur_is_list && !isNodeEditable(ctx, ch)) {
                const ctag = getNodeTagLower(ctx, ch, alloc);
                const is_li = std.mem.eql(u8, ctag, "li");
                if (ctag.len > 0) unsafe { alloc.free(ctag); }
                if (is_li) {
                    delRemoveChild(ctx, cur, ch);
                    JS_FreeValue(ctx, ch);
                    ch = nxt_ch;
                    continue;
                }
            }
            JS_FreeValue(ctx, nxt_ch);
            first_vis = ch;
            ch = jsNull();
            break;
        }
        JS_FreeValue(ctx, ch);
        if (jsIsObj(first_vis) && getPropInt(ctx, first_vis, "nodeType", 0) == 1 &&
            isBlockNodeForEditing(ctx, first_vis) && isNodeEditable(ctx, first_vis) &&
            !delIsTableBoundaryElem(ctx, first_vis, alloc)) {
            JS_FreeValue(ctx, cur);
            cur = first_vis;
            continue;
        }
        JS_FreeValue(ctx, first_vis);
        break;
    }
    return cur;
}


pub fn delDeepestLastBlock(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = unsafe { JS_DupValue(ctx, block) };
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const cnt = delGetChildCount(ctx, cur);
        const cur_is_list = outdentIsListElem(ctx, cur, alloc);
        let last_vis = jsNull();
        let i: i32 = cnt - 1;
        let guard: usize = 0;
        while (i >= 0 && guard < 256) : (guard += 1) {
            const ch = delGetChildAt(ctx, cur, i);
            i -= 1;
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            const nt = getPropInt(ctx, ch, "nodeType", 0);
            if (nt == 8) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (nt == 3 && delIsSkippableTextNode(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (nt == 1 && cur_is_list && !isNodeEditable(ctx, ch)) {
                const ctag = getNodeTagLower(ctx, ch, alloc);
                const is_li = std.mem.eql(u8, ctag, "li");
                if (ctag.len > 0) unsafe { alloc.free(ctag); }
                if (is_li) {
                    delRemoveChild(ctx, cur, ch);
                    JS_FreeValue(ctx, ch);
                    continue;
                }
            }
            last_vis = ch;
            break;
        }
        if (jsIsObj(last_vis) && getPropInt(ctx, last_vis, "nodeType", 0) == 1 &&
            isNodeEditable(ctx, last_vis) &&
            !delIsTableBoundaryElem(ctx, last_vis, alloc) &&
            (isBlockNodeForEditing(ctx, last_vis) ||
                (ipIsFlexOrGridDisplay(ctx, cur, alloc) &&
                    !delIsVoidLeafTag(ctx, last_vis, alloc) &&
                    delGetChildCount(ctx, last_vis) > 0))) {
            JS_FreeValue(ctx, cur);
            cur = last_vis;
            continue;
        }
        JS_FreeValue(ctx, last_vis);
        break;
    }
    return cur;
}


pub fn delBlockHasOnlyComments(ctx: *JSContext, node: JSValue): bool {
    const cnt = delGetChildCount(ctx, node);
    if (cnt == 0) return true;
    let i: i32 = 0;
    const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
    while (i < limit) : (i += 1) {
        const ch = delGetChildAt(ctx, node, i);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            return false;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        JS_FreeValue(ctx, ch);
        if (nt != 8) return false;
    }
    return cnt <= 256;
}


pub fn delPruneEmptyBlocksUpTo(ctx: *JSContext, start_node: JSValue, keep_node: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    let cur = unsafe { JS_DupValue(ctx, start_node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (jsIsObj(keep_node) && delIsAncestorOrSelf(ctx, cur, keep_node)) break;
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        if (!delBlockHasOnlyComments(ctx, cur)) break;
        if (!isNodeEditable(ctx, cur)) break;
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


pub fn delStripTrailingPlaceholderBr(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(block)) return;
    let cur = unsafe { JS_DupValue(ctx, block) };
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        let last_ch = getPropCStr(ctx, cur, "lastChild");
        let skip_guard: usize = 0;
        while (jsIsObj(last_ch) && skip_guard < 64) : (skip_guard += 1) {
            const lnt = getPropInt(ctx, last_ch, "nodeType", 0);
            if (lnt == 8 || (lnt == 3 && delIsSkippableTextNode(ctx, last_ch, alloc)) ||
                (lnt == 1 && delIsInvisibleElem(ctx, last_ch, alloc)))
            {
                const lp = getPropCStr(ctx, last_ch, "previousSibling");
                JS_FreeValue(ctx, last_ch);
                last_ch = lp;
                continue;
            }
            break;
        }
        if (!jsIsObj(last_ch)) {
            JS_FreeValue(ctx, last_ch);
            break;
        }
        if (delIsInlinePlaceholderBr(ctx, last_ch, alloc)) {
            let trail = getPropCStr(ctx, last_ch, "nextSibling");
            let tguard: usize = 0;
            while (jsIsObj(trail) && tguard < 64) : (tguard += 1) {
                const tn = getPropCStr(ctx, trail, "nextSibling");
                if (getPropInt(ctx, trail, "nodeType", 0) == 3 && delIsSkippableTextNode(ctx, trail, alloc)) {
                    delRemoveChild(ctx, cur, trail);
                }
                JS_FreeValue(ctx, trail);
                trail = tn;
            }
            JS_FreeValue(ctx, trail);
            delRemoveChild(ctx, cur, last_ch);
            JS_FreeValue(ctx, last_ch);
            break;
        }
        if (getPropInt(ctx, last_ch, "nodeType", 0) == 1 &&
            !isBlockNodeForEditing(ctx, last_ch) &&
            !delIsVoidLeafTag(ctx, last_ch, alloc) &&
            isNodeEditable(ctx, last_ch))
        {
            JS_FreeValue(ctx, cur);
            cur = last_ch;
            continue;
        }
        JS_FreeValue(ctx, last_ch);
        break;
    }
    JS_FreeValue(ctx, cur);
}


fn delDecodeUtf8Codepoint(s: []const u8, byte_pos: usize): u32 {
    if (byte_pos >= s.len) return 0;
    const b0 = s[byte_pos];
    if (b0 < 0x80) return @as(u32, b0);
    if ((b0 & 0xE0) == 0xC0 && byte_pos + 1 < s.len) {
        return (@as(u32, b0 & 0x1F) << 6) | @as(u32, s[byte_pos + 1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && byte_pos + 2 < s.len) {
        return (@as(u32, b0 & 0x0F) << 12) | (@as(u32, s[byte_pos + 1] & 0x3F) << 6) | @as(u32, s[byte_pos + 2] & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && byte_pos + 3 < s.len) {
        return (@as(u32, b0 & 0x07) << 18) | (@as(u32, s[byte_pos + 1] & 0x3F) << 12) | (@as(u32, s[byte_pos + 2] & 0x3F) << 6) | @as(u32, s[byte_pos + 3] & 0x3F);
    }
    return @as(u32, b0);
}


fn delIsCombiningMark(cp: u32): bool {
    if (cp >= 0x0300 && cp <= 0x036F) return true;
    if ((cp >= 0x0591 && cp <= 0x05BD) || cp == 0x05BF || cp == 0x05C1 || cp == 0x05C2 || cp == 0x05C4 || cp == 0x05C5 || cp == 0x05C7) return true;
    if ((cp >= 0x0610 && cp <= 0x061A) || (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06DC) || (cp >= 0x06DF && cp <= 0x06E4) || cp == 0x06E7 || cp == 0x06E8 || (cp >= 0x06EA && cp <= 0x06ED)) return true;
    if ((cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xFE20 && cp <= 0xFE2F)) return true;
    return false;
}


fn delIsSpaceOrNbspSlice(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == ' ') {
            i += 1;
        } else if (i + 1 < s.len && s[i] == 0xC2 && s[i + 1] == 0xA0) {
            i += 2;
        } else {
            return false;
        }
    }
    return true;
}


pub fn delCanonicalizeSpacesAfterDelete(
    ctx: *JSContext,
    tn: JSValue,
    host: JSValue,
    buf_s: []const u8,
    del_byte_pos: usize,
    alloc: std.mem.Allocator,
): i32 {
    let run_start = del_byte_pos;
    while (run_start > 0) {
        if (buf_s[run_start - 1] == ' ') {
            run_start -= 1;
        } else if (run_start >= 2 && buf_s[run_start - 2] == 0xC2 && buf_s[run_start - 1] == 0xA0) {
            run_start -= 2;
        } else {
            break;
        }
    }
    let run_end = del_byte_pos;
    while (run_end < buf_s.len) {
        if (buf_s[run_end] == ' ') {
            run_end += 1;
        } else if (run_end + 1 < buf_s.len && buf_s[run_end] == 0xC2 && buf_s[run_end + 1] == 0xA0) {
            run_end += 2;
        } else {
            break;
        }
    }
    if (run_start == run_end) {
        unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, buf_s)); }
        return utf16LenOfUtf8(buf_s[0..del_byte_pos]);
    }

    const nb_start = (run_start == 0) && !itHasVisibleBeforeInBlock(ctx, tn, host, alloc);
    const nb_end = (run_end == buf_s.len) && !itHasVisibleAfterInBlock(ctx, tn, host, alloc);

    let left_has_nbsp = false;
    let right_has_nbsp = false;
    const left_n = itCountCollapsedSpaces(buf_s[run_start..del_byte_pos], &left_has_nbsp);
    const right_n = itCountCollapsedSpaces(buf_s[del_byte_pos..run_end], &right_has_nbsp);
    const total_n = left_n + right_n;

    let out = OwnedBytes.init(std.heap.c_allocator);
    defer out.deinit();
    out.appendSlice(buf_s[0..run_start]) catch {
        unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, buf_s)); }
        return utf16LenOfUtf8(buf_s[0..del_byte_pos]);
    };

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

    out.appendSlice(buf_s[run_end..buf_s.len]) catch {};
    unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out.items)); }
    return utf16LenOfUtf8(buf_s[0..run_start]) + @as(i32, @intCast(left_n));
}


fn delIsHiddenInput(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!std.mem.eql(u8, tag, "input")) return false;
    if (tv := callGetAttributeLower(ctx, node, "type", alloc)) {
        defer unsafe { alloc.free(tv); }
        return std.mem.eql(u8, tv, "hidden");
    }
    return false;
}


pub fn delPruneEmptyInlineAncestors(ctx: *JSContext, range: JSValue, start_node: JSValue, host: JSValue) {
    let cur = unsafe { JS_DupValue(ctx, start_node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            break;
        }
        if (getPropInt(ctx, cur, "nodeType", 0) != 1 || isBlockNodeForEditing(ctx, cur)) {
            JS_FreeValue(ctx, cur);
            break;
        }
        if (delGetChildCount(ctx, cur) > 0) {
            JS_FreeValue(ctx, cur);
            break;
        }
        const parent = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            JS_FreeValue(ctx, cur);
            break;
        }
        const idx = delGetIndexInParent(ctx, cur, parent);
        delRemoveChild(ctx, parent, cur);
        setRangeEndpoints(ctx, range, parent, idx, parent, idx);
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
}


pub fn delIsAnchorTag(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "a");
}


fn delFindEdgeTextInBlock(ctx: *JSContext, block: JSValue, from_end: bool, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(block)) return jsNull();
    let cur = getPropCStr(ctx, block, if (from_end) "lastChild" else "firstChild");
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        const nt = getPropInt(ctx, cur, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, cur) > 0) return cur;
            const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = sib;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, cur, alloc)) {
                const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
                JS_FreeValue(ctx, cur);
                cur = sib;
                continue;
            }
            if (isBlockNodeForEditing(ctx, cur) || delIsVoidLeafTag(ctx, cur, alloc) || delIsTableBoundaryElem(ctx, cur, alloc)) {
                JS_FreeValue(ctx, cur);
                return jsNull();
            }
            const child = getPropCStr(ctx, cur, if (from_end) "lastChild" else "firstChild");
            if (jsIsObj(child)) {
                JS_FreeValue(ctx, cur);
                cur = child;
                continue;
            }
            JS_FreeValue(ctx, child);
            const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = sib;
            continue;
        }
        const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = sib;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn delStripBoundarySpacesBeforeMerge(ctx: *JSContext, dst_block: JSValue, src_block: JSValue, alloc: std.mem.Allocator) {
    const dst_tn = delFindEdgeTextInBlock(ctx, dst_block, true, alloc);
    if (jsIsObj(dst_tn)) {
        defer JS_FreeValue(ctx, dst_tn);
        if (lbGetWhiteSpaceMode(ctx, dst_tn, alloc) != 1) {
            const dv = getPropCStr(ctx, dst_tn, "data");
            let ds: []u8 = [];
            if (!jsIsUndefined(dv)) {
                if (s := valueToSlice(ctx, dv, alloc)) ds = s;
            }
            JS_FreeValue(ctx, dv);
            defer if (ds.len > 0) unsafe { alloc.free(ds); }
            let end_i = ds.len;
            while (end_i > 0 && (ds[end_i - 1] == ' ' || ds[end_i - 1] == '\t' || ds[end_i - 1] == '\n' || ds[end_i - 1] == '\r')) {
                end_i -= 1;
            }
            if (end_i < ds.len) {
                unsafe { * = JS_SetPropertyStr(ctx, dst_tn, "data", jsNewString(ctx, ds[0..end_i])); }
            }
        }
    }
    const src_tn = delFindEdgeTextInBlock(ctx, src_block, false, alloc);
    if (jsIsObj(src_tn)) {
        defer JS_FreeValue(ctx, src_tn);
        if (lbGetWhiteSpaceMode(ctx, src_tn, alloc) != 1) {
            const sv = getPropCStr(ctx, src_tn, "data");
            let ss: []u8 = [];
            if (!jsIsUndefined(sv)) {
                if (s := valueToSlice(ctx, sv, alloc)) ss = s;
            }
            JS_FreeValue(ctx, sv);
            defer if (ss.len > 0) unsafe { alloc.free(ss); }
            let start_i: usize = 0;
            while (start_i < ss.len && (ss[start_i] == ' ' || ss[start_i] == '\t' || ss[start_i] == '\n' || ss[start_i] == '\r')) {
                start_i += 1;
            }
            if (start_i > 0) {
                unsafe { * = JS_SetPropertyStr(ctx, src_tn, "data", jsNewString(ctx, ss[start_i..ss.len])); }
            }
        }
    }
}


pub fn delFindAdjacentTextInBlock(ctx: *JSContext, container: JSValue, idx: i32, host: JSValue, go_left: bool, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(container)) return jsNull();
    let cur_p = unsafe { JS_DupValue(ctx, container) };
    let cur_i = idx;
    let steps: usize = 0;
    while (jsIsObj(cur_p) && steps < 64) : (steps += 1) {
        const cnt = delGetChildCount(ctx, cur_p);
        const has_sib = if (go_left) (cur_i > 0) else (cur_i < cnt);
        if (has_sib) {
            const sib_idx = if (go_left) cur_i - 1 else cur_i;
            const sib = delGetChildAt(ctx, cur_p, sib_idx);
            if (!jsIsObj(sib)) {
                JS_FreeValue(ctx, sib);
                break;
            }
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 3) {
                if (getNodeTextLen(ctx, sib) > 0) {
                    JS_FreeValue(ctx, cur_p);
                    return sib;
                }
                JS_FreeValue(ctx, sib);
                if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                continue;
            }
            if (nt == 1) {
                if (delIsInvisibleElem(ctx, sib, alloc)) {
                    JS_FreeValue(ctx, sib);
                    if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                    continue;
                }
                if (isBlockNodeForEditing(ctx, sib) || delIsVoidLeafTag(ctx, sib, alloc) || delIsTableBoundaryElem(ctx, sib, alloc)) {
                    JS_FreeValue(ctx, sib);
                    break;
                }
                const scnt = delGetChildCount(ctx, sib);
                if (scnt == 0) {
                    JS_FreeValue(ctx, sib);
                    if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                    continue;
                }
                JS_FreeValue(ctx, cur_p);
                cur_p = sib;
                cur_i = if (go_left) scnt else 0;
                continue;
            }
            JS_FreeValue(ctx, sib);
            if (go_left) { cur_i -= 1; } else { cur_i += 1; }
            continue;
        }
        if ((jsIsObj(host) && jsStrictEq(cur_p, host)) || isBlockNodeForEditing(ctx, cur_p) || delIsTableBoundaryElem(ctx, cur_p, alloc)) {
            break;
        }
        const up = getPropCStr(ctx, cur_p, "parentNode");
        if (!jsIsObj(up)) {
            JS_FreeValue(ctx, up);
            break;
        }
        const pidx = delGetIndexInParent(ctx, cur_p, up);
        JS_FreeValue(ctx, cur_p);
        cur_p = up;
        cur_i = if (go_left) pidx else pidx + 1;
    }
    JS_FreeValue(ctx, cur_p);
    return jsNull();
}


pub fn delExecCommandOnTextControl(ctx: *JSContext, doc: JSValue, is_forward: bool, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(doc)) return false;
    let ae = getPropCStr(ctx, doc, "activeElement");
    let depth: usize = 0;
    while (jsIsObj(ae) && depth < 16) : (depth += 1) {
        const sr = getPropCStr(ctx, ae, "shadowRoot");
        if (!jsIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            break;
        }
        const inner = getPropCStr(ctx, sr, "activeElement");
        JS_FreeValue(ctx, sr);
        if (!jsIsObj(inner) || jsStrictEq(inner, ae)) {
            JS_FreeValue(ctx, inner);
            break;
        }
        JS_FreeValue(ctx, ae);
        ae = inner;
    }
    if (!jsIsObj(ae)) {
        JS_FreeValue(ctx, ae);
        return false;
    }
    defer JS_FreeValue(ctx, ae);

    if (getPropInt(ctx, ae, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, ae, alloc);
    const is_tc = std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!is_tc) return false;

    const ro_v = getPropCStr(ctx, ae, "readOnly");
    const is_ro = jsToBool(ctx, ro_v);
    JS_FreeValue(ctx, ro_v);
    const dis_v = getPropCStr(ctx, ae, "disabled");
    const is_dis = jsToBool(ctx, dis_v);
    JS_FreeValue(ctx, dis_v);
    if (is_ro || is_dis) return false;

    const ss_v = getPropCStr(ctx, ae, "selectionStart");
    const se_v = getPropCStr(ctx, ae, "selectionEnd");
    if (jsIsNull(ss_v) || jsIsUndefined(ss_v) || jsIsNull(se_v) || jsIsUndefined(se_v)) {
        JS_FreeValue(ctx, ss_v);
        JS_FreeValue(ctx, se_v);
        return false;
    }
    let ss_raw: i32 = 0;
    let se_raw: i32 = 0;
    unsafe {
        * = JS_ToInt32(ctx, &ss_raw, ss_v);
        * = JS_ToInt32(ctx, &se_raw, se_v);
    }
    JS_FreeValue(ctx, ss_v);
    JS_FreeValue(ctx, se_v);

    const val_v = getPropCStr(ctx, ae, "value");
    let full_s: []u8 = [];
    if (!jsIsUndefined(val_v) && !jsIsNull(val_v)) {
        if (s := valueToSlice(ctx, val_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, val_v);
    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

    const u16_len = utf16LenOfUtf8(full_s);
    let ss: i32 = if (ss_raw < 0) 0 else if (ss_raw > u16_len) u16_len else ss_raw;
    let se: i32 = if (se_raw < 0) 0 else if (se_raw > u16_len) u16_len else se_raw;
    let del_s: i32 = if (ss < se) ss else se;
    let del_e: i32 = if (ss < se) se else ss;
    if (del_s == del_e) {
        if (!is_forward) {
            if (del_s > 0) {
                const cb = utf16OffsetToUtf8Byte(full_s, del_s);
                const pb = utf8PrevCodepointStart(full_s, cb);
                del_s = utf16LenOfUtf8(full_s[0..pb]);
            }
        } else {
            if (del_e < u16_len) {
                const cb = utf16OffsetToUtf8Byte(full_s, del_e);
                const nb = utf8NextCodepointEnd(full_s, cb);
                del_e = utf16LenOfUtf8(full_s[0..nb]);
            }
        }
    }
    if (del_e <= del_s) return true;

    const b_s = utf16OffsetToUtf8Byte(full_s, del_s);
    const b_e = utf16OffsetToUtf8Byte(full_s, del_e);
    let next_buf = OwnedBytes.init(alloc);
    defer next_buf.deinit();
    next_buf.appendSlice(full_s[0..b_s]) catch return true;
    next_buf.appendSlice(full_s[b_e..full_s.len]) catch return true;

    const ssr_fn = getPropCStr(ctx, ae, "setSelectionRange");
    defer JS_FreeValue(ctx, ssr_fn);
    if (JS_IsFunction(ctx, ssr_fn) && (del_s != ss || del_s != se)) {
        const none_js = jsNewString(ctx, "none");
        let a3: [3]JSValue = [jsInt(del_s), jsInt(del_s), none_js];
        const r1 = unsafe { JS_Call(ctx, ssr_fn, ae, 3, @ptrCast(&a3[0])) };
        JS_FreeValue(ctx, none_js);
        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
    }

    unsafe { * = JS_SetPropertyStr(ctx, ae, "value", jsNewString(ctx, next_buf.items)); }

    if (JS_IsFunction(ctx, ssr_fn)) {
        const none_js2 = jsNewString(ctx, "none");
        let a3b: [3]JSValue = [jsInt(del_s), jsInt(del_s), none_js2];
        const r2 = unsafe { JS_Call(ctx, ssr_fn, ae, 3, @ptrCast(&a3b[0])) };
        JS_FreeValue(ctx, none_js2);
        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = getPropCStr(ctx, g, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    const disp_fn = getPropCStr(ctx, ae, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, ev_ctor) && JS_IsFunction(ctx, disp_fn)) {
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
            * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        }
        const in_t = jsNewString(ctx, "input");
        let ea: [2]JSValue = [in_t, init_obj];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ea[0])) };
        JS_FreeValue(ctx, in_t);
        JS_FreeValue(ctx, init_obj);
        if (jsIsException(ev)) {
            * = JS_GetException(ctx);
        } else {
            let da: [1]JSValue = [ev];
            const dr = unsafe { JS_Call(ctx, disp_fn, ae, 1, @ptrCast(&da[0])) };
            if (jsIsException(dr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, dr);
            JS_FreeValue(ctx, ev);
        }
    }
    return true;
}


fn delEnsurePreTrailingNewlineBr(ctx: *JSContext, doc: JSValue, text_node: JSValue, data: []const u8, caret_off: i32, host: JSValue, alloc: std.mem.Allocator) {
    if (data.len == 0 || data[data.len - 1] != '\n') return;
    if (caret_off != utf16LenOfUtf8(data)) return;
    if (itHasVisibleAfterInBlock(ctx, text_node, host, alloc)) return;
    const p = getPropCStr(ctx, text_node, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (!jsIsObj(p) || !jsIsObj(doc)) return;
    const nxt = getPropCStr(ctx, text_node, "nextSibling");
    const next_is_br = jsIsObj(nxt) && delIsInlinePlaceholderBr(ctx, nxt, alloc);
    if (next_is_br) {
        JS_FreeValue(ctx, nxt);
        return;
    }
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    if (JS_IsFunction(ctx, ce_fn)) {
        const bj = jsNewString(ctx, "br");
        let bca: [1]JSValue = [bj];
        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
        JS_FreeValue(ctx, bj);
        if (!jsIsException(br_el)) {
            if (jsIsObj(nxt)) {
                delInsertBefore(ctx, p, br_el, nxt);
            } else {
                delAppendChild(ctx, p, br_el);
            }
            JS_FreeValue(ctx, br_el);
        } else {
            * = JS_GetException(ctx);
        }
    }
    JS_FreeValue(ctx, ce_fn);
    JS_FreeValue(ctx, nxt);
}


pub fn delDeleteTextCodepoint(ctx: *JSContext, doc: JSValue, range: JSValue, text_node: JSValue, so: i32, is_forward: bool, host: JSValue, alloc: std.mem.Allocator): bool {
    const data_v = getPropCStr(ctx, text_node, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
    const flen = utf16LenOfUtf8(full_s);
    const ws_mode = lbGetWhiteSpaceMode(ctx, text_node, alloc);
    if (!is_forward && so > 0 && so <= flen) {
        const cur_b = utf16OffsetToUtf8Byte(full_s, so);
        if (ws_mode != 1 && cur_b > 0) {
            let all_ws_before = true;
            let wi: usize = 0;
            while (wi < cur_b) : (wi += 1) {
                const ch = full_s[wi];
                if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
                    all_ws_before = false;
                    break;
                }
            }
            if (all_ws_before && !itHasVisibleBeforeInBlock(ctx, text_node, host, alloc)) {
                return false;
            }
        }
        let prev_b = utf8PrevCodepointStart(full_s, cur_b);
        if (ws_mode == 0 && prev_b < cur_b && (full_s[prev_b] == ' ' || full_s[prev_b] == '\t' || full_s[prev_b] == '\n' || full_s[prev_b] == '\r')) {
            while (prev_b > 0 && (full_s[prev_b - 1] == ' ' || full_s[prev_b - 1] == '\t' || full_s[prev_b - 1] == '\n' || full_s[prev_b - 1] == '\r')) {
                prev_b -= 1;
            }
        } else if (ws_mode == 2 && prev_b < cur_b && (full_s[prev_b] == ' ' || full_s[prev_b] == '\t')) {
            while (prev_b > 0 && (full_s[prev_b - 1] == ' ' || full_s[prev_b - 1] == '\t')) {
                prev_b -= 1;
            }
        }
        if (ws_mode == 2) {
            if (prev_b > 0 && prev_b < cur_b && (full_s[prev_b] == ' ' || full_s[prev_b] == '\t') && full_s[prev_b - 1] == '\n') {
                prev_b -= 1;
            }
            if (prev_b < cur_b && full_s[prev_b] == '\n') {
                while (prev_b > 0 && (full_s[prev_b - 1] == ' ' || full_s[prev_b - 1] == '\t')) {
                    prev_b -= 1;
                }
            }
        }
        const deleted_was_space = delIsSpaceOrNbspSlice(full_s[prev_b..cur_b]);
        const deleted_was_ascii_space = (prev_b < cur_b && full_s[prev_b] == ' ');
        const deleted_was_nbsp = (cur_b >= prev_b + 2 && full_s[prev_b] == 0xC2 && full_s[prev_b + 1] == 0xA0);
        let buf = OwnedBytes.init(alloc);
        defer buf.deinit();
        buf.appendSlice(full_s[0..prev_b]) catch return true;
        buf.appendSlice(full_s[cur_b..full_s.len]) catch return true;
        if (buf.items.len == 0) {
            const parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);
            if (jsIsObj(parent)) {
                const idx = delGetIndexInParent(ctx, text_node, parent);
                delRemoveChild(ctx, parent, text_node);
                setRangeEndpoints(ctx, range, parent, idx, parent, idx);
                delPruneEmptyInlineAncestors(ctx, range, parent, host);
                const final_sc = getPropCStr(ctx, range, "startContainer");
                const final_so = getPropInt(ctx, range, "startOffset", 0);
                delEnsureTableCellPlaceholderBr(ctx, doc, range, final_sc, alloc);
                if (jsIsObj(final_sc) && getPropInt(ctx, final_sc, "nodeType", 0) == 1 &&
                    delGetChildCount(ctx, final_sc) == 0 && isBlockNodeForEditing(ctx, final_sc)) {
                    delEnsureBlockPlaceholderBr(ctx, doc, range, final_sc, alloc);
                }
                if (ws_mode != 1 && deleted_was_space && jsIsObj(final_sc) && getPropInt(ctx, final_sc, "nodeType", 0) == 1) {
                    const left_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, true, alloc);
                    const right_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, false, alloc);
                    if (jsIsObj(left_tn) && jsIsObj(right_tn) &&
                        lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1 &&
                        lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1)
                    {
                        const lv = getPropCStr(ctx, left_tn, "data");
                        const rv = getPropCStr(ctx, right_tn, "data");
                        let ls: []u8 = [];
                        let rs: []u8 = [];
                        if (!jsIsUndefined(lv)) {
                            if (s := valueToSlice(ctx, lv, alloc)) ls = s;
                        }
                        if (!jsIsUndefined(rv)) {
                            if (s := valueToSlice(ctx, rv, alloc)) rs = s;
                        }
                        JS_FreeValue(ctx, lv);
                        JS_FreeValue(ctx, rv);
                        if (ls.len > 0 && ls[ls.len - 1] == ' ' && rs.len > 0 && rs[0] == ' ') {
                            let rbuf = OwnedBytes.init(alloc);
                            defer rbuf.deinit();
                            rbuf.appendSlice("\xC2\xA0") catch {};
                            rbuf.appendSlice(rs[1..rs.len]) catch {};
                            unsafe { * = JS_SetPropertyStr(ctx, right_tn, "data", jsNewString(ctx, rbuf.items)); }
                        }
                        if (ls.len > 0) unsafe { alloc.free(ls); }
                        if (rs.len > 0) unsafe { alloc.free(rs); }
                    }
                    JS_FreeValue(ctx, left_tn);
                    JS_FreeValue(ctx, right_tn);
                }
                JS_FreeValue(ctx, final_sc);
                return true;
            }
        }
        if (ws_mode != 1 && deleted_was_space) {
            if (prev_b == 0) {
                const parent_b = getPropCStr(ctx, text_node, "parentNode");
                if (jsIsObj(parent_b)) {
                    const tidx_b = delGetIndexInParent(ctx, text_node, parent_b);
                    const left_tn = delFindAdjacentTextInBlock(ctx, parent_b, tidx_b, host, true, alloc);
                    if (jsIsObj(left_tn) && lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1) {
                        const lv = getPropCStr(ctx, left_tn, "data");
                        let ls: []u8 = [];
                        if (!jsIsUndefined(lv)) {
                            if (s := valueToSlice(ctx, lv, alloc)) ls = s;
                        }
                        JS_FreeValue(ctx, lv);
                        if (ls.len > 0 && ls[ls.len - 1] == ' ') {
                            if (deleted_was_ascii_space) {
                                let trim_e = ls.len;
                                while (trim_e > 0 && ls[trim_e - 1] == ' ') {
                                    trim_e -= 1;
                                }
                                unsafe { * = JS_SetPropertyStr(ctx, left_tn, "data", jsNewString(ctx, ls[0..trim_e])); }
                            } else if (deleted_was_nbsp) {
                                let lbuf = OwnedBytes.init(alloc);
                                defer lbuf.deinit();
                                lbuf.appendSlice(ls[0..ls.len - 1]) catch {};
                                lbuf.appendSlice("\xC2\xA0") catch {};
                                unsafe { * = JS_SetPropertyStr(ctx, left_tn, "data", jsNewString(ctx, lbuf.items)); }
                            }
                        }
                        if (ls.len > 0) unsafe { alloc.free(ls); }
                    }
                    JS_FreeValue(ctx, left_tn);
                }
                JS_FreeValue(ctx, parent_b);
            }
            const new_so = delCanonicalizeSpacesAfterDelete(ctx, text_node, host, buf.items, prev_b, alloc);
            setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
            return true;
        }
        const new_so = utf16LenOfUtf8(full_s[0..prev_b]);
        unsafe { * = JS_SetPropertyStr(ctx, text_node, "data", jsNewString(ctx, buf.items)); }
        if (ws_mode == 1 || ws_mode == 2) {
            delEnsurePreTrailingNewlineBr(ctx, doc, text_node, buf.items, new_so, host, alloc);
        }
        setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
        return true;
    } else if (is_forward && so >= 0 && so < flen) {
        const cur_b = utf16OffsetToUtf8Byte(full_s, so);
        if (ws_mode != 1 && cur_b < full_s.len) {
            let all_ws_after = true;
            let wi: usize = cur_b;
            while (wi < full_s.len) : (wi += 1) {
                const ch = full_s[wi];
                if (ws_mode == 0) {
                    if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
                        all_ws_after = false;
                        break;
                    }
                } else {
                    if (ch != ' ' && ch != '\t') {
                        all_ws_after = false;
                        break;
                    }
                }
            }
            if (all_ws_after && !itHasVisibleAfterInBlock(ctx, text_node, host, alloc)) {
                return false;
            }
        }
        let next_b = utf8NextCodepointEnd(full_s, cur_b);
        if (ws_mode == 0 && cur_b < next_b && (full_s[cur_b] == ' ' || full_s[cur_b] == '\t' || full_s[cur_b] == '\n' || full_s[cur_b] == '\r')) {
            while (next_b < full_s.len && (full_s[next_b] == ' ' || full_s[next_b] == '\t' || full_s[next_b] == '\n' || full_s[next_b] == '\r')) {
                next_b += 1;
            }
        } else if (ws_mode == 2 && cur_b < next_b && (full_s[cur_b] == ' ' || full_s[cur_b] == '\t')) {
            while (next_b < full_s.len && (full_s[next_b] == ' ' || full_s[next_b] == '\t')) {
                next_b += 1;
            }
            if (next_b < full_s.len && full_s[next_b] == '\n') {
                next_b += 1;
                while (next_b < full_s.len && (full_s[next_b] == ' ' || full_s[next_b] == '\t')) {
                    next_b += 1;
                }
            }
        } else if (ws_mode == 2 && cur_b < next_b && full_s[cur_b] == '\n') {
            while (next_b < full_s.len && (full_s[next_b] == ' ' || full_s[next_b] == '\t')) {
                next_b += 1;
            }
        } else {
            let cm_guard: usize = 0;
            while (next_b < full_s.len && cm_guard < 32) : (cm_guard += 1) {
                const cp = delDecodeUtf8Codepoint(full_s, next_b);
                if (!delIsCombiningMark(cp)) break;
                next_b = utf8NextCodepointEnd(full_s, next_b);
            }
        }
        const deleted_was_space = delIsSpaceOrNbspSlice(full_s[cur_b..next_b]);
        const deleted_was_ascii_space = (cur_b < next_b && full_s[cur_b] == ' ');
        let buf = OwnedBytes.init(alloc);
        defer buf.deinit();
        buf.appendSlice(full_s[0..cur_b]) catch return true;
        buf.appendSlice(full_s[next_b..full_s.len]) catch return true;
        if (buf.items.len == 0) {
            const parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);
            if (jsIsObj(parent)) {
                const idx = delGetIndexInParent(ctx, text_node, parent);
                delRemoveChild(ctx, parent, text_node);
                setRangeEndpoints(ctx, range, parent, idx, parent, idx);
                delPruneEmptyInlineAncestors(ctx, range, parent, host);
                const final_sc = getPropCStr(ctx, range, "startContainer");
                const final_so = getPropInt(ctx, range, "startOffset", 0);
                delEnsureTableCellPlaceholderBr(ctx, doc, range, final_sc, alloc);
                if (jsIsObj(final_sc) && getPropInt(ctx, final_sc, "nodeType", 0) == 1 &&
                    delGetChildCount(ctx, final_sc) == 0 && isBlockNodeForEditing(ctx, final_sc)) {
                    delEnsureBlockPlaceholderBr(ctx, doc, range, final_sc, alloc);
                }
                if (ws_mode != 1 && deleted_was_space && jsIsObj(final_sc) && getPropInt(ctx, final_sc, "nodeType", 0) == 1) {
                    const left_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, true, alloc);
                    const right_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, false, alloc);
                    if (jsIsObj(left_tn) && jsIsObj(right_tn) &&
                        lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1 &&
                        lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1)
                    {
                        const lv = getPropCStr(ctx, left_tn, "data");
                        const rv = getPropCStr(ctx, right_tn, "data");
                        let ls: []u8 = [];
                        let rs: []u8 = [];
                        if (!jsIsUndefined(lv)) {
                            if (s := valueToSlice(ctx, lv, alloc)) ls = s;
                        }
                        if (!jsIsUndefined(rv)) {
                            if (s := valueToSlice(ctx, rv, alloc)) rs = s;
                        }
                        JS_FreeValue(ctx, lv);
                        JS_FreeValue(ctx, rv);
                        if (ls.len > 0 && ls[ls.len - 1] == ' ' && rs.len > 0 && rs[0] == ' ') {
                            let rbuf = OwnedBytes.init(alloc);
                            defer rbuf.deinit();
                            rbuf.appendSlice("\xC2\xA0") catch {};
                            rbuf.appendSlice(rs[1..rs.len]) catch {};
                            unsafe { * = JS_SetPropertyStr(ctx, right_tn, "data", jsNewString(ctx, rbuf.items)); }
                        }
                        if (ls.len > 0) unsafe { alloc.free(ls); }
                        if (rs.len > 0) unsafe { alloc.free(rs); }
                    }
                    JS_FreeValue(ctx, left_tn);
                    JS_FreeValue(ctx, right_tn);
                }
                JS_FreeValue(ctx, final_sc);
                return true;
            }
        }
        if (ws_mode != 1 && deleted_was_space) {
            if (next_b == full_s.len && deleted_was_ascii_space) {
                const parent_f = getPropCStr(ctx, text_node, "parentNode");
                if (jsIsObj(parent_f)) {
                    const tidx_f = delGetIndexInParent(ctx, text_node, parent_f);
                    const right_tn = delFindAdjacentTextInBlock(ctx, parent_f, tidx_f + 1, host, false, alloc);
                    if (jsIsObj(right_tn) && lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1) {
                        const rv = getPropCStr(ctx, right_tn, "data");
                        let rs: []u8 = [];
                        if (!jsIsUndefined(rv)) {
                            if (s := valueToSlice(ctx, rv, alloc)) rs = s;
                        }
                        JS_FreeValue(ctx, rv);
                        if (rs.len > 0 && rs[0] == ' ') {
                            let trim_s: usize = 0;
                            while (trim_s < rs.len && rs[trim_s] == ' ') {
                                trim_s += 1;
                            }
                            if (trim_s == rs.len) {
                                const rp = getPropCStr(ctx, right_tn, "parentNode");
                                if (jsIsObj(rp)) delRemoveChild(ctx, rp, right_tn);
                                JS_FreeValue(ctx, rp);
                            } else {
                                unsafe { * = JS_SetPropertyStr(ctx, right_tn, "data", jsNewString(ctx, rs[trim_s..rs.len])); }
                            }
                        }
                        if (rs.len > 0) unsafe { alloc.free(rs); }
                    }
                    JS_FreeValue(ctx, right_tn);
                }
                JS_FreeValue(ctx, parent_f);
            }
            const new_so = delCanonicalizeSpacesAfterDelete(ctx, text_node, host, buf.items, cur_b, alloc);
            setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
            return true;
        }
        let final_items: []const u8 = buf.items;
        if (ws_mode == 0 && cur_b == 0 && final_items.len > 0 &&
            (final_items[0] == '\n' || final_items[0] == '\r' || final_items[0] == '\t') &&
            !itHasVisibleBeforeInBlock(ctx, text_node, host, alloc))
        {
            let trim_ws: usize = 0;
            while (trim_ws < final_items.len &&
                (final_items[trim_ws] == ' ' || final_items[trim_ws] == '\t' || final_items[trim_ws] == '\n' || final_items[trim_ws] == '\r'))
            {
                trim_ws += 1;
            }
            if (trim_ws < final_items.len) {
                final_items = final_items[trim_ws..final_items.len];
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, text_node, "data", jsNewString(ctx, final_items)); }
        if (ws_mode == 1 || ws_mode == 2) {
            delEnsurePreTrailingNewlineBr(ctx, doc, text_node, final_items, so, host, alloc);
        }
        setRangeEndpoints(ctx, range, text_node, so, text_node, so);
        return true;
    }
    return false;
}


pub fn delIsInvisibleElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (delIsHiddenInput(ctx, node, alloc)) return true;
    if (disp := getComputedStyleProp(ctx, node, "display", alloc)) {
        const is_none = std.ascii.eqlIgnoreCase(disp, "none");
        unsafe { alloc.free(disp); }
        if (is_none) return true;
    }
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (std.mem.eql(u8, tag, "script") || std.mem.eql(u8, tag, "style")) return true;
    if (std.mem.eql(u8, tag, "audio") && !delHasAttr(ctx, node, "controls")) return true;
    return false;
}


fn delIsListContainerTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
}


pub fn delMergeAdjacentSameLists(ctx: *JSContext, first_list: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(first_list) || getPropInt(ctx, first_list, "nodeType", 0) != 1) return false;
    if (!isNodeEditable(ctx, first_list)) return false;
    const ftag = getNodeTagLower(ctx, first_list, alloc);
    defer if (ftag.len > 0) unsafe { alloc.free(ftag); }
    if (!delIsListContainerTag(ftag)) return false;
    const parent = getPropCStr(ctx, first_list, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return false;

    let merged_any = false;
    let guard: usize = 0;
    while (guard < 64) : (guard += 1) {
        let nxt = getPropCStr(ctx, first_list, "nextSibling");
        let sguard: usize = 0;
        while (jsIsObj(nxt) && sguard < 64) : (sguard += 1) {
            const nt = getPropInt(ctx, nxt, "nodeType", 0);
            if (nt == 3 && getNodeTextLen(ctx, nxt) == 0) {
                const nn = getPropCStr(ctx, nxt, "nextSibling");
                JS_FreeValue(ctx, nxt);
                nxt = nn;
                continue;
            }
            break;
        }
        if (!jsIsObj(nxt) || getPropInt(ctx, nxt, "nodeType", 0) != 1 || !isNodeEditable(ctx, nxt)) {
            JS_FreeValue(ctx, nxt);
            break;
        }
        const ntag = getNodeTagLower(ctx, nxt, alloc);
        const same = std.mem.eql(u8, ftag, ntag);
        if (ntag.len > 0) unsafe { alloc.free(ntag); }
        if (!same) {
            JS_FreeValue(ctx, nxt);
            break;
        }
        let mguard: usize = 0;
        while (delGetChildCount(ctx, nxt) > 0 && mguard < 4096) : (mguard += 1) {
            const ch = delGetChildAt(ctx, nxt, 0);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            delAppendChild(ctx, first_list, ch);
            JS_FreeValue(ctx, ch);
        }
        delRemoveChild(ctx, parent, nxt);
        JS_FreeValue(ctx, nxt);
        merged_any = true;
    }
    return merged_any;
}


fn delHasStyleProp(ctx: *JSContext, elem: JSValue, prop_name: []const u8, alloc: std.mem.Allocator): bool {
    if (v := extractStyleAttrPropExact(ctx, elem, prop_name, alloc)) {
        unsafe { alloc.free(v); }
        return true;
    }
    return false;
}

fn delRewriteStyleColor(ctx: *JSContext, elem: JSValue, replacement_color: []const u8, alloc: std.mem.Allocator) {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return;
    if (st_raw := callGetAttributeExact(ctx, elem, "style", alloc)) {
        defer unsafe { alloc.free(st_raw); }
        let kept = OwnedBytes.init(std.heap.c_allocator);
        defer kept.deinit();
        let replaced = false;
        let it = std.mem.splitScalar(u8, st_raw, ';');
        while (decl := it.next()) {
            const trimmed = std.mem.trim(u8, decl, " \t\r\n");
            if (trimmed.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
                const prop = std.mem.trim(u8, trimmed[0..colon], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(prop, "color")) {
                    if (replacement_color.len > 0 && !replaced) {
                        if (kept.items.len > 0) kept.appendSlice("; ") catch {};
                        kept.appendSlice("color:") catch {};
                        kept.appendSlice(replacement_color) catch {};
                        replaced = true;
                    }
                    continue;
                }
            }
            if (kept.items.len > 0) kept.appendSlice("; ") catch {};
            kept.appendSlice(trimmed) catch {};
        }
        if (kept.items.len == 0) {
            callRemoveAttribute(ctx, elem, "style");
        } else {
            callSetAttribute(ctx, elem, "style", kept.items);
        }
    }
}


fn delPreserveInlineStyleOnMerge(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    dst_block: JSValue,
    src_block: JSValue,
    style_with_css: bool,
    alloc: std.mem.Allocator,
) {
    if (!jsIsObj(doc) || !JS_IsFunction(ctx, ce_fn)) return;
    const dst_color: []u8 = if (jsIsObj(dst_block)) outdentExtractStyleColor(ctx, dst_block, alloc) else [];
    defer if (dst_color.len > 0) unsafe { alloc.free(dst_color); }
    const src_color: []u8 = if (jsIsObj(src_block)) outdentExtractStyleColor(ctx, src_block, alloc) else [];
    defer if (src_color.len > 0) unsafe { alloc.free(src_color); }

    if (dst_color.len > 0 && src_color.len == 0) {
        delRewriteStyleColor(ctx, dst_block, "", alloc);
        outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, dst_block, dst_color, style_with_css, alloc);
    } else if (src_color.len > 0 && (dst_color.len == 0 || !colorsMatchCss(dst_color, src_color))) {
        delRewriteStyleColor(ctx, src_block, "", alloc);
        outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, src_block, src_color, style_with_css, alloc);
        if (dst_color.len > 0) {
            const norm_dst = normalizeColorForCommand(dst_color, alloc);
            defer if (norm_dst.len > 0) unsafe { alloc.free(norm_dst); }
            if (norm_dst.len > 0) {
                delRewriteStyleColor(ctx, dst_block, norm_dst, alloc);
            }
        }
    }

    let empty_sel: [0]JSValue = [];
    if (jsIsObj(dst_block) && (delHasStyleProp(ctx, dst_block, "text-decoration", alloc) || delHasStyleProp(ctx, dst_block, "text-decoration-line", alloc))) {
        rfPushDownBlockInlineStyles(ctx, doc, ce_fn, dst_block, empty_sel[0..0], style_with_css, alloc);
    }
    if (jsIsObj(src_block) && (delHasStyleProp(ctx, src_block, "text-decoration", alloc) || delHasStyleProp(ctx, src_block, "text-decoration-line", alloc))) {
        rfPushDownBlockInlineStyles(ctx, doc, ce_fn, src_block, empty_sel[0..0], style_with_css, alloc);
    }
}


fn delRemoveTrailingComments(ctx: *JSContext, container: JSValue) {
    if (!jsIsObj(container) || !isNodeEditable(ctx, container)) return;
    let guard: usize = 0;
    while (guard < 128) : (guard += 1) {
        const lc = getPropCStr(ctx, container, "lastChild");
        if (!jsIsObj(lc) || getPropInt(ctx, lc, "nodeType", 0) != 8) {
            JS_FreeValue(ctx, lc);
            break;
        }
        delRemoveChild(ctx, container, lc);
        JS_FreeValue(ctx, lc);
    }
}


fn delRemoveCommentsBetween(ctx: *JSContext, dst_block: JSValue, right_target: JSValue, host: JSValue) {
    if (!jsIsObj(dst_block)) return;
    delRemoveTrailingComments(ctx, dst_block);
    let cur = unsafe { JS_DupValue(ctx, dst_block) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (isNodeEditable(ctx, p)) {
            let sib = getPropCStr(ctx, cur, "nextSibling");
            let sguard: usize = 0;
            while (jsIsObj(sib) && sguard < 128) : (sguard += 1) {
                if (jsIsObj(right_target) && jsStrictEq(sib, right_target)) break;
                if (getPropInt(ctx, sib, "nodeType", 0) != 8) break;
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                delRemoveChild(ctx, p, sib);
                JS_FreeValue(ctx, sib);
                sib = nxt;
            }
            JS_FreeValue(ctx, sib);
        }
        const is_lca = (jsIsObj(right_target) && delIsAncestorOrSelf(ctx, p, right_target)) ||
            (jsIsObj(host) && jsStrictEq(p, host));
        JS_FreeValue(ctx, cur);
        cur = p;
        if (is_lca) break;
    }
    JS_FreeValue(ctx, cur);
}


pub fn delMergeBlocks(ctx: *JSContext, doc: JSValue, range: JSValue, dst_block: JSValue, src_block: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(dst_block) || !jsIsObj(src_block)) return;
    if (jsStrictEq(dst_block, src_block)) return;
    delRemoveCommentsBetween(ctx, dst_block, src_block, host);
    const skip_src_br = delBlockHasOnlyPlaceholderBr(ctx, src_block, alloc);
    if (!skip_src_br) {
        delStripTrailingPlaceholderBr(ctx, dst_block, alloc);
    } else if (!delBlockHasOnlyPlaceholderBr(ctx, dst_block, alloc)) {
        let last_ch = getPropCStr(ctx, dst_block, "lastChild");
        let lguard: usize = 0;
        while (jsIsObj(last_ch) && lguard < 64) : (lguard += 1) {
            const lnt = getPropInt(ctx, last_ch, "nodeType", 0);
            if (lnt == 8 || (lnt == 3 && delIsSkippableTextNode(ctx, last_ch, alloc)) ||
                (lnt == 1 && delIsInvisibleElem(ctx, last_ch, alloc)))
            {
                const lp = getPropCStr(ctx, last_ch, "previousSibling");
                JS_FreeValue(ctx, last_ch);
                last_ch = lp;
                continue;
            }
            break;
        }
        const should_strip = jsIsObj(last_ch) &&
            delIsInlinePlaceholderBr(ctx, last_ch, alloc) &&
            itHasVisibleBeforeInBlock(ctx, last_ch, host, alloc);
        JS_FreeValue(ctx, last_ch);
        if (should_strip) {
            delStripTrailingPlaceholderBr(ctx, dst_block, alloc);
        }
    }

    if (ipIsFlexOrGridDisplay(ctx, dst_block, alloc) &&
        !ipIsFlexOrGridDisplay(ctx, src_block, alloc) &&
        isBlockNodeForEditing(ctx, src_block) &&
        isNodeEditable(ctx, dst_block) &&
        !delIsTableBoundaryElem(ctx, dst_block, alloc) &&
        (delGetChildCount(ctx, dst_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, dst_block)))
    {
        const dst_parent = getPropCStr(ctx, dst_block, "parentNode");
        if (jsIsObj(dst_parent) && isNodeEditable(ctx, dst_parent) &&
            (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, dst_parent)))
        {
            delRemoveChild(ctx, dst_parent, dst_block);
            delPruneEmptyBlocksUpTo(ctx, dst_parent, src_block, host, alloc);
            let caret_start = getPropCStr(ctx, src_block, "firstChild");
            let csg: usize = 0;
            while (jsIsObj(caret_start) && csg < 32) : (csg += 1) {
                const snt = getPropInt(ctx, caret_start, "nodeType", 0);
                if (snt == 3) break;
                if (snt == 1 && !isBlockNodeForEditing(ctx, caret_start) &&
                    !delIsVoidLeafTag(ctx, caret_start, alloc) &&
                    isNodeEditable(ctx, caret_start))
                {
                    const inner_first = getPropCStr(ctx, caret_start, "firstChild");
                    if (jsIsObj(inner_first)) {
                        JS_FreeValue(ctx, caret_start);
                        caret_start = inner_first;
                        continue;
                    }
                    JS_FreeValue(ctx, inner_first);
                }
                break;
            }
            if (jsIsObj(caret_start) && getPropInt(ctx, caret_start, "nodeType", 0) == 3) {
                setRangeEndpoints(ctx, range, caret_start, 0, caret_start, 0);
            } else {
                setRangeEndpoints(ctx, range, src_block, 0, src_block, 0);
            }
            JS_FreeValue(ctx, caret_start);
            JS_FreeValue(ctx, dst_parent);
            return;
        }
        JS_FreeValue(ctx, dst_parent);
    }

    let caret_node = getPropCStr(ctx, dst_block, "lastChild");
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    let cdesc_guard: usize = 0;
    while (jsIsObj(caret_node) && cdesc_guard < 32) : (cdesc_guard += 1) {
        const cnt = getPropInt(ctx, caret_node, "nodeType", 0);
        if (cnt == 3) {
            caret_in_text = true;
            caret_text_off = getNodeTextLen(ctx, caret_node);
            break;
        }
        if (cnt == 1 && !isBlockNodeForEditing(ctx, caret_node) &&
            !delIsVoidLeafTag(ctx, caret_node, alloc) &&
            isNodeEditable(ctx, caret_node)) {
            const inner_last = getPropCStr(ctx, caret_node, "lastChild");
            if (jsIsObj(inner_last)) {
                JS_FreeValue(ctx, caret_node);
                caret_node = inner_last;
                continue;
            }
            JS_FreeValue(ctx, inner_last);
        }
        break;
    }

    if (jsIsObj(doc)) {
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        delPreserveInlineStyleOnMerge(ctx, doc, ce_fn, dst_block, src_block, style_with_css, alloc);
    }

    const merge_idx = delGetChildCount(ctx, dst_block);

    if (!skip_src_br && ipIsFlexOrGridDisplay(ctx, src_block, alloc)) {
        let first_item = delGetChildAt(ctx, src_block, 0);
        let fguard: usize = 0;
        while (jsIsObj(first_item) && fguard < 64) : (fguard += 1) {
            const fnt = getPropInt(ctx, first_item, "nodeType", 0);
            if (fnt == 8 || (fnt == 3 && delIsSkippableTextNode(ctx, first_item, alloc))) {
                const fn_next = getPropCStr(ctx, first_item, "nextSibling");
                JS_FreeValue(ctx, first_item);
                first_item = fn_next;
                continue;
            }
            break;
        }
        let has_other_item = false;
        if (jsIsObj(first_item)) {
            let sib = getPropCStr(ctx, first_item, "nextSibling");
            let oguard: usize = 0;
            while (jsIsObj(sib) && oguard < 64) : (oguard += 1) {
                const snt = getPropInt(ctx, sib, "nodeType", 0);
                if (snt == 8 || (snt == 3 && delIsSkippableTextNode(ctx, sib, alloc))) {
                    const sn = getPropCStr(ctx, sib, "nextSibling");
                    JS_FreeValue(ctx, sib);
                    sib = sn;
                    continue;
                }
                has_other_item = true;
                break;
            }
            JS_FreeValue(ctx, sib);
        }
        if (jsIsObj(first_item) &&
            getPropInt(ctx, first_item, "nodeType", 0) == 1 &&
            isNodeEditable(ctx, first_item) &&
            !delIsTableBoundaryElem(ctx, first_item, alloc) &&
            !delIsVoidLeafTag(ctx, first_item, alloc) &&
            delGetChildCount(ctx, first_item) > 0)
        {
            const skip_item_br = delBlockHasOnlyPlaceholderBr(ctx, first_item, alloc);
            if (!skip_item_br) {
                let mguard: usize = 0;
                while (delGetChildCount(ctx, first_item) > 0 && mguard < 4096) : (mguard += 1) {
                    const ch = delGetChildAt(ctx, first_item, 0);
                    if (!jsIsObj(ch)) {
                        JS_FreeValue(ctx, ch);
                        break;
                    }
                    if (getPropInt(ctx, ch, "nodeType", 0) == 8) {
                        delRemoveChild(ctx, first_item, ch);
                        JS_FreeValue(ctx, ch);
                        continue;
                    }
                    delAppendChild(ctx, dst_block, ch);
                    JS_FreeValue(ctx, ch);
                }
            }
            delRemoveChild(ctx, src_block, first_item);
            let inserted_placeholder_br = false;
            if (delGetChildCount(ctx, dst_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, dst_block)) {
                delStripEmptyTextChildren(ctx, dst_block);
                delEnsureBlockPlaceholderBr(ctx, doc, range, dst_block, alloc);
                inserted_placeholder_br = true;
            }
            if (!has_other_item) {
                const src_parent = getPropCStr(ctx, src_block, "parentNode");
                if (jsIsObj(src_parent)) {
                    const src_idx = delGetIndexInParent(ctx, src_block, src_parent);
                    delRemoveChild(ctx, src_parent, src_block);
                    delPruneEmptyBlocksUpTo(ctx, src_parent, dst_block, host, alloc);
                    if (src_idx > 0) {
                        const prev_after = delGetChildAt(ctx, src_parent, src_idx - 1);
                        if (jsIsObj(prev_after)) {
                            * = delMergeAdjacentSameLists(ctx, prev_after, alloc);
                        }
                        JS_FreeValue(ctx, prev_after);
                    }
                }
                JS_FreeValue(ctx, src_parent);
            }
            if (!inserted_placeholder_br) {
                if (caret_in_text) {
                    setRangeEndpoints(ctx, range, caret_node, caret_text_off, caret_node, caret_text_off);
                } else {
                    setRangeEndpoints(ctx, range, dst_block, merge_idx, dst_block, merge_idx);
                }
            }
            JS_FreeValue(ctx, first_item);
            JS_FreeValue(ctx, caret_node);
            return;
        }
        JS_FreeValue(ctx, first_item);
    }

    if (!skip_src_br) {
        let mguard: usize = 0;
        while (delGetChildCount(ctx, src_block) > 0 && mguard < 4096) : (mguard += 1) {
            const ch = delGetChildAt(ctx, src_block, 0);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            if (getPropInt(ctx, ch, "nodeType", 0) == 8) {
                delRemoveChild(ctx, src_block, ch);
                JS_FreeValue(ctx, ch);
                continue;
            }
            delAppendChild(ctx, dst_block, ch);
            JS_FreeValue(ctx, ch);
        }
    }
    let inserted_placeholder_br = false;
    if (delGetChildCount(ctx, dst_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, dst_block)) {
        delStripEmptyTextChildren(ctx, dst_block);
        delEnsureBlockPlaceholderBr(ctx, doc, range, dst_block, alloc);
        inserted_placeholder_br = true;
    }

    const src_parent = getPropCStr(ctx, src_block, "parentNode");
    if (jsIsObj(src_parent)) {
        const src_idx = delGetIndexInParent(ctx, src_block, src_parent);
        delRemoveChild(ctx, src_parent, src_block);
        delPruneEmptyBlocksUpTo(ctx, src_parent, dst_block, host, alloc);
        if (src_idx > 0) {
            const prev_after = delGetChildAt(ctx, src_parent, src_idx - 1);
            if (jsIsObj(prev_after)) {
                * = delMergeAdjacentSameLists(ctx, prev_after, alloc);
            }
            JS_FreeValue(ctx, prev_after);
        }
    }
    JS_FreeValue(ctx, src_parent);

    if (!inserted_placeholder_br) {
        if (caret_in_text) {
            setRangeEndpoints(ctx, range, caret_node, caret_text_off, caret_node, caret_text_off);
        } else {
            setRangeEndpoints(ctx, range, dst_block, merge_idx, dst_block, merge_idx);
        }
    }
    JS_FreeValue(ctx, caret_node);
}


pub fn delMergeInlineRunIntoBlock(ctx: *JSContext, doc: JSValue, range: JSValue, dst_block: JSValue, start_inline: JSValue, parent_of_inline: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(dst_block) || !jsIsObj(start_inline) || !jsIsObj(parent_of_inline)) return;
    delRemoveCommentsBetween(ctx, dst_block, start_inline, host);
    delStripTrailingPlaceholderBr(ctx, dst_block, alloc);

    let caret_node = getPropCStr(ctx, dst_block, "lastChild");
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    let cdesc_guard: usize = 0;
    while (jsIsObj(caret_node) && cdesc_guard < 32) : (cdesc_guard += 1) {
        const cnt = getPropInt(ctx, caret_node, "nodeType", 0);
        if (cnt == 3) {
            caret_in_text = true;
            caret_text_off = getNodeTextLen(ctx, caret_node);
            break;
        }
        if (cnt == 1 && !isBlockNodeForEditing(ctx, caret_node) &&
            !delIsVoidLeafTag(ctx, caret_node, alloc) &&
            isNodeEditable(ctx, caret_node)) {
            const inner_last = getPropCStr(ctx, caret_node, "lastChild");
            if (jsIsObj(inner_last)) {
                JS_FreeValue(ctx, caret_node);
                caret_node = inner_last;
                continue;
            }
            JS_FreeValue(ctx, inner_last);
        }
        break;
    }

    if (jsIsObj(doc)) {
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        const dst_init_color = outdentExtractStyleColor(ctx, dst_block, alloc);
        let preserved_color = (dst_init_color.len > 0);
        if (dst_init_color.len > 0) unsafe { alloc.free(dst_init_color); }
        delPreserveInlineStyleOnMerge(ctx, doc, ce_fn, dst_block, jsNull(), style_with_css, alloc);

        let anc = getPropCStr(ctx, dst_block, "parentNode");
        let aguards: usize = 0;
        while (jsIsObj(anc) && aguards < 32) : (aguards += 1) {
            if (jsStrictEq(anc, parent_of_inline)) break;
            if (jsIsObj(host) && jsStrictEq(anc, host)) break;
            if (delGetChildCount(ctx, anc) != 1) break;
            const anc_color = outdentExtractStyleColor(ctx, anc, alloc);
            if (anc_color.len > 0) {
                delRewriteStyleColor(ctx, anc, "", alloc);
                if (!preserved_color) {
                    outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, dst_block, anc_color, style_with_css, alloc);
                    preserved_color = true;
                }
                unsafe { alloc.free(anc_color); }
            }
            const next_anc = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(ctx, anc);
    }

    const merge_idx = delGetChildCount(ctx, dst_block);

    let to_move = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &to_move);
    let trailing_br = jsNull();
    defer JS_FreeValue(ctx, trailing_br);
    let cur = unsafe { JS_DupValue(ctx, start_inline) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 1024) : (guard += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (delIsBrNode(ctx, cur, alloc)) {
                trailing_br = unsafe { JS_DupValue(ctx, cur) };
                break;
            }
            if (isBlockNodeForEditing(ctx, cur) || delIsTableBoundaryElem(ctx, cur, alloc)) {
                break;
            }
        }
        to_move.push(unsafe { JS_DupValue(ctx, cur) }) catch break;
        const nxt = getPropCStr(ctx, cur, "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);

    let i: usize = 0;
    while (i < to_move.items.len) : (i += 1) {
        const ch = to_move.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) == 8) {
            delRemoveChild(ctx, parent_of_inline, ch);
            continue;
        }
        delAppendChild(ctx, dst_block, ch);
    }
    if (jsIsObj(trailing_br)) {
        delRemoveChild(ctx, parent_of_inline, trailing_br);
    }

    if (caret_in_text) {
        setRangeEndpoints(ctx, range, caret_node, caret_text_off, caret_node, caret_text_off);
    } else {
        setRangeEndpoints(ctx, range, dst_block, merge_idx, dst_block, merge_idx);
    }
    JS_FreeValue(ctx, caret_node);
}


pub fn delUnwrapBlockBefore(ctx: *JSContext, doc: JSValue, range: JSValue, insert_parent: JSValue, ref_block: JSValue, inner_src_block: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(insert_parent) || !jsIsObj(ref_block) || !jsIsObj(inner_src_block)) return;
    if (isNodeEditable(ctx, insert_parent)) {
        let c_prev = getPropCStr(ctx, ref_block, "previousSibling");
        let cguard: usize = 0;
        while (jsIsObj(c_prev) && cguard < 128) : (cguard += 1) {
            if (getPropInt(ctx, c_prev, "nodeType", 0) != 8) break;
            const pp = getPropCStr(ctx, c_prev, "previousSibling");
            delRemoveChild(ctx, insert_parent, c_prev);
            JS_FreeValue(ctx, c_prev);
            c_prev = pp;
        }
        JS_FreeValue(ctx, c_prev);
    }
    let prev_sib = getPropCStr(ctx, ref_block, "previousSibling");
    if (jsIsObj(prev_sib) && getPropInt(ctx, prev_sib, "nodeType", 0) == 1 && delIsBrNode(ctx, prev_sib, alloc)) {
        let prev_prev = getPropCStr(ctx, prev_sib, "previousSibling");
        let pp_guard: usize = 0;
        while (jsIsObj(prev_prev) && pp_guard < 64) : (pp_guard += 1) {
            const pp_nt = getPropInt(ctx, prev_prev, "nodeType", 0);
            if (pp_nt == 8 || (pp_nt == 3 && getNodeTextLen(ctx, prev_prev) == 0)) {
                const nxt_pp = getPropCStr(ctx, prev_prev, "previousSibling");
                JS_FreeValue(ctx, prev_prev);
                prev_prev = nxt_pp;
                continue;
            }
            break;
        }
        let prev_prev_is_inline = false;
        if (jsIsObj(prev_prev)) {
            const pp_nt = getPropInt(ctx, prev_prev, "nodeType", 0);
            if (pp_nt == 3) {
                prev_prev_is_inline = true;
            } else if (pp_nt == 1 && !isBlockNodeForEditing(ctx, prev_prev) && !delIsBrNode(ctx, prev_prev, alloc) && !delIsTableBoundaryElem(ctx, prev_prev, alloc)) {
                prev_prev_is_inline = true;
            }
        }
        if (!prev_prev_is_inline && !delBlockHasOnlyPlaceholderBr(ctx, inner_src_block, alloc) && delGetChildCount(ctx, inner_src_block) > 0) {
            delRemoveChild(ctx, insert_parent, prev_sib);
            JS_FreeValue(ctx, prev_prev);
            JS_FreeValue(ctx, prev_sib);
            const first_ch = delGetChildAt(ctx, inner_src_block, 0);
            if (jsIsObj(first_ch) && getPropInt(ctx, first_ch, "nodeType", 0) == 3) {
                setRangeEndpoints(ctx, range, first_ch, 0, first_ch, 0);
            } else {
                setRangeEndpoints(ctx, range, inner_src_block, 0, inner_src_block, 0);
            }
            JS_FreeValue(ctx, first_ch);
            return;
        }
        if (prev_prev_is_inline) {
            delRemoveChild(ctx, insert_parent, prev_sib);
            JS_FreeValue(ctx, prev_sib);
            prev_sib = prev_prev;
        } else {
            JS_FreeValue(ctx, prev_prev);
        }
    }
    const ref_idx = delGetIndexInParent(ctx, ref_block, insert_parent);
    if (jsIsObj(prev_sib)) {
        delStripTrailingPlaceholderBr(ctx, prev_sib, alloc);
    }
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    let cdesc_guard: usize = 0;
    while (jsIsObj(prev_sib) && cdesc_guard < 32) : (cdesc_guard += 1) {
        const cnt = getPropInt(ctx, prev_sib, "nodeType", 0);
        if (cnt == 3) {
            caret_in_text = true;
            caret_text_off = getNodeTextLen(ctx, prev_sib);
            break;
        }
        if (cnt == 1 && !isBlockNodeForEditing(ctx, prev_sib) &&
            !delIsVoidLeafTag(ctx, prev_sib, alloc) &&
            isNodeEditable(ctx, prev_sib))
        {
            const inner_last = getPropCStr(ctx, prev_sib, "lastChild");
            if (jsIsObj(inner_last)) {
                JS_FreeValue(ctx, prev_sib);
                prev_sib = inner_last;
                continue;
            }
            JS_FreeValue(ctx, inner_last);
        }
        break;
    }

    if (jsIsObj(doc)) {
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        const inner_col = outdentExtractStyleColor(ctx, inner_src_block, alloc);
        const has_inner_col = (inner_col.len > 0);
        if (inner_col.len > 0) unsafe { alloc.free(inner_col); }
        delPreserveInlineStyleOnMerge(ctx, doc, ce_fn, jsNull(), inner_src_block, style_with_css, alloc);
        if (!has_inner_col && !jsStrictEq(inner_src_block, ref_block)) {
            let anc = getPropCStr(ctx, inner_src_block, "parentNode");
            let aguards: usize = 0;
            while (jsIsObj(anc) && aguards < 32) : (aguards += 1) {
                const anc_col = outdentExtractStyleColor(ctx, anc, alloc);
                if (anc_col.len > 0) {
                    outdentWrapLiChildrenWithColor(ctx, doc, ce_fn, inner_src_block, anc_col, style_with_css, alloc);
                    unsafe { alloc.free(anc_col); }
                    break;
                }
                if (jsStrictEq(anc, ref_block) || (jsIsObj(host) && jsStrictEq(anc, host))) break;
                const next_anc = getPropCStr(ctx, anc, "parentNode");
                JS_FreeValue(ctx, anc);
                anc = next_anc;
            }
            JS_FreeValue(ctx, anc);
        }
    }

    const skip_src_br = delBlockHasOnlyPlaceholderBr(ctx, inner_src_block, alloc);
    if (!skip_src_br && ipIsFlexOrGridDisplay(ctx, inner_src_block, alloc)) {
        let first_item = delGetChildAt(ctx, inner_src_block, 0);
        let fguard: usize = 0;
        while (jsIsObj(first_item) && fguard < 64) : (fguard += 1) {
            const fnt = getPropInt(ctx, first_item, "nodeType", 0);
            if (fnt == 8 || (fnt == 3 && delIsSkippableTextNode(ctx, first_item, alloc))) {
                const fn_next = getPropCStr(ctx, first_item, "nextSibling");
                JS_FreeValue(ctx, first_item);
                first_item = fn_next;
                continue;
            }
            break;
        }
        if (jsIsObj(first_item) &&
            getPropInt(ctx, first_item, "nodeType", 0) == 1 &&
            isNodeEditable(ctx, first_item) &&
            !delIsTableBoundaryElem(ctx, first_item, alloc) &&
            !delIsVoidLeafTag(ctx, first_item, alloc) &&
            delGetChildCount(ctx, first_item) > 0)
        {
            const skip_item_br = delBlockHasOnlyPlaceholderBr(ctx, first_item, alloc);
            if (!skip_item_br) {
                let mguard: usize = 0;
                while (delGetChildCount(ctx, first_item) > 0 && mguard < 4096) : (mguard += 1) {
                    const ch = delGetChildAt(ctx, first_item, 0);
                    if (!jsIsObj(ch)) {
                        JS_FreeValue(ctx, ch);
                        break;
                    }
                    if (getPropInt(ctx, ch, "nodeType", 0) == 8) {
                        delRemoveChild(ctx, first_item, ch);
                        JS_FreeValue(ctx, ch);
                        continue;
                    }
                    delInsertBefore(ctx, insert_parent, ch, ref_block);
                    JS_FreeValue(ctx, ch);
                }
            }
            delRemoveChild(ctx, inner_src_block, first_item);
            if (delGetChildCount(ctx, inner_src_block) == 0) {
                const src_parent = getPropCStr(ctx, inner_src_block, "parentNode");
                if (jsIsObj(src_parent)) {
                    delRemoveChild(ctx, src_parent, inner_src_block);
                    if (!jsStrictEq(inner_src_block, ref_block)) {
                        delPruneEmptyBlocksUpTo(ctx, src_parent, insert_parent, host, alloc);
                    }
                }
                JS_FreeValue(ctx, src_parent);
            }
            if (caret_in_text) {
                setRangeEndpoints(ctx, range, prev_sib, caret_text_off, prev_sib, caret_text_off);
            } else {
                setRangeEndpoints(ctx, range, insert_parent, ref_idx, insert_parent, ref_idx);
            }
            JS_FreeValue(ctx, first_item);
            JS_FreeValue(ctx, prev_sib);
            return;
        }
        JS_FreeValue(ctx, first_item);
    }
    const after_ref_orig = getPropCStr(ctx, ref_block, "nextSibling");
    defer JS_FreeValue(ctx, after_ref_orig);
    if (!skip_src_br) {
        let mguard: usize = 0;
        while (delGetChildCount(ctx, inner_src_block) > 0 && mguard < 4096) : (mguard += 1) {
            const ch = delGetChildAt(ctx, inner_src_block, 0);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            const ch_nt = getPropInt(ctx, ch, "nodeType", 0);
            if (ch_nt == 8) {
                delRemoveChild(ctx, inner_src_block, ch);
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (ch_nt == 1 && delIsBrNode(ctx, ch, alloc)) {
                delRemoveChild(ctx, inner_src_block, ch);
                JS_FreeValue(ctx, ch);
                break;
            }
            if (ch_nt == 1 && (isBlockNodeForEditing(ctx, ch) || delIsTableBoundaryElem(ctx, ch, alloc))) {
                JS_FreeValue(ctx, ch);
                break;
            }
            delInsertBefore(ctx, insert_parent, ch, ref_block);
            JS_FreeValue(ctx, ch);
        }
    }

    if (skip_src_br || delGetChildCount(ctx, inner_src_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, inner_src_block)) {
        const src_parent = getPropCStr(ctx, inner_src_block, "parentNode");
        if (jsIsObj(src_parent)) {
            delRemoveChild(ctx, src_parent, inner_src_block);
            if (!jsStrictEq(inner_src_block, ref_block)) {
                delPruneEmptyBlocksUpTo(ctx, src_parent, insert_parent, host, alloc);
            }
        }
        JS_FreeValue(ctx, src_parent);
    }

    const rb_parent_after = getPropCStr(ctx, ref_block, "parentNode");
    const ref_was_removed = !jsIsObj(rb_parent_after);
    JS_FreeValue(ctx, rb_parent_after);
    if (ref_was_removed && jsIsObj(after_ref_orig) && jsIsObj(doc)) {
        let aft_vis = unsafe { JS_DupValue(ctx, after_ref_orig) };
        let av_guard: usize = 0;
        while (jsIsObj(aft_vis) && av_guard < 64) : (av_guard += 1) {
            const av_nt = getPropInt(ctx, aft_vis, "nodeType", 0);
            if (av_nt == 8 || (av_nt == 3 && getNodeTextLen(ctx, aft_vis) == 0)) {
                const nxt_av = getPropCStr(ctx, aft_vis, "nextSibling");
                JS_FreeValue(ctx, aft_vis);
                aft_vis = nxt_av;
                continue;
            }
            break;
        }
        let need_sep_br = false;
        if (jsIsObj(aft_vis)) {
            const av_nt = getPropInt(ctx, aft_vis, "nodeType", 0);
            if (av_nt == 3) {
                need_sep_br = true;
            } else if (av_nt == 1 && !isBlockNodeForEditing(ctx, aft_vis) && !delIsBrNode(ctx, aft_vis, alloc) && !delIsTableBoundaryElem(ctx, aft_vis, alloc)) {
                need_sep_br = true;
            }
        }
        JS_FreeValue(ctx, aft_vis);
        if (need_sep_br) {
            const ce_fn_br = getPropCStr(ctx, doc, "createElement");
            if (JS_IsFunction(ctx, ce_fn_br)) {
                const bj_br = jsNewString(ctx, "br");
                let bca_br: [1]JSValue = [bj_br];
                const br_el = unsafe { JS_Call(ctx, ce_fn_br, doc, 1, @ptrCast(&bca_br[0])) };
                JS_FreeValue(ctx, bj_br);
                if (!jsIsException(br_el)) {
                    delInsertBefore(ctx, insert_parent, br_el, after_ref_orig);
                    JS_FreeValue(ctx, br_el);
                } else {
                    * = JS_GetException(ctx);
                }
            }
            JS_FreeValue(ctx, ce_fn_br);
        }
    }

    if (caret_in_text) {
        setRangeEndpoints(ctx, range, prev_sib, caret_text_off, prev_sib, caret_text_off);
    } else {
        setRangeEndpoints(ctx, range, insert_parent, ref_idx, insert_parent, ref_idx);
    }
    JS_FreeValue(ctx, prev_sib);
}


pub fn delFindNextSiblingClimbing(ctx: *JSContext, start_block: JSValue, host: JSValue, alloc: std.mem.Allocator, out_parent: *JSValue): JSValue {
    let cur = unsafe { JS_DupValue(ctx, start_block) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const up = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(up)) {
            JS_FreeValue(ctx, up);
            break;
        }
        let sib = getPropCStr(ctx, cur, "nextSibling");
        let sguard: usize = 0;
        while (jsIsObj(sib) && sguard < 128) : (sguard += 1) {
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 8) {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            if (nt == 3 && delIsSkippableTextNode(ctx, sib, alloc)) {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, sib, alloc)) {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            if (nt == 1 && isNodeEditable(ctx, sib) &&
                !delIsVoidLeafTag(ctx, sib, alloc) &&
                !delIsTableBoundaryElem(ctx, sib, alloc) &&
                delGetChildCount(ctx, sib) == 0)
            {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                if (isNodeEditable(ctx, up)) {
                    delRemoveChild(ctx, up, sib);
                }
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            out_parent.* = up;
            JS_FreeValue(ctx, cur);
            return sib;
        }
        JS_FreeValue(ctx, sib);
        JS_FreeValue(ctx, cur);
        cur = up;
    }
    JS_FreeValue(ctx, cur);
    out_parent.* = jsNull();
    return jsNull();
}


pub fn delHasInlineBeforeIdx(ctx: *JSContext, parent: JSValue, idx: i32, alloc: std.mem.Allocator): bool {
    let i: i32 = idx - 1;
    let guard: usize = 0;
    while (i >= 0 && guard < 128) : (guard += 1) {
        const ch = delGetChildAt(ctx, parent, i);
        i -= 1;
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return true;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            const is_blk = isBlockNodeForEditing(ctx, ch);
            JS_FreeValue(ctx, ch);
            return !is_blk;
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}


pub fn delMergeNextIntoBlock(ctx: *JSContext, doc: JSValue, range: JSValue, start_block: JSValue, next_sib: JSValue, up_parent: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(next_sib)) return false;
    if (delIsTableBoundaryElem(ctx, next_sib, alloc)) return true;
    if (delIsBrNode(ctx, next_sib, alloc)) {
        delRemoveChild(ctx, up_parent, next_sib);
        if (delGetChildCount(ctx, start_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, start_block)) {
            delStripEmptyTextChildren(ctx, start_block);
            delEnsureBlockPlaceholderBr(ctx, doc, range, start_block, alloc);
        }
        return true;
    }
    if (getPropInt(ctx, next_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, next_sib)) {
        const is_nonedit_list_or_li =
            (outdentIsListElem(ctx, next_sib, alloc) && (!isNodeEditable(ctx, next_sib) || delHasOnlyNonEditableChildren(ctx, next_sib, alloc))) ||
            (!isNodeEditable(ctx, next_sib) && outdentIsLiElem(ctx, next_sib, alloc));
        if (is_nonedit_list_or_li) {
            if (jsIsObj(up_parent) && isNodeEditable(ctx, up_parent)) {
                delRemoveChild(ctx, up_parent, next_sib);
                let after_parent = jsNull();
                const after_sib = delFindNextSiblingClimbing(ctx, start_block, host, alloc, *after_parent);
                if (jsIsObj(after_sib) && !delIsTableBoundaryElem(ctx, after_sib, alloc)) {
                    if (getPropInt(ctx, after_sib, "nodeType", 0) == 1 &&
                        isBlockNodeForEditing(ctx, after_sib) &&
                        isNodeEditable(ctx, after_sib) &&
                        !(outdentIsListElem(ctx, after_sib, alloc) && delHasOnlyNonEditableChildren(ctx, after_sib, alloc)))
                    {
                        const inner_after = delDeepestFirstBlock(ctx, after_sib, alloc);
                        delStripBoundarySpacesBeforeMerge(ctx, start_block, inner_after, alloc);
                        delMergeBlocks(ctx, doc, range, start_block, inner_after, host, style_with_css, alloc);
                        JS_FreeValue(ctx, inner_after);
                    }
                }
                JS_FreeValue(ctx, after_sib);
                JS_FreeValue(ctx, after_parent);
            }
            return true;
        }
        if (isNodeEditable(ctx, next_sib)) {
            if (jsIsObj(up_parent) && isNodeEditable(ctx, up_parent)) {
                let prev_ws = getPropCStr(ctx, next_sib, "previousSibling");
                let wguard: usize = 0;
                while (jsIsObj(prev_ws) && wguard < 64) : (wguard += 1) {
                    const pnt = getPropInt(ctx, prev_ws, "nodeType", 0);
                    if (pnt == 3 && delIsSkippableTextNode(ctx, prev_ws, alloc)) {
                        const pp = getPropCStr(ctx, prev_ws, "previousSibling");
                        delRemoveChild(ctx, up_parent, prev_ws);
                        JS_FreeValue(ctx, prev_ws);
                        prev_ws = pp;
                        continue;
                    }
                    break;
                }
                JS_FreeValue(ctx, prev_ws);
            }
            const inner_next = delDeepestFirstBlock(ctx, next_sib, alloc);
            delStripBoundarySpacesBeforeMerge(ctx, start_block, inner_next, alloc);
            delMergeBlocks(ctx, doc, range, start_block, inner_next, host, style_with_css, alloc);
            JS_FreeValue(ctx, inner_next);
        }
        return true;
    }
    delMergeInlineRunIntoBlock(ctx, doc, range, start_block, next_sib, up_parent, host, style_with_css, alloc);
    return true;
}


pub fn delFindEnclosingBlock(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = unsafe { JS_DupValue(ctx, node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, cur)) {
            return cur;
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn delStripEmptyTextChildren(ctx: *JSContext, container: JSValue) {
    let ch = getPropCStr(ctx, container, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(ch) && guard < 1024) : (guard += 1) {
        const nxt = getPropCStr(ctx, ch, "nextSibling");
        if (getPropInt(ctx, ch, "nodeType", 0) == 3 && getNodeTextLen(ctx, ch) == 0) {
            delRemoveChild(ctx, container, ch);
        }
        JS_FreeValue(ctx, ch);
        ch = nxt;
    }
    JS_FreeValue(ctx, ch);
}


pub fn delIsCollapsibleOrNbspOnlyText(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    if (lbGetWhiteSpaceMode(ctx, elem, alloc) == 1) return false;
    let c = getPropCStr(ctx, elem, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(c) && guard < 128) : (guard += 1) {
        if (getPropInt(ctx, c, "nodeType", 0) != 3) {
            JS_FreeValue(ctx, c);
            return false;
        }
        const tv = getPropCStr(ctx, c, "data");
        if (!jsIsUndefined(tv)) {
            if (s := valueToSlice(ctx, tv, alloc)) {
                let i: usize = 0;
                while (i < s.len) {
                    const ch = s[i];
                    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
                        i += 1;
                    } else if (i + 1 < s.len && ch == 0xC2 && s[i + 1] == 0xA0) {
                        i += 2;
                    } else {
                        unsafe { alloc.free(s); }
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, c);
                        return false;
                    }
                }
                unsafe { alloc.free(s); }
            }
        }
        JS_FreeValue(ctx, tv);
        const next = getPropCStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = next;
    }
    const reached_end = !jsIsObj(c);
    JS_FreeValue(ctx, c);
    return reached_end;
}


pub fn delStripWhitespaceTextChildren(ctx: *JSContext, container: JSValue) {
    let ch = getPropCStr(ctx, container, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(ch) && guard < 1024) : (guard += 1) {
        const nxt = getPropCStr(ctx, ch, "nextSibling");
        if (getPropInt(ctx, ch, "nodeType", 0) == 3) {
            delRemoveChild(ctx, container, ch);
        }
        JS_FreeValue(ctx, ch);
        ch = nxt;
    }
    JS_FreeValue(ctx, ch);
}


pub fn delEnsureBlockPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, container: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(container) || getPropInt(ctx, container, "nodeType", 0) != 1) return;
    if (delGetChildCount(ctx, container) != 0) return;
    if (delIsTableCellElem(ctx, container, alloc)) {
        delEnsureTableCellPlaceholderBr(ctx, doc, range, container, alloc);
        return;
    }
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, container, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, container, 0, container, 0);
}


pub fn delHasOnlyNonEditableChildren(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    let has_child = false;
    let ch = getPropCStr(ctx, node, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(ch) && guard < 256) : (guard += 1) {
        const nxt = getPropCStr(ctx, ch, "nextSibling");
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 8 || (nt == 3 && delIsSkippableTextNode(ctx, ch, alloc))) {
            JS_FreeValue(ctx, ch);
            ch = nxt;
            continue;
        }
        has_child = true;
        if (nt != 1 || isNodeEditable(ctx, ch)) {
            JS_FreeValue(ctx, ch);
            JS_FreeValue(ctx, nxt);
            return false;
        }
        JS_FreeValue(ctx, ch);
        ch = nxt;
    }
    JS_FreeValue(ctx, ch);
    return has_child;
}


pub fn delReplaceEmptyHostPWithBr(ctx: *JSContext, doc: JSValue, range: JSValue, blk: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(doc) || !jsIsObj(blk) || !jsIsObj(host)) return false;
    if (getPropInt(ctx, blk, "nodeType", 0) != 1) return false;
    if (delGetChildCount(ctx, blk) != 0) return false;
    const tag = getNodeTagLower(ctx, blk, alloc);
    const is_p = std.mem.eql(u8, tag, "p");
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!is_p) return false;
    const parent = getPropCStr(ctx, blk, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || !jsStrictEq(parent, host)) return false;
    const prev_s = getPropCStr(ctx, blk, "previousSibling");
    const next_s = getPropCStr(ctx, blk, "nextSibling");
    const has_both = jsIsObj(prev_s) && jsIsObj(next_s);
    JS_FreeValue(ctx, prev_s);
    JS_FreeValue(ctx, next_s);
    if (!has_both) return false;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return false;
    }
    const idx = delGetIndexInParent(ctx, blk, host);
    delInsertBefore(ctx, host, br_el, blk);
    delRemoveChild(ctx, host, blk);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, host, idx, host, idx);
    return true;
}


fn delIsListItemTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "dt") || std.mem.eql(u8, tag, "dd");
}


pub fn delIsMatchingListTag(item_tag: []const u8, list_tag: []const u8): bool {
    if (std.mem.eql(u8, item_tag, "li")) {
        return std.mem.eql(u8, list_tag, "ol") || std.mem.eql(u8, list_tag, "ul");
    }
    if (std.mem.eql(u8, item_tag, "dt") || std.mem.eql(u8, item_tag, "dd")) {
        return std.mem.eql(u8, list_tag, "dl");
    }
    return false;
}


pub fn delFindListItemAtStart(ctx: *JSContext, sc: JSValue, so: i32, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (so != 0 || !jsIsObj(sc)) return jsNull();
    const snt = getPropInt(ctx, sc, "nodeType", 0);
    if (snt == 1) {
        const sc_tag = getNodeTagLower(ctx, sc, alloc);
        const is_item = delIsListItemTag(sc_tag);
        if (sc_tag.len > 0) unsafe { alloc.free(sc_tag); }
        if (is_item && isBlockNodeForEditing(ctx, sc)) return unsafe { JS_DupValue(ctx, sc) };
        return jsNull();
    }
    if (snt != 3) return jsNull();
    let cur = unsafe { JS_DupValue(ctx, sc) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        let prev = getPropCStr(ctx, cur, "previousSibling");
        let pguard: usize = 0;
        let has_real_prev = false;
        while (jsIsObj(prev) && pguard < 64) : (pguard += 1) {
            if (getPropInt(ctx, prev, "nodeType", 0) == 3 && getNodeTextLen(ctx, prev) == 0) {
                const pp = getPropCStr(ctx, prev, "previousSibling");
                JS_FreeValue(ctx, prev);
                prev = pp;
                continue;
            }
            has_real_prev = true;
            break;
        }
        JS_FreeValue(ctx, prev);
        if (has_real_prev) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        if (!jsIsObj(p) || (jsIsObj(host) && jsStrictEq(p, host))) {
            JS_FreeValue(ctx, p);
            return jsNull();
        }
        if (getPropInt(ctx, p, "nodeType", 0) == 1) {
            const ptag = getNodeTagLower(ctx, p, alloc);
            const is_item = delIsListItemTag(ptag);
            if (ptag.len > 0) unsafe { alloc.free(ptag); }
            if (is_item && isBlockNodeForEditing(ctx, p)) return p;
            if (isBlockNodeForEditing(ctx, p)) {
                const gp = getPropCStr(ctx, p, "parentNode");
                if (jsIsObj(gp) && (!jsIsObj(host) || !jsStrictEq(gp, host)) && getPropInt(ctx, gp, "nodeType", 0) == 1) {
                    const gptag = getNodeTagLower(ctx, gp, alloc);
                    const gp_is_item = delIsListItemTag(gptag);
                    if (gptag.len > 0) unsafe { alloc.free(gptag); }
                    if (gp_is_item && isBlockNodeForEditing(ctx, gp)) {
                        let pprev = getPropCStr(ctx, p, "previousSibling");
                        let pp_real = false;
                        let pp_guard: usize = 0;
                        while (jsIsObj(pprev) && pp_guard < 64) : (pp_guard += 1) {
                            const pnt = getPropInt(ctx, pprev, "nodeType", 0);
                            if (pnt == 8 || (pnt == 3 && delIsSkippableTextNode(ctx, pprev, alloc))) {
                                const nxt_pp = getPropCStr(ctx, pprev, "previousSibling");
                                JS_FreeValue(ctx, pprev);
                                pprev = nxt_pp;
                                continue;
                            }
                            pp_real = true;
                            break;
                        }
                        JS_FreeValue(ctx, pprev);
                        const gp_prev = getPropCStr(ctx, gp, "previousSibling");
                        const gp_has_prev = jsIsObj(gp_prev);
                        JS_FreeValue(ctx, gp_prev);
                        if (!pp_real && gp_has_prev) {
                            JS_FreeValue(ctx, p);
                            return gp;
                        }
                    }
                }
                JS_FreeValue(ctx, gp);
                JS_FreeValue(ctx, p);
                return jsNull();
            }
        }
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


pub fn delIsVisibleInlineNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) return !delIsSkippableTextNode(ctx, node, alloc);
    if (nt == 1) {
        if (delIsInvisibleElem(ctx, node, alloc) || delIsBrNode(ctx, node, alloc)) return false;
        return !isBlockNodeForEditing(ctx, node);
    }
    return false;
}


pub fn delFindAdjacentVisibleSibling(ctx: *JSContext, node: JSValue, forward: bool, alloc: std.mem.Allocator): JSValue {
    let sib = getPropCStr(ctx, node, if (forward) "nextSibling" else "previousSibling");
    let guard: usize = 0;
    while (jsIsObj(sib) && guard < 128) : (guard += 1) {
        const nt = getPropInt(ctx, sib, "nodeType", 0);
        if (nt == 8 || (nt == 3 && delIsSkippableTextNode(ctx, sib, alloc)) ||
            (nt == 1 && delIsInvisibleElem(ctx, sib, alloc)))
        {
            const nxt = getPropCStr(ctx, sib, if (forward) "nextSibling" else "previousSibling");
            JS_FreeValue(ctx, sib);
            sib = nxt;
            continue;
        }
        return sib;
    }
    JS_FreeValue(ctx, sib);
    return jsNull();
}


pub fn delFindEdgeVisibleChild(ctx: *JSContext, container: JSValue, from_end: bool, alloc: std.mem.Allocator): JSValue {
    let ch = getPropCStr(ctx, container, if (from_end) "lastChild" else "firstChild");
    let guard: usize = 0;
    while (jsIsObj(ch) && guard < 128) : (guard += 1) {
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 8 || (nt == 3 && delIsSkippableTextNode(ctx, ch, alloc)) ||
            (nt == 1 && delIsInvisibleElem(ctx, ch, alloc)))
        {
            const nxt = getPropCStr(ctx, ch, if (from_end) "previousSibling" else "nextSibling");
            JS_FreeValue(ctx, ch);
            ch = nxt;
            continue;
        }
        return ch;
    }
    JS_FreeValue(ctx, ch);
    return jsNull();
}
