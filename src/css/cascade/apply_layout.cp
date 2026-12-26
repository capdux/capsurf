// src/css/cascade/apply_layout.cp
// Flexbox, Box Alignment, Multicol, WritingMode, AspectRatio, Scrollbar, Gap, and Grid property handlers.

import { CssUnit, CssLength, isValidCssAlignSelfOrItemsValue, isValidCssContentDistributionValue } from "cap:css";
import {
    isCssRevertKeyword,
    isSubgridTrackListStart,
    isValidSubgridTrackList,
    hasCssMathOrEnvFunc,
    normalizeSpaceLower,
    isValidJustifyItemsOrSelfTokenSet,
    canonicalizeAlignValue,
    copyAlignBuf,
    IntrinsicSizeKeyword,
    FlexWrap,
    FlexDirection,
    JustifyContent,
    AlignItems,
    AlignSelf,
    cascadeViewportW,
    cascadeViewportH,
    setGridLineRaw,
    parseViewportLength,
    resolveViewportUnitPx,
    PROP_FLEX_DIRECTION,
    PROP_JUSTIFY_CONTENT,
    PROP_ALIGN_ITEMS,
    PROP_FLEX_GROW,
    PROP_FLEX_SHRINK,
    PROP_FLEX_BASIS,
    PROP_ROW_GAP,
    PROP_COLUMN_GAP,
    PROP_GRID_COLS,
    PROP_GRID_COL_SPAN,
    PROP_FLEX_WRAP,
    PROP_GRID_ROWS,
    PROP_GRID_COL_START,
    PROP_GRID_COL_END,
    PROP_GRID_ROW_START,
    PROP_GRID_ROW_END,
    PROP_ALIGN_SELF,
    WritingMode,
    PROP_ASPECT_RATIO,
    PROP_WRITING_MODE,
    PROP_COLUMN_COUNT,
    PROP_ALIGN_CONTENT,
    PROP_JUSTIFY_ITEMS,
    PROP_JUSTIFY_SELF,
    isPureCustomIdent,
    PROP_GRID_ROW_SPAN,
    PROP_GRID_TEMPLATE_AREAS,
    PROP_GRID_AUTO_COLS,
    PROP_GRID_AUTO_ROWS,
    PROP_GRID_AREA,
    PROP_GRID_AUTO_FLOW,
    PROP_ORDER,
    PROP_SCROLLBAR_WIDTH,
    PROP_SCROLLBAR_GUTTER,
    PROP_SCROLLBAR_COLOR,
    PROP_RUBY_POSITION,
    PROP_TEXT_ORIENTATION,
    PROP_TEXT_EMPHASIS_STYLE,
    PROP_TEXT_EMPHASIS_POSITION,
    ColumnFill,
    PROP_COLUMN_FILL,
} from "./types.cp";
import { LengthPercentageOrAuto, cascadeParseGapCalc } from "./values.cp";

