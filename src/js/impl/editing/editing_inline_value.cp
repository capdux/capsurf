// src/js/impl/editing/editing_inline_value.cp
// W3C Editing inline value commands: foreColor, backColor, hiliteColor, fontName, fontSize

import {
    JSContext, JSValue, JS_Call, JS_DupValue, JS_FreeValue, JS_GetException, JS_IsFunction,
    JS_SetPropertyStr, jsInt, jsIsException, jsIsUndefined, jsNewString, jsNull, jsToBool,
    jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec } from "cap:col";
import {
    callGetAttributeExact, callGetAttributeLower, callRemoveAttribute, callSetAttribute,
    collectNodeChildren, collectRangeTextNodes, colorsMatchCss, extractStyleAttrPropLower,
    formatCssColorHexLower, formatCssColorRgba, freeJSValueList, getEditingHost,
    getElemInlineStyleColor, getNodeColorValue, getNodeFontNameValue, getNodeFontSizeValue,
    getNodeTagLower, getNodeTextLen, isBlockNodeForEditing, isInvisibleWhitespaceTextNode,
    isNodeEditable, isNonOpaqueCssColor, legacyFontSizeCodeToCssKeyword, legacyFontSizeCodeToStr,
    normalizeColorForCommand, parseCssColorRgba, parseFontSizeExecValue,
    setRangeAroundSelectedNodes, setRangeEndpoints, splitTextNodeBoundary,
    unwrapPreservingChildren, utf16LenOfUtf8, utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import { elemAttrCount, fbCreateElem, fbInsertBefore } from "./editing_dom_utils.cp";
import { subtreeHasUnselectedEditableText } from "./editing_inline_bool.cp";
import { getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToSlice } from "../model_context_impl.cp";

fn normalizeHexColorLower(val: []const u8, alloc: std.mem.Allocator): []u8 {
    if (val.len == 7 && val[0] == '#') {
        let out = unsafe { alloc.alloc(u8, 7) } catch return [];
        out[0] = '#';
        let k: usize = 1;
        while (k < 7) : (k += 1) {
            out[k] = std.ascii.toLower(val[k]);
        }
        return out;
    }
    return [];
}


fn setFontAttrForCmd(ctx: *JSContext, elem: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator) {
    if (std.mem.eql(u8, cmd, "fontname")) {
        callSetAttribute(ctx, elem, "face", val);
    } else if (std.mem.eql(u8, cmd, "fontsize")) {
        const fs_code = parseFontSizeExecValue(val);
        const norm_fs = if (fs_code > 0) legacyFontSizeCodeToStr(fs_code) else val;
        callSetAttribute(ctx, elem, "size", norm_fs);
    } else if (std.mem.eql(u8, cmd, "forecolor")) {
        if (parsed := parseCssColorRgba(val)) {
            const hex = formatCssColorHexLower(&parsed, alloc);
            if (hex.len > 0) {
                callSetAttribute(ctx, elem, "color", hex);
                unsafe { alloc.free(hex); }
                return;
            }
        }
        const norm = normalizeHexColorLower(val, alloc);
        if (norm.len > 0) {
            callSetAttribute(ctx, elem, "color", norm);
            unsafe { alloc.free(norm); }
        } else {
            callSetAttribute(ctx, elem, "color", val);
        }
    }
}


fn isPureInlineValueElem(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || elemAttrCount(ctx, elem) != 1) return false;
    if (std.mem.eql(u8, tag, "font")) {
        if (std.mem.eql(u8, cmd, "fontname")) {
            if (v := callGetAttributeExact(ctx, elem, "face", alloc)) {
                unsafe { alloc.free(v); }
                return true;
            }
        } else if (std.mem.eql(u8, cmd, "forecolor")) {
            if (v := callGetAttributeExact(ctx, elem, "color", alloc)) {
                unsafe { alloc.free(v); }
                return true;
            }
        } else if (std.mem.eql(u8, cmd, "fontsize")) {
            if (v := callGetAttributeExact(ctx, elem, "size", alloc)) {
                unsafe { alloc.free(v); }
                return true;
            }
        }
        return false;
    }
    if (!std.mem.eql(u8, tag, "span")) return false;
    const raw_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_opt == null) return false;
    const raw = raw_opt.?;
    defer unsafe { alloc.free(raw); }
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    if (std.mem.indexOf(u8, trimmed_end, ";") != null) return false;
    const colon = std.mem.indexOf(u8, trimmed_end, ":") orelse return false;
    const prop = std.mem.trim(u8, trimmed_end[0..colon], " \t\r\n");
    if (std.mem.eql(u8, cmd, "fontname")) return std.mem.eql(u8, prop, "font-family");
    if (std.mem.eql(u8, cmd, "forecolor")) return std.mem.eql(u8, prop, "color");
    if (std.mem.eql(u8, cmd, "fontsize")) return std.mem.eql(u8, prop, "font-size");
    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        return std.mem.eql(u8, prop, "background-color") || std.mem.eql(u8, prop, "background");
    }
    return false;
}


fn copyPureInlineValueAttr(ctx: *JSContext, dst: JSValue, src: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator) {
    if (std.mem.eql(u8, tag, "span")) {
        if (v := callGetAttributeExact(ctx, src, "style", alloc)) {
            if (v.len > 0) callSetAttribute(ctx, dst, "style", v);
            unsafe { alloc.free(v); }
        }
    } else if (std.mem.eql(u8, tag, "font")) {
        const attr_name: []const u8 = if (std.mem.eql(u8, cmd, "fontname")) "face" else if (std.mem.eql(u8, cmd, "forecolor")) "color" else "size";
        if (v := callGetAttributeExact(ctx, src, attr_name, alloc)) {
            if (v.len > 0) callSetAttribute(ctx, dst, attr_name, v);
            unsafe { alloc.free(v); }
        }
    }
}


