// src/js/impl/editing/editing_inline_bool.cp
// W3C Editing inline boolean commands: bold, italic, underline, strikeThrough, subscript, superscript

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_GetPropertyUint32,
    JS_IsFunction, JS_SetPropertyStr, JS_TAG_BOOL, JS_ToFloat64, jsIsException, jsIsNull,
    jsIsUndefined, jsNewString, jsNull, jsToBool, jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec } from "cap:col";
import {
    callGetAttributeExact, callGetAttributeLower, callRemoveAttribute, callSetAttribute,
    collectNodeChildren, commandTagName, elemHasIdOrClass, extractStyleAttrPropLower,
    freeJSValueList, getComputedStyleProp, getEditingHost, getElemTextDecoLower, getNodeTagLower,
    isBlockNodeForEditing, isCssFontWeightBoldStr, isInvisibleWhitespaceTextNode, isNodeEditable,
    isNodeStyledForCommand, isPureTextDecoStyleAttr, unwrapPreservingChildren,
} from "./editing_common.cp";
import {
    delAppendChild, delRemoveChild, elemAttrCount, fbInsertBefore, getStyleOverride,
    removeTrailingRedundantBrAfterNode, rfCloneShallowWithoutId,
} from "./editing_dom_utils.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

fn wrapNodeWithBoolStyleOverride(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, style_with_css: bool) {
    if (!jsIsObj(node)) return;
    const tag_name = commandTagName(cmd);
    if (tag_name.len == 0) return;
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const alloc = std.heap.c_allocator;
    if (style_with_css) {
        const parent_tag = getNodeTagLower(ctx, parent, alloc);
        const parent_is_span = std.mem.eql(u8, parent_tag, "span");
        if (parent_tag.len > 0) unsafe { alloc.free(parent_tag); }
        const host_w = getEditingHost(ctx, node);
        const parent_is_host = jsIsObj(host_w) && jsStrictEq(parent, host_w);
        JS_FreeValue(ctx, host_w);
        if (parent_is_span && !parent_is_host) {
            const ps_w = getPropCStr(ctx, node, "previousSibling");
            const ns_w = getPropCStr(ctx, node, "nextSibling");
            const only_child = !jsIsObj(ps_w) && !jsIsObj(ns_w);
            JS_FreeValue(ctx, ps_w);
            JS_FreeValue(ctx, ns_w);
            if (only_child) {
                const pstyle = getPropCStr(ctx, parent, "style");
                if (jsIsObj(pstyle)) {
                    let merged_style = false;
                    if (std.mem.eql(u8, cmd, "bold")) {
                        unsafe { * = JS_SetPropertyStr(ctx, pstyle, "fontWeight", jsNewString(ctx, "bold")); }
                        merged_style = true;
                    } else if (std.mem.eql(u8, cmd, "italic")) {
                        unsafe { * = JS_SetPropertyStr(ctx, pstyle, "fontStyle", jsNewString(ctx, "italic")); }
                        merged_style = true;
                    } else if (std.mem.eql(u8, cmd, "subscript")) {
                        unsafe { * = JS_SetPropertyStr(ctx, pstyle, "verticalAlign", jsNewString(ctx, "sub")); }
                        merged_style = true;
                    } else if (std.mem.eql(u8, cmd, "superscript")) {
                        unsafe { * = JS_SetPropertyStr(ctx, pstyle, "verticalAlign", jsNewString(ctx, "super")); }
                        merged_style = true;
                    }
                    JS_FreeValue(ctx, pstyle);
                    if (merged_style) return;
                } else {
                    JS_FreeValue(ctx, pstyle);
                }
            }
        }
    }
    const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css);
    if (!jsIsObj(wrapper)) {
        JS_FreeValue(ctx, wrapper);
        return;
    }
    defer JS_FreeValue(ctx, wrapper);
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const app_fn = getPropCStr(ctx, wrapper, "appendChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
        let ia: [2]JSValue = [wrapper, node];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        let aa: [1]JSValue = [node];
        const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        mergeAdjacentStyleWrapper(ctx, wrapper, cmd, style_with_css, alloc);
    }
}


fn splitOutOfBoolStyleForNode(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, style_with_css: bool) {
    if (!jsIsObj(node)) return;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return;

    removeTrailingRedundantBrAfterNode(ctx, node, host, alloc);

    // Find highest inline ancestor matching `cmd` below `host` and any block boundary
    let top_match = jsNull();
    {
        let cur = getPropCStr(ctx, node, "parentNode");
        let g: usize = 0;
        while (jsIsObj(cur) && !jsStrictEq(cur, host) && !isBlockNodeForEditing(ctx, cur) && g < 32) : (g += 1) {
            if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
                const tag = getNodeTagLower(ctx, cur, alloc);
                const matches = isStyleTagForCmd(tag, cmd) || isStyleSpanForCmd(ctx, cur, tag, cmd);
                if (tag.len > 0) unsafe { alloc.free(tag); }
                if (matches) {
                    JS_FreeValue(ctx, top_match);
                    top_match = JS_DupValue(ctx, cur);
                }
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    defer JS_FreeValue(ctx, top_match);
    if (!jsIsObj(top_match)) {
        unwrapStyleAncestorForNode(ctx, doc, node, cmd, null, style_with_css);
        return;
    }

    // Walk up from `node` to `top_match`, splitting inline ancestors after `cur_sub`
    let cur_sub = JS_DupValue(ctx, node);
    defer JS_FreeValue(ctx, cur_sub);
    let step: usize = 0;
    while (jsIsObj(cur_sub) && step < 32) : (step += 1) {
        const anc = getPropCStr(ctx, cur_sub, "parentNode");
        if (!jsIsObj(anc) || jsStrictEq(anc, host)) {
            JS_FreeValue(ctx, anc);
            break;
        }
        const anc_p = getPropCStr(ctx, anc, "parentNode");
        if (!jsIsObj(anc_p)) {
            JS_FreeValue(ctx, anc_p);
            JS_FreeValue(ctx, anc);
            break;
        }
        const is_top = jsStrictEq(anc, top_match);
        const prev_s = getPropCStr(ctx, cur_sub, "previousSibling");
        const has_prev = jsIsObj(prev_s);
        JS_FreeValue(ctx, prev_s);

        // Collect following siblings of cur_sub inside anc
        let after_sibs = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &after_sibs);
        {
            let nx = getPropCStr(ctx, cur_sub, "nextSibling");
            while (jsIsObj(nx)) {
                after_sibs.push(JS_DupValue(ctx, nx)) catch {};
                const nx2 = getPropCStr(ctx, nx, "nextSibling");
                JS_FreeValue(ctx, nx);
                nx = nx2;
            }
            JS_FreeValue(ctx, nx);
        }

        const anc_next = getPropCStr(ctx, anc, "nextSibling");
        if (is_top) {
            // Move cur_sub right after top_match
            fbInsertBefore(ctx, anc_p, cur_sub, anc_next);
            // If top_match had following siblings, move them into a right clone of top_match after cur_sub
            if (after_sibs.items.len > 0) {
                const right_cl = rfCloneShallowWithoutId(ctx, anc);
                if (jsIsObj(right_cl)) {
                    let ri: usize = 0;
                    while (ri < after_sibs.items.len) : (ri += 1) {
                        delAppendChild(ctx, right_cl, after_sibs.items[ri]);
                    }
                    fbInsertBefore(ctx, anc_p, right_cl, anc_next);
                    JS_FreeValue(ctx, right_cl);
                }
            }
            if (!has_prev) {
                const rem_fc = getPropCStr(ctx, anc, "firstChild");
                const anc_empty = !jsIsObj(rem_fc);
                JS_FreeValue(ctx, rem_fc);
                if (anc_empty) delRemoveChild(ctx, anc_p, anc);
            }
            JS_FreeValue(ctx, anc_next);
            JS_FreeValue(ctx, anc_p);
            JS_FreeValue(ctx, anc);
            break;
        } else {
            // anc is an inner inline wrapper (e.g. <i> inside <b>):
            // split anc so cur_sub (and a single trailing <br> if it's the only following sibling)
            // lives in its own clone of anc right after anc.
            let take_trailing_br = false;
            if (after_sibs.items.len == 1 && getPropInt(ctx, after_sibs.items[0], "nodeType", 0) == 1) {
                const bt = getNodeTagLower(ctx, after_sibs.items[0], alloc);
                take_trailing_br = std.mem.eql(u8, bt, "br");
                if (bt.len > 0) unsafe { alloc.free(bt); }
            }
            if (has_prev) {
                const mid_cl = rfCloneShallowWithoutId(ctx, anc);
                if (jsIsObj(mid_cl)) {
                    delAppendChild(ctx, mid_cl, cur_sub);
                    if (take_trailing_br) {
                        delAppendChild(ctx, mid_cl, after_sibs.items[0]);
                    }
                    fbInsertBefore(ctx, anc_p, mid_cl, anc_next);
                    if (!take_trailing_br && after_sibs.items.len > 0) {
                        const right_cl = rfCloneShallowWithoutId(ctx, anc);
                        if (jsIsObj(right_cl)) {
                            let ri: usize = 0;
                            while (ri < after_sibs.items.len) : (ri += 1) {
                                delAppendChild(ctx, right_cl, after_sibs.items[ri]);
                            }
                            fbInsertBefore(ctx, anc_p, right_cl, anc_next);
                            JS_FreeValue(ctx, right_cl);
                        }
                    }
                    JS_FreeValue(ctx, cur_sub);
                    cur_sub = mid_cl;
                }
            } else {
                // No preceding siblings inside anc: just step cur_sub up to anc
                if (!take_trailing_br && after_sibs.items.len > 0) {
                    const right_cl = rfCloneShallowWithoutId(ctx, anc);
                    if (jsIsObj(right_cl)) {
                        let ri: usize = 0;
                        while (ri < after_sibs.items.len) : (ri += 1) {
                            delAppendChild(ctx, right_cl, after_sibs.items[ri]);
                        }
                        fbInsertBefore(ctx, anc_p, right_cl, anc_next);
                        JS_FreeValue(ctx, right_cl);
                    }
                }
                JS_FreeValue(ctx, cur_sub);
                cur_sub = JS_DupValue(ctx, anc);
            }
            JS_FreeValue(ctx, anc_next);
            JS_FreeValue(ctx, anc_p);
            JS_FreeValue(ctx, anc);
        }
    }
}


pub fn hasInlineBoldTagInBlock(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let g: usize = 0;
    while (jsIsObj(cur) && g < 32) : (g += 1) {
        if ((jsIsObj(host) && jsStrictEq(cur, host)) || isBlockNodeForEditing(ctx, cur)) {
            break;
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_b = std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") || isStyleSpanForCmd(ctx, cur, tag, "bold");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (is_b) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn applyBoolStyleOverridesToNode(ctx: *JSContext, doc: JSValue, node: JSValue, st: JSValue, style_with_css: bool) {
    if (!jsIsObj(node) || !jsIsObj(st)) return;
    const alloc = std.heap.c_allocator;
    // Pass 1: apply false (toggle-off) overrides first so newly typed text splits out of matching inline ancestors
    const bool_cmds: [6][]const u8 = [ "bold", "italic", "underline", "strikethrough", "subscript", "superscript" ];
    let bi_off: usize = 0;
    while (bi_off < bool_cmds.len) : (bi_off += 1) {
        const bcmd = bool_cmds[bi_off];
        if (ov := getStyleOverride(ctx, st, bcmd)) {
            if (!ov && isNodeStyledForCommand(ctx, node, bcmd)) {
                splitOutOfBoolStyleForNode(ctx, doc, node, bcmd, style_with_css);
            }
        }
    }
    // Pass 2: apply true (toggle-on) overrides in the exact order they were set
    const host_ov = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host_ov);
    const bold_explicit_v = getPropCStr(ctx, st, "override_bold_explicit");
    const bold_explicit = bold_explicit_v.tag == JS_TAG_BOOL && jsToBool(ctx, bold_explicit_v);
    JS_FreeValue(ctx, bold_explicit_v);

    let applied: [6]bool = [ false, false, false, false, false, false ];
    const order_v = getPropCStr(ctx, st, "override_bool_order");
    if (!jsIsNull(order_v) && !jsIsUndefined(order_v) && !jsIsException(order_v)) {
        if (order_s := valueToSlice(ctx, order_v, alloc)) {
            let it = std.mem.splitScalar(u8, order_s, ',');
            while (tok := it.next()) {
                let ci: usize = 0;
                while (ci < bool_cmds.len) : (ci += 1) {
                    if (!applied[ci] && std.mem.eql(u8, tok, bool_cmds[ci])) {
                        applied[ci] = true;
                        const bcmd = bool_cmds[ci];
                        if (ov := getStyleOverride(ctx, st, bcmd)) {
                            const need_wrap = if (std.mem.eql(u8, bcmd, "bold") && bold_explicit)
                                !hasInlineBoldTagInBlock(ctx, node, host_ov, alloc)
                            else
                                !isNodeStyledForCommand(ctx, node, bcmd);
                            if (ov && need_wrap) {
                                wrapNodeWithBoolStyleOverride(ctx, doc, node, bcmd, style_with_css);
                            }
                        }
                        break;
                    }
                }
            }
            unsafe { alloc.free(order_s); }
        }
    }
    JS_FreeValue(ctx, order_v);

    let bi_on: usize = 0;
    while (bi_on < bool_cmds.len) : (bi_on += 1) {
        if (applied[bi_on]) continue;
        const bcmd = bool_cmds[bi_on];
        if (ov := getStyleOverride(ctx, st, bcmd)) {
            const need_wrap = if (std.mem.eql(u8, bcmd, "bold") && bold_explicit)
                !hasInlineBoldTagInBlock(ctx, node, host_ov, alloc)
            else
                !isNodeStyledForCommand(ctx, node, bcmd);
            if (ov && need_wrap) {
                wrapNodeWithBoolStyleOverride(ctx, doc, node, bcmd, style_with_css);
            }
        }
    }
}


fn isStyleTagForCmd(tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "bold")) return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong");
    if (std.mem.eql(u8, cmd, "italic")) return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em");
    if (std.mem.eql(u8, cmd, "underline")) return std.mem.eql(u8, tag, "u");
    if (std.mem.eql(u8, cmd, "strikethrough")) return std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "strike");
    if (std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript")) {
        return std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup");
    }
    return false;
}


