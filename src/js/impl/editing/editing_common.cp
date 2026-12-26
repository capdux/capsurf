// src/js/impl/editing/editing_common.cp
// W3C Editing common helpers: Range/Selection traversal, editability, CSS color (via cap:css), alignment/font/color queries

import {
    JSContext, JSValue, JS_Call, JS_DefinePropertyValueStr, JS_DupValue, JS_FreeCString,
    JS_FreeValue, JS_GetException, JS_GetGlobalObject, JS_GetPropertyUint32, JS_IsFunction,
    JS_NewObject, JS_PROP_CONFIGURABLE, JS_PROP_WRITABLE, JS_SetPropertyStr, JS_TAG_STRING,
    JS_ToCStringLen2, JS_ToFloat64, jsBool, jsInt, jsIsException, jsIsNull, jsIsUndefined,
    jsNewString, jsNull, jsToBool, jsUndefined,
} from "../../qjs_engine.cp";
import { ManagedVec } from "cap:col";
import { CssColor } from "cap:css";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";

pub fn isSupportedEditingCommand(cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "bold")) return true;
    if (std.mem.eql(u8, cmd, "italic")) return true;
    if (std.mem.eql(u8, cmd, "underline")) return true;
    if (std.mem.eql(u8, cmd, "strikethrough")) return true;
    if (std.mem.eql(u8, cmd, "subscript")) return true;
    if (std.mem.eql(u8, cmd, "superscript")) return true;
    if (std.mem.eql(u8, cmd, "justifycenter")) return true;
    if (std.mem.eql(u8, cmd, "justifyfull")) return true;
    if (std.mem.eql(u8, cmd, "justifyleft")) return true;
    if (std.mem.eql(u8, cmd, "justifyright")) return true;
    if (std.mem.eql(u8, cmd, "stylewithcss")) return true;
    if (std.mem.eql(u8, cmd, "usecss")) return true;
    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) return true;
    if (std.mem.eql(u8, cmd, "inserttext")) return true;
    if (std.mem.eql(u8, cmd, "inserthtml")) return true;
    if (std.mem.eql(u8, cmd, "insertlinebreak")) return true;
    if (std.mem.eql(u8, cmd, "insertparagraph")) return true;
    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) return true;
    if (std.mem.eql(u8, cmd, "insertimage")) return true;
    if (std.mem.eql(u8, cmd, "delete")) return true;
    if (std.mem.eql(u8, cmd, "forwarddelete")) return true;
    if (std.mem.eql(u8, cmd, "selectall")) return true;
    if (std.mem.eql(u8, cmd, "removeformat")) return true;
    if (std.mem.eql(u8, cmd, "outdent")) return true;
    if (std.mem.eql(u8, cmd, "indent")) return true;
    if (std.mem.eql(u8, cmd, "insertorderedlist")) return true;
    if (std.mem.eql(u8, cmd, "insertunorderedlist")) return true;
    if (std.mem.eql(u8, cmd, "unlink")) return true;
    if (std.mem.eql(u8, cmd, "createlink")) return true;
    if (std.mem.eql(u8, cmd, "formatblock")) return true;
    if (std.mem.eql(u8, cmd, "fontname")) return true;
    if (std.mem.eql(u8, cmd, "fontsize")) return true;
    if (std.mem.eql(u8, cmd, "forecolor")) return true;
    if (std.mem.eql(u8, cmd, "backcolor")) return true;
    if (std.mem.eql(u8, cmd, "hilitecolor")) return true;
    if (std.mem.eql(u8, cmd, "undo")) return true;
    if (std.mem.eql(u8, cmd, "redo")) return true;
    return false;
}


pub fn justifyTargetAlign(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "justifycenter")) return "center";
    if (std.mem.eql(u8, cmd, "justifyfull")) return "justify";
    if (std.mem.eql(u8, cmd, "justifyleft")) return "left";
    if (std.mem.eql(u8, cmd, "justifyright")) return "right";
    return "";
}


pub fn isJustifyCommand(cmd: []const u8): bool {
    return justifyTargetAlign(cmd).len > 0;
}


pub fn commandTagName(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "bold")) return "b";
    if (std.mem.eql(u8, cmd, "italic")) return "i";
    if (std.mem.eql(u8, cmd, "underline")) return "u";
    if (std.mem.eql(u8, cmd, "strikethrough")) return "strike";
    if (std.mem.eql(u8, cmd, "subscript")) return "sub";
    if (std.mem.eql(u8, cmd, "superscript")) return "sup";
    return "";
}


pub fn isStyleCommand(cmd: []const u8): bool {
    return std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough") ||
        std.mem.eql(u8, cmd, "subscript") ||
        std.mem.eql(u8, cmd, "superscript");
}