fn splitOutOfPureInlineValueParentImpl(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, convert_left_span_to_font: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(node)) return;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    if (jsIsObj(host) && jsStrictEq(parent, host)) return;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    defer if (ptag.len > 0) unsafe { alloc.free(ptag); }
    if (!isPureInlineValueElem(ctx, parent, ptag, cmd, alloc)) return;
    const grand = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, grand);
    if (!jsIsObj(grand)) return;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_g = getPropCStr(ctx, grand, "insertBefore");
    const rem_g = getPropCStr(ctx, grand, "removeChild");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_g);
    defer JS_FreeValue(ctx, rem_g);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_g) || !JS_IsFunction(ctx, rem_g)) return;

    let before_kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &before_kids);
    let k = getPropCStr(ctx, parent, "firstChild");
    while (jsIsObj(k) && !jsStrictEq(k, node)) {
        before_kids.push(JS_DupValue(ctx, k)) catch {};
        const nk = getPropCStr(ctx, k, "nextSibling");
        JS_FreeValue(ctx, k);
        k = nk;
    }
    JS_FreeValue(ctx, k);

    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const ns_chk = getPropCStr(ctx, node, "nextSibling");
        const has_after = jsIsObj(ns_chk);
        JS_FreeValue(ctx, ns_chk);
        if ((before_kids.items.len > 0 || has_after) && !(val.len > 0 && ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc))) return;
    }

    let font_size_to_span = false;
    let fs_span_kw: []const u8 = "";
    if (std.mem.eql(u8, cmd, "fontsize") && std.mem.eql(u8, ptag, "font") && getPropInt(ctx, node, "nodeType", 0) == 1 && val.len > 0 && ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc)) {
        const ntag_fs = getNodeTagLower(ctx, node, alloc);
        const node_is_span = std.mem.eql(u8, ntag_fs, "span");
        if (ntag_fs.len > 0) unsafe { alloc.free(ntag_fs); }
        if (node_is_span) {
            if (sz_s := callGetAttributeExact(ctx, parent, "size", alloc)) {
                const fc_code = parseFontSizeExecValue(sz_s);
                unsafe { alloc.free(sz_s); }
                const kw = legacyFontSizeCodeToCssKeyword(fc_code);
                if (kw.len > 0) {
                    font_size_to_span = true;
                    fs_span_kw = kw;
                }
            }
        }
    }

    if (before_kids.items.len > 0) {
        let use_font_clone = false;
        let left_color_val: []u8 = [];
        defer if (left_color_val.len > 0) unsafe { alloc.free(left_color_val); }
        if (convert_left_span_to_font && std.mem.eql(u8, cmd, "forecolor") && std.mem.eql(u8, ptag, "span") && getPropInt(ctx, node, "nodeType", 0) == 1) {
            const ntag = getNodeTagLower(ctx, node, alloc);
            const node_is_font = std.mem.eql(u8, ntag, "font");
            if (ntag.len > 0) unsafe { alloc.free(ntag); }
            if (node_is_font) {
                if (pc := getNodeColorValue(ctx, parent, false, alloc)) {
                    if (!isNonOpaqueCssColor(pc) && !(val.len > 0 && colorsMatchCss(pc, val))) {
                        use_font_clone = true;
                        left_color_val = pc;
                    } else {
                        unsafe { alloc.free(pc); }
                    }
                }
            }
        }
        const clone_tag: []const u8 = if (font_size_to_span) "span" else if (use_font_clone) "font" else ptag;
        const tj = jsNewString(ctx, clone_tag);
        let ca: [1]JSValue = [tj];
        const left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
        JS_FreeValue(ctx, tj);
        if (!jsIsException(left_clone)) {
            if (font_size_to_span) {
                const st_l = getPropCStr(ctx, left_clone, "style");
                if (jsIsObj(st_l)) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_l, "fontSize", jsNewString(ctx, fs_span_kw)); }
                }
                JS_FreeValue(ctx, st_l);
            } else if (use_font_clone) {
                setFontAttrForCmd(ctx, left_clone, "forecolor", left_color_val, alloc);
            } else {
                copyPureInlineValueAttr(ctx, left_clone, parent, ptag, cmd, alloc);
            }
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
            let ia: [2]JSValue = [left_clone, parent];
            const ir = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            JS_FreeValue(ctx, left_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }

    let ia2: [2]JSValue = [node, parent];
    const ir2 = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia2[0])) };
    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [parent];
        const rr = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    } else if (font_size_to_span) {
        const sj_r = jsNewString(ctx, "span");
        let ra_r: [1]JSValue = [sj_r];
        const right_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ra_r[0])) };
        JS_FreeValue(ctx, sj_r);
        if (!jsIsException(right_clone)) {
            const st_r = getPropCStr(ctx, right_clone, "style");
            if (jsIsObj(st_r)) {
                unsafe { * = JS_SetPropertyStr(ctx, st_r, "fontSize", jsNewString(ctx, fs_span_kw)); }
            }
            JS_FreeValue(ctx, st_r);
            const app_r = getPropCStr(ctx, right_clone, "appendChild");
            if (JS_IsFunction(ctx, app_r)) {
                while (true) {
                    const ch_r = getPropCStr(ctx, parent, "firstChild");
                    if (!jsIsObj(ch_r)) {
                        JS_FreeValue(ctx, ch_r);
                        break;
                    }
                    let aa_r: [1]JSValue = [ch_r];
                    const ar_r = unsafe { JS_Call(ctx, app_r, right_clone, 1, @ptrCast(&aa_r[0])) };
                    if (jsIsException(ar_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_r);
                    JS_FreeValue(ctx, ch_r);
                }
            }
            JS_FreeValue(ctx, app_r);
            let ia_r: [2]JSValue = [right_clone, parent];
            const ir_r = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia_r[0])) };
            if (jsIsException(ir_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_r);
            let rem_a: [1]JSValue = [parent];
            const rr_a = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&rem_a[0])) };
            if (jsIsException(rr_a)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_a);
            JS_FreeValue(ctx, right_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }
}


fn splitOutOfPureInlineValueParent(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator) {
    splitOutOfPureInlineValueParentImpl(ctx, doc, node, cmd, val, true, alloc);
}


fn clearFontSizeFromStyleElem(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator) {
    const st_obj = getPropCStr(ctx, elem, "style");
    if (jsIsObj(st_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, "")); }
    }
    JS_FreeValue(ctx, st_obj);
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        unsafe { alloc.free(sv); }
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}


fn stripOrSplitSpanFontSize(ctx: *JSContext, doc: JSValue, node: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    if (jsIsObj(host) && jsStrictEq(parent, host)) return;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    defer if (ptag.len > 0) unsafe { alloc.free(ptag); }
    if (!std.mem.eql(u8, ptag, "span")) return;
    if (!elemHasOwnInlineValueProp(ctx, parent, ptag, "fontsize", alloc)) return;
    if (isPureInlineValueElem(ctx, parent, ptag, "fontsize", alloc)) return;

    let before_kids = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &before_kids);
    let k = getPropCStr(ctx, parent, "firstChild");
    while (jsIsObj(k) && !jsStrictEq(k, node)) {
        before_kids.push(JS_DupValue(ctx, k)) catch {};
        const nk = getPropCStr(ctx, k, "nextSibling");
        JS_FreeValue(ctx, k);
        k = nk;
    }
    JS_FreeValue(ctx, k);
    const ns_chk = getPropCStr(ctx, node, "nextSibling");
    const has_after = jsIsObj(ns_chk);
    JS_FreeValue(ctx, ns_chk);

    if (before_kids.items.len == 0 && !has_after) {
        clearFontSizeFromStyleElem(ctx, parent, alloc);
        return;
    }

    const grand = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, grand);
    if (!jsIsObj(grand)) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_g = getPropCStr(ctx, grand, "insertBefore");
    const rem_g = getPropCStr(ctx, grand, "removeChild");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_g);
    defer JS_FreeValue(ctx, rem_g);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_g) || !JS_IsFunction(ctx, rem_g)) return;

    const style_raw = callGetAttributeExact(ctx, parent, "style", alloc);
    defer if (style_raw != null) unsafe { alloc.free(style_raw.?); }

    if (before_kids.items.len > 0) {
        const sj = jsNewString(ctx, "span");
        let sa: [1]JSValue = [sj];
        const left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (!jsIsException(left_clone)) {
            if (sv := style_raw) {
                if (sv.len > 0) callSetAttribute(ctx, left_clone, "style", sv);
            }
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
            let ia: [2]JSValue = [left_clone, parent];
            const ir = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            JS_FreeValue(ctx, left_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }

    const mj = jsNewString(ctx, "span");
    let ma: [1]JSValue = [mj];
    const mid_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ma[0])) };
    JS_FreeValue(ctx, mj);
    if (!jsIsException(mid_clone)) {
        if (sv := style_raw) {
            if (sv.len > 0) callSetAttribute(ctx, mid_clone, "style", sv);
        }
        clearFontSizeFromStyleElem(ctx, mid_clone, alloc);
        const app_m = getPropCStr(ctx, mid_clone, "appendChild");
        if (JS_IsFunction(ctx, app_m)) {
            let aa: [1]JSValue = [node];
            const ar = unsafe { JS_Call(ctx, app_m, mid_clone, 1, @ptrCast(&aa[0])) };
            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, app_m);
        let ia2: [2]JSValue = [mid_clone, parent];
        const ir2 = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia2[0])) };
        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
        JS_FreeValue(ctx, mid_clone);
    } else {
        * = JS_GetException(ctx);
    }

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [parent];
        const rr = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}


