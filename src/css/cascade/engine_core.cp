// src/css/cascade/engine_core.cp
// Primary topological CSS cascade pass (`computeStylesInternal`).

import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../../dom/dom.cp";
import { SelectorList, Matcher } from "../matcher.cp";
import { HtmlTag } from "../../html/tags.cp";
import { WebfontStyleMetrics, parsePseudoContentValue, hasDynamicPseudoContent } from "../font_face.cp";
import { Direction, UnicodeBidi, resolveFirstStrongDirection } from "../bidi.cp";
import { CssColor, CssUnit, CssLength, CssProperty } from "cap:css";
import {
    cascadeFirstStrongInText,
    isCssRevertKeyword,
    BoxOrient,
    CssCounterOp,
    parseCounterOps,
    Display,
    Visibility,
    FlexDirection,
    cascadeViewportW,
    cascadeViewportH,
    setCascadeViewportW,
    setCascadeViewportH,
    cascadeRootLhPx,
    setCascadeRootLhPx,
    setCascadeCurrentLhPx,
    resetResolvedCpPool,
    hasVarCallIgnoreCase,
    sanitizeInlineStyle,
    OverflowMode,
    PROP_FONT_SIZE,
    PROP_COLOR,
    PROP_FONT_FAMILY,
    PROP_ACCENT_COLOR,
    PROP_DIRECTION,
    PROP_UNICODE_BIDI,
} from "./types.cp";
import { ClipPathKind, ClipRadiusKind, LengthPercentageOrAuto, parseColorTokenFromShorthand } from "./values.cp";
import { ComputedStyle } from "./computed_style.cp";
import { UNLAYERED_ORDER, MatchedDeclEntry, StyleSheet, SelectorMap } from "./stylesheet.cp";
import {
    packWeight,
    packWeightLayered,
    packWeightLayeredScoped,
    getNodeShadowRoot,
    matchHostSelector,
    matchSlottedSelector,
    propsOverlapForRevert,
    propsOverlapForRevertDir,
    isRevertOrAllDecl,
    isVisitedAllowedProp,
    appendDeclForRevert,
    applyPropertyWithCq,
    findBeforeMarkerPseudo,
    findAfterMarkerPseudo,
    findBeforePseudo,
    findAfterPseudo,
    findWebkitScrollbarPseudo,
    findMarkerPseudo,
    findFirstLetterPseudo,
    findFirstLinePseudo,
    applyFirstLetterDecl,
    applyFirstLineDecl,
    findPlaceholderPseudo,
    findBackdropPseudo,
    setBackdropBackgroundColor,
    setBackdropVisibility,
    expandCssAttrInValue,
    findQuirksBodyElement,
    applyMarkerDecl,
    normalizePseudoBase,
} from "./engine_helpers.cp";
import { applyAnimationKeyframes, resolveCountersAndPseudo } from "./anim_counters.cp";

