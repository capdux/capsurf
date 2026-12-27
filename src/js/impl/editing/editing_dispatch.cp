// src/js/impl/editing/editing_dispatch.cp
// W3C Editing command query/undo/redo/execCommand dispatcher and registration

import {
    JSContext, JSPropertyDescriptor, JSValue, JS_Call, JS_CallConstructor, JS_DupValue,
    JS_FreeAtom, JS_FreeCString, JS_FreeValue, JS_GetException, JS_GetGlobalObject,
    JS_GetPropertyStr, JS_GetPropertyUint32, JS_IsFunction, JS_NewArray, JS_NewAtom, JS_NewObject,
    JS_SetPropertyStr, JS_TAG_STRING, JS_ToCStringLen2, JS_ToInt32, jsBool, jsException, jsInt,
    jsIsException, jsIsNull, jsIsUndefined, jsNewString, jsNull, jsToBool, jsUndefined,
} from "../../qjs_engine.cp";
import { webidlDefineMethod, webidlThrowTypeError } from "../../webidl_runtime.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import {
    performCreateLink, performFormatBlock, performJustify, performRemoveFormat, performUnlink,
} from "./editing_block_format.cp";
import {
    callGetAttributeLower, callSetAttribute, collectRangeAlignNodes, collectRangeTextNodes,
    colorsMatchCss, commandTagName, elemHasIdOrClass, freeJSValueList, getActiveEditingRange,
    getComputedStyleProp, getDocForEditing, getEditingHost, getEditingStateObj,
    getElemTextDecoLower, getNodeAlignmentValue, getNodeColorValue, getNodeFontNameValue,
    getNodeFontSizeIndetermKey, getNodeFontSizeValue, getNodeFormatBlockValue, getNodeTagLower,
    getNodeTextLen, getSelectionObj, getVerticalAlignState, isCssFontWeightBoldStr,
    isInvisibleWhitespaceTextNode, isJustifyCommand, isNodeEditable, isNodeInlineFontWeight600,
    isNodeObliqueFontStyle, isNodeStyledForCommand, isPureTextDecoStyleAttr, isStyleCommand,
    isSupportedEditingCommand, justifyTargetAlign, legacyFontSizeCodeToStr,
    normalizeColorForCommand, parseCssColorRgba, parseFontSizeExecValue,
    setRangeAroundSelectedNodes, setRangeEndpoints, splitTextNodeBoundary,
    unwrapPreservingChildren, utf16LenOfUtf8, utf16OffsetToUtf8Byte,
} from "./editing_common.cp";
import {
    DelSavedInlineValues, delCollectInlineValueStyles, performDeleteOrForwardDelete,
} from "./editing_delete_exec.cp";
import { delEnsureEditingHostPlaceholderBr, delExecCommandOnTextControl } from "./editing_delete_helpers.cp";
import {
    clearStyleOverride, clearValueOverride, delAppendChild, delGetChildAt, delGetChildCount,
    delRemoveChild, elemAttrCount, fbInsertBefore, fbMoveAllChildren, getOrInitStackProp,
    getStyleOverride, getValueOverrideSlice, hasAnyActiveOverride, ipFindLeadingInlineText,
    isOverridePropActive, itFirstTextAtRangeStart, listIsInSubtree, rangeHasEditableTextNodes,
    recordOverrideRange, refreshOverrideRangeIfActive, setStyleOverride, setValueOverride,
    syncOverridesWithRange,
} from "./editing_dom_utils.cp";
import { performIndent, performOutdent } from "./editing_indent_outdent.cp";
import {
    createStyleWrapperForCmd, hasAnyVerticalAlignAncestor, isPureBareTagForCmd,
    isPureConvertibleStyleElem, isPureNegatingStyleSpanForCmd, isSamePureStyleElem,
    isSimpleInlineWrapperTag, isSpanElementForMerge, mergeAdjacentStyleWrapper,
    subtreeContainsAnySelected, subtreeHasUnselectedEditableText, unwrapStyleAncestorForNode,
} from "./editing_inline_bool.cp";
import { applyInlineValueStyle } from "./editing_inline_value.cp";
import {
    performInsertHorizontalRule, performInsertHtml, performInsertImage, performInsertLineBreak,
} from "./editing_insert_html_hr_lb.cp";
import { performInsertParagraph, performInsertText } from "./editing_insert_text_para.cp";
import { isNodeInListTag, isToggleListCommand, listCmdTargetTag, performToggleList } from "./editing_lists.cp";
import {
    getPropCStr, getPropInt, jsIsObj, jsStrictEq, valueToLowerSlice, valueToSlice,
} from "../model_context_impl.cp";
import { ttRequireHtml } from "../trusted_types_impl.cp";

@c {
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

fn editClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}


fn editRequireDocumentBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!jsIsObj(this_val)) return false;
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const own_rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (own_rc < 0) {
        editClearExc(ctx);
        return false;
    }
    if (own_rc > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return false;
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        editClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        editClearExc(ctx);
        return false;
    }
    return nt == 9;
}


@c fn qjs_edit_query_command_supported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'queryCommandSupported' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    if (jsIsUndefined(arg0) || jsIsNull(arg0) || !jsToBool(ctx, arg0)) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const cmd = valueToLowerSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer unsafe { alloc.free(cmd); }
    return jsBool(isSupportedEditingCommand(cmd));
}


@c fn qjs_edit_query_command_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'queryCommandEnabled' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    if (jsIsUndefined(arg0) || jsIsNull(arg0) || !jsToBool(ctx, arg0)) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const cmd = valueToLowerSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer unsafe { alloc.free(cmd); }

    if (!isSupportedEditingCommand(cmd)) return jsBool(false);
    if (std.mem.eql(u8, cmd, "stylewithcss") || std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        return jsBool(true);
    }
    const range = getActiveEditingRange(ctx, this_val);
    defer JS_FreeValue(ctx, range);
    if (!jsIsObj(range)) return jsBool(false);
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    return jsBool(isNodeEditable(ctx, sc) && isNodeEditable(ctx, ec));
}


@c fn qjs_edit_query_command_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'queryCommandState' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) unsafe { alloc.free(cmd); }

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);

    if (std.mem.eql(u8, cmd, "stylewithcss")) {
        const v = getPropCStr(ctx, st, "styleWithCSS");
        const b = jsToBool(ctx, v);
        JS_FreeValue(ctx, v);
        return jsBool(b);
    }
    if (isStyleCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);
        syncOverridesWithRange(ctx, st, range);

        const r_sc = getPropCStr(ctx, range, "startContainer");
        const r_ec = getPropCStr(ctx, range, "endContainer");
        defer JS_FreeValue(ctx, r_sc);
        defer JS_FreeValue(ctx, r_ec);
        const r_so = getPropInt(ctx, range, "startOffset", 0);
        const r_eo = getPropInt(ctx, range, "endOffset", 0);
        if (jsStrictEq(r_sc, r_ec) && r_so == r_eo) {
            if (ov := getStyleOverride(ctx, st, cmd)) {
                return jsBool(ov);
            }
            return jsBool(isNodeStyledForCommand(ctx, r_sc, cmd));
        }

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);

        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            any_editable = true;
            if (!isNodeStyledForCommand(ctx, t, cmd)) return jsBool(false);
        }
        if (!any_editable) {
            if (ov := getStyleOverride(ctx, st, cmd)) {
                return jsBool(ov);
            }
            return jsBool(isNodeStyledForCommand(ctx, r_sc, cmd));
        }
        return jsBool(true);
    }
    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeAlignNodes(ctx, range, &texts);

        if (texts.items.len == 0) {
            const sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc);
            if (!isNodeEditable(ctx, sc)) return jsBool(false);
            return jsBool(std.mem.eql(u8, getNodeAlignmentValue(ctx, sc), target_align));
        }
        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            any_editable = true;
            if (!std.mem.eql(u8, getNodeAlignmentValue(ctx, texts.items[i]), target_align)) {
                return jsBool(false);
            }
        }
        return jsBool(any_editable);
    }
    if (isToggleListCommand(cmd)) {
        const target_tag = listCmdTargetTag(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        const sc_tl = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc_tl);
        if (jsIsObj(sc_tl) && getPropInt(ctx, sc_tl, "nodeType", 0) == 1) {
            const sc_tag_tl = getNodeTagLower(ctx, sc_tl, alloc);
            const is_tbl_row_sec = std.mem.eql(u8, sc_tag_tl, "tr") ||
                std.mem.eql(u8, sc_tag_tl, "tbody") ||
                std.mem.eql(u8, sc_tag_tl, "thead") ||
                std.mem.eql(u8, sc_tag_tl, "tfoot");
            if (sc_tag_tl.len > 0) unsafe { alloc.free(sc_tag_tl); }
            if (is_tbl_row_sec && !isNodeInListTag(ctx, sc_tl, target_tag, alloc)) {
                return jsBool(false);
            }
        }

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len == 0) {
            const sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc);
            if (!isNodeEditable(ctx, sc)) return jsBool(false);
            return jsBool(isNodeInListTag(ctx, sc, target_tag, alloc));
        }
        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[i])) continue;
            any_editable = true;
            if (!isNodeInListTag(ctx, texts.items[i], target_tag, alloc)) return jsBool(false);
        }
        return jsBool(any_editable);
    }
    if (std.mem.eql(u8, cmd, "usecss")) {
        return jsBool(false);
    }
    if (std.mem.eql(u8, cmd, "unlink")) {
        return jsBool(false);
    }
    return jsBool(false);
}


@c fn qjs_edit_query_command_indeterm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'queryCommandIndeterm' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) unsafe { alloc.free(cmd); }

    if (isStyleCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        const is_sub_sup = std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript");
        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (is_sub_sup && texts.items.len == 0) {
            const sc_i = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc_i);
            if (isNodeEditable(ctx, sc_i) && getVerticalAlignState(ctx, sc_i) == 3) {
                return jsBool(true);
            }
            return jsBool(false);
        }
        if (!is_sub_sup && texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            if (is_sub_sup && getVerticalAlignState(ctx, t) == 3) return jsBool(true);
            if (isNodeStyledForCommand(ctx, t, cmd)) has_true = true else has_false = true;
            if (has_true && has_false) return jsBool(true);
        }
    }
    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeAlignNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            if (std.mem.eql(u8, getNodeAlignmentValue(ctx, texts.items[i]), target_align)) {
                has_true = true;
            } else {
                has_false = true;
            }
            if (has_true && has_false) return jsBool(true);
        }
    }
    if (isToggleListCommand(cmd)) {
        const target_tag = listCmdTargetTag(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        const sc_tl = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc_tl);
        if (jsIsObj(sc_tl) && getPropInt(ctx, sc_tl, "nodeType", 0) == 1) {
            const sc_tag_tl = getNodeTagLower(ctx, sc_tl, alloc);
            const is_tbl_row_sec = std.mem.eql(u8, sc_tag_tl, "tr") ||
                std.mem.eql(u8, sc_tag_tl, "tbody") ||
                std.mem.eql(u8, sc_tag_tl, "thead") ||
                std.mem.eql(u8, sc_tag_tl, "tfoot");
            if (sc_tag_tl.len > 0) unsafe { alloc.free(sc_tag_tl); }
            if (is_tbl_row_sec && !isNodeInListTag(ctx, sc_tl, target_tag, alloc)) {
                return jsBool(false);
            }
        }

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[i])) continue;
            if (isNodeInListTag(ctx, texts.items[i], target_tag, alloc)) {
                has_true = true;
            } else {
                has_false = true;
            }
            if (has_true && has_false) return jsBool(true);
        }
    }
    if (std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "fontsize") ||
        std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") ||
        std.mem.eql(u8, cmd, "hilitecolor"))
    {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let first_val: []u8 = [];
        defer if (first_val.len > 0) unsafe { alloc.free(first_val); }
        let have_first = false;
        const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            let cur_val: []u8 = [];
            if (std.mem.eql(u8, cmd, "fontname")) {
                if (v := getNodeFontNameValue(ctx, t, alloc)) cur_val = v;
            } else if (std.mem.eql(u8, cmd, "fontsize")) {
                cur_val = unsafe { alloc.dupe(u8, getNodeFontSizeIndetermKey(ctx, t, alloc)) } catch [];
            } else {
                if (v := getNodeColorValue(ctx, t, is_bg, alloc)) cur_val = v;
            }
            if (!have_first) {
                first_val = cur_val;
                have_first = true;
            } else {
                const is_color_ind = std.mem.eql(u8, cmd, "forecolor") || is_bg;
                const diff = if (is_color_ind) !colorsMatchCss(first_val, cur_val) else !std.ascii.eqlIgnoreCase(first_val, cur_val);
                if (cur_val.len > 0) unsafe { alloc.free(cur_val); }
                if (diff) return jsBool(true);
            }
        }
    }
    if (std.mem.eql(u8, cmd, "formatblock")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let first_val: []u8 = [];
        defer if (first_val.len > 0) unsafe { alloc.free(first_val); }
        let have_first = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            let cur_val: []u8 = [];
            if (fb := getNodeFormatBlockValue(ctx, t, alloc)) cur_val = fb;
            if (!have_first) {
                first_val = cur_val;
                have_first = true;
            } else {
                const diff = !std.mem.eql(u8, first_val, cur_val);
                if (cur_val.len > 0) unsafe { alloc.free(cur_val); }
                if (diff) return jsBool(true);
            }
        }
    }
    return jsBool(false);
}


