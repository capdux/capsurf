// src/js/impl/editing/editing_delete_exec.cp
// W3C Editing deletion execution: performDeleteOrForwardDelete and table/style/outdent deletion drivers

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_IsFunction,
    JS_SetPropertyStr, jsBool, jsIsException, jsIsUndefined, jsNewString, jsNull, jsToBool,
} from "../../qjs_engine.cp";
import {
    callGetAttributeExact, callGetAttributeLower, getEditingHost, getElemInlineStyleColor,
    getNodeColorValue, getNodeEffectiveFontSizePx, getNodeFontSizeValue, getNodeTagLower,
    getNodeTextLen, isBlockNodeForEditing, isNodeEditable, isNodeStyledForCommand,
    legacyFontSizeCodeToStr, mapCssFontSizeToLegacyCode, setRangeEndpoints,
    unwrapPreservingChildren, utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import {
    delBlockHasOnlyComments, delBlockHasOnlyPlaceholderBr, delCanonicalizeSpacesAfterDelete,
    delDeepestFirstBlock, delDeepestLastBlock, delDeleteTextCodepoint, delEnsureBlockPlaceholderBr,
    delEnsureEditingHostPlaceholderBr, delEnsureTableCellPlaceholderBr, delFindAdjacentTextInBlock,
    delFindAdjacentVisibleSibling, delFindEdgeVisibleChild, delFindEnclosingBlock,
    delFindListItemAtStart, delFindNextSiblingClimbing, delHasInlineBeforeIdx,
    delHasOnlyNonEditableChildren, delIsAnchorTag, delIsCollapsibleOrNbspOnlyText,
    delIsInlinePlaceholderBr, delIsInvisibleElem, delIsMatchingListTag, delIsTableCellElem,
    delIsVisibleInlineNode, delMergeAdjacentSameLists, delMergeBlocks, delMergeInlineRunIntoBlock,
    delMergeNextIntoBlock, delPruneEmptyBlocksUpTo, delPruneEmptyInlineAncestors,
    delReplaceEmptyHostPWithBr, delStripBoundarySpacesBeforeMerge, delStripEmptyTextChildren,
    delStripTrailingPlaceholderBr, delStripWhitespaceTextChildren, delUnwrapBlockBefore,
} from "./editing_delete_helpers.cp";
import {
    callRangeDeleteContents, delAppendChild, delGetChildAt, delGetChildCount, delGetIndexInParent,
    delInsertBefore, delIsAncestorOrSelf, delIsBrNode, delIsSkippableTextNode,
    delIsTableBoundaryElem, delIsVoidLeafTag, delRemoveChild, getStyleOverride, ihHasAncestorTag,
    ipFindAdjacentFlexOrGridItem, ipFindEnclosingFlexOrGridContainer, ipIsFlexOrGridDisplay,
    isElemEmptyOrEmptyTextOnly, isOverridePropActive, itFirstTextAtRangeStart,
    itHasVisibleBeforeInBlock, itIsFlexOrGridItem, lbCreateBr, lbGetWhiteSpaceMode,
    listFindNearestAncestorLi, listIsInSubtree, pruneEmptyInlineSubtree, recordOverrideRange,
    setStyleOverride, setValueOverride,
} from "./editing_dom_utils.cp";
import {
    outdentIsIndentationElem, outdentIsLiElem, outdentIsListElem, outdentIsSimpleIndentationElem,
    outdentSingleBlockNode,
} from "./editing_indent_outdent.cp";
import { hasInlineBoldTagInBlock } from "./editing_inline_bool.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

pub struct DelSavedInlineValues {
    fontname: ([]u8)?,
    fontsize: ([]u8)?,
    forecolor: ([]u8)?,
    backcolor: ([]u8)?,
    createlink: ([]u8)?,

    fn freeAll(*_, alloc: std.mem.Allocator) {
        if (_.fontname != null) unsafe { alloc.free(_.fontname.?); }
        if (_.fontsize != null) unsafe { alloc.free(_.fontsize.?); }
        if (_.forecolor != null) unsafe { alloc.free(_.forecolor.?); }
        if (_.backcolor != null) unsafe { alloc.free(_.backcolor.?); }
        if (_.createlink != null) unsafe { alloc.free(_.createlink.?); }
        _.fontname = null;
        _.fontsize = null;
        _.forecolor = null;
        _.backcolor = null;
        _.createlink = null;
    }
}


pub fn delCollectInlineValueStyles(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): DelSavedInlineValues {
    let out = DelSavedInlineValues{
        fontname: null,
        fontsize: null,
        forecolor: null,
        backcolor: null,
        createlink: null,
    };
    if (!jsIsObj(node)) return out;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let seen_link_href = false;
    let sub_sup_count: u8 = 0;
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        if (isBlockNodeForEditing(ctx, cur)) break;

        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            if (out.fontname == null) {
                const ff = getPropCStr(ctx, style_obj, "fontFamily");
                if (jsToBool(ctx, ff)) {
                    if (s := valueToSlice(ctx, ff, alloc)) {
                        const trimmed = std.mem.trim(u8, s, " \t\r\n");
                        if (trimmed.len > 0) {
                            out.fontname = unsafe { alloc.dupe(u8, trimmed) } catch null;
                        }
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, ff);
            }
            if (out.fontsize == null) {
                const fs = getPropCStr(ctx, style_obj, "fontSize");
                if (jsToBool(ctx, fs)) {
                    if (s := valueToLowerSlice(ctx, fs, alloc)) {
                        let parent_px: f64 = 16.0;
                        if (std.mem.endsWith(u8, std.mem.trim(u8, s, " \t\r\n"), "em")) {
                            const pnode = getPropCStr(ctx, cur, "parentNode");
                            parent_px = getNodeEffectiveFontSizePx(ctx, pnode, alloc);
                            JS_FreeValue(ctx, pnode);
                        }
                        let code = mapCssFontSizeToLegacyCode(s, parent_px);
                        unsafe { alloc.free(s); }
                        if (code > 0) {
                            if (sub_sup_count > 0) {
                                code = if (code > sub_sup_count) code - sub_sup_count else 1;
                            }
                            out.fontsize = unsafe { alloc.dupe(u8, legacyFontSizeCodeToStr(code)) } catch null;
                        }
                    }
                }
                JS_FreeValue(ctx, fs);
            }
            if (out.forecolor == null && !seen_link_href) {
                if (trimmed := getElemInlineStyleColor(ctx, cur, false, true, alloc)) {
                    if (!std.mem.eql(u8, trimmed, "currentcolor") && !std.mem.eql(u8, trimmed, "transparent") && !std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)")) {
                        out.forecolor = trimmed;
                    } else {
                        unsafe { alloc.free(trimmed); }
                    }
                }
            }
            if (out.backcolor == null) {
                if (trimmed := getElemInlineStyleColor(ctx, cur, true, true, alloc)) {
                    if (!std.mem.eql(u8, trimmed, "transparent") && !std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)")) {
                        out.backcolor = trimmed;
                    } else {
                        unsafe { alloc.free(trimmed); }
                    }
                }
            }
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (out.fontname == null) {
                if (face := callGetAttributeExact(ctx, cur, "face", alloc)) {
                    if (face.len > 0) out.fontname = face else unsafe { alloc.free(face); }
                }
            }
            if (out.fontsize == null) {
                if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                    const trimmed = std.mem.trim(u8, sz, " \t\r\n");
                    if (trimmed.len > 0) {
                        if (sub_sup_count > 0 && trimmed.len == 1 && trimmed[0] >= '1' && trimmed[0] <= '7') {
                            const raw_code: u8 = trimmed[0] - '0';
                            const eff_code: u8 = if (raw_code > sub_sup_count) raw_code - sub_sup_count else 1;
                            out.fontsize = unsafe { alloc.dupe(u8, legacyFontSizeCodeToStr(eff_code)) } catch null;
                        } else {
                            out.fontsize = unsafe { alloc.dupe(u8, trimmed) } catch null;
                        }
                    }
                    unsafe { alloc.free(sz); }
                }
            }
            if (out.forecolor == null && !seen_link_href) {
                if (col := callGetAttributeLower(ctx, cur, "color", alloc)) {
                    const trimmed = std.mem.trim(u8, col, " \t\r\n");
                    if (trimmed.len > 0) {
                        out.forecolor = unsafe { alloc.dupe(u8, trimmed) } catch null;
                    }
                    unsafe { alloc.free(col); }
                }
            }
        } else if (std.mem.eql(u8, tag, "a")) {
            if (href := callGetAttributeExact(ctx, cur, "href", alloc)) {
                if (href.len > 0) {
                    seen_link_href = true;
                    if (out.createlink == null) {
                        out.createlink = href;
                    } else {
                        unsafe { alloc.free(href); }
                    }
                } else {
                    unsafe { alloc.free(href); }
                }
            }
        } else if (std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup")) {
            if (out.fontsize == null && sub_sup_count < 6) {
                sub_sup_count += 1;
            }
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }

        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return out;
}


fn delFindEnclosingTable(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = unsafe { JS_DupValue(ctx, node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_tbl = std.mem.eql(u8, tag, "table");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_tbl) return cur;
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}


fn delDeleteAcrossTableCells(
    ctx: *JSContext,
    doc: JSValue,
    range: JSValue,
    sc: JSValue,
    so: i32,
    ec: JSValue,
    eo: i32,
    start_cell: JSValue,
    end_cell: JSValue,
    host: JSValue,
    alloc: std.mem.Allocator,
): bool {
    if (!delIsTableCellElem(ctx, start_cell, alloc) || !delIsTableCellElem(ctx, end_cell, alloc)) return false;
    if (jsStrictEq(start_cell, end_cell)) return false;
    if (delIsAncestorOrSelf(ctx, start_cell, end_cell) || delIsAncestorOrSelf(ctx, end_cell, start_cell)) return false;
    const start_tbl = delFindEnclosingTable(ctx, start_cell, host, alloc);
    const end_tbl = delFindEnclosingTable(ctx, end_cell, host, alloc);
    defer JS_FreeValue(ctx, start_tbl);
    defer JS_FreeValue(ctx, end_tbl);
    if (!jsIsObj(start_tbl) || !jsIsObj(end_tbl) || !jsStrictEq(start_tbl, end_tbl)) return false;

    // 1. Delete leading part inside end_cell, keeping the <td>/<th> intact.
    if (isNodeEditable(ctx, end_cell)) {
        setRangeEndpoints(ctx, range, end_cell, 0, ec, eo);
        callRangeDeleteContents(ctx, range);
        pruneEmptyInlineSubtree(ctx, range, end_cell, jsNull(), alloc);
        if (delGetChildCount(ctx, end_cell) == 0 || isElemEmptyOrEmptyTextOnly(ctx, end_cell)) {
            delStripEmptyTextChildren(ctx, end_cell);
            delEnsureTableCellPlaceholderBr(ctx, doc, range, end_cell, alloc);
        }
    }

    // 2. Clear intermediate editable <td>/<th> cells in document order without removing them.
    let cur = jsNull();
    {
        let p = unsafe { JS_DupValue(ctx, start_cell) };
        let upg: usize = 0;
        while (jsIsObj(p) && !jsStrictEq(p, start_tbl) && upg < 64) : (upg += 1) {
            const ns = getPropCStr(ctx, p, "nextSibling");
            if (jsIsObj(ns)) {
                JS_FreeValue(ctx, p);
                cur = ns;
                break;
            }
            JS_FreeValue(ctx, ns);
            const up = getPropCStr(ctx, p, "parentNode");
            JS_FreeValue(ctx, p);
            p = up;
        }
        if (!jsIsObj(cur)) JS_FreeValue(ctx, p);
    }
    let wguard: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, end_cell) && wguard < 4096) : (wguard += 1) {
        let descend = false;
        const is_anc_end = delIsAncestorOrSelf(ctx, cur, end_cell);
        if (is_anc_end) {
            descend = true;
        } else if (delIsTableCellElem(ctx, cur, alloc)) {
            if (isNodeEditable(ctx, cur)) {
                let cguard: usize = 0;
                while (delGetChildCount(ctx, cur) > 0 && cguard < 4096) : (cguard += 1) {
                    const ch = delGetChildAt(ctx, cur, 0);
                    if (!jsIsObj(ch)) {
                        JS_FreeValue(ctx, ch);
                        break;
                    }
                    delRemoveChild(ctx, cur, ch);
                    JS_FreeValue(ctx, ch);
                }
                delEnsureTableCellPlaceholderBr(ctx, doc, range, cur, alloc);
            }
        } else if (delIsTableBoundaryElem(ctx, cur, alloc)) {
            descend = true;
        }

        if (descend) {
            const fc = getPropCStr(ctx, cur, "firstChild");
            if (jsIsObj(fc)) {
                JS_FreeValue(ctx, cur);
                cur = fc;
                continue;
            }
            JS_FreeValue(ctx, fc);
        }
        let next = jsNull();
        let p = cur;
        let upg: usize = 0;
        while (jsIsObj(p) && !jsStrictEq(p, start_tbl) && upg < 64) : (upg += 1) {
            const ns = getPropCStr(ctx, p, "nextSibling");
            if (jsIsObj(ns)) {
                JS_FreeValue(ctx, p);
                next = ns;
                break;
            }
            JS_FreeValue(ctx, ns);
            const up = getPropCStr(ctx, p, "parentNode");
            JS_FreeValue(ctx, p);
            p = up;
        }
        if (!jsIsObj(next)) JS_FreeValue(ctx, p);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    // 3. Delete trailing part inside start_cell last so caret stays in start_cell.
    if (isNodeEditable(ctx, start_cell)) {
        const sc_end = delGetChildCount(ctx, start_cell);
        setRangeEndpoints(ctx, range, sc, so, start_cell, sc_end);
        callRangeDeleteContents(ctx, range);
        pruneEmptyInlineSubtree(ctx, range, start_cell, jsNull(), alloc);
        if (delGetChildCount(ctx, start_cell) == 0 || isElemEmptyOrEmptyTextOnly(ctx, start_cell)) {
            delStripEmptyTextChildren(ctx, start_cell);
            delEnsureTableCellPlaceholderBr(ctx, doc, range, start_cell, alloc);
        }
    }
    return true;
}