pub fn computeStylesInternal(
    doc: *const Document,
    sheet: *const StyleSheet,
    out_styles: []ComputedStyle,
    box_widths: []const f32,
    box_heights: []const f32,
    root_font_px: f32,
) {
    const prev_vw = cascadeViewportW();
    const prev_vh = cascadeViewportH();
    const prev_root_lh = cascadeRootLhPx();
    setCascadeViewportW(if (std.math.isFinite(sheet.viewport_w) && sheet.viewport_w > 0.0) sheet.viewport_w else 800.0);
    setCascadeViewportH(if (std.math.isFinite(sheet.viewport_h) && sheet.viewport_h > 0.0) sheet.viewport_h else 600.0);
    setCascadeRootLhPx(@round(root_font_px * (17.0 / 16.0)) + @round(root_font_px * (5.0 / 16.0)));
    defer {
        setCascadeViewportW(prev_vw);
        setCascadeViewportH(prev_vh);
        setCascadeRootLhPx(prev_root_lh);
    }
    const total = doc.nodes.items.len;
    if (out_styles.len == 0) return;
    resetResolvedCpPool();
    out_styles[0] = ComputedStyle{};

    const quirks_body_id = findQuirksBodyElement(doc);
    // Pre-scan stylesheet selectors once for pseudo-element tokens so the
    // per-node × per-rule × per-selector loop skips repeated mem.find scans.
    let sheet_has_range_thumb = false;
    let sheet_has_placeholder = false;
    let sheet_has_backdrop = false;
    let sheet_has_before_marker = false;
    let sheet_has_after_marker = false;
    let sheet_has_before = false;
    let sheet_has_after = false;
    let sheet_has_webkit_scrollbar = false;
    let sheet_has_marker = false;
    let sheet_has_first_letter = false;
    let sheet_has_first_line = false;
    let sheet_has_double_colon = false;
    let pr_i: usize = 0;
    while (pr_i < sheet.rule_count) : (pr_i += 1) {
        const rules = sheet.rules_ptr ?? break;
        const pr_rule = &rules[pr_i];
        let ps_i: usize = 0;
        while (ps_i < pr_rule.selectors.count) : (ps_i += 1) {
            const ps_raw = pr_rule.selectors.selectors[ps_i].raw;
            if (std.mem.indexOfScalar(u8, ps_raw, ':') == null) continue;
            if (!sheet_has_double_colon && std.mem.indexOf(u8, ps_raw, "::") != null) {
                sheet_has_double_colon = true;
            }
            if (!sheet_has_range_thumb && (std.mem.indexOf(u8, ps_raw, "::-webkit-slider-thumb") != null || std.mem.indexOf(u8, ps_raw, "::-moz-range-thumb") != null)) {
                sheet_has_range_thumb = true;
            }
            if (!sheet_has_placeholder && findPlaceholderPseudo(ps_raw) != null) {
                sheet_has_placeholder = true;
            }
            if (!sheet_has_backdrop && findBackdropPseudo(ps_raw) != null) {
                sheet_has_backdrop = true;
            }
            if (!sheet_has_before_marker && findBeforeMarkerPseudo(ps_raw) != null) {
                sheet_has_before_marker = true;
            }
            if (!sheet_has_after_marker && findAfterMarkerPseudo(ps_raw) != null) {
                sheet_has_after_marker = true;
            }
            if (!sheet_has_before && findBeforePseudo(ps_raw) != null) {
                sheet_has_before = true;
            }
            if (!sheet_has_after && findAfterPseudo(ps_raw) != null) {
                sheet_has_after = true;
            }
            if (!sheet_has_webkit_scrollbar && findWebkitScrollbarPseudo(ps_raw) != null) {
                sheet_has_webkit_scrollbar = true;
            }
            if (!sheet_has_marker && findMarkerPseudo(ps_raw) != null) {
                sheet_has_marker = true;
            }
            if (!sheet_has_first_letter && findFirstLetterPseudo(ps_raw) != null) {
                sheet_has_first_letter = true;
            }
            if (!sheet_has_first_line && findFirstLinePseudo(ps_raw) != null) {
                sheet_has_first_line = true;
            }
        }
    }
    const sheet_has_any_pseudo = sheet_has_range_thumb || sheet_has_placeholder ||
        sheet_has_backdrop || sheet_has_before_marker || sheet_has_after_marker ||
        sheet_has_before || sheet_has_after || sheet_has_webkit_scrollbar ||
        sheet_has_marker || sheet_has_first_letter || sheet_has_first_line ||
        sheet_has_double_colon;
    let sel_map = SelectorMap.build(sheet, std.heap.c_allocator);
    let effective_root_font_px: f32 = root_font_px;
    let nid: usize = 1;
    while (nid < total && nid < out_styles.len) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        let style = ComputedStyle{};

        if (node.node_type != NodeType.Element) {
            if (node.node_type == NodeType.Document && std.mem.eql(u8, node.tag_name, "#shadow-root") && node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
                style.initForNode(node, &out_styles[@as(usize, node.parent)]);
            } else if (node.node_type == NodeType.Text && node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
                const p_txt = &out_styles[@as(usize, node.parent)];
                style.webfont = p_txt.webfont;
                style.font_variant_caps = p_txt.font_variant_caps;
                style.font_feature_settings = p_txt.font_feature_settings;
                style.font_feature_count = p_txt.font_feature_count;
            }
            out_styles[nid] = style;
            continue;
        }

        let parent_style_ptr: (*const ComputedStyle)? = null;
        if (node.parent != NULL_NODE && @as(usize, node.parent) < nid) {
            parent_style_ptr = &out_styles[@as(usize, node.parent)];
        }
        style.initForNode(node, parent_style_ptr);

        let source_order: u32 = 1;
        const node_id_u32: NodeId = @intCast(nid);

        // 0a. HTML BiDi presentational hints (`dir` attribute, <bdi>, <bdo>)
        if (node.node_type == NodeType.Element) {
            const is_bdi = node.hasTag("bdi");
            const is_bdo = node.hasTag("bdo");
            if (dir_attr := node.getAttribute("dir")) {
                const ds = std.mem.trim(u8, dir_attr, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(ds, "ltr")) {
                    style.direction = Direction.Ltr;
                    style.is_dir_auto = false;
                    style.has_explicit_direction = true;
                    style.unicode_bidi = if (is_bdo) UnicodeBidi.IsolateOverride else UnicodeBidi.Isolate;
                } else if (std.ascii.eqlIgnoreCase(ds, "rtl")) {
                    style.direction = Direction.Rtl;
                    style.is_dir_auto = false;
                    style.has_explicit_direction = true;
                    style.unicode_bidi = if (is_bdo) UnicodeBidi.IsolateOverride else UnicodeBidi.Isolate;
                } else if (std.ascii.eqlIgnoreCase(ds, "auto")) {
                    style.is_dir_auto = true;
                    style.has_explicit_direction = true;
                    if (node.hasTag("textarea") || node.hasTag("input")) {
                        if (dyn_val := node.getAttribute("__capsurf_form_value")) {
                            style.direction = cascadeFirstStrongInText(dyn_val);
                        } else {
                            style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                        }
                    } else {
                        style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                    }
                    if (node.hasTag("pre") || node.hasTag("textarea")) {
                        style.unicode_bidi = UnicodeBidi.Plaintext;
                    } else {
                        style.unicode_bidi = UnicodeBidi.Isolate;
                    }
                } else if (is_bdi) {
                    style.is_dir_auto = true;
                    style.has_explicit_direction = true;
                    style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                    style.unicode_bidi = UnicodeBidi.Isolate;
                }
            } else if (is_bdi) {
                style.is_dir_auto = true;
                style.has_explicit_direction = true;
                style.direction = resolveFirstStrongDirection(doc, node_id_u32);
                style.unicode_bidi = UnicodeBidi.Isolate;
            }
        }

        // 0. Presentation attributes for SVG (e.g. fill)
        if (fill_attr := node.getAttribute("fill")) {
            const prop = CssProperty{
                name: "fill",
                value: fill_attr,
                important: false,
            };
            const w: u64 = 0;
            style.applyProperty(&prop, w, effective_root_font_px);
        }

        // 0b. HTML Table presentational hints (`cellspacing`, `cellpadding`) at weight 0
        if (node.node_type == NodeType.Element) {
            if (node.hasTag("table")) {
                if (cs_attr := node.getAttribute("cellspacing")) {
                    let cs_str = std.mem.trim(u8, cs_attr, " \t\r\n");
                    if (cs_str.len > 2 && std.ascii.endsWithIgnoreCase(cs_str, "px")) {
                        cs_str = std.mem.trim(u8, cs_str[0 .. cs_str.len - 2], " \t\r\n");
                    }
                    if (cs_str.len > 0 && cs_str[cs_str.len - 1] != '%') {
                        if (tbl_cs_px := std.fmt.parseFloat(f32, cs_str) catch null) {
                            if (std.math.isFinite(tbl_cs_px) && tbl_cs_px >= 0.0) {
                                style.border_spacing_h = tbl_cs_px;
                                style.border_spacing_v = tbl_cs_px;
                            }
                        }
                    }
                }
            } else if (node.hasTag("td") || node.hasTag("th")) {
                let anc = node.parent;
                let found_tbl = false;
                let depth_guard: usize = 0;
                while (anc != NULL_NODE && @as(usize, anc) < doc.nodes.items.len && depth_guard < 32) : (depth_guard += 1) {
                    const an = &doc.nodes.items[@as(usize, anc)];
                    if (an.node_type == NodeType.Element && an.hasTag("table")) {
                        if (cp_attr := an.getAttribute("cellpadding")) {
                            let cp_str = std.mem.trim(u8, cp_attr, " \t\r\n");
                            if (cp_str.len > 2 && std.ascii.endsWithIgnoreCase(cp_str, "px")) {
                                cp_str = std.mem.trim(u8, cp_str[0 .. cp_str.len - 2], " \t\r\n");
                            }
                            if (cp_str.len > 0 && cp_str[cp_str.len - 1] != '%') {
                                if (tbl_cp_px := std.fmt.parseFloat(f32, cp_str) catch null) {
                                    if (std.math.isFinite(tbl_cp_px) && tbl_cp_px >= 0.0) {
                                        const pad_lpa = LengthPercentageOrAuto.px(tbl_cp_px);
                                        style.padding_top = pad_lpa;
                                        style.padding_right = pad_lpa;
                                        style.padding_bottom = pad_lpa;
                                        style.padding_left = pad_lpa;
                                    }
                                }
                            }
                        }
                        found_tbl = true;
                        break;
                    }
                    anc = an.parent;
                }
                * = found_tbl;
            }
        }

        // 0c. HTML `width`/`height` presentational hints at weight 0 (HTML §15.3.2).
        // For replaced elements (`img`, `iframe`, `object`, `embed`, `video`), both percentage
        // and non-negative pixel dimension attributes map to CSS `width`/`height` at weight 0.
        // For `table`/`td`/`th`, only percentage hints are mapped here (px hints are handled
        // by table layout).
        if (node.node_type == NodeType.Element) {
            const is_replaced_dim_el = node.hasTag("img") || node.hasTag("iframe") || node.hasTag("object") || node.hasTag("embed") || node.hasTag("video");
            const is_table_dim_el = node.hasTag("table") || node.hasTag("td") || node.hasTag("th");
            if (is_replaced_dim_el || is_table_dim_el) {
                if (w_attr := node.getAttribute("width")) {
                    const ws = std.mem.trim(u8, w_attr, " \t\r\n");
                    let end: usize = 0;
                    let seen_dot = false;
                    let seen_digit = false;
                    while (end < ws.len) : (end += 1) {
                        const ch = ws[end];
                        if (ch >= '0' && ch <= '9') {
                            seen_digit = true;
                        } else if (ch == '.' && !seen_dot) {
                            seen_dot = true;
                        } else {
                            break;
                        }
                    }
                    if (seen_digit) {
                        if (wp := std.fmt.parseFloat(f32, ws[0..end]) catch null) {
                            if (std.math.isFinite(wp) && wp >= 0.0) {
                                if (end < ws.len && ws[end] == '%') {
                                    style.width = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: wp, unit: CssUnit.Percent } };
                                } else if (is_replaced_dim_el) {
                                    style.width = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: wp, unit: CssUnit.Px } };
                                }
                            }
                        }
                    }
                }
                if (h_attr := node.getAttribute("height")) {
                    const hs = std.mem.trim(u8, h_attr, " \t\r\n");
                    let end: usize = 0;
                    let seen_dot = false;
                    let seen_digit = false;
                    while (end < hs.len) : (end += 1) {
                        const ch = hs[end];
                        if (ch >= '0' && ch <= '9') {
                            seen_digit = true;
                        } else if (ch == '.' && !seen_dot) {
                            seen_dot = true;
                        } else {
                            break;
                        }
                    }
                    if (seen_digit) {
                        if (hp := std.fmt.parseFloat(f32, hs[0..end]) catch null) {
                            if (std.math.isFinite(hp) && hp >= 0.0) {
                                if (end < hs.len && hs[end] == '%') {
                                    style.height = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: hp, unit: CssUnit.Percent } };
                                } else if (is_replaced_dim_el) {
                                    style.height = LengthPercentageOrAuto{ is_auto: false, length: CssLength{ value: hp, unit: CssUnit.Px } };
                                }
                            }
                        }
                    }
                }
            }
        }

        // 1. Match stylesheet rules in source order
        const is_range_input = node.hasTag("input") && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "range");
        let placeholder_color_raw: []const u8 = "";
        let placeholder_color_weight: u64 = 0;
        let backdrop_bg_raw: []const u8 = "";
        let backdrop_bg_weight: u64 = 0;
        let backdrop_vis_raw: []const u8 = "";
        let backdrop_vis_weight: u64 = 0;
        let has_revert_or_all = false;
        let matched_rules: [64]usize = [0; 64];
        let matched_specs: [64]u32 = [0; 64];
        let matched_visited: [64]bool = [false; 64];
        let matched_rule_cnt: usize = 0;

        const node_shadow_root = getNodeShadowRoot(doc, node_id_u32);
        let cand_rules: [512]u16 = undefined;
        let cand_count: usize = 0;
        const use_sel_map = sel_map.valid && sheet.rule_count > 0;
        if (use_sel_map) {
            let seen_bits: [8]u64 = [0; 8];
            sel_map.collectUniversal(&seen_bits, &cand_rules, &cand_count);
            if (node.tag_name.len > 0) {
                sel_map.lookupTag(NodeData.extractLocalName(node.tag_name), &seen_bits, &cand_rules, &cand_count);
            }
            const elem_id = if (node.id_attr.len > 0) node.id_attr else (node.getAttribute("id") ?? "");
            if (elem_id.len > 0) {
                sel_map.lookupId(elem_id, &seen_bits, &cand_rules, &cand_count);
            }
            if (!doc.in_quirks_mode && node.class_count > 0 && node.class_count < 16) {
                let ci: usize = 0;
                while (ci < node.class_count) : (ci += 1) {
                    sel_map.lookupClass(node.classes[ci], &seen_bits, &cand_rules, &cand_count);
                }
            } else if (node.class_attr.len > 0) {
                let cit = std.mem.tokenizeAny(u8, node.class_attr, " \t\r\n");
                while (cw := cit.next()) {
                    sel_map.lookupClass(cw, &seen_bits, &cand_rules, &cand_count);
                }
            } else if (doc.in_quirks_mode) {
                if (ca := node.getAttribute("class")) {
                    let cit = std.mem.tokenizeAny(u8, ca, " \t\r\n");
                    while (cw := cit.next()) {
                        sel_map.lookupClass(cw, &seen_bits, &cand_rules, &cand_count);
                    }
                }
            }
            // Sort candidate rule indices ascending to preserve exact cascade source order
            let si_c: usize = 1;
            while (si_c < cand_count) : (si_c += 1) {
                const key = cand_rules[si_c];
                let sj_c: usize = si_c;
                while (sj_c > 0 && cand_rules[sj_c - 1] > key) : (sj_c -= 1) {
                    cand_rules[sj_c] = cand_rules[sj_c - 1];
                }
                cand_rules[sj_c] = key;
            }
        }
        const iter_limit: usize = if (use_sel_map) cand_count else sheet.rule_count;
        let iter_i: usize = 0;
        while (iter_i < iter_limit) : (iter_i += 1) {
            const r_i: usize = if (use_sel_map) @as(usize, cand_rules[iter_i]) else iter_i;
            const rules = sheet.rules_ptr ?? break;
            const rule = &rules[r_i];
            const is_shadow_scoped_rule = (rule.scope_shadow_root != NULL_NODE);
            if (is_shadow_scoped_rule) {
                let matched_shadow = false;
                let best_shadow_spec: u32 = 0;
                let si_s: usize = 0;
                while (si_s < rule.selectors.count) : (si_s += 1) {
                    const raw_sel = rule.selectors.selectors[si_s].raw;
                    if (node.shadow_root == rule.scope_shadow_root) {
                        if (sp := matchHostSelector(doc, node_id_u32, raw_sel)) {
                            if (!matched_shadow || sp >= best_shadow_spec) {
                                best_shadow_spec = sp;
                            }
                            matched_shadow = true;
                            continue;
                        }
                    }
                    if (sp := matchSlottedSelector(doc, node_id_u32, rule.scope_shadow_root, raw_sel)) {
                        if (!matched_shadow || sp >= best_shadow_spec) {
                            best_shadow_spec = sp;
                        }
                        matched_shadow = true;
                        continue;
                    }
                    if (node_shadow_root == rule.scope_shadow_root) {
                        if (matchHostSelector(doc, node_id_u32, raw_sel) == null &&
                            !std.ascii.startsWithIgnoreCase(std.mem.trim(u8, raw_sel, " \t\r\n"), "::slotted("))
                        {
                            const sel_ptr = &rule.selectors.selectors[si_s];
                            if (Matcher.matchesSelector(doc, node_id_u32, sel_ptr)) {
                                const sp = sel_ptr.specificityU32();
                                if (!matched_shadow || sp >= best_shadow_spec) {
                                    best_shadow_spec = sp;
                                }
                                matched_shadow = true;
                            }
                        }
                    }
                }
                if (matched_shadow) {
                    if (matched_rule_cnt < 64) {
                        matched_rules[matched_rule_cnt] = r_i;
                        matched_specs[matched_rule_cnt] = best_shadow_spec;
                        matched_rule_cnt += 1;
                    }
                    if (!has_revert_or_all) {
                        let cd_s: usize = 0;
                        while (cd_s < rule.decl_count) : (cd_s += 1) {
                            if (isRevertOrAllDecl(&rule.declarations[cd_s])) {
                                has_revert_or_all = true;
                                break;
                            }
                        }
                    }
                    if (!has_revert_or_all) {
                        let ci_s: usize = 0;
                        while (ci_s < rule.important_count) : (ci_s += 1) {
                            if (isRevertOrAllDecl(&rule.important_declarations[ci_s])) {
                                has_revert_or_all = true;
                                break;
                            }
                        }
                    }
                }
                if (node_shadow_root != rule.scope_shadow_root) {
                    continue;
                }
            }
            if (!is_shadow_scoped_rule && node_shadow_root != NULL_NODE) {
                continue;
            }
            let has_range_thumb_pseudo = false;
            let has_non_pseudo_sel = false;
            let matched_range_thumb = false;
            let matched_before_pseudo = false;
            let matched_after_pseudo = false;
            let matched_before_marker_pseudo = false;
            let matched_after_marker_pseudo = false;
            let matched_marker_pseudo = false;
            let matched_first_letter_pseudo = false;
            let matched_first_line_pseudo = false;
            let matched_webkit_scrollbar_pseudo = false;
            let matched_placeholder_pseudo = false;
            let placeholder_spec: u32 = 0;
            let matched_backdrop_pseudo = false;
            let backdrop_spec: u32 = 0;
            if (!sheet_has_any_pseudo) {
                has_non_pseudo_sel = (rule.selectors.count > 0);
            } else {
                let si_p: usize = 0;
                while (si_p < rule.selectors.count) : (si_p += 1) {
                    const raw_sel = rule.selectors.selectors[si_p].raw;
                    if (std.mem.indexOfScalar(u8, raw_sel, ':') == null) {
                        has_non_pseudo_sel = true;
                        continue;
                    }
                    if (sheet_has_range_thumb) {
                        let thumb_pos: usize? = std.mem.indexOf(u8, raw_sel, "::-webkit-slider-thumb");
                        if (thumb_pos == null) {
                            thumb_pos = std.mem.indexOf(u8, raw_sel, "::-moz-range-thumb");
                        }
                        if (tp := thumb_pos) {
                            has_range_thumb_pseudo = true;
                            if (is_range_input && !matched_range_thumb) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..tp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_range_thumb = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_placeholder) {
                        if (pp := findPlaceholderPseudo(raw_sel)) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..pp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                                if (!matched_placeholder_pseudo || sp > placeholder_spec) {
                                    placeholder_spec = sp;
                                }
                                matched_placeholder_pseudo = true;
                            }
                            continue;
                        }
                    }
                    if (sheet_has_backdrop) {
                        if (bdp := findBackdropPseudo(raw_sel)) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bdp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                                if (!matched_backdrop_pseudo || sp > backdrop_spec) {
                                    backdrop_spec = sp;
                                }
                                matched_backdrop_pseudo = true;
                            }
                            continue;
                        }
                    }
                    if (sheet_has_before_marker) {
                        if (bmp := findBeforeMarkerPseudo(raw_sel)) {
                            if (!matched_before_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..bmp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_before_marker_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_after_marker) {
                        if (amp := findAfterMarkerPseudo(raw_sel)) {
                            if (!matched_after_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..amp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_after_marker_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_before) {
                        if (bp := findBeforePseudo(raw_sel)) {
                            if (!matched_before_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..bp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_before_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_after) {
                        if (ap := findAfterPseudo(raw_sel)) {
                            if (!matched_after_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..ap], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_after_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_webkit_scrollbar) {
                        if (wsp := findWebkitScrollbarPseudo(raw_sel)) {
                            if (!matched_webkit_scrollbar_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..wsp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_webkit_scrollbar_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_marker) {
                        if (mp := findMarkerPseudo(raw_sel)) {
                            if (!matched_marker_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..mp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_marker_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_first_letter) {
                        if (flp := findFirstLetterPseudo(raw_sel)) {
                            if (!matched_first_letter_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..flp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_first_letter_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (sheet_has_first_line) {
                        if (flnp := findFirstLinePseudo(raw_sel)) {
                            if (!matched_first_line_pseudo) {
                                const base_raw = std.mem.trim(u8, raw_sel[0..flnp], " \t\r\n");
                                let base_buf: [256]u8 = undefined;
                                const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                                const base_list = SelectorList.parse(base_sel_str);
                                if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                    matched_first_line_pseudo = true;
                                }
                            }
                            continue;
                        }
                    }
                    if (!sheet_has_double_colon || std.mem.indexOf(u8, raw_sel, "::") == null) {
                        has_non_pseudo_sel = true;
                    }
                }
            }
            if (matched_webkit_scrollbar_pseudo) {
                let wd_i: usize = 0;
                while (wd_i < rule.decl_count) : (wd_i += 1) {
                    const decl = &rule.declarations[wd_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                        const dv = std.mem.trim(u8, decl.value, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(dv, "none")) {
                            style.webkit_scrollbar_hidden = true;
                        }
                    }
                }
            }
            if (matched_placeholder_pseudo) {
                let pd_i: usize = 0;
                while (pd_i < rule.decl_count) : (pd_i += 1) {
                    const decl = &rule.declarations[pd_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                        const w = packWeightLayered(false, false, rule.layer_order, placeholder_spec, source_order);
                        source_order += 1;
                        if (w >= placeholder_color_weight) {
                            placeholder_color_weight = w;
                            placeholder_color_raw = decl.value;
                        }
                    }
                }
                let pi_i: usize = 0;
                while (pi_i < rule.important_count) : (pi_i += 1) {
                    const decl = &rule.important_declarations[pi_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                        const w = packWeightLayered(true, false, rule.layer_order, placeholder_spec, source_order);
                        source_order += 1;
                        if (w >= placeholder_color_weight) {
                            placeholder_color_weight = w;
                            placeholder_color_raw = decl.value;
                        }
                    }
                }
            }
            if (matched_backdrop_pseudo) {
                let bd_i: usize = 0;
                while (bd_i < rule.decl_count) : (bd_i += 1) {
                    const decl = &rule.declarations[bd_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                        const w = packWeightLayered(false, false, rule.layer_order, backdrop_spec, source_order);
                        source_order += 1;
                        if (w >= backdrop_bg_weight) {
                            backdrop_bg_weight = w;
                            backdrop_bg_raw = decl.value;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                        const w = packWeightLayered(false, false, rule.layer_order, backdrop_spec, source_order);
                        source_order += 1;
                        if (w >= backdrop_vis_weight) {
                            backdrop_vis_weight = w;
                            backdrop_vis_raw = decl.value;
                        }
                    }
                }
                let bi_i: usize = 0;
                while (bi_i < rule.important_count) : (bi_i += 1) {
                    const decl = &rule.important_declarations[bi_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                        const w = packWeightLayered(true, false, rule.layer_order, backdrop_spec, source_order);
                        source_order += 1;
                        if (w >= backdrop_bg_weight) {
                            backdrop_bg_weight = w;
                            backdrop_bg_raw = decl.value;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                        const w = packWeightLayered(true, false, rule.layer_order, backdrop_spec, source_order);
                        source_order += 1;
                        if (w >= backdrop_vis_weight) {
                            backdrop_vis_weight = w;
                            backdrop_vis_raw = decl.value;
                        }
                    }
                }
            }
            if (matched_before_pseudo || matched_after_pseudo) {
                let pd_i: usize = 0;
                while (pd_i < rule.decl_count) : (pd_i += 1) {
                    const decl = &rule.declarations[pd_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                        if (matched_before_pseudo) {
                            if (hasDynamicPseudoContent(decl.value)) {
                                const elen = @min(decl.value.len, 128);
                                std.mem.copyForwards(u8, style.before_content_expr_buf[0..elen], decl.value[0..elen]);
                                style.before_content_expr_len = elen;
                                style.has_before_content = true;
                            } else if (clen := parsePseudoContentValue(decl.value, style.before_content_buf[0..])) {
                                style.before_content_len = clen;
                                style.before_content_expr_len = 0;
                                style.has_before_content = true;
                            } else {
                                style.before_content_len = 0;
                                style.before_content_expr_len = 0;
                                style.has_before_content = false;
                            }
                        }
                        if (matched_after_pseudo) {
                            if (hasDynamicPseudoContent(decl.value)) {
                                const elen = @min(decl.value.len, 128);
                                std.mem.copyForwards(u8, style.after_content_expr_buf[0..elen], decl.value[0..elen]);
                                style.after_content_expr_len = elen;
                                style.has_after_content = true;
                            } else if (clen := parsePseudoContentValue(decl.value, style.after_content_buf[0..])) {
                                style.after_content_len = clen;
                                style.after_content_expr_len = 0;
                                style.has_after_content = true;
                            } else {
                                style.after_content_len = 0;
                                style.after_content_expr_len = 0;
                                style.has_after_content = false;
                            }
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                        if (v := Visibility.parse(decl.value)) {
                            if (matched_before_pseudo) style.before_visibility = v;
                            if (matched_after_pseudo) style.after_visibility = v;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                        if (d := Display.parse(decl.value)) {
                            if (matched_before_pseudo) style.before_display = d;
                            if (matched_after_pseudo) style.after_display = d;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_resets[ci] = tmp_ops[ci];
                            style.before_counter_reset_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_resets[ci] = tmp_ops[ci];
                            style.after_counter_reset_count = take;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_incs[ci] = tmp_ops[ci];
                            style.before_counter_inc_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_incs[ci] = tmp_ops[ci];
                            style.after_counter_inc_count = take;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_sets[ci] = tmp_ops[ci];
                            style.before_counter_set_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_sets[ci] = tmp_ops[ci];
                            style.after_counter_set_count = take;
                        }
                    } else {
                        style.applyPseudoStyleDecl(matched_before_pseudo, matched_after_pseudo, decl.name, decl.value, effective_root_font_px);
                    }
                }
                let pi_i: usize = 0;
                while (pi_i < rule.important_count) : (pi_i += 1) {
                    const decl = &rule.important_declarations[pi_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                        if (matched_before_pseudo) {
                            if (hasDynamicPseudoContent(decl.value)) {
                                const elen = @min(decl.value.len, 128);
                                std.mem.copyForwards(u8, style.before_content_expr_buf[0..elen], decl.value[0..elen]);
                                style.before_content_expr_len = elen;
                                style.has_before_content = true;
                            } else if (clen := parsePseudoContentValue(decl.value, style.before_content_buf[0..])) {
                                style.before_content_len = clen;
                                style.before_content_expr_len = 0;
                                style.has_before_content = true;
                            } else {
                                style.before_content_len = 0;
                                style.before_content_expr_len = 0;
                                style.has_before_content = false;
                            }
                        }
                        if (matched_after_pseudo) {
                            if (hasDynamicPseudoContent(decl.value)) {
                                const elen = @min(decl.value.len, 128);
                                std.mem.copyForwards(u8, style.after_content_expr_buf[0..elen], decl.value[0..elen]);
                                style.after_content_expr_len = elen;
                                style.has_after_content = true;
                            } else if (clen := parsePseudoContentValue(decl.value, style.after_content_buf[0..])) {
                                style.after_content_len = clen;
                                style.after_content_expr_len = 0;
                                style.has_after_content = true;
                            } else {
                                style.after_content_len = 0;
                                style.after_content_expr_len = 0;
                                style.has_after_content = false;
                            }
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                        if (v := Visibility.parse(decl.value)) {
                            if (matched_before_pseudo) style.before_visibility = v;
                            if (matched_after_pseudo) style.after_visibility = v;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                        if (d := Display.parse(decl.value)) {
                            if (matched_before_pseudo) style.before_display = d;
                            if (matched_after_pseudo) style.after_display = d;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_resets[ci] = tmp_ops[ci];
                            style.before_counter_reset_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_resets[ci] = tmp_ops[ci];
                            style.after_counter_reset_count = take;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_incs[ci] = tmp_ops[ci];
                            style.before_counter_inc_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_incs[ci] = tmp_ops[ci];
                            style.after_counter_inc_count = take;
                        }
                    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
                        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
                        const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
                        const take = @min(cnt, 2);
                        if (matched_before_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.before_counter_sets[ci] = tmp_ops[ci];
                            style.before_counter_set_count = take;
                        }
                        if (matched_after_pseudo) {
                            let ci: usize = 0;
                            while (ci < take) : (ci += 1) style.after_counter_sets[ci] = tmp_ops[ci];
                            style.after_counter_set_count = take;
                        }
                    } else {
                        style.applyPseudoStyleDecl(matched_before_pseudo, matched_after_pseudo, decl.name, decl.value, effective_root_font_px);
                    }
                }
            }
            if (matched_before_marker_pseudo || matched_after_marker_pseudo) {
                let bmd_i: usize = 0;
                while (bmd_i < rule.decl_count) : (bmd_i += 1) {
                    const decl = &rule.declarations[bmd_i];
                    if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                        if (matched_before_marker_pseudo) {
                            if (clen := parsePseudoContentValue(decl.value, style.before_marker_content_buf[0..])) {
                                style.before_marker_content_len = clen;
                                style.has_before_marker_content = true;
                            }
                        }
                        if (matched_after_marker_pseudo) {
                            if (clen := parsePseudoContentValue(decl.value, style.after_marker_content_buf[0..])) {
                                style.after_marker_content_len = clen;
                                style.has_after_marker_content = true;
                            }
                        }
                    }
                }
            }
            if (matched_marker_pseudo) {
                let md_i: usize = 0;
                while (md_i < rule.decl_count) : (md_i += 1) {
                    const decl = &rule.declarations[md_i];
                    applyMarkerDecl(*style, decl, effective_root_font_px);
                }
                let mi_i: usize = 0;
                while (mi_i < rule.important_count) : (mi_i += 1) {
                    const decl = &rule.important_declarations[mi_i];
                    applyMarkerDecl(*style, decl, effective_root_font_px);
                }
            }
            if (matched_first_letter_pseudo) {
                let fld_i: usize = 0;
                while (fld_i < rule.decl_count) : (fld_i += 1) {
                    applyFirstLetterDecl(*style, &rule.declarations[fld_i]);
                }
                let fli_i: usize = 0;
                while (fli_i < rule.important_count) : (fli_i += 1) {
                    applyFirstLetterDecl(*style, &rule.important_declarations[fli_i]);
                }
            }
            if (matched_first_line_pseudo) {
                let flnd_i: usize = 0;
                while (flnd_i < rule.decl_count) : (flnd_i += 1) {
                    applyFirstLineDecl(*style, &rule.declarations[flnd_i]);
                }
                let flni_i: usize = 0;
                while (flni_i < rule.important_count) : (flni_i += 1) {
                    applyFirstLineDecl(*style, &rule.important_declarations[flni_i]);
                }
            }
            if (is_shadow_scoped_rule) {
                continue;
            }
            if (has_range_thumb_pseudo && !has_non_pseudo_sel) {
                if (matched_range_thumb) {
                    let d_i: usize = 0;
                    while (d_i < rule.decl_count) : (d_i += 1) {
                        const decl = &rule.declarations[d_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                            if (c := parseColorTokenFromShorthand(decl.value)) {
                                const w = packWeight(false, false, 0, source_order);
                                source_order += 1;
                                if (style.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
                                    style.has_accent_color = true;
                                    style.accent_color = c;
                                }
                            }
                        }
                    }
                    let imp_i: usize = 0;
                    while (imp_i < rule.important_count) : (imp_i += 1) {
                        const decl = &rule.important_declarations[imp_i];
                        if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                            if (c := parseColorTokenFromShorthand(decl.value)) {
                                const w = packWeight(false, false, 0, source_order);
                                source_order += 1;
                                if (style.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
                                    style.has_accent_color = true;
                                    style.accent_color = c;
                                }
                            }
                        }
                    }
                }
                continue;
            }
            if (!has_non_pseudo_sel && rule.selectors.count > 0) {
                continue;
            }
            let vis_only = false;
            if (best_spec := Matcher.matchBestSpecificityWithVisited(doc, node_id_u32, &rule.selectors, &vis_only)) {
                if (matched_rule_cnt < 64) {
                    matched_rules[matched_rule_cnt] = r_i;
                    matched_specs[matched_rule_cnt] = best_spec;
                    matched_visited[matched_rule_cnt] = vis_only;
                    matched_rule_cnt += 1;
                }
                if (!has_revert_or_all) {
                    let cd_c: usize = 0;
                    while (cd_c < rule.decl_count) : (cd_c += 1) {
                        if (isRevertOrAllDecl(&rule.declarations[cd_c])) {
                            has_revert_or_all = true;
                            break;
                        }
                    }
                }
                if (!has_revert_or_all) {
                    let ci_c: usize = 0;
                    while (ci_c < rule.important_count) : (ci_c += 1) {
                        if (isRevertOrAllDecl(&rule.important_declarations[ci_c])) {
                            has_revert_or_all = true;
                            break;
                        }
                    }
                }
            }
        }

        const clean_inline_style = if (node.inline_style.len > 0) sanitizeInlineStyle(node.inline_style) else "";
        if (!has_revert_or_all && clean_inline_style.len > 0) {
            let it_chk = std.mem.splitScalar(u8, clean_inline_style, ';');
            while (raw_decl := it_chk.next()) {
                if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                    if (isRevertOrAllDecl(&prop)) {
                        has_revert_or_all = true;
                        break;
                    }
                }
            }
        }

        if (!has_revert_or_all) {
            // Pass 0: seed registered @property initial values
            if (sheet.property_rule_count > 0) {
                let pri: usize = 0;
                while (pri < sheet.property_rule_count) : (pri += 1) {
                    const pr = &sheet.property_rules[pri];
                    if (pr.has_initial) {
                        if (!pr.inherits || style.getCustomProp(pr.name) == null) {
                            style.setCustomProp(pr.name, pr.initial_value, 0);
                        }
                    }
                }
            }
            // Pass 1: custom properties (--*) across all matched rules and inline style before regular properties
            let cp_order: u32 = source_order;
            let cp_mr_i: usize = 0;
            while (cp_mr_i < matched_rule_cnt) : (cp_mr_i += 1) {
                const rules = sheet.rules_ptr ?? break;
                const rule = &rules[matched_rules[cp_mr_i]];
                const best_spec = matched_specs[cp_mr_i];
                let cd_i: usize = 0;
                while (cd_i < rule.decl_count) : (cd_i += 1) {
                    const dname = std.mem.trim(u8, rule.declarations[cd_i].name, " \t\r\n");
                    if (ComputedStyle.isCustomPropName(dname) && sheet.isCustomPropValueValid(dname, rule.declarations[cd_i].value)) {
                        const w = packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, cp_order + @as(u32, @intCast(cd_i)));
                        style.applyProperty(&rule.declarations[cd_i], w, effective_root_font_px);
                    }
                }
                let cimp_i: usize = 0;
                while (cimp_i < rule.important_count) : (cimp_i += 1) {
                    const iname = std.mem.trim(u8, rule.important_declarations[cimp_i].name, " \t\r\n");
                    if (ComputedStyle.isCustomPropName(iname) && sheet.isCustomPropValueValid(iname, rule.important_declarations[cimp_i].value)) {
                        const w = packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, cp_order + @as(u32, @intCast(rule.decl_count + cimp_i)));
                        style.applyProperty(&rule.important_declarations[cimp_i], w, effective_root_font_px);
                    }
                }
                cp_order += @as(u32, @intCast(rule.decl_count + rule.important_count));
            }
            if (clean_inline_style.len > 0) {
                let it_cp = std.mem.splitScalar(u8, clean_inline_style, ';');
                while (raw_decl := it_cp.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                        if (ComputedStyle.isCustomPropName(pname) && sheet.isCustomPropValueValid(pname, prop.value)) {
                            const w = packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, cp_order);
                            style.applyProperty(&prop, w, effective_root_font_px);
                        }
                        cp_order += 1;
                    }
                }
            }
            style.resolveAllCustomProps();

            // SVG presentation attributes with var() support (weight 0 so author CSS overrides)
            if (node.node_type == NodeType.Element) {
                if (sw_attr := node.getAttribute("stroke-width")) {
                    const sw_prop = CssProperty{ name: "stroke-width", value: sw_attr, important: false };
                    const sw_w: u64 = 0;
                    style.applyProperty(&sw_prop, sw_w, effective_root_font_px);
                }
                if (clip_attr := node.getAttribute("clip")) {
                    const cl_prop = CssProperty{ name: "clip", value: clip_attr, important: false };
                    const cl_w: u64 = 0;
                    style.applyProperty(&cl_prop, cl_w, effective_root_font_px);
                }
            }

            // Pass 2a: resolve font-size, font shorthand, and line-height before other properties
            // so same-element em/lh/ic dependencies resolve against the element's own font-size & line-height.
            setCascadeCurrentLhPx(style.parent_line_height_px);
            let fs_pass: u8 = 0;
            while (fs_pass < 5) : (fs_pass += 1) {
                const target_prop = if (fs_pass == 0) "font-size" else if (fs_pass == 1) "font" else if (fs_pass == 2) "line-height" else if (fs_pass == 3) "direction" else "writing-mode";
                let fs_order: u32 = source_order;
                let fs_mr_i: usize = 0;
                while (fs_mr_i < matched_rule_cnt) : (fs_mr_i += 1) {
                    const rules = sheet.rules_ptr ?? break;
                    const rule = &rules[matched_rules[fs_mr_i]];
                    const best_spec = matched_specs[fs_mr_i];
                    const rule_vis_only = matched_visited[fs_mr_i];
                    let d_i: usize = 0;
                    while (d_i < rule.decl_count) : (d_i += 1) {
                        const w = packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, fs_order);
                        fs_order += 1;
                        const dname = std.mem.trim(u8, rule.declarations[d_i].name, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(dname, target_prop) && (!rule_vis_only || isVisitedAllowedProp(dname))) {
                            applyPropertyWithCq(&style, &rule.declarations[d_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                        }
                    }
                    let imp_i: usize = 0;
                    while (imp_i < rule.important_count) : (imp_i += 1) {
                        const w = packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, fs_order);
                        fs_order += 1;
                        const iname = std.mem.trim(u8, rule.important_declarations[imp_i].name, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(iname, target_prop) && (!rule_vis_only || isVisitedAllowedProp(iname))) {
                            applyPropertyWithCq(&style, &rule.important_declarations[imp_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                        }
                    }
                }
                if (clean_inline_style.len > 0) {
                    let it_fs = std.mem.splitScalar(u8, clean_inline_style, ';');
                    while (raw_decl := it_fs.next()) {
                        if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                            const w = packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, fs_order);
                            fs_order += 1;
                            const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                            if (std.ascii.eqlIgnoreCase(pname, target_prop)) {
                                applyPropertyWithCq(&style, &prop, w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                            }
                        }
                    }
                }
            }
            setCascadeCurrentLhPx(style.resolvedLineHeight());

            // Pass 2b: regular declarations across all matched rules
            let mr_i: usize = 0;
            while (mr_i < matched_rule_cnt) : (mr_i += 1) {
                const rules = sheet.rules_ptr ?? break;
                const rule = &rules[matched_rules[mr_i]];
                const best_spec = matched_specs[mr_i];
                const rule_vis_only = matched_visited[mr_i];
                // Normal declarations
                let d_i: usize = 0;
                while (d_i < rule.decl_count) : (d_i += 1) {
                    const w = packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                    source_order += 1;
                    const dname = std.mem.trim(u8, rule.declarations[d_i].name, " \t\r\n");
                    if (!ComputedStyle.isCustomPropName(dname) &&
                        !std.ascii.eqlIgnoreCase(dname, "font-size") &&
                        !std.ascii.eqlIgnoreCase(dname, "font") &&
                        !std.ascii.eqlIgnoreCase(dname, "line-height") &&
                        (!rule_vis_only || isVisitedAllowedProp(dname)))
                    {
                        applyPropertyWithCq(&style, &rule.declarations[d_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                    }
                }
                // !important declarations
                let imp_i: usize = 0;
                while (imp_i < rule.important_count) : (imp_i += 1) {
                    const w = packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                    source_order += 1;
                    const iname = std.mem.trim(u8, rule.important_declarations[imp_i].name, " \t\r\n");
                    if (!ComputedStyle.isCustomPropName(iname) &&
                        !std.ascii.eqlIgnoreCase(iname, "font-size") &&
                        !std.ascii.eqlIgnoreCase(iname, "font") &&
                        !std.ascii.eqlIgnoreCase(iname, "line-height") &&
                        (!rule_vis_only || isVisitedAllowedProp(iname)))
                    {
                        applyPropertyWithCq(&style, &rule.important_declarations[imp_i], w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                    }
                }
            }

            // 2. Apply inline `style="..."` regular declarations (`is_inline = true`, bit 62 set)
            if (clean_inline_style.len > 0) {
                let it = std.mem.splitScalar(u8, clean_inline_style, ';');
                while (raw_decl := it.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const w = packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, source_order);
                        source_order += 1;
                        const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                        if (!ComputedStyle.isCustomPropName(pname) &&
                            !std.ascii.eqlIgnoreCase(pname, "font-size") &&
                            !std.ascii.eqlIgnoreCase(pname, "font") &&
                            !std.ascii.eqlIgnoreCase(pname, "line-height"))
                        {
                            applyPropertyWithCq(&style, &prop, w, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                        }
                    }
                }
            }
            setCascadeCurrentLhPx(0.0);
        } else {
            // Revert / All path: collect, sort by weight ascending, resolve revert/revert-layer/revert-rule/all, and replay
            let decls: [256]MatchedDeclEntry = [MatchedDeclEntry{}; 256];
            let decl_count: usize = 0;
            let mr_i: usize = 0;
            while (mr_i < matched_rule_cnt) : (mr_i += 1) {
                const rules = sheet.rules_ptr ?? break;
                const rule = &rules[matched_rules[mr_i]];
                const best_spec = matched_specs[mr_i];
                const rule_vis_only = matched_visited[mr_i];
                const rid: u32 = @intCast(matched_rules[mr_i] + 1);
                let d_i: usize = 0;
                while (d_i < rule.decl_count) : (d_i += 1) {
                    const w = packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                    source_order += 1;
                    appendDeclForRevert(decls[0..], &decl_count, &rule.declarations[d_i], w, rule.layer_order, rid, rule.scope_shadow_root, false, false, rule_vis_only);
                }
                let imp_i: usize = 0;
                while (imp_i < rule.important_count) : (imp_i += 1) {
                    const w = packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, source_order);
                    source_order += 1;
                    appendDeclForRevert(decls[0..], &decl_count, &rule.important_declarations[imp_i], w, rule.layer_order, rid, rule.scope_shadow_root, false, true, rule_vis_only);
                }
            }
            if (clean_inline_style.len > 0) {
                let it = std.mem.splitScalar(u8, clean_inline_style, ';');
                while (raw_decl := it.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const w = packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, source_order);
                        source_order += 1;
                        appendDeclForRevert(decls[0..], &decl_count, &prop, w, UNLAYERED_ORDER, 0x7FFFFFFF, NULL_NODE, true, prop.important, false);
                    }
                }
            }

            // Insertion sort ascending by weight
            let si_s: usize = 1;
            while (si_s < decl_count) : (si_s += 1) {
                const key = decls[si_s];
                let sj: usize = si_s;
                while (sj > 0 && decls[sj - 1].weight > key.weight) : (sj -= 1) {
                    decls[sj] = decls[sj - 1];
                }
                decls[sj] = key;
            }

            // Pre-resolve non-revert custom properties into a probe style so var() in `--*`
            // can be expanded before checking revert / revert-layer / revert-rule.
            let probe_style = style;
            let cp_p1: usize = 0;
            while (cp_p1 < decl_count) : (cp_p1 += 1) {
                const p_name = std.mem.trim(u8, decls[cp_p1].prop.name, " \t\r\n");
                if (!std.mem.startsWith(u8, p_name, "--")) continue;
                const p_val = std.mem.trim(u8, decls[cp_p1].prop.value, " \t\r\n");
                if (!isCssRevertKeyword(p_val) && !ComputedStyle.hasVarCallIgnoreCase(p_val)) {
                    probe_style.applyProperty(&decls[cp_p1].prop, decls[cp_p1].weight, effective_root_font_px);
                }
            }
            let cp_p2: usize = 0;
            while (cp_p2 < decl_count) : (cp_p2 += 1) {
                const p_name = std.mem.trim(u8, decls[cp_p2].prop.name, " \t\r\n");
                if (!std.mem.startsWith(u8, p_name, "--")) continue;
                const p_val = std.mem.trim(u8, decls[cp_p2].prop.value, " \t\r\n");
                if (ComputedStyle.hasVarCallIgnoreCase(p_val)) {
                    let cp_buf: [1024]u8 = undefined;
                    let cp_syn_inv = false;
                    let cp_cmp_inv = false;
                    const resolved_cp = probe_style.resolveVarExprBuf(p_val, &cp_buf, &cp_syn_inv, &cp_cmp_inv);
                    if (!cp_syn_inv && !cp_cmp_inv && !isCssRevertKeyword(std.mem.trim(u8, resolved_cp, " \t\r\n"))) {
                        probe_style.applyProperty(&decls[cp_p2].prop, decls[cp_p2].weight, effective_root_font_px);
                    }
                }
            }

            // Resolve revert / revert-layer / revert-rule / all
            let has_rev_w = false;
            let rev_w_inline = false;
            let rev_w_layer: u16 = 0;
            let has_rev_h = false;
            let rev_h_inline = false;
            let rev_h_layer: u16 = 0;
            let di: usize = 0;
            while (di < decl_count) : (di += 1) {
                const cur = &decls[di];
                const dname = std.mem.trim(u8, cur.prop.name, " \t\r\n");
                let dval = std.mem.trim(u8, cur.prop.value, " \t\r\n");
                let var_buf: [1024]u8 = undefined;
                if (ComputedStyle.hasVarCallIgnoreCase(dval)) {
                    let syn_inv = false;
                    let cmp_inv = false;
                    const resolved = probe_style.resolveVarExprBuf(dval, &var_buf, &syn_inv, &cmp_inv);
                    if (!syn_inv && !cmp_inv) {
                        dval = std.mem.trim(u8, resolved, " \t\r\n");
                    }
                }
                const is_all = std.ascii.eqlIgnoreCase(dname, "all");
                const is_rev = std.ascii.eqlIgnoreCase(dval, "revert");
                const is_rev_layer = std.ascii.eqlIgnoreCase(dval, "revert-layer");
                const is_rev_rule = std.ascii.eqlIgnoreCase(dval, "revert-rule");
                if (is_all || is_rev || is_rev_layer || is_rev_rule) {
                    const keep_all_for_replay = is_all && (std.ascii.eqlIgnoreCase(dval, "initial") || std.ascii.eqlIgnoreCase(dval, "unset"));
                    if (!keep_all_for_replay) {
                        decls[di].cancelled = true;
                    }
                    if (is_rev) {
                        if (is_all || propsOverlapForRevert(dname, "width")) {
                            style.width = LengthPercentageOrAuto.autoVal();
                            style.width_reverted_to_ua = true;
                            has_rev_w = true;
                            rev_w_inline = cur.is_inline;
                            rev_w_layer = cur.layer_order;
                        }
                        if (is_all || propsOverlapForRevert(dname, "height")) {
                            style.height = LengthPercentageOrAuto.autoVal();
                            style.height_reverted_to_ua = true;
                            has_rev_h = true;
                            rev_h_inline = cur.is_inline;
                            rev_h_layer = cur.layer_order;
                        }
                    } else if (is_rev_layer) {
                        if (has_rev_w && (is_all || propsOverlapForRevert(dname, "width"))) {
                            if ((cur.is_inline && rev_w_inline) || (!cur.is_inline && !rev_w_inline && rev_w_layer >= cur.layer_order)) {
                                style.width_reverted_to_ua = false;
                                has_rev_w = false;
                            }
                        }
                        if (has_rev_h && (is_all || propsOverlapForRevert(dname, "height"))) {
                            if ((cur.is_inline && rev_h_inline) || (!cur.is_inline && !rev_h_inline && rev_h_layer >= cur.layer_order)) {
                                style.height_reverted_to_ua = false;
                                has_rev_h = false;
                            }
                        }
                    }
                    let pj: usize = 0;
                    while (pj < di) : (pj += 1) {
                        if (decls[pj].cancelled) continue;
                        const pname = std.mem.trim(u8, decls[pj].prop.name, " \t\r\n");
                        if (cur.is_visited_only) {
                            if (is_all) {
                                if (!isVisitedAllowedProp(pname)) continue;
                            } else if (!isVisitedAllowedProp(dname)) {
                                continue;
                            }
                        }
                        if (is_all && (std.mem.startsWith(u8, pname, "--") || std.ascii.eqlIgnoreCase(pname, "direction") || std.ascii.eqlIgnoreCase(pname, "unicode-bidi"))) {
                            continue;
                        }
                        if (!is_all && !propsOverlapForRevertDir(dname, pname, style.direction == Direction.Rtl)) {
                            continue;
                        }
                        if (is_rev_rule) {
                            if (decls[pj].rule_id == cur.rule_id) {
                                decls[pj].cancelled = true;
                            }
                        } else if (is_rev_layer) {
                            if (cur.is_inline) {
                                if (decls[pj].is_inline) {
                                    decls[pj].cancelled = true;
                                }
                            } else if (!decls[pj].is_inline && decls[pj].scope_shadow_root == cur.scope_shadow_root && decls[pj].layer_order >= cur.layer_order) {
                                decls[pj].cancelled = true;
                            }
                        } else {
                            // `revert` or `all: initial/unset/inherit/revert`
                            decls[pj].cancelled = true;
                        }
                    }
                }
            }

            // Seed registered @property initial values before replay
            if (sheet.property_rule_count > 0) {
                let pri: usize = 0;
                while (pri < sheet.property_rule_count) : (pri += 1) {
                    const pr = &sheet.property_rules[pri];
                    if (pr.has_initial) {
                        if (!pr.inherits || style.getCustomProp(pr.name) == null) {
                            style.setCustomProp(pr.name, pr.initial_value, 0);
                        }
                    }
                }
            }
            // Replay custom properties first, then direction/writing-mode so logical properties resolve accurately, then regular properties
            let r_c: usize = 0;
            while (r_c < decl_count) : (r_c += 1) {
                if (decls[r_c].cancelled) continue;
                const dname = std.mem.trim(u8, decls[r_c].prop.name, " \t\r\n");
                if (ComputedStyle.isCustomPropName(dname) && sheet.isCustomPropValueValid(dname, decls[r_c].prop.value)) {
                    style.applyProperty(&decls[r_c].prop, decls[r_c].weight, effective_root_font_px);
                }
            }
            style.resolveAllCustomProps();
            let r_dw: usize = 0;
            while (r_dw < decl_count) : (r_dw += 1) {
                if (decls[r_dw].cancelled) continue;
                const dname = std.mem.trim(u8, decls[r_dw].prop.name, " \t\r\n");
                if (std.ascii.eqlIgnoreCase(dname, "direction") || std.ascii.eqlIgnoreCase(dname, "writing-mode")) {
                    applyPropertyWithCq(&style, &decls[r_dw].prop, decls[r_dw].weight, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                }
            }
            let r_p: usize = 0;
            while (r_p < decl_count) : (r_p += 1) {
                if (decls[r_p].cancelled) continue;
                const dname = std.mem.trim(u8, decls[r_p].prop.name, " \t\r\n");
                if (!ComputedStyle.isCustomPropName(dname)) {
                    if (std.ascii.eqlIgnoreCase(dname, "all")) {
                        const aval = std.mem.trim(u8, decls[r_p].prop.value, " \t\r\n");
                        if (decls[r_p].is_visited_only) {
                            if (std.ascii.eqlIgnoreCase(aval, "initial") || std.ascii.eqlIgnoreCase(aval, "unset")) {
                                if (std.ascii.eqlIgnoreCase(aval, "unset")) {
                                    if (ps := parent_style_ptr) {
                                        style.color = ps.color;
                                        style.inherited_color = ps.color;
                                    } else {
                                        style.color = CssColor.rgb(0, 0, 0);
                                    }
                                } else {
                                    style.color = CssColor.rgb(0, 0, 0);
                                }
                                style.background_color = CssColor.rgba(0, 0, 0, 0);
                                style.border_top_color = CssColor.rgba(0, 0, 0, 0);
                                style.border_right_color = CssColor.rgba(0, 0, 0, 0);
                                style.border_bottom_color = CssColor.rgba(0, 0, 0, 0);
                                style.border_left_color = CssColor.rgba(0, 0, 0, 0);
                                style.has_border_top_color = false;
                                style.has_border_right_color = false;
                                style.has_border_bottom_color = false;
                                style.has_border_left_color = false;
                                style.text_decoration_color = CssColor.rgba(0, 0, 0, 0);
                                style.has_text_decoration_color = false;
                                style.caret_color = CssColor.rgba(0, 0, 0, 0);
                                style.has_caret_color = false;
                            }
                            continue;
                        }
                        if (std.ascii.eqlIgnoreCase(aval, "initial") || std.ascii.eqlIgnoreCase(aval, "unset")) {
                            const saved_dir = style.direction;
                            const saved_exp_dir = style.has_explicit_direction;
                            const saved_dir_auto = style.is_dir_auto;
                            const saved_p_dir = style.parent_direction;
                            const saved_p_wm = style.parent_writing_mode;
                            const saved_bidi = style.unicode_bidi;
                            const saved_dir_w = style.weights[PROP_DIRECTION];
                            const saved_bidi_w = style.weights[PROP_UNICODE_BIDI];
                            const saved_cp = style.custom_props;
                            const saved_cp_cnt = style.custom_prop_count;
                            const saved_p_fvc = style.parent_font_variant_caps;
                            const saved_p_ffs = style.parent_font_feature_settings;
                            const saved_p_ffc = style.parent_font_feature_count;
                            style = ComputedStyle{};
                            style.display = Display.inlineFlow();
                            if (std.ascii.eqlIgnoreCase(aval, "unset")) {
                                if (ps := parent_style_ptr) {
                                    style.visibility = ps.visibility;
                                    style.color = ps.color;
                                    style.inherited_color = ps.color;
                                    style.font_size_px = ps.font_size_px;
                                    style.font_weight = ps.font_weight;
                                    style.font_variant_caps = ps.font_variant_caps;
                                    style.font_feature_settings = ps.font_feature_settings;
                                    style.font_feature_count = ps.font_feature_count;
                                    style.has_line_height = ps.has_line_height;
                                    style.line_height_is_number = ps.line_height_is_number;
                                    style.line_height_number = ps.line_height_number;
                                    style.line_height_px = if (ps.line_height_is_number) (style.font_size_px * ps.line_height_number) else ps.line_height_px;
                                    style.white_space = ps.white_space;
                                    style.tab_size = ps.tab_size;
                                    style.tab_size_is_length = ps.tab_size_is_length;
                                    style.has_own_tab_size_lpa = false;
                                    style.writing_mode = ps.writing_mode;
                                    style.overflow_wrap = ps.overflow_wrap;
                                    style.word_break = ps.word_break;
                                    style.line_break = ps.line_break;
                                    style.list_style_type = ps.list_style_type;
                                    style.list_style_position = ps.list_style_position;
                                    if (ps.font_family_len > 0) {
                                        const copy_len = @min(ps.font_family_len, style.font_family_buf.len);
                                        @memcpy(style.font_family_buf[0..copy_len], ps.font_family_buf[0..copy_len]);
                                        style.font_family_len = copy_len;
                                    }
                                }
                            }
                            style.direction = saved_dir;
                            style.has_explicit_direction = saved_exp_dir;
                            style.is_dir_auto = saved_dir_auto;
                            style.parent_direction = saved_p_dir;
                            style.parent_writing_mode = saved_p_wm;
                            style.unicode_bidi = saved_bidi;
                            style.weights[PROP_DIRECTION] = saved_dir_w;
                            style.weights[PROP_UNICODE_BIDI] = saved_bidi_w;
                            style.custom_props = saved_cp;
                            style.custom_prop_count = saved_cp_cnt;
                            style.parent_font_variant_caps = saved_p_fvc;
                            style.parent_font_feature_settings = saved_p_ffs;
                            style.parent_font_feature_count = saved_p_ffc;
                            style.has_all_shorthand = true;
                        }
                        continue;
                    }
                    if (decls[r_p].is_visited_only && !isVisitedAllowedProp(dname)) {
                        continue;
                    }
                    applyPropertyWithCq(&style, &decls[r_p].prop, decls[r_p].weight, doc, node_id_u32, out_styles, box_widths, box_heights, effective_root_font_px);
                }
            }
        }

        if (placeholder_color_raw.len > 0) {
            const ph_v1 = style.resolveVarValue(placeholder_color_raw);
            let attr_buf: [256]u8 = [0; 256];
            const ph_v2 = expandCssAttrInValue(ph_v1, node, attr_buf[0..]);
            const ph_v3 = style.resolveVarValue(ph_v2);
            const ph_trimmed = std.mem.trim(u8, ph_v3, " \t\r\n");
            if (ph_trimmed.len > 0) {
                if (ph_col := CssColor.parse(ph_trimmed)) {
                    style.placeholder_color = ph_col;
                    style.has_placeholder_color = true;
                }
            }
        }
        if (backdrop_bg_raw.len > 0) {
            const bd_v1 = style.resolveVarValue(backdrop_bg_raw);
            const bd_trimmed = std.mem.trim(u8, bd_v1, " \t\r\n");
            if (bd_trimmed.len > 0) {
                if (bd_col := CssColor.parse(bd_trimmed)) {
                    setBackdropBackgroundColor(&style, bd_col);
                }
            }
        }
        if (backdrop_vis_raw.len > 0) {
            const bv_v1 = style.resolveVarValue(backdrop_vis_raw);
            const bv_trimmed = std.mem.trim(u8, bv_v1, " \t\r\n");
            if (bv_trimmed.len > 0) {
                if (bv := Visibility.parse(bv_trimmed)) {
                    setBackdropVisibility(&style, bv);
                }
            }
        }

        // Blink/Gecko/WebKit UA default: generic monospace defaults to 13px when
        // switching from non-monospace with no explicit author font-size.
        if (style.weights[PROP_FONT_SIZE] == 0 && style.weights[PROP_FONT_FAMILY] > 0 && style.font_size_px == 16.0 && style.isPrimaryGenericMonospace()) {
            let p_allows_mono13 = true;
            if (ps := parent_style_ptr) {
                if (ps.weights[PROP_FONT_SIZE] != 0 || ps.hasFontFamily("monospace")) {
                    p_allows_mono13 = false;
                }
            }
            const mono_tag = HtmlTag.fromName(node.tag_name);
            if (p_allows_mono13 && mono_tag != .H1 && mono_tag != .H2 && mono_tag != .H3 && mono_tag != .H4 && mono_tag != .H5 && mono_tag != .H6) {
                style.font_size_px = 13.0;
                if (style.line_height_is_number) {
                    style.line_height_px = style.font_size_px * style.line_height_number;
                }
            }
        }

        if (style.has_own_tab_size_lpa) {
            const ts_px = style.own_tab_size_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, 0.0, 0.0);
            if (std.math.isFinite(ts_px) && ts_px >= 0.0) {
                style.tab_size = ts_px;
                style.tab_size_is_length = true;
            }
        }

        if (style.has_own_border_spacing_lpa) {
            const bs_h = style.own_border_spacing_h_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, cascadeViewportW(), cascadeViewportH());
            const bs_v = style.own_border_spacing_v_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, cascadeViewportW(), cascadeViewportH());
            if (std.math.isFinite(bs_h) && bs_h >= 0.0 && std.math.isFinite(bs_v) && bs_v >= 0.0) {
                style.border_spacing_h = bs_h;
                style.border_spacing_v = bs_v;
            }
        }

        if (style.has_own_word_spacing_lpa) {
            const ws_px = style.own_word_spacing_lpa.resolvePx(0.0, style.font_size_px, effective_root_font_px, cascadeViewportW(), cascadeViewportH());
            if (std.math.isFinite(ws_px)) {
                style.word_spacing_px = ws_px;
            }
        }

        if (sheet.font_face_count > 0 && style.font_family_len > 0) {
            style.webfont = WebfontStyleMetrics.resolveForFamily(
                style.font_family_buf[0..style.font_family_len],
                sheet.font_faces[0..sheet.font_face_count],
            );
        }

        if (sheet.counter_style_count > 0 && style.custom_list_style_len > 0) {
            const cs_name = style.custom_list_style_buf[0..style.custom_list_style_len];
            if (resolved_lt := sheet.resolveCounterStyleExtends(cs_name)) {
                style.list_style_type = resolved_lt;
            }
            if (cs_entry := sheet.findCounterStyle(cs_name)) {
                if (cs_entry.has_prefix) {
                    const ptake = @min(cs_entry.prefix.len, 16);
                    if (ptake > 0) {
                        std.mem.copyForwards(u8, style.counter_prefix_buf[0..ptake], cs_entry.prefix[0..ptake]);
                    }
                    style.counter_prefix_len = ptake;
                    style.has_custom_counter_prefix = true;
                }
                if (cs_entry.has_suffix) {
                    const stake = @min(cs_entry.suffix.len, 16);
                    if (stake > 0) {
                        std.mem.copyForwards(u8, style.counter_suffix_buf[0..stake], cs_entry.suffix[0..stake]);
                    }
                    style.counter_suffix_len = stake;
                    style.has_custom_counter_suffix = true;
                }
            }
        }

        if (node_id_u32 == doc.root_element && style.display.isContents()) {
            style.display = Display.block();
        }

        if (style.display.isWebkitBox()) {
            if (style.box_orient == BoxOrient.Vertical && style.webkit_line_clamp > 0) {
                style.display = Display.flowRoot();
                style.is_line_clamped = true;
            } else {
                style.flex_direction = if (style.box_orient == BoxOrient.Vertical) FlexDirection.Column else FlexDirection.Row;
            }
        }

        if (style.has_bg_light_dark) {
            style.background_color = if (style.color_scheme.isDarkUsed()) style.bg_dark_color else style.bg_light_color;
        }
        if (style.has_color_light_dark) {
            style.color = if (style.color_scheme.isDarkUsed()) style.color_dark else style.color_light;
        } else if (node_id_u32 == doc.root_element && style.weights[PROP_COLOR] == 0 && style.color_scheme.isDarkUsed()) {
            style.color = CssColor.rgb(255, 255, 255);
        }
        if (doc.in_quirks_mode && node.hasTag("table") && style.weights[PROP_COLOR] == 0) {
            if (quirks_body_id != NULL_NODE && @as(usize, quirks_body_id) < nid && @as(usize, quirks_body_id) < out_styles.len) {
                style.color = out_styles[@as(usize, quirks_body_id)].color;
            } else {
                style.color = if (style.color_scheme.isDarkUsed()) CssColor.rgb(255, 255, 255) else CssColor.rgb(0, 0, 0);
            }
        }
        if (style.has_border_top_light_dark) {
            style.border_top_color = if (style.color_scheme.isDarkUsed()) style.border_top_dark_color else style.border_top_light_color;
        }
        if (style.has_border_right_light_dark) {
            style.border_right_color = if (style.color_scheme.isDarkUsed()) style.border_right_dark_color else style.border_right_light_color;
        }
        if (style.has_border_bottom_light_dark) {
            style.border_bottom_color = if (style.color_scheme.isDarkUsed()) style.border_bottom_dark_color else style.border_bottom_light_color;
        }
        if (style.has_border_left_light_dark) {
            style.border_left_color = if (style.color_scheme.isDarkUsed()) style.border_left_dark_color else style.border_left_light_color;
        }

        if (node.parent != NULL_NODE && @as(usize, node.parent) < doc.nodes.items.len) {
            const p_node = &doc.nodes.items[@as(usize, node.parent)];
            if (p_node.hasTag("details") && !p_node.hasAttribute("open")) {
                let first_sum: NodeId = NULL_NODE;
                let ch = p_node.first_child;
                while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                    const ch_node = &doc.nodes.items[@as(usize, ch)];
                    if (ch_node.node_type == .Element && ch_node.hasTag("summary")) {
                        first_sum = ch;
                        break;
                    }
                    ch = ch_node.next_sibling;
                }
                if (nid != @as(usize, first_sum)) {
                    style.display = Display.none();
                }
            }
        }

        applyAnimationKeyframes(&style, sheet, effective_root_font_px, matched_rules[0..matched_rule_cnt], matched_specs[0..matched_rule_cnt], doc, node_id_u32, out_styles);
        style.finalizeBorders();
        style.clampPermissionElementBounds(node);

        const eff_zoom = style.parent_zoom * style.zoom;
        if (eff_zoom != 1.0 && std.math.isFinite(eff_zoom) && eff_zoom > 0.0) {
            if (!style.width.is_auto && !style.width.is_none && !style.width.is_calc && style.width.length.unit == CssUnit.Px) {
                style.width.length.value *= eff_zoom;
            }
            if (!style.height.is_auto && !style.height.is_none && !style.height.is_calc && style.height.length.unit == CssUnit.Px) {
                style.height.length.value *= eff_zoom;
            }
            if (!style.margin_top.is_auto && !style.margin_top.is_none && !style.margin_top.is_calc && style.margin_top.length.unit == CssUnit.Px) {
                style.margin_top.length.value *= eff_zoom;
            }
            if (!style.margin_right.is_auto && !style.margin_right.is_none && !style.margin_right.is_calc && style.margin_right.length.unit == CssUnit.Px) {
                style.margin_right.length.value *= eff_zoom;
            }
            if (!style.margin_bottom.is_auto && !style.margin_bottom.is_none && !style.margin_bottom.is_calc && style.margin_bottom.length.unit == CssUnit.Px) {
                style.margin_bottom.length.value *= eff_zoom;
            }
            if (!style.margin_left.is_auto && !style.margin_left.is_none && !style.margin_left.is_calc && style.margin_left.length.unit == CssUnit.Px) {
                style.margin_left.length.value *= eff_zoom;
            }
            if (style.clip_path.kind == ClipPathKind.Polygon) {
                let zpi: usize = 0;
                const zpcnt = @min(@as(usize, style.clip_path.point_count), 32);
                while (zpi < zpcnt) : (zpi += 1) {
                    if (!style.clip_path.points[zpi].x.is_auto && !style.clip_path.points[zpi].x.is_none && !style.clip_path.points[zpi].x.is_calc && style.clip_path.points[zpi].x.length.unit == CssUnit.Px) {
                        style.clip_path.points[zpi].x.length.value *= eff_zoom;
                    }
                    if (!style.clip_path.points[zpi].y.is_auto && !style.clip_path.points[zpi].y.is_none && !style.clip_path.points[zpi].y.is_calc && style.clip_path.points[zpi].y.length.unit == CssUnit.Px) {
                        style.clip_path.points[zpi].y.length.value *= eff_zoom;
                    }
                }
            } else if (style.clip_path.kind == ClipPathKind.Circle || style.clip_path.kind == ClipPathKind.Ellipse) {
                if (!style.clip_path.cx.is_auto && !style.clip_path.cx.is_none && !style.clip_path.cx.is_calc && style.clip_path.cx.length.unit == CssUnit.Px) {
                    style.clip_path.cx.length.value *= eff_zoom;
                }
                if (!style.clip_path.cy.is_auto && !style.clip_path.cy.is_none && !style.clip_path.cy.is_calc && style.clip_path.cy.length.unit == CssUnit.Px) {
                    style.clip_path.cy.length.value *= eff_zoom;
                }
                if (style.clip_path.rx.kind == ClipRadiusKind.Length && !style.clip_path.rx.value.is_auto && !style.clip_path.rx.value.is_none && !style.clip_path.rx.value.is_calc && style.clip_path.rx.value.length.unit == CssUnit.Px) {
                    style.clip_path.rx.value.length.value *= eff_zoom;
                }
                if (style.clip_path.ry.kind == ClipRadiusKind.Length && !style.clip_path.ry.value.is_auto && !style.clip_path.ry.value.is_none && !style.clip_path.ry.value.is_calc && style.clip_path.ry.value.length.unit == CssUnit.Px) {
                    style.clip_path.ry.value.length.value *= eff_zoom;
                }
            }
        }

        out_styles[nid] = style;
        if (node_id_u32 == doc.root_element) {
            const eff_sb_w: u8 = if (style.scrollbar_width == 0 && style.webkit_scrollbar_hidden && !style.scrollbar_color_non_auto) 2 else style.scrollbar_width;
            const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
            if (sb_thickness > 0.0) {
                const gutter_mult: f32 = if (style.scrollbar_gutter_stable && style.scrollbar_gutter_both_edges) 2.0 else 1.0;
                const has_root_y_sb = (style.overflow_y == OverflowMode.Scroll) || (style.overflow_y == OverflowMode.Auto && style.scrollbar_gutter_stable);
                const has_root_x_sb = (style.overflow_x == OverflowMode.Scroll) || (style.overflow_x == OverflowMode.Auto && style.scrollbar_gutter_stable);
                if (style.writing_mode.isVertical()) {
                    if (has_root_x_sb) setCascadeViewportH(@max(0.0, cascadeViewportH() - sb_thickness * gutter_mult));
                    if (style.overflow_y == OverflowMode.Scroll) setCascadeViewportW(@max(0.0, cascadeViewportW() - sb_thickness));
                } else {
                    if (has_root_y_sb) setCascadeViewportW(@max(0.0, cascadeViewportW() - sb_thickness * gutter_mult));
                    if (style.overflow_x == OverflowMode.Scroll) setCascadeViewportH(@max(0.0, cascadeViewportH() - sb_thickness));
                }
            }
            if (std.math.isFinite(style.font_size_px) && style.font_size_px > 0.0) {
                effective_root_font_px = style.font_size_px;
                const rlh = style.resolvedLineHeight();
                if (std.math.isFinite(rlh) && rlh > 0.0) {
                    setCascadeRootLhPx(rlh);
                }
            }
        }
    }
    let dir_nid: usize = 1;
    while (dir_nid < total && dir_nid < out_styles.len) : (dir_nid += 1) {
        const dir_node = &doc.nodes.items[dir_nid];
        if (dir_node.node_type == NodeType.Text && !out_styles[dir_nid].webfont.loaded && dir_node.parent != NULL_NODE && @as(usize, dir_node.parent) < out_styles.len) {
            let wf_st = out_styles[dir_nid];
            wf_st.webfont = out_styles[@as(usize, dir_node.parent)].webfont;
            out_styles[dir_nid] = wf_st;
        }
        if (!out_styles[dir_nid].has_explicit_direction) {
            let cur = doc.resolveFlatTreeParent(@intCast(dir_nid));
            let hops: usize = 0;
            while (cur != NULL_NODE && @as(usize, cur) < out_styles.len && hops < 64) : (hops += 1) {
                if (out_styles[@as(usize, cur)].has_explicit_direction) {
                    let dir_st = out_styles[dir_nid];
                    dir_st.direction = out_styles[@as(usize, cur)].direction;
                    out_styles[dir_nid] = dir_st;
                    break;
                }
                cur = doc.resolveFlatTreeParent(cur);
            }
        }
    }
    resolveCountersAndPseudo(doc, out_styles);
}