pub fn getEditingStateObj(ctx: *JSContext, doc_in: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = getDocForEditing(ctx, doc_in);
    defer JS_FreeValue(ctx, doc);

    if (jsIsObj(doc)) {
        const existing = getPropCStr(ctx, doc, "__capsurf_editing_state");
        if (jsIsObj(existing)) return existing;
        JS_FreeValue(ctx, existing);
    } else {
        const existing_g = getPropCStr(ctx, g, "__capsurf_editing_state");
        if (jsIsObj(existing_g)) return existing_g;
        JS_FreeValue(ctx, existing_g);
    }

    const st = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, "div"));
    }
    if (jsIsObj(doc)) {
        const def_res = unsafe { JS_DefinePropertyValueStr(ctx, doc, "__capsurf_editing_state", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
        if (def_res > 0) {
            const verify = getPropCStr(ctx, doc, "__capsurf_editing_state");
            const ok = jsIsObj(verify);
            JS_FreeValue(ctx, verify);
            if (ok) return st;
        } else if (def_res < 0) {
            JS_FreeValue(ctx, unsafe { JS_GetException(ctx) });
        }
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_editing_state", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return st;
}


pub fn isNodeEditable(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;

    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");

    while (jsIsObj(cur)) {
        const cur_nt = getPropInt(ctx, cur, "nodeType", 0);
        if (cur_nt == 1) {
            const get_attr = getPropCStr(ctx, cur, "getAttribute");
            const has_get_attr = JS_IsFunction(ctx, get_attr);
            if (has_get_attr) {
                const ce_key = jsNewString(ctx, "contenteditable");
                let args: [1]JSValue = [ce_key];
                const ce_val = unsafe { JS_Call(ctx, get_attr, cur, 1, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, ce_key);
                JS_FreeValue(ctx, get_attr);
                if (jsIsException(ce_val)) {
                    * = JS_GetException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ce_val);
                    if (!jsIsNull(ce_val) && !jsIsUndefined(ce_val)) {
                        if (s := valueToLowerSlice(ctx, ce_val, alloc)) {
                            defer unsafe { alloc.free(s); }
                            JS_FreeValue(ctx, cur);
                            return !std.mem.eql(u8, s, "false");
                        }
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
            } else {
                JS_FreeValue(ctx, get_attr);
            }
        }
        if (cur_nt == 9) {
            const dm = getPropCStr(ctx, cur, "designMode");
            if (!jsIsUndefined(dm) && !jsIsNull(dm) && !jsIsException(dm)) {
                if (s := valueToLowerSlice(ctx, dm, alloc)) {
                    const is_on = std.mem.eql(u8, s, "on");
                    unsafe { alloc.free(s); }
                    if (is_on) {
                        JS_FreeValue(ctx, dm);
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
            }
            JS_FreeValue(ctx, dm);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn getSelectionObj(ctx: *JSContext, doc: JSValue): JSValue {
    if (jsIsObj(doc)) {
        const get_sel = getPropCStr(ctx, doc, "getSelection");
        if (JS_IsFunction(ctx, get_sel)) {
            let dummy0: [1]JSValue = [jsUndefined()];
            const sel = unsafe { JS_Call(ctx, get_sel, doc, 0, @ptrCast(&dummy0[0])) };
            JS_FreeValue(ctx, get_sel);
            if (jsIsException(sel)) {
                * = JS_GetException(ctx);
                return jsNull();
            }
            return sel;
        }
        JS_FreeValue(ctx, get_sel);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const g_get_sel = getPropCStr(ctx, g, "getSelection");
    if (JS_IsFunction(ctx, g_get_sel)) {
        let dummy1: [1]JSValue = [jsUndefined()];
        const sel = unsafe { JS_Call(ctx, g_get_sel, g, 0, @ptrCast(&dummy1[0])) };
        JS_FreeValue(ctx, g_get_sel);
        if (jsIsException(sel)) {
            * = JS_GetException(ctx);
            return jsNull();
        }
        return sel;
    }
    JS_FreeValue(ctx, g_get_sel);
    return jsNull();
}


pub fn isNodeInShadowRoot(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 11) {
            const sr_host = getPropCStr(ctx, cur, "host");
            const has_host = jsIsObj(sr_host);
            JS_FreeValue(ctx, sr_host);
            if (has_host) {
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


fn findShadowEditableTarget(ctx: *JSContext, sr: JSValue): JSValue {
    if (!jsIsObj(sr)) return jsNull();
    const qs = getPropCStr(ctx, sr, "querySelector");
    if (JS_IsFunction(ctx, qs)) {
        const sel_s = jsNewString(ctx, "[contenteditable]");
        let a: [1]JSValue = [sel_s];
        const found = unsafe { JS_Call(ctx, qs, sr, 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, sel_s);
        JS_FreeValue(ctx, qs);
        if (jsIsException(found)) {
            * = JS_GetException(ctx);
        } else if (jsIsObj(found)) {
            if (isNodeEditable(ctx, found)) return found;
            JS_FreeValue(ctx, found);
        } else {
            JS_FreeValue(ctx, found);
        }
    } else {
        JS_FreeValue(ctx, qs);
    }
    const fc = getPropCStr(ctx, sr, "firstElementChild");
    if (jsIsObj(fc)) {
        if (isNodeEditable(ctx, fc)) return fc;
        JS_FreeValue(ctx, fc);
    } else {
        JS_FreeValue(ctx, fc);
    }
    return jsNull();
}


fn createRangeSelectingNodeContents(ctx: *JSContext, doc: JSValue, target: JSValue): JSValue {
    if (!jsIsObj(doc) || !jsIsObj(target)) return jsNull();
    const cr_fn = getPropCStr(ctx, doc, "createRange");
    defer JS_FreeValue(ctx, cr_fn);
    if (!JS_IsFunction(ctx, cr_fn)) return jsNull();
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, cr_fn, doc, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    if (!jsIsObj(r)) {
        JS_FreeValue(ctx, r);
        return jsNull();
    }
    const snc = getPropCStr(ctx, r, "selectNodeContents");
    defer JS_FreeValue(ctx, snc);
    if (JS_IsFunction(ctx, snc)) {
        let a: [1]JSValue = [target];
        const res = unsafe { JS_Call(ctx, snc, r, 1, @ptrCast(&a[0])) };
        if (jsIsException(res)) * = JS_GetException(ctx) else JS_FreeValue(ctx, res);
    }
    return r;
}


fn resolveShadowFallbackRange(ctx: *JSContext, doc_in: JSValue, base_range: JSValue): JSValue {
    const doc = getDocForEditing(ctx, doc_in);
    defer JS_FreeValue(ctx, doc);
    if (!jsIsObj(doc)) return base_range;

    let sr = jsNull();
    if (jsIsObj(base_range)) {
        const sc = getPropCStr(ctx, base_range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc)) {
            const sc_sr = getPropCStr(ctx, sc, "shadowRoot");
            if (jsIsObj(sc_sr)) {
                sr = sc_sr;
            } else {
                JS_FreeValue(ctx, sc_sr);
                // If base_range is already on an editable light-DOM node, keep it
                if (isNodeEditable(ctx, sc)) return base_range;
            }
        }
    }
    if (!jsIsObj(sr)) {
        const ae = getPropCStr(ctx, doc, "activeElement");
        if (jsIsObj(ae)) {
            const ae_sr = getPropCStr(ctx, ae, "shadowRoot");
            if (jsIsObj(ae_sr)) {
                sr = ae_sr;
            } else {
                JS_FreeValue(ctx, ae_sr);
            }
        }
        JS_FreeValue(ctx, ae);
    }
    if (!jsIsObj(sr)) {
        const body = getPropCStr(ctx, doc, "body");
        if (jsIsObj(body)) {
            let child = getPropCStr(ctx, body, "firstElementChild");
            let g: usize = 0;
            while (jsIsObj(child) && g < 32) : (g += 1) {
                const c_sr = getPropCStr(ctx, child, "shadowRoot");
                if (jsIsObj(c_sr)) {
                    sr = c_sr;
                    JS_FreeValue(ctx, child);
                    break;
                }
                JS_FreeValue(ctx, c_sr);
                const next = getPropCStr(ctx, child, "nextElementSibling");
                JS_FreeValue(ctx, child);
                child = next;
            }
            if (!jsIsObj(sr)) JS_FreeValue(ctx, child);
        }
        JS_FreeValue(ctx, body);
    }
    if (!jsIsObj(sr)) return base_range;
    defer JS_FreeValue(ctx, sr);

    const target = findShadowEditableTarget(ctx, sr);
    if (!jsIsObj(target)) {
        JS_FreeValue(ctx, target);
        return base_range;
    }
    defer JS_FreeValue(ctx, target);

    const new_r = createRangeSelectingNodeContents(ctx, doc, target);
    if (jsIsObj(new_r)) {
        JS_FreeValue(ctx, base_range);
        return new_r;
    }
    JS_FreeValue(ctx, new_r);
    return base_range;
}


pub fn getActiveEditingRange(ctx: *JSContext, doc: JSValue): JSValue {
    const sel = getSelectionObj(ctx, doc);
    defer JS_FreeValue(ctx, sel);
    if (!jsIsObj(sel)) return resolveShadowFallbackRange(ctx, doc, jsNull());
    const rc = getPropInt(ctx, sel, "rangeCount", 0);
    if (rc <= 0) return resolveShadowFallbackRange(ctx, doc, jsNull());
    const get_range = getPropCStr(ctx, sel, "getRangeAt");
    defer JS_FreeValue(ctx, get_range);
    if (!JS_IsFunction(ctx, get_range)) return resolveShadowFallbackRange(ctx, doc, jsNull());
    let args: [1]JSValue = [jsInt(0)];
    const r = unsafe { JS_Call(ctx, get_range, sel, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return resolveShadowFallbackRange(ctx, doc, jsNull());
    }
    return resolveShadowFallbackRange(ctx, doc, r);
}


pub fn getVerticalAlignState(ctx: *JSContext, node: JSValue): u8 {
    if (!jsIsObj(node)) return 0;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let has_sub = false;
    let has_sup = false;
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "sub")) {
            has_sub = true;
        } else if (std.mem.eql(u8, tag, "sup")) {
            has_sup = true;
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }
        if (has_sub && has_sup) {
            JS_FreeValue(ctx, cur);
            return 3;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    if (has_sub) return 1;
    if (has_sup) return 2;
    return 0;
}


pub fn isNodeInlineFontWeight600(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const style_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(style_obj)) {
                const fw = getPropCStr(ctx, style_obj, "fontWeight");
                if (jsToBool(ctx, fw)) {
                    if (s := valueToLowerSlice(ctx, fw, alloc)) {
                        const ts = std.mem.trim(u8, s, " \t\r\n");
                        const is_600 = std.mem.eql(u8, ts, "600");
                        const is_strong = std.mem.eql(u8, ts, "bold") ||
                            std.mem.eql(u8, ts, "bolder") ||
                            std.mem.eql(u8, ts, "700") ||
                            std.mem.eql(u8, ts, "800") ||
                            std.mem.eql(u8, ts, "900");
                        const is_norm = std.mem.eql(u8, ts, "normal") ||
                            std.mem.eql(u8, ts, "lighter");
                        let fval: f64 = 0.0;
                        const has_f = JS_ToFloat64(ctx, &fval, fw) == 0 && fval > 0.0;
                        unsafe { alloc.free(s); }
                        if (is_600 || (has_f && fval == 600.0)) {
                            JS_FreeValue(ctx, fw);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return true;
                        }
                        if (is_strong || is_norm || (has_f && fval != 600.0)) {
                            JS_FreeValue(ctx, fw);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return false;
                        }
                    }
                }
                JS_FreeValue(ctx, fw);
            }
            JS_FreeValue(ctx, style_obj);
            const tag_s = getNodeTagLower(ctx, cur, alloc);
            const is_b_tag = std.mem.eql(u8, tag_s, "b") || std.mem.eql(u8, tag_s, "strong") ||
                std.mem.eql(u8, tag_s, "h1") || std.mem.eql(u8, tag_s, "h2") ||
                std.mem.eql(u8, tag_s, "h3") || std.mem.eql(u8, tag_s, "h4") ||
                std.mem.eql(u8, tag_s, "h5") || std.mem.eql(u8, tag_s, "h6") ||
                std.mem.eql(u8, tag_s, "th");
            if (tag_s.len > 0) unsafe { alloc.free(tag_s); }
            if (is_b_tag) {
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn isNodeObliqueFontStyle(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const style_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(style_obj)) {
                const fs = getPropCStr(ctx, style_obj, "fontStyle");
                if (jsToBool(ctx, fs)) {
                    if (s := valueToLowerSlice(ctx, fs, alloc)) {
                        const is_obl = std.mem.eql(u8, s, "oblique");
                        const is_it = std.mem.eql(u8, s, "italic");
                        const is_norm = std.mem.eql(u8, s, "normal");
                        unsafe { alloc.free(s); }
                        if (is_obl) {
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return true;
                        }
                        if (is_it || is_norm) {
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return false;
                        }
                    }
                }
                JS_FreeValue(ctx, fs);
            }
            JS_FreeValue(ctx, style_obj);
            const tag_s = getNodeTagLower(ctx, cur, alloc);
            const is_it_tag = std.mem.eql(u8, tag_s, "i") || std.mem.eql(u8, tag_s, "em") ||
                std.mem.eql(u8, tag_s, "cite") || std.mem.eql(u8, tag_s, "dfn") ||
                std.mem.eql(u8, tag_s, "var") || std.mem.eql(u8, tag_s, "address");
            if (tag_s.len > 0) unsafe { alloc.free(tag_s); }
            if (is_it_tag) {
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


pub fn isNodeStyledForCommand(ctx: *JSContext, node: JSValue, cmd: []const u8): bool {
    if (!jsIsObj(node)) return false;
    if (std.mem.eql(u8, cmd, "subscript")) {
        return getVerticalAlignState(ctx, node) == 1;
    }
    if (std.mem.eql(u8, cmd, "superscript")) {
        return getVerticalAlignState(ctx, node) == 2;
    }
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");

    while (jsIsObj(cur)) {
        const cur_nt = getPropInt(ctx, cur, "nodeType", 0);
        if (cur_nt != 1) break;

        let tag_s: []u8 = [];
        const ln = getPropCStr(ctx, cur, "localName");
        if (jsToBool(ctx, ln)) {
            if (s := valueToLowerSlice(ctx, ln, alloc)) tag_s = s;
        } else {
            const tn = getPropCStr(ctx, cur, "tagName");
            if (jsToBool(ctx, tn)) {
                if (s := valueToLowerSlice(ctx, tn, alloc)) tag_s = s;
            }
            JS_FreeValue(ctx, tn);
        }
        JS_FreeValue(ctx, ln);

        const style_obj = getPropCStr(ctx, cur, "style");

        let matched = false;
        let explicit_false = false;
        if (std.mem.eql(u8, cmd, "bold")) {
            if (jsIsObj(style_obj)) {
                const fw = getPropCStr(ctx, style_obj, "fontWeight");
                if (jsToBool(ctx, fw)) {
                    if (s := valueToLowerSlice(ctx, fw, alloc)) {
                        if (std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "bolder")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "lighter")) {
                            explicit_false = true;
                        } else {
                            let fval: f64 = 0.0;
                            if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval > 0.0) {
                                if (fval >= 600.0) {
                                    matched = true;
                                } else {
                                    explicit_false = true;
                                }
                            }
                        }
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, fw);
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "b") || std.mem.eql(u8, tag_s, "strong") ||
                    std.mem.eql(u8, tag_s, "h1") || std.mem.eql(u8, tag_s, "h2") ||
                    std.mem.eql(u8, tag_s, "h3") || std.mem.eql(u8, tag_s, "h4") ||
                    std.mem.eql(u8, tag_s, "h5") || std.mem.eql(u8, tag_s, "h6") ||
                    std.mem.eql(u8, tag_s, "th"))
                {
                    matched = true;
                } else if (elemHasIdOrClass(ctx, cur, alloc)) {
                    if (cw := getComputedStyleProp(ctx, cur, "fontWeight", alloc)) {
                        defer unsafe { alloc.free(cw); }
                        const cur_b = isCssFontWeightBoldStr(cw);
                        const par_n = getPropCStr(ctx, cur, "parentNode");
                        defer JS_FreeValue(ctx, par_n);
                        let par_b = false;
                        if (jsIsObj(par_n) && getPropInt(ctx, par_n, "nodeType", 0) == 1) {
                            if (pw := getComputedStyleProp(ctx, par_n, "fontWeight", alloc)) {
                                par_b = isCssFontWeightBoldStr(pw);
                                unsafe { alloc.free(pw); }
                            }
                        }
                        if (cur_b != par_b) {
                            if (cur_b) matched = true else explicit_false = true;
                        }
                    }
                }
            }
        } else if (std.mem.eql(u8, cmd, "italic")) {
            if (jsIsObj(style_obj)) {
                const fs = getPropCStr(ctx, style_obj, "fontStyle");
                if (jsToBool(ctx, fs)) {
                    if (s := valueToLowerSlice(ctx, fs, alloc)) {
                        if (std.mem.eql(u8, s, "italic") || std.mem.eql(u8, s, "oblique")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "normal")) {
                            explicit_false = true;
                        }
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, fs);
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "i") || std.mem.eql(u8, tag_s, "em") ||
                    std.mem.eql(u8, tag_s, "cite") || std.mem.eql(u8, tag_s, "dfn") ||
                    std.mem.eql(u8, tag_s, "var") || std.mem.eql(u8, tag_s, "address"))
                {
                    matched = true;
                }
            }
        } else if (std.mem.eql(u8, cmd, "underline")) {
            let td_explicit_other = false;
            if (jsIsObj(style_obj)) {
                const td = getPropCStr(ctx, style_obj, "textDecoration");
                if (jsToBool(ctx, td)) {
                    if (s := valueToLowerSlice(ctx, td, alloc)) {
                        const tr = std.mem.trim(u8, s, " \t\r\n");
                        if (std.mem.indexOf(u8, tr, "underline") != null) {
                            matched = true;
                        } else if (std.mem.eql(u8, tr, "none")) {
                            explicit_false = true;
                        } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                            td_explicit_other = true;
                        }
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, td);
                if (!matched && !explicit_false && !td_explicit_other) {
                    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
                    if (jsToBool(ctx, tdl)) {
                        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                            const tr = std.mem.trim(u8, s, " \t\r\n");
                            if (std.mem.indexOf(u8, tr, "underline") != null) {
                                matched = true;
                            } else if (std.mem.eql(u8, tr, "none")) {
                                explicit_false = true;
                            } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                                td_explicit_other = true;
                            }
                            unsafe { alloc.free(s); }
                        }
                    }
                    JS_FreeValue(ctx, tdl);
                }
            }
            if (!matched && !explicit_false && !td_explicit_other) {
                if (std.mem.eql(u8, tag_s, "u") || std.mem.eql(u8, tag_s, "ins")) {
                    matched = true;
                } else if (std.mem.eql(u8, tag_s, "a")) {
                    if (href := callGetAttributeExact(ctx, cur, "href", alloc)) {
                        unsafe { alloc.free(href); }
                        matched = true;
                    }
                } else if (elemHasIdOrClass(ctx, cur, alloc)) {
                    if (ctd := getComputedStyleProp(ctx, cur, "textDecoration", alloc)) {
                        defer unsafe { alloc.free(ctd); }
                        if (std.mem.indexOf(u8, ctd, "underline") != null) {
                            matched = true;
                        }
                    }
                }
            }
        } else if (std.mem.eql(u8, cmd, "strikethrough")) {
            let td_explicit_other = false;
            if (jsIsObj(style_obj)) {
                const td = getPropCStr(ctx, style_obj, "textDecoration");
                if (jsToBool(ctx, td)) {
                    if (s := valueToLowerSlice(ctx, td, alloc)) {
                        const tr = std.mem.trim(u8, s, " \t\r\n");
                        if (std.mem.indexOf(u8, tr, "line-through") != null) {
                            matched = true;
                        } else if (std.mem.eql(u8, tr, "none")) {
                            explicit_false = true;
                        } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                            td_explicit_other = true;
                        }
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, td);
                if (!matched && !explicit_false && !td_explicit_other) {
                    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
                    if (jsToBool(ctx, tdl)) {
                        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                            const tr = std.mem.trim(u8, s, " \t\r\n");
                            if (std.mem.indexOf(u8, tr, "line-through") != null) {
                                matched = true;
                            } else if (std.mem.eql(u8, tr, "none")) {
                                explicit_false = true;
                            } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                                td_explicit_other = true;
                            }
                            unsafe { alloc.free(s); }
                        }
                    }
                    JS_FreeValue(ctx, tdl);
                }
            }
            if (!matched && !explicit_false && !td_explicit_other) {
                if (std.mem.eql(u8, tag_s, "s") || std.mem.eql(u8, tag_s, "strike") || std.mem.eql(u8, tag_s, "del")) {
                    matched = true;
                } else if (elemHasIdOrClass(ctx, cur, alloc)) {
                    if (ctd := getComputedStyleProp(ctx, cur, "textDecoration", alloc)) {
                        defer unsafe { alloc.free(ctd); }
                        if (std.mem.indexOf(u8, ctd, "line-through") != null) {
                            matched = true;
                        }
                    }
                }
            }
        } else if (std.mem.eql(u8, cmd, "subscript")) {
            if (std.mem.eql(u8, tag_s, "sub")) {
                matched = true;
            }
        } else if (std.mem.eql(u8, cmd, "superscript")) {
            if (std.mem.eql(u8, tag_s, "sup")) {
                matched = true;
            }
        }

        JS_FreeValue(ctx, style_obj);
        if (tag_s.len > 0) unsafe { alloc.free(tag_s); }

        if (matched) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (explicit_false) {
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


pub fn utf16LenOfUtf8(s: []const u8): i32 {
    let i: usize = 0;
    let u16_len: i32 = 0;
    while (i < s.len) {
        const b = s[i];
        if (b < 0x80) {
            i += 1;
            u16_len += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < s.len) {
            i += 2;
            u16_len += 1;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < s.len) {
            i += 3;
            u16_len += 1;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < s.len) {
            i += 4;
            u16_len += 2;
        } else {
            i += 1;
            u16_len += 1;
        }
    }
    return u16_len;
}


pub fn utf16OffsetToUtf8Byte(s: []const u8, utf16_off: i32): usize {
    if (utf16_off <= 0) return 0;
    let i: usize = 0;
    let u16_cur: i32 = 0;
    while (i < s.len && u16_cur < utf16_off) {
        const b = s[i];
        if (b < 0x80) {
            i += 1;
            u16_cur += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < s.len) {
            i += 2;
            u16_cur += 1;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < s.len) {
            i += 3;
            u16_cur += 1;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < s.len) {
            i += 4;
            u16_cur += 2;
        } else {
            i += 1;
            u16_cur += 1;
        }
    }
    return i;
}


pub fn utf8PrevCodepointStart(s: []const u8, byte_pos: usize): usize {
    if (byte_pos == 0) return 0;
    let p = byte_pos - 1;
    while (p > 0 && (s[p] & 0xC0) == 0x80) : (p -= 1) {}
    return p;
}


pub fn utf8NextCodepointEnd(s: []const u8, byte_pos: usize): usize {
    if (byte_pos >= s.len) return s.len;
    const b = s[byte_pos];
    if (b < 0x80) return byte_pos + 1;
    if ((b & 0xE0) == 0xC0 && byte_pos + 1 < s.len) return byte_pos + 2;
    if ((b & 0xF0) == 0xE0 && byte_pos + 2 < s.len) return byte_pos + 3;
    if ((b & 0xF8) == 0xF0 && byte_pos + 3 < s.len) return byte_pos + 4;
    return byte_pos + 1;
}


fn getJsStrLen(ctx: *JSContext, val: JSValue): i32 {
    if (val.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
        if (ptr != null) {
            const slice = unsafe { ptr.?[0..len] };
            const u16_len = utf16LenOfUtf8(slice);
            JS_FreeCString(ctx, ptr);
            return u16_len;
        }
    }
    return getPropInt(ctx, val, "length", 0);
}


pub fn getNodeTextLen(ctx: *JSContext, node: JSValue): i32 {
    const data_v = getPropCStr(ctx, node, "data");
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v) && jsToBool(ctx, data_v)) {
        const len_v = getJsStrLen(ctx, data_v);
        JS_FreeValue(ctx, data_v);
        return len_v;
    }
    JS_FreeValue(ctx, data_v);

    const tc_v = getPropCStr(ctx, node, "textContent");
    if (!jsIsUndefined(tc_v) && !jsIsNull(tc_v) && jsToBool(ctx, tc_v)) {
        const len_v = getJsStrLen(ctx, tc_v);
        JS_FreeValue(ctx, tc_v);
        return len_v;
    }
    JS_FreeValue(ctx, tc_v);
    return 0;
}


struct WalkCtx {
    sc: JSValue;
    ec: JSValue;
    so: i32;
    eo: i32;
    started: bool;
    done: bool;
    out: *ManagedVec<JSValue>;
}


pub fn collectNodeChildren(ctx: *JSContext, node: JSValue, kids: *ManagedVec<JSValue>) {
    const alloc = std.heap.c_allocator;
    const cn = getPropCStr(ctx, node, "childNodes");
    const cn_len = getPropInt(ctx, cn, "length", 0);
    if (jsIsObj(cn) && cn_len > 0) {
        let i: i32 = 0;
        while (i < cn_len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(i)));
            kids.push(ch) catch JS_FreeValue(ctx, ch);
        }
        JS_FreeValue(ctx, cn);
        return;
    }
    JS_FreeValue(ctx, cn);

    const uc = getPropCStr(ctx, node, "_children");
    const uc_len = getPropInt(ctx, uc, "length", 0);
    if (jsIsObj(uc) && uc_len > 0) {
        let i: i32 = 0;
        while (i < uc_len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, uc, @as(u32, @intCast(i)));
            kids.push(ch) catch JS_FreeValue(ctx, ch);
        }
        JS_FreeValue(ctx, uc);
        return;
    }
    JS_FreeValue(ctx, uc);

    let ch = getPropCStr(ctx, node, "firstChild");
    while (jsIsObj(ch)) {
        const next = getPropCStr(ctx, ch, "nextSibling");
        kids.push(ch) catch JS_FreeValue(ctx, ch);
        ch = next;
    }
    JS_FreeValue(ctx, ch);
}


fn walkRangeTextNodes(ctx: *JSContext, node: JSValue, w: *WalkCtx) {
    if (!jsIsObj(node) || w.done) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);

    if (jsStrictEq(node, w.sc) && nt == 3) {
        w.started = true;
        if (getNodeTextLen(ctx, node) > w.so) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        if (jsStrictEq(node, w.ec)) {
            w.done = true;
            return;
        }
        return;
    }
    if (jsStrictEq(node, w.ec) && nt == 3) {
        if (w.eo > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        w.done = true;
        return;
    }
    if (nt == 3) {
        if (w.started && getNodeTextLen(ctx, node) > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        return;
    }

    let kids = ManagedVec<JSValue>.init(alloc);
    defer {
        let k: usize = 0;
        while (k < kids.items.len) : (k += 1) {
            JS_FreeValue(ctx, kids.items[k]);
        }
        kids.deinit();
    }
    collectNodeChildren(ctx, node, &kids);

    if (kids.items.len == 0 && nt == 1 && w.started) {
        const tc_v = getPropCStr(ctx, node, "textContent");
        const tc_len = getJsStrLen(ctx, tc_v);
        JS_FreeValue(ctx, tc_v);
        if (tc_len > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        } else {
            const btag = getNodeTagLower(ctx, node, alloc);
            const is_br = std.mem.eql(u8, btag, "br");
            if (btag.len > 0) unsafe { alloc.free(btag); }
            if (is_br) {
                w.out.push(JS_DupValue(ctx, node)) catch {};
            }
        }
    }

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ii = @as(i32, @intCast(i));
        if (jsStrictEq(node, w.sc) && ii == w.so) w.started = true;
        if (jsStrictEq(node, w.ec) && ii == w.eo) {
            w.done = true;
            return;
        }
        walkRangeTextNodes(ctx, kids.items[i], w);
        if (w.done) return;
    }

    const klen = @as(i32, @intCast(kids.items.len));
    if (jsStrictEq(node, w.sc) && w.so >= klen) w.started = true;
    if (jsStrictEq(node, w.ec) && w.eo >= klen) w.done = true;
}


fn walkRangeAlignNodes(ctx: *JSContext, node: JSValue, w: *WalkCtx) {
    if (!jsIsObj(node) || w.done) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);

    if (jsStrictEq(node, w.sc) && nt == 3) {
        w.started = true;
        if (getNodeTextLen(ctx, node) > w.so) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        if (jsStrictEq(node, w.ec)) {
            w.done = true;
            return;
        }
        return;
    }
    if (jsStrictEq(node, w.ec) && nt == 3) {
        if (w.eo > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        w.done = true;
        return;
    }
    if (nt == 3) {
        if (w.started && getNodeTextLen(ctx, node) > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        }
        return;
    }

    let kids = ManagedVec<JSValue>.init(alloc);
    defer {
        let k: usize = 0;
        while (k < kids.items.len) : (k += 1) {
            JS_FreeValue(ctx, kids.items[k]);
        }
        kids.deinit();
    }
    collectNodeChildren(ctx, node, &kids);

    if (kids.items.len == 0 && nt == 1 && w.started) {
        const tc_v = getPropCStr(ctx, node, "textContent");
        const tc_len = getJsStrLen(ctx, tc_v);
        JS_FreeValue(ctx, tc_v);
        if (tc_len > 0) {
            w.out.push(JS_DupValue(ctx, node)) catch {};
        } else {
            const btag = getNodeTagLower(ctx, node, alloc);
            const is_align_leaf = std.mem.eql(u8, btag, "br") ||
                std.mem.eql(u8, btag, "img") ||
                std.mem.eql(u8, btag, "input") ||
                std.mem.eql(u8, btag, "iframe") ||
                std.mem.eql(u8, btag, "object") ||
                std.mem.eql(u8, btag, "hr");
            if (btag.len > 0) unsafe { alloc.free(btag); }
            if (is_align_leaf) {
                w.out.push(JS_DupValue(ctx, node)) catch {};
            }
        }
    }

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ii = @as(i32, @intCast(i));
        if (jsStrictEq(node, w.sc) && ii == w.so) w.started = true;
        if (jsStrictEq(node, w.ec) && ii == w.eo) {
            w.done = true;
            return;
        }
        walkRangeAlignNodes(ctx, kids.items[i], w);
        if (w.done) return;
    }

    const klen = @as(i32, @intCast(kids.items.len));
    if (jsStrictEq(node, w.sc) && w.so >= klen) w.started = true;
    if (jsStrictEq(node, w.ec) && w.eo >= klen) w.done = true;
}


pub fn collectRangeAlignNodes(ctx: *JSContext, range: JSValue, out: *ManagedVec<JSValue>) {
    if (!jsIsObj(range)) return;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && jsIsObj(sc) && getPropInt(ctx, sc, "nodeType", 0) == 3) {
        if (eo > so) {
            out.push(JS_DupValue(ctx, sc)) catch {};
        }
        return;
    }

    let ancestor = getPropCStr(ctx, range, "commonAncestorContainer");
    if (!jsIsObj(ancestor)) {
        JS_FreeValue(ctx, ancestor);
        ancestor = if (jsIsObj(sc)) getPropCStr(ctx, sc, "parentNode") else jsNull();
    }
    defer JS_FreeValue(ctx, ancestor);
    if (!jsIsObj(ancestor)) return;

    let w = WalkCtx{
        sc: sc,
        ec: ec,
        so: so,
        eo: eo,
        started: false,
        done: false,
        out: out,
    };
    walkRangeAlignNodes(ctx, ancestor, &w);
}