fn isStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer unsafe { alloc.free(s); }
                const ts = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, ts, "bold") || std.mem.eql(u8, ts, "bolder")) return true;
                let fval: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval >= 600.0) return true;
                const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
                if (pval >= 600.0) return true;
            }
        }
        if (s := extractStyleAttrPropLower(ctx, elem, "font-weight", alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "bolder")) return true;
            const pval = std.fmt.parseFloat(f64, s) catch 0.0;
            if (pval >= 600.0) return true;
        }
    } else if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer unsafe { alloc.free(s); }
                if (std.mem.eql(u8, s, "italic") || std.mem.eql(u8, s, "oblique")) return true;
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline")) {
        if (s := getElemTextDecoLower(ctx, elem, alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.indexOf(u8, s, "underline") != null) return true;
        }
    } else if (std.mem.eql(u8, cmd, "strikethrough")) {
        if (s := getElemTextDecoLower(ctx, elem, alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.indexOf(u8, s, "line-through") != null) return true;
        }
    } else if (std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript")) {
        const va = getPropCStr(ctx, style_obj, "verticalAlign");
        defer JS_FreeValue(ctx, va);
        if (jsToBool(ctx, va)) {
            if (s := valueToLowerSlice(ctx, va, alloc)) {
                defer unsafe { alloc.free(s); }
                if (std.mem.trim(u8, s, " \t\r\n").len > 0) return true;
            }
        }
    }
    return false;
}


pub fn hasAnyVerticalAlignAncestor(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        const hit = std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
            isStyleSpanForCmd(ctx, cur, tag, "subscript");
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (hit) {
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


fn isNonUnwrappableStyledElem(tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "italic")) {
        return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "var");
    }
    if (std.mem.eql(u8, cmd, "bold")) {
        return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
            std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
            std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
            std.mem.eql(u8, tag, "th");
    }
    return false;
}


pub fn isSimpleInlineWrapperTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "span");
}


pub fn subtreeHasUnselectedEditableText(ctx: *JSContext, root: JSValue, selected: *const ManagedVec<JSValue>): bool {
    if (!jsIsObj(root)) return false;
    const nt = getPropInt(ctx, root, "nodeType", 0);
    if (nt == 3) {
        if (!isNodeEditable(ctx, root)) return false;
        if (isInvisibleWhitespaceTextNode(ctx, root)) return false;
        let i: usize = 0;
        while (i < selected.items.len) : (i += 1) {
            if (jsStrictEq(root, selected.items[i])) return false;
        }
        return true;
    }
    if (nt == 1) {
        let child = getPropCStr(ctx, root, "firstChild");
        while (jsIsObj(child)) {
            if (subtreeHasUnselectedEditableText(ctx, child, selected)) {
                JS_FreeValue(ctx, child);
                return true;
            }
            const next = getPropCStr(ctx, child, "nextSibling");
            JS_FreeValue(ctx, child);
            child = next;
        }
        JS_FreeValue(ctx, child);
    }
    return false;
}


pub fn createStyleWrapperForCmd(ctx: *JSContext, doc: JSValue, cmd: []const u8, fallback_tag: []const u8, style_with_css: bool): JSValue {
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return jsUndefined();
    const use_css_span = style_with_css && (std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough"));
    const tag_to_use: []const u8 = if (use_css_span) "span" else fallback_tag;
    const tj = jsNewString(ctx, tag_to_use);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsUndefined();
    }
    if (use_css_span) {
        if (std.mem.eql(u8, cmd, "bold")) {
            callSetAttribute(ctx, el, "style", "font-weight: bold");
        } else if (std.mem.eql(u8, cmd, "italic")) {
            callSetAttribute(ctx, el, "style", "font-style: italic");
        } else if (std.mem.eql(u8, cmd, "underline")) {
            callSetAttribute(ctx, el, "style", "text-decoration: underline");
        } else if (std.mem.eql(u8, cmd, "strikethrough")) {
            callSetAttribute(ctx, el, "style", "text-decoration: line-through");
        }
    }
    return el;
}


