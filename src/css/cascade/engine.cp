// src/css/cascade/engine.cp
// Public `Cascade` namespace struct delegating to acyclic cascade engine submodules.

import { Document, NodeData, NodeId } from "../../dom/dom.cp";
import { CssColor, CssProperty } from "cap:css";
import { Visibility, CqEval, FilterChain } from "./types.cp";
import { BoxQuad, ClipPath } from "./values.cp";
import * as _val from "./values.cp";
import * as _sg from "./shapes_grad.cp";
import { ComputedStyle } from "./computed_style.cp";
import { StyleSheet, MatchedDeclEntry } from "./stylesheet.cp";
import * as _eh from "./engine_helpers.cp";
import * as _ac from "./anim_counters.cp";
import * as _ec from "./engine_core.cp";
import * as _cq from "./containers.cp";

pub struct Cascade {
    static fn packWeight(important: bool, is_inline: bool, specificity: u32, source_order: u32): u64 {
        return _eh.packWeight(important, is_inline, specificity, source_order);
    }

    static fn packWeightLayered(important: bool, is_inline: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
        return _eh.packWeightLayered(important, is_inline, layer_order, specificity, source_order);
    }

    static fn packWeightLayeredScoped(important: bool, is_inline: bool, is_shadow: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
        return _eh.packWeightLayeredScoped(important, is_inline, is_shadow, layer_order, specificity, source_order);
    }

    static fn getNodeShadowRoot(doc: *const Document, node_id: NodeId): NodeId {
        return _eh.getNodeShadowRoot(doc, node_id);
    }

    static fn matchHostSelector(doc: *const Document, node_id: NodeId, raw_sel: []const u8): u32? {
        return _eh.matchHostSelector(doc, node_id, raw_sel);
    }

    static fn matchSlottedSelector(doc: *const Document, node_id: NodeId, scope_sr: NodeId, raw_sel: []const u8): u32? {
        return _eh.matchSlottedSelector(doc, node_id, scope_sr, raw_sel);
    }

    static fn hasCqUnit(s: []const u8): bool {
        return _eh.hasCqUnit(s);
    }

    static fn resolveContainerBoxDims(
        doc: *const Document,
        node_id: NodeId,
        styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
        out_w: *f32,
        out_h: *f32,
    ): bool {
        return _eh.resolveContainerBoxDims(doc, node_id, styles, box_widths, box_heights, root_font_px, out_w, out_h);
    }

    static fn isUnitlessCqFoldProp(prop_name: []const u8): bool {
        return _eh.isUnitlessCqFoldProp(prop_name);
    }

    static fn resolveContainerUnitsInValue(
        raw: []const u8,
        doc: *const Document,
        node_id: NodeId,
        styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
        prop_name: []const u8,
        out_buf: []u8,
    ): []const u8 {
        return _eh.resolveContainerUnitsInValue(raw, doc, node_id, styles, box_widths, box_heights, root_font_px, prop_name, out_buf);
    }

    static fn canonicalRevertPropName(raw_name: []const u8, is_rtl: bool): []const u8 {
        return _eh.canonicalRevertPropName(raw_name, is_rtl);
    }

    static fn propsOverlapForRevert(a_raw: []const u8, b_raw: []const u8): bool {
        return _eh.propsOverlapForRevert(a_raw, b_raw);
    }

    static fn propsOverlapForRevertDir(a_raw: []const u8, b_raw: []const u8, is_rtl: bool): bool {
        return _eh.propsOverlapForRevertDir(a_raw, b_raw, is_rtl);
    }

    static fn isRevertOrAllDecl(prop: *const CssProperty): bool {
        return _eh.isRevertOrAllDecl(prop);
    }

    static fn isVisitedAllowedProp(name: []const u8): bool {
        return _eh.isVisitedAllowedProp(name);
    }