pub fn collectRangeTextNodes(ctx: *JSContext, range: JSValue, out: *ManagedVec<JSValue>) {
    if (!jsIsObj(range)) return;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && jsIsObj(sc) && getPropInt(ctx, sc, "nodeType", 0) == 3) {
        if (eo > so) {
            out.push(JS_DupValue(ctx, sc)) catch {};
        }
        return;
    }

    let ancestor = getPropCStr(ctx, range, "commonAncestorContainer");
    if (!jsIsObj(ancestor)) {
        JS_FreeValue(ctx, ancestor);
        ancestor = if (jsIsObj(sc)) getPropCStr(ctx, sc, "parentNode") else jsNull();
    }
    defer JS_FreeValue(ctx, ancestor);
    if (!jsIsObj(ancestor)) return;

    let w = WalkCtx{
        sc: sc,
        ec: ec,
        so: so,
        eo: eo,
        started: false,
        done: false,
        out: out,
    };
    walkRangeTextNodes(ctx, ancestor, &w);
}


pub fn freeJSValueList(ctx: *JSContext, list: *ManagedVec<JSValue>) {
    const alloc = std.heap.c_allocator;
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        JS_FreeValue(ctx, list.items[i]);
    }
    list.deinit();
    list.clearRetainingCapacity();
}