pub fn isPureConvertibleStyleElem(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    if (style_with_css) {
        if (elemAttrCount(ctx, elem) != 0) return false;
        if (std.mem.eql(u8, cmd, "bold")) return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong");
        if (std.mem.eql(u8, cmd, "italic")) return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em");
        if (std.mem.eql(u8, cmd, "underline")) return std.mem.eql(u8, tag, "u");
        if (std.mem.eql(u8, cmd, "strikethrough")) return std.mem.eql(u8, tag, "strike");
        return false;
    }
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (elemAttrCount(ctx, elem) != 1) return false;
    const raw_style_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_style_opt == null) return false;
    const raw_style = raw_style_opt.?;
    defer unsafe { alloc.free(raw_style); }
    if (std.mem.indexOf(u8, raw_style, ";") != null) {
        const trimmed_end = std.mem.trimEnd(u8, raw_style, " \t\r\n;");
        if (std.mem.indexOf(u8, trimmed_end, ";") != null) return false;
    }
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer unsafe { alloc.free(s); }
                return std.mem.eql(u8, s, "italic");
            }
        }
    } else if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer unsafe { alloc.free(s); }
                return std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "700");
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer unsafe { alloc.free(s); }
                return std.mem.eql(u8, std.mem.trim(u8, s, " \t\r\n"), "underline");
            }
        }
    } else if (std.mem.eql(u8, cmd, "strikethrough")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer unsafe { alloc.free(s); }
                return std.mem.eql(u8, std.mem.trim(u8, s, " \t\r\n"), "line-through");
            }
        }
    }
    return false;
}


fn isNegatingStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer unsafe { alloc.free(s); }
                const ts = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, ts, "normal") || std.mem.eql(u8, ts, "lighter")) return true;
                let fval: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval > 0.0 && fval < 600.0) return true;
                const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
                if (pval > 0.0 && pval < 600.0) return true;
            }
        }
        if (s := extractStyleAttrPropLower(ctx, elem, "font-weight", alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "lighter")) return true;
            const pval = std.fmt.parseFloat(f64, s) catch 0.0;
            if (pval > 0.0 && pval < 600.0) return true;
        }
    } else if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer unsafe { alloc.free(s); }
                if (std.mem.eql(u8, s, "normal")) return true;
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer unsafe { alloc.free(s); }
                if (std.mem.eql(u8, s, "none")) return true;
            }
        }
    }
    return false;
}


pub fn isPureNegatingStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (elemAttrCount(ctx, elem) != 1) return false;
    if (!isNegatingStyleSpanForCmd(ctx, elem, tag, cmd)) return false;
    const raw_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_opt == null) return false;
    const raw = raw_opt.?;
    defer unsafe { alloc.free(raw); }
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    return std.mem.indexOf(u8, trimmed_end, ";") == null;
}


pub fn subtreeContainsAnySelected(ctx: *JSContext, root: JSValue, selected_opt: (*const ManagedVec<JSValue>)?): bool {
    if (!jsIsObj(root)) return false;
    if (sel_list := selected_opt) {
        let i: usize = 0;
        while (i < sel_list.items.len) : (i += 1) {
            if (jsStrictEq(root, sel_list.items[i])) return true;
        }
        if (getPropInt(ctx, root, "nodeType", 0) == 1) {
            let ch = getPropCStr(ctx, root, "firstChild");
            while (jsIsObj(ch)) {
                if (subtreeContainsAnySelected(ctx, ch, selected_opt)) {
                    JS_FreeValue(ctx, ch);
                    return true;
                }
                const nch = getPropCStr(ctx, ch, "nextSibling");
                JS_FreeValue(ctx, ch);
                ch = nch;
            }
            JS_FreeValue(ctx, ch);
        }
    }
    return false;
}


fn flattenSameSubSupChildren(ctx: *JSContext, parent_elem: JSValue, tag: []const u8, alloc: std.mem.Allocator) {
    if (!std.mem.eql(u8, tag, "sub") && !std.mem.eql(u8, tag, "sup")) return;
    const opp_tag: []const u8 = if (std.mem.eql(u8, tag, "sub")) "sup" else "sub";
    let kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent_elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        if (elemAttrCount(ctx, ch) != 0) continue;
        const ctag = getNodeTagLower(ctx, ch, alloc);
        const same = std.mem.eql(u8, ctag, tag);
        if (ctag.len > 0) unsafe { alloc.free(ctag); }
        if (same) {
            unwrapPreservingChildren(ctx, ch);
        }
    }
    if (elemAttrCount(ctx, parent_elem) == 0) {
        let rem_kids = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &rem_kids);
        collectNodeChildren(ctx, parent_elem, &rem_kids);
        if (rem_kids.items.len > 0) {
            let all_opp = true;
            let ri: usize = 0;
            while (ri < rem_kids.items.len) : (ri += 1) {
                const rch = rem_kids.items[ri];
                if (getPropInt(ctx, rch, "nodeType", 0) != 1) {
                    all_opp = false;
                    break;
                }
                const rtag = getNodeTagLower(ctx, rch, alloc);
                const is_opp = std.mem.eql(u8, rtag, opp_tag);
                if (rtag.len > 0) unsafe { alloc.free(rtag); }
                if (!is_opp) {
                    all_opp = false;
                    break;
                }
            }
            if (all_opp) {
                unwrapPreservingChildren(ctx, parent_elem);
            }
        }
    }
}


fn wrapNonBlockOrPushInsideBlock(
    ctx: *JSContext,
    doc: JSValue,
    parent: JSValue,
    ch: JSValue,
    cmd: []const u8,
    canonical_tag: []const u8,
    selected_opt: (*const ManagedVec<JSValue>)?,
    style_with_css: bool,
    use_td_line: bool,
) {
    const cnt = getPropInt(ctx, ch, "nodeType", 0);
    if (cnt == 3 && isInvisibleWhitespaceTextNode(ctx, ch)) return;
    if (cnt != 1 && cnt != 3) return;
    if (cnt == 1 && isBlockNodeForEditing(ctx, ch)) {
        let sub_kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
        collectNodeChildren(ctx, ch, &sub_kids);
        let si: usize = 0;
        while (si < sub_kids.items.len) : (si += 1) {
            const sk = sub_kids.items[si];
            if (subtreeContainsAnySelected(ctx, sk, selected_opt)) continue;
            wrapNonBlockOrPushInsideBlock(ctx, doc, ch, sk, cmd, canonical_tag, selected_opt, style_with_css, use_td_line);
        }
        freeJSValueList(ctx, &sub_kids);
        return;
    }
    if (isNodeStyledForCommand(ctx, ch, cmd)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const w = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
    if (jsIsObj(w)) {
        if (use_td_line) {
            callSetAttribute(ctx, w, "style", "text-decoration-line: line-through");
        }
        const app_fn = getPropCStr(ctx, w, "appendChild");
        if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
            let ia: [2]JSValue = [w, ch];
            const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            let aa: [1]JSValue = [ch];
            const ar = unsafe { JS_Call(ctx, app_fn, w, 1, @ptrCast(&aa[0])) };
            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, w);
    }
    JS_FreeValue(ctx, ins_fn);
}


fn pushStyleWrapperInsideBlockChildren(
    ctx: *JSContext,
    doc: JSValue,
    wrapper_elem: JSValue,
    cmd: []const u8,
    canonical_tag: []const u8,
    selected_opt: (*const ManagedVec<JSValue>)?,
    style_with_css: bool,
) {
    if (!jsIsObj(wrapper_elem)) return;
    const parent = getPropCStr(ctx, wrapper_elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, wrapper_elem, &kids);
    let has_block = false;
    let bi: usize = 0;
    while (bi < kids.items.len) : (bi += 1) {
        if (isBlockNodeForEditing(ctx, kids.items[bi])) {
            has_block = true;
            break;
        }
    }
    if (!has_block) return;
    const ins_p = getPropCStr(ctx, parent, "insertBefore");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, ins_p);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, ins_p) || !JS_IsFunction(ctx, rem_p)) return;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (isBlockNodeForEditing(ctx, ch)) {
            let ia: [2]JSValue = [ch, wrapper_elem];
            const ir = unsafe { JS_Call(ctx, ins_p, parent, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            let sub_kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
            collectNodeChildren(ctx, ch, &sub_kids);
            let si: usize = 0;
            while (si < sub_kids.items.len) : (si += 1) {
                const sk = sub_kids.items[si];
                if (subtreeContainsAnySelected(ctx, sk, selected_opt)) continue;
                wrapNonBlockOrPushInsideBlock(ctx, doc, ch, sk, cmd, canonical_tag, selected_opt, style_with_css, false);
            }
            freeJSValueList(ctx, &sub_kids);
        }
    }
    const rem_fc = getPropCStr(ctx, wrapper_elem, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [wrapper_elem];
        const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}


fn pushDownStyleAlongPath(
    ctx: *JSContext,
    doc: JSValue,
    top_elem: JSValue,
    target_node: JSValue,
    cmd: []const u8,
    selected_opt: (*const ManagedVec<JSValue>)?,
    style_with_css: bool,
    use_td_line: bool,
) {
    const canonical_tag = commandTagName(cmd);
    if (canonical_tag.len == 0) return;
    let p = JS_DupValue(ctx, target_node);
    while (jsIsObj(p)) {
        const anc = getPropCStr(ctx, p, "parentNode");
        if (!jsIsObj(anc)) {
            JS_FreeValue(ctx, anc);
            break;
        }
        let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
        collectNodeChildren(ctx, anc, &kids);
        let ki: usize = 0;
        while (ki < kids.items.len) : (ki += 1) {
            const ch = kids.items[ki];
            if (jsStrictEq(ch, p)) continue;
            if (subtreeContainsAnySelected(ctx, ch, selected_opt)) continue;
            wrapNonBlockOrPushInsideBlock(ctx, doc, anc, ch, cmd, canonical_tag, selected_opt, style_with_css, use_td_line);
        }
        freeJSValueList(ctx, &kids);
        const done = jsStrictEq(anc, top_elem);
        JS_FreeValue(ctx, p);
        p = anc;
        if (done) break;
    }
    JS_FreeValue(ctx, p);
}


fn nonSpanHasTextDecoForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "underline") && !std.mem.eql(u8, cmd, "strikethrough")) return false;
    const needle: []const u8 = if (std.mem.eql(u8, cmd, "underline")) "underline" else "line-through";
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    const td = getPropCStr(ctx, style_obj, "textDecoration");
    defer JS_FreeValue(ctx, td);
    if (jsToBool(ctx, td)) {
        if (s := valueToLowerSlice(ctx, td, alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.indexOf(u8, s, needle) != null) return true;
        }
    }
    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
    defer JS_FreeValue(ctx, tdl);
    if (jsToBool(ctx, tdl)) {
        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
            defer unsafe { alloc.free(s); }
            if (std.mem.indexOf(u8, s, needle) != null) return true;
        }
    }
    return false;
}


fn spanHasOtherTextDecoForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "underline") && !std.mem.eql(u8, cmd, "strikethrough")) return false;
    if (s := getElemTextDecoLower(ctx, elem, alloc)) {
        defer unsafe { alloc.free(s); }
        if (std.mem.eql(u8, cmd, "underline")) {
            if (std.mem.indexOf(u8, s, "underline") != null &&
                (std.mem.indexOf(u8, s, "overline") != null || std.mem.indexOf(u8, s, "line-through") != null))
            {
                return true;
            }
        } else {
            if (std.mem.indexOf(u8, s, "line-through") != null &&
                (std.mem.indexOf(u8, s, "overline") != null || std.mem.indexOf(u8, s, "underline") != null))
            {
                return true;
            }
        }
    }
    return false;
}


fn clearTextDecoPropOnElem(ctx: *JSContext, elem: JSValue, cmd: []const u8, alloc: std.mem.Allocator) {
    let has_overline = false;
    let has_underline = false;
    let has_line_through = false;
    if (s := getElemTextDecoLower(ctx, elem, alloc)) {
        has_overline = std.mem.indexOf(u8, s, "overline") != null;
        has_underline = !std.mem.eql(u8, cmd, "underline") && std.mem.indexOf(u8, s, "underline") != null;
        has_line_through = !std.mem.eql(u8, cmd, "strikethrough") && std.mem.indexOf(u8, s, "line-through") != null;
        unsafe { alloc.free(s); }
    }
    let kept: []const u8 = "";
    if (std.mem.eql(u8, cmd, "underline")) {
        if (has_overline && has_line_through) {
            kept = "overline line-through";
        } else if (has_overline) {
            kept = "overline";
        } else if (has_line_through) {
            kept = "line-through";
        }
    } else {
        if (has_underline && has_overline) {
            kept = "underline overline";
        } else if (has_underline) {
            kept = "underline";
        } else if (has_overline) {
            kept = "overline";
        }
    }
    if (kept.len > 0 && isPureTextDecoStyleAttr(ctx, elem, alloc)) {
        const attr_s = unsafe { std.fmt.allocPrint(alloc, "text-decoration: {s}", .{ kept }) } catch "";
        if (attr_s.len > 0) {
            callSetAttribute(ctx, elem, "style", attr_s);
            unsafe { alloc.free(attr_s); }
            return;
        }
    }
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return;
    if (kept.len > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecoration", jsNewString(ctx, kept)); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecoration", jsNewString(ctx, "")); }
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecorationLine", jsNewString(ctx, "")); }
    }
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        unsafe { alloc.free(sv); }
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}


fn nonSpanHasFontWeightBoldForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "bold")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    const fw = getPropCStr(ctx, style_obj, "fontWeight");
    defer JS_FreeValue(ctx, fw);
    if (jsToBool(ctx, fw)) {
        if (s := valueToLowerSlice(ctx, fw, alloc)) {
            defer unsafe { alloc.free(s); }
            const ts = std.mem.trim(u8, s, " \t\r\n");
            if (std.mem.eql(u8, ts, "bold") || std.mem.eql(u8, ts, "bolder")) return true;
            let fval: f64 = 0.0;
            if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval >= 600.0) return true;
            const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
            if (pval >= 600.0) return true;
        }
    }
    return false;
}


fn clearFontWeightPropOnElem(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator) {
    const style_obj = getPropCStr(ctx, elem, "style");
    if (jsIsObj(style_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "fontWeight", jsNewString(ctx, "")); }
    }
    JS_FreeValue(ctx, style_obj);
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        unsafe { alloc.free(sv); }
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}