fn mergeWithPrevInlineValueWrapper(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper)) return;
    const prev = getPropCStr(ctx, wrapper, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || getPropInt(ctx, prev, "nodeType", 0) != 1) return;
    const wtag = getNodeTagLower(ctx, wrapper, alloc);
    defer if (wtag.len > 0) unsafe { alloc.free(wtag); }
    const ptag = getNodeTagLower(ctx, prev, alloc);
    defer if (ptag.len > 0) unsafe { alloc.free(ptag); }
    if (wtag.len == 0 || !std.mem.eql(u8, wtag, ptag)) return;
    if (!isPureInlineValueElem(ctx, prev, ptag, cmd, alloc)) return;
    if (!isPureInlineValueElem(ctx, wrapper, wtag, cmd, alloc)) return;

    let same_attr = false;
    if (std.mem.eql(u8, wtag, "span")) {
        const ws = callGetAttributeLower(ctx, wrapper, "style", alloc);
        const ps = callGetAttributeLower(ctx, prev, "style", alloc);
        if (ws != null && ps != null) {
            same_attr = std.mem.eql(u8, std.mem.trim(u8, ws.?, " \t\r\n;"), std.mem.trim(u8, ps.?, " \t\r\n;"));
        }
        if (ws != null) unsafe { alloc.free(ws.?); }
        if (ps != null) unsafe { alloc.free(ps.?); }
    } else if (std.mem.eql(u8, wtag, "font")) {
        const attr_name: []const u8 = if (std.mem.eql(u8, cmd, "fontname")) "face" else if (std.mem.eql(u8, cmd, "forecolor")) "color" else "size";
        const wa = callGetAttributeLower(ctx, wrapper, attr_name, alloc);
        const pa = callGetAttributeLower(ctx, prev, attr_name, alloc);
        if (wa != null && pa != null) {
            same_attr = std.mem.eql(u8, wa.?, pa.?);
        }
        if (wa != null) unsafe { alloc.free(wa.?); }
        if (pa != null) unsafe { alloc.free(pa.?); }
    }
    if (!same_attr && (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor"))) {
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (pc := getNodeColorValue(ctx, prev, is_bg, alloc)) {
            defer unsafe { alloc.free(pc); }
            if (wc := getNodeColorValue(ctx, wrapper, is_bg, alloc)) {
                defer unsafe { alloc.free(wc); }
                same_attr = colorsMatchCss(pc, wc);
            }
        }
    }
    if (!same_attr) return;

    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const app_prev = getPropCStr(ctx, prev, "appendChild");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, app_prev);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, app_prev) || !JS_IsFunction(ctx, rem_p)) return;

    let ch = getPropCStr(ctx, wrapper, "firstChild");
    while (jsIsObj(ch)) {
        const nch = getPropCStr(ctx, ch, "nextSibling");
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_prev, prev, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
        ch = nch;
    }
    JS_FreeValue(ctx, ch);
    let ra: [1]JSValue = [wrapper];
    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
}


fn mergeInlineValueAcrossMonospace(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, selected_opt: (*const ManagedVec<JSValue>)?, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper) || !std.mem.eql(u8, cmd, "fontname")) return;
    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const prev = getPropCStr(ctx, wrapper, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || getPropInt(ctx, prev, "nodeType", 0) != 1) return;
    const ptag = getNodeTagLower(ctx, prev, alloc);
    defer if (ptag.len > 0) unsafe { alloc.free(ptag); }
    const is_mono_inline = std.mem.eql(u8, ptag, "code") || std.mem.eql(u8, ptag, "kbd") ||
        std.mem.eql(u8, ptag, "samp") || std.mem.eql(u8, ptag, "tt");
    if (!is_mono_inline) return;
    if (sel_list := selected_opt) {
        if (subtreeHasUnselectedEditableText(ctx, prev, sel_list)) return;
    }
    const prev2 = getPropCStr(ctx, prev, "previousSibling");
    defer JS_FreeValue(ctx, prev2);
    if (!jsIsObj(prev2) || getPropInt(ctx, prev2, "nodeType", 0) != 1) return;

    const wtag = getNodeTagLower(ctx, wrapper, alloc);
    defer if (wtag.len > 0) unsafe { alloc.free(wtag); }
    const p2tag = getNodeTagLower(ctx, prev2, alloc);
    defer if (p2tag.len > 0) unsafe { alloc.free(p2tag); }
    if (wtag.len == 0 || !std.mem.eql(u8, wtag, p2tag)) return;
    if (!isPureInlineValueElem(ctx, prev2, p2tag, cmd, alloc)) return;
    if (!isPureInlineValueElem(ctx, wrapper, wtag, cmd, alloc)) return;

    let same_attr = false;
    if (std.mem.eql(u8, wtag, "span")) {
        const ws = callGetAttributeLower(ctx, wrapper, "style", alloc);
        const ps = callGetAttributeLower(ctx, prev2, "style", alloc);
        if (ws != null && ps != null) {
            same_attr = std.mem.eql(u8, std.mem.trim(u8, ws.?, " \t\r\n;"), std.mem.trim(u8, ps.?, " \t\r\n;"));
        }
        if (ws != null) unsafe { alloc.free(ws.?); }
        if (ps != null) unsafe { alloc.free(ps.?); }
    } else if (std.mem.eql(u8, wtag, "font")) {
        const wa = callGetAttributeLower(ctx, wrapper, "face", alloc);
        const pa = callGetAttributeLower(ctx, prev2, "face", alloc);
        if (wa != null && pa != null) {
            same_attr = std.mem.eql(u8, wa.?, pa.?);
        }
        if (wa != null) unsafe { alloc.free(wa.?); }
        if (pa != null) unsafe { alloc.free(pa.?); }
    }
    if (!same_attr) return;

    const app_prev2 = getPropCStr(ctx, prev2, "appendChild");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, app_prev2);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, app_prev2) || !JS_IsFunction(ctx, rem_p)) return;

    let ma: [1]JSValue = [prev];
    const mr = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&ma[0])) };
    if (jsIsException(mr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, mr);

    let ch = getPropCStr(ctx, wrapper, "firstChild");
    while (jsIsObj(ch)) {
        const nch = getPropCStr(ctx, ch, "nextSibling");
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
        ch = nch;
    }
    JS_FreeValue(ctx, ch);
    let ra: [1]JSValue = [wrapper];
    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
}


fn nodeAlreadyHasInlineValue(ctx: *JSContext, node: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    if (std.mem.eql(u8, cmd, "fontname")) {
        if (cur := getNodeFontNameValue(ctx, node, alloc)) {
            defer unsafe { alloc.free(cur); }
            return std.ascii.eqlIgnoreCase(std.mem.trim(u8, cur, " \t\r\n"), std.mem.trim(u8, val, " \t\r\n"));
        }
        return false;
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        const cur_fs = getNodeFontSizeValue(ctx, node, alloc);
        return std.mem.eql(u8, cur_fs, val);
    }
    if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (cur := getNodeColorValue(ctx, node, is_bg, alloc)) {
            defer unsafe { alloc.free(cur); }
            return colorsMatchCss(cur, val);
        }
        return false;
    }
    return false;
}


fn ancestorMatchesInlineValue(ctx: *JSContext, elem: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem)) return false;
    const p = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (!jsIsObj(p) || getPropInt(ctx, p, "nodeType", 0) != 1) return false;
    return nodeAlreadyHasInlineValue(ctx, p, cmd, val, alloc);
}


fn elemHasOwnInlineValueProp(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem)) return false;
    if (std.mem.eql(u8, cmd, "fontname")) {
        if (std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "code") ||
            std.mem.eql(u8, tag, "kbd") || std.mem.eql(u8, tag, "samp") ||
            std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
            std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "xmp"))
        {
            return true;
        }
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        if (std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "small")) {
            return true;
        }
    }
    if (std.mem.eql(u8, tag, "font")) {
        if (std.mem.eql(u8, cmd, "fontname")) {
            if (v := callGetAttributeExact(ctx, elem, "face", alloc)) {
                const non_empty = v.len > 0;
                unsafe { alloc.free(v); }
                if (non_empty) return true;
            }
        } else if (std.mem.eql(u8, cmd, "forecolor")) {
            if (v := callGetAttributeExact(ctx, elem, "color", alloc)) {
                const non_empty = v.len > 0;
                unsafe { alloc.free(v); }
                if (non_empty) return true;
            }
        } else if (std.mem.eql(u8, cmd, "fontsize")) {
            if (v := callGetAttributeExact(ctx, elem, "size", alloc)) {
                const non_empty = v.len > 0;
                unsafe { alloc.free(v); }
                if (non_empty) return true;
            }
        }
    }
    const st_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (!jsIsObj(st_obj)) return false;
    const pv = if (std.mem.eql(u8, cmd, "fontname"))
        getPropCStr(ctx, st_obj, "fontFamily")
    else if (std.mem.eql(u8, cmd, "fontsize"))
        getPropCStr(ctx, st_obj, "fontSize")
    else if (std.mem.eql(u8, cmd, "forecolor"))
        getPropCStr(ctx, st_obj, "color")
    else
        getPropCStr(ctx, st_obj, "backgroundColor");
    defer JS_FreeValue(ctx, pv);
    if (jsToBool(ctx, pv)) {
        if (s := valueToSlice(ctx, pv, alloc)) {
            const trimmed = std.mem.trim(u8, s, " \t\r\n");
            const has_val = trimmed.len > 0;
            unsafe { alloc.free(s); }
            if (has_val) return true;
        }
    }
    return false;
}