pub fn collectAnchorAncestors(ctx: *JSContext, node: JSValue, anchors: *ManagedVec<JSValue>) {
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            let is_a = false;
            const ln = getPropCStr(ctx, cur, "localName");
            if (jsToBool(ctx, ln)) {
                if (s := valueToLowerSlice(ctx, ln, alloc)) {
                    is_a = std.mem.eql(u8, s, "a");
                    unsafe { alloc.free(s); }
                }
            } else {
                const tn = getPropCStr(ctx, cur, "tagName");
                if (jsToBool(ctx, tn)) {
                    if (s := valueToLowerSlice(ctx, tn, alloc)) {
                        is_a = std.mem.eql(u8, s, "a");
                        unsafe { alloc.free(s); }
                    }
                }
                JS_FreeValue(ctx, tn);
            }
            JS_FreeValue(ctx, ln);

            if (is_a) {
                let dup = false;
                let k: usize = 0;
                while (k < anchors.items.len) : (k += 1) {
                    if (jsStrictEq(anchors.items[k], cur)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    anchors.push(JS_DupValue(ctx, cur)) catch {};
                }
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}


pub fn getNodeTagLower(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []u8 {
    let tag_s: []u8 = [];
    const ln = getPropCStr(ctx, node, "localName");
    if (jsToBool(ctx, ln)) {
        if (s := valueToLowerSlice(ctx, ln, alloc)) tag_s = s;
    } else {
        const tn = getPropCStr(ctx, node, "tagName");
        if (jsToBool(ctx, tn)) {
            if (s := valueToLowerSlice(ctx, tn, alloc)) tag_s = s;
        }
        JS_FreeValue(ctx, tn);
    }
    JS_FreeValue(ctx, ln);
    return tag_s;
}


pub fn extractStyleAttrPropLower(ctx: *JSContext, elem: JSValue, prop_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const raw = callGetAttributeLower(ctx, elem, "style", alloc) orelse return null;
    defer unsafe { alloc.free(raw); }
    let pos: usize = 0;
    while (pos < raw.len) {
        const semi = std.mem.indexOfScalarPos(u8, raw, pos, ';') orelse raw.len;
        const decl = std.mem.trim(u8, raw[pos..semi], " \t\r\n");
        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
            const k = std.mem.trim(u8, decl[0..colon], " \t\r\n");
            if (std.mem.eql(u8, k, prop_name)) {
                const v = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (v.len > 0) {
                    return unsafe { alloc.dupe(u8, v) } catch null;
                }
            }
        }
        pos = if (semi < raw.len) semi + 1 else raw.len;
    }
    return null;
}


pub fn isPureTextDecoStyleAttr(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    const raw = callGetAttributeLower(ctx, elem, "style", alloc) orelse return false;
    defer unsafe { alloc.free(raw); }
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    if (std.mem.indexOfScalar(u8, trimmed_end, ';') != null) return false;
    const colon = std.mem.indexOfScalar(u8, trimmed_end, ':') orelse return false;
    const k = std.mem.trim(u8, trimmed_end[0..colon], " \t\r\n");
    return std.mem.eql(u8, k, "text-decoration") || std.mem.eql(u8, k, "text-decoration-line");
}


pub fn getElemTextDecoLower(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (jsIsObj(style_obj)) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                const trimmed = std.mem.trim(u8, s, " \t\r\n");
                if (trimmed.len > 0) {
                    JS_FreeValue(ctx, td);
                    return s;
                }
                unsafe { alloc.free(s); }
            }
        }
        JS_FreeValue(ctx, td);
        const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
        if (jsToBool(ctx, tdl)) {
            if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                const trimmed = std.mem.trim(u8, s, " \t\r\n");
                if (trimmed.len > 0) {
                    JS_FreeValue(ctx, tdl);
                    return s;
                }
                unsafe { alloc.free(s); }
            }
        }
        JS_FreeValue(ctx, tdl);
    }
    if (s := extractStyleAttrPropLower(ctx, elem, "text-decoration", alloc)) {
        return s;
    }
    return extractStyleAttrPropLower(ctx, elem, "text-decoration-line", alloc);
}