pub fn unwrapStyleAncestorForNode(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, selected_opt: (*const ManagedVec<JSValue>)?, style_with_css: bool) {
    if (!jsIsObj(node)) return;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let unwrapped_any = false;
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const next = getPropCStr(ctx, cur, "parentNode");
        const tag = getNodeTagLower(ctx, cur, alloc);
        const span_other_td = spanHasOtherTextDecoForCmd(ctx, cur, tag, cmd, alloc);
        let matches_tag = !span_other_td && (isStyleTagForCmd(tag, cmd) || isStyleSpanForCmd(ctx, cur, tag, cmd));
        const is_negating = !span_other_td && !matches_tag && isNegatingStyleSpanForCmd(ctx, cur, tag, cmd);
        const is_non_unwrap = !span_other_td && !matches_tag && !is_negating && isNonUnwrappableStyledElem(tag, cmd);
        let is_non_span_td = span_other_td || (!matches_tag && !is_negating && !is_non_unwrap && nonSpanHasTextDecoForCmd(ctx, cur, tag, cmd));
        const is_non_span_fw = !matches_tag && !is_negating && !is_non_unwrap && !is_non_span_td && nonSpanHasFontWeightBoldForCmd(ctx, cur, tag, cmd);
        let force_convert_td = false;
        let is_pure_neg_span = false;
        if (is_negating) {
            is_pure_neg_span = isPureNegatingStyleSpanForCmd(ctx, cur, tag, cmd, alloc);
        }
        if (is_non_span_td && !span_other_td) {
            const is_s_override = std.mem.eql(u8, cmd, "underline") &&
                (std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del"));
            const is_u_override = std.mem.eql(u8, cmd, "strikethrough") &&
                (std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "ins"));
            if (is_s_override || is_u_override) {
                if (tds_ov := getElemTextDecoLower(ctx, cur, alloc)) {
                    const has_ov_d = std.mem.indexOf(u8, tds_ov, "overline") != null;
                    const has_lt_d = std.mem.indexOf(u8, tds_ov, "line-through") != null;
                    const has_ul_d = std.mem.indexOf(u8, tds_ov, "underline") != null;
                    unsafe { alloc.free(tds_ov); }
                    const no_remaining_deco = if (is_s_override)
                        (!has_lt_d && !has_ov_d)
                    else
                        (!has_ul_d && !has_ov_d);
                    if (no_remaining_deco) {
                        is_non_span_td = false;
                        matches_tag = true;
                        if (elemAttrCount(ctx, cur) == 1 && isPureTextDecoStyleAttr(ctx, cur, alloc)) {
                            force_convert_td = true;
                        }
                    }
                }
            }
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (is_negating) {
            if (unwrapped_any && is_pure_neg_span && (!jsIsObj(next) || !isNodeStyledForCommand(ctx, next, cmd))) {
                const nfc = getPropCStr(ctx, cur, "firstChild");
                const nlc = getPropCStr(ctx, cur, "lastChild");
                const n_single = jsIsObj(nfc) && jsIsObj(nlc) && jsStrictEq(nfc, nlc);
                JS_FreeValue(ctx, nfc);
                JS_FreeValue(ctx, nlc);
                if (n_single) {
                    unwrapPreservingChildren(ctx, cur);
                    JS_FreeValue(ctx, cur);
                    cur = next;
                    continue;
                }
            }
            JS_FreeValue(ctx, cur);
            JS_FreeValue(ctx, next);
            return;
        }
        if (is_non_span_td) {
            clearTextDecoPropOnElem(ctx, cur, cmd, alloc);
            pushDownStyleAlongPath(ctx, doc, cur, node, cmd, selected_opt, style_with_css, false);
            JS_FreeValue(ctx, cur);
            cur = next;
            continue;
        }
        if (is_non_span_fw) {
            clearFontWeightPropOnElem(ctx, cur, alloc);
            pushDownStyleAlongPath(ctx, doc, cur, node, cmd, selected_opt, style_with_css, false);
            JS_FreeValue(ctx, cur);
            cur = next;
            continue;
        }
        if (is_non_unwrap) {
            // Wrap node in <span style="font-style:normal"> or <span style="font-weight:normal">
            const n_parent = getPropCStr(ctx, node, "parentNode");
            const ce_fn = getPropCStr(ctx, doc, "createElement");
            if (jsIsObj(n_parent) && JS_IsFunction(ctx, ce_fn)) {
                const sp_tag = jsNewString(ctx, "span");
                let ca: [1]JSValue = [sp_tag];
                const sp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, sp_tag);
                if (!jsIsException(sp)) {
                    if (std.mem.eql(u8, cmd, "italic")) {
                        callSetAttribute(ctx, sp, "style", "font-style: normal");
                    } else if (std.mem.eql(u8, cmd, "bold")) {
                        callSetAttribute(ctx, sp, "style", "font-weight: normal");
                    }
                    const ins_fn = getPropCStr(ctx, n_parent, "insertBefore");
                    const app_fn = getPropCStr(ctx, sp, "appendChild");
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [sp, node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, n_parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let aa: [1]JSValue = [node];
                        const ar = unsafe { JS_Call(ctx, app_fn, sp, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    }
                    JS_FreeValue(ctx, ins_fn);
                    JS_FreeValue(ctx, app_fn);
                    JS_FreeValue(ctx, sp);
                } else {
                    * = JS_GetException(ctx);
                }
            }
            JS_FreeValue(ctx, n_parent);
            JS_FreeValue(ctx, ce_fn);
            JS_FreeValue(ctx, cur);
            JS_FreeValue(ctx, next);
            return;
        }
        if (matches_tag) {
            const fc = getPropCStr(ctx, cur, "firstChild");
            const lc = getPropCStr(ctx, cur, "lastChild");
            const single_child = jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc);
            JS_FreeValue(ctx, fc);
            JS_FreeValue(ctx, lc);
            let can_full_unwrap = single_child;
            if (!can_full_unwrap) {
                if (sel_list := selected_opt) {
                    if (!subtreeHasUnselectedEditableText(ctx, cur, sel_list)) {
                        can_full_unwrap = true;
                    }
                }
            }
            if (can_full_unwrap) {
                unwrapPreservingChildren(ctx, cur);
                unwrapped_any = true;
            } else {
                // Find direct child `branch` of `cur` containing `node`
                let branch = JS_DupValue(ctx, node);
                let is_direct = false;
                while (jsIsObj(branch)) {
                    const bp = getPropCStr(ctx, branch, "parentNode");
                    if (!jsIsObj(bp)) {
                        JS_FreeValue(ctx, bp);
                        break;
                    }
                    if (jsStrictEq(bp, cur)) {
                        is_direct = jsStrictEq(branch, node);
                        JS_FreeValue(ctx, bp);
                        break;
                    }
                    JS_FreeValue(ctx, branch);
                    branch = bp;
                }
                defer JS_FreeValue(ctx, branch);
                const bp_check = getPropCStr(ctx, branch, "parentNode");
                const found_branch = jsIsObj(bp_check) && jsStrictEq(bp_check, cur);
                JS_FreeValue(ctx, bp_check);
                if (found_branch && jsIsObj(next)) {
                    const ce_fn = getPropCStr(ctx, doc, "createElement");
                    const ins_p = getPropCStr(ctx, next, "insertBefore");
                    const rem_p = getPropCStr(ctx, next, "removeChild");
                    const cur_tag = getNodeTagLower(ctx, cur, alloc);
                    const cur_style = callGetAttributeExact(ctx, cur, "style", alloc);
                    const convert_mode = force_convert_td || isPureConvertibleStyleElem(ctx, cur, cur_tag, cmd, style_with_css);
                    const canonical_tag = commandTagName(cmd);
                    const has_preserved_attrs = !force_convert_td && isStyleTagForCmd(cur_tag, cmd) &&
                        !std.mem.eql(u8, cur_tag, "sub") &&
                        !std.mem.eql(u8, cur_tag, "sup") &&
                        elemAttrCount(ctx, cur) > 0 &&
                        canonical_tag.len > 0;
                    if (has_preserved_attrs && JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_p) && JS_IsFunction(ctx, rem_p)) {
                        const sp_tag = jsNewString(ctx, "span");
                        let sca: [1]JSValue = [sp_tag];
                        const sp_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sca[0])) };
                        JS_FreeValue(ctx, sp_tag);
                        if (!jsIsException(sp_el)) {
                            const attrs = getPropCStr(ctx, cur, "attributes");
                            if (jsIsObj(attrs)) {
                                const alen = getPropInt(ctx, attrs, "length", 0);
                                let ai: i32 = 0;
                                while (ai < alen) : (ai += 1) {
                                    const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai))) };
                                    if (jsIsObj(attr)) {
                                        const nm = getPropCStr(ctx, attr, "name");
                                        const vl = getPropCStr(ctx, attr, "value");
                                        if (ns := valueToSlice(ctx, nm, alloc)) {
                                            if (vs := valueToSlice(ctx, vl, alloc)) {
                                                callSetAttribute(ctx, sp_el, ns, vs);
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
                            JS_FreeValue(ctx, attrs);
                            let ia_sp: [2]JSValue = [sp_el, cur];
                            const ir_sp = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia_sp[0])) };
                            if (jsIsException(ir_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_sp);
                            let all_kids = ManagedVec<JSValue>.init(alloc);
                            collectNodeChildren(ctx, cur, &all_kids);
                            const app_sp = getPropCStr(ctx, sp_el, "appendChild");
                            if (JS_IsFunction(ctx, app_sp)) {
                                let ki: usize = 0;
                                while (ki < all_kids.items.len) : (ki += 1) {
                                    let aa: [1]JSValue = [all_kids.items[ki]];
                                    const ar = unsafe { JS_Call(ctx, app_sp, sp_el, 1, @ptrCast(&aa[0])) };
                                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                }
                            }
                            JS_FreeValue(ctx, app_sp);
                            let ra_cur: [1]JSValue = [cur];
                            const rr_cur = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra_cur[0])) };
                            if (jsIsException(rr_cur)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_cur);
                            let ki2: usize = 0;
                            while (ki2 < all_kids.items.len) : (ki2 += 1) {
                                const ch = all_kids.items[ki2];
                                if (jsStrictEq(ch, branch)) continue;
                                if (subtreeContainsAnySelected(ctx, ch, selected_opt)) continue;
                                wrapNonBlockOrPushInsideBlock(ctx, doc, sp_el, ch, cmd, canonical_tag, selected_opt, style_with_css, false);
                            }
                            freeJSValueList(ctx, &all_kids);
                            JS_FreeValue(ctx, sp_el);
                            if (!is_direct) {
                                pushDownStyleAlongPath(ctx, doc, branch, node, cmd, selected_opt, style_with_css, false);
                            }
                        } else {
                            * = JS_GetException(ctx);
                        }
                    } else if (JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_p) && cur_tag.len > 0) {
                        // Collect preceding siblings of branch inside cur
                        let before_kids = ManagedVec<JSValue>.init(alloc);
                        defer freeJSValueList(ctx, &before_kids);
                        let k = getPropCStr(ctx, cur, "firstChild");
                        while (jsIsObj(k) && !jsStrictEq(k, branch)) {
                            before_kids.push(JS_DupValue(ctx, k)) catch {};
                            const nk = getPropCStr(ctx, k, "nextSibling");
                            JS_FreeValue(ctx, k);
                            k = nk;
                        }
                        JS_FreeValue(ctx, k);
                        if (before_kids.items.len > 0) {
                            let keep_u_left = false;
                            if (style_with_css && std.mem.eql(u8, cmd, "underline") && std.mem.eql(u8, cur_tag, "u") && elemAttrCount(ctx, cur) == 0) {
                                const cur_lc_u = getPropCStr(ctx, cur, "lastChild");
                                const cur_prev_u = getPropCStr(ctx, cur, "previousSibling");
                                const cur_next_u = getPropCStr(ctx, cur, "nextSibling");
                                if (jsIsObj(cur_lc_u) && jsStrictEq(cur_lc_u, branch) && jsIsObj(cur_prev_u) && jsIsObj(cur_next_u) && getPropInt(ctx, cur_next_u, "nodeType", 0) == 3) {
                                    keep_u_left = true;
                                }
                                JS_FreeValue(ctx, cur_lc_u);
                                JS_FreeValue(ctx, cur_prev_u);
                                JS_FreeValue(ctx, cur_next_u);
                            }
                            let left_clone = jsUndefined();
                            if (convert_mode && canonical_tag.len > 0 && !keep_u_left) {
                                left_clone = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
                            } else {
                                const tj = jsNewString(ctx, cur_tag);
                                let ca: [1]JSValue = [tj];
                                left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                                JS_FreeValue(ctx, tj);
                                if (!jsIsException(left_clone)) {
                                    if (cs := cur_style) {
                                        if (cs.len > 0) callSetAttribute(ctx, left_clone, "style", cs);
                                    }
                                }
                            }
                            if (jsIsObj(left_clone) && !jsIsException(left_clone)) {
                                const app_l = getPropCStr(ctx, left_clone, "appendChild");
                                if (JS_IsFunction(ctx, app_l)) {
                                    let bi: usize = 0;
                                    while (bi < before_kids.items.len) : (bi += 1) {
                                        let aa: [1]JSValue = [before_kids.items[bi]];
                                        const ar = unsafe { JS_Call(ctx, app_l, left_clone, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                    }
                                }
                                JS_FreeValue(ctx, app_l);
                                let ia: [2]JSValue = [left_clone, cur];
                                const ir = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                flattenSameSubSupChildren(ctx, left_clone, cur_tag, alloc);
                                JS_FreeValue(ctx, left_clone);
                            } else if (jsIsException(left_clone)) {
                                * = JS_GetException(ctx);
                            }
                        }
                        // Move branch before cur
                        let ia2: [2]JSValue = [branch, cur];
                        const ir2 = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia2[0])) };
                        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                        // If cur now has no children, remove cur; otherwise convert cur if needed
                        const rem_fc = getPropCStr(ctx, cur, "firstChild");
                        const is_empty = !jsIsObj(rem_fc);
                        JS_FreeValue(ctx, rem_fc);
                        if (is_empty && JS_IsFunction(ctx, rem_p)) {
                            let ra: [1]JSValue = [cur];
                            const rr = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra[0])) };
                            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                        } else if (!is_empty && convert_mode && canonical_tag.len > 0 && JS_IsFunction(ctx, rem_p)) {
                            const right_repl = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
                            if (jsIsObj(right_repl)) {
                                const app_r = getPropCStr(ctx, right_repl, "appendChild");
                                if (JS_IsFunction(ctx, app_r)) {
                                    let rk = getPropCStr(ctx, cur, "firstChild");
                                    while (jsIsObj(rk)) {
                                        const nrk = getPropCStr(ctx, rk, "nextSibling");
                                        let aa: [1]JSValue = [rk];
                                        const ar = unsafe { JS_Call(ctx, app_r, right_repl, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                        JS_FreeValue(ctx, rk);
                                        rk = nrk;
                                    }
                                    JS_FreeValue(ctx, rk);
                                }
                                JS_FreeValue(ctx, app_r);
                                let ia3: [2]JSValue = [right_repl, cur];
                                const ir3 = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia3[0])) };
                                if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                                let ra2: [1]JSValue = [cur];
                                const rr2 = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra2[0])) };
                                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
                                if (isBlockNodeForEditing(ctx, branch)) {
                                    pushStyleWrapperInsideBlockChildren(ctx, doc, right_repl, cmd, canonical_tag, selected_opt, style_with_css);
                                }
                                JS_FreeValue(ctx, right_repl);
                            }
                        } else if (!is_empty) {
                            flattenSameSubSupChildren(ctx, cur, cur_tag, alloc);
                            if (canonical_tag.len > 0 && isBlockNodeForEditing(ctx, branch)) {
                                pushStyleWrapperInsideBlockChildren(ctx, doc, cur, cmd, canonical_tag, selected_opt, style_with_css);
                            }
                        }
                        if (!is_direct) {
                            const push_cmd: []const u8 = if (std.mem.eql(u8, cur_tag, "sub"))
                                "subscript"
                            else if (std.mem.eql(u8, cur_tag, "sup"))
                                "superscript"
                            else
                                cmd;
                            const use_td_line = style_with_css && std.mem.eql(u8, cmd, "strikethrough") && std.mem.eql(u8, cur_tag, "s");
                            pushDownStyleAlongPath(ctx, doc, branch, node, push_cmd, selected_opt, style_with_css, use_td_line);
                        }
                    }
                    if (cs := cur_style) unsafe { alloc.free(cs); }
                    if (cur_tag.len > 0) unsafe { alloc.free(cur_tag); }
                    JS_FreeValue(ctx, ce_fn);
                    JS_FreeValue(ctx, ins_p);
                    JS_FreeValue(ctx, rem_p);
                } else {
                    unwrapPreservingChildren(ctx, cur);
                }
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}