fn promoteInlineValueWrapTarget(ctx: *JSContext, start_node: JSValue, host: JSValue, cmd: []const u8, selected_opt: (*const ManagedVec<JSValue>)?, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, start_node);
    let steps: usize = 0;
    while (steps < 64) : (steps += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p) || getPropInt(ctx, p, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (jsIsObj(host) && jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (!isNodeEditable(ctx, p) || isBlockNodeForEditing(ctx, p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const ptag = getNodeTagLower(ctx, p, alloc);
        const is_void_or_atomic = std.mem.eql(u8, ptag, "br") || std.mem.eql(u8, ptag, "img") ||
            std.mem.eql(u8, ptag, "hr") || std.mem.eql(u8, ptag, "input") ||
            std.mem.eql(u8, ptag, "textarea") || std.mem.eql(u8, ptag, "select") ||
            std.mem.eql(u8, ptag, "button") || (std.mem.eql(u8, ptag, "a") && std.mem.eql(u8, cmd, "forecolor"));
        const is_pure = isPureInlineValueElem(ctx, p, ptag, cmd, alloc);
        const has_own = elemHasOwnInlineValueProp(ctx, p, ptag, cmd, alloc);
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (is_void_or_atomic || is_pure || has_own) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (sel_list := selected_opt) {
            if (subtreeHasUnselectedEditableText(ctx, p, sel_list)) {
                JS_FreeValue(ctx, p);
                break;
            }
        } else {
            const pfc = getPropCStr(ctx, p, "firstChild");
            const plc = getPropCStr(ctx, p, "lastChild");
            const is_sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, cur) && jsStrictEq(plc, cur);
            JS_FreeValue(ctx, pfc);
            JS_FreeValue(ctx, plc);
            if (!is_sole) {
                JS_FreeValue(ctx, p);
                break;
            }
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}


fn cssFontSizeKeywordToLegacyCode(raw: []const u8): u8 {
    const t = std.mem.trim(u8, raw, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "x-small")) return 1;
    if (std.ascii.eqlIgnoreCase(t, "small")) return 2;
    if (std.ascii.eqlIgnoreCase(t, "medium")) return 3;
    if (std.ascii.eqlIgnoreCase(t, "large")) return 4;
    if (std.ascii.eqlIgnoreCase(t, "x-large")) return 5;
    if (std.ascii.eqlIgnoreCase(t, "xx-large")) return 6;
    return 0;
}


fn createFontSizeCloneElem(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, is_font_tag: bool, font_size_attr: []const u8, style_fs: []const u8, style_with_css: bool): JSValue {
    let use_font = false;
    let font_code_str: []const u8 = "";
    let span_fs_val: []const u8 = "";
    if (is_font_tag) {
        const fc_code = parseFontSizeExecValue(font_size_attr);
        const kw = legacyFontSizeCodeToCssKeyword(fc_code);
        if (style_with_css && kw.len > 0) {
            span_fs_val = kw;
        } else {
            use_font = true;
            font_code_str = legacyFontSizeCodeToStr(fc_code);
        }
    } else {
        const t = std.mem.trim(u8, style_fs, " \t\r\n");
        const kw_code = cssFontSizeKeywordToLegacyCode(t);
        if (!style_with_css && kw_code >= 1 && kw_code <= 6) {
            use_font = true;
            font_code_str = legacyFontSizeCodeToStr(kw_code);
        } else {
            span_fs_val = t;
        }
    }
    const tag_s: []const u8 = if (use_font) "font" else "span";
    const tj = jsNewString(ctx, tag_s);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsUndefined();
    }
    if (use_font) {
        callSetAttribute(ctx, el, "size", font_code_str);
    } else {
        const st_o = getPropCStr(ctx, el, "style");
        if (jsIsObj(st_o)) {
            unsafe { * = JS_SetPropertyStr(ctx, st_o, "fontSize", jsNewString(ctx, span_fs_val)); }
        }
        JS_FreeValue(ctx, st_o);
    }
    return el;
}


fn tryPushDownFontSizeToDefault(
    ctx: *JSContext,
    doc: JSValue,
    range: JSValue,
    ce_fn: JSValue,
    ct_fn: JSValue,
    sc: JSValue,
    so: i32,
    eo: i32,
    style_with_css: bool,
    alloc: std.mem.Allocator,
): bool {
    const parent = getPropCStr(ctx, sc, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return false;
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (jsIsObj(host)) {
        const host_fs = getNodeFontSizeValue(ctx, host, alloc);
        if (!std.mem.eql(u8, host_fs, "3")) return false;
    }

    let has_fs_anc = false;
    let seen_non_fs = false;
    let chk = JS_DupValue(ctx, parent);
    while (jsIsObj(chk) && (!jsIsObj(host) || !jsStrictEq(chk, host)) && getPropInt(ctx, chk, "nodeType", 0) == 1) {
        const ctag = getNodeTagLower(ctx, chk, alloc);
        const is_big_or_small = std.mem.eql(u8, ctag, "big") || std.mem.eql(u8, ctag, "small");
        const own_fs = !is_big_or_small && elemHasOwnInlineValueProp(ctx, chk, ctag, "fontsize", alloc);
        if (ctag.len > 0) unsafe { alloc.free(ctag); }
        if (is_big_or_small) {
            JS_FreeValue(ctx, chk);
            return false;
        }
        if (own_fs) {
            if (seen_non_fs) {
                JS_FreeValue(ctx, chk);
                return false;
            }
            has_fs_anc = true;
        } else {
            seen_non_fs = true;
        }
        const nchk = getPropCStr(ctx, chk, "parentNode");
        JS_FreeValue(ctx, chk);
        chk = nchk;
    }
    JS_FreeValue(ctx, chk);
    if (!has_fs_anc) return false;

    const data_v = getPropCStr(ctx, sc, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

    const flen = utf16LenOfUtf8(full_s);
    const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
    const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
    if (c_eo <= c_so) return false;

    const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
    const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
    const before = full_s[0..u_so];
    const selected = full_s[u_so..u_eo];
    const after = full_s[u_eo..full_s.len];

    let mid = JS_DupValue(ctx, sc);
    if (before.len > 0 || after.len > 0) {
        const ins_fn = getPropCStr(ctx, parent, "insertBefore");
        const rem_fn = getPropCStr(ctx, parent, "removeChild");
        if (!JS_IsFunction(ctx, ct_fn) || !JS_IsFunction(ctx, ins_fn) || !JS_IsFunction(ctx, rem_fn)) {
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
            JS_FreeValue(ctx, mid);
            return false;
        }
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
        const mj = jsNewString(ctx, selected);
        let ma: [1]JSValue = [mj];
        const mn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ma[0])) };
        JS_FreeValue(ctx, mj);
        if (!jsIsException(mn)) {
            let ia2: [2]JSValue = [mn, sc];
            const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
            if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
            JS_FreeValue(ctx, mid);
            mid = mn;
        } else {
            * = JS_GetException(ctx);
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
            JS_FreeValue(ctx, mid);
            return false;
        }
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
        let ra: [1]JSValue = [sc];
        const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, ins_fn);
        JS_FreeValue(ctx, rem_fn);
    }
    defer JS_FreeValue(ctx, mid);

    let to_unwrap = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer freeJSValueList(ctx, &to_unwrap);
    let branch = JS_DupValue(ctx, mid);
    let anc = getPropCStr(ctx, branch, "parentNode");
    let steps: usize = 0;
    while (jsIsObj(anc) && (!jsIsObj(host) || !jsStrictEq(anc, host)) && getPropInt(ctx, anc, "nodeType", 0) == 1 && steps < 64) : (steps += 1) {
        const next_anc = getPropCStr(ctx, anc, "parentNode");
        const atag = getNodeTagLower(ctx, anc, alloc);
        const own_fs = elemHasOwnInlineValueProp(ctx, anc, atag, "fontsize", alloc);
        if (own_fs) {
            const is_font_tag = std.mem.eql(u8, atag, "font");
            let font_sz_attr: []u8 = [];
            let style_fs_val: []u8 = [];
            defer if (font_sz_attr.len > 0) unsafe { alloc.free(font_sz_attr); }
            defer if (style_fs_val.len > 0) unsafe { alloc.free(style_fs_val); }
            if (is_font_tag) {
                if (sv := callGetAttributeExact(ctx, anc, "size", alloc)) font_sz_attr = sv;
            } else {
                const st_o = getPropCStr(ctx, anc, "style");
                if (jsIsObj(st_o)) {
                    const fsv = getPropCStr(ctx, st_o, "fontSize");
                    if (jsToBool(ctx, fsv)) {
                        if (sv := valueToSlice(ctx, fsv, alloc)) style_fs_val = sv;
                    }
                    JS_FreeValue(ctx, fsv);
                }
                JS_FreeValue(ctx, st_o);
            }
            const should_wrap = if (is_font_tag) (font_sz_attr.len > 0) else (style_fs_val.len > 0);
            if (should_wrap) {
                let kids = ManagedVec<JSValue>.init(std.heap.c_allocator);
                collectNodeChildren(ctx, anc, &kids);
                const ins_a = getPropCStr(ctx, anc, "insertBefore");
                if (JS_IsFunction(ctx, ins_a)) {
                    let ki: usize = 0;
                    while (ki < kids.items.len) : (ki += 1) {
                        const ch = kids.items[ki];
                        if (jsStrictEq(ch, branch)) continue;
                        const wrap_el = createFontSizeCloneElem(ctx, doc, ce_fn, is_font_tag, font_sz_attr, style_fs_val, style_with_css);
                        if (jsIsObj(wrap_el)) {
                            let ia_w: [2]JSValue = [wrap_el, ch];
                            const ir_w = unsafe { JS_Call(ctx, ins_a, anc, 2, @ptrCast(&ia_w[0])) };
                            if (jsIsException(ir_w)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_w);
                            const app_w = getPropCStr(ctx, wrap_el, "appendChild");
                            if (JS_IsFunction(ctx, app_w)) {
                                let aa_w: [1]JSValue = [ch];
                                const ar_w = unsafe { JS_Call(ctx, app_w, wrap_el, 1, @ptrCast(&aa_w[0])) };
                                if (jsIsException(ar_w)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_w);
                            }
                            JS_FreeValue(ctx, app_w);
                            JS_FreeValue(ctx, wrap_el);
                        }
                    }
                }
                JS_FreeValue(ctx, ins_a);
                freeJSValueList(ctx, &kids);
                if (is_font_tag) {
                    callRemoveAttribute(ctx, anc, "size");
                    if (elemAttrCount(ctx, anc) == 0) {
                        to_unwrap.push(JS_DupValue(ctx, anc)) catch {};
                    }
                } else {
                    clearFontSizeFromStyleElem(ctx, anc, alloc);
                    if (std.mem.eql(u8, atag, "span") && elemAttrCount(ctx, anc) == 0) {
                        to_unwrap.push(JS_DupValue(ctx, anc)) catch {};
                    }
                }
            }
        }
        if (atag.len > 0) unsafe { alloc.free(atag); }
        JS_FreeValue(ctx, branch);
        branch = anc;
        anc = next_anc;
    }
    JS_FreeValue(ctx, branch);
    JS_FreeValue(ctx, anc);
    let ui: usize = 0;
    while (ui < to_unwrap.items.len) : (ui += 1) {
        unwrapPreservingChildren(ctx, to_unwrap.items[ui]);
    }
    setRangeEndpoints(ctx, range, mid, 0, mid, utf16LenOfUtf8(selected));
    return true;
}