pub fn callGetAttributeLower(ctx: *JSContext, elem: JSValue, attr_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const get_attr = getPropCStr(ctx, elem, "getAttribute");
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return null;
    const key = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const v = unsafe { JS_Call(ctx, get_attr, elem, 1, @ptrCast(&args[0])) };
    if (jsIsException(v)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return valueToLowerSlice(ctx, v, alloc);
}


pub fn callRemoveAttribute(ctx: *JSContext, elem: JSValue, attr_name: []const u8) {
    const rem_fn = getPropCStr(ctx, elem, "removeAttribute");
    defer JS_FreeValue(ctx, rem_fn);
    if (!JS_IsFunction(ctx, rem_fn)) return;
    const key = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, rem_fn, elem, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
}


pub fn callSetAttribute(ctx: *JSContext, elem: JSValue, attr_name: []const u8, attr_val: []const u8) {
    const set_fn = getPropCStr(ctx, elem, "setAttribute");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const key = jsNewString(ctx, attr_name);
    const val = jsNewString(ctx, attr_val);
    defer JS_FreeValue(ctx, key);
    defer JS_FreeValue(ctx, val);
    let args: [2]JSValue = [key, val];
    const r = unsafe { JS_Call(ctx, set_fn, elem, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
}


pub fn isBlockTagForAlign(tag: []const u8): bool {
    if (tag.len == 0) return false;
    return std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "body") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "center") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "details") ||
        std.mem.eql(u8, tag, "dialog") ||
        std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "figure") ||
        std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "form") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") ||
        std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "li") ||
        std.mem.eql(u8, tag, "main") ||
        std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "ol") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section") ||
        std.mem.eql(u8, tag, "summary") ||
        std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "plaintext");
}


pub fn isAllowedChildOfDiv(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3 || nt == 8) return true;
    if (nt != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    if (std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "col") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "li") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "html") ||
        std.mem.eql(u8, tag, "head") ||
        std.mem.eql(u8, tag, "body"))
    {
        return false;
    }
    return true;
}


pub fn isBlockNodeForEditing(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const style_obj = getPropCStr(ctx, node, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (jsIsObj(style_obj)) {
        const disp = getPropCStr(ctx, style_obj, "display");
        if (s := valueToLowerSlice(ctx, disp, alloc)) {
            const trimmed = std.mem.trim(u8, s, " \t\r\n");
            if (trimmed.len > 0) {
                const is_inline = std.mem.eql(u8, trimmed, "inline") ||
                    std.mem.eql(u8, trimmed, "inline-block") ||
                    std.mem.eql(u8, trimmed, "inline-table") ||
                    std.mem.eql(u8, trimmed, "contents") ||
                    std.mem.eql(u8, trimmed, "none");
                unsafe { alloc.free(s); }
                JS_FreeValue(ctx, disp);
                return !is_inline;
            }
            unsafe { alloc.free(s); }
        }
        JS_FreeValue(ctx, disp);
    }
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) unsafe { alloc.free(tag); }
    return isBlockTagForAlign(tag);
}


fn normalizeAlignValue(raw: []const u8, is_rtl: bool): []const u8 {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (std.mem.startsWith(u8, s, "-webkit-")) s = s[8..s.len];
    if (std.mem.startsWith(u8, s, "-moz-")) s = s[5..s.len];
    if (std.mem.eql(u8, s, "start") || std.mem.eql(u8, s, "auto")) {
        return if (is_rtl) "right" else "left";
    }
    if (std.mem.eql(u8, s, "end")) {
        return if (is_rtl) "left" else "right";
    }
    if (std.mem.eql(u8, s, "center") || std.mem.eql(u8, s, "middle")) return "center";
    if (std.mem.eql(u8, s, "justify")) return "justify";
    if (std.mem.eql(u8, s, "left")) return "left";
    if (std.mem.eql(u8, s, "right")) return "right";
    return "";
}


fn getNodeDirectionIsRtl(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const dir_v = getPropCStr(ctx, style_obj, "direction");
            if (s := valueToLowerSlice(ctx, dir_v, alloc)) {
                const t = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, t, "rtl")) {
                    unsafe { alloc.free(s); }
                    JS_FreeValue(ctx, dir_v);
                    JS_FreeValue(ctx, style_obj);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
                if (std.mem.eql(u8, t, "ltr")) {
                    unsafe { alloc.free(s); }
                    JS_FreeValue(ctx, dir_v);
                    JS_FreeValue(ctx, style_obj);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                unsafe { alloc.free(s); }
            }
            JS_FreeValue(ctx, dir_v);
        }
        JS_FreeValue(ctx, style_obj);
        if (dir_attr := callGetAttributeLower(ctx, cur, "dir", alloc)) {
            const t = std.mem.trim(u8, dir_attr, " \t\r\n");
            if (std.mem.eql(u8, t, "rtl")) {
                unsafe { alloc.free(dir_attr); }
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (std.mem.eql(u8, t, "ltr")) {
                unsafe { alloc.free(dir_attr); }
                JS_FreeValue(ctx, cur);
                return false;
            }
            unsafe { alloc.free(dir_attr); }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}


fn canonicalAlignLiteral(norm: []const u8): []const u8 {
    if (std.mem.eql(u8, norm, "center")) return "center";
    if (std.mem.eql(u8, norm, "justify")) return "justify";
    if (std.mem.eql(u8, norm, "left")) return "left";
    if (std.mem.eql(u8, norm, "right")) return "right";
    return "";
}


fn isHtmlAlignAttrTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "col") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "legend") ||
        std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "object");
}


pub fn getNodeAlignmentValue(ctx: *JSContext, node: JSValue): []const u8 {
    if (!jsIsObj(node)) return "left";
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    const is_rtl = getNodeDirectionIsRtl(ctx, cur);

    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        const skip_inline = !isBlockNodeForEditing(ctx, cur);

        if (!skip_inline) {
            if (jsIsObj(style_obj)) {
                const ta = getPropCStr(ctx, style_obj, "textAlign");
                if (ts := valueToLowerSlice(ctx, ta, alloc)) {
                    const norm = canonicalAlignLiteral(normalizeAlignValue(ts, is_rtl));
                    unsafe { alloc.free(ts); }
                    if (norm.len > 0) {
                        JS_FreeValue(ctx, ta);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        if (std.mem.eql(u8, norm, "center")) return "center";
                        if (std.mem.eql(u8, norm, "justify")) return "justify";
                        if (std.mem.eql(u8, norm, "right")) return "right";
                        return "left";
                    }
                }
                JS_FreeValue(ctx, ta);
            }
            const tag = getNodeTagLower(ctx, cur, alloc);
            const supports_align = isHtmlAlignAttrTag(tag);
            const is_center = std.mem.eql(u8, tag, "center");
            const is_th = std.mem.eql(u8, tag, "th");
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (supports_align) {
                if (aa := callGetAttributeLower(ctx, cur, "align", alloc)) {
                    const norm = canonicalAlignLiteral(normalizeAlignValue(aa, is_rtl));
                    unsafe { alloc.free(aa); }
                    if (norm.len > 0) {
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        if (std.mem.eql(u8, norm, "center")) return "center";
                        if (std.mem.eql(u8, norm, "justify")) return "justify";
                        if (std.mem.eql(u8, norm, "right")) return "right";
                        return "left";
                    }
                }
            }
            if (is_center || is_th) {
                JS_FreeValue(ctx, style_obj);
                JS_FreeValue(ctx, cur);
                return "center";
            }
        }
        JS_FreeValue(ctx, style_obj);

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return if (is_rtl) "right" else "left";
}


pub fn unwrapPreservingChildren(ctx: *JSContext, elem: JSValue) {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const rem_fn = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, ins_fn)) {
        while (true) {
            const fc = getPropCStr(ctx, elem, "firstChild");
            if (!jsIsObj(fc)) {
                JS_FreeValue(ctx, fc);
                break;
            }
            let ins_args: [2]JSValue = [fc, elem];
            const r = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
            if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, fc);
        }
    }
    if (JS_IsFunction(ctx, rem_fn)) {
        let rem_args: [1]JSValue = [elem];
        const r = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&rem_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}


pub fn getDocForEditing(ctx: *JSContext, this_val: JSValue): JSValue {
    const this_ce = getPropCStr(ctx, this_val, "createElement");
    const has_this_ce = JS_IsFunction(ctx, this_ce);
    JS_FreeValue(ctx, this_ce);
    if (jsIsObj(this_val) && has_this_ce) {
        return JS_DupValue(ctx, this_val);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return getPropCStr(ctx, g, "document");
}


pub fn isFormattableBlockTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") ||
        std.mem.eql(u8, tag, "main") ||
        std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section");
}


pub fn getEditingHost(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let host = jsNull();
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        if (!isNodeEditable(ctx, cur)) break;
        JS_FreeValue(ctx, host);
        host = JS_DupValue(ctx, cur);
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return host;
}


pub fn canHostContainBlock(host_tag: []const u8): bool {
    if (std.mem.eql(u8, host_tag, "span") ||
        std.mem.eql(u8, host_tag, "a") ||
        std.mem.eql(u8, host_tag, "b") ||
        std.mem.eql(u8, host_tag, "i") ||
        std.mem.eql(u8, host_tag, "u") ||
        std.mem.eql(u8, host_tag, "s") ||
        std.mem.eql(u8, host_tag, "em") ||
        std.mem.eql(u8, host_tag, "strong") ||
        std.mem.eql(u8, host_tag, "code") ||
        std.mem.eql(u8, host_tag, "small") ||
        std.mem.eql(u8, host_tag, "sub") ||
        std.mem.eql(u8, host_tag, "sup") ||
        std.mem.eql(u8, host_tag, "font") ||
        std.mem.eql(u8, host_tag, "label") ||
        std.mem.eql(u8, host_tag, "p") ||
        std.mem.eql(u8, host_tag, "h1") ||
        std.mem.eql(u8, host_tag, "h2") ||
        std.mem.eql(u8, host_tag, "h3") ||
        std.mem.eql(u8, host_tag, "h4") ||
        std.mem.eql(u8, host_tag, "h5") ||
        std.mem.eql(u8, host_tag, "h6") ||
        std.mem.eql(u8, host_tag, "pre") ||
        std.mem.eql(u8, host_tag, "address"))
    {
        return false;
    }
    return true;
}


pub fn getNodeFormatBlockValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) return null;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        if (tag.len > 0) {
            if (fbIsTableStructTag(tag) || std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) {
                unsafe { alloc.free(tag); }
                break;
            }
            if (isFormattableBlockTag(tag)) {
                JS_FreeValue(ctx, cur);
                return tag;
            }
            unsafe { alloc.free(tag); }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return null;
}


pub fn getNodeFontNameValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) return null;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const ff = getPropCStr(ctx, style_obj, "fontFamily");
            if (jsToBool(ctx, ff)) {
                if (s := valueToSlice(ctx, ff, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    if (trimmed.len > 0) {
                        const out = unsafe { alloc.dupe(u8, trimmed) } catch null;
                        unsafe { alloc.free(s); }
                        JS_FreeValue(ctx, ff);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return out;
                    }
                    unsafe { alloc.free(s); }
                }
            }
            JS_FreeValue(ctx, ff);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (face := callGetAttributeLower(ctx, cur, "face", alloc)) {
                if (face.len > 0) {
                    if (tag.len > 0) unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return face;
                }
                unsafe { alloc.free(face); }
            }
        } else if (std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "code") ||
            std.mem.eql(u8, tag, "kbd") || std.mem.eql(u8, tag, "samp") ||
            std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
            std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "xmp"))
        {
            if (tag.len > 0) unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return unsafe { alloc.dupe(u8, "monospace") } catch null;
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return unsafe { alloc.dupe(u8, "serif") } catch null;
}