pub fn applyLayoutProperty(self_st: *auto, name: []const u8, val: []const u8, weight: u64, root_font_px: f32): bool {
    // Flexbox properties
    if (std.ascii.eqlIgnoreCase(name, "flex-direction")) {
        if (fd := FlexDirection.parse(val)) {
            if (self_st.tryClaimSlot(PROP_FLEX_DIRECTION, weight)) self_st.flex_direction = fd;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex-wrap") || std.ascii.eqlIgnoreCase(name, "-webkit-flex-wrap")) {
        if (fw := FlexWrap.parse(val)) {
            if (self_st.tryClaimSlot(PROP_FLEX_WRAP, weight)) self_st.flex_wrap = fw;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex-flow")) {
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        while (tok := it.next()) {
            if (fd := FlexDirection.parse(tok)) {
                if (self_st.tryClaimSlot(PROP_FLEX_DIRECTION, weight)) self_st.flex_direction = fd;
            } else if (fw := FlexWrap.parse(tok)) {
                if (self_st.tryClaimSlot(PROP_FLEX_WRAP, weight)) self_st.flex_wrap = fw;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "justify-content")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) self_st.align_needs_js_mask |= (1 << 3);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                self_st.justify_content = JustifyContent.FlexStart;
                self_st.justify_content_len = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                const p_str = self_st.parent_justify_content_buf[0..self_st.parent_justify_content_len];
                copyAlignBuf(&self_st.justify_content_buf, &self_st.justify_content_len, p_str);
                if (jc := JustifyContent.parse(if (p_str.len > 0) p_str else "normal")) self_st.justify_content = jc;
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && isValidCssContentDistributionValue(norm, true)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                let c_buf: [48]u8 = undefined;
                const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                copyAlignBuf(&self_st.justify_content_buf, &self_st.justify_content_len, c_str);
                if (jc := JustifyContent.parse(norm)) self_st.justify_content = jc;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "align-content")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) self_st.align_needs_js_mask |= (1 << 0);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                self_st.align_content_len = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                const p_str = self_st.parent_align_content_buf[0..self_st.parent_align_content_len];
                copyAlignBuf(&self_st.align_content_buf, &self_st.align_content_len, p_str);
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && isValidCssContentDistributionValue(norm, false)) {
            if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                let c_buf: [48]u8 = undefined;
                const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                copyAlignBuf(&self_st.align_content_buf, &self_st.align_content_len, c_str);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "align-items")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) self_st.align_needs_js_mask |= (1 << 1);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                self_st.align_items = AlignItems.Stretch;
                self_st.align_items_len = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                const p_str = self_st.parent_align_items_buf[0..self_st.parent_align_items_len];
                copyAlignBuf(&self_st.align_items_buf, &self_st.align_items_len, p_str);
                if (ai := AlignItems.parse(if (p_str.len > 0) p_str else "normal")) self_st.align_items = ai;
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && isValidCssAlignSelfOrItemsValue(norm, false)) {
            if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                let c_buf: [48]u8 = undefined;
                const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                copyAlignBuf(&self_st.align_items_buf, &self_st.align_items_len, c_str);
                if (ai := AlignItems.parse(norm)) self_st.align_items = ai;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "align-self")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) self_st.align_needs_js_mask |= (1 << 2);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                self_st.align_self = AlignSelf.Auto;
                self_st.align_self_len = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                const p_str = self_st.parent_align_self_buf[0..self_st.parent_align_self_len];
                copyAlignBuf(&self_st.align_self_buf, &self_st.align_self_len, p_str);
                if (aself := AlignSelf.parse(if (p_str.len > 0) p_str else "auto")) self_st.align_self = aself;
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && (isValidCssAlignSelfOrItemsValue(norm, true) || std.mem.eql(u8, norm, "anchor-center"))) {
            if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                let c_buf: [48]u8 = undefined;
                const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                copyAlignBuf(&self_st.align_self_buf, &self_st.align_self_len, c_str);
                if (aself := AlignSelf.parse(norm)) self_st.align_self = aself;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "justify-items")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) self_st.align_needs_js_mask |= (1 << 4);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                const p_str = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                if (std.mem.startsWith(u8, p_str, "legacy ")) {
                    copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, p_str);
                } else {
                    self_st.justify_items_len = 0;
                }
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                const p_str = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, p_str);
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && isValidJustifyItemsOrSelfTokenSet(norm, false)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                if (std.mem.eql(u8, norm, "legacy")) {
                    const p_str = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                    if (std.mem.startsWith(u8, p_str, "legacy ")) {
                        copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, p_str);
                    } else {
                        self_st.justify_items_len = 0;
                    }
                } else {
                    let c_buf: [48]u8 = undefined;
                    const c_str = canonicalizeAlignValue(norm, true, &c_buf);
                    copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, c_str);
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "justify-self")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) self_st.align_needs_js_mask |= (1 << 5);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                self_st.justify_self_len = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                const p_str = self_st.parent_justify_self_buf[0..self_st.parent_justify_self_len];
                copyAlignBuf(&self_st.justify_self_buf, &self_st.justify_self_len, p_str);
            }
            return true;
        }
        let norm_buf: [48]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len > 0 && isValidJustifyItemsOrSelfTokenSet(norm, true)) {
            if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                let c_buf: [48]u8 = undefined;
                const c_str = canonicalizeAlignValue(norm, false, &c_buf);
                copyAlignBuf(&self_st.justify_self_buf, &self_st.justify_self_len, c_str);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "place-content") || std.ascii.eqlIgnoreCase(name, "place-items") || std.ascii.eqlIgnoreCase(name, "place-self")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (std.ascii.eqlIgnoreCase(name, "place-content")) self_st.align_needs_js_mask |= (1 << 0) | (1 << 3);
            else if (std.ascii.eqlIgnoreCase(name, "place-items")) self_st.align_needs_js_mask |= (1 << 1) | (1 << 4);
            else self_st.align_needs_js_mask |= (1 << 2) | (1 << 5);
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (std.ascii.eqlIgnoreCase(name, "place-content")) {
                if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    self_st.align_content_len = 0;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    self_st.justify_content = JustifyContent.FlexStart;
                    self_st.justify_content_len = 0;
                }
            } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
                if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    self_st.align_items = AlignItems.Stretch;
                    self_st.align_items_len = 0;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    const p_str = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                    if (std.mem.startsWith(u8, p_str, "legacy ")) {
                        copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, p_str);
                    } else {
                        self_st.justify_items_len = 0;
                    }
                }
            } else {
                if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    self_st.align_self = AlignSelf.Auto;
                    self_st.align_self_len = 0;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    self_st.justify_self_len = 0;
                }
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (std.ascii.eqlIgnoreCase(name, "place-content")) {
                if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    const pa = self_st.parent_align_content_buf[0..self_st.parent_align_content_len];
                    copyAlignBuf(&self_st.align_content_buf, &self_st.align_content_len, pa);
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    const pj = self_st.parent_justify_content_buf[0..self_st.parent_justify_content_len];
                    copyAlignBuf(&self_st.justify_content_buf, &self_st.justify_content_len, pj);
                    if (jc := JustifyContent.parse(if (pj.len > 0) pj else "normal")) self_st.justify_content = jc;
                }
            } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
                if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    const pa = self_st.parent_align_items_buf[0..self_st.parent_align_items_len];
                    copyAlignBuf(&self_st.align_items_buf, &self_st.align_items_len, pa);
                    if (ai := AlignItems.parse(if (pa.len > 0) pa else "normal")) self_st.align_items = ai;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    const pj = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                    copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, pj);
                }
            } else {
                if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    const pa = self_st.parent_align_self_buf[0..self_st.parent_align_self_len];
                    copyAlignBuf(&self_st.align_self_buf, &self_st.align_self_len, pa);
                    if (aself := AlignSelf.parse(if (pa.len > 0) pa else "auto")) self_st.align_self = aself;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    const pj = self_st.parent_justify_self_buf[0..self_st.parent_justify_self_len];
                    copyAlignBuf(&self_st.justify_self_buf, &self_st.justify_self_len, pj);
                }
            }
            return true;
        }
        let norm_buf: [64]u8 = undefined;
        const norm = normalizeSpaceLower(tv, &norm_buf);
        if (norm.len == 0) return true;
        let toks: [4][]const u8 = ["", "", "", ""];
        let n: usize = 0;
        let it = std.mem.tokenizeScalar(u8, norm, ' ');
        while (tok := it.next()) {
            if (n >= 4) return true;
            toks[n] = tok;
            n += 1;
        }
        if (n == 0) return true;
        // Split into 1 or 2 alignment values using CSS Box Alignment rules
        let split_idx: usize = 1;
        if (n >= 2 && (std.mem.eql(u8, toks[0], "first") || std.mem.eql(u8, toks[0], "last") ||
            std.mem.eql(u8, toks[0], "safe") || std.mem.eql(u8, toks[0], "unsafe")))
        {
            split_idx = 2;
        }
        if (split_idx > n) return true;
        let a_buf: [48]u8 = undefined;
        let a_len: usize = 0;
        let i: usize = 0;
        while (i < split_idx) : (i += 1) {
            if (i > 0) { a_buf[a_len] = ' '; a_len += 1; }
            @memcpy(a_buf[a_len .. a_len + toks[i].len], toks[i]);
            a_len += toks[i].len;
        }
        const a_str = a_buf[0..a_len];
        let j_buf: [48]u8 = undefined;
        let j_len: usize = 0;
        if (split_idx < n) {
            i = split_idx;
            while (i < n) : (i += 1) {
                if (j_len > 0) { j_buf[j_len] = ' '; j_len += 1; }
                @memcpy(j_buf[j_len .. j_len + toks[i].len], toks[i]);
                j_len += toks[i].len;
            }
        } else {
            @memcpy(j_buf[0..a_len], a_str);
            j_len = a_len;
        }
        const j_str: []const u8 = j_buf[0..j_len];
        if (std.ascii.eqlIgnoreCase(name, "place-content")) {
            let jc_str: []const u8 = j_str;
            if (split_idx == n && (std.mem.eql(u8, j_str, "baseline") || std.mem.eql(u8, j_str, "first baseline") || std.mem.eql(u8, j_str, "last baseline"))) {
                jc_str = "start";
            }
            if (isValidCssContentDistributionValue(a_str, false) && isValidCssContentDistributionValue(jc_str, true)) {
                if (self_st.tryClaimSlot(PROP_ALIGN_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 0);
                    let cb: [48]u8 = undefined;
                    copyAlignBuf(&self_st.align_content_buf, &self_st.align_content_len, canonicalizeAlignValue(a_str, false, &cb));
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_CONTENT, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 3);
                    let cb: [48]u8 = undefined;
                    copyAlignBuf(&self_st.justify_content_buf, &self_st.justify_content_len, canonicalizeAlignValue(jc_str, false, &cb));
                    if (jc := JustifyContent.parse(jc_str)) self_st.justify_content = jc;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(name, "place-items")) {
            if (isValidCssAlignSelfOrItemsValue(a_str, false) && isValidJustifyItemsOrSelfTokenSet(j_str, false)) {
                if (self_st.tryClaimSlot(PROP_ALIGN_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 1);
                    let cb: [48]u8 = undefined;
                    copyAlignBuf(&self_st.align_items_buf, &self_st.align_items_len, canonicalizeAlignValue(a_str, false, &cb));
                    if (ai := AlignItems.parse(a_str)) self_st.align_items = ai;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_ITEMS, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 4);
                    if (std.mem.eql(u8, j_str, "legacy")) {
                        const p_str = self_st.parent_justify_items_buf[0..self_st.parent_justify_items_len];
                        if (std.mem.startsWith(u8, p_str, "legacy ")) copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, p_str)
                        else self_st.justify_items_len = 0;
                    } else {
                        let cb: [48]u8 = undefined;
                        copyAlignBuf(&self_st.justify_items_buf, &self_st.justify_items_len, canonicalizeAlignValue(j_str, true, &cb));
                    }
                }
            }
        } else {
            if (isValidCssAlignSelfOrItemsValue(a_str, true) && isValidJustifyItemsOrSelfTokenSet(j_str, true)) {
                if (self_st.tryClaimSlot(PROP_ALIGN_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 2);
                    let cb: [48]u8 = undefined;
                    copyAlignBuf(&self_st.align_self_buf, &self_st.align_self_len, canonicalizeAlignValue(a_str, false, &cb));
                    if (aself := AlignSelf.parse(a_str)) self_st.align_self = aself;
                }
                if (self_st.tryClaimSlot(PROP_JUSTIFY_SELF, weight)) {
                    self_st.align_needs_js_mask &= ~@as(u8, 1 << 5);
                    let cb: [48]u8 = undefined;
                    copyAlignBuf(&self_st.justify_self_buf, &self_st.justify_self_len, canonicalizeAlignValue(j_str, false, &cb));
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "column-count")) {
        const tr_cc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_cc, "auto")) {
            if (self_st.tryClaimSlot(PROP_COLUMN_COUNT, weight)) self_st.column_count = 0;
        } else {
            const cc = std.fmt.parseInt(u32, tr_cc, 10) catch 0;
            if (cc > 0) {
                if (self_st.tryClaimSlot(PROP_COLUMN_COUNT, weight)) self_st.column_count = cc;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "column-fill")) {
        if (cf := ColumnFill.parse(val)) {
            if (self_st.tryClaimSlot(PROP_COLUMN_FILL, weight)) self_st.column_fill = cf;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "columns")) {
        let it_cols = std.mem.tokenizeAny(u8, val, " \t\r\n");
        while (tok_c := it_cols.next()) {
            if (!std.ascii.eqlIgnoreCase(tok_c, "auto")) {
                const cc = std.fmt.parseInt(u32, tok_c, 10) catch 0;
                if (cc > 0) {
                    if (self_st.tryClaimSlot(PROP_COLUMN_COUNT, weight)) self_st.column_count = cc;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "writing-mode")) {
        const tr_wm = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_wm, "initial")) {
            if (self_st.tryClaimSlot(PROP_WRITING_MODE, weight)) self_st.writing_mode = WritingMode.HorizontalTb;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tr_wm, "inherit") || std.ascii.eqlIgnoreCase(tr_wm, "unset")) {
            if (self_st.tryClaimSlot(PROP_WRITING_MODE, weight)) self_st.writing_mode = self_st.parent_writing_mode;
            return true;
        }
        let wm_val: WritingMode? = null;
        if (std.ascii.eqlIgnoreCase(tr_wm, "horizontal-tb") || std.ascii.eqlIgnoreCase(tr_wm, "lr") || std.ascii.eqlIgnoreCase(tr_wm, "lr-tb") || std.ascii.eqlIgnoreCase(tr_wm, "rl") || std.ascii.eqlIgnoreCase(tr_wm, "rl-tb")) {
            wm_val = WritingMode.HorizontalTb;
        } else if (std.ascii.eqlIgnoreCase(tr_wm, "vertical-rl") || std.ascii.eqlIgnoreCase(tr_wm, "tb") || std.ascii.eqlIgnoreCase(tr_wm, "tb-rl")) {
            wm_val = WritingMode.VerticalRl;
        } else if (std.ascii.eqlIgnoreCase(tr_wm, "vertical-lr")) {
            wm_val = WritingMode.VerticalLr;
        } else if (std.ascii.eqlIgnoreCase(tr_wm, "sideways-rl")) {
            wm_val = WritingMode.SidewaysRl;
        } else if (std.ascii.eqlIgnoreCase(tr_wm, "sideways-lr")) {
            wm_val = WritingMode.SidewaysLr;
        }
        if (wm := wm_val) {
            if (self_st.tryClaimSlot(PROP_WRITING_MODE, weight)) self_st.writing_mode = wm;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-orientation")) {
        const tr_to = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_to, "initial")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) self_st.text_orientation = 0;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tr_to, "inherit") || std.ascii.eqlIgnoreCase(tr_to, "unset")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) self_st.text_orientation = self_st.parent_text_orientation;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tr_to, "mixed")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) self_st.text_orientation = 0;
        } else if (std.ascii.eqlIgnoreCase(tr_to, "upright")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) self_st.text_orientation = 1;
        } else if (std.ascii.eqlIgnoreCase(tr_to, "sideways") || std.ascii.eqlIgnoreCase(tr_to, "sideways-right")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ORIENTATION, weight)) self_st.text_orientation = 2;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "ruby-position")) {
        const tr_rp = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_rp, "initial")) {
            if (self_st.tryClaimSlot(PROP_RUBY_POSITION, weight)) self_st.ruby_position = 0;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tr_rp, "inherit") || std.ascii.eqlIgnoreCase(tr_rp, "unset")) {
            if (self_st.tryClaimSlot(PROP_RUBY_POSITION, weight)) self_st.ruby_position = self_st.parent_ruby_position;
            return true;
        }
        let has_alt = false;
        let has_over = false;
        let has_under = false;
        let rp_valid = true;
        let rp_tok_cnt: usize = 0;
        let rp_it = std.mem.tokenizeAny(u8, tr_rp, " \t\r\n");
        while (tok := rp_it.next()) {
            rp_tok_cnt += 1;
            if (std.ascii.eqlIgnoreCase(tok, "alternate") && !has_alt) {
                has_alt = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "over") && !has_over && !has_under) {
                has_over = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "under") && !has_over && !has_under) {
                has_under = true;
            } else {
                rp_valid = false;
                break;
            }
        }
        if (rp_valid && rp_tok_cnt > 0) {
            const rp_code: u8 = if (has_alt && has_under)
                @as(u8, 3)
            else if (has_alt)
                @as(u8, 0)
            else if (has_under)
                @as(u8, 2)
            else
                @as(u8, 1);
            if (self_st.tryClaimSlot(PROP_RUBY_POSITION, weight)) self_st.ruby_position = rp_code;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-emphasis") || std.ascii.eqlIgnoreCase(name, "-webkit-text-emphasis") ||
        std.ascii.eqlIgnoreCase(name, "text-emphasis-style") || std.ascii.eqlIgnoreCase(name, "-webkit-text-emphasis-style"))
    {
        const tr_te = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_te, "initial") || std.ascii.eqlIgnoreCase(tr_te, "none")) {
            if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_STYLE, weight)) self_st.text_emphasis &= @as(u8, 0x02);
        } else if (std.ascii.eqlIgnoreCase(tr_te, "inherit") || std.ascii.eqlIgnoreCase(tr_te, "unset")) {
            if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_STYLE, weight)) self_st.text_emphasis = (self_st.text_emphasis & @as(u8, 0x02)) | (self_st.parent_text_emphasis & @as(u8, 0x01));
        } else if (tr_te.len > 0) {
            if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_STYLE, weight)) self_st.text_emphasis |= @as(u8, 0x01);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-emphasis-position") || std.ascii.eqlIgnoreCase(name, "-webkit-text-emphasis-position")) {
        const tr_tep = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_tep, "initial")) {
            if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_POSITION, weight)) self_st.text_emphasis &= @as(u8, 0x01);
        } else if (std.ascii.eqlIgnoreCase(tr_tep, "inherit") || std.ascii.eqlIgnoreCase(tr_tep, "unset")) {
            if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_POSITION, weight)) self_st.text_emphasis = (self_st.text_emphasis & @as(u8, 0x01)) | (self_st.parent_text_emphasis & @as(u8, 0x02));
        } else {
            let is_under = false;
            let has_over = false;
            let tep_it = std.mem.tokenizeAny(u8, tr_tep, " \t\r\n");
            while (tok := tep_it.next()) {
                if (std.ascii.eqlIgnoreCase(tok, "under")) is_under = true;
                if (std.ascii.eqlIgnoreCase(tok, "over")) has_over = true;
            }
            if (is_under || has_over) {
                if (self_st.tryClaimSlot(PROP_TEXT_EMPHASIS_POSITION, weight)) {
                    if (is_under) {
                        self_st.text_emphasis |= @as(u8, 0x02);
                    } else {
                        self_st.text_emphasis &= @as(u8, 0x01);
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "aspect-ratio")) {
        const tr_ar = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_ar, "auto")) {
            if (self_st.tryClaimSlot(PROP_ASPECT_RATIO, weight)) self_st.aspect_ratio = 0.0;
        } else {
            let it_ar = std.mem.tokenizeAny(u8, tr_ar, " \t/");
            if (w_str := it_ar.next()) {
                if (!std.ascii.eqlIgnoreCase(w_str, "auto")) {
                    const wv = std.fmt.parseFloat(f32, w_str) catch 0.0;
                    const hv = if (h_str := it_ar.next()) (std.fmt.parseFloat(f32, h_str) catch 0.0) else 1.0;
                    if (wv > 0.0 && hv > 0.0) {
                        if (self_st.tryClaimSlot(PROP_ASPECT_RATIO, weight)) self_st.aspect_ratio = wv / hv;
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "order")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_ORDER, weight)) self_st.order = 0;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_ORDER, weight)) self_st.order = self_st.parent_order;
            return true;
        }
        if (ord := std.fmt.parseInt(i32, tv, 10) catch null) {
            if (self_st.tryClaimSlot(PROP_ORDER, weight)) self_st.order = ord;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "scrollbar-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) self_st.scrollbar_width = 0;
        } else if (std.ascii.eqlIgnoreCase(tv, "thin")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) self_st.scrollbar_width = 1;
        } else if (std.ascii.eqlIgnoreCase(tv, "none")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_WIDTH, weight)) self_st.scrollbar_width = 2;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "scrollbar-gutter")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_GUTTER, weight)) {
                self_st.scrollbar_gutter_stable = false;
                self_st.scrollbar_gutter_both_edges = false;
            }
        } else if (std.ascii.eqlIgnoreCase(tv, "stable") || (tv.len >= 6 && (std.ascii.eqlIgnoreCase(tv[0..6], "stable") || std.ascii.eqlIgnoreCase(tv[tv.len - 6 .. tv.len], "stable")))) {
            const has_both = (tv.len >= 10 && (std.ascii.eqlIgnoreCase(tv[0..10], "both-edges") || std.ascii.eqlIgnoreCase(tv[tv.len - 10 .. tv.len], "both-edges")));
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_GUTTER, weight)) {
                self_st.scrollbar_gutter_stable = true;
                self_st.scrollbar_gutter_both_edges = has_both;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "scrollbar-color")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) self_st.scrollbar_color_non_auto = false;
        } else if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) self_st.scrollbar_color_non_auto = self_st.parent_scrollbar_color_non_auto;
        } else if (tv.len > 0) {
            if (self_st.tryClaimSlot(PROP_SCROLLBAR_COLOR, weight)) self_st.scrollbar_color_non_auto = true;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex-grow")) {
        const fg = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 0.0;
        if (self_st.tryClaimSlot(PROP_FLEX_GROW, weight)) self_st.flex_grow = fg;
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex-shrink")) {
        const fs = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 1.0;
        if (self_st.tryClaimSlot(PROP_FLEX_SHRINK, weight)) self_st.flex_shrink = fs;
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex-basis")) {
        const trimmed_fb = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_fb, "content")) {
            if (self_st.tryClaimSlot(PROP_FLEX_BASIS, weight)) {
                self_st.flex_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
            }
        } else if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_FLEX_BASIS, weight)) self_st.flex_basis = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flex")) {
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        if (first_tok := it.next()) {
            if (std.ascii.eqlIgnoreCase(first_tok, "none")) {
                if (self_st.tryClaimSlot(PROP_FLEX_GROW, weight)) self_st.flex_grow = 0.0;
                if (self_st.tryClaimSlot(PROP_FLEX_SHRINK, weight)) self_st.flex_shrink = 0.0;
                if (self_st.tryClaimSlot(PROP_FLEX_BASIS, weight)) self_st.flex_basis = LengthPercentageOrAuto.autoVal();
                return true;
            }
            const fg = std.fmt.parseFloat(f32, first_tok) catch -1.0;
            if (fg >= 0.0) {
                let parsed_shrink: f32 = 1.0;
                let parsed_basis = LengthPercentageOrAuto.zeroPx();
                let valid = true;
                if (second_tok := it.next()) {
                    const fs = std.fmt.parseFloat(f32, second_tok) catch -1.0;
                    if (fs >= 0.0) {
                        parsed_shrink = fs;
                        if (third_tok := it.next()) {
                            if (it.next() != null) {
                                valid = false;
                            } else if (std.ascii.eqlIgnoreCase(third_tok, "content")) {
                                parsed_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
                            } else if (lpa := LengthPercentageOrAuto.parse(third_tok)) {
                                parsed_basis = lpa;
                            } else {
                                valid = false;
                            }
                        }
                    } else if (it.next() != null) {
                        valid = false;
                    } else if (std.ascii.eqlIgnoreCase(second_tok, "content")) {
                        parsed_basis = LengthPercentageOrAuto{ is_auto: false, is_none: false, intrinsic: IntrinsicSizeKeyword.Content };
                    } else if (lpa := LengthPercentageOrAuto.parse(second_tok)) {
                        parsed_basis = lpa;
                    } else {
                        valid = false;
                    }
                }
                if (valid) {
                    if (self_st.tryClaimSlot(PROP_FLEX_GROW, weight)) self_st.flex_grow = fg;
                    if (self_st.tryClaimSlot(PROP_FLEX_SHRINK, weight)) self_st.flex_shrink = parsed_shrink;
                    if (self_st.tryClaimSlot(PROP_FLEX_BASIS, weight)) self_st.flex_basis = parsed_basis;
                }
            }
        }
        return true;
    }

    // Gap / Row-Gap / Column-Gap (including legacy grid-gap / grid-row-gap / grid-column-gap)
    if (std.ascii.eqlIgnoreCase(name, "gap") || std.ascii.eqlIgnoreCase(name, "grid-gap")) {
        const trimmed_gap = std.mem.trim(u8, val, " \t\r\n");
        // Paren-aware split into 1 or 2 top-level tokens so `calc(15% + 7px) calc(10px + 5%)` works.
        let t1_end: usize = trimmed_gap.len;
        let depth: i32 = 0;
        let gi: usize = 0;
        while (gi < trimmed_gap.len) : (gi += 1) {
            const ch = trimmed_gap[gi];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) {
                t1_end = gi;
                break;
            }
        }
        const t1 = std.mem.trim(u8, trimmed_gap[0..t1_end], " \t\r\n");
        const t2 = if (t1_end < trimmed_gap.len)
            std.mem.trim(u8, trimmed_gap[t1_end..trimmed_gap.len], " \t\r\n")
        else
            "";
        if (t1.len > 0) {
            const eff_t2 = if (t2.len > 0) t2 else t1;
            const c1 = cascadeParseGapCalc(t1, self_st.font_size_px, root_font_px);
            const c2 = cascadeParseGapCalc(eff_t2, self_st.font_size_px, root_font_px);
            if (std.ascii.eqlIgnoreCase(t1, "normal")) {
                if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    self_st.row_gap_is_normal = true;
                    self_st.row_gap_has_calc = false;
                    self_st.row_gap_pct = -1.0;
                    self_st.row_gap = 0.0;
                }
            } else if (c1.has_calc) {
                if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    self_st.row_gap_is_normal = false;
                    self_st.row_gap_pct = -1.0;
                    self_st.row_gap = 0.0;
                    self_st.row_gap_calc_px = c1.px;
                    self_st.row_gap_calc_pct = c1.pct;
                    self_st.row_gap_has_calc = true;
                }
            } else if (l1 := CssLength.parse(t1)) {
                const g1: f32 = @floatCast(l1.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    self_st.row_gap_is_normal = false;
                    self_st.row_gap_has_calc = false;
                    if (l1.unit == CssUnit.Percent) {
                        self_st.row_gap_pct = @floatCast(l1.value);
                        self_st.row_gap = 0.0;
                    } else {
                        self_st.row_gap_pct = -1.0;
                        self_st.row_gap = g1;
                    }
                }
            } else if (vp1 := parseViewportLength(t1)) {
                if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                    self_st.row_gap_is_normal = false;
                    self_st.row_gap_has_calc = false;
                    self_st.row_gap_pct = -1.0;
                    self_st.row_gap = @floatCast(resolveViewportUnitPx(vp1.value, vp1.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
                }
            }
            if (std.ascii.eqlIgnoreCase(eff_t2, "normal")) {
                if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    self_st.column_gap_is_normal = true;
                    self_st.column_gap_has_calc = false;
                    self_st.column_gap_pct = -1.0;
                    self_st.column_gap = 0.0;
                }
            } else if (c2.has_calc) {
                if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    self_st.column_gap_is_normal = false;
                    self_st.column_gap_pct = -1.0;
                    self_st.column_gap = 0.0;
                    self_st.column_gap_calc_px = c2.px;
                    self_st.column_gap_calc_pct = c2.pct;
                    self_st.column_gap_has_calc = true;
                }
            } else if (l2 := CssLength.parse(eff_t2)) {
                const g2: f32 = @floatCast(l2.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    self_st.column_gap_is_normal = false;
                    self_st.column_gap_has_calc = false;
                    if (l2.unit == CssUnit.Percent) {
                        self_st.column_gap_pct = @floatCast(l2.value);
                        self_st.column_gap = 0.0;
                    } else {
                        self_st.column_gap_pct = -1.0;
                        self_st.column_gap = g2;
                    }
                }
            } else if (vp2 := parseViewportLength(eff_t2)) {
                if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                    self_st.column_gap_is_normal = false;
                    self_st.column_gap_has_calc = false;
                    self_st.column_gap_pct = -1.0;
                    self_st.column_gap = @floatCast(resolveViewportUnitPx(vp2.value, vp2.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "row-gap") || std.ascii.eqlIgnoreCase(name, "grid-row-gap")) {
        const trimmed_rg = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_rg, "normal")) {
            if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                self_st.row_gap_is_normal = true;
                self_st.row_gap_has_calc = false;
                self_st.row_gap_pct = -1.0;
                self_st.row_gap = 0.0;
            }
            return true;
        }
        const rc = cascadeParseGapCalc(val, self_st.font_size_px, root_font_px);
        if (rc.has_calc) {
            if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                self_st.row_gap_is_normal = false;
                self_st.row_gap_pct = -1.0;
                self_st.row_gap = 0.0;
                self_st.row_gap_calc_px = rc.px;
                self_st.row_gap_calc_pct = rc.pct;
                self_st.row_gap_has_calc = true;
            }
        } else if (l := CssLength.parse(val)) {
            if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                self_st.row_gap_is_normal = false;
                self_st.row_gap_has_calc = false;
                if (l.unit == CssUnit.Percent) {
                    self_st.row_gap_pct = @floatCast(l.value);
                    self_st.row_gap = 0.0;
                } else {
                    self_st.row_gap_pct = -1.0;
                    const g: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                    self_st.row_gap = g;
                }
            }
        } else if (vp := parseViewportLength(val)) {
            if (self_st.tryClaimSlot(PROP_ROW_GAP, weight)) {
                self_st.row_gap_is_normal = false;
                self_st.row_gap_has_calc = false;
                self_st.row_gap_pct = -1.0;
                self_st.row_gap = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "column-gap") || std.ascii.eqlIgnoreCase(name, "grid-column-gap")) {
        const trimmed_cg = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_cg, "normal")) {
            if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                self_st.column_gap_is_normal = true;
                self_st.column_gap_has_calc = false;
                self_st.column_gap_pct = -1.0;
                self_st.column_gap = 0.0;
            }
            return true;
        }
        const cc = cascadeParseGapCalc(val, self_st.font_size_px, root_font_px);
        if (cc.has_calc) {
            if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                self_st.column_gap_is_normal = false;
                self_st.column_gap_pct = -1.0;
                self_st.column_gap = 0.0;
                self_st.column_gap_calc_px = cc.px;
                self_st.column_gap_calc_pct = cc.pct;
                self_st.column_gap_has_calc = true;
            }
        } else if (l := CssLength.parse(val)) {
            if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                self_st.column_gap_is_normal = false;
                self_st.column_gap_has_calc = false;
                if (l.unit == CssUnit.Percent) {
                    self_st.column_gap_pct = @floatCast(l.value);
                    self_st.column_gap = 0.0;
                } else {
                    self_st.column_gap_pct = -1.0;
                    const g: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                    self_st.column_gap = g;
                }
            }
        } else if (vp := parseViewportLength(val)) {
            if (self_st.tryClaimSlot(PROP_COLUMN_GAP, weight)) {
                self_st.column_gap_is_normal = false;
                self_st.column_gap_has_calc = false;
                self_st.column_gap_pct = -1.0;
                self_st.column_gap = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
            }
        }
        return true;
    }

    // Grid template shorthand (`grid: 40px 40px / 40px 40px` or `grid-template: ...`)
    if (std.ascii.eqlIgnoreCase(name, "grid") || std.ascii.eqlIgnoreCase(name, "grid-template")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
            const rows_part = std.mem.trim(u8, trimmed[0..slash_idx], " \t\r\n");
            const cols_part = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t\r\n");
            if (rows_part.len > 0 && self_st.tryClaimSlot(PROP_GRID_ROWS, weight)) {
                self_st.setGridTemplateRows(rows_part);
                let r_cnt: u32 = 0;
                let rit = std.mem.tokenizeAny(u8, rows_part, " \t\r\n");
                while (rtok := rit.next()) {
                    if (r_cnt < 16) {
                        if (std.mem.endsWith(u8, rtok, "fr")) {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                        } else if (lpa := LengthPercentageOrAuto.parse(rtok)) {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = lpa;
                        } else {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                        }
                    }
                    r_cnt += 1;
                }
                self_st.grid_row_track_count = @min(r_cnt, 16);
            }
            if (cols_part.len > 0 && self_st.tryClaimSlot(PROP_GRID_COLS, weight)) {
                self_st.setGridTemplateColumns(cols_part);
                let c_cnt: u32 = 0;
                let cit = std.mem.tokenizeAny(u8, cols_part, " \t\r\n");
                while (ctok := cit.next()) {
                    if (c_cnt < 16) {
                        if (std.mem.endsWith(u8, ctok, "fr")) {
                            self_st.grid_col_tracks[@as(usize, c_cnt)] = LengthPercentageOrAuto.autoVal();
                        } else if (lpa := LengthPercentageOrAuto.parse(ctok)) {
                            self_st.grid_col_tracks[@as(usize, c_cnt)] = lpa;
                        } else {
                            self_st.grid_col_tracks[@as(usize, c_cnt)] = LengthPercentageOrAuto.autoVal();
                        }
                    }
                    c_cnt += 1;
                }
                if (c_cnt > 0) {
                    self_st.grid_cols = c_cnt;
                    self_st.grid_col_track_count = @min(c_cnt, 16);
                }
            }
        }
        return true;
    }

    // Grid template areas (`grid-template-areas: "a b" "c d"`)
    if (std.ascii.eqlIgnoreCase(name, "grid-template-areas")) {
        if (self_st.tryClaimSlot(PROP_GRID_TEMPLATE_AREAS, weight)) {
            self_st.setGridTemplateAreas(val);
        }
        return true;
    }

    // Grid auto columns (`grid-auto-columns: 10px` / `minmax(...)`)
    if (std.ascii.eqlIgnoreCase(name, "grid-auto-columns")) {
        if (self_st.tryClaimSlot(PROP_GRID_AUTO_COLS, weight)) {
            self_st.setGridAutoColumns(val);
        }
        return true;
    }

    // Grid auto rows (`grid-auto-rows: 10px` / `minmax(...)`)
    if (std.ascii.eqlIgnoreCase(name, "grid-auto-rows")) {
        if (self_st.tryClaimSlot(PROP_GRID_AUTO_ROWS, weight)) {
            self_st.setGridAutoRows(val);
        }
        return true;
    }

    // Grid auto flow (`row`, `column`, `row dense`, `column dense`, `dense`)
    if (std.ascii.eqlIgnoreCase(name, "grid-auto-flow")) {
        if (self_st.tryClaimSlot(PROP_GRID_AUTO_FLOW, weight)) {
            let has_col: bool = false;
            let has_dense: bool = false;
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (tok := it.next()) {
                if (std.ascii.eqlIgnoreCase(tok, "column")) has_col = true;
                if (std.ascii.eqlIgnoreCase(tok, "dense")) has_dense = true;
            }
            if (has_col) {
                self_st.grid_auto_flow = if (has_dense) 3 else 1;
            } else {
                self_st.grid_auto_flow = if (has_dense) 2 else 0;
            }
        }
        return true;
    }

    // Grid template rows (e.g. `40px 40px` or `repeat(2, 40px)`)
    if (std.ascii.eqlIgnoreCase(name, "grid-template-rows")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (isSubgridTrackListStart(trimmed) && !isValidSubgridTrackList(trimmed)) {
            return true;
        }
        if (self_st.tryClaimSlot(PROP_GRID_ROWS, weight)) {
            self_st.setGridTemplateRows(trimmed);
            if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
                self_st.grid_row_track_count = 0;
                return true;
            }
            if (std.ascii.startsWithIgnoreCase(trimmed, "repeat(")) {
                if (comma_idx := std.mem.indexOfScalar(u8, trimmed, ',')) {
                    const cnt_str = std.mem.trim(u8, trimmed[7..comma_idx], " \t");
                    const rows = std.fmt.parseInt(u32, cnt_str, 10) catch 0;
                    let track_val = LengthPercentageOrAuto.autoVal();
                    if (trimmed.len > comma_idx + 1 && trimmed[trimmed.len - 1] == ')') {
                        const inner = std.mem.trim(u8, trimmed[comma_idx + 1 .. trimmed.len - 1], " \t");
                        if (!std.mem.endsWith(u8, inner, "fr")) {
                            if (lpa := LengthPercentageOrAuto.parse(inner)) {
                                track_val = lpa;
                            }
                        }
                    }
                    const clamped = @min(rows, 16);
                    let ri: u32 = 0;
                    while (ri < clamped) : (ri += 1) {
                        self_st.grid_row_tracks[@as(usize, ri)] = track_val;
                    }
                    self_st.grid_row_track_count = clamped;
                }
            } else {
                let r_cnt: u32 = 0;
                let rit = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
                while (rtok := rit.next()) {
                    if (r_cnt < 16) {
                        if (std.mem.endsWith(u8, rtok, "fr")) {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                        } else if (lpa := LengthPercentageOrAuto.parse(rtok)) {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = lpa;
                        } else {
                            self_st.grid_row_tracks[@as(usize, r_cnt)] = LengthPercentageOrAuto.autoVal();
                        }
                    }
                    r_cnt += 1;
                }
                self_st.grid_row_track_count = @min(r_cnt, 16);
            }
        }
        return true;
    }

    // Grid template columns (e.g. `repeat(3, 1fr)` or `100px 200px`)
    if (std.ascii.eqlIgnoreCase(name, "grid-template-columns")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (isSubgridTrackListStart(trimmed) && !isValidSubgridTrackList(trimmed)) {
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
            if (self_st.tryClaimSlot(PROP_GRID_COLS, weight)) {
                self_st.setGridTemplateColumns("none");
                self_st.grid_cols = 1;
                self_st.grid_col_track_count = 0;
            }
            return true;
        }
        if (std.ascii.startsWithIgnoreCase(trimmed, "repeat(")) {
            if (comma_idx := std.mem.indexOfScalar(u8, trimmed, ',')) {
                const cnt_str = std.mem.trim(u8, trimmed[7..comma_idx], " \t");
                const cols = std.fmt.parseInt(u32, cnt_str, 10) catch 1;
                if (self_st.tryClaimSlot(PROP_GRID_COLS, weight)) {
                    self_st.setGridTemplateColumns(trimmed);
                    self_st.grid_cols = if (cols > 0) cols else 1;
                    let track_val = LengthPercentageOrAuto.autoVal();
                    if (trimmed.len > comma_idx + 1 && trimmed[trimmed.len - 1] == ')') {
                        const inner = std.mem.trim(u8, trimmed[comma_idx + 1 .. trimmed.len - 1], " \t");
                        if (!std.mem.endsWith(u8, inner, "fr")) {
                            if (lpa := LengthPercentageOrAuto.parse(inner)) {
                                track_val = lpa;
                            }
                        }
                    }
                    const clamped = @min(self_st.grid_cols, 16);
                    let ci: u32 = 0;
                    while (ci < clamped) : (ci += 1) {
                        self_st.grid_col_tracks[@as(usize, ci)] = track_val;
                    }
                    self_st.grid_col_track_count = clamped;
                }
            }
        } else {
            let cols: u32 = 0;
            let parsed_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
            let it = std.mem.tokenizeAny(u8, trimmed, " \t\r\n");
            while (ctok := it.next()) {
                if (cols < 16) {
                    if (std.mem.endsWith(u8, ctok, "fr")) {
                        parsed_tracks[@as(usize, cols)] = LengthPercentageOrAuto.autoVal();
                    } else if (lpa := LengthPercentageOrAuto.parse(ctok)) {
                        parsed_tracks[@as(usize, cols)] = lpa;
                    } else {
                        parsed_tracks[@as(usize, cols)] = LengthPercentageOrAuto.autoVal();
                    }
                }
                cols += 1;
            }
            if (cols > 0 && self_st.tryClaimSlot(PROP_GRID_COLS, weight)) {
                self_st.setGridTemplateColumns(trimmed);
                self_st.grid_cols = cols;
                const clamped = @min(cols, 16);
                let ci: u32 = 0;
                while (ci < clamped) : (ci += 1) {
                    self_st.grid_col_tracks[@as(usize, ci)] = parsed_tracks[@as(usize, ci)];
                }
                self_st.grid_col_track_count = clamped;
            }
        }
        return true;
    }

    // Grid area shorthand (`grid-area: <area-name>` or `row-start / col-start / row-end / col-end`)
    if (std.ascii.eqlIgnoreCase(name, "grid-area")) {
        let parts: [4][]const u8 = [""; 4];
        let pcount: usize = 0;
        let pit = std.mem.splitScalar(u8, val, '/');
        while (seg := pit.next()) {
            if (pcount < 4) {
                parts[pcount] = std.mem.trim(u8, seg, " \t\r\n");
                pcount += 1;
            }
        }
        if (pcount == 1) {
            if (self_st.tryClaimSlot(PROP_GRID_AREA, weight)) {
                self_st.setGridAreaRaw(parts[0]);
            }
        } else {
            if (self_st.tryClaimSlot(PROP_GRID_AREA, weight)) {
                self_st.setGridAreaRaw("");
            }
        }
        if (pcount >= 1) {
            const rs = parts[0];
            const cs: []const u8 = if (pcount >= 2) parts[1] else (if (isPureCustomIdent(rs)) rs else "auto");
            const re: []const u8 = if (pcount >= 3) parts[2] else (if (isPureCustomIdent(rs)) rs else "auto");
            const ce: []const u8 = if (pcount >= 4) parts[3] else (if (isPureCustomIdent(cs)) cs else "auto");
            if (self_st.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                setGridLineRaw(&self_st.grid_row_start_raw_buf, &self_st.grid_row_start_raw_len, rs);
                self_st.grid_row_start = std.fmt.parseInt(i32, rs, 10) catch 0;
            }
            if (self_st.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                setGridLineRaw(&self_st.grid_col_start_raw_buf, &self_st.grid_col_start_raw_len, cs);
                self_st.grid_col_start = std.fmt.parseInt(i32, cs, 10) catch 0;
            }
            if (self_st.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                setGridLineRaw(&self_st.grid_row_end_raw_buf, &self_st.grid_row_end_raw_len, re);
                self_st.grid_row_end = std.fmt.parseInt(i32, re, 10) catch 0;
            }
            if (self_st.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                setGridLineRaw(&self_st.grid_col_end_raw_buf, &self_st.grid_col_end_raw_len, ce);
                self_st.grid_col_end = std.fmt.parseInt(i32, ce, 10) catch 0;
            }
        }
        return true;
    }

    // Grid row placement (`grid-row`, `grid-row-start`, `grid-row-end`)
    if (std.ascii.eqlIgnoreCase(name, "grid-row") || std.ascii.eqlIgnoreCase(name, "grid-row-start") || std.ascii.eqlIgnoreCase(name, "grid-row-end")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(name, "grid-row")) {
            if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
                const s1 = std.mem.trim(u8, trimmed[0..slash_idx], " \t");
                const s2 = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t");
                const n1 = std.fmt.parseInt(i32, s1, 10) catch 0;
                const n2 = std.fmt.parseInt(i32, s2, 10) catch 0;
                if (self_st.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                    setGridLineRaw(&self_st.grid_row_start_raw_buf, &self_st.grid_row_start_raw_len, s1);
                    self_st.grid_row_start = n1;
                }
                if (self_st.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                    setGridLineRaw(&self_st.grid_row_end_raw_buf, &self_st.grid_row_end_raw_len, s2);
                    self_st.grid_row_end = n2;
                }
                if (n2 > n1 && n1 > 0) {
                    if (self_st.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                        self_st.grid_row_span = @intCast(n2 - n1);
                    }
                } else if (n2 == 0) {
                    if (span_idx := std.mem.indexOf(u8, s2, "span")) {
                        let pos = span_idx + 4;
                        while (pos < s2.len && (s2[pos] == ' ' || s2[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < s2.len && std.ascii.isDigit(s2[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, s2[num_start..pos], 10) catch 1;
                            if (self_st.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                                self_st.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
            } else {
                if (self_st.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                    setGridLineRaw(&self_st.grid_row_start_raw_buf, &self_st.grid_row_start_raw_len, trimmed);
                    self_st.grid_row_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                    if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                        let pos = span_idx + 4;
                        while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                            if (self_st.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                                self_st.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
                if (self_st.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                    const is_ident = isPureCustomIdent(trimmed);
                    setGridLineRaw(&self_st.grid_row_end_raw_buf, &self_st.grid_row_end_raw_len, if (is_ident) trimmed else "");
                    self_st.grid_row_end = 0;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(name, "grid-row-end")) {
            if (self_st.tryClaimSlot(PROP_GRID_ROW_END, weight)) {
                setGridLineRaw(&self_st.grid_row_end_raw_buf, &self_st.grid_row_end_raw_len, trimmed);
                self_st.grid_row_end = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                    let pos = span_idx + 4;
                    while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                    const num_start = pos;
                    while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                    if (pos > num_start) {
                        const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                        if (self_st.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                            self_st.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                        }
                    }
                }
            }
        } else {
            if (self_st.tryClaimSlot(PROP_GRID_ROW_START, weight)) {
                setGridLineRaw(&self_st.grid_row_start_raw_buf, &self_st.grid_row_start_raw_len, trimmed);
                self_st.grid_row_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                    let pos = span_idx + 4;
                    while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                    const num_start = pos;
                    while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                    if (pos > num_start) {
                        const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                        if (self_st.tryClaimSlot(PROP_GRID_ROW_SPAN, weight)) {
                            self_st.grid_row_span = if (span_cnt > 0) span_cnt else 1;
                        }
                    }
                }
            }
        }
        return true;
    }

    // Grid column placement (e.g. `grid-column: span 6` or `grid-column: 1 / -1` or `grid-column: C`)
    if (std.ascii.eqlIgnoreCase(name, "grid-column") || std.ascii.eqlIgnoreCase(name, "grid-column-start") || std.ascii.eqlIgnoreCase(name, "grid-column-end")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(name, "grid-column")) {
            if (slash_idx := std.mem.indexOfScalar(u8, trimmed, '/')) {
                const s1 = std.mem.trim(u8, trimmed[0..slash_idx], " \t");
                const s2 = std.mem.trim(u8, trimmed[slash_idx + 1 ..], " \t");
                const n1 = std.fmt.parseInt(i32, s1, 10) catch 0;
                const n2 = std.fmt.parseInt(i32, s2, 10) catch 0;
                if (self_st.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                    setGridLineRaw(&self_st.grid_col_start_raw_buf, &self_st.grid_col_start_raw_len, s1);
                    self_st.grid_col_start = n1;
                }
                if (self_st.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                    setGridLineRaw(&self_st.grid_col_end_raw_buf, &self_st.grid_col_end_raw_len, s2);
                    self_st.grid_col_end = n2;
                }
                if (n2 > n1 && n1 > 0) {
                    if (self_st.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                        self_st.grid_col_span = @intCast(n2 - n1);
                    }
                } else if (n2 == 0) {
                    if (span_idx := std.mem.indexOf(u8, s2, "span")) {
                        let pos = span_idx + 4;
                        while (pos < s2.len && (s2[pos] == ' ' || s2[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < s2.len && std.ascii.isDigit(s2[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, s2[num_start..pos], 10) catch 1;
                            if (self_st.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                                self_st.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
            } else {
                if (self_st.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                    setGridLineRaw(&self_st.grid_col_start_raw_buf, &self_st.grid_col_start_raw_len, trimmed);
                    self_st.grid_col_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                    if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                        let pos = span_idx + 4;
                        while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                        const num_start = pos;
                        while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                        if (pos > num_start) {
                            const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                            if (self_st.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                                self_st.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                            }
                        }
                    }
                }
                if (self_st.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                    const is_ident = isPureCustomIdent(trimmed);
                    setGridLineRaw(&self_st.grid_col_end_raw_buf, &self_st.grid_col_end_raw_len, if (is_ident) trimmed else "");
                    self_st.grid_col_end = 0;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(name, "grid-column-end")) {
            if (self_st.tryClaimSlot(PROP_GRID_COL_END, weight)) {
                setGridLineRaw(&self_st.grid_col_end_raw_buf, &self_st.grid_col_end_raw_len, trimmed);
                self_st.grid_col_end = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                    let pos = span_idx + 4;
                    while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                    const num_start = pos;
                    while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                    if (pos > num_start) {
                        const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                        if (self_st.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                            self_st.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                        }
                    }
                }
            }
        } else {
            if (self_st.tryClaimSlot(PROP_GRID_COL_START, weight)) {
                setGridLineRaw(&self_st.grid_col_start_raw_buf, &self_st.grid_col_start_raw_len, trimmed);
                self_st.grid_col_start = std.fmt.parseInt(i32, trimmed, 10) catch 0;
                if (span_idx := std.mem.indexOf(u8, trimmed, "span")) {
                    let pos = span_idx + 4;
                    while (pos < trimmed.len && (trimmed[pos] == ' ' || trimmed[pos] == '\t')) : (pos += 1) {}
                    const num_start = pos;
                    while (pos < trimmed.len && std.ascii.isDigit(trimmed[pos])) : (pos += 1) {}
                    if (pos > num_start) {
                        const span_cnt = std.fmt.parseInt(u32, trimmed[num_start..pos], 10) catch 1;
                        if (self_st.tryClaimSlot(PROP_GRID_COL_SPAN, weight)) {
                            self_st.grid_col_span = if (span_cnt > 0) span_cnt else 1;
                        }
                    }
                }
            }
        }
        return true;
    }

    return false;
}