fn isPureCssSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    return std.mem.eql(u8, tag, "span") && elemAttrCount(ctx, elem) == 1 && isStyleSpanForCmd(ctx, elem, tag, cmd);
}


pub fn isPureBareTagForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    const expected_tag = commandTagName(cmd);
    return expected_tag.len > 0 && std.mem.eql(u8, tag, expected_tag) && elemAttrCount(ctx, elem) == 0;
}


pub fn isSamePureStyleElem(ctx: *JSContext, a: JSValue, b: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (getPropInt(ctx, a, "nodeType", 0) != 1 || getPropInt(ctx, b, "nodeType", 0) != 1) return false;
    const atag = getNodeTagLower(ctx, a, alloc);
    defer if (atag.len > 0) unsafe { alloc.free(atag); }
    const btag = getNodeTagLower(ctx, b, alloc);
    defer if (btag.len > 0) unsafe { alloc.free(btag); }
    if (atag.len == 0 || btag.len == 0) return false;
    const use_css_span = style_with_css && (std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough"));
    if (!use_css_span) {
        if (!std.mem.eql(u8, atag, btag)) return false;
        const expected_tag = commandTagName(cmd);
        if (expected_tag.len == 0 || !std.mem.eql(u8, atag, expected_tag)) return false;
        return elemAttrCount(ctx, a) == 0 && elemAttrCount(ctx, b) == 0;
    }
    if (std.mem.eql(u8, cmd, "bold") || std.mem.eql(u8, cmd, "underline")) {
        const a_span = isPureCssSpanForCmd(ctx, a, atag, cmd);
        const b_span = isPureCssSpanForCmd(ctx, b, btag, cmd);
        const a_bare = isPureBareTagForCmd(ctx, a, atag, cmd);
        const b_bare = isPureBareTagForCmd(ctx, b, btag, cmd);
        if ((a_span && b_bare) || (a_bare && b_span)) return true;
        if (a_bare && b_bare) return true;
        if (!(a_span && b_span)) return false;
    } else {
        if (!std.mem.eql(u8, atag, btag)) return false;
        if (!std.mem.eql(u8, atag, "span")) return false;
        if (elemAttrCount(ctx, a) != 1 || elemAttrCount(ctx, b) != 1) return false;
        if (!isStyleSpanForCmd(ctx, a, atag, cmd) || !isStyleSpanForCmd(ctx, b, btag, cmd)) return false;
    }
    const as_opt = callGetAttributeLower(ctx, a, "style", alloc);
    const bs_opt = callGetAttributeLower(ctx, b, "style", alloc);
    let same = false;
    if (as_opt != null && bs_opt != null) {
        same = std.mem.eql(u8, std.mem.trim(u8, as_opt.?, " \t\r\n;"), std.mem.trim(u8, bs_opt.?, " \t\r\n;"));
    }
    if (as_opt != null) unsafe { alloc.free(as_opt.?); }
    if (bs_opt != null) unsafe { alloc.free(bs_opt.?); }
    return same;
}


pub fn isSpanElementForMerge(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, elem, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return std.mem.eql(u8, tag, "span");
}


fn isPureTagOrStyleSpanForMerge(ctx: *JSContext, elem: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (style_with_css || !jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, elem, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return isPureConvertibleStyleElem(ctx, elem, tag, cmd, false);
}


fn isInlineWrapperForBoldLift(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del") ||
        std.mem.eql(u8, tag, "ins") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "var") ||
        std.mem.eql(u8, tag, "cite") || std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "tt");
}