    static fn appendDeclForRevert(
        buf: *[128]MatchedDeclEntry,
        count: *usize,
        prop: CssProperty,
        weight: u64,
        origin: u8,
        layer_order: u16,
        rule_id: u32,
        is_important: bool,
    ) {
        _eh.appendDeclForRevert(buf, count, prop, weight, origin, layer_order, rule_id, is_important);
    }

    static fn hasSiblingFnIgnoreCase(s: []const u8): bool {
        return _eh.hasSiblingFnIgnoreCase(s);
    }

    static fn computeSiblingIndexAndCount(doc: *const Document, node_id: NodeId): [2]i32 {
        return _eh.computeSiblingIndexAndCount(doc, node_id);
    }

    static fn resolveSiblingFnsInValue(raw_val: []const u8, doc: *const Document, node_id: NodeId, out_buf: []u8): []const u8 {
        return _eh.resolveSiblingFnsInValue(raw_val, doc, node_id, out_buf);
    }

    static fn hasAttrFnIgnoreCase(s: []const u8): bool {
        return _eh.hasAttrFnIgnoreCase(s);
    }

    static fn applyPropertyWithCq(
        style: *ComputedStyle,
        prop: *const CssProperty,
        weight: u64,
        root_font_px: f32,
        doc: *const Document,
        node_id: NodeId,
        styles: []const ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
    ) {
        _eh.applyPropertyWithCq(style, prop, weight, root_font_px, doc, node_id, styles, box_widths, box_heights);
    }

    static fn parseBoxQuad(val_str: []const u8): BoxQuad? {
        return _val.parseBoxQuad(val_str);
    }

    static fn parseBorderWidthToken(val_str: []const u8, root_font_px: f32): f32 {
        return _val.parseBorderWidthToken(val_str, root_font_px);
    }

    static fn parseColorTokenFromShorthand(val_str: []const u8): CssColor? {
        return _val.parseColorTokenFromShorthand(val_str);
    }

    static fn findBeforeMarkerPseudo(raw_sel: []const u8): usize? { return _eh.findBeforeMarkerPseudo(raw_sel); }
    static fn findAfterMarkerPseudo(raw_sel: []const u8): usize? { return _eh.findAfterMarkerPseudo(raw_sel); }
    static fn findBeforePseudo(raw_sel: []const u8): usize? { return _eh.findBeforePseudo(raw_sel); }
    static fn findAfterPseudo(raw_sel: []const u8): usize? { return _eh.findAfterPseudo(raw_sel); }
    static fn findWebkitScrollbarPseudo(raw_sel: []const u8): usize? { return _eh.findWebkitScrollbarPseudo(raw_sel); }
    static fn findMarkerPseudo(raw_sel: []const u8): usize? { return _eh.findMarkerPseudo(raw_sel); }
    static fn findFirstLetterPseudo(raw_sel: []const u8): usize? { return _eh.findFirstLetterPseudo(raw_sel); }
    static fn findFirstLinePseudo(raw_sel: []const u8): usize? { return _eh.findFirstLinePseudo(raw_sel); }
    static fn applyFirstLetterDecl(st: *ComputedStyle, decl: *const CssProperty) { _eh.applyFirstLetterDecl(st, decl); }
    static fn applyFirstLineDecl(st: *ComputedStyle, decl: *const CssProperty) { _eh.applyFirstLineDecl(st, decl); }
    static fn findPlaceholderPseudo(raw_sel: []const u8): usize? { return _eh.findPlaceholderPseudo(raw_sel); }
    static fn findBackdropPseudo(raw_sel: []const u8): usize? { return _eh.findBackdropPseudo(raw_sel); }
    static fn setBackdropBackgroundColor(st: *ComputedStyle, c: CssColor) { _eh.setBackdropBackgroundColor(st, c); }
    static fn setBackdropVisibility(st: *ComputedStyle, v: Visibility) { _eh.setBackdropVisibility(st, v); }
    static fn expandCssAttrInValue(raw: []const u8, node: *const NodeData, out_buf: []u8): []const u8 {
        return _eh.expandCssAttrInValue(raw, node, out_buf);
    }