pub fn applyInlineValueStyle(ctx: *JSContext, doc: JSValue, range: JSValue, cmd: []const u8, raw_val: []const u8, style_with_css: bool): bool {
    if (raw_val.len == 0) return false;
    const alloc = std.heap.c_allocator;
    const is_fontsize = std.mem.eql(u8, cmd, "fontsize");
    const fs_code: u8 = if (is_fontsize) parseFontSizeExecValue(raw_val) else 0;
    if (is_fontsize && fs_code == 0) return false;
    const val: []const u8 = if (is_fontsize) legacyFontSizeCodeToStr(fs_code) else raw_val;
    const fs_css_val: []const u8 = if (is_fontsize) legacyFontSizeCodeToCssKeyword(fs_code) else "";
    const is_color_cmd = std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    let css_color_norm: []u8 = [];
    defer if (css_color_norm.len > 0) unsafe { alloc.free(css_color_norm); }
    if (is_color_cmd) {
        const parsed = parseCssColorRgba(val) orelse return true;
        css_color_norm = formatCssColorRgba(&parsed, alloc);
    }
    const css_val: []const u8 = if (css_color_norm.len > 0) css_color_norm else val;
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

    const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    const is_fg_non_opaque = std.mem.eql(u8, cmd, "forecolor") && isNonOpaqueCssColor(val);
    const use_span = if (is_fontsize) (style_with_css && fs_code != 7) else (style_with_css || is_bg || is_fg_non_opaque);
    const wrap_tag: []const u8 = if (use_span) "span" else "font";

    // Helper closure-like logic: configure wrapper element
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && eo > so) {
        const parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, parent);
        // Skip wrapping if effective inline value already matches target
        // Exception: when sole child of pure <span style="..."> or <font ...>, convert/normalize to match styleWithCSS
        if (nodeAlreadyHasInlineValue(ctx, sc, cmd, val, alloc)) {
            if ((std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "forecolor") || is_fontsize) && jsIsObj(parent) && so == 0 && eo == getNodeTextLen(ctx, sc)) {
                const ptag_c = getNodeTagLower(ctx, parent, alloc);
                const is_pure_span = std.mem.eql(u8, ptag_c, "span") && isPureInlineValueElem(ctx, parent, ptag_c, cmd, alloc);
                const is_pure_font = std.mem.eql(u8, ptag_c, "font") && isPureInlineValueElem(ctx, parent, ptag_c, cmd, alloc);
                if (ptag_c.len > 0) unsafe { alloc.free(ptag_c); }
                if ((is_pure_span || is_pure_font) && !ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc)) {
                    const pfc_c = getPropCStr(ctx, parent, "firstChild");
                    const plc_c = getPropCStr(ctx, parent, "lastChild");
                    const sole_c = jsIsObj(pfc_c) && jsIsObj(plc_c) && jsStrictEq(pfc_c, plc_c);
                    JS_FreeValue(ctx, pfc_c);
                    JS_FreeValue(ctx, plc_c);
                    if (sole_c) {
                        if (!use_span && is_pure_font && (std.mem.eql(u8, cmd, "forecolor") || is_fontsize)) {
                            setFontAttrForCmd(ctx, parent, cmd, val, alloc);
                        } else if ((!use_span && is_pure_span) || (use_span && is_pure_font && (std.mem.eql(u8, cmd, "forecolor") || is_fontsize))) {
                            const grand_c = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, grand_c);
                            if (jsIsObj(grand_c)) {
                                const fj = jsNewString(ctx, wrap_tag);
                                let fa: [1]JSValue = [fj];
                                const new_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&fa[0])) };
                                JS_FreeValue(ctx, fj);
                                if (!jsIsException(new_el)) {
                                    if (use_span) {
                                        const st_c = getPropCStr(ctx, new_el, "style");
                                        if (jsIsObj(st_c)) {
                                            if (is_fontsize) {
                                                unsafe { * = JS_SetPropertyStr(ctx, st_c, "fontSize", jsNewString(ctx, fs_css_val)); }
                                            } else {
                                                unsafe { * = JS_SetPropertyStr(ctx, st_c, "color", jsNewString(ctx, css_val)); }
                                            }
                                        }
                                        JS_FreeValue(ctx, st_c);
                                    } else {
                                        setFontAttrForCmd(ctx, new_el, cmd, val, alloc);
                                    }
                                    const ins_g = getPropCStr(ctx, grand_c, "insertBefore");
                                    const app_f = getPropCStr(ctx, new_el, "appendChild");
                                    const rem_g = getPropCStr(ctx, grand_c, "removeChild");
                                    if (JS_IsFunction(ctx, ins_g) && JS_IsFunction(ctx, app_f) && JS_IsFunction(ctx, rem_g)) {
                                        let ia: [2]JSValue = [new_el, parent];
                                        const ir = unsafe { JS_Call(ctx, ins_g, grand_c, 2, @ptrCast(&ia[0])) };
                                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                        let aa: [1]JSValue = [sc];
                                        const ar = unsafe { JS_Call(ctx, app_f, new_el, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                        let ra: [1]JSValue = [parent];
                                        const rr = unsafe { JS_Call(ctx, rem_g, grand_c, 1, @ptrCast(&ra[0])) };
                                        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                        setRangeEndpoints(ctx, range, sc, 0, sc, eo);
                                    }
                                    JS_FreeValue(ctx, ins_g);
                                    JS_FreeValue(ctx, app_f);
                                    JS_FreeValue(ctx, rem_g);
                                    JS_FreeValue(ctx, new_el);
                                } else {
                                    * = JS_GetException(ctx);
                                }
                            }
                        }
                    }
                }
            }
            return true;
        }
        if (is_fontsize && fs_code == 3) {
            if (tryPushDownFontSizeToDefault(ctx, doc, range, ce_fn, ct_fn, sc, so, eo, style_with_css, alloc)) {
                return true;
            }
        }
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

        const flen = utf16LenOfUtf8(full_s);
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
        if (c_eo > c_so && jsIsObj(parent)) {
            // If entire text node is sole child of a pure inline value wrapper whose ancestor already matches val, unwrap it!
            if (c_so == 0 && c_eo == flen) {
                const ptag_a = getNodeTagLower(ctx, parent, alloc);
                const is_pure_p = isPureInlineValueElem(ctx, parent, ptag_a, cmd, alloc);
                if (ptag_a.len > 0) unsafe { alloc.free(ptag_a); }
                if (is_pure_p && ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc)) {
                    let grand_mismatch = false;
                    if (std.mem.eql(u8, cmd, "forecolor")) {
                        const gp_a = getPropCStr(ctx, parent, "parentNode");
                        if (jsIsObj(gp_a) && getPropInt(ctx, gp_a, "nodeType", 0) == 1) {
                            const gtag_a = getNodeTagLower(ctx, gp_a, alloc);
                            if (isPureInlineValueElem(ctx, gp_a, gtag_a, cmd, alloc) && std.mem.eql(u8, gtag_a, "font") && !std.mem.eql(u8, gtag_a, wrap_tag)) {
                                grand_mismatch = true;
                            } else if (!use_span && std.mem.eql(u8, gtag_a, "span") && isPureInlineValueElem(ctx, gp_a, gtag_a, cmd, alloc)) {
                                if (gp_col := extractStyleAttrPropLower(ctx, gp_a, "color", alloc)) {
                                    const is_named_col = gp_col.len > 0 && gp_col[0] != '#' && !std.mem.startsWith(u8, gp_col, "rgb");
                                    unsafe { alloc.free(gp_col); }
                                    if (is_named_col) {
                                        grand_mismatch = true;
                                    }
                                }
                            }
                            if (gtag_a.len > 0) unsafe { alloc.free(gtag_a); }
                        }
                        JS_FreeValue(ctx, gp_a);
                    }
                    const pfc_a = getPropCStr(ctx, parent, "firstChild");
                    const plc_a = getPropCStr(ctx, parent, "lastChild");
                    const sole_a = jsIsObj(pfc_a) && jsIsObj(plc_a) && jsStrictEq(pfc_a, plc_a);
                    JS_FreeValue(ctx, pfc_a);
                    JS_FreeValue(ctx, plc_a);
                    if (sole_a && !grand_mismatch) {
                        unwrapPreservingChildren(ctx, parent);
                        return true;
                    }
                }
            }
            // If entire text node is sole child of an existing <font> and !use_span, update attribute in place
            if (!use_span && c_so == 0 && c_eo == flen) {
                const ptag = getNodeTagLower(ctx, parent, alloc);
                const is_font_p = std.mem.eql(u8, ptag, "font");
                if (ptag.len > 0) unsafe { alloc.free(ptag); }
                if (is_font_p) {
                    const pfc = getPropCStr(ctx, parent, "firstChild");
                    const plc = getPropCStr(ctx, parent, "lastChild");
                    const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                    JS_FreeValue(ctx, pfc);
                    JS_FreeValue(ctx, plc);
                    if (sole) {
                        setFontAttrForCmd(ctx, parent, cmd, val, alloc);
                        return true;
                    }
                }
            }
            // If entire text node is sole child of a styled <font> or <span> for hilitecolor/backcolor, set backgroundColor in place
            if (is_bg && c_so == 0 && c_eo == flen) {
                const host_bg = getEditingHost(ctx, sc);
                defer JS_FreeValue(ctx, host_bg);
                if (!jsIsObj(host_bg) || !jsStrictEq(parent, host_bg)) {
                    const ptag_bg = getNodeTagLower(ctx, parent, alloc);
                    const is_span_or_font = std.mem.eql(u8, ptag_bg, "span") || std.mem.eql(u8, ptag_bg, "font");
                    const has_own_bg = elemHasOwnInlineValueProp(ctx, parent, ptag_bg, cmd, alloc);
                    if (ptag_bg.len > 0) unsafe { alloc.free(ptag_bg); }
                    if (is_span_or_font && !has_own_bg && elemAttrCount(ctx, parent) > 0) {
                        const pfc_bg = getPropCStr(ctx, parent, "firstChild");
                        const plc_bg = getPropCStr(ctx, parent, "lastChild");
                        const sole_bg = jsIsObj(pfc_bg) && jsIsObj(plc_bg) && jsStrictEq(pfc_bg, plc_bg);
                        JS_FreeValue(ctx, pfc_bg);
                        JS_FreeValue(ctx, plc_bg);
                        if (sole_bg) {
                            const st_bg = getPropCStr(ctx, parent, "style");
                            if (jsIsObj(st_bg)) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_bg, "backgroundColor", jsNewString(ctx, css_val)); }
                                JS_FreeValue(ctx, st_bg);
                                return true;
                            }
                            JS_FreeValue(ctx, st_bg);
                        }
                    }
                }
            }
            if (c_so == 0 && c_eo == flen) {
                const host_s = getEditingHost(ctx, sc);
                defer JS_FreeValue(ctx, host_s);
                const wrap_target = promoteInlineValueWrapTarget(ctx, sc, host_s, cmd, null, alloc);
                defer JS_FreeValue(ctx, wrap_target);
                if (!jsStrictEq(wrap_target, sc)) {
                    const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
                    defer JS_FreeValue(ctx, wt_parent);
                    if (jsIsObj(wt_parent)) {
                        const tj = jsNewString(ctx, wrap_tag);
                        let ca: [1]JSValue = [tj];
                        const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                        JS_FreeValue(ctx, tj);
                        if (!jsIsException(wrapper)) {
                            defer JS_FreeValue(ctx, wrapper);
                            if (use_span) {
                                const st_obj = getPropCStr(ctx, wrapper, "style");
                                if (jsIsObj(st_obj)) {
                                    if (std.mem.eql(u8, cmd, "fontname")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                                    } else if (std.mem.eql(u8, cmd, "fontsize")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                                    } else {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                                    }
                                }
                                JS_FreeValue(ctx, st_obj);
                            } else {
                                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                            }
                            const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                            const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                            defer JS_FreeValue(ctx, ins_fn);
                            defer JS_FreeValue(ctx, app_fn);
                            if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                                let ia: [2]JSValue = [wrapper, wrap_target];
                                const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                let aa: [1]JSValue = [wrap_target];
                                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                            }
                            const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                            defer JS_FreeValue(ctx, next_sib);
                            splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
                            let kept_split_fc = false;
                            if (std.mem.eql(u8, cmd, "forecolor") && c_so == 0 && c_eo == flen && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                                const wp = getPropCStr(ctx, wrapper, "parentNode");
                                if (jsIsObj(wp) && getPropInt(ctx, wp, "nodeType", 0) == 1) {
                                    const wptag = getNodeTagLower(ctx, wp, alloc);
                                    const wp_is_pure = isPureInlineValueElem(ctx, wp, wptag, cmd, alloc);
                                    const wp_mismatch = wp_is_pure && !std.mem.eql(u8, wptag, wrap_tag);
                                    if (wptag.len > 0) unsafe { alloc.free(wptag); }
                                    if (wp_mismatch) {
                                        splitOutOfPureInlineValueParentImpl(ctx, doc, wrapper, cmd, val, false, alloc);
                                        kept_split_fc = true;
                                    }
                                }
                                JS_FreeValue(ctx, wp);
                            }
                            if (!kept_split_fc && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                                unwrapPreservingChildren(ctx, wrapper);
                            } else if (!kept_split_fc) {
                                mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
                                if (jsIsObj(next_sib)) mergeWithPrevInlineValueWrapper(ctx, next_sib, cmd, alloc);
                            }
                            setRangeEndpoints(ctx, range, sc, 0, sc, flen);
                            return true;
                        } else {
                            * = JS_GetException(ctx);
                        }
                    }
                }
            }
            const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
            const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
            const before = full_s[0..u_so];
            const selected = full_s[u_so..u_eo];
            const after = full_s[u_eo..full_s.len];

            const tj = jsNewString(ctx, wrap_tag);
            let ca: [1]JSValue = [tj];
            const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, tj);
            if (jsIsException(wrapper)) {
                * = JS_GetException(ctx);
                return false;
            }
            defer JS_FreeValue(ctx, wrapper);

            if (use_span) {
                const st_obj = getPropCStr(ctx, wrapper, "style");
                if (jsIsObj(st_obj)) {
                    if (std.mem.eql(u8, cmd, "fontname")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                    } else if (std.mem.eql(u8, cmd, "fontsize")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                    } else {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                    }
                }
                JS_FreeValue(ctx, st_obj);
            } else {
                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
            }
            unsafe { * = JS_SetPropertyStr(ctx, wrapper, "textContent", jsNewString(ctx, selected)); }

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
                let ia2: [2]JSValue = [wrapper, sc];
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
            const fc = getPropCStr(ctx, wrapper, "firstChild");
            defer JS_FreeValue(ctx, fc);
            splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
            if (is_fontsize && !use_span) {
                stripOrSplitSpanFontSize(ctx, doc, wrapper, alloc);
            }
            // If wrapper now sits inside an ancestor that already matches val, unwrap wrapper
            let kept_split_fc = false;
            if (std.mem.eql(u8, cmd, "forecolor") && c_so == 0 && c_eo == flen && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                const wp = getPropCStr(ctx, wrapper, "parentNode");
                if (jsIsObj(wp) && getPropInt(ctx, wp, "nodeType", 0) == 1) {
                    const wptag = getNodeTagLower(ctx, wp, alloc);
                    const wp_is_pure = isPureInlineValueElem(ctx, wp, wptag, cmd, alloc);
                    const wp_mismatch = wp_is_pure && !std.mem.eql(u8, wptag, wrap_tag);
                    if (wptag.len > 0) unsafe { alloc.free(wptag); }
                    if (wp_mismatch) {
                        splitOutOfPureInlineValueParentImpl(ctx, doc, wrapper, cmd, val, false, alloc);
                        kept_split_fc = true;
                    }
                }
                JS_FreeValue(ctx, wp);
            }
            if (!kept_split_fc && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                unwrapPreservingChildren(ctx, wrapper);
            } else if (!kept_split_fc) {
                mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
            }
            if (jsIsObj(fc)) {
                const ss_fn = getPropCStr(ctx, range, "setStart");
                const se_fn = getPropCStr(ctx, range, "setEnd");
                defer JS_FreeValue(ctx, ss_fn);
                defer JS_FreeValue(ctx, se_fn);
                if (JS_IsFunction(ctx, ss_fn)) {
                    let sa: [2]JSValue = [fc, jsInt(0)];
                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (JS_IsFunction(ctx, se_fn)) {
                    let ea: [2]JSValue = [fc, jsInt(utf16LenOfUtf8(selected))];
                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                }
            }
            return true;
        }
    }

    let texts = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let sel_nodes = ManagedVec<JSValue>.init(alloc);
    defer freeJSValueList(ctx, &sel_nodes);
    let was_split_arr = ManagedVec<bool>.init(alloc);
    defer was_split_arr.deinit();
    let first_sel_t = jsNull();
    let last_sel_t = jsNull();
    defer JS_FreeValue(ctx, first_sel_t);
    defer JS_FreeValue(ctx, last_sel_t);
    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const t = texts.items[ti];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
        if (is_fontsize && getPropInt(ctx, t, "nodeType", 0) == 1) {
            const btag = getNodeTagLower(ctx, t, alloc);
            const is_br = std.mem.eql(u8, btag, "br");
            if (btag.len > 0) unsafe { alloc.free(btag); }
            if (is_br) continue;
        }
        const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        const was_split = !jsStrictEq(sel_t, t);
        if (!jsIsObj(first_sel_t)) first_sel_t = JS_DupValue(ctx, sel_t);
        JS_FreeValue(ctx, last_sel_t);
        last_sel_t = JS_DupValue(ctx, sel_t);
        sel_nodes.push(sel_t) catch JS_FreeValue(ctx, sel_t);
        was_split_arr.push(was_split) catch {};
    }
    const host_m = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_m);
    let i: usize = 0;
    while (i < sel_nodes.items.len) : (i += 1) {
        const sel_t = sel_nodes.items[i];
        const was_split = if (i < was_split_arr.items.len) was_split_arr.items[i] else false;

        if (is_fontsize && nodeAlreadyHasInlineValue(ctx, sel_t, cmd, val, alloc)) {
            continue;
        }

        splitOutOfPureInlineValueParent(ctx, doc, sel_t, cmd, val, alloc);

        let skip_already_inline_val = false;
        if (std.mem.eql(u8, cmd, "forecolor")) {
            const p_chk = getPropCStr(ctx, sel_t, "parentNode");
            if (jsIsObj(p_chk) && getPropInt(ctx, p_chk, "nodeType", 0) == 1) {
                const ptag_chk = getNodeTagLower(ctx, p_chk, alloc);
                if (isPureInlineValueElem(ctx, p_chk, ptag_chk, cmd, alloc) && !std.mem.eql(u8, ptag_chk, wrap_tag)) {
                    skip_already_inline_val = true;
                }
                if (ptag_chk.len > 0) unsafe { alloc.free(ptag_chk); }
            }
            JS_FreeValue(ctx, p_chk);
        }
        if (!skip_already_inline_val && nodeAlreadyHasInlineValue(ctx, sel_t, cmd, val, alloc)) {
            continue;
        }

        const wrap_target = promoteInlineValueWrapTarget(ctx, sel_t, host_m, cmd, &sel_nodes, alloc);
        defer JS_FreeValue(ctx, wrap_target);
        const is_promoted = !jsStrictEq(wrap_target, sel_t);

        const t_parent = getPropCStr(ctx, wrap_target, "parentNode");
        if (jsIsObj(t_parent)) {
            let reused_font = false;
            if (!use_span && !was_split && !is_promoted) {
                const ptag = getNodeTagLower(ctx, t_parent, alloc);
                const is_font_p = std.mem.eql(u8, ptag, "font");
                if (ptag.len > 0) unsafe { alloc.free(ptag); }
                if (is_font_p) {
                    const pfc = getPropCStr(ctx, t_parent, "firstChild");
                    const plc = getPropCStr(ctx, t_parent, "lastChild");
                    const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                    JS_FreeValue(ctx, pfc);
                    JS_FreeValue(ctx, plc);
                    if (sole) {
                        setFontAttrForCmd(ctx, t_parent, cmd, val, alloc);
                        reused_font = true;
                    }
                }
            }
            if (!reused_font) {
                const tj = jsNewString(ctx, wrap_tag);
                let ca: [1]JSValue = [tj];
                const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, tj);
                if (!jsIsException(wrapper)) {
                    if (use_span) {
                        const st_obj = getPropCStr(ctx, wrapper, "style");
                        if (jsIsObj(st_obj)) {
                            if (std.mem.eql(u8, cmd, "fontname")) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                            } else if (std.mem.eql(u8, cmd, "fontsize")) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                            } else if (std.mem.eql(u8, cmd, "forecolor")) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                            } else {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                            }
                        }
                        JS_FreeValue(ctx, st_obj);
                    } else {
                        setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                    }
                    const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                    const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [wrapper, wrap_target];
                        const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let aa: [1]JSValue = [wrap_target];
                        const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    }
                    JS_FreeValue(ctx, ins_fn);
                    JS_FreeValue(ctx, app_fn);
                    splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
                    if (is_fontsize && !use_span) {
                        stripOrSplitSpanFontSize(ctx, doc, wrapper, alloc);
                    }
                    const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                    let kept_split_fc = false;
                    if (std.mem.eql(u8, cmd, "forecolor") && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                        const wp = getPropCStr(ctx, wrapper, "parentNode");
                        if (jsIsObj(wp) && getPropInt(ctx, wp, "nodeType", 0) == 1) {
                            const wptag = getNodeTagLower(ctx, wp, alloc);
                            const wp_is_pure = isPureInlineValueElem(ctx, wp, wptag, cmd, alloc);
                            const wp_mismatch = wp_is_pure && !std.mem.eql(u8, wptag, wrap_tag);
                            if (wptag.len > 0) unsafe { alloc.free(wptag); }
                            if (wp_mismatch) {
                                splitOutOfPureInlineValueParentImpl(ctx, doc, wrapper, cmd, val, false, alloc);
                                kept_split_fc = true;
                            }
                        }
                        JS_FreeValue(ctx, wp);
                    }
                    if (!kept_split_fc && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                        unwrapPreservingChildren(ctx, wrapper);
                    } else if (!kept_split_fc) {
                        mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
                        mergeInlineValueAcrossMonospace(ctx, wrapper, cmd, &sel_nodes, alloc);
                        if (jsIsObj(next_sib)) mergeWithPrevInlineValueWrapper(ctx, next_sib, cmd, alloc);
                    }
                    JS_FreeValue(ctx, next_sib);
                    JS_FreeValue(ctx, wrapper);
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
        JS_FreeValue(ctx, t_parent);
    }
    if (jsIsObj(first_sel_t) && jsIsObj(last_sel_t)) {
        setRangeAroundSelectedNodes(ctx, range, first_sel_t, last_sel_t);
    }
    return true;
}