@c fn qjs_edit_query_command_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'queryCommandValue' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) unsafe { alloc.free(cmd); }

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);

    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        return getPropCStr(ctx, st, "defaultParagraphSeparator");
    }
    if (isToggleListCommand(cmd)) {
        return jsNewString(ctx, "");
    }
    if (isJustifyCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeAlignNodes(ctx, range, &texts);

        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                return jsNewString(ctx, getNodeAlignmentValue(ctx, texts.items[i]));
            }
        }
        const sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc) && isNodeEditable(ctx, sc)) {
            return jsNewString(ctx, getNodeAlignmentValue(ctx, sc));
        }
        return jsNewString(ctx, "left");
    }
    if (std.mem.eql(u8, cmd, "formatblock")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let first_val: []u8 = [];
        defer if (first_val.len > 0) unsafe { alloc.free(first_val); }
        let have_first = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            let cur_val: []u8 = [];
            if (fb := getNodeFormatBlockValue(ctx, t, alloc)) cur_val = fb;
            if (!have_first) {
                first_val = cur_val;
                have_first = true;
            } else {
                const diff = !std.mem.eql(u8, first_val, cur_val);
                if (cur_val.len > 0) unsafe { alloc.free(cur_val); }
                if (diff) return jsNewString(ctx, "");
            }
        }
        if (have_first) {
            return jsNewString(ctx, first_val);
        }
        const sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc) && isNodeEditable(ctx, sc)) {
            if (fb := getNodeFormatBlockValue(ctx, sc, alloc)) {
                defer unsafe { alloc.free(fb); }
                return jsNewString(ctx, fb);
            }
        }
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, cmd, "fontname")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, "fontname", alloc)) {
                defer unsafe { alloc.free(ov); }
                return jsNewString(ctx, ov);
            }
        }
        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        if (fn_val := getNodeFontNameValue(ctx, target_node, alloc)) {
            defer unsafe { alloc.free(fn_val); }
            return jsNewString(ctx, fn_val);
        }
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, "fontsize", alloc)) {
                defer unsafe { alloc.free(ov); }
                return jsNewString(ctx, ov);
            }
        }
        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        return jsNewString(ctx, getNodeFontSizeValue(ctx, target_node, alloc));
    }
    if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, cmd, alloc)) {
                defer unsafe { alloc.free(ov); }
                const norm = normalizeColorForCommand(ov, alloc);
                if (norm.len > 0) {
                    defer unsafe { alloc.free(norm); }
                    return jsNewString(ctx, norm);
                }
                return jsNewString(ctx, ov);
            }
        }
        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (cv := getNodeColorValue(ctx, target_node, is_bg, alloc)) {
            defer unsafe { alloc.free(cv); }
            return jsNewString(ctx, cv);
        }
        return jsNewString(ctx, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)");
    }
    return jsNewString(ctx, "");
}


fn isNodeConnectedToDoc(ctx: *JSContext, node: JSValue, doc: JSValue): bool {
    if (!jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 512) : (steps += 1) {
        if (jsIsObj(doc) && jsStrictEq(cur, doc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 9) {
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


fn jsStrEqualsCStr(ctx: *JSContext, v: JSValue, target: []const u8): bool {
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    return std.mem.eql(u8, unsafe { ptr.?[0..len] }, target);
}


fn jsStrEquals(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (a.tag != JS_TAG_STRING || b.tag != JS_TAG_STRING) return false;
    let len_a: usize = 0;
    const ptr_a = JS_ToCStringLen2(ctx, &len_a, a, 0);
    if (ptr_a == null) return false;
    defer JS_FreeCString(ctx, ptr_a);
    let len_b: usize = 0;
    const ptr_b = JS_ToCStringLen2(ctx, &len_b, b, 0);
    if (ptr_b == null) return false;
    defer JS_FreeCString(ctx, ptr_b);
    return std.mem.eql(u8, unsafe { ptr_a.?[0..len_a] }, unsafe { ptr_b.?[0..len_b] });
}


fn pushSnapshotUndoEntry(ctx: *JSContext, st: JSValue, host: JSValue, before_html: JSValue, after_html: JSValue) {
    if (!jsIsObj(host)) return;
    if (before_html.tag != JS_TAG_STRING || after_html.tag != JS_TAG_STRING) return;
    if (jsStrEquals(ctx, before_html, after_html)) return;
    const undo_stack = getOrInitStackProp(ctx, st, "undoStack");
    defer JS_FreeValue(ctx, undo_stack);
    const entry = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "kind", jsNewString(ctx, "snapshot"));
        * = JS_SetPropertyStr(ctx, entry, "host", JS_DupValue(ctx, host));
        * = JS_SetPropertyStr(ctx, entry, "beforeHTML", JS_DupValue(ctx, before_html));
        * = JS_SetPropertyStr(ctx, entry, "afterHTML", JS_DupValue(ctx, after_html));
    }
    const push_fn = getPropCStr(ctx, undo_stack, "push");
    if (JS_IsFunction(ctx, push_fn)) {
        let pa: [1]JSValue = [entry];
        const pr = unsafe { JS_Call(ctx, push_fn, undo_stack, 1, @ptrCast(&pa[0])) };
        if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    JS_FreeValue(ctx, entry);
    // Clear redoStack on new edit
    const empty_redo = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, st, "redoStack", empty_redo); }
}


fn performUndoOrRedo(ctx: *JSContext, doc: JSValue, st: JSValue, is_redo: bool): bool {
    const src_stack = if (is_redo) getOrInitStackProp(ctx, st, "redoStack") else getOrInitStackProp(ctx, st, "undoStack");
    const dst_stack = if (is_redo) getOrInitStackProp(ctx, st, "undoStack") else getOrInitStackProp(ctx, st, "redoStack");
    defer JS_FreeValue(ctx, src_stack);
    defer JS_FreeValue(ctx, dst_stack);

    const slen = getPropInt(ctx, src_stack, "length", 0);
    if (slen <= 0) return false;

    const pop_fn = getPropCStr(ctx, src_stack, "pop");
    defer JS_FreeValue(ctx, pop_fn);
    if (!JS_IsFunction(ctx, pop_fn)) return false;
    let dummy: [1]JSValue = [jsUndefined()];
    const entry = unsafe { JS_Call(ctx, pop_fn, src_stack, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(entry)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, entry);
    if (!jsIsObj(entry)) return false;

    const kind = getPropCStr(ctx, entry, "kind");
    defer JS_FreeValue(ctx, kind);
    if (jsStrEqualsCStr(ctx, kind, "snapshot")) {
        const host = getPropCStr(ctx, entry, "host");
        defer JS_FreeValue(ctx, host);
        if (!jsIsObj(host) || !isNodeConnectedToDoc(ctx, host, doc)) return false;
        const target_html = if (is_redo) getPropCStr(ctx, entry, "afterHTML") else getPropCStr(ctx, entry, "beforeHTML");
        defer JS_FreeValue(ctx, target_html);
        if (target_html.tag != JS_TAG_STRING) return false;
        const sr = unsafe { JS_SetPropertyStr(ctx, host, "innerHTML", JS_DupValue(ctx, target_html)) };
        if (sr < 0) {
            * = JS_GetException(ctx);
            return false;
        }
        const push_fn_s = getPropCStr(ctx, dst_stack, "push");
        if (JS_IsFunction(ctx, push_fn_s)) {
            let pa_s: [1]JSValue = [entry];
            const pr_s = unsafe { JS_Call(ctx, push_fn_s, dst_stack, 1, @ptrCast(&pa_s[0])) };
            if (jsIsException(pr_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr_s);
        }
        JS_FreeValue(ctx, push_fn_s);
        return true;
    }

    const parent = getPropCStr(ctx, entry, "parent");
    const nodes = getPropCStr(ctx, entry, "nodes");
    const next_sib = getPropCStr(ctx, entry, "nextSibling");
    defer JS_FreeValue(ctx, parent);
    defer JS_FreeValue(ctx, nodes);
    defer JS_FreeValue(ctx, next_sib);

    const nlen = if (jsIsObj(nodes)) getPropInt(ctx, nodes, "length", 0) else 0;
    if (!is_redo) {
        let i: i32 = 0;
        while (i < nlen) : (i += 1) {
            const n = unsafe { JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i))) };
            if (jsIsObj(n)) {
                const np = getPropCStr(ctx, n, "parentNode");
                if (jsIsObj(np)) {
                    const rem_fn = getPropCStr(ctx, np, "removeChild");
                    if (JS_IsFunction(ctx, rem_fn)) {
                        let ra: [1]JSValue = [n];
                        const rr = unsafe { JS_Call(ctx, rem_fn, np, 1, @ptrCast(&ra[0])) };
                        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                    }
                    JS_FreeValue(ctx, rem_fn);
                }
                JS_FreeValue(ctx, np);
            }
            JS_FreeValue(ctx, n);
        }
    } else {
        if (isNodeConnectedToDoc(ctx, parent, doc)) {
            let ref_node = jsNull();
            if (jsIsObj(next_sib)) {
                const nsp = getPropCStr(ctx, next_sib, "parentNode");
                if (jsIsObj(nsp) && jsStrictEq(nsp, parent)) {
                    ref_node = JS_DupValue(ctx, next_sib);
                }
                JS_FreeValue(ctx, nsp);
            }
            defer JS_FreeValue(ctx, ref_node);
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            if (JS_IsFunction(ctx, ins_fn)) {
                let i: i32 = 0;
                while (i < nlen) : (i += 1) {
                    const n = unsafe { JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i))) };
                    if (jsIsObj(n)) {
                        let ia: [2]JSValue = [n, ref_node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    }
                    JS_FreeValue(ctx, n);
                }
            }
            JS_FreeValue(ctx, ins_fn);
        }
    }

    const push_fn = getPropCStr(ctx, dst_stack, "push");
    if (JS_IsFunction(ctx, push_fn)) {
        let pa: [1]JSValue = [entry];
        const pr = unsafe { JS_Call(ctx, push_fn, dst_stack, 1, @ptrCast(&pa[0])) };
        if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    return true;
}