    static fn applyProperty(style: *ComputedStyle, prop: *const CssProperty, weight: u64, root_font_px: f32) {
        style.applyProperty(prop, weight, root_font_px);
    }

    static fn computeStyles(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        root_font_px: f32,
    ) {
        let empty_bw: [0]f32 = [];
        let empty_bh: [0]f32 = [];
        _ec.computeStylesInternal(doc, sheet, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
    }

    static fn findQuirksBodyElement(doc: *const Document): NodeId {
        return _eh.findQuirksBodyElement(doc);
    }

    static fn computeStylesInternal(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        _ec.computeStylesInternal(doc, sheet, out_styles, box_widths, box_heights, root_font_px);
    }

    static fn parseClipPathValue(raw: []const u8): ClipPath? {
        return _sg.parseClipPathValue(raw);
    }

    static fn interpolateFilterChain(a: FilterChain, b: FilterChain, t: f32): FilterChain {
        return _ac.interpolateFilterChain(a, b, t);
    }

    static fn applyAnimationKeyframes(
        doc: *const Document,
        sheet: *const StyleSheet,
        node_id: NodeId,
        out_styles: []ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        _ac.applyAnimationKeyframes(doc, sheet, node_id, out_styles, box_widths, box_heights, root_font_px);
    }

    static fn resolveCountersAndPseudo(doc: *const Document, styles: []ComputedStyle) {
        _ac.resolveCountersAndPseudo(doc, styles);
    }

    static fn evalContainerCondition3(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, w: f32, h: f32, font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
        return _cq.evalContainerCondition3(cond_raw, container_node, container_style, w, h, font_px, root_font_px, root_lh_px);
    }

    static fn evalContainerCondition(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, w: f32, h: f32, font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
        return _cq.evalContainerCondition(cond_raw, container_node, container_style, w, h, font_px, root_font_px, root_lh_px);
    }

    static fn applyPseudoRuleDecl(
        st: *ComputedStyle,
        matched_before: bool,
        matched_after: bool,
        decl: *const CssProperty,
        effective_root_font_px: f32,
    ) {
        _cq.applyPseudoRuleDecl(st, matched_before, matched_after, decl, effective_root_font_px);
    }

    static fn setWebkitScrollbarHidden(st: *ComputedStyle) { _cq.setWebkitScrollbarHidden(st); }
    static fn setMarkerContentNone(st: *ComputedStyle, v: bool) { _eh.setMarkerContentNone(st, v); }
    static fn applyMarkerContentDecl(st: *ComputedStyle, raw_val: []const u8) { _eh.applyMarkerContentDecl(st, raw_val); }
    static fn applyMarkerDecl(st: *ComputedStyle, decl: *const CssProperty, root_font_px: f32) { _eh.applyMarkerDecl(st, decl, root_font_px); }
    static fn normalizePseudoBase(base_raw: []const u8, buf: []u8): []const u8 { return _eh.normalizePseudoBase(base_raw, buf); }
    static fn setAccentColorSlot(st: *ComputedStyle, w: u64, c: CssColor) { _cq.setAccentColorSlot(st, w, c); }
    static fn setPlaceholderColor(st: *ComputedStyle, c: CssColor) { _cq.setPlaceholderColor(st, c); }
    static fn containerMatchesName(anc_cname: []const u8, req_name: []const u8): bool { return _cq.containerMatchesName(anc_cname, req_name); }
    static fn applyContainerDecl(st: *ComputedStyle, node: *const NodeData, decl: *const CssProperty, weight: u64, root_font_px: f32) {
        _cq.applyContainerDecl(st, node, decl, weight, root_font_px);
    }

    static fn computeStylesWithContainers(
        doc: *const Document,
        sheet: *const StyleSheet,
        out_styles: []ComputedStyle,
        box_widths: []const f32,
        box_heights: []const f32,
        root_font_px: f32,
    ) {
        _cq.computeStylesWithContainers(doc, sheet, out_styles, box_widths, box_heights, root_font_px);
    }
}