fn mapCssFontSizeToPx(raw: []const u8): f64 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (std.mem.eql(u8, trimmed, "xx-small")) return 9.0;
    if (std.mem.eql(u8, trimmed, "x-small")) return 10.0;
    if (std.mem.eql(u8, trimmed, "small")) return 13.0;
    if (std.mem.eql(u8, trimmed, "medium")) return 16.0;
    if (std.mem.eql(u8, trimmed, "large")) return 18.0;
    if (std.mem.eql(u8, trimmed, "x-large")) return 24.0;
    if (std.mem.eql(u8, trimmed, "xx-large")) return 32.0;
    if (std.mem.eql(u8, trimmed, "xxx-large")) return 48.0;
    if (std.mem.endsWith(u8, trimmed, "px")) {
        const num_s = trimmed[0 .. trimmed.len - 2];
        return std.fmt.parseFloat(f64, num_s) catch 0.0;
    }
    return 0.0;
}


fn legacyFontSizeCodeToPx(code: u8): f64 {
    if (code == 1) return 10.0;
    if (code == 2) return 13.0;
    if (code == 3) return 16.0;
    if (code == 4) return 18.0;
    if (code == 5) return 24.0;
    if (code == 6) return 32.0;
    if (code == 7) return 48.0;
    return 16.0;
}


fn pxToLegacyFontSizeCode(px: f64): u8 {
    if (px <= 10.5) return 1;
    if (px <= 13.5) return 2;
    if (px <= 16.5) return 3;
    if (px <= 18.5) return 4;
    if (px <= 24.5) return 5;
    if (px <= 32.5) return 6;
    return 7;
}


pub fn mapCssFontSizeToLegacyCode(raw: []const u8, parent_px: f64): u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    const abs_px = mapCssFontSizeToPx(trimmed);
    if (abs_px > 0.0) return pxToLegacyFontSizeCode(abs_px);
    if (std.mem.endsWith(u8, trimmed, "em")) {
        const num_s = trimmed[0 .. trimmed.len - 2];
        const em_v = std.fmt.parseFloat(f64, num_s) catch return 0;
        if (em_v <= 0.0) return 0;
        const base = if (parent_px > 0.0) parent_px else 16.0;
        return pxToLegacyFontSizeCode(em_v * base);
    }
    return 0;
}


pub fn legacyFontSizeCodeToStr(code: u8): []const u8 {
    if (code == 1) return "1";
    if (code == 2) return "2";
    if (code == 3) return "3";
    if (code == 4) return "4";
    if (code == 5) return "5";
    if (code == 6) return "6";
    if (code == 7) return "7";
    return "3";
}


pub fn legacyFontSizeCodeToCssKeyword(code: u8): []const u8 {
    if (code == 1) return "x-small";
    if (code == 2) return "small";
    if (code == 3) return "medium";
    if (code == 4) return "large";
    if (code == 5) return "x-large";
    if (code == 6) return "xx-large";
    return "";
}


fn isValidFloatingPointNumber(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') {
        i += 1;
        if (i >= s.len) return false;
    }
    const d1_start = i;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
    if (i == d1_start) return false;
    if (i < s.len && s[i] == '.') {
        i += 1;
        const d2_start = i;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
        if (i == d2_start) return false;
    }
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        const d3_start = i;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
        if (i == d3_start) return false;
    }
    return i == s.len;
}


pub fn parseFontSizeExecValue(raw: []const u8): u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n\x0c");
    if (!isValidFloatingPointNumber(trimmed)) return 0;
    let i: usize = 0;
    let mode: u8 = 0; // 0=abs, 1=plus, 2=minus
    if (trimmed[i] == '+') {
        mode = 1;
        i += 1;
    } else if (trimmed[i] == '-') {
        mode = 2;
        i += 1;
    }
    let num: i32 = 0;
    while (i < trimmed.len && trimmed[i] >= '0' && trimmed[i] <= '9') : (i += 1) {
        if (num < 100) {
            num = num * 10 + @as(i32, trimmed[i] - '0');
        }
    }
    let val: i32 = if (mode == 1) (3 + num) else if (mode == 2) (3 - num) else num;
    if (val < 1) val = 1;
    if (val > 7) val = 7;
    return @as(u8, @intCast(val));
}


pub fn getNodeEffectiveFontSizePx(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): f64 {
    if (!jsIsObj(node)) return 16.0;
    let mult: f64 = 1.0;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 64) : (steps += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const fs = getPropCStr(ctx, style_obj, "fontSize");
            if (jsToBool(ctx, fs)) {
                if (s := valueToLowerSlice(ctx, fs, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    const abs_px = mapCssFontSizeToPx(trimmed);
                    if (abs_px > 0.0) {
                        unsafe { alloc.free(s); }
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return abs_px * mult;
                    }
                    if (std.mem.endsWith(u8, trimmed, "em")) {
                        const num_s = trimmed[0 .. trimmed.len - 2];
                        const em_v = std.fmt.parseFloat(f64, num_s) catch 0.0;
                        if (em_v > 0.0) {
                            mult *= em_v;
                            unsafe { alloc.free(s); }
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            const next_em = getPropCStr(ctx, cur, "parentNode");
                            JS_FreeValue(ctx, cur);
                            cur = next_em;
                            continue;
                        }
                    }
                    unsafe { alloc.free(s); }
                }
            }
            JS_FreeValue(ctx, fs);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                const code = parseFontSizeExecValue(sz);
                unsafe { alloc.free(sz); }
                if (code > 0) {
                    unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return legacyFontSizeCodeToPx(code) * mult;
                }
            }
        } else if (std.mem.eql(u8, tag, "big")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return 18.0 * mult;
        } else if (std.mem.eql(u8, tag, "small")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return 13.0 * mult;
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 16.0 * mult;
}


pub fn getNodeFontSizeValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []const u8 {
    if (!jsIsObj(node)) return "3";
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const fs = getPropCStr(ctx, style_obj, "fontSize");
            if (jsToBool(ctx, fs)) {
                if (s := valueToLowerSlice(ctx, fs, alloc)) {
                    let parent_px: f64 = 16.0;
                    if (std.mem.endsWith(u8, std.mem.trim(u8, s, " \t\r\n"), "em")) {
                        const pnode = getPropCStr(ctx, cur, "parentNode");
                        parent_px = getNodeEffectiveFontSizePx(ctx, pnode, alloc);
                        JS_FreeValue(ctx, pnode);
                    }
                    const code = mapCssFontSizeToLegacyCode(s, parent_px);
                    unsafe { alloc.free(s); }
                    if (code > 0) {
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return legacyFontSizeCodeToStr(code);
                    }
                }
            }
            JS_FreeValue(ctx, fs);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                const trimmed = std.mem.trim(u8, sz, " \t\r\n");
                const code = parseFontSizeExecValue(trimmed);
                unsafe { alloc.free(sz); }
                if (code > 0) {
                    unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return legacyFontSizeCodeToStr(code);
                }
            }
        } else if (std.mem.eql(u8, tag, "big")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return "4";
        } else if (std.mem.eql(u8, tag, "small")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return "2";
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return "3";
}


pub fn getNodeFontSizeIndetermKey(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []const u8 {
    if (!jsIsObj(node)) return "3";
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const fs = getPropCStr(ctx, style_obj, "fontSize");
            if (jsToBool(ctx, fs)) {
                if (s := valueToLowerSlice(ctx, fs, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    const is_xx_small = std.mem.eql(u8, trimmed, "xx-small");
                    let parent_px: f64 = 16.0;
                    if (std.mem.endsWith(u8, trimmed, "em")) {
                        const pnode = getPropCStr(ctx, cur, "parentNode");
                        parent_px = getNodeEffectiveFontSizePx(ctx, pnode, alloc);
                        JS_FreeValue(ctx, pnode);
                    }
                    const code = mapCssFontSizeToLegacyCode(trimmed, parent_px);
                    unsafe { alloc.free(s); }
                    if (is_xx_small) {
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return "xx-small";
                    }
                    if (code > 0) {
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return legacyFontSizeCodeToStr(code);
                    }
                }
            }
            JS_FreeValue(ctx, fs);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                const trimmed = std.mem.trim(u8, sz, " \t\r\n");
                const code = parseFontSizeExecValue(trimmed);
                unsafe { alloc.free(sz); }
                if (code > 0) {
                    unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return legacyFontSizeCodeToStr(code);
                }
            }
        } else if (std.mem.eql(u8, tag, "big")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return "4";
        } else if (std.mem.eql(u8, tag, "small")) {
            unsafe { alloc.free(tag); }
            JS_FreeValue(ctx, cur);
            return "2";
        }
        if (tag.len > 0) unsafe { alloc.free(tag); }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return "3";
}


pub struct CssRgba {
    r: u8,
    g: u8,
    b: u8,
    a: f64,
}


pub fn parseCssColorRgba(raw: []const u8): CssRgba? {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return null;
    let parsed_opt = CssColor.parse(trimmed);
    if (parsed_opt == null && (trimmed.len == 3 || trimmed.len == 6)) {
        let hex_buf: [7]u8 = undefined;
        hex_buf[0] = '#';
        std.mem.copyForwards(u8, hex_buf[1 .. 1 + trimmed.len], trimmed);
        parsed_opt = CssColor.parse(hex_buf[0 .. 1 + trimmed.len]);
    }
    const col = parsed_opt orelse return null;
    let a: f64 = if (col.a == 255) 1.0 else if (col.a == 0) 0.0 else (@as(f64, @floatFromInt(col.a)) / 255.0);
    if (col.a > 0 && col.a < 255 && trimmed[trimmed.len - 1] == ')') {
        if (open_p := std.mem.indexOfScalar(u8, trimmed, '(')) {
            const inner = std.mem.trim(u8, trimmed[open_p + 1 .. trimmed.len - 1], " \t\r\n");
            let sep_opt = std.mem.lastIndexOfScalar(u8, inner, '/');
            if (sep_opt == null) {
                let commas: usize = 0;
                let last_c: usize = 0;
                let ci: usize = 0;
                while (ci < inner.len) : (ci += 1) {
                    if (inner[ci] == ',') {
                        commas += 1;
                        last_c = ci;
                    }
                }
                if (commas == 3) sep_opt = last_c;
            }
            if (sep := sep_opt) {
                const tok = std.mem.trim(u8, inner[sep + 1 ..], " \t\r\n");
                if (tok.len > 0) {
                    const is_pct = tok[tok.len - 1] == '%';
                    const num_s = if (is_pct) tok[0 .. tok.len - 1] else tok;
                    if (v := std.fmt.parseFloat(f64, num_s) catch null) {
                        const af = if (is_pct) (v / 100.0) else v;
                        a = if (af < 0.0) 0.0 else if (af > 1.0) 1.0 else af;
                    }
                }
            }
        }
    }
    return CssRgba{ r: col.r, g: col.g, b: col.b, a: a };
}