fn delTryOutdentIndentElemAtStart(
    ctx: *JSContext,
    doc: JSValue,
    range: JSValue,
    sc: JSValue,
    host: JSValue,
    alloc: std.mem.Allocator,
): bool {
    if (!jsIsObj(sc)) return false;
    let cur = unsafe { JS_DupValue(ctx, sc) };
    let target_block = jsNull();
    let indent_anc = jsNull();
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (!isNodeEditable(ctx, cur)) break;
        const nt = getPropInt(ctx, cur, "nodeType", 0);
        if (nt == 1) {
            if (outdentIsIndentationElem(ctx, cur, alloc)) {
                indent_anc = unsafe { JS_DupValue(ctx, cur) };
                break;
            }
            if (outdentIsListElem(ctx, cur, alloc) || delIsTableBoundaryElem(ctx, cur, alloc)) {
                break;
            }
            if (!jsIsObj(target_block) && isBlockNodeForEditing(ctx, cur)) {
                target_block = unsafe { JS_DupValue(ctx, cur) };
            }
        }
        const prev_vis = delFindAdjacentVisibleSibling(ctx, cur, false, alloc);
        const has_prev = jsIsObj(prev_vis);
        JS_FreeValue(ctx, prev_vis);
        if (has_prev) break;
        const up = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = up;
    }
    JS_FreeValue(ctx, cur);
    defer JS_FreeValue(ctx, target_block);
    defer JS_FreeValue(ctx, indent_anc);

    if (!jsIsObj(indent_anc)) return false;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const eff_target = if (jsIsObj(target_block)) target_block else indent_anc;
    const first_ch_before = getPropCStr(ctx, eff_target, "firstChild");
    defer JS_FreeValue(ctx, first_ch_before);

    if (jsStrictEq(eff_target, indent_anc) && outdentIsSimpleIndentationElem(ctx, indent_anc, alloc)) {
        const ind_parent = getPropCStr(ctx, indent_anc, "parentNode");
        defer JS_FreeValue(ctx, ind_parent);
        if (jsIsObj(ind_parent)) {
            const prev_vis = delFindAdjacentVisibleSibling(ctx, indent_anc, false, alloc);
            const first_vis = delFindEdgeVisibleChild(ctx, indent_anc, false, alloc);
            if (delIsVisibleInlineNode(ctx, prev_vis, alloc) && delIsVisibleInlineNode(ctx, first_vis, alloc)) {
                const br_el = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br_el)) {
                    delInsertBefore(ctx, ind_parent, br_el, indent_anc);
                    JS_FreeValue(ctx, br_el);
                }
            }
            JS_FreeValue(ctx, prev_vis);
            JS_FreeValue(ctx, first_vis);

            const next_vis = delFindAdjacentVisibleSibling(ctx, indent_anc, true, alloc);
            const last_vis = delFindEdgeVisibleChild(ctx, indent_anc, true, alloc);
            if (delIsVisibleInlineNode(ctx, next_vis, alloc) && delIsVisibleInlineNode(ctx, last_vis, alloc)) {
                const br_el = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br_el)) {
                    const after_ind = getPropCStr(ctx, indent_anc, "nextSibling");
                    if (jsIsObj(after_ind)) {
                        delInsertBefore(ctx, ind_parent, br_el, after_ind);
                    } else {
                        delAppendChild(ctx, ind_parent, br_el);
                    }
                    JS_FreeValue(ctx, after_ind);
                    JS_FreeValue(ctx, br_el);
                }
            }
            JS_FreeValue(ctx, next_vis);
            JS_FreeValue(ctx, last_vis);
        }
    }

    outdentSingleBlockNode(ctx, doc, ce_fn, eff_target, host, alloc);

    if (jsStrictEq(sc, eff_target)) {
        if (jsIsObj(first_ch_before) && getPropInt(ctx, first_ch_before, "nodeType", 0) == 3) {
            setRangeEndpoints(ctx, range, first_ch_before, 0, first_ch_before, 0);
        } else if (jsIsObj(first_ch_before)) {
            const fp = getPropCStr(ctx, first_ch_before, "parentNode");
            if (jsIsObj(fp)) {
                const fidx = delGetIndexInParent(ctx, first_ch_before, fp);
                setRangeEndpoints(ctx, range, fp, fidx, fp, fidx);
            }
            JS_FreeValue(ctx, fp);
        }
    } else {
        setRangeEndpoints(ctx, range, sc, 0, sc, 0);
    }
    return true;
}