fn tryLiftSingleChildBareBold(ctx: *JSContext, node: JSValue, cmd: []const u8, alloc: std.mem.Allocator): JSValue {
    if (!std.mem.eql(u8, cmd, "bold")) return jsNull();
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return jsNull();
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok_wrap = isInlineWrapperForBoldLift(tag);
    const is_neg_span = ok_wrap && isNegatingStyleSpanForCmd(ctx, node, tag, cmd);
    if (tag.len > 0) unsafe { alloc.free(tag); }
    if (!ok_wrap || is_neg_span) return jsNull();
    let verify_after_lift = false;
    if (elemHasIdOrClass(ctx, node, alloc)) {
        if (cw := getComputedStyleProp(ctx, node, "fontWeight", alloc)) {
            defer unsafe { alloc.free(cw); }
            const cur_b = isCssFontWeightBoldStr(cw);
            if (!cur_b) {
                const par_n = getPropCStr(ctx, node, "parentNode");
                defer JS_FreeValue(ctx, par_n);
                let par_b = false;
                if (jsIsObj(par_n) && getPropInt(ctx, par_n, "nodeType", 0) == 1) {
                    if (pw := getComputedStyleProp(ctx, par_n, "fontWeight", alloc)) {
                        par_b = isCssFontWeightBoldStr(pw);
                        unsafe { alloc.free(pw); }
                    }
                }
                if (cur_b != par_b) return jsNull();
                verify_after_lift = true;
            }
        }
    }

    const fc = getPropCStr(ctx, node, "firstChild");
    defer JS_FreeValue(ctx, fc);
    if (!jsIsObj(fc) || getPropInt(ctx, fc, "nodeType", 0) != 1) return jsNull();
    const fc_next = getPropCStr(ctx, fc, "nextSibling");
    const has_more = jsIsObj(fc_next);
    JS_FreeValue(ctx, fc_next);
    if (has_more) return jsNull();

    const ftag = getNodeTagLower(ctx, fc, alloc);
    const is_bare_b = isPureBareTagForCmd(ctx, fc, ftag, cmd);
    if (ftag.len > 0) unsafe { alloc.free(ftag); }
    if (!is_bare_b) return jsNull();

    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsNull();
    const ins_p = getPropCStr(ctx, parent, "insertBefore");
    const rem_n = getPropCStr(ctx, node, "removeChild");
    const app_n = getPropCStr(ctx, node, "appendChild");
    const app_fc = getPropCStr(ctx, fc, "appendChild");
    defer JS_FreeValue(ctx, ins_p);
    defer JS_FreeValue(ctx, rem_n);
    defer JS_FreeValue(ctx, app_n);
    defer JS_FreeValue(ctx, app_fc);
    if (!JS_IsFunction(ctx, ins_p) || !JS_IsFunction(ctx, rem_n) ||
        !JS_IsFunction(ctx, app_n) || !JS_IsFunction(ctx, app_fc)) return jsNull();

    let ra: [1]JSValue = [fc];
    const rr = unsafe { JS_Call(ctx, rem_n, node, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);

    while (true) {
        const ch = getPropCStr(ctx, fc, "firstChild");
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            break;
        }
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_n, node, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
    }

    let ia: [2]JSValue = [fc, node];
    const ir = unsafe { JS_Call(ctx, ins_p, parent, 2, @ptrCast(&ia[0])) };
    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);

    let af: [1]JSValue = [node];
    const afr = unsafe { JS_Call(ctx, app_fc, fc, 1, @ptrCast(&af[0])) };
    if (jsIsException(afr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, afr);

    if (verify_after_lift) {
        let stays_bold = true;
        if (aw := getComputedStyleProp(ctx, node, "fontWeight", alloc)) {
            stays_bold = isCssFontWeightBoldStr(aw);
            unsafe { alloc.free(aw); }
        }
        if (!stays_bold) {
            let undo_ia: [2]JSValue = [node, fc];
            const undo_ir = unsafe { JS_Call(ctx, ins_p, parent, 2, @ptrCast(&undo_ia[0])) };
            if (jsIsException(undo_ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, undo_ir);

            while (true) {
                const ch_u = getPropCStr(ctx, node, "firstChild");
                if (!jsIsObj(ch_u)) {
                    JS_FreeValue(ctx, ch_u);
                    break;
                }
                let undo_aa: [1]JSValue = [ch_u];
                const undo_ar = unsafe { JS_Call(ctx, app_fc, fc, 1, @ptrCast(&undo_aa[0])) };
                if (jsIsException(undo_ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, undo_ar);
                JS_FreeValue(ctx, ch_u);
            }

            let undo_af: [1]JSValue = [fc];
            const undo_afr = unsafe { JS_Call(ctx, app_n, node, 1, @ptrCast(&undo_af[0])) };
            if (jsIsException(undo_afr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, undo_afr);
            return jsNull();
        }
    }

    return JS_DupValue(ctx, fc);
}


pub fn mergeAdjacentStyleWrapper(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper)) return;
    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, rem_p)) return;

    let target = JS_DupValue(ctx, wrapper);
    defer JS_FreeValue(ctx, target);

    let prev = getPropCStr(ctx, target, "previousSibling");
    let did_lift_prev = false;
    if (std.mem.eql(u8, cmd, "bold") &&
        (isSamePureStyleElem(ctx, target, target, cmd, style_with_css, alloc) ||
            isSamePureStyleElem(ctx, target, target, cmd, false, alloc)))
    {
        const lifted_p = tryLiftSingleChildBareBold(ctx, prev, cmd, alloc);
        if (jsIsObj(lifted_p)) {
            JS_FreeValue(ctx, prev);
            prev = lifted_p;
            did_lift_prev = true;
        } else {
            JS_FreeValue(ctx, lifted_p);
        }
    }
    let merged_prev = false;
    const skip_prev_bare_bold = !did_lift_prev && style_with_css && std.mem.eql(u8, cmd, "bold") &&
        !isSpanElementForMerge(ctx, prev, alloc) && isSpanElementForMerge(ctx, target, alloc);
    if (!skip_prev_bare_bold &&
        (isSamePureStyleElem(ctx, prev, target, cmd, style_with_css, alloc) ||
            (isSamePureStyleElem(ctx, target, target, cmd, false, alloc) && isPureTagOrStyleSpanForMerge(ctx, prev, cmd, style_with_css, alloc))))
    {
        if (!did_lift_prev && style_with_css && std.mem.eql(u8, cmd, "underline") &&
            !isSpanElementForMerge(ctx, prev, alloc) && isSpanElementForMerge(ctx, target, alloc))
        {
            const ins_t = getPropCStr(ctx, target, "insertBefore");
            if (JS_IsFunction(ctx, ins_t)) {
                const first_tch = getPropCStr(ctx, target, "firstChild");
                while (true) {
                    const ch_p = getPropCStr(ctx, prev, "firstChild");
                    if (!jsIsObj(ch_p)) {
                        JS_FreeValue(ctx, ch_p);
                        break;
                    }
                    let ia_p: [2]JSValue = [ch_p, first_tch];
                    const ir_p = unsafe { JS_Call(ctx, ins_t, target, 2, @ptrCast(&ia_p[0])) };
                    if (jsIsException(ir_p)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_p);
                    JS_FreeValue(ctx, ch_p);
                }
                JS_FreeValue(ctx, first_tch);
                let ra_p: [1]JSValue = [prev];
                const rr_p = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra_p[0])) };
                if (jsIsException(rr_p)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_p);
                merged_prev = true;
            }
            JS_FreeValue(ctx, ins_t);
        } else {
            const app_prev = getPropCStr(ctx, prev, "appendChild");
            if (JS_IsFunction(ctx, app_prev)) {
                let ch = getPropCStr(ctx, target, "firstChild");
                while (jsIsObj(ch)) {
                    const nch = getPropCStr(ctx, ch, "nextSibling");
                    let aa: [1]JSValue = [ch];
                    const ar = unsafe { JS_Call(ctx, app_prev, prev, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, ch);
                    ch = nch;
                }
                JS_FreeValue(ctx, ch);
                let ra: [1]JSValue = [target];
                const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                JS_FreeValue(ctx, target);
                target = JS_DupValue(ctx, prev);
                merged_prev = true;
            }
            JS_FreeValue(ctx, app_prev);
        }
    }
    if (!merged_prev && jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1 && std.mem.eql(u8, cmd, "italic")) {
        const ptag = getNodeTagLower(ctx, prev, alloc);
        const is_inline_non_unwrap = std.mem.eql(u8, ptag, "cite") || std.mem.eql(u8, ptag, "dfn") || std.mem.eql(u8, ptag, "var");
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (is_inline_non_unwrap) {
            const prev2 = getPropCStr(ctx, prev, "previousSibling");
            if (isSamePureStyleElem(ctx, prev2, target, cmd, style_with_css, alloc)) {
                const app_prev2 = getPropCStr(ctx, prev2, "appendChild");
                if (JS_IsFunction(ctx, app_prev2)) {
                    let pa: [1]JSValue = [prev];
                    const pr = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&pa[0])) };
                    if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
                    let ch = getPropCStr(ctx, target, "firstChild");
                    while (jsIsObj(ch)) {
                        const nch = getPropCStr(ctx, ch, "nextSibling");
                        let aa: [1]JSValue = [ch];
                        const ar = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, ch);
                        ch = nch;
                    }
                    JS_FreeValue(ctx, ch);
                    let ra: [1]JSValue = [target];
                    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, target);
                    target = JS_DupValue(ctx, prev2);
                }
                JS_FreeValue(ctx, app_prev2);
            }
            JS_FreeValue(ctx, prev2);
        }
    }
    if (!merged_prev && jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1 && std.mem.eql(u8, cmd, "strikethrough")) {
        const ptag_s = getNodeTagLower(ctx, prev, alloc);
        const is_bare_s = std.mem.eql(u8, ptag_s, "s") && elemAttrCount(ctx, prev) == 0;
        if (ptag_s.len > 0) unsafe { alloc.free(ptag_s); }
        if (is_bare_s) {
            const prev2 = getPropCStr(ctx, prev, "previousSibling");
            if (isSamePureStyleElem(ctx, prev2, target, cmd, style_with_css, alloc)) {
                const app_prev2 = getPropCStr(ctx, prev2, "appendChild");
                if (JS_IsFunction(ctx, app_prev2)) {
                    let sch = getPropCStr(ctx, prev, "firstChild");
                    while (jsIsObj(sch)) {
                        const nsch = getPropCStr(ctx, sch, "nextSibling");
                        let sa: [1]JSValue = [sch];
                        const sr = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&sa[0])) };
                        if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, sch);
                        sch = nsch;
                    }
                    JS_FreeValue(ctx, sch);
                    let rp: [1]JSValue = [prev];
                    const rpr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&rp[0])) };
                    if (jsIsException(rpr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rpr);
                    let ch = getPropCStr(ctx, target, "firstChild");
                    while (jsIsObj(ch)) {
                        const nch = getPropCStr(ctx, ch, "nextSibling");
                        let aa: [1]JSValue = [ch];
                        const ar = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, ch);
                        ch = nch;
                    }
                    JS_FreeValue(ctx, ch);
                    let ra: [1]JSValue = [target];
                    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                    if (style_with_css) {
                        callSetAttribute(ctx, prev2, "style", "text-decoration-line: line-through");
                    }
                    JS_FreeValue(ctx, target);
                    target = JS_DupValue(ctx, prev2);
                    merged_prev = true;
                }
                JS_FreeValue(ctx, app_prev2);
            }
            JS_FreeValue(ctx, prev2);
        }
    }
    if (!merged_prev && jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1 && std.mem.eql(u8, cmd, "bold")) {
        const ptag_b = getNodeTagLower(ctx, prev, alloc);
        const is_span_b = std.mem.eql(u8, ptag_b, "span");
        if (ptag_b.len > 0) unsafe { alloc.free(ptag_b); }
        if (is_span_b) {
            const p_fc = getPropCStr(ctx, prev, "firstChild");
            const p_lc = getPropCStr(ctx, prev, "lastChild");
            const sole_bold_child = jsIsObj(p_fc) && jsIsObj(p_lc) && jsStrictEq(p_fc, p_lc) &&
                isSamePureStyleElem(ctx, p_fc, target, cmd, style_with_css, alloc);
            JS_FreeValue(ctx, p_fc);
            JS_FreeValue(ctx, p_lc);
            if (sole_bold_child) {
                const prev2_b = getPropCStr(ctx, prev, "previousSibling");
                if (isSamePureStyleElem(ctx, prev2_b, target, cmd, style_with_css, alloc)) {
                    const app_prev2_b = getPropCStr(ctx, prev2_b, "appendChild");
                    if (JS_IsFunction(ctx, app_prev2_b)) {
                        let pa_b: [1]JSValue = [prev];
                        const pr_b = unsafe { JS_Call(ctx, app_prev2_b, prev2_b, 1, @ptrCast(&pa_b[0])) };
                        if (jsIsException(pr_b)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr_b);
                        let ch_b = getPropCStr(ctx, target, "firstChild");
                        while (jsIsObj(ch_b)) {
                            const nch_b = getPropCStr(ctx, ch_b, "nextSibling");
                            let aa_b: [1]JSValue = [ch_b];
                            const ar_b = unsafe { JS_Call(ctx, app_prev2_b, prev2_b, 1, @ptrCast(&aa_b[0])) };
                            if (jsIsException(ar_b)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_b);
                            JS_FreeValue(ctx, ch_b);
                            ch_b = nch_b;
                        }
                        JS_FreeValue(ctx, ch_b);
                        let ra_b: [1]JSValue = [target];
                        const rr_b = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra_b[0])) };
                        if (jsIsException(rr_b)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_b);
                        JS_FreeValue(ctx, target);
                        target = JS_DupValue(ctx, prev2_b);
                        merged_prev = true;
                    }
                    JS_FreeValue(ctx, app_prev2_b);
                }
                JS_FreeValue(ctx, prev2_b);
            }
        }
    }
    JS_FreeValue(ctx, prev);

    let next = getPropCStr(ctx, target, "nextSibling");
    let did_lift_next = false;
    if (std.mem.eql(u8, cmd, "bold") &&
        (isSamePureStyleElem(ctx, target, target, cmd, style_with_css, alloc) ||
            isSamePureStyleElem(ctx, target, target, cmd, false, alloc)))
    {
        const lifted_n = tryLiftSingleChildBareBold(ctx, next, cmd, alloc);
        if (jsIsObj(lifted_n)) {
            JS_FreeValue(ctx, next);
            next = lifted_n;
            did_lift_next = true;
        } else {
            JS_FreeValue(ctx, lifted_n);
        }
    }
    const skip_next_bare_bold = !did_lift_next && style_with_css && std.mem.eql(u8, cmd, "bold") &&
        isSpanElementForMerge(ctx, target, alloc) && !isSpanElementForMerge(ctx, next, alloc);
    if (!skip_next_bare_bold && isSamePureStyleElem(ctx, target, next, cmd, style_with_css, alloc)) {
        if (did_lift_next || (style_with_css && (std.mem.eql(u8, cmd, "bold") || std.mem.eql(u8, cmd, "underline")) &&
            !isSpanElementForMerge(ctx, target, alloc) && isSpanElementForMerge(ctx, next, alloc)))
        {
            const ins_n = getPropCStr(ctx, next, "insertBefore");
            if (JS_IsFunction(ctx, ins_n)) {
                const first_nch = getPropCStr(ctx, next, "firstChild");
                while (true) {
                    const ch2 = getPropCStr(ctx, target, "firstChild");
                    if (!jsIsObj(ch2)) {
                        JS_FreeValue(ctx, ch2);
                        break;
                    }
                    let ia2: [2]JSValue = [ch2, first_nch];
                    const ir2 = unsafe { JS_Call(ctx, ins_n, next, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    JS_FreeValue(ctx, ch2);
                }
                JS_FreeValue(ctx, first_nch);
                let ra2: [1]JSValue = [target];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
                if (did_lift_next && skip_prev_bare_bold) {
                    const prev_after = getPropCStr(ctx, next, "previousSibling");
                    if (isSamePureStyleElem(ctx, prev_after, next, cmd, style_with_css, alloc) &&
                        !isSpanElementForMerge(ctx, prev_after, alloc))
                    {
                        const first_nch2 = getPropCStr(ctx, next, "firstChild");
                        while (true) {
                            const ch3 = getPropCStr(ctx, prev_after, "firstChild");
                            if (!jsIsObj(ch3)) {
                                JS_FreeValue(ctx, ch3);
                                break;
                            }
                            let ia3: [2]JSValue = [ch3, first_nch2];
                            const ir3 = unsafe { JS_Call(ctx, ins_n, next, 2, @ptrCast(&ia3[0])) };
                            if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                            JS_FreeValue(ctx, ch3);
                        }
                        JS_FreeValue(ctx, first_nch2);
                        let ra3: [1]JSValue = [prev_after];
                        const rr3 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra3[0])) };
                        if (jsIsException(rr3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr3);
                    }
                    JS_FreeValue(ctx, prev_after);
                }
            }
            JS_FreeValue(ctx, ins_n);
        } else {
            const app_t = getPropCStr(ctx, target, "appendChild");
            if (JS_IsFunction(ctx, app_t)) {
                let ch2 = getPropCStr(ctx, next, "firstChild");
                while (jsIsObj(ch2)) {
                    const nch2 = getPropCStr(ctx, ch2, "nextSibling");
                    let aa2: [1]JSValue = [ch2];
                    const ar2 = unsafe { JS_Call(ctx, app_t, target, 1, @ptrCast(&aa2[0])) };
                    if (jsIsException(ar2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar2);
                    JS_FreeValue(ctx, ch2);
                    ch2 = nch2;
                }
                JS_FreeValue(ctx, ch2);
                let ra2: [1]JSValue = [next];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
            }
            JS_FreeValue(ctx, app_t);
        }
    } else if (isSamePureStyleElem(ctx, target, target, cmd, false, alloc) &&
        isPureTagOrStyleSpanForMerge(ctx, next, cmd, style_with_css, alloc))
    {
        if (std.mem.eql(u8, cmd, "strikethrough") && !style_with_css) {
            const doc_m = getPropCStr(ctx, next, "ownerDocument");
            const ce_m = if (jsIsObj(doc_m)) getPropCStr(ctx, doc_m, "createElement") else jsUndefined();
            const ins_p_m = getPropCStr(ctx, parent, "insertBefore");
            if (jsIsObj(doc_m) && JS_IsFunction(ctx, ce_m) && JS_IsFunction(ctx, ins_p_m)) {
                const s_tag = jsNewString(ctx, "s");
                let sca_m: [1]JSValue = [s_tag];
                const s_el = unsafe { JS_Call(ctx, ce_m, doc_m, 1, @ptrCast(&sca_m[0])) };
                JS_FreeValue(ctx, s_tag);
                if (!jsIsException(s_el) && jsIsObj(s_el)) {
                    const app_s = getPropCStr(ctx, s_el, "appendChild");
                    if (JS_IsFunction(ctx, app_s)) {
                        while (true) {
                            const ch2 = getPropCStr(ctx, next, "firstChild");
                            if (!jsIsObj(ch2)) {
                                JS_FreeValue(ctx, ch2);
                                break;
                            }
                            let aa_s: [1]JSValue = [ch2];
                            const ar_s = unsafe { JS_Call(ctx, app_s, s_el, 1, @ptrCast(&aa_s[0])) };
                            if (jsIsException(ar_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_s);
                            JS_FreeValue(ctx, ch2);
                        }
                        let ia_s: [2]JSValue = [s_el, next];
                        const ir_s = unsafe { JS_Call(ctx, ins_p_m, parent, 2, @ptrCast(&ia_s[0])) };
                        if (jsIsException(ir_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_s);
                        let ra_s: [1]JSValue = [next];
                        const rr_s = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra_s[0])) };
                        if (jsIsException(rr_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_s);
                    }
                    JS_FreeValue(ctx, app_s);
                    JS_FreeValue(ctx, s_el);
                } else if (jsIsException(s_el)) {
                    * = JS_GetException(ctx);
                }
            }
            JS_FreeValue(ctx, ins_p_m);
            JS_FreeValue(ctx, ce_m);
            JS_FreeValue(ctx, doc_m);
        } else {
            const ins_n = getPropCStr(ctx, next, "insertBefore");
            if (JS_IsFunction(ctx, ins_n)) {
                const first_nch = getPropCStr(ctx, next, "firstChild");
                while (true) {
                    const ch2 = getPropCStr(ctx, target, "firstChild");
                    if (!jsIsObj(ch2)) {
                        JS_FreeValue(ctx, ch2);
                        break;
                    }
                    let ia2: [2]JSValue = [ch2, first_nch];
                    const ir2 = unsafe { JS_Call(ctx, ins_n, next, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    JS_FreeValue(ctx, ch2);
                }
                JS_FreeValue(ctx, first_nch);
                let ra2: [1]JSValue = [target];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
            }
            JS_FreeValue(ctx, ins_n);
        }
    }
    JS_FreeValue(ctx, next);
}