pub fn colorsMatchCss(a: []const u8, b: []const u8): bool {
    const ca = parseCssColorRgba(a) orelse return std.ascii.eqlIgnoreCase(std.mem.trim(u8, a, " \t\r\n"), std.mem.trim(u8, b, " \t\r\n"));
    const cb = parseCssColorRgba(b) orelse return false;
    if (ca.r != cb.r || ca.g != cb.g || ca.b != cb.b) return false;
    const da = if (ca.a > cb.a) (ca.a - cb.a) else (cb.a - ca.a);
    return da < 0.005;
}


pub fn isNonOpaqueCssColor(raw: []const u8): bool {
    if (c := parseCssColorRgba(raw)) {
        return c.a < 0.999;
    }
    return false;
}


pub fn formatCssColorRgba(c: *const CssRgba, alloc: std.mem.Allocator): []u8 {
    if (c.a >= 0.999) {
        return unsafe { std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) } catch [];
    }
    if (c.a <= 0.001) {
        return unsafe { std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, 0)", .{ c.r, c.g, c.b }) } catch [];
    }
    return unsafe { std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {d})", .{ c.r, c.g, c.b, c.a }) } catch [];
}


pub fn formatCssColorHexLower(c: *const CssRgba, alloc: std.mem.Allocator): []u8 {
    return unsafe { std.fmt.allocPrint(alloc, "#{x:0>2}{x:0>2}{x:0>2}", .{ c.r, c.g, c.b }) } catch [];
}


pub fn normalizeColorForCommand(raw: []const u8, alloc: std.mem.Allocator): []u8 {
    if (c := parseCssColorRgba(raw)) {
        const formatted = formatCssColorRgba(&c, alloc);
        if (formatted.len > 0) return formatted;
    }
    return unsafe { alloc.dupe(u8, std.mem.trim(u8, raw, " \t\r\n")) } catch [];
}


pub fn getComputedStyleProp(ctx: *JSContext, elem: JSValue, prop_name: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = getPropCStr(ctx, g, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;
    let args: [1]JSValue = [elem];
    const cs = unsafe { JS_Call(ctx, gcs, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cs);
    if (!jsIsObj(cs)) return null;
    const pv = getPropCStr(ctx, cs, prop_name);
    defer JS_FreeValue(ctx, pv);
    if (!jsToBool(ctx, pv)) return null;
    return valueToLowerSlice(ctx, pv, alloc);
}


pub fn elemHasIdOrClass(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (v := callGetAttributeExact(ctx, elem, "id", alloc)) {
        const ok = v.len > 0;
        unsafe { alloc.free(v); }
        if (ok) return true;
    }
    if (v := callGetAttributeExact(ctx, elem, "class", alloc)) {
        const ok = v.len > 0;
        unsafe { alloc.free(v); }
        if (ok) return true;
    }
    return false;
}


pub fn isCssFontWeightBoldStr(lower: []const u8): bool {
    const t = std.mem.trim(u8, lower, " \t\r\n");
    if (std.mem.eql(u8, t, "bold") || std.mem.eql(u8, t, "bolder")) return true;
    if (std.mem.eql(u8, t, "normal") || std.mem.eql(u8, t, "lighter")) return false;
    const v = std.fmt.parseFloat(f64, t) catch return false;
    return v >= 600.0;
}


pub fn extractStyleAttrPropExact(ctx: *JSContext, elem: JSValue, prop_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return null;
    const st_raw = callGetAttributeExact(ctx, elem, "style", alloc) orelse return null;
    defer unsafe { alloc.free(st_raw); }
    let it = std.mem.splitScalar(u8, st_raw, ';');
    while (decl := it.next()) {
        const trimmed = std.mem.trim(u8, decl, " \t\r\n");
        if (trimmed.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
            const prop = std.mem.trim(u8, trimmed[0..colon], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(prop, prop_name)) {
                const val = std.mem.trim(u8, trimmed[colon + 1 ..], " \t\r\n");
                if (val.len > 0) return unsafe { alloc.dupe(u8, val) } catch null;
            }
        }
    }
    return null;
}

pub fn getElemInlineStyleColor(ctx: *JSContext, elem: JSValue, is_bg: bool, lowercase: bool, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem)) return null;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return null;
    const cv = if (is_bg) getPropCStr(ctx, style_obj, "backgroundColor") else getPropCStr(ctx, style_obj, "color");
    defer JS_FreeValue(ctx, cv);
    if (jsIsNull(cv) || jsIsUndefined(cv) || !jsToBool(ctx, cv)) return null;
    const raw = (if (lowercase) valueToLowerSlice(ctx, cv, alloc) else valueToSlice(ctx, cv, alloc)) orelse return null;
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) {
        unsafe { alloc.free(raw); }
        return null;
    }
    if (trimmed.ptr == raw.ptr && trimmed.len == raw.len) return raw;
    const out = unsafe { alloc.dupe(u8, trimmed) } catch null;
    unsafe { alloc.free(raw); }
    return out;
}

pub fn extractElemInlineColor(ctx: *JSContext, elem: JSValue, tag: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (std.mem.eql(u8, tag, "font")) {
        if (fc := callGetAttributeExact(ctx, elem, "color", alloc)) {
            if (fc.len > 0) return fc;
            unsafe { alloc.free(fc); }
        }
    }
    return getElemInlineStyleColor(ctx, elem, false, false, alloc);
}

pub fn getNodeColorValue(ctx: *JSContext, node: JSValue, is_bg: bool, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) {
        return unsafe { alloc.dupe(u8, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)") } catch null;
    }
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        if (trimmed := getElemInlineStyleColor(ctx, cur, is_bg, true, alloc)) {
            if (!is_bg && std.mem.eql(u8, trimmed, "currentcolor")) {
                unsafe { alloc.free(trimmed); }
            } else if (!is_bg && (std.mem.eql(u8, trimmed, "transparent") || std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)"))) {
                unsafe { alloc.free(trimmed); }
                JS_FreeValue(ctx, cur);
                return unsafe { alloc.dupe(u8, "rgba(0, 0, 0, 0)") } catch null;
            } else if (!std.mem.eql(u8, trimmed, "transparent") && !std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)")) {
                JS_FreeValue(ctx, cur);
                return trimmed;
            } else {
                unsafe { alloc.free(trimmed); }
            }
        }

        if (!is_bg) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            if (std.mem.eql(u8, tag, "font")) {
                if (fc := callGetAttributeLower(ctx, cur, "color", alloc)) {
                    if (fc.len > 0) {
                        unsafe { alloc.free(tag); }
                        JS_FreeValue(ctx, cur);
                        if (parsed := parseCssColorRgba(fc)) {
                            const norm = formatCssColorRgba(&parsed, alloc);
                            if (norm.len > 0) {
                                unsafe { alloc.free(fc); }
                                return norm;
                            }
                        }
                        return fc;
                    }
                    unsafe { alloc.free(fc); }
                }
            } else if (std.mem.eql(u8, tag, "a")) {
                if (href := callGetAttributeExact(ctx, cur, "href", alloc)) {
                    unsafe { alloc.free(href); }
                    unsafe { alloc.free(tag); }
                    JS_FreeValue(ctx, cur);
                    return unsafe { alloc.dupe(u8, "rgb(0, 0, 255)") } catch null;
                }
            }
            if (tag.len > 0) unsafe { alloc.free(tag); }
            if (elemHasIdOrClass(ctx, cur, alloc)) {
                if (cur_c := getComputedStyleProp(ctx, cur, "color", alloc)) {
                    const par_n = getPropCStr(ctx, cur, "parentNode");
                    defer JS_FreeValue(ctx, par_n);
                    let differs = true;
                    if (jsIsObj(par_n) && getPropInt(ctx, par_n, "nodeType", 0) == 1) {
                        if (par_c := getComputedStyleProp(ctx, par_n, "color", alloc)) {
                            differs = !colorsMatchCss(cur_c, par_c);
                            unsafe { alloc.free(par_c); }
                        }
                    }
                    if (differs) {
                        JS_FreeValue(ctx, cur);
                        return cur_c;
                    }
                    unsafe { alloc.free(cur_c); }
                }
            }
        }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return unsafe { alloc.dupe(u8, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)") } catch null;
}


pub fn callGetAttributeExact(ctx: *JSContext, elem: JSValue, attr_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem)) return null;
    const ga = getPropCStr(ctx, elem, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return null;
    const ak = jsNewString(ctx, attr_name);
    let args: [1]JSValue = [ak];
    const v = unsafe { JS_Call(ctx, ga, elem, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, ak);
    if (jsIsException(v)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return valueToSlice(ctx, v, alloc);
}


pub fn isAllAsciiWhitespace(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0c) return false;
    }
    return true;
}


pub fn isInvisibleWhitespaceTextNode(ctx: *JSContext, text_node: JSValue): bool {
    if (!jsIsObj(text_node)) return false;
    if (getPropInt(ctx, text_node, "nodeType", 0) != 3) return false;
    const alloc = std.heap.c_allocator;
    const data_v = getPropCStr(ctx, text_node, "data");
    defer JS_FreeValue(ctx, data_v);
    let data_s: []u8 = [];
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) data_s = s;
    }
    defer if (data_s.len > 0) unsafe { alloc.free(data_s); }
    if (!isAllAsciiWhitespace(data_s)) return false;
    const prev = getPropCStr(ctx, text_node, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || isBlockNodeForEditing(ctx, prev)) return true;
    const next = getPropCStr(ctx, text_node, "nextSibling");
    defer JS_FreeValue(ctx, next);
    if (!jsIsObj(next) || isBlockNodeForEditing(ctx, next)) return true;
    return false;
}