@c fn qjs_edit_exec_command(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!editRequireDocumentBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'execCommand' on 'Document': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) unsafe { alloc.free(cmd); }

    if (!isSupportedEditingCommand(cmd)) return jsBool(false);

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const value = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    let checked_insert_html = jsUndefined();
    let has_checked_insert_html = false;
    defer if (has_checked_insert_html) JS_FreeValue(ctx, checked_insert_html);
    if (std.mem.eql(u8, cmd, "inserthtml")) {
        checked_insert_html = ttRequireHtml(ctx, value, "Document execCommand");
        if (jsIsException(checked_insert_html)) return jsException();
        has_checked_insert_html = true;
    }

    if (std.mem.eql(u8, cmd, "stylewithcss")) {
        let is_false = false;
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                is_false = std.mem.eql(u8, vs, "false");
                unsafe { alloc.free(vs); }
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(!is_false)); }
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "usecss")) {
        let is_false = false;
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                is_false = std.mem.eql(u8, vs, "false");
                unsafe { alloc.free(vs); }
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(is_false)); }
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                defer unsafe { alloc.free(vs); }
                if (std.mem.eql(u8, vs, "p") || std.mem.eql(u8, vs, "div")) {
                    unsafe { * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, vs)); }
                    return jsBool(true);
                }
            }
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "inserttext")) {
        const doc_it0 = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc_it0);
        const ae_it0 = if (jsIsObj(doc_it0)) getPropCStr(ctx, doc_it0, "activeElement") else jsNull();
        defer JS_FreeValue(ctx, ae_it0);
        if (jsIsObj(ae_it0)) {
            const ae_tag = getNodeTagLower(ctx, ae_it0, alloc);
            const is_form_ctrl = std.mem.eql(u8, ae_tag, "input") || std.mem.eql(u8, ae_tag, "textarea");
            if (ae_tag.len > 0) unsafe { alloc.free(ae_tag); }
            if (is_form_ctrl) {
                const dis_v = getPropCStr(ctx, ae_it0, "disabled");
                const ro_v = getPropCStr(ctx, ae_it0, "readOnly");
                const blocked = jsToBool(ctx, dis_v) || jsToBool(ctx, ro_v);
                JS_FreeValue(ctx, dis_v);
                JS_FreeValue(ctx, ro_v);
                if (blocked) return jsBool(false);
                let ins_s: []u8 = [];
                if (!jsIsUndefined(value) && !jsIsNull(value)) {
                    if (vs := valueToSlice(ctx, value, alloc)) ins_s = vs;
                }
                defer if (ins_s.len > 0) unsafe { alloc.free(ins_s); }
                const cur_v = getPropCStr(ctx, ae_it0, "value");
                let cur_s: []u8 = [];
                if (!jsIsUndefined(cur_v) && !jsIsNull(cur_v)) {
                    if (cs := valueToSlice(ctx, cur_v, alloc)) cur_s = cs;
                }
                JS_FreeValue(ctx, cur_v);
                defer if (cur_s.len > 0) unsafe { alloc.free(cur_s); }
                const ss_v = getPropCStr(ctx, ae_it0, "selectionStart");
                const se_v = getPropCStr(ctx, ae_it0, "selectionEnd");
                let ss_i: i32 = @intCast(cur_s.len);
                let se_i: i32 = @intCast(cur_s.len);
                if (!jsIsNull(ss_v) && !jsIsUndefined(ss_v)) { * = JS_ToInt32(ctx, &ss_i, ss_v); }
                if (!jsIsNull(se_v) && !jsIsUndefined(se_v)) { * = JS_ToInt32(ctx, &se_i, se_v); }
                JS_FreeValue(ctx, ss_v);
                JS_FreeValue(ctx, se_v);
                let s_idx: usize = if (ss_i < 0) 0 else @min(@as(usize, @intCast(ss_i)), cur_s.len);
                let e_idx: usize = if (se_i < 0) s_idx else @min(@as(usize, @intCast(se_i)), cur_s.len);
                if (e_idx < s_idx) e_idx = s_idx;
                let nb = OwnedBytes.init(alloc);
                defer nb.deinit();
                * = nb.appendSlice(cur_s[0..s_idx]) catch {};
                * = nb.appendSlice(ins_s) catch {};
                * = nb.appendSlice(cur_s[e_idx..]) catch {};
                unsafe {
                    * = JS_SetPropertyStr(ctx, ae_it0, "value", jsNewString(ctx, nb.items));
                    const new_pos: i32 = @intCast(s_idx + ins_s.len);
                    * = JS_SetPropertyStr(ctx, ae_it0, "selectionStart", jsInt(new_pos));
                    * = JS_SetPropertyStr(ctx, ae_it0, "selectionEnd", jsInt(new_pos));
                }
                const g_ev = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_ev);
                const ie_ctor = getPropCStr(ctx, g_ev, "InputEvent");
                defer JS_FreeValue(ctx, ie_ctor);
                const ev_init = JS_NewObject(ctx);
                defer JS_FreeValue(ctx, ev_init);
                unsafe {
                    * = JS_SetPropertyStr(ctx, ev_init, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init, "cancelable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, ev_init, "inputType", jsNewString(ctx, "insertText"));
                    * = JS_SetPropertyStr(ctx, ev_init, "data", jsNewString(ctx, ins_s));
                }
                const ev_type_s = jsNewString(ctx, "input");
                defer JS_FreeValue(ctx, ev_type_s);
                let ev_args: [2]JSValue = [ev_type_s, ev_init];
                const ev_obj = if (JS_IsFunction(ctx, ie_ctor))
                    JS_CallConstructor(ctx, ie_ctor, 2, &ev_args)
                else
                    jsUndefined();
                if (jsIsObj(ev_obj)) {
                    const disp_fn = getPropCStr(ctx, ae_it0, "dispatchEvent");
                    if (JS_IsFunction(ctx, disp_fn)) {
                        let dargs: [1]JSValue = [ev_obj];
                        const dr = unsafe { JS_Call(ctx, disp_fn, ae_it0, 1, &dargs) };
                        JS_FreeValue(ctx, dr);
                    }
                    JS_FreeValue(ctx, disp_fn);
                }
                JS_FreeValue(ctx, ev_obj);
                return jsBool(true);
            } else if (isNodeEditable(ctx, ae_it0)) {
                const existing_rng = getActiveEditingRange(ctx, this_val);
                let has_editable_rng = false;
                if (jsIsObj(existing_rng)) {
                    const sc_it = getPropCStr(ctx, existing_rng, "startContainer");
                    const ec_it = getPropCStr(ctx, existing_rng, "endContainer");
                    has_editable_rng = isNodeEditable(ctx, sc_it) && isNodeEditable(ctx, ec_it);
                    JS_FreeValue(ctx, sc_it);
                    JS_FreeValue(ctx, ec_it);
                }
                JS_FreeValue(ctx, existing_rng);
                if (!has_editable_rng) {
                    let ins_ce: []u8 = [];
                    if (!jsIsUndefined(value) && !jsIsNull(value)) {
                        if (vs := valueToSlice(ctx, value, alloc)) ins_ce = vs;
                    }
                    defer if (ins_ce.len > 0) unsafe { alloc.free(ins_ce); }
                    const ctn_fn = getPropCStr(ctx, doc_it0, "createTextNode");
                    const app_fn = getPropCStr(ctx, ae_it0, "appendChild");
                    if (JS_IsFunction(ctx, ctn_fn) && JS_IsFunction(ctx, app_fn)) {
                        let t_arg: [1]JSValue = [jsNewString(ctx, ins_ce)];
                        const tn = unsafe { JS_Call(ctx, ctn_fn, doc_it0, 1, &t_arg) };
                        JS_FreeValue(ctx, t_arg[0]);
                        if (jsIsObj(tn)) {
                            let a_arg: [1]JSValue = [tn];
                            const ar = unsafe { JS_Call(ctx, app_fn, ae_it0, 1, &a_arg) };
                            JS_FreeValue(ctx, ar);
                        }
                        JS_FreeValue(ctx, tn);
                    }
                    JS_FreeValue(ctx, ctn_fn);
                    JS_FreeValue(ctx, app_fn);
                    const g_ev3 = JS_GetGlobalObject(ctx);
                    defer JS_FreeValue(ctx, g_ev3);
                    const ie_ctor3 = getPropCStr(ctx, g_ev3, "InputEvent");
                    defer JS_FreeValue(ctx, ie_ctor3);
                    const ev_init3 = JS_NewObject(ctx);
                    defer JS_FreeValue(ctx, ev_init3);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, ev_init3, "bubbles", jsBool(true));
                        * = JS_SetPropertyStr(ctx, ev_init3, "cancelable", jsBool(false));
                        * = JS_SetPropertyStr(ctx, ev_init3, "inputType", jsNewString(ctx, "insertText"));
                        * = JS_SetPropertyStr(ctx, ev_init3, "data", jsNewString(ctx, ins_ce));
                    }
                    const ev_type_s3 = jsNewString(ctx, "input");
                    defer JS_FreeValue(ctx, ev_type_s3);
                    let ev_args3: [2]JSValue = [ev_type_s3, ev_init3];
                    const ev_obj3 = if (JS_IsFunction(ctx, ie_ctor3))
                        JS_CallConstructor(ctx, ie_ctor3, 2, &ev_args3)
                    else
                        jsUndefined();
                    if (jsIsObj(ev_obj3)) {
                        const disp_fn3 = getPropCStr(ctx, ae_it0, "dispatchEvent");
                        if (JS_IsFunction(ctx, disp_fn3)) {
                            let dargs3: [1]JSValue = [ev_obj3];
                            const dr3 = unsafe { JS_Call(ctx, disp_fn3, ae_it0, 1, &dargs3) };
                            JS_FreeValue(ctx, dr3);
                        }
                        JS_FreeValue(ctx, disp_fn3);
                    }
                    JS_FreeValue(ctx, ev_obj3);
                    return jsBool(true);
                }
            }
        }
    }

    if (std.mem.eql(u8, cmd, "selectall")) {
        const sel = getSelectionObj(ctx, this_val);
        defer JS_FreeValue(ctx, sel);

        let root = jsNull();
        const ae = getPropCStr(ctx, this_val, "activeElement");
        if (jsIsObj(ae) && isNodeEditable(ctx, ae)) {
            root = ae;
        } else {
            JS_FreeValue(ctx, ae);
            const body = getPropCStr(ctx, this_val, "body");
            if (jsIsObj(body)) {
                root = body;
            } else {
                JS_FreeValue(ctx, body);
                root = getPropCStr(ctx, this_val, "documentElement");
            }
        }
        defer JS_FreeValue(ctx, root);

        const cr_fn = getPropCStr(ctx, this_val, "createRange");
        defer JS_FreeValue(ctx, cr_fn);
        if (jsIsObj(sel) && jsIsObj(root) && JS_IsFunction(ctx, cr_fn)) {
            let dummy2: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, cr_fn, this_val, 0, @ptrCast(&dummy2[0])) };
            if (jsIsException(r)) {
                * = JS_GetException(ctx);
                return jsBool(false);
            }
            defer JS_FreeValue(ctx, r);

            const snc = getPropCStr(ctx, r, "selectNodeContents");
            const rar = getPropCStr(ctx, sel, "removeAllRanges");
            const ar = getPropCStr(ctx, sel, "addRange");
            defer JS_FreeValue(ctx, snc);
            defer JS_FreeValue(ctx, rar);
            defer JS_FreeValue(ctx, ar);

            if (JS_IsFunction(ctx, snc)) {
                let a1: [1]JSValue = [root];
                const rr = unsafe { JS_Call(ctx, snc, r, 1, @ptrCast(&a1[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            if (JS_IsFunction(ctx, rar)) {
                let dummy3: [1]JSValue = [jsUndefined()];
                const rr = unsafe { JS_Call(ctx, rar, sel, 0, @ptrCast(&dummy3[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            if (JS_IsFunction(ctx, ar)) {
                let a2: [1]JSValue = [r];
                const rr = unsafe { JS_Call(ctx, ar, sel, 1, @ptrCast(&a2[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "copy")) {
        const sel = getSelectionObj(ctx, this_val);
        defer JS_FreeValue(ctx, sel);
        let clip_val = jsNewString(ctx, "");
        if (jsIsObj(sel)) {
            const to_str = getPropCStr(ctx, sel, "toString");
            if (JS_IsFunction(ctx, to_str)) {
                let dummy4: [1]JSValue = [jsUndefined()];
                const s_val = unsafe { JS_Call(ctx, to_str, sel, 0, @ptrCast(&dummy4[0])) };
                if (jsIsException(s_val)) {
                    * = JS_GetException(ctx);
                } else if (jsToBool(ctx, s_val)) {
                    JS_FreeValue(ctx, clip_val);
                    clip_val = s_val;
                } else {
                    JS_FreeValue(ctx, s_val);
                }
            }
            JS_FreeValue(ctx, to_str);
        }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const gt = getPropCStr(ctx, g, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (jsIsObj(gt)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_clipboard_text", clip_val); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_clipboard_text", clip_val); }
        }
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "undo") || std.mem.eql(u8, cmd, "redo")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        return jsBool(performUndoOrRedo(ctx, doc, st, std.mem.eql(u8, cmd, "redo")));
    }

    if (std.mem.eql(u8, cmd, "delete") || std.mem.eql(u8, cmd, "forwarddelete")) {
        const doc_tc = getDocForEditing(ctx, this_val);
        const handled_tc = delExecCommandOnTextControl(ctx, doc_tc, std.mem.eql(u8, cmd, "forwarddelete"), alloc);
        JS_FreeValue(ctx, doc_tc);
        if (handled_tc) return jsBool(true);
    }

    const range = getActiveEditingRange(ctx, this_val);
    defer JS_FreeValue(ctx, range);
    if (!jsIsObj(range)) return jsBool(false);
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    if (!isNodeEditable(ctx, sc) || !isNodeEditable(ctx, ec)) return jsBool(false);

    const tag_name = commandTagName(cmd);
    if (tag_name.len > 0) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const this_ce = getPropCStr(ctx, this_val, "createElement");
        const has_this_ce = JS_IsFunction(ctx, this_ce);
        JS_FreeValue(ctx, this_ce);

        let doc = jsUndefined();
        if (jsIsObj(this_val) && has_this_ce) {
            doc = JS_DupValue(ctx, this_val);
        } else {
            doc = getPropCStr(ctx, g, "document");
        }
        defer JS_FreeValue(ctx, doc);

        const ce_fn = getPropCStr(ctx, doc, "createElement");
        const ct_fn = getPropCStr(ctx, doc, "createTextNode");
        defer JS_FreeValue(ctx, ce_fn);
        defer JS_FreeValue(ctx, ct_fn);

        const swc_v_s = getPropCStr(ctx, st, "styleWithCSS");
        const style_with_css_s = jsToBool(ctx, swc_v_s);
        JS_FreeValue(ctx, swc_v_s);

        syncOverridesWithRange(ctx, st, range);
        const sc_so = getPropInt(ctx, range, "startOffset", 0);
        const ec_eo = getPropInt(ctx, range, "endOffset", 0);
        if (jsStrictEq(sc, ec) && sc_so == ec_eo) {
            if (!isNodeEditable(ctx, sc)) return jsBool(false);
            let cur_state = isNodeStyledForCommand(ctx, sc, cmd);
            if (ov := getStyleOverride(ctx, st, cmd)) {
                cur_state = ov;
            }
            setStyleOverride(ctx, st, cmd, !cur_state);
            recordOverrideRange(ctx, st, range);
            return jsBool(true);
        }

        // Check if all editable text nodes in range are ALREADY styled -> toggle OFF
        let pre_texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &pre_texts);
        collectRangeTextNodes(ctx, range, &pre_texts);
        let any_editable_t = false;
        let all_styled_t = true;
        let pi: usize = 0;
        while (pi < pre_texts.items.len) : (pi += 1) {
            if (!isNodeEditable(ctx, pre_texts.items[pi])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, pre_texts.items[pi])) continue;
            any_editable_t = true;
            if (!isNodeStyledForCommand(ctx, pre_texts.items[pi], cmd)) {
                all_styled_t = false;
                break;
            }
        }
        if (!any_editable_t) {
            let cur_state = isNodeStyledForCommand(ctx, sc, cmd);
            if (ov := getStyleOverride(ctx, st, cmd)) {
                cur_state = ov;
            }
            setStyleOverride(ctx, st, cmd, !cur_state);
            recordOverrideRange(ctx, st, range);
            return jsBool(true);
        }
        clearStyleOverride(ctx, st, cmd);
        if (any_editable_t && all_styled_t) {
            const r_so_off = getPropInt(ctx, range, "startOffset", 0);
            const r_eo_off = getPropInt(ctx, range, "endOffset", 0);
            let sel_nodes = ManagedVec<JSValue>.init(alloc);
            defer freeJSValueList(ctx, &sel_nodes);
            let si: usize = 0;
            while (si < pre_texts.items.len) : (si += 1) {
                const t = pre_texts.items[si];
                if (!isNodeEditable(ctx, t)) continue;
                if (jsStrictEq(t, sc) && jsStrictEq(t, ec)) {
                    const data_v = getPropCStr(ctx, t, "data");
                    let full_s: []u8 = [];
                    if (!jsIsUndefined(data_v)) {
                        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
                    }
                    JS_FreeValue(ctx, data_v);
                    defer if (full_s.len > 0) unsafe { alloc.free(full_s); }
                    const flen = utf16LenOfUtf8(full_s);
                    const c_so = if (r_so_off < 0) @as(i32, 0) else if (r_so_off > flen) flen else r_so_off;
                    const c_eo = if (r_eo_off < c_so) c_so else if (r_eo_off > flen) flen else r_eo_off;
                    if (c_eo > c_so && (c_so > 0 || c_eo < flen)) {
                        const t_parent = getPropCStr(ctx, t, "parentNode");
                        defer JS_FreeValue(ctx, t_parent);
                        const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                        const rem_fn = getPropCStr(ctx, t_parent, "removeChild");
                        defer JS_FreeValue(ctx, ins_fn);
                        defer JS_FreeValue(ctx, rem_fn);
                        if (jsIsObj(t_parent) && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                            const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
                            const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
                            const before = full_s[0..u_so];
                            const selected = full_s[u_so..u_eo];
                            const after = full_s[u_eo..full_s.len];
                            if (before.len > 0) {
                                const bj = jsNewString(ctx, before);
                                let ba: [1]JSValue = [bj];
                                const bn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ba[0])) };
                                JS_FreeValue(ctx, bj);
                                if (!jsIsException(bn)) {
                                    let ia: [2]JSValue = [bn, t];
                                    const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                    JS_FreeValue(ctx, bn);
                                } else * = JS_GetException(ctx);
                            }
                            const sj = jsNewString(ctx, selected);
                            let sa: [1]JSValue = [sj];
                            const sn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
                            JS_FreeValue(ctx, sj);
                            if (!jsIsException(sn)) {
                                let ia2: [2]JSValue = [sn, t];
                                const ir2 = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia2[0])) };
                                if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                                if (after.len > 0) {
                                    const aj = jsNewString(ctx, after);
                                    let aa: [1]JSValue = [aj];
                                    const an = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&aa[0])) };
                                    JS_FreeValue(ctx, aj);
                                    if (!jsIsException(an)) {
                                        let ia3: [2]JSValue = [an, t];
                                        const ir3 = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia3[0])) };
                                        if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                                        JS_FreeValue(ctx, an);
                                    } else * = JS_GetException(ctx);
                                }
                                if (JS_IsFunction(ctx, rem_fn)) {
                                    let ra: [1]JSValue = [t];
                                    const rr = unsafe { JS_Call(ctx, rem_fn, t_parent, 1, @ptrCast(&ra[0])) };
                                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                }
                                sel_nodes.push(sn) catch JS_FreeValue(ctx, sn);
                                continue;
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                    }
                    sel_nodes.push(JS_DupValue(ctx, t)) catch {};
                } else {
                    const split_n = splitTextNodeBoundary(ctx, doc, t, sc, r_so_off, ec, r_eo_off);
                    sel_nodes.push(split_n) catch JS_FreeValue(ctx, split_n);
                }
            }
            let ui: usize = 0;
            while (ui < sel_nodes.items.len) : (ui += 1) {
                unwrapStyleAncestorForNode(ctx, doc, sel_nodes.items[ui], cmd, &sel_nodes, style_with_css_s);
            }
            if (sel_nodes.items.len > 0) {
                const first_s = sel_nodes.items[0];
                const last_s = sel_nodes.items[sel_nodes.items.len - 1];
                const last_len = getNodeTextLen(ctx, last_s);
                setRangeEndpoints(ctx, range, first_s, 0, last_s, last_len);
            }
            return jsBool(true);
        }

        const is_sub_sup_cmd = std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript");
        if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && !(is_sub_sup_cmd && hasAnyVerticalAlignAncestor(ctx, sc))) {
            const text_node = sc;
            let parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);

            const data_v = getPropCStr(ctx, text_node, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            } else {
                const tc_v = getPropCStr(ctx, text_node, "textContent");
                if (jsToBool(ctx, tc_v)) {
                    if (s := valueToSlice(ctx, tc_v, alloc)) full_s = s;
                }
                JS_FreeValue(ctx, tc_v);
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) unsafe { alloc.free(full_s); }

            const r_so = getPropInt(ctx, range, "startOffset", 0);
            const r_eo = getPropInt(ctx, range, "endOffset", 0);
            const flen = utf16LenOfUtf8(full_s);
            const so = if (r_so < 0) @as(i32, 0) else if (r_so > flen) flen else r_so;
            const eo = if (r_eo < so) so else if (r_eo > flen) flen else r_eo;

            if (eo > so && jsIsObj(parent) && JS_IsFunction(ctx, ce_fn)) {
                if (std.mem.eql(u8, cmd, "strikethrough")) {
                    const st_ptag = getNodeTagLower(ctx, parent, alloc);
                    const is_s_tag_ov = (std.mem.eql(u8, st_ptag, "s") || std.mem.eql(u8, st_ptag, "strike")) &&
                        elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc);
                    if (is_s_tag_ov) {
                        const sfc_ov = getPropCStr(ctx, parent, "firstChild");
                        const slc_ov = getPropCStr(ctx, parent, "lastChild");
                        const sole_ov = jsIsObj(sfc_ov) && jsIsObj(slc_ov) && jsStrictEq(sfc_ov, slc_ov);
                        JS_FreeValue(ctx, sfc_ov);
                        JS_FreeValue(ctx, slc_ov);
                        if (sole_ov) {
                            if (tds_ov2 := getElemTextDecoLower(ctx, parent, alloc)) {
                                const ov_has_lt = std.mem.indexOf(u8, tds_ov2, "line-through") != null;
                                const ov_has_ul = std.mem.indexOf(u8, tds_ov2, "underline") != null;
                                const ov_has_ov = std.mem.indexOf(u8, tds_ov2, "overline") != null;
                                unsafe { alloc.free(tds_ov2); }
                                if (!ov_has_lt && (ov_has_ul || ov_has_ov)) {
                                    const gp_ov = getPropCStr(ctx, parent, "parentNode");
                                    defer JS_FreeValue(ctx, gp_ov);
                                    if (jsIsObj(gp_ov) && JS_IsFunction(ctx, ct_fn)) {
                                        const u_so_ov = utf16OffsetToUtf8Byte(full_s, so);
                                        const u_eo_ov = utf16OffsetToUtf8Byte(full_s, eo);
                                        const bef_ov = full_s[0..u_so_ov];
                                        const sel_ov = full_s[u_so_ov..u_eo_ov];
                                        const aft_ov = full_s[u_eo_ov..full_s.len];
                                        const orig_st_ov = callGetAttributeLower(ctx, parent, "style", alloc);
                                        const ins_gp_ov = getPropCStr(ctx, gp_ov, "insertBefore");
                                        const rem_gp_ov = getPropCStr(ctx, gp_ov, "removeChild");
                                        defer JS_FreeValue(ctx, ins_gp_ov);
                                        defer JS_FreeValue(ctx, rem_gp_ov);
                                        if (bef_ov.len > 0 && JS_IsFunction(ctx, ins_gp_ov)) {
                                            const b_tag_j = jsNewString(ctx, st_ptag);
                                            let b_ca: [1]JSValue = [b_tag_j];
                                            const b_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&b_ca[0])) };
                                            JS_FreeValue(ctx, b_tag_j);
                                            if (jsIsObj(b_el) && !jsIsException(b_el)) {
                                                if (osv := orig_st_ov) callSetAttribute(ctx, b_el, "style", osv);
                                                const b_tx_j = jsNewString(ctx, bef_ov);
                                                let bt_ca: [1]JSValue = [b_tx_j];
                                                const b_tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&bt_ca[0])) };
                                                JS_FreeValue(ctx, b_tx_j);
                                                const app_b = getPropCStr(ctx, b_el, "appendChild");
                                                if (JS_IsFunction(ctx, app_b) && !jsIsException(b_tn)) {
                                                    let aba: [1]JSValue = [b_tn];
                                                    const abr = unsafe { JS_Call(ctx, app_b, b_el, 1, @ptrCast(&aba[0])) };
                                                    if (jsIsException(abr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, abr);
                                                }
                                                if (jsIsException(b_tn)) * = JS_GetException(ctx) else JS_FreeValue(ctx, b_tn);
                                                JS_FreeValue(ctx, app_b);
                                                let iba: [2]JSValue = [b_el, parent];
                                                const ibr = unsafe { JS_Call(ctx, ins_gp_ov, gp_ov, 2, @ptrCast(&iba[0])) };
                                                if (jsIsException(ibr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ibr);
                                                JS_FreeValue(ctx, b_el);
                                            } else if (jsIsException(b_el)) {
                                                * = JS_GetException(ctx);
                                            }
                                        }
                                        const m_outer_tag: []const u8 = if (style_with_css_s)
                                            "span"
                                        else if (ov_has_ul && !ov_has_ov)
                                            "u"
                                        else
                                            "span";
                                        const m_outer_j = jsNewString(ctx, m_outer_tag);
                                        let m_ca: [1]JSValue = [m_outer_j];
                                        const m_outer = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&m_ca[0])) };
                                        JS_FreeValue(ctx, m_outer_j);
                                        if (jsIsObj(m_outer) && !jsIsException(m_outer) && JS_IsFunction(ctx, ins_gp_ov)) {
                                            if (style_with_css_s) {
                                                const css_td: []const u8 = if (ov_has_ul && ov_has_ov)
                                                    "text-decoration-line: underline overline line-through"
                                                else if (ov_has_ul)
                                                    "text-decoration-line: underline line-through"
                                                else
                                                    "text-decoration-line: overline line-through";
                                                callSetAttribute(ctx, m_outer, "style", css_td);
                                            } else if (!(ov_has_ul && !ov_has_ov)) {
                                                const css_ov_only: []const u8 = if (ov_has_ul && ov_has_ov)
                                                    "text-decoration-line: underline overline"
                                                else
                                                    "text-decoration-line: overline";
                                                callSetAttribute(ctx, m_outer, "style", css_ov_only);
                                            }
                                            const m_tx_j = jsNewString(ctx, sel_ov);
                                            let mt_ca: [1]JSValue = [m_tx_j];
                                            const m_tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&mt_ca[0])) };
                                            JS_FreeValue(ctx, m_tx_j);
                                            if (!jsIsException(m_tn)) {
                                                if (style_with_css_s) {
                                                    const app_m = getPropCStr(ctx, m_outer, "appendChild");
                                                    if (JS_IsFunction(ctx, app_m)) {
                                                        let ama: [1]JSValue = [m_tn];
                                                        const amr = unsafe { JS_Call(ctx, app_m, m_outer, 1, @ptrCast(&ama[0])) };
                                                        if (jsIsException(amr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, amr);
                                                    }
                                                    JS_FreeValue(ctx, app_m);
                                                } else {
                                                    const sk_j = jsNewString(ctx, "strike");
                                                    let sk_ca: [1]JSValue = [sk_j];
                                                    const sk_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sk_ca[0])) };
                                                    JS_FreeValue(ctx, sk_j);
                                                    if (jsIsObj(sk_el) && !jsIsException(sk_el)) {
                                                        const app_sk = getPropCStr(ctx, sk_el, "appendChild");
                                                        if (JS_IsFunction(ctx, app_sk)) {
                                                            let ska: [1]JSValue = [m_tn];
                                                            const skr = unsafe { JS_Call(ctx, app_sk, sk_el, 1, @ptrCast(&ska[0])) };
                                                            if (jsIsException(skr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, skr);
                                                        }
                                                        JS_FreeValue(ctx, app_sk);
                                                        const app_m2 = getPropCStr(ctx, m_outer, "appendChild");
                                                        if (JS_IsFunction(ctx, app_m2)) {
                                                            let ama2: [1]JSValue = [sk_el];
                                                            const amr2 = unsafe { JS_Call(ctx, app_m2, m_outer, 1, @ptrCast(&ama2[0])) };
                                                            if (jsIsException(amr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, amr2);
                                                        }
                                                        JS_FreeValue(ctx, app_m2);
                                                        JS_FreeValue(ctx, sk_el);
                                                    } else if (jsIsException(sk_el)) {
                                                        * = JS_GetException(ctx);
                                                    }
                                                }
                                                let ima: [2]JSValue = [m_outer, parent];
                                                const imr = unsafe { JS_Call(ctx, ins_gp_ov, gp_ov, 2, @ptrCast(&ima[0])) };
                                                if (jsIsException(imr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, imr);
                                                setRangeEndpoints(ctx, range, m_tn, 0, m_tn, eo - so);
                                                JS_FreeValue(ctx, m_tn);
                                            } else {
                                                * = JS_GetException(ctx);
                                            }
                                            JS_FreeValue(ctx, m_outer);
                                        } else if (jsIsException(m_outer)) {
                                            * = JS_GetException(ctx);
                                        }
                                        if (aft_ov.len > 0 && JS_IsFunction(ctx, ins_gp_ov)) {
                                            const a_tag_j = jsNewString(ctx, st_ptag);
                                            let a_ca: [1]JSValue = [a_tag_j];
                                            const a_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&a_ca[0])) };
                                            JS_FreeValue(ctx, a_tag_j);
                                            if (jsIsObj(a_el) && !jsIsException(a_el)) {
                                                if (osv := orig_st_ov) callSetAttribute(ctx, a_el, "style", osv);
                                                const a_tx_j = jsNewString(ctx, aft_ov);
                                                let at_ca: [1]JSValue = [a_tx_j];
                                                const a_tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&at_ca[0])) };
                                                JS_FreeValue(ctx, a_tx_j);
                                                const app_a = getPropCStr(ctx, a_el, "appendChild");
                                                if (JS_IsFunction(ctx, app_a) && !jsIsException(a_tn)) {
                                                    let aaa: [1]JSValue = [a_tn];
                                                    const aar = unsafe { JS_Call(ctx, app_a, a_el, 1, @ptrCast(&aaa[0])) };
                                                    if (jsIsException(aar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, aar);
                                                }
                                                if (jsIsException(a_tn)) * = JS_GetException(ctx) else JS_FreeValue(ctx, a_tn);
                                                JS_FreeValue(ctx, app_a);
                                                let iaa: [2]JSValue = [a_el, parent];
                                                const iar = unsafe { JS_Call(ctx, ins_gp_ov, gp_ov, 2, @ptrCast(&iaa[0])) };
                                                if (jsIsException(iar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, iar);
                                                JS_FreeValue(ctx, a_el);
                                            } else if (jsIsException(a_el)) {
                                                * = JS_GetException(ctx);
                                            }
                                        }
                                        if (JS_IsFunction(ctx, rem_gp_ov)) {
                                            let rma: [1]JSValue = [parent];
                                            const rmr = unsafe { JS_Call(ctx, rem_gp_ov, gp_ov, 1, @ptrCast(&rma[0])) };
                                            if (jsIsException(rmr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rmr);
                                        }
                                        if (osv := orig_st_ov) unsafe { alloc.free(osv); }
                                        if (st_ptag.len > 0) unsafe { alloc.free(st_ptag); }
                                        return jsBool(true);
                                    }
                                }
                            }
                        }
                    }
                    if (st_ptag.len > 0) unsafe { alloc.free(st_ptag); }
                }
                if (so == 0 && eo == flen) {
                    const ptag_neg = getNodeTagLower(ctx, parent, alloc);
                    const is_pure_neg = isPureNegatingStyleSpanForCmd(ctx, parent, ptag_neg, cmd, alloc);
                    const pfc_n = getPropCStr(ctx, parent, "firstChild");
                    const plc_n = getPropCStr(ctx, parent, "lastChild");
                    const sole_n = jsIsObj(pfc_n) && jsIsObj(plc_n) && jsStrictEq(pfc_n, plc_n);
                    JS_FreeValue(ctx, pfc_n);
                    JS_FreeValue(ctx, plc_n);
                    if (is_pure_neg && sole_n) {
                        if (ptag_neg.len > 0) unsafe { alloc.free(ptag_neg); }
                        unwrapPreservingChildren(ctx, parent);
                        JS_FreeValue(ctx, parent);
                        parent = getPropCStr(ctx, text_node, "parentNode");
                        if (isNodeStyledForCommand(ctx, text_node, cmd)) {
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        }
                    } else if (sole_n && (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough"))) {
                        const other_td_cmd: []const u8 = if (std.mem.eql(u8, cmd, "underline")) "strikethrough" else "underline";
                        const is_other_pure_span = isPureConvertibleStyleElem(ctx, parent, ptag_neg, other_td_cmd, false);
                        const is_other_pure_tag = elemAttrCount(ctx, parent) == 0 &&
                            ((std.mem.eql(u8, cmd, "strikethrough") && std.mem.eql(u8, ptag_neg, "u")) ||
                            (std.mem.eql(u8, cmd, "underline") && (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike"))));
                        const is_del_for_ul = style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            std.mem.eql(u8, ptag_neg, "del") && elemAttrCount(ctx, parent) == 0;
                        const is_ins_for_st = style_with_css_s && std.mem.eql(u8, cmd, "strikethrough") &&
                            std.mem.eql(u8, ptag_neg, "ins") && elemAttrCount(ctx, parent) == 0;
                        let td_merge_attr: []const u8 = "";
                        let td_replace_attr: []const u8 = "";
                        if (is_del_for_ul || is_ins_for_st) {
                            td_merge_attr = "text-decoration: underline line-through";
                        } else if (style_with_css_s && !is_other_pure_span && std.mem.eql(u8, ptag_neg, "span") &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ov = std.mem.indexOf(u8, tds, "overline") != null;
                                const has_lt = std.mem.indexOf(u8, tds, "line-through") != null;
                                const has_ul = std.mem.indexOf(u8, tds, "underline") != null;
                                if (std.mem.eql(u8, cmd, "underline") && !has_ul && (has_ov || has_lt)) {
                                    if (has_ov && has_lt) {
                                        td_merge_attr = "text-decoration: underline overline line-through";
                                    } else if (has_ov) {
                                        td_merge_attr = "text-decoration: underline overline";
                                    } else {
                                        td_merge_attr = "text-decoration: underline line-through";
                                    }
                                } else if (std.mem.eql(u8, cmd, "strikethrough") && !has_lt && (has_ov || has_ul)) {
                                    if (has_ul && has_ov) {
                                        td_merge_attr = "text-decoration: underline overline line-through";
                                    } else if (has_ul) {
                                        td_merge_attr = "text-decoration: underline line-through";
                                    } else {
                                        td_merge_attr = "text-decoration: overline line-through";
                                    }
                                }
                                unsafe { alloc.free(tds); }
                            }
                        } else if (style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike")) &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ov = std.mem.indexOf(u8, tds, "overline") != null;
                                const has_lt = std.mem.indexOf(u8, tds, "line-through") != null;
                                const has_ul = std.mem.indexOf(u8, tds, "underline") != null;
                                if (!has_ul && has_ov && !has_lt) {
                                    td_replace_attr = "text-decoration: underline overline";
                                } else if (!has_ul && has_ov && has_lt) {
                                    td_replace_attr = "text-decoration: underline overline line-through";
                                }
                                unsafe { alloc.free(tds); }
                            }
                        } else if (style_with_css_s && std.mem.eql(u8, cmd, "strikethrough") &&
                            std.mem.eql(u8, ptag_neg, "u") &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ov = std.mem.indexOf(u8, tds, "overline") != null;
                                const has_lt = std.mem.indexOf(u8, tds, "line-through") != null;
                                const has_ul = std.mem.indexOf(u8, tds, "underline") != null;
                                if (!has_lt && has_ov && !has_ul) {
                                    td_replace_attr = "text-decoration: overline line-through";
                                } else if (!has_lt && has_ov && has_ul) {
                                    td_replace_attr = "text-decoration: underline overline line-through";
                                }
                                unsafe { alloc.free(tds); }
                            }
                        } else if (style_with_css_s && (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough")) &&
                            std.mem.eql(u8, ptag_neg, "span") && elemHasIdOrClass(ctx, parent, alloc))
                        {
                            const existing_st = callGetAttributeLower(ctx, parent, "style", alloc);
                            const no_inline_st = if (es := existing_st) std.mem.trim(u8, es, " \t\r\n").len == 0 else true;
                            if (es := existing_st) unsafe { alloc.free(es); }
                            if (no_inline_st) {
                                if (ctd := getComputedStyleProp(ctx, parent, "textDecoration", alloc)) {
                                    if (std.mem.eql(u8, cmd, "underline")) {
                                        if (std.mem.indexOf(u8, ctd, "line-through") != null && std.mem.indexOf(u8, ctd, "underline") == null) {
                                            td_merge_attr = "text-decoration: underline";
                                        }
                                    } else {
                                        if (std.mem.indexOf(u8, ctd, "underline") != null && std.mem.indexOf(u8, ctd, "line-through") == null) {
                                            td_merge_attr = "text-decoration: line-through";
                                        }
                                    }
                                    unsafe { alloc.free(ctd); }
                                }
                            }
                        }
                        let is_u_other_td_css = false;
                        if (style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            std.mem.eql(u8, ptag_neg, "u") &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds_u := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ul_u = std.mem.indexOf(u8, tds_u, "underline") != null;
                                const has_ov_u = std.mem.indexOf(u8, tds_u, "overline") != null;
                                const has_lt_u = std.mem.indexOf(u8, tds_u, "line-through") != null;
                                if (!has_ul_u && (has_ov_u || has_lt_u)) {
                                    is_u_other_td_css = true;
                                }
                                unsafe { alloc.free(tds_u); }
                            }
                        }
                        const is_s_ov_noncss = !style_with_css_s &&
                            ((std.mem.eql(u8, cmd, "underline") && (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike") || std.mem.eql(u8, ptag_neg, "u"))) ||
                            (std.mem.eql(u8, cmd, "strikethrough") && std.mem.eql(u8, ptag_neg, "u"))) &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc);
                        if (ptag_neg.len > 0) unsafe { alloc.free(ptag_neg); }
                        if (td_merge_attr.len > 0) {
                            callSetAttribute(ctx, parent, "style", td_merge_attr);
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        } else if (style_with_css_s && is_other_pure_span) {
                            callSetAttribute(ctx, parent, "style", "text-decoration: underline line-through");
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        } else if (style_with_css_s && (is_other_pure_tag || td_replace_attr.len > 0)) {
                            const repl_style: []const u8 = if (td_replace_attr.len > 0) td_replace_attr else "text-decoration: underline line-through";
                            const gp = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, gp);
                            if (jsIsObj(gp)) {
                                const sp_tj = jsNewString(ctx, "span");
                                let sp_ca: [1]JSValue = [sp_tj];
                                const sp_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sp_ca[0])) };
                                JS_FreeValue(ctx, sp_tj);
                                if (jsIsObj(sp_el) && !jsIsException(sp_el)) {
                                    callSetAttribute(ctx, sp_el, "style", repl_style);
                                    const ins_gp = getPropCStr(ctx, gp, "insertBefore");
                                    const rem_gp = getPropCStr(ctx, gp, "removeChild");
                                    const app_sp = getPropCStr(ctx, sp_el, "appendChild");
                                    if (JS_IsFunction(ctx, ins_gp) && JS_IsFunction(ctx, app_sp)) {
                                        let ia_sp: [2]JSValue = [sp_el, parent];
                                        const ir_sp = unsafe { JS_Call(ctx, ins_gp, gp, 2, @ptrCast(&ia_sp[0])) };
                                        if (jsIsException(ir_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_sp);
                                        let aa_sp: [1]JSValue = [text_node];
                                        const ar_sp = unsafe { JS_Call(ctx, app_sp, sp_el, 1, @ptrCast(&aa_sp[0])) };
                                        if (jsIsException(ar_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_sp);
                                        if (JS_IsFunction(ctx, rem_gp)) {
                                            let ra_sp: [1]JSValue = [parent];
                                            const rr_sp = unsafe { JS_Call(ctx, rem_gp, gp, 1, @ptrCast(&ra_sp[0])) };
                                            if (jsIsException(rr_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_sp);
                                        }
                                    }
                                    JS_FreeValue(ctx, ins_gp);
                                    JS_FreeValue(ctx, rem_gp);
                                    JS_FreeValue(ctx, app_sp);
                                    JS_FreeValue(ctx, sp_el);
                                    setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                                    return jsBool(true);
                                } else if (jsIsException(sp_el)) {
                                    * = JS_GetException(ctx);
                                }
                            }
                        } else if ((!style_with_css_s && (is_other_pure_span || is_s_ov_noncss)) || is_u_other_td_css) {
                            const gp = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, gp);
                            if (jsIsObj(gp)) {
                                const w_outer = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                                if (jsIsObj(w_outer)) {
                                    const ins_gp = getPropCStr(ctx, gp, "insertBefore");
                                    const app_wo = getPropCStr(ctx, w_outer, "appendChild");
                                    if (JS_IsFunction(ctx, ins_gp) && JS_IsFunction(ctx, app_wo)) {
                                        let ia_wo: [2]JSValue = [w_outer, parent];
                                        const ir_wo = unsafe { JS_Call(ctx, ins_gp, gp, 2, @ptrCast(&ia_wo[0])) };
                                        if (jsIsException(ir_wo)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_wo);
                                        let aa_wo: [1]JSValue = [parent];
                                        const ar_wo = unsafe { JS_Call(ctx, app_wo, w_outer, 1, @ptrCast(&aa_wo[0])) };
                                        if (jsIsException(ar_wo)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_wo);
                                    }
                                    JS_FreeValue(ctx, ins_gp);
                                    JS_FreeValue(ctx, app_wo);
                                    mergeAdjacentStyleWrapper(ctx, w_outer, cmd, style_with_css_s, alloc);
                                    JS_FreeValue(ctx, w_outer);
                                    setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                                    return jsBool(true);
                                }
                            }
                        }
                    } else {
                        if (ptag_neg.len > 0) unsafe { alloc.free(ptag_neg); }
                    }
                }
                if (!jsIsObj(parent)) return jsBool(true);
                const u_so = utf16OffsetToUtf8Byte(full_s, so);
                const u_eo = utf16OffsetToUtf8Byte(full_s, eo);
                const before = full_s[0..u_so];
                const selected = full_s[u_so..u_eo];
                const after = full_s[u_eo..full_s.len];

                const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                if (!jsIsObj(wrapper)) {
                    return jsBool(false);
                }
                defer JS_FreeValue(ctx, wrapper);

                unsafe { * = JS_SetPropertyStr(ctx, wrapper, "textContent", jsNewString(ctx, selected)); }

                const ins_fn = getPropCStr(ctx, parent, "insertBefore");
                const rem_fn = getPropCStr(ctx, parent, "removeChild");
                defer JS_FreeValue(ctx, ins_fn);
                defer JS_FreeValue(ctx, rem_fn);

                if (before.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                    const b_js = jsNewString(ctx, before);
                    defer JS_FreeValue(ctx, b_js);
                    let ct_a: [1]JSValue = [b_js];
                    const b_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ct_a[0])) };
                    if (!jsIsException(b_node)) {
                        let ia: [2]JSValue = [b_node, text_node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, b_node);
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
                if (JS_IsFunction(ctx, ins_fn)) {
                    let ia2: [2]JSValue = [wrapper, text_node];
                    const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                }
                if (after.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                    const a_js = jsNewString(ctx, after);
                    defer JS_FreeValue(ctx, a_js);
                    let ct_a2: [1]JSValue = [a_js];
                    const a_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ct_a2[0])) };
                    if (!jsIsException(a_node)) {
                        let ia3: [2]JSValue = [a_node, text_node];
                        const ir3 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia3[0])) };
                        if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                        JS_FreeValue(ctx, a_node);
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
                if (JS_IsFunction(ctx, rem_fn)) {
                    let ra: [1]JSValue = [text_node];
                    const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }

                const w_fc = getPropCStr(ctx, wrapper, "firstChild");
                const inner_node = if (jsToBool(ctx, w_fc)) w_fc else JS_DupValue(ctx, wrapper);
                if (!jsToBool(ctx, w_fc)) JS_FreeValue(ctx, w_fc);
                defer JS_FreeValue(ctx, inner_node);

                mergeAdjacentStyleWrapper(ctx, wrapper, cmd, style_with_css_s, alloc);
                if (std.mem.eql(u8, cmd, "bold") && so == 0 && eo == flen) {
                    const host_s = getEditingHost(ctx, parent);
                    if (!jsIsObj(host_s) || !jsStrictEq(parent, host_s)) {
                        const gp_s = getPropCStr(ctx, parent, "parentNode");
                        if (jsIsObj(gp_s) && (!jsIsObj(host_s) || !jsStrictEq(gp_s, host_s)) && getPropInt(ctx, gp_s, "nodeType", 0) == 1) {
                            const gp_fc_s = getPropCStr(ctx, gp_s, "firstChild");
                            const gp_lc_s = getPropCStr(ctx, gp_s, "lastChild");
                            const gp_sole_s = jsIsObj(gp_fc_s) && jsIsObj(gp_lc_s) && jsStrictEq(gp_fc_s, parent) && jsStrictEq(gp_lc_s, parent);
                            JS_FreeValue(ctx, gp_fc_s);
                            JS_FreeValue(ctx, gp_lc_s);
                            if (gp_sole_s) {
                                const gp_tag_s = getNodeTagLower(ctx, gp_s, alloc);
                                const is_gp_bold_s = isPureBareTagForCmd(ctx, gp_s, gp_tag_s, cmd) ||
                                    isSamePureStyleElem(ctx, gp_s, gp_s, cmd, style_with_css_s, alloc);
                                if (gp_tag_s.len > 0) unsafe { alloc.free(gp_tag_s); }
                                if (is_gp_bold_s) {
                                    let p_is_bold_s = true;
                                    if (pw_s := getComputedStyleProp(ctx, parent, "fontWeight", alloc)) {
                                        p_is_bold_s = isCssFontWeightBoldStr(pw_s);
                                        unsafe { alloc.free(pw_s); }
                                    }
                                    if (!p_is_bold_s) {
                                        unwrapPreservingChildren(ctx, gp_s);
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, gp_s);
                    }
                    JS_FreeValue(ctx, host_s);
                }

                const ss_fn = getPropCStr(ctx, range, "setStart");
                const se_fn = getPropCStr(ctx, range, "setEnd");
                defer JS_FreeValue(ctx, ss_fn);
                defer JS_FreeValue(ctx, se_fn);

                if (JS_IsFunction(ctx, ss_fn)) {
                    let ssa: [2]JSValue = [inner_node, jsInt(0)];
                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&ssa[0])) };
                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (JS_IsFunction(ctx, se_fn)) {
                    let end_off: i32 = 1;
                    if (getPropInt(ctx, inner_node, "nodeType", 0) == 3) {
                        end_off = utf16LenOfUtf8(selected);
                    } else {
                        const cn = getPropCStr(ctx, wrapper, "childNodes");
                        if (jsIsObj(cn)) {
                            end_off = getPropInt(ctx, cn, "length", 1);
                        }
                        JS_FreeValue(ctx, cn);
                    }
                    let sea: [2]JSValue = [inner_node, jsInt(end_off)];
                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&sea[0])) };
                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                }
                return jsBool(true);
            }
        }

        const r_so_m = getPropInt(ctx, range, "startOffset", 0);
        const r_eo_m = getPropInt(ctx, range, "endOffset", 0);
        const host_m = getEditingHost(ctx, sc);
        defer JS_FreeValue(ctx, host_m);

        let texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let sel_texts = ManagedVec<JSValue>.init(alloc);
        defer freeJSValueList(ctx, &sel_texts);
        let first_sel_t = jsNull();
        let last_sel_t = jsNull();
        defer JS_FreeValue(ctx, first_sel_t);
        defer JS_FreeValue(ctx, last_sel_t);

        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, r_so_m, ec, r_eo_m);
            defer JS_FreeValue(ctx, sel_t);
            const was_split = !jsStrictEq(sel_t, t);
            sel_texts.push(JS_DupValue(ctx, sel_t)) catch {};
            if (!jsIsObj(first_sel_t)) first_sel_t = JS_DupValue(ctx, sel_t);
            JS_FreeValue(ctx, last_sel_t);
            last_sel_t = JS_DupValue(ctx, sel_t);

            if (!isNodeStyledForCommand(ctx, sel_t, cmd)) {
                const neg_p = getPropCStr(ctx, sel_t, "parentNode");
                if (jsIsObj(neg_p) && (!jsIsObj(host_m) || !jsStrictEq(neg_p, host_m))) {
                    const nptag = getNodeTagLower(ctx, neg_p, alloc);
                    const is_pneg = isPureNegatingStyleSpanForCmd(ctx, neg_p, nptag, cmd, alloc);
                    if (nptag.len > 0) unsafe { alloc.free(nptag); }
                    if (is_pneg) {
                        const npfc = getPropCStr(ctx, neg_p, "firstChild");
                        const nplc = getPropCStr(ctx, neg_p, "lastChild");
                        const nsole = jsIsObj(npfc) && jsIsObj(nplc) && jsStrictEq(npfc, nplc);
                        JS_FreeValue(ctx, npfc);
                        JS_FreeValue(ctx, nplc);
                        if (nsole) {
                            unwrapPreservingChildren(ctx, neg_p);
                        }
                    }
                }
                JS_FreeValue(ctx, neg_p);
            }

            const needs_style_wrap = !isNodeStyledForCommand(ctx, sel_t, cmd) ||
                (std.mem.eql(u8, cmd, "italic") && isNodeObliqueFontStyle(ctx, sel_t)) ||
                (std.mem.eql(u8, cmd, "bold") && isNodeInlineFontWeight600(ctx, sel_t));
            if (needs_style_wrap) {
                if (is_sub_sup_cmd) {
                    unwrapStyleAncestorForNode(ctx, doc, sel_t, cmd, null, style_with_css_s);
                }
                let wrap_target = JS_DupValue(ctx, sel_t);
                let reused_plain_span = false;
                const t_parent = getPropCStr(ctx, sel_t, "parentNode");
                if (!was_split && jsIsObj(t_parent) && (!jsIsObj(host_m) || !jsStrictEq(t_parent, host_m)) && !jsStrictEq(t_parent, sc) && !jsStrictEq(t_parent, ec)) {
                    const ptag = getNodeTagLower(ctx, t_parent, alloc);
                    const is_plain_span = std.mem.eql(u8, ptag, "span") && elemAttrCount(ctx, t_parent) == 0;
                    const is_other_inline_w = !std.mem.eql(u8, ptag, "span") && isSimpleInlineWrapperTag(ptag) && !jsStrictEq(sel_t, sc) && !jsStrictEq(sel_t, ec);
                    if (ptag.len > 0) unsafe { alloc.free(ptag); }
                    if (is_plain_span || is_other_inline_w) {
                        const pfc = getPropCStr(ctx, t_parent, "firstChild");
                        const plc = getPropCStr(ctx, t_parent, "lastChild");
                        const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                        JS_FreeValue(ctx, pfc);
                        JS_FreeValue(ctx, plc);
                        if (sole) {
                            const reuse_td_span = is_plain_span && style_with_css_s &&
                                (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough")) &&
                                !jsStrictEq(sel_t, sc) && !jsStrictEq(sel_t, ec);
                            if (reuse_td_span) {
                                if (std.mem.eql(u8, cmd, "underline")) {
                                    callSetAttribute(ctx, t_parent, "style", "text-decoration: underline");
                                } else {
                                    callSetAttribute(ctx, t_parent, "style", "text-decoration: line-through");
                                }
                                mergeAdjacentStyleWrapper(ctx, t_parent, cmd, style_with_css_s, alloc);
                                reused_plain_span = true;
                            } else {
                                JS_FreeValue(ctx, wrap_target);
                                wrap_target = JS_DupValue(ctx, t_parent);
                            }
                        }
                    }
                }
                JS_FreeValue(ctx, t_parent);
                defer JS_FreeValue(ctx, wrap_target);

                if (!reused_plain_span) {
                    const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
                    if (jsIsObj(wt_parent) && JS_IsFunction(ctx, ce_fn)) {
                        const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                        if (jsIsObj(wrapper)) {
                            const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                            const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                            if (JS_IsFunction(ctx, ins_fn)) {
                                let ia: [2]JSValue = [wrapper, wrap_target];
                                const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                            }
                            if (JS_IsFunction(ctx, app_fn)) {
                                let aa: [1]JSValue = [wrap_target];
                                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                            }
                            JS_FreeValue(ctx, ins_fn);
                            JS_FreeValue(ctx, app_fn);
                            mergeAdjacentStyleWrapper(ctx, wrapper, cmd, style_with_css_s, alloc);
                            JS_FreeValue(ctx, wrapper);
                        }
                    }
                    JS_FreeValue(ctx, wt_parent);
                }
            }
        }
        if (std.mem.eql(u8, cmd, "italic")) {
            let ti_m: usize = 0;
            while (ti_m < sel_texts.items.len) : (ti_m += 1) {
                const t_m = sel_texts.items[ti_m];
                const p_m = getPropCStr(ctx, t_m, "parentNode");
                if (!jsIsObj(p_m) || !isSamePureStyleElem(ctx, p_m, p_m, cmd, style_with_css_s, alloc)) {
                    JS_FreeValue(ctx, p_m);
                    continue;
                }
                const gp_m = getPropCStr(ctx, p_m, "parentNode");
                if (!jsIsObj(gp_m)) {
                    JS_FreeValue(ctx, gp_m);
                    JS_FreeValue(ctx, p_m);
                    continue;
                }
                let mg: usize = 0;
                while (mg < 16) : (mg += 1) {
                    const prev_m = getPropCStr(ctx, p_m, "previousSibling");
                    if (!jsIsObj(prev_m) || getPropInt(ctx, prev_m, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    if (!subtreeContainsAnySelected(ctx, prev_m, &sel_texts) || subtreeHasUnselectedEditableText(ctx, prev_m, &sel_texts)) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    const ptag_m = getNodeTagLower(ctx, prev_m, alloc);
                    const is_unwrap_m = (elemAttrCount(ctx, prev_m) == 0) &&
                        (std.mem.eql(u8, ptag_m, "em") || (style_with_css_s && std.mem.eql(u8, ptag_m, "i")));
                    const is_keep_m = std.mem.eql(u8, ptag_m, "cite") || std.mem.eql(u8, ptag_m, "dfn") || std.mem.eql(u8, ptag_m, "var");
                    if (ptag_m.len > 0) unsafe { alloc.free(ptag_m); }
                    if (!is_unwrap_m && !is_keep_m) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    if (is_keep_m) {
                        const prev2_m = getPropCStr(ctx, prev_m, "previousSibling");
                        const has_prev2_match = isSamePureStyleElem(ctx, prev2_m, p_m, cmd, style_with_css_s, alloc);
                        JS_FreeValue(ctx, prev2_m);
                        if (!has_prev2_match) {
                            JS_FreeValue(ctx, prev_m);
                            break;
                        }
                    }
                    const fc_pm = getPropCStr(ctx, p_m, "firstChild");
                    if (is_unwrap_m) {
                        while (true) {
                            const lch = getPropCStr(ctx, prev_m, "lastChild");
                            if (!jsIsObj(lch)) {
                                JS_FreeValue(ctx, lch);
                                break;
                            }
                            const cur_fc = getPropCStr(ctx, p_m, "firstChild");
                            fbInsertBefore(ctx, p_m, lch, cur_fc);
                            JS_FreeValue(ctx, cur_fc);
                            JS_FreeValue(ctx, lch);
                        }
                        delRemoveChild(ctx, gp_m, prev_m);
                    } else {
                        fbInsertBefore(ctx, p_m, prev_m, fc_pm);
                    }
                    JS_FreeValue(ctx, fc_pm);
                    JS_FreeValue(ctx, prev_m);
                    mergeAdjacentStyleWrapper(ctx, p_m, cmd, style_with_css_s, alloc);
                }
                let mg2: usize = 0;
                while (mg2 < 16) : (mg2 += 1) {
                    const next_m = getPropCStr(ctx, p_m, "nextSibling");
                    if (!jsIsObj(next_m) || getPropInt(ctx, next_m, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    if (!subtreeContainsAnySelected(ctx, next_m, &sel_texts) || subtreeHasUnselectedEditableText(ctx, next_m, &sel_texts)) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    const ntag_m = getNodeTagLower(ctx, next_m, alloc);
                    const is_unwrap_n = (elemAttrCount(ctx, next_m) == 0) &&
                        (std.mem.eql(u8, ntag_m, "em") || (style_with_css_s && std.mem.eql(u8, ntag_m, "i")));
                    const is_keep_n = std.mem.eql(u8, ntag_m, "cite") || std.mem.eql(u8, ntag_m, "dfn") || std.mem.eql(u8, ntag_m, "var");
                    if (ntag_m.len > 0) unsafe { alloc.free(ntag_m); }
                    if (!is_unwrap_n && !is_keep_n) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    if (is_unwrap_n) {
                        fbMoveAllChildren(ctx, next_m, p_m);
                        delRemoveChild(ctx, gp_m, next_m);
                    } else {
                        delAppendChild(ctx, p_m, next_m);
                    }
                    JS_FreeValue(ctx, next_m);
                    mergeAdjacentStyleWrapper(ctx, p_m, cmd, style_with_css_s, alloc);
                }
                JS_FreeValue(ctx, gp_m);
                JS_FreeValue(ctx, p_m);
            }
        }
        if (std.mem.eql(u8, cmd, "bold")) {
            let ti_b: usize = 0;
            while (ti_b < sel_texts.items.len) : (ti_b += 1) {
                const t_b = sel_texts.items[ti_b];
                const p_b = getPropCStr(ctx, t_b, "parentNode");
                if (!jsIsObj(p_b) || !isSamePureStyleElem(ctx, p_b, p_b, cmd, style_with_css_s, alloc)) {
                    JS_FreeValue(ctx, p_b);
                    continue;
                }
                const gp_b = getPropCStr(ctx, p_b, "parentNode");
                if (!jsIsObj(gp_b) || (jsIsObj(host_m) && jsStrictEq(gp_b, host_m)) || getPropInt(ctx, gp_b, "nodeType", 0) != 1) {
                    JS_FreeValue(ctx, gp_b);
                    JS_FreeValue(ctx, p_b);
                    continue;
                }
                const ggp_b = getPropCStr(ctx, gp_b, "parentNode");
                if (!jsIsObj(ggp_b) || (jsIsObj(host_m) && jsStrictEq(ggp_b, host_m)) || getPropInt(ctx, ggp_b, "nodeType", 0) != 1) {
                    JS_FreeValue(ctx, ggp_b);
                    JS_FreeValue(ctx, gp_b);
                    JS_FreeValue(ctx, p_b);
                    continue;
                }
                const ggp_fc = getPropCStr(ctx, ggp_b, "firstChild");
                const ggp_lc = getPropCStr(ctx, ggp_b, "lastChild");
                const ggp_sole = jsIsObj(ggp_fc) && jsIsObj(ggp_lc) && jsStrictEq(ggp_fc, gp_b) && jsStrictEq(ggp_lc, gp_b);
                JS_FreeValue(ctx, ggp_fc);
                JS_FreeValue(ctx, ggp_lc);
                if (ggp_sole && !subtreeHasUnselectedEditableText(ctx, ggp_b, &sel_texts)) {
                    const ggp_tag = getNodeTagLower(ctx, ggp_b, alloc);
                    const is_ggp_bold = isPureBareTagForCmd(ctx, ggp_b, ggp_tag, cmd) ||
                        isSamePureStyleElem(ctx, ggp_b, ggp_b, cmd, style_with_css_s, alloc);
                    if (ggp_tag.len > 0) unsafe { alloc.free(ggp_tag); }
                    if (is_ggp_bold) {
                        let gp_is_bold = true;
                        if (gpw := getComputedStyleProp(ctx, gp_b, "fontWeight", alloc)) {
                            gp_is_bold = isCssFontWeightBoldStr(gpw);
                            unsafe { alloc.free(gpw); }
                        }
                        if (!gp_is_bold) {
                            unwrapPreservingChildren(ctx, ggp_b);
                        }
                    }
                }
                JS_FreeValue(ctx, ggp_b);
                JS_FreeValue(ctx, gp_b);
                JS_FreeValue(ctx, p_b);
            }
            if (style_with_css_s) {
                let ti_bm: usize = 0;
                while (ti_bm < sel_texts.items.len) : (ti_bm += 1) {
                    const t_bm = sel_texts.items[ti_bm];
                    const p_bm = getPropCStr(ctx, t_bm, "parentNode");
                    if (!jsIsObj(p_bm) || !isSpanElementForMerge(ctx, p_bm, alloc) ||
                        !isSamePureStyleElem(ctx, p_bm, p_bm, cmd, true, alloc))
                    {
                        JS_FreeValue(ctx, p_bm);
                        continue;
                    }
                    const par_bm = getPropCStr(ctx, p_bm, "parentNode");
                    if (!jsIsObj(par_bm)) {
                        JS_FreeValue(ctx, par_bm);
                        JS_FreeValue(ctx, p_bm);
                        continue;
                    }
                    const rem_bm = getPropCStr(ctx, par_bm, "removeChild");
                    const ins_bm = getPropCStr(ctx, p_bm, "insertBefore");
                    const app_bm = getPropCStr(ctx, p_bm, "appendChild");
                    let did_absorb = false;
                    if (JS_IsFunction(ctx, rem_bm) && JS_IsFunction(ctx, ins_bm) && JS_IsFunction(ctx, app_bm)) {
                        while (true) {
                            const prev_bm = getPropCStr(ctx, p_bm, "previousSibling");
                            if (!jsIsObj(prev_bm) || getPropInt(ctx, prev_bm, "nodeType", 0) != 1) {
                                JS_FreeValue(ctx, prev_bm);
                                break;
                            }
                            const pr_tag = getNodeTagLower(ctx, prev_bm, alloc);
                            const is_pr_bare_b = isPureBareTagForCmd(ctx, prev_bm, pr_tag, cmd);
                            if (pr_tag.len > 0) unsafe { alloc.free(pr_tag); }
                            if (!is_pr_bare_b || subtreeHasUnselectedEditableText(ctx, prev_bm, &sel_texts)) {
                                JS_FreeValue(ctx, prev_bm);
                                break;
                            }
                            const first_ch_bm = getPropCStr(ctx, p_bm, "firstChild");
                            while (true) {
                                const ch_pr = getPropCStr(ctx, prev_bm, "firstChild");
                                if (!jsIsObj(ch_pr)) {
                                    JS_FreeValue(ctx, ch_pr);
                                    break;
                                }
                                let ia_pr: [2]JSValue = [ch_pr, first_ch_bm];
                                const ir_pr = unsafe { JS_Call(ctx, ins_bm, p_bm, 2, @ptrCast(&ia_pr[0])) };
                                if (jsIsException(ir_pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_pr);
                                JS_FreeValue(ctx, ch_pr);
                            }
                            JS_FreeValue(ctx, first_ch_bm);
                            let ra_pr: [1]JSValue = [prev_bm];
                            const rr_pr = unsafe { JS_Call(ctx, rem_bm, par_bm, 1, @ptrCast(&ra_pr[0])) };
                            if (jsIsException(rr_pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_pr);
                            JS_FreeValue(ctx, prev_bm);
                            did_absorb = true;
                        }
                        while (true) {
                            const next_bm = getPropCStr(ctx, p_bm, "nextSibling");
                            if (!jsIsObj(next_bm) || getPropInt(ctx, next_bm, "nodeType", 0) != 1) {
                                JS_FreeValue(ctx, next_bm);
                                break;
                            }
                            const nx_tag = getNodeTagLower(ctx, next_bm, alloc);
                            const is_nx_bare_b = isPureBareTagForCmd(ctx, next_bm, nx_tag, cmd);
                            if (nx_tag.len > 0) unsafe { alloc.free(nx_tag); }
                            if (!is_nx_bare_b || subtreeHasUnselectedEditableText(ctx, next_bm, &sel_texts)) {
                                JS_FreeValue(ctx, next_bm);
                                break;
                            }
                            while (true) {
                                const ch_nx = getPropCStr(ctx, next_bm, "firstChild");
                                if (!jsIsObj(ch_nx)) {
                                    JS_FreeValue(ctx, ch_nx);
                                    break;
                                }
                                let aa_nx: [1]JSValue = [ch_nx];
                                const ar_nx = unsafe { JS_Call(ctx, app_bm, p_bm, 1, @ptrCast(&aa_nx[0])) };
                                if (jsIsException(ar_nx)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_nx);
                                JS_FreeValue(ctx, ch_nx);
                            }
                            let ra_nx: [1]JSValue = [next_bm];
                            const rr_nx = unsafe { JS_Call(ctx, rem_bm, par_bm, 1, @ptrCast(&ra_nx[0])) };
                            if (jsIsException(rr_nx)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_nx);
                            JS_FreeValue(ctx, next_bm);
                            did_absorb = true;
                        }
                    }
                    JS_FreeValue(ctx, rem_bm);
                    JS_FreeValue(ctx, ins_bm);
                    JS_FreeValue(ctx, app_bm);
                    JS_FreeValue(ctx, par_bm);
                    if (did_absorb) {
                        mergeAdjacentStyleWrapper(ctx, p_bm, cmd, true, alloc);
                    }
                    JS_FreeValue(ctx, p_bm);
                }
            }
        }
        if (jsIsObj(first_sel_t) && jsIsObj(last_sel_t)) {
            setRangeAroundSelectedNodes(ctx, range, first_sel_t, last_sel_t);
        }
        return jsBool(true);
    }

    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const this_ce = getPropCStr(ctx, this_val, "createElement");
        const has_this_ce = JS_IsFunction(ctx, this_ce);
        JS_FreeValue(ctx, this_ce);

        let doc = jsUndefined();
        if (jsIsObj(this_val) && has_this_ce) {
            doc = JS_DupValue(ctx, this_val);
        } else {
            doc = getPropCStr(ctx, g, "document");
        }
        defer JS_FreeValue(ctx, doc);

        syncOverridesWithRange(ctx, st, range);
        const had_ov_j = hasAnyActiveOverride(ctx, st);
        performJustify(ctx, doc, range, target_align);
        if (had_ov_j) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "unlink")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const swc_u = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ul = jsToBool(ctx, swc_u);
        JS_FreeValue(ctx, swc_u);
        performUnlink(ctx, doc, range, swc_ul);
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "createlink")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let href_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) href_s = vs;
        }
        defer if (href_s.len > 0) unsafe { alloc.free(href_s); }
        syncOverridesWithRange(ctx, st, range);
        const sc_cl = getPropCStr(ctx, range, "startContainer");
        const ec_cl = getPropCStr(ctx, range, "endContainer");
        defer JS_FreeValue(ctx, sc_cl);
        defer JS_FreeValue(ctx, ec_cl);
        const so_cl = getPropInt(ctx, range, "startOffset", 0);
        const eo_cl = getPropInt(ctx, range, "endOffset", 0);
        if (jsStrictEq(sc_cl, ec_cl) && so_cl == eo_cl) {
            if (href_s.len > 0) {
                setValueOverride(ctx, st, "createlink", href_s);
                recordOverrideRange(ctx, st, range);
                return jsBool(true);
            }
            return jsBool(false);
        }
        clearValueOverride(ctx, st, "createlink");
        return jsBool(performCreateLink(ctx, doc, range, href_s));
    }

    if (std.mem.eql(u8, cmd, "formatblock")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let raw_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) raw_s = vs;
        }
        defer if (raw_s.len > 0) unsafe { alloc.free(raw_s); }
        syncOverridesWithRange(ctx, st, range);
        const had_ov_fb = hasAnyActiveOverride(ctx, st);
        const ok_fb = performFormatBlock(ctx, doc, range, raw_s);
        if (ok_fb && had_ov_fb) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_fb);
    }

    if (std.mem.eql(u8, cmd, "removeformat")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        return jsBool(performRemoveFormat(ctx, doc, range, st));
    }

    if (std.mem.eql(u8, cmd, "outdent")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) unsafe { alloc.free(dps_s); }
        syncOverridesWithRange(ctx, st, range);
        const had_ov_od = hasAnyActiveOverride(ctx, st);
        const swc_o = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ob = jsToBool(ctx, swc_o);
        JS_FreeValue(ctx, swc_o);
        const ok_od = performOutdent(ctx, doc, range, dps_s, swc_ob);
        if (ok_od && had_ov_od) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_od);
    }

    if (std.mem.eql(u8, cmd, "indent")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const swc_i = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ib = jsToBool(ctx, swc_i);
        JS_FreeValue(ctx, swc_i);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_in = hasAnyActiveOverride(ctx, st);
        const ok_in = performIndent(ctx, doc, range, swc_ib);
        if (ok_in && had_ov_in) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_in);
    }

    if (isToggleListCommand(cmd)) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) unsafe { alloc.free(dps_s); }
        syncOverridesWithRange(ctx, st, range);
        const had_ov_tl = hasAnyActiveOverride(ctx, st);
        const swc_tl_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_tl = jsToBool(ctx, swc_tl_v);
        JS_FreeValue(ctx, swc_tl_v);
        const ok_tl = performToggleList(ctx, doc, range, listCmdTargetTag(cmd), dps_s, swc_tl);
        if (ok_tl && had_ov_tl) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_tl);
    }

    if (std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "fontsize") ||
        std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") ||
        std.mem.eql(u8, cmd, "hilitecolor"))
    {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let val_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) val_s = vs;
        }
        defer if (val_s.len > 0) unsafe { alloc.free(val_s); }
        if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, val_s, " \t\r\n"), "currentcolor")) return jsBool(false);
            if (val_s.len == 0 || parseCssColorRgba(val_s) == null) return jsBool(true);
        }
        if (std.mem.eql(u8, cmd, "fontsize")) {
            if (parseFontSizeExecValue(val_s) == 0) return jsBool(false);
        }
        syncOverridesWithRange(ctx, st, range);
        const so_v = getPropInt(ctx, range, "startOffset", 0);
        const eo_v = getPropInt(ctx, range, "endOffset", 0);
        if ((jsStrictEq(sc, ec) && so_v == eo_v) || !rangeHasEditableTextNodes(ctx, range)) {
            if (val_s.len > 0) {
                const ov_val = if (std.mem.eql(u8, cmd, "fontsize"))
                    legacyFontSizeCodeToStr(parseFontSizeExecValue(val_s))
                else
                    val_s;
                setValueOverride(ctx, st, cmd, ov_val);
                recordOverrideRange(ctx, st, range);
            }
            return jsBool(val_s.len > 0);
        }
        clearValueOverride(ctx, st, cmd);
        const swc_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc = jsToBool(ctx, swc_v);
        JS_FreeValue(ctx, swc_v);
        return jsBool(applyInlineValueStyle(ctx, doc, range, cmd, val_s, swc));
    }

    if (std.mem.eql(u8, cmd, "delete") || std.mem.eql(u8, cmd, "forwarddelete")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) unsafe { alloc.free(dps_s); }
        syncOverridesWithRange(ctx, st, range);
        const had_ov_del = hasAnyActiveOverride(ctx, st);
        const sc_del = getPropCStr(ctx, range, "startContainer");
        const host_del = getEditingHost(ctx, sc_del);
        JS_FreeValue(ctx, sc_del);
        defer JS_FreeValue(ctx, host_del);
        const host_had_children = jsIsObj(host_del) && delGetChildCount(ctx, host_del) > 0;
        const before_html_del = if (jsIsObj(host_del)) getPropCStr(ctx, host_del, "innerHTML") else jsUndefined();
        defer JS_FreeValue(ctx, before_html_del);
        const swc_del_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_del = jsToBool(ctx, swc_del_v);
        JS_FreeValue(ctx, swc_del_v);
        const ok_del = performDeleteOrForwardDelete(ctx, doc, range, st, std.mem.eql(u8, cmd, "forwarddelete"), dps_s, swc_del);
        if (ok_del && host_had_children) {
            delEnsureEditingHostPlaceholderBr(ctx, doc, range, host_del, alloc);
        }
        if (ok_del && jsIsObj(host_del)) {
            const after_html_del = getPropCStr(ctx, host_del, "innerHTML");
            pushSnapshotUndoEntry(ctx, st, host_del, before_html_del, after_html_del);
            JS_FreeValue(ctx, after_html_del);
        }
        if (ok_del && (had_ov_del || hasAnyActiveOverride(ctx, st))) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_del);
    }

    if (std.mem.eql(u8, cmd, "inserttext")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let text_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) text_s = vs;
        }
        defer if (text_s.len > 0) unsafe { alloc.free(text_s); }
        const swc_it_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_it = jsToBool(ctx, swc_it_v);
        JS_FreeValue(ctx, swc_it_v);
        const dps_it_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_it: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_it_v, alloc)) dps_it = s;
        JS_FreeValue(ctx, dps_it_v);
        defer if (dps_it.len > 0) unsafe { alloc.free(dps_it); }
        const sep_it: []const u8 = if (std.mem.eql(u8, dps_it, "p")) "p" else "div";
        const ok_it = performInsertText(ctx, doc, range, text_s, st, swc_it, sep_it);
        if (ok_it) {
            const ae_ce = if (jsIsObj(doc)) getPropCStr(ctx, doc, "activeElement") else jsNull();
            defer JS_FreeValue(ctx, ae_ce);
            let target_ce = jsNull();
            if (jsIsObj(ae_ce) && isNodeEditable(ctx, ae_ce)) {
                target_ce = JS_DupValue(ctx, ae_ce);
            }
            if (!jsIsObj(target_ce)) {
                const sc_ev = getPropCStr(ctx, range, "startContainer");
                if (jsIsObj(sc_ev)) {
                    if (getPropInt(ctx, sc_ev, "nodeType", 0) == 1) {
                        target_ce = JS_DupValue(ctx, sc_ev);
                    } else {
                        target_ce = getPropCStr(ctx, sc_ev, "parentElement");
                    }
                }
                JS_FreeValue(ctx, sc_ev);
            }
            defer JS_FreeValue(ctx, target_ce);
            if (jsIsObj(target_ce) && isNodeEditable(ctx, target_ce)) {
                const g_ev2 = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_ev2);
                let ie_ctor2 = getPropCStr(ctx, g_ev2, "InputEvent");
                if (!JS_IsFunction(ctx, ie_ctor2)) {
                    JS_FreeValue(ctx, ie_ctor2);
                    ie_ctor2 = getPropCStr(ctx, g_ev2, "Event");
                }
                defer JS_FreeValue(ctx, ie_ctor2);
                const ev_init2 = JS_NewObject(ctx);
                defer JS_FreeValue(ctx, ev_init2);
                unsafe {
                    * = JS_SetPropertyStr(ctx, ev_init2, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init2, "cancelable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, ev_init2, "composed", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init2, "inputType", jsNewString(ctx, "insertText"));
                    * = JS_SetPropertyStr(ctx, ev_init2, "data", jsNewString(ctx, text_s));
                }
                const ev_type_s2 = jsNewString(ctx, "input");
                defer JS_FreeValue(ctx, ev_type_s2);
                let ev_args2: [2]JSValue = [ev_type_s2, ev_init2];
                let ev_obj2 = jsUndefined();
                if (JS_IsFunction(ctx, ie_ctor2)) {
                    ev_obj2 = JS_CallConstructor(ctx, ie_ctor2, 2, &ev_args2);
                }
                if (jsIsException(ev_obj2)) {
                    * = JS_GetException(ctx);
                    const ev_ctor_fb = getPropCStr(ctx, g_ev2, "Event");
                    if (JS_IsFunction(ctx, ev_ctor_fb)) {
                        ev_obj2 = JS_CallConstructor(ctx, ev_ctor_fb, 2, &ev_args2);
                        if (jsIsException(ev_obj2)) {
                            * = JS_GetException(ctx);
                            ev_obj2 = jsUndefined();
                        }
                    } else {
                        ev_obj2 = jsUndefined();
                    }
                    JS_FreeValue(ctx, ev_ctor_fb);
                }
                if (jsIsObj(ev_obj2)) {
                    const disp_fn2 = getPropCStr(ctx, target_ce, "dispatchEvent");
                    if (JS_IsFunction(ctx, disp_fn2)) {
                        let dargs2: [1]JSValue = [ev_obj2];
                        const dr2 = unsafe { JS_Call(ctx, disp_fn2, target_ce, 1, &dargs2) };
                        if (jsIsException(dr2)) {
                            * = JS_GetException(ctx);
                        } else {
                            JS_FreeValue(ctx, dr2);
                        }
                    }
                    JS_FreeValue(ctx, disp_fn2);
                }
                JS_FreeValue(ctx, ev_obj2);
            }
        }
        return jsBool(ok_it);
    }

    if (std.mem.eql(u8, cmd, "insertlinebreak")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_lb = hasAnyActiveOverride(ctx, st);
        const ok_lb = performInsertLineBreak(ctx, doc, range, st, alloc);
        if (ok_lb && had_ov_lb) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_lb);
    }

    if (std.mem.eql(u8, cmd, "insertparagraph")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_ip_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_ip: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_ip_v, alloc)) dps_ip = s;
        JS_FreeValue(ctx, dps_ip_v);
        defer if (dps_ip.len > 0) unsafe { alloc.free(dps_ip); }
        const sep_ip: []const u8 = if (std.mem.eql(u8, dps_ip, "p")) "p" else "div";
        syncOverridesWithRange(ctx, st, range);
        const had_ov_ip = hasAnyActiveOverride(ctx, st);
        const sc_ip = getPropCStr(ctx, range, "startContainer");
        const ec_ip = getPropCStr(ctx, range, "endContainer");
        const so_ip = getPropInt(ctx, range, "startOffset", 0);
        const eo_ip = getPropInt(ctx, range, "endOffset", 0);
        const ip_non_collapsed = !jsStrictEq(sc_ip, ec_ip) || so_ip != eo_ip;
        const host_ip = getEditingHost(ctx, sc_ip);
        defer JS_FreeValue(ctx, host_ip);

        // Save inline styles at range start across non-collapsed insertParagraph
        let ip_saved_bold = false;
        let ip_saved_italic = false;
        let ip_saved_underline = false;
        let ip_saved_strike = false;
        let ip_saved_sub = false;
        let ip_saved_sup = false;
        let ip_saved_vals = DelSavedInlineValues{
            fontname: null,
            fontsize: null,
            forecolor: null,
            backcolor: null,
            createlink: null,
        };
        defer ip_saved_vals.freeAll(alloc);
        let ip_first_txt = jsNull();
        defer JS_FreeValue(ctx, ip_first_txt);
        if (ip_non_collapsed && jsIsObj(host_ip)) {
            ip_first_txt = itFirstTextAtRangeStart(ctx, sc_ip, so_ip, host_ip);
            if (jsIsObj(ip_first_txt)) {
                ip_saved_bold = isNodeStyledForCommand(ctx, ip_first_txt, "bold");
                ip_saved_italic = isNodeStyledForCommand(ctx, ip_first_txt, "italic");
                ip_saved_underline = isNodeStyledForCommand(ctx, ip_first_txt, "underline");
                ip_saved_strike = isNodeStyledForCommand(ctx, ip_first_txt, "strikethrough");
                ip_saved_sub = isNodeStyledForCommand(ctx, ip_first_txt, "subscript");
                ip_saved_sup = isNodeStyledForCommand(ctx, ip_first_txt, "superscript");
                ip_saved_vals = delCollectInlineValueStyles(ctx, ip_first_txt, host_ip, alloc);
            }
        }
        JS_FreeValue(ctx, sc_ip);
        JS_FreeValue(ctx, ec_ip);

        const before_html_ip = if (jsIsObj(host_ip)) getPropCStr(ctx, host_ip, "innerHTML") else jsUndefined();
        defer JS_FreeValue(ctx, before_html_ip);
        const ok_ip = performInsertParagraph(ctx, doc, range, sep_ip, alloc);
        if (ok_ip && ip_non_collapsed && jsIsObj(host_ip)) {
            // If caret landed at offset 0 of the new paragraph right before a surviving inline element
            // (e.g. <div>[]<b><i>f</i></b>ghi</div>), step into its leading text node.
            const p_sc0 = getPropCStr(ctx, range, "startContainer");
            const p_so0 = getPropInt(ctx, range, "startOffset", 0);
            if (jsIsObj(p_sc0) && getPropInt(ctx, p_sc0, "nodeType", 0) == 1 && p_so0 == 0) {
                const fc_p = delGetChildAt(ctx, p_sc0, 0);
                if (jsIsObj(fc_p) && getPropInt(ctx, fc_p, "nodeType", 0) == 1) {
                    const lead_ip = ipFindLeadingInlineText(ctx, fc_p, host_ip, alloc);
                    if (jsIsObj(lead_ip)) {
                        setRangeEndpoints(ctx, range, lead_ip, 0, lead_ip, 0);
                        JS_FreeValue(ctx, lead_ip);
                    }
                }
                JS_FreeValue(ctx, fc_p);
            }
            JS_FreeValue(ctx, p_sc0);

            // Restore saved inline styles as overrides if the deleted text node did not survive
            const ip_first_survived = jsIsObj(ip_first_txt) && listIsInSubtree(ctx, host_ip, ip_first_txt);
            if (jsIsObj(st) && !ip_first_survived) {
                const post_sc_ip = getPropCStr(ctx, range, "startContainer");
                defer JS_FreeValue(ctx, post_sc_ip);
                let wrote_ov_ip = false;
                if (jsIsObj(post_sc_ip)) {
                    if (ip_saved_bold && !isNodeStyledForCommand(ctx, post_sc_ip, "bold") && getStyleOverride(ctx, st, "bold") == null) {
                        setStyleOverride(ctx, st, "bold", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_italic && !isNodeStyledForCommand(ctx, post_sc_ip, "italic") && getStyleOverride(ctx, st, "italic") == null) {
                        setStyleOverride(ctx, st, "italic", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_underline && !isNodeStyledForCommand(ctx, post_sc_ip, "underline") && getStyleOverride(ctx, st, "underline") == null) {
                        setStyleOverride(ctx, st, "underline", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_strike && !isNodeStyledForCommand(ctx, post_sc_ip, "strikethrough") && getStyleOverride(ctx, st, "strikethrough") == null) {
                        setStyleOverride(ctx, st, "strikethrough", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_sub && !isNodeStyledForCommand(ctx, post_sc_ip, "subscript") && getStyleOverride(ctx, st, "subscript") == null) {
                        setStyleOverride(ctx, st, "subscript", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_sup && !isNodeStyledForCommand(ctx, post_sc_ip, "superscript") && getStyleOverride(ctx, st, "superscript") == null) {
                        setStyleOverride(ctx, st, "superscript", true);
                        wrote_ov_ip = true;
                    }
                    if (ip_saved_vals.fontname != null || ip_saved_vals.fontsize != null || ip_saved_vals.forecolor != null || ip_saved_vals.backcolor != null || ip_saved_vals.createlink != null) {
                        let post_vals_ip = delCollectInlineValueStyles(ctx, post_sc_ip, host_ip, alloc);
                        defer post_vals_ip.freeAll(alloc);
                        if (ip_saved_vals.fontname != null && post_vals_ip.fontname == null && !isOverridePropActive(ctx, st, "override_fontname")) {
                            setValueOverride(ctx, st, "fontname", ip_saved_vals.fontname.?);
                            wrote_ov_ip = true;
                        }
                        if (ip_saved_vals.fontsize != null && post_vals_ip.fontsize == null && !isOverridePropActive(ctx, st, "override_fontsize")) {
                            setValueOverride(ctx, st, "fontsize", ip_saved_vals.fontsize.?);
                            wrote_ov_ip = true;
                        }
                        if (ip_saved_vals.forecolor != null && post_vals_ip.forecolor == null && !isOverridePropActive(ctx, st, "override_forecolor")) {
                            setValueOverride(ctx, st, "forecolor", ip_saved_vals.forecolor.?);
                            wrote_ov_ip = true;
                        }
                        if (ip_saved_vals.backcolor != null && post_vals_ip.backcolor == null && !isOverridePropActive(ctx, st, "override_backcolor")) {
                            setValueOverride(ctx, st, "backcolor", ip_saved_vals.backcolor.?);
                            wrote_ov_ip = true;
                        }
                        if (ip_saved_vals.createlink != null && post_vals_ip.createlink == null && !isOverridePropActive(ctx, st, "override_createlink")) {
                            setValueOverride(ctx, st, "createlink", ip_saved_vals.createlink.?);
                            wrote_ov_ip = true;
                        }
                    }
                }
                if (wrote_ov_ip) {
                    recordOverrideRange(ctx, st, range);
                }
            }
        }
        if (ok_ip && jsIsObj(host_ip)) {
            const after_html_ip = getPropCStr(ctx, host_ip, "innerHTML");
            pushSnapshotUndoEntry(ctx, st, host_ip, before_html_ip, after_html_ip);
            JS_FreeValue(ctx, after_html_ip);
        }
        if (ok_ip && had_ov_ip) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_ip);
    }

    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            syncOverridesWithRange(ctx, st, range);
            const had_ov_hr = hasAnyActiveOverride(ctx, st);
            const ok_hr = performInsertHorizontalRule(ctx, doc, range, ce_fn, alloc);
            if (ok_hr && had_ov_hr) refreshOverrideRangeIfActive(ctx, this_val, st, range);
            return jsBool(ok_hr);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "insertimage")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let src_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) src_s = vs;
        }
        defer if (src_s.len > 0) unsafe { alloc.free(src_s); }
        if (src_s.len == 0) return jsBool(false);
        const swc_im_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_im = jsToBool(ctx, swc_im_v);
        JS_FreeValue(ctx, swc_im_v);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_im = hasAnyActiveOverride(ctx, st);
        const ok_im = performInsertImage(ctx, doc, range, src_s, swc_im, alloc);
        if (ok_im && had_ov_im) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_im);
    }

    if (std.mem.eql(u8, cmd, "inserthtml")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const ih_val = if (has_checked_insert_html) checked_insert_html else value;
        let html_s: []u8 = [];
        if (!jsIsUndefined(ih_val) && !jsIsNull(ih_val)) {
            if (vs := valueToSlice(ctx, ih_val, alloc)) html_s = vs;
        }
        defer if (html_s.len > 0) unsafe { alloc.free(html_s); }
        const swc_ih_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ih = jsToBool(ctx, swc_ih_v);
        JS_FreeValue(ctx, swc_ih_v);
        const dps_ih_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_ih: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_ih_v, alloc)) dps_ih = s;
        JS_FreeValue(ctx, dps_ih_v);
        defer if (dps_ih.len > 0) unsafe { alloc.free(dps_ih); }
        const sep_ih: []const u8 = if (std.mem.eql(u8, dps_ih, "p")) "p" else "div";
        syncOverridesWithRange(ctx, st, range);
        const had_ov_ih = hasAnyActiveOverride(ctx, st);
        const ok_ih = performInsertHtml(ctx, doc, range, html_s, swc_ih, sep_ih);
        if (ok_ih && had_ov_ih) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_ih);
    }

    return jsBool(false);
}