fn isInsideDefaultBlueLink(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        let has_explicit_color = false;
        if (trimmed := getElemInlineStyleColor(ctx, cur, false, true, alloc)) {
            if (!std.mem.eql(u8, trimmed, "currentcolor") && !std.mem.eql(u8, trimmed, "inherit")) {
                has_explicit_color = true;
            }
            unsafe { alloc.free(trimmed); }
        }
        if (has_explicit_color) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (fc := callGetAttributeLower(ctx, cur, "color", alloc)) {
                const non_empty = fc.len > 0;
                unsafe { alloc.free(fc); }
                if (non_empty) {
                    if (tag.len > 0) unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
        } else if (std.mem.eql(u8, tag, "a")) {
            if (href := callGetAttributeExact(ctx, cur, "href", alloc)) {
                unsafe { alloc.free(href); }
                if (tag.len > 0) unsafe { alloc.free(tag); }
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }
        const next_p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn wrapNodeWithStyleOverride(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, style_with_css: bool) {
    if (!jsIsObj(node) || val.len == 0) return;
    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, cmd, "forecolor")) {
        if (parsed_fg := parseCssColorRgba(val)) {
            if (parsed_fg.r == 0 && parsed_fg.g == 0 && parsed_fg.b == 255 && parsed_fg.a == 1.0 &&
                isInsideDefaultBlueLink(ctx, node, alloc))
            {
                return;
            }
            if (cur_col := getNodeColorValue(ctx, node, false, alloc)) {
                const same_col = if (parsed_cur := parseCssColorRgba(cur_col))
                    (parsed_cur.r == parsed_fg.r && parsed_cur.g == parsed_fg.g && parsed_cur.b == parsed_fg.b && parsed_cur.a == parsed_fg.a)
                else
                    false;
                unsafe { alloc.free(cur_col); }
                if (same_col) return;
            }
        }
    }
    const parent = getPropCStr(ctx, node, "parentNode");
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, parent);
    defer JS_FreeValue(ctx, ce_fn);
    if (!jsIsObj(parent) || !JS_IsFunction(ctx, ce_fn)) return;

    const is_fs = std.mem.eql(u8, cmd, "fontsize");
    const fs_ov_code: u8 = if (is_fs) parseFontSizeExecValue(val) else 0;
    if (is_fs && fs_ov_code > 0 && fs_ov_code != 3) {
        const cur_fs_s = getNodeFontSizeValue(ctx, node, alloc);
        const cur_fs_code = parseFontSizeExecValue(cur_fs_s);
        if (cur_fs_code == fs_ov_code) return;
    }
    const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    const is_fg_non_opaque = std.mem.eql(u8, cmd, "forecolor") && isNonOpaqueCssColor(val);
    const use_span = if (is_fs) (style_with_css && fs_ov_code != 7) else (style_with_css || is_bg || is_fg_non_opaque);
    const wrap_tag: []const u8 = if (use_span) "span" else "font";

    // Merge multiple <font> attributes onto an existing sole-child <font> parent instead of nesting <font><font>
    if (!use_span && getPropInt(ctx, parent, "nodeType", 0) == 1) {
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const p_is_font = std.mem.eql(u8, ptag, "font");
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (p_is_font) {
            const pfc = getPropCStr(ctx, parent, "firstChild");
            const plc = getPropCStr(ctx, parent, "lastChild");
            const sole_child = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, node) && jsStrictEq(plc, node);
            JS_FreeValue(ctx, pfc);
            JS_FreeValue(ctx, plc);
            if (sole_child) {
                if (std.mem.eql(u8, cmd, "forecolor")) {
                    if (parsed := parseCssColorRgba(val)) {
                        const hex = formatCssColorHexLower(&parsed, alloc);
                        if (hex.len > 0) {
                            callSetAttribute(ctx, parent, "color", hex);
                            unsafe { alloc.free(hex); }
                            return;
                        }
                    }
                }
                setFontAttrForCmd(ctx, parent, cmd, val, alloc);
                return;
            }
        }
    }

    const tj = jsNewString(ctx, wrap_tag);
    let ca: [1]JSValue = [tj];
    const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(wrapper)) {
        * = JS_GetException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, wrapper);

    if (use_span) {
        const st_obj = getPropCStr(ctx, wrapper, "style");
        if (jsIsObj(st_obj)) {
            if (std.mem.eql(u8, cmd, "fontname")) {
                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
            } else if (std.mem.eql(u8, cmd, "fontsize")) {
                const fs_kw = if (fs_ov_code > 0) legacyFontSizeCodeToCssKeyword(fs_ov_code) else val;
                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_kw)); }
            } else if (std.mem.eql(u8, cmd, "forecolor")) {
                const norm = normalizeColorForCommand(val, alloc);
                if (norm.len > 0) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, norm)); }
                    unsafe { alloc.free(norm); }
                } else {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, val)); }
                }
            } else {
                const norm = normalizeColorForCommand(val, alloc);
                if (norm.len > 0) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, norm)); }
                    unsafe { alloc.free(norm); }
                } else {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, val)); }
                }
            }
        }
        JS_FreeValue(ctx, st_obj);
    } else {
        if (std.mem.eql(u8, cmd, "forecolor")) {
            if (parsed := parseCssColorRgba(val)) {
                const hex = formatCssColorHexLower(&parsed, alloc);
                if (hex.len > 0) {
                    callSetAttribute(ctx, wrapper, "color", hex);
                    unsafe { alloc.free(hex); }
                } else {
                    setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                }
            } else {
                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
            }
        } else {
            setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
        }
    }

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
    }
}


pub fn wrapNodeWithLinkOverride(ctx: *JSContext, doc: JSValue, node: JSValue, href_val: []const u8) {
    if (!jsIsObj(node) || href_val.len == 0) return;
    const parent = getPropCStr(ctx, node, "parentNode");
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, parent);
    defer JS_FreeValue(ctx, ce_fn);
    if (!jsIsObj(parent) || !JS_IsFunction(ctx, ce_fn)) return;

    const a_el = fbCreateElem(ctx, doc, ce_fn, "a");
    if (!jsIsObj(a_el)) {
        JS_FreeValue(ctx, a_el);
        return;
    }
    defer JS_FreeValue(ctx, a_el);
    callSetAttribute(ctx, a_el, "href", href_val);
    fbInsertBefore(ctx, parent, a_el, node);
    const app_fn = getPropCStr(ctx, a_el, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, app_fn)) {
        let aa: [1]JSValue = [node];
        const ar = unsafe { JS_Call(ctx, app_fn, a_el, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
}