pub fn setRangeEndpoints(ctx: *JSContext, range: JSValue, start_n: JSValue, start_o: i32, end_n: JSValue, end_o: i32) {
    if (!jsIsObj(range) || !jsIsObj(start_n) || !jsIsObj(end_n)) return;
    const ss_fn = getPropCStr(ctx, range, "setStart");
    const se_fn = getPropCStr(ctx, range, "setEnd");
    defer JS_FreeValue(ctx, ss_fn);
    defer JS_FreeValue(ctx, se_fn);
    if (JS_IsFunction(ctx, ss_fn)) {
        let sa: [2]JSValue = [start_n, jsInt(start_o)];
        const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
        if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
    }
    if (JS_IsFunction(ctx, se_fn)) {
        let ea: [2]JSValue = [end_n, jsInt(end_o)];
        const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
        if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
    }
}


pub fn setRangeAroundSelectedNodes(ctx: *JSContext, range: JSValue, first_n: JSValue, last_n: JSValue) {
    if (!jsIsObj(range) || !jsIsObj(first_n) || !jsIsObj(last_n)) return;
    const f_nt = getPropInt(ctx, first_n, "nodeType", 0);
    const l_nt = getPropInt(ctx, last_n, "nodeType", 0);
    if (f_nt == 3) {
        const ss_fn = getPropCStr(ctx, range, "setStart");
        if (JS_IsFunction(ctx, ss_fn)) {
            let sa: [2]JSValue = [first_n, jsInt(0)];
            const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, ss_fn);
    } else {
        const ssb_fn = getPropCStr(ctx, range, "setStartBefore");
        if (JS_IsFunction(ctx, ssb_fn)) {
            let sa: [1]JSValue = [first_n];
            const sr = unsafe { JS_Call(ctx, ssb_fn, range, 1, @ptrCast(&sa[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, ssb_fn);
    }
    if (l_nt == 3) {
        const se_fn = getPropCStr(ctx, range, "setEnd");
        if (JS_IsFunction(ctx, se_fn)) {
            let ea: [2]JSValue = [last_n, jsInt(getNodeTextLen(ctx, last_n))];
            const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
            if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
        }
        JS_FreeValue(ctx, se_fn);
    } else {
        const sea_fn = getPropCStr(ctx, range, "setEndAfter");
        if (JS_IsFunction(ctx, sea_fn)) {
            let ea: [1]JSValue = [last_n];
            const er = unsafe { JS_Call(ctx, sea_fn, range, 1, @ptrCast(&ea[0])) };
            if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
        }
        JS_FreeValue(ctx, sea_fn);
    }
}


pub fn splitTextNodeBoundary(ctx: *JSContext, doc: JSValue, t: JSValue, sc: JSValue, so: i32, ec: JSValue, eo: i32): JSValue {
    if (!jsIsObj(t) || getPropInt(ctx, t, "nodeType", 0) != 3) return JS_DupValue(ctx, t);
    if (jsStrictEq(sc, ec)) {
        if (!jsStrictEq(t, sc)) return JS_DupValue(ctx, t);
        const alloc_s = std.heap.c_allocator;
        const data_s = getPropCStr(ctx, t, "data");
        let full_ss: []u8 = [];
        if (!jsIsUndefined(data_s) && !jsIsNull(data_s)) {
            if (s := valueToSlice(ctx, data_s, alloc_s)) full_ss = s;
        }
        JS_FreeValue(ctx, data_s);
        defer if (full_ss.len > 0) unsafe { alloc_s.free(full_ss); }
        const flen_s = utf16LenOfUtf8(full_ss);
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen_s) flen_s else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen_s) flen_s else eo;
        if (c_eo <= c_so || (c_so == 0 && c_eo == flen_s)) return JS_DupValue(ctx, t);
        const par = getPropCStr(ctx, t, "parentNode");
        defer JS_FreeValue(ctx, par);
        const ct_s = getPropCStr(ctx, doc, "createTextNode");
        const ins_s = getPropCStr(ctx, par, "insertBefore");
        const rem_s = getPropCStr(ctx, par, "removeChild");
        defer JS_FreeValue(ctx, ct_s);
        defer JS_FreeValue(ctx, ins_s);
        defer JS_FreeValue(ctx, rem_s);
        if (!jsIsObj(par) || !JS_IsFunction(ctx, ct_s) || !JS_IsFunction(ctx, ins_s)) return JS_DupValue(ctx, t);
        const u_so = utf16OffsetToUtf8Byte(full_ss, c_so);
        const u_eo = utf16OffsetToUtf8Byte(full_ss, c_eo);
        const before = full_ss[0..u_so];
        const selected = full_ss[u_so..u_eo];
        const after = full_ss[u_eo..full_ss.len];
        if (before.len > 0) {
            const bj = jsNewString(ctx, before);
            let ba: [1]JSValue = [bj];
            const bn = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&ba[0])) };
            JS_FreeValue(ctx, bj);
            if (!jsIsException(bn)) {
                let ia: [2]JSValue = [bn, t];
                const ir = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia[0])) };
                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                JS_FreeValue(ctx, bn);
            } else * = JS_GetException(ctx);
        }
        const sj = jsNewString(ctx, selected);
        let sa: [1]JSValue = [sj];
        const sn = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (jsIsException(sn)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        let ia2: [2]JSValue = [sn, t];
        const ir2 = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia2[0])) };
        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
        if (after.len > 0) {
            const aj = jsNewString(ctx, after);
            let aa: [1]JSValue = [aj];
            const an = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&aa[0])) };
            JS_FreeValue(ctx, aj);
            if (!jsIsException(an)) {
                let ia3: [2]JSValue = [an, t];
                const ir3 = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia3[0])) };
                if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                JS_FreeValue(ctx, an);
            } else * = JS_GetException(ctx);
        }
        if (JS_IsFunction(ctx, rem_s)) {
            let ra: [1]JSValue = [t];
            const rr = unsafe { JS_Call(ctx, rem_s, par, 1, @ptrCast(&ra[0])) };
            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        }
        return sn;
    }
    const alloc = std.heap.c_allocator;
    const is_start = jsStrictEq(t, sc) && so > 0;
    const is_end = jsStrictEq(t, ec) && eo > 0;
    if (!is_start && !is_end) return JS_DupValue(ctx, t);

    const data_v = getPropCStr(ctx, t, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
    const flen = utf16LenOfUtf8(full_s);
    if (flen == 0) return JS_DupValue(ctx, t);

    const parent = getPropCStr(ctx, t, "parentNode");
    defer JS_FreeValue(ctx, parent);
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ct_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!jsIsObj(parent) || !JS_IsFunction(ctx, ct_fn) || !JS_IsFunction(ctx, ins_fn)) return JS_DupValue(ctx, t);

    if (is_start && so < flen) {
        const u_so = utf16OffsetToUtf8Byte(full_s, so);
        const prefix = full_s[0..u_so];
        const suffix = full_s[u_so..full_s.len];
        unsafe { * = JS_SetPropertyStr(ctx, t, "data", jsNewString(ctx, prefix)); }
        const sj = jsNewString(ctx, suffix);
        let sa: [1]JSValue = [sj];
        const sel_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (jsIsException(sel_node)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        const next_sib = getPropCStr(ctx, t, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);
        let ia: [2]JSValue = [sel_node, next_sib];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        return sel_node;
    }
    if (is_end && eo < flen) {
        const u_eo = utf16OffsetToUtf8Byte(full_s, eo);
        const prefix = full_s[0..u_eo];
        const suffix = full_s[u_eo..full_s.len];
        unsafe { * = JS_SetPropertyStr(ctx, t, "data", jsNewString(ctx, suffix)); }
        const pj = jsNewString(ctx, prefix);
        let pa: [1]JSValue = [pj];
        const sel_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&pa[0])) };
        JS_FreeValue(ctx, pj);
        if (jsIsException(sel_node)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        let ia: [2]JSValue = [sel_node, t];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        return sel_node;
    }
    return JS_DupValue(ctx, t);
}


pub fn mergeAdjacentAnchors(ctx: *JSContext, a_elem: JSValue, href_val: []const u8) {
    if (!jsIsObj(a_elem)) return;
    const alloc = std.heap.c_allocator;
    const parent = getPropCStr(ctx, a_elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    const ins_a = getPropCStr(ctx, a_elem, "insertBefore");
    const app_a = getPropCStr(ctx, a_elem, "appendChild");
    defer JS_FreeValue(ctx, rem_p);
    defer JS_FreeValue(ctx, ins_a);
    defer JS_FreeValue(ctx, app_a);
    if (!JS_IsFunction(ctx, rem_p) || !JS_IsFunction(ctx, ins_a) || !JS_IsFunction(ctx, app_a)) return;

    // Merge with previousSibling if it is an <a> with matching href
    const prev = getPropCStr(ctx, a_elem, "previousSibling");
    if (jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1) {
        const ptag = getNodeTagLower(ctx, prev, alloc);
        const is_prev_a = std.mem.eql(u8, ptag, "a");
        if (ptag.len > 0) unsafe { alloc.free(ptag); }
        if (is_prev_a) {
            if (phref := callGetAttributeExact(ctx, prev, "href", alloc)) {
                const same_href = std.mem.eql(u8, phref, href_val);
                unsafe { alloc.free(phref); }
                if (same_href) {
                    const first_a = getPropCStr(ctx, a_elem, "firstChild");
                    defer JS_FreeValue(ctx, first_a);
                    while (true) {
                        const pfc = getPropCStr(ctx, prev, "firstChild");
                        if (!jsIsObj(pfc)) {
                            JS_FreeValue(ctx, pfc);
                            break;
                        }
                        let ia: [2]JSValue = [pfc, first_a];
                        const ir = unsafe { JS_Call(ctx, ins_a, a_elem, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, pfc);
                    }
                    let ra: [1]JSValue = [prev];
                    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }
            }
        }
    }
    JS_FreeValue(ctx, prev);

    // Merge with nextSibling if it is an <a> with matching href
    const next = getPropCStr(ctx, a_elem, "nextSibling");
    if (jsIsObj(next) && getPropInt(ctx, next, "nodeType", 0) == 1) {
        const ntag = getNodeTagLower(ctx, next, alloc);
        const is_next_a = std.mem.eql(u8, ntag, "a");
        if (ntag.len > 0) unsafe { alloc.free(ntag); }
        if (is_next_a) {
            if (nhref := callGetAttributeExact(ctx, next, "href", alloc)) {
                const same_href = std.mem.eql(u8, nhref, href_val);
                unsafe { alloc.free(nhref); }
                if (same_href) {
                    while (true) {
                        const nfc = getPropCStr(ctx, next, "firstChild");
                        if (!jsIsObj(nfc)) {
                            JS_FreeValue(ctx, nfc);
                            break;
                        }
                        let aa: [1]JSValue = [nfc];
                        const ar = unsafe { JS_Call(ctx, app_a, a_elem, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, nfc);
                    }
                    let ra2: [1]JSValue = [next];
                    const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                    if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
                }
            }
        }
    }
    JS_FreeValue(ctx, next);
}


pub fn fbIsTableStructTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr");
}