fn installEditingCommandsOnTarget(ctx: *JSContext, target: JSValue) {
    if (!jsIsObj(target)) return;
    webidlDefineMethod(ctx, target, "queryCommandSupported", qjs_edit_query_command_supported, 1);
    webidlDefineMethod(ctx, target, "queryCommandEnabled", qjs_edit_query_command_enabled, 1);
    webidlDefineMethod(ctx, target, "queryCommandState", qjs_edit_query_command_state, 1);
    webidlDefineMethod(ctx, target, "queryCommandIndeterm", qjs_edit_query_command_indeterm, 1);
    webidlDefineMethod(ctx, target, "queryCommandValue", qjs_edit_query_command_value, 1);
    webidlDefineMethod(ctx, target, "execCommand", qjs_edit_exec_command, 3);
}


@c fn qjs_install_editing_commands(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    installEditingCommandsOnTarget(ctx, unsafe { argv[0] });
    return jsUndefined();
}


pub fn registerEditingCommands(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_installEditingCommands", qjs_install_editing_commands, 1);

    const doc_ctor = getPropCStr(ctx, global, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (jsIsObj(doc_ctor)) {
        const doc_proto = getPropCStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, doc_proto);
        if (jsIsObj(doc_proto)) {
            installEditingCommandsOnTarget(ctx, doc_proto);
        }
    }

    const doc_obj = getPropCStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc_obj);
    if (jsIsObj(doc_obj)) {
        const existing_exec = getPropCStr(ctx, doc_obj, "execCommand");
        const has_exec = JS_IsFunction(ctx, existing_exec);
        JS_FreeValue(ctx, existing_exec);
        if (!has_exec) {
            installEditingCommandsOnTarget(ctx, doc_obj);
        }
    }
}