pub fn performDeleteOrForwardDelete(ctx: *JSContext, doc: JSValue, range: JSValue, st: JSValue, is_forward: bool, default_sep: []const u8, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);

    if (!jsStrictEq(sc, ec) || so != eo) {
        // Batch2699b: preserve inline styles at range start across non-collapsed delete
        // so a subsequent independent insertText keeps the original inline wrapping.
        let saved_bold = false;
        let saved_bold_explicit = false;
        let saved_italic = false;
        let saved_underline = false;
        let saved_strike = false;
        let saved_sub = false;
        let saved_sup = false;
        let saved_vals = DelSavedInlineValues{
            fontname: null,
            fontsize: null,
            forecolor: null,
            backcolor: null,
            createlink: null,
        };
        defer saved_vals.freeAll(alloc);
        const first_txt_del = itFirstTextAtRangeStart(ctx, sc, so, host);
        defer JS_FreeValue(ctx, first_txt_del);
        if (jsIsObj(first_txt_del)) {
            saved_bold = isNodeStyledForCommand(ctx, first_txt_del, "bold");
            saved_bold_explicit = hasInlineBoldTagInBlock(ctx, first_txt_del, host, alloc);
            saved_italic = isNodeStyledForCommand(ctx, first_txt_del, "italic");
            saved_underline = isNodeStyledForCommand(ctx, first_txt_del, "underline");
            saved_strike = isNodeStyledForCommand(ctx, first_txt_del, "strikethrough");
            saved_sub = isNodeStyledForCommand(ctx, first_txt_del, "subscript");
            saved_sup = isNodeStyledForCommand(ctx, first_txt_del, "superscript");
            saved_vals = delCollectInlineValueStyles(ctx, first_txt_del, host, alloc);
        }

        // If selection wraps an entire single <ul>/<ol> (e.g. {<ul><li>...</li></ul>}),
        // narrow endpoints into first/last <li> so delete preserves <ul><li><br></li></ul>.
        let eff_sc = unsafe { JS_DupValue(ctx, sc) };
        let eff_ec = unsafe { JS_DupValue(ctx, ec) };
        defer JS_FreeValue(ctx, eff_sc);
        defer JS_FreeValue(ctx, eff_ec);
        if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && so == 0 && eo == 1 && delGetChildCount(ctx, sc) == 1) {
            const only_el = delGetChildAt(ctx, sc, 0);
            if (jsIsObj(only_el) && getPropInt(ctx, only_el, "nodeType", 0) == 1 && outdentIsListElem(ctx, only_el, alloc)) {
                const lcnt = delGetChildCount(ctx, only_el);
                let first_li = jsNull();
                let last_li = jsNull();
                let li: i32 = 0;
                while (li < lcnt) : (li += 1) {
                    const ch = delGetChildAt(ctx, only_el, li);
                    if (jsIsObj(ch) && outdentIsLiElem(ctx, ch, alloc)) {
                        if (!jsIsObj(first_li)) {
                            first_li = unsafe { JS_DupValue(ctx, ch) };
                        }
                        JS_FreeValue(ctx, last_li);
                        last_li = unsafe { JS_DupValue(ctx, ch) };
                    }
                    JS_FreeValue(ctx, ch);
                }
                if (jsIsObj(first_li) && jsIsObj(last_li)) {
                    const last_cnt = delGetChildCount(ctx, last_li);
                    setRangeEndpoints(ctx, range, first_li, 0, last_li, last_cnt);
                    JS_FreeValue(ctx, eff_sc);
                    JS_FreeValue(ctx, eff_ec);
                    eff_sc = unsafe { JS_DupValue(ctx, first_li) };
                    eff_ec = unsafe { JS_DupValue(ctx, last_li) };
                }
                JS_FreeValue(ctx, first_li);
                JS_FreeValue(ctx, last_li);
            }
            JS_FreeValue(ctx, only_el);
        }

        const start_block = delFindEnclosingBlock(ctx, eff_sc, host);
        const end_block = delFindEnclosingBlock(ctx, eff_ec, host);
        defer JS_FreeValue(ctx, start_block);
        defer JS_FreeValue(ctx, end_block);

        const handled_table_cells = jsIsObj(start_block) && jsIsObj(end_block) &&
            !jsStrictEq(start_block, end_block) &&
            delDeleteAcrossTableCells(ctx, doc, range, sc, so, ec, eo, start_block, end_block, host, alloc);
        if (!handled_table_cells) {
            callRangeDeleteContents(ctx, range);
        }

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
        const prune_root1 = if (jsIsObj(start_block)) start_block else host;
        if (jsIsObj(prune_root1)) {
            pruneEmptyInlineSubtree(ctx, range, prune_root1, jsNull(), alloc);
        }
        if (jsIsObj(end_block) && (!jsIsObj(prune_root1) || !jsStrictEq(end_block, prune_root1))) {
            pruneEmptyInlineSubtree(ctx, range, end_block, jsNull(), alloc);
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
                const start_is_empty = (delGetChildCount(ctx, start_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, start_block));
                const start_li = if (start_is_empty) listFindNearestAncestorLi(ctx, start_block, host, alloc) else jsNull();
                const end_li = if (start_is_empty && !jsIsObj(start_li)) listFindNearestAncestorLi(ctx, end_block, host, alloc) else jsNull();
                const drop_empty_start_before_list = start_is_empty && !jsIsObj(start_li) && jsIsObj(end_li) && !jsStrictEq(end_block, end_li);
                JS_FreeValue(ctx, start_li);
                JS_FreeValue(ctx, end_li);
                if (drop_empty_start_before_list) {
                    const rm_sp = getPropCStr(ctx, start_block, "parentNode");
                    if (jsIsObj(rm_sp) && isNodeEditable(ctx, rm_sp)) {
                        delRemoveChild(ctx, rm_sp, start_block);
                        delPruneEmptyBlocksUpTo(ctx, rm_sp, end_block, host, alloc);
                        let caret_el = getPropCStr(ctx, end_block, "firstChild");
                        let cg: usize = 0;
                        while (jsIsObj(caret_el) && cg < 32) : (cg += 1) {
                            const cnt_c = getPropInt(ctx, caret_el, "nodeType", 0);
                            if (cnt_c == 3) break;
                            if (cnt_c == 1 && !isBlockNodeForEditing(ctx, caret_el) &&
                                !delIsVoidLeafTag(ctx, caret_el, alloc) &&
                                isNodeEditable(ctx, caret_el))
                            {
                                const inner_c = getPropCStr(ctx, caret_el, "firstChild");
                                if (jsIsObj(inner_c)) {
                                    JS_FreeValue(ctx, caret_el);
                                    caret_el = inner_c;
                                    continue;
                                }
                                JS_FreeValue(ctx, inner_c);
                            }
                            break;
                        }
                        if (jsIsObj(caret_el) && getPropInt(ctx, caret_el, "nodeType", 0) == 3) {
                            setRangeEndpoints(ctx, range, caret_el, 0, caret_el, 0);
                        } else {
                            setRangeEndpoints(ctx, range, end_block, 0, end_block, 0);
                        }
                        JS_FreeValue(ctx, caret_el);
                    }
                    JS_FreeValue(ctx, rm_sp);
                } else {
                    delMergeBlocks(ctx, doc, range, start_block, end_block, host, style_with_css, alloc);
                }
            }
            let lc = unsafe { JS_DupValue(ctx, start_block) };
            let lguard: usize = 0;
            while (jsIsObj(lc) && lguard < 32) : (lguard += 1) {
                if (jsIsObj(host) && jsStrictEq(lc, host)) break;
                * = delMergeAdjacentSameLists(ctx, lc, alloc);
                const lp = getPropCStr(ctx, lc, "parentNode");
                JS_FreeValue(ctx, lc);
                lc = lp;
            }
            JS_FreeValue(ctx, lc);
        } else if (jsIsObj(start_block) && !jsIsObj(end_block)) {
            const can_merge_inline = !delIsTableBoundaryElem(ctx, start_block, alloc) &&
                isNodeEditable(ctx, start_block) &&
                (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, start_block));
            if (can_merge_inline) {
                let up_p = jsNull();
                const next_sib = delFindNextSiblingClimbing(ctx, start_block, host, alloc, &up_p);
                if (jsIsObj(next_sib) &&
                    !delIsTableBoundaryElem(ctx, next_sib, alloc) &&
                    !delIsBrNode(ctx, next_sib, alloc) &&
                    !(getPropInt(ctx, next_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, next_sib)) &&
                    (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, next_sib))) {
                    delMergeInlineRunIntoBlock(ctx, doc, range, start_block, next_sib, up_p, host, style_with_css, alloc);
                }
                JS_FreeValue(ctx, next_sib);
                JS_FreeValue(ctx, up_p);
            }
            let lc = unsafe { JS_DupValue(ctx, start_block) };
            let lguard: usize = 0;
            while (jsIsObj(lc) && lguard < 32) : (lguard += 1) {
                if (jsIsObj(host) && jsStrictEq(lc, host)) break;
                * = delMergeAdjacentSameLists(ctx, lc, alloc);
                const lp = getPropCStr(ctx, lc, "parentNode");
                JS_FreeValue(ctx, lc);
                lc = lp;
            }
            JS_FreeValue(ctx, lc);
        } else if (!jsIsObj(start_block) && jsIsObj(end_block) &&
            !delIsTableBoundaryElem(ctx, end_block, alloc) &&
            isNodeEditable(ctx, end_block) &&
            (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, end_block))) {
            const end_parent = getPropCStr(ctx, end_block, "parentNode");
            if (jsIsObj(end_parent)) {
                let insert_parent = unsafe { JS_DupValue(ctx, end_parent) };
                let ref_block = unsafe { JS_DupValue(ctx, end_block) };
                let cguard: usize = 0;
                while (jsIsObj(insert_parent) && cguard < 16) : (cguard += 1) {
                    if (jsIsObj(host) && jsStrictEq(insert_parent, host)) break;
                    if (!isBlockNodeForEditing(ctx, insert_parent)) break;
                    if (!isNodeEditable(ctx, insert_parent)) break;
                    if (delIsTableBoundaryElem(ctx, insert_parent, alloc)) break;
                    const up = getPropCStr(ctx, insert_parent, "parentNode");
                    if (!jsIsObj(up)) {
                        JS_FreeValue(ctx, up);
                        break;
                    }
                    JS_FreeValue(ctx, ref_block);
                    ref_block = insert_parent;
                    insert_parent = up;
                }
                const ref_idx = delGetIndexInParent(ctx, ref_block, insert_parent);
                if (delHasInlineBeforeIdx(ctx, insert_parent, ref_idx, alloc)) {
                    delUnwrapBlockBefore(ctx, doc, range, insert_parent, ref_block, end_block, host, style_with_css, alloc);
                }
                JS_FreeValue(ctx, insert_parent);
                JS_FreeValue(ctx, ref_block);
            }
            JS_FreeValue(ctx, end_parent);
        }

        const after_sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, after_sc);
        if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 3) {
            if (lbGetWhiteSpaceMode(ctx, after_sc, alloc) != 1) {
                const av = getPropCStr(ctx, after_sc, "data");
                let as_s: []u8 = [];
                if (!jsIsUndefined(av)) {
                    if (s := valueToSlice(ctx, av, alloc)) as_s = s;
                }
                JS_FreeValue(ctx, av);
                defer if (as_s.len > 0) unsafe { alloc.free(as_s); }
                if (as_s.len > 0) {
                    const ao = getPropInt(ctx, range, "startOffset", 0);
                    const ab = utf16OffsetToUtf8Byte(as_s, ao);
                    const left_sp = (ab > 0 && (as_s[ab - 1] == ' ' || (ab >= 2 && as_s[ab - 2] == 0xC2 && as_s[ab - 1] == 0xA0)));
                    const right_sp = (ab < as_s.len && (as_s[ab] == ' ' || (ab + 1 < as_s.len && as_s[ab] == 0xC2 && as_s[ab + 1] == 0xA0)));
                    if (left_sp || right_sp) {
                        const new_ao = delCanonicalizeSpacesAfterDelete(ctx, after_sc, host, as_s, ab, alloc);
                        setRangeEndpoints(ctx, range, after_sc, new_ao, after_sc, new_ao);
                    }
                }
            }
        } else if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1) {
            const ao = getPropInt(ctx, range, "startOffset", 0);
            const left_tn = delFindAdjacentTextInBlock(ctx, after_sc, ao, host, true, alloc);
            if (jsIsObj(left_tn) && lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1) {
                const lv = getPropCStr(ctx, left_tn, "data");
                if (!jsIsUndefined(lv)) {
                    if (ls := valueToSlice(ctx, lv, alloc)) {
                        if (ls.len > 0 && ls[ls.len - 1] == ' ') {
                            * = delCanonicalizeSpacesAfterDelete(ctx, left_tn, host, ls, ls.len, alloc);
                        }
                        unsafe { alloc.free(ls); }
                    }
                }
                JS_FreeValue(ctx, lv);
            }
            JS_FreeValue(ctx, left_tn);
            const right_tn = delFindAdjacentTextInBlock(ctx, after_sc, ao, host, false, alloc);
            if (jsIsObj(right_tn) && lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1) {
                const rv = getPropCStr(ctx, right_tn, "data");
                if (!jsIsUndefined(rv)) {
                    if (rs := valueToSlice(ctx, rv, alloc)) {
                        if (rs.len > 0 && rs[0] == ' ') {
                            * = delCanonicalizeSpacesAfterDelete(ctx, right_tn, host, rs, 0, alloc);
                        }
                        unsafe { alloc.free(rs); }
                    }
                }
                JS_FreeValue(ctx, rv);
            }
            JS_FreeValue(ctx, right_tn);
        }
        const orig_sc_is_host = jsIsObj(host) && jsStrictEq(sc, host);
        if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1 && (delGetChildCount(ctx, after_sc) == 0 || (isBlockNodeForEditing(ctx, after_sc) && !(jsIsObj(host) && jsStrictEq(after_sc, host)) && isElemEmptyOrEmptyTextOnly(ctx, after_sc)))) {
            if (delIsTableCellElem(ctx, after_sc, alloc)) {
                delStripEmptyTextChildren(ctx, after_sc);
                delEnsureTableCellPlaceholderBr(ctx, doc, range, after_sc, alloc);
            } else if (jsIsObj(host) && jsStrictEq(after_sc, host)) {
                delEnsureEditingHostPlaceholderBr(ctx, doc, range, host, alloc);
            } else if (orig_sc_is_host && delReplaceEmptyHostPWithBr(ctx, doc, range, after_sc, host, alloc)) {
                // Replaced empty host-direct <p> between siblings with <br>.
            } else if (isBlockNodeForEditing(ctx, after_sc) || itIsFlexOrGridItem(ctx, after_sc, host, alloc)) {
                delStripEmptyTextChildren(ctx, after_sc);
                delEnsureBlockPlaceholderBr(ctx, doc, range, after_sc, alloc);
            }
        } else if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1 &&
            ipIsFlexOrGridDisplay(ctx, after_sc, alloc))
        {
            const fg_cnt = delGetChildCount(ctx, after_sc);
            let fg_i: i32 = 0;
            while (fg_i < fg_cnt) : (fg_i += 1) {
                const fg_ch = delGetChildAt(ctx, after_sc, fg_i);
                if (jsIsObj(fg_ch) && getPropInt(ctx, fg_ch, "nodeType", 0) == 1 &&
                    isNodeEditable(ctx, fg_ch) &&
                    (delGetChildCount(ctx, fg_ch) == 0 || isElemEmptyOrEmptyTextOnly(ctx, fg_ch)))
                {
                    delStripEmptyTextChildren(ctx, fg_ch);
                    delEnsureBlockPlaceholderBr(ctx, doc, range, fg_ch, alloc);
                }
                JS_FreeValue(ctx, fg_ch);
            }
        } else if (jsIsObj(start_block) && (delGetChildCount(ctx, start_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, start_block))) {
            if (!(orig_sc_is_host && delReplaceEmptyHostPWithBr(ctx, doc, range, start_block, host, alloc))) {
                const sbp = getPropCStr(ctx, start_block, "parentNode");
                if (jsIsObj(sbp)) {
                    if (delIsTableCellElem(ctx, start_block, alloc)) {
                        delStripEmptyTextChildren(ctx, start_block);
                        delEnsureTableCellPlaceholderBr(ctx, doc, range, start_block, alloc);
                    } else if (isBlockNodeForEditing(ctx, start_block)) {
                        delStripEmptyTextChildren(ctx, start_block);
                        delEnsureBlockPlaceholderBr(ctx, doc, range, start_block, alloc);
                    }
                }
                JS_FreeValue(ctx, sbp);
            }
        }
        // Batch2749a: ensure emptied start_block/end_block (e.g. last <p> when
        // delReplaceEmptyHostPWithBr skips it, or cross-cell <th>/<td> deletes)
        // still receive a placeholder <br> without stealing caret from start_block.
        const cross_block_del = jsIsObj(start_block) && jsIsObj(end_block) && !jsStrictEq(start_block, end_block);
        const start_block_ws_only = cross_block_del && delIsCollapsibleOrNbspOnlyText(ctx, start_block, alloc);
        if (jsIsObj(start_block) && (delGetChildCount(ctx, start_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, start_block) || start_block_ws_only)) {
            const sbp = getPropCStr(ctx, start_block, "parentNode");
            const sb_connected = jsIsObj(sbp);
            JS_FreeValue(ctx, sbp);
            if (sb_connected && !(orig_sc_is_host && delReplaceEmptyHostPWithBr(ctx, doc, range, start_block, host, alloc))) {
                if (delIsTableCellElem(ctx, start_block, alloc)) {
                    if (start_block_ws_only) {
                        delStripWhitespaceTextChildren(ctx, start_block);
                    } else {
                        delStripEmptyTextChildren(ctx, start_block);
                    }
                    delEnsureTableCellPlaceholderBr(ctx, doc, range, start_block, alloc);
                } else if (isBlockNodeForEditing(ctx, start_block)) {
                    if (start_block_ws_only) {
                        delStripWhitespaceTextChildren(ctx, start_block);
                    } else {
                        delStripEmptyTextChildren(ctx, start_block);
                    }
                    delEnsureBlockPlaceholderBr(ctx, doc, range, start_block, alloc);
                }
            }
        }
        if (jsIsObj(end_block) && (!jsIsObj(start_block) || !jsStrictEq(end_block, start_block)) && (delGetChildCount(ctx, end_block) == 0 || isElemEmptyOrEmptyTextOnly(ctx, end_block))) {
            const ebp = getPropCStr(ctx, end_block, "parentNode");
            const eb_connected = jsIsObj(ebp);
            JS_FreeValue(ctx, ebp);
            if (eb_connected) {
                if (orig_sc_is_host && delReplaceEmptyHostPWithBr(ctx, doc, range, end_block, host, alloc)) {
                    // Replaced empty host-direct <p> between siblings with <br>.
                } else {
                    const keep_caret = jsIsObj(start_block);
                    const saved_sc = if (keep_caret) getPropCStr(ctx, range, "startContainer") else jsNull();
                    const saved_so = if (keep_caret) getPropInt(ctx, range, "startOffset", 0) else 0;
                    if (delIsTableCellElem(ctx, end_block, alloc)) {
                        delStripEmptyTextChildren(ctx, end_block);
                        delEnsureTableCellPlaceholderBr(ctx, doc, range, end_block, alloc);
                    } else if (isBlockNodeForEditing(ctx, end_block)) {
                        delStripEmptyTextChildren(ctx, end_block);
                        delEnsureBlockPlaceholderBr(ctx, doc, range, end_block, alloc);
                    }
                    if (keep_caret && jsIsObj(saved_sc)) {
                        setRangeEndpoints(ctx, range, saved_sc, saved_so, saved_sc, saved_so);
                    }
                    JS_FreeValue(ctx, saved_sc);
                }
            }
        }

        // Batch2699b: restore saved inline styles as pending overrides only when
        // the first text node in the deleted selection was actually removed and
        // the collapsed caret after deletion is no longer inside that style.
        const first_txt_survived = jsIsObj(first_txt_del) && listIsInSubtree(ctx, host, first_txt_del);
        if (jsIsObj(st) && !first_txt_survived) {
            const post_sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, post_sc);
            let wrote_ov = false;
            if (jsIsObj(post_sc)) {
                const need_bold_ov = (saved_bold && !isNodeStyledForCommand(ctx, post_sc, "bold")) ||
                    (saved_bold_explicit && !hasInlineBoldTagInBlock(ctx, post_sc, host, alloc));
                if (need_bold_ov && getStyleOverride(ctx, st, "bold") == null) {
                    setStyleOverride(ctx, st, "bold", true);
                    if (saved_bold_explicit && isNodeStyledForCommand(ctx, post_sc, "bold")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st, "override_bold_explicit", jsBool(true)); }
                    }
                    wrote_ov = true;
                }
                if (saved_italic && !isNodeStyledForCommand(ctx, post_sc, "italic") && getStyleOverride(ctx, st, "italic") == null) {
                    setStyleOverride(ctx, st, "italic", true);
                    wrote_ov = true;
                }
                if (saved_underline && !isNodeStyledForCommand(ctx, post_sc, "underline") && getStyleOverride(ctx, st, "underline") == null) {
                    setStyleOverride(ctx, st, "underline", true);
                    wrote_ov = true;
                }
                if (saved_strike && !isNodeStyledForCommand(ctx, post_sc, "strikethrough") && getStyleOverride(ctx, st, "strikethrough") == null) {
                    setStyleOverride(ctx, st, "strikethrough", true);
                    wrote_ov = true;
                }
                const restore_sub = saved_sub && !isNodeStyledForCommand(ctx, post_sc, "subscript");
                const restore_sup = saved_sup && !isNodeStyledForCommand(ctx, post_sc, "superscript");
                if (restore_sub && getStyleOverride(ctx, st, "subscript") == null) {
                    setStyleOverride(ctx, st, "subscript", true);
                    wrote_ov = true;
                }
                if (restore_sup && getStyleOverride(ctx, st, "superscript") == null) {
                    setStyleOverride(ctx, st, "superscript", true);
                    wrote_ov = true;
                }
                if (saved_vals.fontname != null || saved_vals.fontsize != null || saved_vals.forecolor != null || saved_vals.backcolor != null || saved_vals.createlink != null) {
                    let post_vals = delCollectInlineValueStyles(ctx, post_sc, host, alloc);
                    defer post_vals.freeAll(alloc);
                    if (saved_vals.fontname != null && post_vals.fontname == null && !isOverridePropActive(ctx, st, "override_fontname")) {
                        setValueOverride(ctx, st, "fontname", saved_vals.fontname.?);
                        wrote_ov = true;
                    }
                    if (saved_vals.fontsize != null && post_vals.fontsize == null && !isOverridePropActive(ctx, st, "override_fontsize")) {
                        const redundant_sub_fs = (restore_sub || restore_sup) && std.mem.eql(u8, saved_vals.fontsize.?, "2");
                        if (!redundant_sub_fs) {
                            setValueOverride(ctx, st, "fontsize", saved_vals.fontsize.?);
                            wrote_ov = true;
                        }
                    }
                    if (saved_vals.forecolor != null && post_vals.forecolor == null && !isOverridePropActive(ctx, st, "override_forecolor")) {
                        setValueOverride(ctx, st, "forecolor", saved_vals.forecolor.?);
                        wrote_ov = true;
                    }
                    if (saved_vals.backcolor != null && post_vals.backcolor == null && !isOverridePropActive(ctx, st, "override_backcolor")) {
                        setValueOverride(ctx, st, "backcolor", saved_vals.backcolor.?);
                        wrote_ov = true;
                    }
                    if (saved_vals.createlink != null && post_vals.createlink == null && !isOverridePropActive(ctx, st, "override_createlink")) {
                        setValueOverride(ctx, st, "createlink", saved_vals.createlink.?);
                        wrote_ov = true;
                    }
                }
            }
            if (wrote_ov) {
                recordOverrideRange(ctx, st, range);
            }
        }
        return true;
    }

    if (!is_forward && so == 0) {
        const list_item = delFindListItemAtStart(ctx, sc, so, host, alloc);
        defer JS_FreeValue(ctx, list_item);
        if (jsIsObj(list_item)) {
            const item_tag = getNodeTagLower(ctx, list_item, alloc);
            const is_li = std.mem.eql(u8, item_tag, "li");
            const fc = getPropCStr(ctx, list_item, "firstChild");
            const lc = getPropCStr(ctx, list_item, "lastChild");
            let is_empty_item = !jsIsObj(fc);
            if (!is_empty_item && jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc) && getPropInt(ctx, fc, "nodeType", 0) == 1) {
                const ftag = getNodeTagLower(ctx, fc, alloc);
                is_empty_item = std.mem.eql(u8, ftag, "br");
                if (ftag.len > 0) unsafe { alloc.free(ftag); }
            }
            JS_FreeValue(ctx, fc);
            JS_FreeValue(ctx, lc);

            const list_elem = getPropCStr(ctx, list_item, "parentNode");
            defer JS_FreeValue(ctx, list_elem);
            let is_matching_list = false;
            if (jsIsObj(list_elem) && getPropInt(ctx, list_elem, "nodeType", 0) == 1) {
                const ltag = getNodeTagLower(ctx, list_elem, alloc);
                is_matching_list = delIsMatchingListTag(item_tag, ltag);
                if (ltag.len > 0) unsafe { alloc.free(ltag); }
            }
            if (item_tag.len > 0) unsafe { alloc.free(item_tag); }

            if (is_matching_list && (!jsIsObj(host) || !jsStrictEq(list_elem, host))) {
                const prev_item = getPropCStr(ctx, list_item, "previousSibling");
                const next_item = getPropCStr(ctx, list_item, "nextSibling");
                defer JS_FreeValue(ctx, prev_item);
                defer JS_FreeValue(ctx, next_item);

                if (is_li && is_empty_item && jsIsObj(prev_item) && isNodeEditable(ctx, prev_item)) {
                    delRemoveChild(ctx, list_elem, list_item);
                    const plc = getPropCStr(ctx, prev_item, "lastChild");
                    defer JS_FreeValue(ctx, plc);
                    if (jsIsObj(plc) && getPropInt(ctx, plc, "nodeType", 0) == 3) {
                        const plen = getNodeTextLen(ctx, plc);
                        setRangeEndpoints(ctx, range, plc, plen, plc, plen);
                    } else {
                        setRangeEndpoints(ctx, range, prev_item, 0, prev_item, 0);
                    }
                    * = delMergeAdjacentSameLists(ctx, prev_item, alloc);
                    return true;
                }

                if (jsIsObj(prev_item)) {
                    if (!isNodeEditable(ctx, prev_item)) {
                        // Do not merge editable <li> into non-editable previous <li>; remove
                        // the non-editable <li> and merge into preceding editable <li> or block.
                        let before_prev = getPropCStr(ctx, prev_item, "previousSibling");
                        delRemoveChild(ctx, list_elem, prev_item);
                        let bskip: usize = 0;
                        while (jsIsObj(before_prev) && bskip < 64) : (bskip += 1) {
                            const bnt = getPropInt(ctx, before_prev, "nodeType", 0);
                            if (bnt == 8 || (bnt == 3 && delIsSkippableTextNode(ctx, before_prev, alloc))) {
                                const bp = getPropCStr(ctx, before_prev, "previousSibling");
                                JS_FreeValue(ctx, before_prev);
                                before_prev = bp;
                                continue;
                            }
                            break;
                        }
                        if (jsIsObj(before_prev) &&
                            getPropInt(ctx, before_prev, "nodeType", 0) == 1 &&
                            isBlockNodeForEditing(ctx, before_prev) &&
                            isNodeEditable(ctx, before_prev) &&
                            !delIsTableBoundaryElem(ctx, before_prev, alloc))
                        {
                            const dst_blk = delDeepestLastBlock(ctx, before_prev, alloc);
                            delStripBoundarySpacesBeforeMerge(ctx, dst_blk, list_item, alloc);
                            delMergeBlocks(ctx, doc, range, dst_blk, list_item, host, style_with_css, alloc);
                            JS_FreeValue(ctx, dst_blk);
                        } else if (!jsIsObj(before_prev)) {
                            let before_list = getPropCStr(ctx, list_elem, "previousSibling");
                            let lskip: usize = 0;
                            while (jsIsObj(before_list) && lskip < 64) : (lskip += 1) {
                                const lnt = getPropInt(ctx, before_list, "nodeType", 0);
                                if (lnt == 8 || (lnt == 3 && delIsSkippableTextNode(ctx, before_list, alloc))) {
                                    const lp = getPropCStr(ctx, before_list, "previousSibling");
                                    JS_FreeValue(ctx, before_list);
                                    before_list = lp;
                                    continue;
                                }
                                break;
                            }
                            if (jsIsObj(before_list) &&
                                getPropInt(ctx, before_list, "nodeType", 0) == 1 &&
                                isBlockNodeForEditing(ctx, before_list) &&
                                isNodeEditable(ctx, before_list) &&
                                !delIsTableBoundaryElem(ctx, before_list, alloc) &&
                                !(outdentIsListElem(ctx, before_list, alloc) && delHasOnlyNonEditableChildren(ctx, before_list, alloc)))
                            {
                                const dst_blk = delDeepestLastBlock(ctx, before_list, alloc);
                                delStripBoundarySpacesBeforeMerge(ctx, dst_blk, list_item, alloc);
                                delMergeBlocks(ctx, doc, range, dst_blk, list_item, host, style_with_css, alloc);
                                JS_FreeValue(ctx, dst_blk);
                                if (delBlockHasOnlyComments(ctx, list_elem) || isElemEmptyOrEmptyTextOnly(ctx, list_elem)) {
                                    const list_p = getPropCStr(ctx, list_elem, "parentNode");
                                    if (jsIsObj(list_p)) delRemoveChild(ctx, list_p, list_elem);
                                    JS_FreeValue(ctx, list_p);
                                }
                            }
                            JS_FreeValue(ctx, before_list);
                        }
                        JS_FreeValue(ctx, before_prev);
                        return true;
                    }
                    const plc = getPropCStr(ctx, prev_item, "lastChild");
                    const prev_has_child = jsIsObj(plc);
                    const prev_ends_block = prev_has_child && getPropInt(ctx, plc, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, plc);
                    const prev_ends_br = prev_has_child && delIsBrNode(ctx, plc, alloc);
                    JS_FreeValue(ctx, plc);
                    const lfc_blk = getPropCStr(ctx, list_item, "firstChild");
                    const cur_starts_block = jsIsObj(lfc_blk) && getPropInt(ctx, lfc_blk, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, lfc_blk);
                    JS_FreeValue(ctx, lfc_blk);
                    if (prev_has_child && !prev_ends_block && !prev_ends_br && !cur_starts_block) {
                        const ce_br = getPropCStr(ctx, doc, "createElement");
                        if (JS_IsFunction(ctx, ce_br)) {
                            const bj = jsNewString(ctx, "br");
                            let bca: [1]JSValue = [bj];
                            const br_el = unsafe { JS_Call(ctx, ce_br, doc, 1, @ptrCast(&bca[0])) };
                            JS_FreeValue(ctx, bj);
                            if (!jsIsException(br_el)) {
                                delAppendChild(ctx, prev_item, br_el);
                                JS_FreeValue(ctx, br_el);
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                        JS_FreeValue(ctx, ce_br);
                    }
                    const insert_offset = delGetChildCount(ctx, prev_item);
                    let first_moved = jsNull();
                    let mguard: usize = 0;
                    while (delGetChildCount(ctx, list_item) > 0 && mguard < 4096) : (mguard += 1) {
                        const ch = delGetChildAt(ctx, list_item, 0);
                        if (!jsIsObj(ch)) {
                            JS_FreeValue(ctx, ch);
                            break;
                        }
                        if (!jsIsObj(first_moved)) {
                            first_moved = unsafe { JS_DupValue(ctx, ch) };
                        }
                        delAppendChild(ctx, prev_item, ch);
                        JS_FreeValue(ctx, ch);
                    }
                    delRemoveChild(ctx, list_elem, list_item);
                    if (jsIsObj(first_moved) && getPropInt(ctx, first_moved, "nodeType", 0) == 3) {
                        setRangeEndpoints(ctx, range, first_moved, 0, first_moved, 0);
                    } else {
                        setRangeEndpoints(ctx, range, prev_item, insert_offset, prev_item, insert_offset);
                    }
                    JS_FreeValue(ctx, first_moved);
                    return true;
                }

                const list_parent = getPropCStr(ctx, list_elem, "parentNode");
                defer JS_FreeValue(ctx, list_parent);
                if (jsIsObj(list_parent) && getPropInt(ctx, list_parent, "nodeType", 0) == 1) {
                    const lptag = getNodeTagLower(ctx, list_parent, alloc);
                    const is_nested_list_parent = std.mem.eql(u8, lptag, "ol") || std.mem.eql(u8, lptag, "ul") || std.mem.eql(u8, lptag, "dl") || std.mem.eql(u8, lptag, "li");
                    const lp_is_li = std.mem.eql(u8, lptag, "li");
                    if (lptag.len > 0) unsafe { alloc.free(lptag); }
                    if (is_nested_list_parent && (!jsIsObj(host) || !jsStrictEq(list_parent, host))) {
                        if (lp_is_li) {
                            const grand_parent = getPropCStr(ctx, list_parent, "parentNode");
                            if (jsIsObj(grand_parent)) {
                                const after_lp = getPropCStr(ctx, list_parent, "nextSibling");
                                if (jsIsObj(after_lp)) {
                                    delInsertBefore(ctx, grand_parent, list_item, after_lp);
                                } else {
                                    delAppendChild(ctx, grand_parent, list_item);
                                }
                                JS_FreeValue(ctx, after_lp);
                            } else {
                                delInsertBefore(ctx, list_parent, list_item, list_elem);
                            }
                            JS_FreeValue(ctx, grand_parent);
                        } else {
                            delInsertBefore(ctx, list_parent, list_item, list_elem);
                        }
                        if (delGetChildCount(ctx, list_elem) == 0) {
                            delRemoveChild(ctx, list_parent, list_elem);
                        }
                        const lfc = getPropCStr(ctx, list_item, "firstChild");
                        if (jsIsObj(lfc) && getPropInt(ctx, lfc, "nodeType", 0) == 3) {
                            setRangeEndpoints(ctx, range, lfc, 0, lfc, 0);
                        } else {
                            setRangeEndpoints(ctx, range, list_item, 0, list_item, 0);
                        }
                        JS_FreeValue(ctx, lfc);
                        return true;
                    }
                }
                const ce_fn = getPropCStr(ctx, doc, "createElement");
                defer JS_FreeValue(ctx, ce_fn);
                if (jsIsObj(list_parent) && JS_IsFunction(ctx, ce_fn)) {
                    const sep_tag = if (default_sep.len > 0) default_sep else "div";
                    const dj = jsNewString(ctx, sep_tag);
                    let dca: [1]JSValue = [dj];
                    const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&dca[0])) };
                    JS_FreeValue(ctx, dj);
                    if (!jsIsException(wrapper)) {
                        defer JS_FreeValue(ctx, wrapper);
                        let mguard: usize = 0;
                        while (delGetChildCount(ctx, list_item) > 0 && mguard < 4096) : (mguard += 1) {
                            const ch = delGetChildAt(ctx, list_item, 0);
                            if (!jsIsObj(ch)) {
                                JS_FreeValue(ctx, ch);
                                break;
                            }
                            delAppendChild(ctx, wrapper, ch);
                            JS_FreeValue(ctx, ch);
                        }
                        if (delGetChildCount(ctx, wrapper) == 0) {
                            const bj = jsNewString(ctx, "br");
                            let bca: [1]JSValue = [bj];
                            const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
                            JS_FreeValue(ctx, bj);
                            if (!jsIsException(br_el)) {
                                delAppendChild(ctx, wrapper, br_el);
                                JS_FreeValue(ctx, br_el);
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }

                        if (!jsIsObj(prev_item)) {
                            delInsertBefore(ctx, list_parent, wrapper, list_elem);
                            delRemoveChild(ctx, list_elem, list_item);
                            if (delGetChildCount(ctx, list_elem) == 0) {
                                delRemoveChild(ctx, list_parent, list_elem);
                            }
                            let before_w = getPropCStr(ctx, wrapper, "previousSibling");
                            let bw_guard: usize = 0;
                            while (jsIsObj(before_w) && bw_guard < 64) : (bw_guard += 1) {
                                const bnt = getPropInt(ctx, before_w, "nodeType", 0);
                                if (bnt == 8 || (bnt == 3 && delIsSkippableTextNode(ctx, before_w, alloc))) {
                                    const bp = getPropCStr(ctx, before_w, "previousSibling");
                                    JS_FreeValue(ctx, before_w);
                                    before_w = bp;
                                    continue;
                                }
                                break;
                            }
                            if (jsIsObj(before_w) && delIsBrNode(ctx, before_w, alloc) &&
                                isNodeEditable(ctx, before_w) &&
                                itHasVisibleBeforeInBlock(ctx, before_w, host, alloc))
                            {
                                delRemoveChild(ctx, list_parent, before_w);
                            }
                            JS_FreeValue(ctx, before_w);
                        } else if (!jsIsObj(next_item)) {
                            const after_list = getPropCStr(ctx, list_elem, "nextSibling");
                            if (jsIsObj(after_list)) {
                                delInsertBefore(ctx, list_parent, wrapper, after_list);
                            } else {
                                delAppendChild(ctx, list_parent, wrapper);
                            }
                            JS_FreeValue(ctx, after_list);
                            delRemoveChild(ctx, list_elem, list_item);
                            if (delGetChildCount(ctx, list_elem) == 0) {
                                delRemoveChild(ctx, list_parent, list_elem);
                            }
                        } else {
                            const ltag2 = getNodeTagLower(ctx, list_elem, alloc);
                            const ltag_js = jsNewString(ctx, ltag2);
                            if (ltag2.len > 0) unsafe { alloc.free(ltag2); }
                            let nla: [1]JSValue = [ltag_js];
                            const new_list = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&nla[0])) };
                            JS_FreeValue(ctx, ltag_js);
                            const after_list = getPropCStr(ctx, list_elem, "nextSibling");
                            if (jsIsObj(after_list)) {
                                delInsertBefore(ctx, list_parent, wrapper, after_list);
                            } else {
                                delAppendChild(ctx, list_parent, wrapper);
                            }
                            delRemoveChild(ctx, list_elem, list_item);
                            if (!jsIsException(new_list)) {
                                defer JS_FreeValue(ctx, new_list);
                                if (jsIsObj(after_list)) {
                                    delInsertBefore(ctx, list_parent, new_list, after_list);
                                } else {
                                    delAppendChild(ctx, list_parent, new_list);
                                }
                                let cur_mv = unsafe { JS_DupValue(ctx, next_item) };
                                let sguard: usize = 0;
                                while (jsIsObj(cur_mv) && sguard < 4096) : (sguard += 1) {
                                    const nxt_mv = getPropCStr(ctx, cur_mv, "nextSibling");
                                    delAppendChild(ctx, new_list, cur_mv);
                                    JS_FreeValue(ctx, cur_mv);
                                    cur_mv = nxt_mv;
                                }
                                JS_FreeValue(ctx, cur_mv);
                            } else {
                                * = JS_GetException(ctx);
                            }
                            JS_FreeValue(ctx, after_list);
                        }

                        const wfc = getPropCStr(ctx, wrapper, "firstChild");
                        if (jsIsObj(wfc) && getPropInt(ctx, wfc, "nodeType", 0) == 3) {
                            setRangeEndpoints(ctx, range, wfc, 0, wfc, 0);
                        } else {
                            setRangeEndpoints(ctx, range, wrapper, 0, wrapper, 0);
                        }
                        JS_FreeValue(ctx, wfc);
                        return true;
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
            }
        }
    }

    if (!is_forward && so == 0) {
        if (delTryOutdentIndentElemAtStart(ctx, doc, range, sc, host, alloc)) {
            return true;
        }
    }

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        let pre_fg: ([]u8)? = null;
        if (isOverridePropActive(ctx, st, "override_createlink") && !isOverridePropActive(ctx, st, "override_forecolor")) {
            pre_fg = getNodeColorValue(ctx, sc, false, alloc);
        }
        defer {
            if (fg := pre_fg) {
                unsafe { alloc.free(fg); }
            }
        }
        let pre_fs: []const u8 = "";
        const has_sub_sup_ov = (getStyleOverride(ctx, st, "subscript") == true) ||
            (getStyleOverride(ctx, st, "superscript") == true);
        if (has_sub_sup_ov && !isOverridePropActive(ctx, st, "override_fontsize") && !isOverridePropActive(ctx, st, "override_fontsize_inner")) {
            pre_fs = getNodeFontSizeValue(ctx, sc, alloc);
        }
        if (delDeleteTextCodepoint(ctx, doc, range, sc, so, is_forward, host, alloc)) {
            if (fg := pre_fg) {
                if (!isOverridePropActive(ctx, st, "override_forecolor")) {
                    const post_sc = getPropCStr(ctx, range, "startContainer");
                    if (!jsIsObj(post_sc) || !ihHasAncestorTag(ctx, post_sc, true, host, "a", alloc)) {
                        setValueOverride(ctx, st, "forecolor", fg);
                    }
                    JS_FreeValue(ctx, post_sc);
                }
            }
            if (pre_fs.len > 0 && jsIsObj(st) && !isOverridePropActive(ctx, st, "override_fontsize")) {
                unsafe { * = JS_SetPropertyStr(ctx, st, "override_fontsize_inner", jsNewString(ctx, pre_fs)); }
            }
            return true;
        }
    }

    // Boundary or Element-container deletion within editing host
    let cur_parent = jsNull();
    let cur_idx: i32 = 0;
    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        cur_parent = getPropCStr(ctx, sc, "parentNode");
        if (jsIsObj(cur_parent)) {
            const self_idx = delGetIndexInParent(ctx, sc, cur_parent);
            cur_idx = if (is_forward) self_idx + 1 else self_idx;
        }
    } else if (getPropInt(ctx, sc, "nodeType", 0) == 1) {
        cur_parent = unsafe { JS_DupValue(ctx, sc) };
        cur_idx = so;
    }

    let steps: i32 = 0;
    while (jsIsObj(cur_parent) && steps < 64) : (steps += 1) {
        if (!is_forward) {
            if (cur_idx > 0) {
                const prev = delGetChildAt(ctx, cur_parent, cur_idx - 1);
                if (!jsIsObj(prev)) {
                    JS_FreeValue(ctx, prev);
                    break;
                }
                if (getPropInt(ctx, prev, "nodeType", 0) == 3) {
                    const plen = getNodeTextLen(ctx, prev);
                    if (plen > 0) {
                        const ok = delDeleteTextCodepoint(ctx, doc, range, prev, plen, false, host, alloc);
                        JS_FreeValue(ctx, prev);
                        if (ok) {
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        break;
                    }
                    delRemoveChild(ctx, cur_parent, prev);
                    JS_FreeValue(ctx, prev);
                    cur_idx -= 1;
                    continue;
                }
                if (getPropInt(ctx, prev, "nodeType", 0) == 1) {
                    if (delIsInvisibleElem(ctx, prev, alloc)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        cur_idx -= 1;
                        continue;
                    }
                    if (delIsTableBoundaryElem(ctx, prev, alloc)) {
                        JS_FreeValue(ctx, prev);
                        break;
                    }
                    if (!isNodeEditable(ctx, prev)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx - 1, cur_parent, cur_idx - 1);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsAnchorTag(ctx, prev, alloc)) {
                        unwrapPreservingChildren(ctx, prev);
                        JS_FreeValue(ctx, prev);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsVoidLeafTag(ctx, prev, alloc)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx - 1, cur_parent, cur_idx - 1);
                        delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    const pcount = delGetChildCount(ctx, prev);
                    if (pcount == 0) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        cur_idx -= 1;
                        continue;
                    }
                    if (isBlockNodeForEditing(ctx, prev)) {
                        const at_cur = delGetChildAt(ctx, cur_parent, cur_idx);
                        if (jsIsObj(at_cur) && delIsBrNode(ctx, at_cur, alloc)) {
                            delRemoveChild(ctx, cur_parent, at_cur);
                            JS_FreeValue(ctx, at_cur);
                            * = delMergeAdjacentSameLists(ctx, prev, alloc);
                            const dst_blk = delDeepestLastBlock(ctx, prev, alloc);
                            let lc = getPropCStr(ctx, dst_blk, "lastChild");
                            if (jsIsObj(lc) && delIsBrNode(ctx, lc, alloc) && itHasVisibleBeforeInBlock(ctx, lc, host, alloc)) {
                                delRemoveChild(ctx, dst_blk, lc);
                                JS_FreeValue(ctx, lc);
                                lc = getPropCStr(ctx, dst_blk, "lastChild");
                            }
                            if (jsIsObj(lc) && getPropInt(ctx, lc, "nodeType", 0) == 3) {
                                const loff = getNodeTextLen(ctx, lc);
                                setRangeEndpoints(ctx, range, lc, loff, lc, loff);
                            } else {
                                const dcnt = delGetChildCount(ctx, dst_blk);
                                setRangeEndpoints(ctx, range, dst_blk, dcnt, dst_blk, dcnt);
                            }
                            JS_FreeValue(ctx, lc);
                            JS_FreeValue(ctx, dst_blk);
                            JS_FreeValue(ctx, prev);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        if (jsIsObj(at_cur) && !(getPropInt(ctx, at_cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, at_cur))) {
                            let dst_blk = delDeepestLastBlock(ctx, prev, alloc);
                            if (ipIsFlexOrGridDisplay(ctx, dst_blk, alloc)) {
                                let last_item = getPropCStr(ctx, dst_blk, "lastChild");
                                let lguard: usize = 0;
                                while (jsIsObj(last_item) && lguard < 64) : (lguard += 1) {
                                    const lnt = getPropInt(ctx, last_item, "nodeType", 0);
                                    if (lnt == 8 || (lnt == 3 && delIsSkippableTextNode(ctx, last_item, alloc))) {
                                        const lp = getPropCStr(ctx, last_item, "previousSibling");
                                        JS_FreeValue(ctx, last_item);
                                        last_item = lp;
                                        continue;
                                    }
                                    break;
                                }
                                if (jsIsObj(last_item) &&
                                    getPropInt(ctx, last_item, "nodeType", 0) == 1 &&
                                    isNodeEditable(ctx, last_item) &&
                                    !delIsTableBoundaryElem(ctx, last_item, alloc) &&
                                    !delIsVoidLeafTag(ctx, last_item, alloc) &&
                                    delGetChildCount(ctx, last_item) > 0)
                                {
                                    JS_FreeValue(ctx, dst_blk);
                                    dst_blk = last_item;
                                } else {
                                    JS_FreeValue(ctx, last_item);
                                }
                            }
                            delMergeInlineRunIntoBlock(ctx, doc, range, dst_blk, at_cur, cur_parent, host, style_with_css, alloc);
                            JS_FreeValue(ctx, dst_blk);
                            JS_FreeValue(ctx, at_cur);
                            JS_FreeValue(ctx, prev);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        JS_FreeValue(ctx, at_cur);
                    }
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = prev;
                    cur_idx = pcount;
                    continue;
                }
                JS_FreeValue(ctx, prev);
                cur_idx -= 1;
                continue;
            } else {
                // cur_idx == 0
                if (delIsTableCellElem(ctx, cur_parent, alloc)) {
                    let prev_cell = jsNull();
                    let ps_cell = getPropCStr(ctx, cur_parent, "previousSibling");
                    let cg1: usize = 0;
                    while (jsIsObj(ps_cell) && cg1 < 64) : (cg1 += 1) {
                        if (delIsTableCellElem(ctx, ps_cell, alloc)) {
                            prev_cell = ps_cell;
                            ps_cell = jsNull();
                            break;
                        }
                        const np = getPropCStr(ctx, ps_cell, "previousSibling");
                        JS_FreeValue(ctx, ps_cell);
                        ps_cell = np;
                    }
                    JS_FreeValue(ctx, ps_cell);
                    if (!jsIsObj(prev_cell)) {
                        const cur_tr = getPropCStr(ctx, cur_parent, "parentNode");
                        if (jsIsObj(cur_tr)) {
                            let prev_tr = getPropCStr(ctx, cur_tr, "previousSibling");
                            let cg2: usize = 0;
                            while (jsIsObj(prev_tr) && cg2 < 64) : (cg2 += 1) {
                                if (getPropInt(ctx, prev_tr, "nodeType", 0) == 1) {
                                    let lc_tr = getPropCStr(ctx, prev_tr, "lastChild");
                                    let cg3: usize = 0;
                                    while (jsIsObj(lc_tr) && cg3 < 64) : (cg3 += 1) {
                                        if (delIsTableCellElem(ctx, lc_tr, alloc)) {
                                            prev_cell = lc_tr;
                                            lc_tr = jsNull();
                                            break;
                                        }
                                        const lp = getPropCStr(ctx, lc_tr, "previousSibling");
                                        JS_FreeValue(ctx, lc_tr);
                                        lc_tr = lp;
                                    }
                                    JS_FreeValue(ctx, lc_tr);
                                    if (jsIsObj(prev_cell)) break;
                                }
                                const ntr = getPropCStr(ctx, prev_tr, "previousSibling");
                                JS_FreeValue(ctx, prev_tr);
                                prev_tr = ntr;
                            }
                            JS_FreeValue(ctx, prev_tr);
                        }
                        JS_FreeValue(ctx, cur_tr);
                    }
                    if (jsIsObj(prev_cell)) {
                        if (isNodeEditable(ctx, prev_cell)) {
                            let pc_last = getPropCStr(ctx, prev_cell, "lastChild");
                            let lcg: usize = 0;
                            while (jsIsObj(pc_last) && lcg < 64) : (lcg += 1) {
                                const lnt = getPropInt(ctx, pc_last, "nodeType", 0);
                                if (lnt == 8 || (lnt == 3 && delIsSkippableTextNode(ctx, pc_last, alloc))) {
                                    const lp = getPropCStr(ctx, pc_last, "previousSibling");
                                    JS_FreeValue(ctx, pc_last);
                                    pc_last = lp;
                                    continue;
                                }
                                break;
                            }
                            if (jsIsObj(pc_last) && delIsBrNode(ctx, pc_last, alloc) &&
                                itHasVisibleBeforeInBlock(ctx, pc_last, host, alloc))
                            {
                                delRemoveChild(ctx, prev_cell, pc_last);
                                JS_FreeValue(ctx, pc_last);
                                JS_FreeValue(ctx, prev_cell);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            JS_FreeValue(ctx, pc_last);
                        }
                        JS_FreeValue(ctx, prev_cell);
                    } else {
                        const tbl = delFindEnclosingTable(ctx, cur_parent, host, alloc);
                        if (jsIsObj(tbl)) {
                            const tbl_p = getPropCStr(ctx, tbl, "parentNode");
                            let before_tbl = getPropCStr(ctx, tbl, "previousSibling");
                            let btg: usize = 0;
                            while (jsIsObj(before_tbl) && btg < 64) : (btg += 1) {
                                const bnt = getPropInt(ctx, before_tbl, "nodeType", 0);
                                if (bnt == 8 || (bnt == 3 && delIsSkippableTextNode(ctx, before_tbl, alloc))) {
                                    const bp = getPropCStr(ctx, before_tbl, "previousSibling");
                                    JS_FreeValue(ctx, before_tbl);
                                    before_tbl = bp;
                                    continue;
                                }
                                break;
                            }
                            if (jsIsObj(tbl_p) && jsIsObj(before_tbl) &&
                                delIsBrNode(ctx, before_tbl, alloc) &&
                                isNodeEditable(ctx, before_tbl) &&
                                itHasVisibleBeforeInBlock(ctx, before_tbl, host, alloc))
                            {
                                delRemoveChild(ctx, tbl_p, before_tbl);
                                JS_FreeValue(ctx, before_tbl);
                                JS_FreeValue(ctx, tbl_p);
                                JS_FreeValue(ctx, tbl);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            JS_FreeValue(ctx, before_tbl);
                            JS_FreeValue(ctx, tbl_p);
                            JS_FreeValue(ctx, tbl);
                        }
                    }
                    break;
                }
                if ((jsIsObj(host) && jsStrictEq(cur_parent, host)) || delIsTableBoundaryElem(ctx, cur_parent, alloc)) {
                    break;
                }
                const up_parent = getPropCStr(ctx, cur_parent, "parentNode");
                if (!jsIsObj(up_parent)) {
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                if (!isBlockNodeForEditing(ctx, cur_parent)) {
                    if (getPropInt(ctx, cur_parent, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_parent)) {
                        const fg_container = ipFindEnclosingFlexOrGridContainer(ctx, cur_parent, host, alloc);
                        if (jsIsObj(fg_container)) {
                            const prev_sib = ipFindAdjacentFlexOrGridItem(ctx, cur_parent, fg_container, false, alloc);
                            if (jsIsObj(prev_sib) &&
                                getPropInt(ctx, prev_sib, "nodeType", 0) == 1 &&
                                isNodeEditable(ctx, prev_sib) &&
                                !delIsTableBoundaryElem(ctx, prev_sib, alloc) &&
                                !delIsVoidLeafTag(ctx, prev_sib, alloc))
                            {
                                delMergeBlocks(ctx, doc, range, prev_sib, cur_parent, host, style_with_css, alloc);
                                JS_FreeValue(ctx, prev_sib);
                                JS_FreeValue(ctx, fg_container);
                                JS_FreeValue(ctx, up_parent);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            JS_FreeValue(ctx, prev_sib);
                            JS_FreeValue(ctx, fg_container);
                        }
                    }
                    const pidx = delGetIndexInParent(ctx, cur_parent, up_parent);
                    if (getPropInt(ctx, cur_parent, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_parent) &&
                        !delIsVoidLeafTag(ctx, cur_parent, alloc) && delGetChildCount(ctx, cur_parent) == 0)
                    {
                        delRemoveChild(ctx, up_parent, cur_parent);
                    }
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = up_parent;
                    cur_idx = pidx;
                    continue;
                }
                // cur_parent is a block at offset 0: climb to find previous sibling to merge
                const src_block = unsafe { JS_DupValue(ctx, cur_parent) };
                let climb = unsafe { JS_DupValue(ctx, cur_parent) };
                let cparent = up_parent;
                let cguard: usize = 0;
                let handled = false;
                while (jsIsObj(climb) && jsIsObj(cparent) && cguard < 32) : (cguard += 1) {
                    let prev_sib = getPropCStr(ctx, climb, "previousSibling");
                    let pskip: usize = 0;
                    while (jsIsObj(prev_sib) && pskip < 64) : (pskip += 1) {
                        const pnt = getPropInt(ctx, prev_sib, "nodeType", 0);
                        if (pnt == 8 && isNodeEditable(ctx, cparent)) {
                            const pp = getPropCStr(ctx, prev_sib, "previousSibling");
                            delRemoveChild(ctx, cparent, prev_sib);
                            JS_FreeValue(ctx, prev_sib);
                            prev_sib = pp;
                            continue;
                        }
                        if (pnt == 3 && isNodeEditable(ctx, cparent)) {
                            const tlen = getNodeTextLen(ctx, prev_sib);
                            let is_skip_ws = (tlen == 0);
                            if (!is_skip_ws && lbGetWhiteSpaceMode(ctx, prev_sib, alloc) != 1) {
                                const tv = getPropCStr(ctx, prev_sib, "data");
                                if (!jsIsUndefined(tv)) {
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
                                        is_skip_ws = all_ws;
                                        unsafe { alloc.free(ts); }
                                    }
                                }
                                JS_FreeValue(ctx, tv);
                            }
                            if (is_skip_ws) {
                                const pp = getPropCStr(ctx, prev_sib, "previousSibling");
                                delRemoveChild(ctx, cparent, prev_sib);
                                JS_FreeValue(ctx, prev_sib);
                                prev_sib = pp;
                                continue;
                            }
                            break;
                        }
                        if (pnt == 1 && isNodeEditable(ctx, prev_sib) &&
                            !delIsVoidLeafTag(ctx, prev_sib, alloc) &&
                            !delIsTableBoundaryElem(ctx, prev_sib, alloc)) {
                            if (delIsInvisibleElem(ctx, prev_sib, alloc) || delGetChildCount(ctx, prev_sib) == 0) {
                                const pp = getPropCStr(ctx, prev_sib, "previousSibling");
                                delRemoveChild(ctx, cparent, prev_sib);
                                JS_FreeValue(ctx, prev_sib);
                                prev_sib = pp;
                                continue;
                            }
                        }
                        break;
                    }
                    if (jsIsObj(prev_sib)) {
                        if (delIsTableBoundaryElem(ctx, prev_sib, alloc)) {
                            JS_FreeValue(ctx, prev_sib);
                            handled = true;
                            break;
                        }
                        if (delIsBrNode(ctx, prev_sib, alloc)) {
                            const before_br = getPropCStr(ctx, prev_sib, "previousSibling");
                            const br_after_inline = jsIsObj(before_br) &&
                                !delIsBrNode(ctx, before_br, alloc) &&
                                !(getPropInt(ctx, before_br, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, before_br));
                            JS_FreeValue(ctx, before_br);
                            delRemoveChild(ctx, cparent, prev_sib);
                            JS_FreeValue(ctx, prev_sib);
                            if (br_after_inline) {
                                delUnwrapBlockBefore(ctx, doc, range, cparent, climb, src_block, host, style_with_css, alloc);
                            }
                            handled = true;
                            break;
                        }
                        if (getPropInt(ctx, prev_sib, "nodeType", 0) == 1) {
                            const ptag_hr = getNodeTagLower(ctx, prev_sib, alloc);
                            const is_hr_sib = std.mem.eql(u8, ptag_hr, "hr");
                            if (ptag_hr.len > 0) unsafe { alloc.free(ptag_hr); }
                            if (is_hr_sib) {
                                delRemoveChild(ctx, cparent, prev_sib);
                                JS_FreeValue(ctx, prev_sib);
                                handled = true;
                                break;
                            }
                        }
                        if (!isNodeEditable(ctx, prev_sib) ||
                            (outdentIsListElem(ctx, prev_sib, alloc) && delHasOnlyNonEditableChildren(ctx, prev_sib, alloc)))
                        {
                            const was_list_elem = outdentIsListElem(ctx, prev_sib, alloc);
                            const prev_is_inline_nonedit = !was_list_elem &&
                                !(getPropInt(ctx, prev_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, prev_sib));
                            let before_nonedit = if (was_list_elem || prev_is_inline_nonedit) getPropCStr(ctx, prev_sib, "previousSibling") else jsNull();
                            delRemoveChild(ctx, cparent, prev_sib);
                            JS_FreeValue(ctx, prev_sib);
                            if (prev_is_inline_nonedit && isNodeEditable(ctx, cparent)) {
                                let scan = unsafe { JS_DupValue(ctx, before_nonedit) };
                                let only_skippable_on_line = true;
                                let sguard: usize = 0;
                                while (jsIsObj(scan) && sguard < 64) : (sguard += 1) {
                                    const snt = getPropInt(ctx, scan, "nodeType", 0);
                                    if (snt == 8 || (snt == 3 && delIsSkippableTextNode(ctx, scan, alloc))) {
                                        const sp = getPropCStr(ctx, scan, "previousSibling");
                                        JS_FreeValue(ctx, scan);
                                        scan = sp;
                                        continue;
                                    }
                                    if (snt == 1 && (isBlockNodeForEditing(ctx, scan) || delIsBrNode(ctx, scan, alloc))) {
                                        break;
                                    }
                                    only_skippable_on_line = false;
                                    break;
                                }
                                JS_FreeValue(ctx, scan);
                                if (only_skippable_on_line) {
                                    let rm = unsafe { JS_DupValue(ctx, before_nonedit) };
                                    let rguard: usize = 0;
                                    while (jsIsObj(rm) && rguard < 64) : (rguard += 1) {
                                        const rnt = getPropInt(ctx, rm, "nodeType", 0);
                                        if (rnt == 3 && delIsSkippableTextNode(ctx, rm, alloc)) {
                                            const rp = getPropCStr(ctx, rm, "previousSibling");
                                            delRemoveChild(ctx, cparent, rm);
                                            JS_FreeValue(ctx, rm);
                                            rm = rp;
                                            continue;
                                        }
                                        if (rnt == 8) {
                                            const rp = getPropCStr(ctx, rm, "previousSibling");
                                            JS_FreeValue(ctx, rm);
                                            rm = rp;
                                            continue;
                                        }
                                        break;
                                    }
                                    JS_FreeValue(ctx, rm);
                                }
                            }
                            if (was_list_elem) {
                                let bskip: usize = 0;
                                while (jsIsObj(before_nonedit) && bskip < 64) : (bskip += 1) {
                                    const bnt = getPropInt(ctx, before_nonedit, "nodeType", 0);
                                    if (bnt == 8 || (bnt == 3 && delIsSkippableTextNode(ctx, before_nonedit, alloc))) {
                                        const bp = getPropCStr(ctx, before_nonedit, "previousSibling");
                                        JS_FreeValue(ctx, before_nonedit);
                                        before_nonedit = bp;
                                        continue;
                                    }
                                    break;
                                }
                                if (jsIsObj(before_nonedit) &&
                                    getPropInt(ctx, before_nonedit, "nodeType", 0) == 1 &&
                                    isBlockNodeForEditing(ctx, before_nonedit) &&
                                    isNodeEditable(ctx, before_nonedit) &&
                                    !delIsTableBoundaryElem(ctx, before_nonedit, alloc) &&
                                    !(outdentIsListElem(ctx, before_nonedit, alloc) && delHasOnlyNonEditableChildren(ctx, before_nonedit, alloc)))
                                {
                                    const dst_blk = delDeepestLastBlock(ctx, before_nonedit, alloc);
                                    delStripBoundarySpacesBeforeMerge(ctx, dst_blk, src_block, alloc);
                                    delMergeBlocks(ctx, doc, range, dst_blk, src_block, host, style_with_css, alloc);
                                    JS_FreeValue(ctx, dst_blk);
                                }
                            }
                            JS_FreeValue(ctx, before_nonedit);
                            handled = true;
                            break;
                        }
                        if (getPropInt(ctx, prev_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, prev_sib) && isNodeEditable(ctx, prev_sib)) {
                            const dst_blk = delDeepestLastBlock(ctx, prev_sib, alloc);
                            delStripBoundarySpacesBeforeMerge(ctx, dst_blk, src_block, alloc);
                            delMergeBlocks(ctx, doc, range, dst_blk, src_block, host, style_with_css, alloc);
                            JS_FreeValue(ctx, dst_blk);
                            JS_FreeValue(ctx, prev_sib);
                            handled = true;
                            break;
                        }
                        // prev_sib is editable inline content: unwrap src_block into cparent before climb
                        delUnwrapBlockBefore(ctx, doc, range, cparent, climb, src_block, host, style_with_css, alloc);
                        JS_FreeValue(ctx, prev_sib);
                        handled = true;
                        break;
                    }
                    JS_FreeValue(ctx, prev_sib);
                    if ((jsIsObj(host) && jsStrictEq(cparent, host)) || delIsTableBoundaryElem(ctx, cparent, alloc)) {
                        break;
                    }
                    const next_up = getPropCStr(ctx, cparent, "parentNode");
                    JS_FreeValue(ctx, climb);
                    climb = cparent;
                    cparent = next_up;
                }
                if (!handled && isNodeEditable(ctx, src_block) &&
                    !delIsTableBoundaryElem(ctx, src_block, alloc) &&
                    (delBlockHasOnlyPlaceholderBr(ctx, src_block, alloc) || delBlockHasOnlyComments(ctx, src_block))) {
                    const rm_parent = getPropCStr(ctx, src_block, "parentNode");
                    if (jsIsObj(rm_parent) && isNodeEditable(ctx, rm_parent) &&
                        (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, rm_parent))) {
                        const rm_idx = delGetIndexInParent(ctx, src_block, rm_parent);
                        let has_sib = false;
                        let s_node = getPropCStr(ctx, src_block, "nextSibling");
                        let sguard: usize = 0;
                        while (jsIsObj(s_node) && sguard < 64) : (sguard += 1) {
                            const snt = getPropInt(ctx, s_node, "nodeType", 0);
                            if (snt != 8 && !(snt == 3 && delIsSkippableTextNode(ctx, s_node, alloc))) {
                                has_sib = true;
                                break;
                            }
                            const sn = getPropCStr(ctx, s_node, "nextSibling");
                            JS_FreeValue(ctx, s_node);
                            s_node = sn;
                        }
                        JS_FreeValue(ctx, s_node);
                        if (!has_sib) {
                            delRemoveChild(ctx, rm_parent, src_block);
                            let p_cur = unsafe { JS_DupValue(ctx, rm_parent) };
                            let p_stop = unsafe { JS_DupValue(ctx, rm_parent) };
                            let p_idx: i32 = rm_idx;
                            let pguard: usize = 0;
                            while (jsIsObj(p_cur) && pguard < 32) : (pguard += 1) {
                                if (jsIsObj(host) && jsStrictEq(p_cur, host)) break;
                                if (delIsTableBoundaryElem(ctx, p_cur, alloc)) break;
                                if (!isBlockNodeForEditing(ctx, p_cur)) break;
                                if (!isNodeEditable(ctx, p_cur)) break;
                                if (!delBlockHasOnlyComments(ctx, p_cur)) break;
                                const p_up = getPropCStr(ctx, p_cur, "parentNode");
                                if (!jsIsObj(p_up) || !isNodeEditable(ctx, p_up) ||
                                    (jsIsObj(host) && !delIsAncestorOrSelf(ctx, host, p_up))) {
                                    JS_FreeValue(ctx, p_up);
                                    break;
                                }
                                p_idx = delGetIndexInParent(ctx, p_cur, p_up);
                                delRemoveChild(ctx, p_up, p_cur);
                                JS_FreeValue(ctx, p_cur);
                                p_cur = p_up;
                                JS_FreeValue(ctx, p_stop);
                                p_stop = unsafe { JS_DupValue(ctx, p_cur) };
                            }
                            JS_FreeValue(ctx, p_cur);
                            setRangeEndpoints(ctx, range, p_stop, p_idx, p_stop, p_idx);
                            if (jsIsObj(host) && jsStrictEq(p_stop, host) && delGetChildCount(ctx, host) == 0) {
                                delEnsureEditingHostPlaceholderBr(ctx, doc, range, host, alloc);
                            }
                            JS_FreeValue(ctx, p_stop);
                            handled = true;
                        }
                    }
                    JS_FreeValue(ctx, rm_parent);
                }
                JS_FreeValue(ctx, climb);
                JS_FreeValue(ctx, cparent);
                JS_FreeValue(ctx, src_block);
                JS_FreeValue(ctx, cur_parent);
                if (handled) return true;
                return true;
            }
        } else {
            // is_forward
            const cnt = delGetChildCount(ctx, cur_parent);
            if (cur_idx < cnt) {
                const nxt = delGetChildAt(ctx, cur_parent, cur_idx);
                if (!jsIsObj(nxt)) {
                    JS_FreeValue(ctx, nxt);
                    break;
                }
                if (getPropInt(ctx, nxt, "nodeType", 0) == 3) {
                    const nlen = getNodeTextLen(ctx, nxt);
                    if (nlen > 0) {
                        const ok = delDeleteTextCodepoint(ctx, doc, range, nxt, 0, true, host, alloc);
                        JS_FreeValue(ctx, nxt);
                        if (ok) {
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        break;
                    }
                    delRemoveChild(ctx, cur_parent, nxt);
                    JS_FreeValue(ctx, nxt);
                    continue;
                }
                if (getPropInt(ctx, nxt, "nodeType", 0) == 1) {
                    if (delIsInvisibleElem(ctx, nxt, alloc)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        continue;
                    }
                    if (delIsTableBoundaryElem(ctx, nxt, alloc)) {
                        JS_FreeValue(ctx, nxt);
                        break;
                    }
                    if (!isNodeEditable(ctx, nxt)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsInlinePlaceholderBr(ctx, nxt, alloc)) {
                        // Check whether nxt is a collapsed trailing <br> (or <span><br></span>) before a block boundary
                        let has_visible_after = false;
                        let block_after = jsNull();
                        let block_after_parent = jsNull();
                        let walk_node = unsafe { JS_DupValue(ctx, nxt) };
                        let enc_block = jsNull();
                        let wguard: usize = 0;
                        while (jsIsObj(walk_node) && wguard < 32) : (wguard += 1) {
                            let s = getPropCStr(ctx, walk_node, "nextSibling");
                            let sguard: usize = 0;
                            while (jsIsObj(s) && sguard < 128) : (sguard += 1) {
                                const snt = getPropInt(ctx, s, "nodeType", 0);
                                if (snt == 8) {
                                    const sn = getPropCStr(ctx, s, "nextSibling");
                                    JS_FreeValue(ctx, s);
                                    s = sn;
                                    continue;
                                }
                                if (snt == 3 && delIsSkippableTextNode(ctx, s, alloc)) {
                                    const sn = getPropCStr(ctx, s, "nextSibling");
                                    JS_FreeValue(ctx, s);
                                    s = sn;
                                    continue;
                                }
                                if (snt == 1 && delIsInvisibleElem(ctx, s, alloc)) {
                                    const sn = getPropCStr(ctx, s, "nextSibling");
                                    JS_FreeValue(ctx, s);
                                    s = sn;
                                    continue;
                                }
                                if (snt == 1 && isBlockNodeForEditing(ctx, s)) {
                                    block_after = s;
                                    block_after_parent = getPropCStr(ctx, walk_node, "parentNode");
                                    s = jsNull();
                                    break;
                                }
                                has_visible_after = true;
                                JS_FreeValue(ctx, s);
                                s = jsNull();
                                break;
                            }
                            JS_FreeValue(ctx, s);
                            if (has_visible_after || jsIsObj(block_after)) break;
                            const wp = getPropCStr(ctx, walk_node, "parentNode");
                            JS_FreeValue(ctx, walk_node);
                            walk_node = wp;
                            if (!jsIsObj(walk_node)) break;
                            if ((jsIsObj(host) && jsStrictEq(walk_node, host)) || isBlockNodeForEditing(ctx, walk_node)) {
                                enc_block = unsafe { JS_DupValue(ctx, walk_node) };
                                break;
                            }
                        }
                        JS_FreeValue(ctx, walk_node);

                        if (has_visible_after) {
                            // Real visible <br> with more inline content after it: just delete it
                            JS_FreeValue(ctx, block_after);
                            JS_FreeValue(ctx, block_after_parent);
                            JS_FreeValue(ctx, enc_block);
                            delRemoveChild(ctx, cur_parent, nxt);
                            JS_FreeValue(ctx, nxt);
                            setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                            delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        if (jsIsObj(block_after)) {
                            // Collapsed trailing <br> immediately before a sibling block (e.g. foo[]<br><p>bar</p>)
                            const has_inline_before = itHasVisibleBeforeInBlock(ctx, nxt, host, alloc);
                            const nested_list_in_li = !has_inline_before &&
                                jsIsObj(block_after_parent) &&
                                outdentIsLiElem(ctx, block_after_parent, alloc) &&
                                outdentIsListElem(ctx, block_after, alloc);
                            delRemoveChild(ctx, cur_parent, nxt);
                            JS_FreeValue(ctx, nxt);
                            if (has_inline_before || nested_list_in_li) {
                                delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                                if (!delIsTableBoundaryElem(ctx, block_after, alloc) && isNodeEditable(ctx, block_after)) {
                                    const inner_next = delDeepestFirstBlock(ctx, block_after, alloc);
                                    delUnwrapBlockBefore(ctx, doc, range, block_after_parent, block_after, inner_next, host, style_with_css, alloc);
                                    JS_FreeValue(ctx, inner_next);
                                }
                            } else {
                                setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                                delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                            }
                            JS_FreeValue(ctx, block_after);
                            JS_FreeValue(ctx, block_after_parent);
                            JS_FreeValue(ctx, enc_block);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        // Collapsed trailing <br> at the end of enc_block (or host)
                        if (jsIsObj(enc_block) && delIsTableCellElem(ctx, enc_block, alloc) &&
                            itHasVisibleBeforeInBlock(ctx, nxt, host, alloc))
                        {
                            delRemoveChild(ctx, cur_parent, nxt);
                            JS_FreeValue(ctx, nxt);
                            delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                            JS_FreeValue(ctx, enc_block);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        if (jsIsObj(enc_block) && !(jsIsObj(host) && jsStrictEq(enc_block, host)) && !delIsTableBoundaryElem(ctx, enc_block, alloc)) {
                            let up_p = jsNull();
                            const after_sib = delFindNextSiblingClimbing(ctx, enc_block, host, alloc, *up_p);
                            if (jsIsObj(after_sib) && delIsTableBoundaryElem(ctx, after_sib, alloc) &&
                                itHasVisibleBeforeInBlock(ctx, nxt, host, alloc))
                            {
                                delRemoveChild(ctx, cur_parent, nxt);
                                JS_FreeValue(ctx, nxt);
                                delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                                JS_FreeValue(ctx, after_sib);
                                JS_FreeValue(ctx, up_p);
                                JS_FreeValue(ctx, enc_block);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            if (jsIsObj(after_sib) && !delIsTableBoundaryElem(ctx, after_sib, alloc)) {
                                let trail_br = getPropCStr(ctx, nxt, "nextSibling");
                                let tb_guard: usize = 0;
                                while (jsIsObj(trail_br) && tb_guard < 64) : (tb_guard += 1) {
                                    const tbn = getPropCStr(ctx, trail_br, "nextSibling");
                                    if (getPropInt(ctx, trail_br, "nodeType", 0) == 3 && delIsSkippableTextNode(ctx, trail_br, alloc)) {
                                        delRemoveChild(ctx, cur_parent, trail_br);
                                    }
                                    JS_FreeValue(ctx, trail_br);
                                    trail_br = tbn;
                                }
                                JS_FreeValue(ctx, trail_br);
                                delRemoveChild(ctx, cur_parent, nxt);
                                JS_FreeValue(ctx, nxt);
                                delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                                * = delMergeNextIntoBlock(ctx, doc, range, enc_block, after_sib, up_p, host, style_with_css, alloc);
                                JS_FreeValue(ctx, after_sib);
                                JS_FreeValue(ctx, up_p);
                                JS_FreeValue(ctx, enc_block);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            JS_FreeValue(ctx, after_sib);
                            JS_FreeValue(ctx, up_p);
                            if (isNodeEditable(ctx, enc_block) &&
                                delBlockHasOnlyPlaceholderBr(ctx, enc_block, alloc))
                            {
                                let isolated_chain = true;
                                let chk = unsafe { JS_DupValue(ctx, enc_block) };
                                let chkg: usize = 0;
                                while (jsIsObj(chk) && chkg < 32) : (chkg += 1) {
                                    if (jsIsObj(host) && jsStrictEq(chk, host)) break;
                                    if (delIsTableBoundaryElem(ctx, chk, alloc) || !isBlockNodeForEditing(ctx, chk) || !isNodeEditable(ctx, chk)) {
                                        isolated_chain = false;
                                        break;
                                    }
                                    let ps = getPropCStr(ctx, chk, "previousSibling");
                                    let psg: usize = 0;
                                    while (jsIsObj(ps) && psg < 64) : (psg += 1) {
                                        const psnt = getPropInt(ctx, ps, "nodeType", 0);
                                        if (psnt != 8 && !(psnt == 3 && delIsSkippableTextNode(ctx, ps, alloc))) {
                                            isolated_chain = false;
                                            break;
                                        }
                                        const pp = getPropCStr(ctx, ps, "previousSibling");
                                        JS_FreeValue(ctx, ps);
                                        ps = pp;
                                    }
                                    JS_FreeValue(ctx, ps);
                                    if (!isolated_chain) break;
                                    let ns = getPropCStr(ctx, chk, "nextSibling");
                                    let nsg: usize = 0;
                                    while (jsIsObj(ns) && nsg < 64) : (nsg += 1) {
                                        const nsnt = getPropInt(ctx, ns, "nodeType", 0);
                                        if (nsnt != 8 && !(nsnt == 3 && delIsSkippableTextNode(ctx, ns, alloc))) {
                                            isolated_chain = false;
                                            break;
                                        }
                                        const nn = getPropCStr(ctx, ns, "nextSibling");
                                        JS_FreeValue(ctx, ns);
                                        ns = nn;
                                    }
                                    JS_FreeValue(ctx, ns);
                                    if (!isolated_chain) break;
                                    const cp_up = getPropCStr(ctx, chk, "parentNode");
                                    JS_FreeValue(ctx, chk);
                                    chk = cp_up;
                                }
                                JS_FreeValue(ctx, chk);
                                if (isolated_chain) {
                                    const rm_parent = getPropCStr(ctx, enc_block, "parentNode");
                                    if (jsIsObj(rm_parent) && isNodeEditable(ctx, rm_parent) &&
                                        (!jsIsObj(host) || delIsAncestorOrSelf(ctx, host, rm_parent)))
                                    {
                                        const rm_idx = delGetIndexInParent(ctx, enc_block, rm_parent);
                                        delRemoveChild(ctx, rm_parent, enc_block);
                                        let p_cur = unsafe { JS_DupValue(ctx, rm_parent) };
                                        let p_stop = unsafe { JS_DupValue(ctx, rm_parent) };
                                        let p_idx: i32 = rm_idx;
                                        let pguard: usize = 0;
                                        while (jsIsObj(p_cur) && pguard < 32) : (pguard += 1) {
                                            if (jsIsObj(host) && jsStrictEq(p_cur, host)) break;
                                            if (delIsTableBoundaryElem(ctx, p_cur, alloc)) break;
                                            if (!isBlockNodeForEditing(ctx, p_cur)) break;
                                            if (!isNodeEditable(ctx, p_cur)) break;
                                            if (!delBlockHasOnlyComments(ctx, p_cur)) break;
                                            const p_up = getPropCStr(ctx, p_cur, "parentNode");
                                            if (!jsIsObj(p_up) || !isNodeEditable(ctx, p_up) ||
                                                (jsIsObj(host) && !delIsAncestorOrSelf(ctx, host, p_up)))
                                            {
                                                JS_FreeValue(ctx, p_up);
                                                break;
                                            }
                                            p_idx = delGetIndexInParent(ctx, p_cur, p_up);
                                            delRemoveChild(ctx, p_up, p_cur);
                                            JS_FreeValue(ctx, p_cur);
                                            p_cur = p_up;
                                            JS_FreeValue(ctx, p_stop);
                                            p_stop = unsafe { JS_DupValue(ctx, p_cur) };
                                        }
                                        JS_FreeValue(ctx, p_cur);
                                        setRangeEndpoints(ctx, range, p_stop, p_idx, p_stop, p_idx);
                                        if (jsIsObj(host) && jsStrictEq(p_stop, host) && delGetChildCount(ctx, host) == 0) {
                                            delEnsureEditingHostPlaceholderBr(ctx, doc, range, host, alloc);
                                        }
                                        JS_FreeValue(ctx, p_stop);
                                        JS_FreeValue(ctx, rm_parent);
                                        JS_FreeValue(ctx, enc_block);
                                        JS_FreeValue(ctx, nxt);
                                        JS_FreeValue(ctx, cur_parent);
                                        return true;
                                    }
                                    JS_FreeValue(ctx, rm_parent);
                                }
                            }
                        }
                        // No mergeable next line (e.g. end of <td> or end of host): keep placeholder <br>
                        JS_FreeValue(ctx, enc_block);
                        JS_FreeValue(ctx, nxt);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsVoidLeafTag(ctx, nxt, alloc)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                        delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (isBlockNodeForEditing(ctx, nxt)) {
                        if (delHasInlineBeforeIdx(ctx, cur_parent, cur_idx, alloc)) {
                            if (ipIsFlexOrGridDisplay(ctx, nxt, alloc)) {
                                let first_item = delGetChildAt(ctx, nxt, 0);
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
                                    let prev_before = getPropCStr(ctx, nxt, "previousSibling");
                                    if (jsIsObj(prev_before)) {
                                        delStripTrailingPlaceholderBr(ctx, prev_before, alloc);
                                    }
                                    let caret_in_text = false;
                                    let caret_text_off: i32 = 0;
                                    let cdesc_guard: usize = 0;
                                    while (jsIsObj(prev_before) && cdesc_guard < 32) : (cdesc_guard += 1) {
                                        const cnt_p = getPropInt(ctx, prev_before, "nodeType", 0);
                                        if (cnt_p == 3) {
                                            caret_in_text = true;
                                            caret_text_off = getNodeTextLen(ctx, prev_before);
                                            break;
                                        }
                                        if (cnt_p == 1 && !isBlockNodeForEditing(ctx, prev_before) &&
                                            !delIsVoidLeafTag(ctx, prev_before, alloc) &&
                                            isNodeEditable(ctx, prev_before))
                                        {
                                            const inner_last = getPropCStr(ctx, prev_before, "lastChild");
                                            if (jsIsObj(inner_last)) {
                                                JS_FreeValue(ctx, prev_before);
                                                prev_before = inner_last;
                                                continue;
                                            }
                                            JS_FreeValue(ctx, inner_last);
                                        }
                                        break;
                                    }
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
                                            delInsertBefore(ctx, cur_parent, ch, nxt);
                                            JS_FreeValue(ctx, ch);
                                        }
                                    }
                                    delRemoveChild(ctx, nxt, first_item);
                                    if (delGetChildCount(ctx, nxt) == 0) {
                                        delRemoveChild(ctx, cur_parent, nxt);
                                    }
                                    if (caret_in_text) {
                                        setRangeEndpoints(ctx, range, prev_before, caret_text_off, prev_before, caret_text_off);
                                    } else {
                                        setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                                    }
                                    JS_FreeValue(ctx, prev_before);
                                    JS_FreeValue(ctx, first_item);
                                    JS_FreeValue(ctx, nxt);
                                    JS_FreeValue(ctx, cur_parent);
                                    return true;
                                }
                                JS_FreeValue(ctx, first_item);
                            }
                            const inner_next = delDeepestFirstBlock(ctx, nxt, alloc);
                            delUnwrapBlockBefore(ctx, doc, range, cur_parent, nxt, inner_next, host, style_with_css, alloc);
                            JS_FreeValue(ctx, inner_next);
                            JS_FreeValue(ctx, nxt);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                    }
                    const ncount = delGetChildCount(ctx, nxt);
                    if (ncount == 0) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        continue;
                    }
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = nxt;
                    cur_idx = 0;
                    continue;
                }
                JS_FreeValue(ctx, nxt);
                cur_idx += 1;
                continue;
            } else {
                // cur_idx >= cnt
                if ((jsIsObj(host) && jsStrictEq(cur_parent, host)) || delIsTableBoundaryElem(ctx, cur_parent, alloc)) {
                    break;
                }
                const up_parent = getPropCStr(ctx, cur_parent, "parentNode");
                if (!jsIsObj(up_parent)) {
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                if (isBlockNodeForEditing(ctx, cur_parent)) {
                    let found_parent = jsNull();
                    const next_sib = delFindNextSiblingClimbing(ctx, cur_parent, host, alloc, *found_parent);
                    if (jsIsObj(next_sib)) {
                        * = delMergeNextIntoBlock(ctx, doc, range, cur_parent, next_sib, found_parent, host, style_with_css, alloc);
                        JS_FreeValue(ctx, next_sib);
                        JS_FreeValue(ctx, found_parent);
                        JS_FreeValue(ctx, up_parent);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    JS_FreeValue(ctx, next_sib);
                    JS_FreeValue(ctx, found_parent);
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                if (getPropInt(ctx, cur_parent, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_parent)) {
                    const fg_container = ipFindEnclosingFlexOrGridContainer(ctx, cur_parent, host, alloc);
                    if (jsIsObj(fg_container)) {
                        const next_sib = ipFindAdjacentFlexOrGridItem(ctx, cur_parent, fg_container, true, alloc);
                        if (jsIsObj(next_sib) &&
                            getPropInt(ctx, next_sib, "nodeType", 0) == 1 &&
                            isNodeEditable(ctx, next_sib) &&
                            !delIsTableBoundaryElem(ctx, next_sib, alloc) &&
                            !delIsVoidLeafTag(ctx, next_sib, alloc))
                        {
                            delMergeBlocks(ctx, doc, range, cur_parent, next_sib, host, style_with_css, alloc);
                            JS_FreeValue(ctx, next_sib);
                            JS_FreeValue(ctx, fg_container);
                            JS_FreeValue(ctx, up_parent);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        if (!jsIsObj(next_sib)) {
                            let outer_parent = jsNull();
                            const outer_next = delFindNextSiblingClimbing(ctx, fg_container, host, alloc, *outer_parent);
                            if (jsIsObj(outer_next)) {
                                const ont = getPropInt(ctx, outer_next, "nodeType", 0);
                                if (ont == 3 || (ont == 1 && !isBlockNodeForEditing(ctx, outer_next) && !delIsTableBoundaryElem(ctx, outer_next, alloc) && !delIsBrNode(ctx, outer_next, alloc))) {
                                    delMergeInlineRunIntoBlock(ctx, doc, range, cur_parent, outer_next, outer_parent, host, style_with_css, alloc);
                                    JS_FreeValue(ctx, outer_next);
                                    JS_FreeValue(ctx, outer_parent);
                                    JS_FreeValue(ctx, next_sib);
                                    JS_FreeValue(ctx, fg_container);
                                    JS_FreeValue(ctx, up_parent);
                                    JS_FreeValue(ctx, cur_parent);
                                    return true;
                                }
                                if (ont == 1 &&
                                    isBlockNodeForEditing(ctx, outer_next) &&
                                    isNodeEditable(ctx, outer_next) &&
                                    !delIsTableBoundaryElem(ctx, outer_next, alloc) &&
                                    !delIsVoidLeafTag(ctx, outer_next, alloc))
                                {
                                    delMergeBlocks(ctx, doc, range, cur_parent, outer_next, host, style_with_css, alloc);
                                    JS_FreeValue(ctx, outer_next);
                                    JS_FreeValue(ctx, outer_parent);
                                    JS_FreeValue(ctx, next_sib);
                                    JS_FreeValue(ctx, fg_container);
                                    JS_FreeValue(ctx, up_parent);
                                    JS_FreeValue(ctx, cur_parent);
                                    return true;
                                }
                            }
                            JS_FreeValue(ctx, outer_next);
                            JS_FreeValue(ctx, outer_parent);
                        }
                        JS_FreeValue(ctx, next_sib);
                        JS_FreeValue(ctx, fg_container);
                    }
                }
                const pidx = delGetIndexInParent(ctx, cur_parent, up_parent);
                let removed_empty_inline = false;
                if (getPropInt(ctx, cur_parent, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_parent) &&
                    !delIsVoidLeafTag(ctx, cur_parent, alloc) && delGetChildCount(ctx, cur_parent) == 0)
                {
                    delRemoveChild(ctx, up_parent, cur_parent);
                    removed_empty_inline = true;
                }
                JS_FreeValue(ctx, cur_parent);
                cur_parent = up_parent;
                cur_idx = if (removed_empty_inline) pidx else pidx + 1;
                continue;
            }
        }
    }
    JS_FreeValue(ctx, cur_parent);
    return true;
}
