// src/css/cascade/apply_effects.cp
// UI, Overflow, Transform, Filter, BorderImage, Mask, Table, Float/Clear, and Animation property handlers.

import { CssColor, CssUnit, CssLength } from "cap:css";
import {
    isCssWideKeyword,
    isCssRevertKeyword,
    hasCssMathOrEnvFunc,
    BorderCollapse,
    CaptionSide,
    TableLayout,
    FloatMode,
    ClearMode,
    cascadeViewportW,
    cascadeViewportH,
    OverflowMode,
    PROP_OPACITY,
    PROP_Z_INDEX,
    PROP_OVERFLOW_X,
    PROP_TRANSFORM,
    PROP_BORDER_COLLAPSE,
    PROP_BORDER_SPACING,
    PROP_CAPTION_SIDE,
    PROP_TABLE_LAYOUT,
    PROP_FLOAT,
    PROP_CLEAR,
    PROP_ACCENT_COLOR,
    PROP_OVERFLOW_Y,
    PROP_CARET_COLOR,
    PROP_OVERFLOW_BLOCK,
    PROP_OVERFLOW_INLINE,
    PROP_ANIMATION_NAME,
    PROP_ANIMATION_DURATION,
    PROP_ANIMATION_DELAY,
    PROP_ANIMATION_TIMING_FUNCTION,
    PROP_ANIMATION_FILL_MODE,
    PROP_FILTER,
    PROP_MASK_IMAGE,
    PROP_MASK_MODE,
    PROP_MASK_POSITION,
    PROP_MASK_SIZE,
    PROP_MASK_REPEAT,
    PROP_MASK_COMPOSITE,
    PROP_MASK_CLIP,
    PROP_BACKDROP_FILTER,
    PROP_EMPTY_CELLS,
    PROP_WORD_SPACING,
    PROP_WILL_CHANGE,
    PROP_MIX_BLEND_MODE,
    PROP_COLOR_INTERPOLATION_FILTERS,
    PROP_FLOOD_COLOR,
    PROP_FLOOD_OPACITY,
    PROP_LIGHTING_COLOR,
    PROP_BORDER_IMAGE_SOURCE,
    PROP_BORDER_IMAGE_SLICE,
    PROP_BORDER_IMAGE_WIDTH,
    PROP_BORDER_IMAGE_OUTSET,
    PROP_BORDER_IMAGE_REPEAT,
    PROP_TRANSFORM_ORIGIN,
    BgRepeatMode,
    MaskImageKind,
    MaskMode,
    CssMaskComposite,
    MaskClip,
    parseCssMaskCompositeSingle,
    parseMaskClipSingle,
    splitTopLevelCssCommas,
    MaskPosAxis,
    FilterChain,
    nextCssValueToken,
} from "./types.cp";
import {
    LengthPercentageOrAuto,
    parseCssTimeSeconds,
    isAnimationKeywordOrNumber,
    isAnimationTimingFuncToken,
    parseMaskMode,
    parseMaskPosOffset,
    parseMaskPosition,
    parseFilterChain,
    parseWillChangeBackdropRoot,
    extractFirstCssUrl,
    extractFirstCssGradient,
    parseCssFilterImage,
    parseTransformOriginToken,
} from "./values.cp";
import { BgGradient, findClipClosingParen } from "./shapes_grad.cp";

pub fn applyEffectsProperty(self_st: *auto, name: []const u8, val: []const u8, weight: u64, root_font_px: f32): bool {
    if (std.ascii.eqlIgnoreCase(name, "accent-color")) {
        const av = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(av, "auto")) {
            if (self_st.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                self_st.has_accent_color = false;
                self_st.accent_color = CssColor.rgba(0, 0, 0, 0);
            }
        } else if (std.ascii.eqlIgnoreCase(av, "currentcolor")) {
            if (self_st.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                self_st.has_accent_color = true;
                self_st.accent_color = self_st.color;
            }
        } else if (c := CssColor.parse(av)) {
            if (self_st.tryClaimSlot(PROP_ACCENT_COLOR, weight)) {
                self_st.has_accent_color = true;
                self_st.accent_color = c;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "caret-color")) {
        const cv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(cv, "auto")) {
            if (self_st.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                self_st.has_caret_color = false;
                self_st.caret_color = CssColor.rgba(0, 0, 0, 0);
            }
        } else if (std.ascii.eqlIgnoreCase(cv, "currentcolor")) {
            if (self_st.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                self_st.has_caret_color = true;
                self_st.caret_color = self_st.color;
            }
        } else if (c := CssColor.parse(cv)) {
            if (self_st.tryClaimSlot(PROP_CARET_COLOR, weight)) {
                self_st.has_caret_color = true;
                self_st.caret_color = c;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "opacity")) {
        const op = std.fmt.parseFloat(f32, std.mem.trim(u8, val, " \t")) catch 1.0;
        if (self_st.tryClaimSlot(PROP_OPACITY, weight)) self_st.opacity = op;
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "z-index")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_Z_INDEX, weight)) self_st.z_index_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "auto") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_Z_INDEX, weight)) {
                self_st.z_index_needs_js = false;
                self_st.z_index = 0;
                self_st.has_z_index = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_Z_INDEX, weight)) {
                self_st.z_index_needs_js = false;
                self_st.z_index = self_st.parent_z_index;
                self_st.has_z_index = self_st.parent_has_z_index;
            }
            return true;
        }
        if (z := std.fmt.parseInt(i32, tv, 10) catch null) {
            if (self_st.tryClaimSlot(PROP_Z_INDEX, weight)) {
                self_st.z_index_needs_js = false;
                self_st.z_index = z;
                self_st.has_z_index = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow-block")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssWideKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_BLOCK, weight)) self_st.overflow_logical_needs_js = true;
            return true;
        }
        if (m := OverflowMode.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_BLOCK, weight)) {
                self_st.overflow_logical_needs_js = false;
                self_st.overflow_block_val = m;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow-inline")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssWideKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_INLINE, weight)) self_st.overflow_logical_needs_js = true;
            return true;
        }
        if (m := OverflowMode.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_INLINE, weight)) {
                self_st.overflow_logical_needs_js = false;
                self_st.overflow_inline_val = m;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow")) {
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        if (t1 := it.next()) {
            if (m1 := OverflowMode.parse(t1)) {
                let m2 = m1;
                if (t2 := it.next()) {
                    if (parsed2 := OverflowMode.parse(t2)) {
                        m2 = parsed2;
                    }
                }
                if (self_st.tryClaimSlot(PROP_OVERFLOW_X, weight)) self_st.overflow_x = m1;
                if (self_st.tryClaimSlot(PROP_OVERFLOW_Y, weight)) self_st.overflow_y = m2;
                self_st.syncOverflowVisible();
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow-x")) {
        if (m := OverflowMode.parse(val)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_X, weight)) {
                self_st.overflow_x = m;
                self_st.syncOverflowVisible();
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow-y")) {
        if (m := OverflowMode.parse(val)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_Y, weight)) {
                self_st.overflow_y = m;
                self_st.syncOverflowVisible();
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "transform") || std.ascii.eqlIgnoreCase(name, "-webkit-transform")) {
        if (self_st.tryClaimSlot(PROP_TRANSFORM, weight)) {
            self_st.parseTransform(val);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "transform-origin") || std.ascii.eqlIgnoreCase(name, "-webkit-transform-origin")) {
        if (self_st.tryClaimSlot(PROP_TRANSFORM_ORIGIN, weight)) {
            self_st.parseTransformOrigin(val);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "filter")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_FILTER, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.has_filter_effect = self_st.parent_has_filter_effect;
                self_st.filter_chain = self_st.parent_filter_chain;
            } else if (std.ascii.eqlIgnoreCase(tv, "none")
                || std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.has_filter_effect = false;
                self_st.filter_chain = FilterChain{};
            } else {
                self_st.has_filter_effect = true;
                self_st.filter_chain = parseFilterChain(tv);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "backdrop-filter")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_BACKDROP_FILTER, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.has_backdrop_filter = self_st.parent_has_backdrop_filter;
                self_st.backdrop_filter_chain = self_st.parent_backdrop_filter_chain;
            } else if (std.ascii.eqlIgnoreCase(tv, "none")
                || std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.has_backdrop_filter = false;
                self_st.backdrop_filter_chain = FilterChain{};
            } else {
                self_st.has_backdrop_filter = true;
                self_st.backdrop_filter_chain = parseFilterChain(tv);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "color-interpolation-filters")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_COLOR_INTERPOLATION_FILTERS, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                self_st.color_interpolation_filters = self_st.parent_color_interpolation_filters;
            } else if (std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer")
                || std.ascii.eqlIgnoreCase(tv, "linearrgb"))
            {
                self_st.color_interpolation_filters = 0;
            } else if (std.ascii.eqlIgnoreCase(tv, "srgb")) {
                self_st.color_interpolation_filters = 1;
            } else if (std.ascii.eqlIgnoreCase(tv, "auto")) {
                self_st.color_interpolation_filters = 2;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flood-color")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_FLOOD_COLOR, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.flood_color = self_st.parent_flood_color;
            } else if (std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.flood_color = CssColor.rgb(0, 0, 0);
            } else if (std.ascii.eqlIgnoreCase(tv, "currentcolor")) {
                self_st.flood_color = self_st.color;
            } else if (c := CssColor.parse(tv)) {
                self_st.flood_color = c;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "flood-opacity")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_FLOOD_OPACITY, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.flood_opacity = self_st.parent_flood_opacity;
            } else if (std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.flood_opacity = 1.0;
            } else if (tv[tv.len - 1] == '%') {
                if (pv := std.fmt.parseFloat(f32, tv[0 .. tv.len - 1]) catch null) {
                    if (std.math.isFinite(pv)) {
                        self_st.flood_opacity = std.math.clamp(pv / 100.0, 0.0, 1.0);
                    }
                }
            } else if (fv := std.fmt.parseFloat(f32, tv) catch null) {
                if (std.math.isFinite(fv)) {
                    self_st.flood_opacity = std.math.clamp(fv, 0.0, 1.0);
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "lighting-color")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_LIGHTING_COLOR, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.lighting_color = self_st.parent_lighting_color;
            } else if (std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.lighting_color = CssColor.rgb(255, 255, 255);
            } else if (std.ascii.eqlIgnoreCase(tv, "currentcolor")) {
                self_st.lighting_color = self_st.color;
            } else if (c := CssColor.parse(tv)) {
                self_st.lighting_color = c;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-image-source")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_BORDER_IMAGE_SOURCE, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "none")
                || std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset")
                || std.ascii.eqlIgnoreCase(tv, "revert")
                || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
            {
                self_st.border_image_source_url = "";
                self_st.border_image_filter_chain = FilterChain{};
                self_st.border_image_gradient = BgGradient{};
                self_st.has_border_image_gradient = false;
            } else if (fi := parseCssFilterImage(tv)) {
                self_st.border_image_filter_chain = fi.chain;
                if (u := extractFirstCssUrl(fi.image_str)) {
                    self_st.border_image_source_url = u;
                    self_st.border_image_gradient = BgGradient{};
                    self_st.has_border_image_gradient = false;
                } else if (gs := extractFirstCssGradient(fi.image_str)) {
                    if (bg := BgGradient.parse(gs)) {
                        self_st.border_image_gradient = bg;
                        self_st.has_border_image_gradient = true;
                        self_st.border_image_source_url = "";
                    }
                }
            } else if (u := extractFirstCssUrl(tv)) {
                self_st.border_image_source_url = u;
                self_st.border_image_filter_chain = FilterChain{};
                self_st.border_image_gradient = BgGradient{};
                self_st.has_border_image_gradient = false;
            } else if (gs := extractFirstCssGradient(tv)) {
                if (bg := BgGradient.parse(gs)) {
                    self_st.border_image_gradient = bg;
                    self_st.has_border_image_gradient = true;
                    self_st.border_image_source_url = "";
                    self_st.border_image_filter_chain = FilterChain{};
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-image")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len == 0) return true;
        if (std.ascii.eqlIgnoreCase(tv, "none")
            || std.ascii.eqlIgnoreCase(tv, "initial")
            || std.ascii.eqlIgnoreCase(tv, "unset")
            || std.ascii.eqlIgnoreCase(tv, "revert")
            || std.ascii.eqlIgnoreCase(tv, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_SOURCE, weight)) {
                self_st.border_image_source_url = "";
                self_st.border_image_filter_chain = FilterChain{};
                self_st.border_image_gradient = BgGradient{};
                self_st.has_border_image_gradient = false;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_SLICE, weight)) {
                self_st.border_image_slice = [@as(f32, 100.0); 4];
                self_st.border_image_slice_is_pct = [true; 4];
                self_st.border_image_slice_fill = false;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_WIDTH, weight)) {
                self_st.border_image_width = [@as(f32, 1.0); 4];
                self_st.border_image_width_kind = [@as(u8, 1); 4];
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_OUTSET, weight)) {
                self_st.border_image_outset = [@as(f32, 0.0); 4];
                self_st.border_image_outset_is_px = [false; 4];
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_REPEAT, weight)) {
                self_st.border_image_repeat_x = 0;
                self_st.border_image_repeat_y = 0;
            }
            return true;
        }
        let slash_parts: [3][]const u8 = [""; 3];
        let slash_n: usize = 0;
        let sp_start: usize = 0;
        let pdepth: usize = 0;
        let si_idx: usize = 0;
        while (si_idx <= tv.len) : (si_idx += 1) {
            const is_end = (si_idx == tv.len);
            const ch: u8 = if (is_end) 0 else tv[si_idx];
            if (!is_end && ch == '(') {
                pdepth += 1;
            } else if (!is_end && ch == ')') {
                if (pdepth > 0) pdepth -= 1;
            } else if (is_end || (ch == '/' && pdepth == 0)) {
                if (slash_n < 3) {
                    slash_parts[slash_n] = std.mem.trim(u8, tv[sp_start..si_idx], " \t\r\n");
                    slash_n += 1;
                }
                sp_start = si_idx + 1;
            }
        }
        if (slash_n > 0 && slash_parts[0].len > 0) {
            let found_url: []const u8 = "";
            let found_flt = FilterChain{};
            let found_grad = BgGradient{};
            let has_grad = false;
            let has_src = false;
            let slice_vals: [4]f32 = [100.0; 4];
            let slice_pcts: [4]bool = [true; 4];
            let slice_cnt: usize = 0;
            let slice_fill = false;
            let rep_vals: [2]u8 = [0; 2];
            let rep_cnt: usize = 0;
            let tok_pos: usize = 0;
            while (tok := nextCssValueToken(slash_parts[0], &tok_pos)) {
                if (tok.len == 0) continue;
                if (!has_src) {
                    if (fi := parseCssFilterImage(tok)) {
                        found_flt = fi.chain;
                        if (u := extractFirstCssUrl(fi.image_str)) {
                            found_url = u;
                            has_src = true;
                        } else if (gs := extractFirstCssGradient(fi.image_str)) {
                            if (bg := BgGradient.parse(gs)) {
                                found_grad = bg;
                                has_grad = true;
                                has_src = true;
                            }
                        }
                        continue;
                    }
                    if (u := extractFirstCssUrl(tok)) {
                        found_url = u;
                        has_src = true;
                        continue;
                    }
                    if (gs := extractFirstCssGradient(tok)) {
                        if (bg := BgGradient.parse(gs)) {
                            found_grad = bg;
                            has_grad = true;
                            has_src = true;
                            continue;
                        }
                    }
                }
                if (std.ascii.eqlIgnoreCase(tok, "fill")) {
                    slice_fill = true;
                    continue;
                }
                const rk: u8? = if (std.ascii.eqlIgnoreCase(tok, "stretch")) @as(u8, 0)
                    else if (std.ascii.eqlIgnoreCase(tok, "repeat")) @as(u8, 1)
                    else if (std.ascii.eqlIgnoreCase(tok, "round")) @as(u8, 2)
                    else if (std.ascii.eqlIgnoreCase(tok, "space")) @as(u8, 3)
                    else null;
                if (rkv := rk) {
                    if (rep_cnt < 2) {
                        rep_vals[rep_cnt] = rkv;
                        rep_cnt += 1;
                    }
                    continue;
                }
                if (slice_cnt < 4) {
                    if (tok[tok.len - 1] == '%') {
                        if (pv := std.fmt.parseFloat(f32, tok[0 .. tok.len - 1]) catch null) {
                            slice_vals[slice_cnt] = pv;
                            slice_pcts[slice_cnt] = true;
                            slice_cnt += 1;
                        }
                    } else if (nv := std.fmt.parseFloat(f32, tok) catch null) {
                        slice_vals[slice_cnt] = nv;
                        slice_pcts[slice_cnt] = false;
                        slice_cnt += 1;
                    }
                }
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_SOURCE, weight)) {
                self_st.border_image_source_url = found_url;
                self_st.border_image_filter_chain = found_flt;
                self_st.border_image_gradient = found_grad;
                self_st.has_border_image_gradient = has_grad;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_SLICE, weight)) {
                self_st.border_image_slice_fill = slice_fill;
                if (slice_cnt == 1) {
                    self_st.border_image_slice = [slice_vals[0]; 4];
                    self_st.border_image_slice_is_pct = [slice_pcts[0]; 4];
                } else if (slice_cnt == 2) {
                    const sv2: [4]f32 = [slice_vals[0], slice_vals[1], slice_vals[0], slice_vals[1]];
                    const sp2: [4]bool = [slice_pcts[0], slice_pcts[1], slice_pcts[0], slice_pcts[1]];
                    self_st.border_image_slice = sv2;
                    self_st.border_image_slice_is_pct = sp2;
                } else if (slice_cnt == 3) {
                    const sv3: [4]f32 = [slice_vals[0], slice_vals[1], slice_vals[2], slice_vals[1]];
                    const sp3: [4]bool = [slice_pcts[0], slice_pcts[1], slice_pcts[2], slice_pcts[1]];
                    self_st.border_image_slice = sv3;
                    self_st.border_image_slice_is_pct = sp3;
                } else if (slice_cnt == 4) {
                    self_st.border_image_slice = slice_vals;
                    self_st.border_image_slice_is_pct = slice_pcts;
                } else {
                    self_st.border_image_slice = [@as(f32, 100.0); 4];
                    self_st.border_image_slice_is_pct = [true; 4];
                }
            }
            if (slash_n >= 2 && slash_parts[1].len > 0 && self_st.tryClaimSlot(PROP_BORDER_IMAGE_WIDTH, weight)) {
                let w_vals: [4]f32 = [1.0; 4];
                let w_kinds: [4]u8 = [1; 4];
                let w_cnt: usize = 0;
                let w_pos: usize = 0;
                while (wt := nextCssValueToken(slash_parts[1], &w_pos)) {
                    if (wt.len == 0) continue;
                    const rk: u8? = if (std.ascii.eqlIgnoreCase(wt, "stretch")) @as(u8, 0)
                        else if (std.ascii.eqlIgnoreCase(wt, "repeat")) @as(u8, 1)
                        else if (std.ascii.eqlIgnoreCase(wt, "round")) @as(u8, 2)
                        else if (std.ascii.eqlIgnoreCase(wt, "space")) @as(u8, 3)
                        else null;
                    if (rkv := rk) {
                        if (rep_cnt < 2) { rep_vals[rep_cnt] = rkv; rep_cnt += 1; }
                        continue;
                    }
                    if (w_cnt >= 4) continue;
                    if (std.ascii.eqlIgnoreCase(wt, "auto")) {
                        w_vals[w_cnt] = 0.0;
                        w_kinds[w_cnt] = 0;
                        w_cnt += 1;
                    } else if (wt[wt.len - 1] == '%') {
                        if (pv := std.fmt.parseFloat(f32, wt[0 .. wt.len - 1]) catch null) {
                            w_vals[w_cnt] = pv;
                            w_kinds[w_cnt] = 3;
                            w_cnt += 1;
                        }
                    } else if (len_v := CssLength.parse(wt)) {
                        w_vals[w_cnt] = @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                        w_kinds[w_cnt] = if (len_v.unit == CssUnit.Unitless) 1 else 2;
                        w_cnt += 1;
                    }
                }
                if (w_cnt == 1) {
                    self_st.border_image_width = [w_vals[0]; 4];
                    self_st.border_image_width_kind = [w_kinds[0]; 4];
                } else if (w_cnt == 2) {
                    const wv2: [4]f32 = [w_vals[0], w_vals[1], w_vals[0], w_vals[1]];
                    const wk2: [4]u8 = [w_kinds[0], w_kinds[1], w_kinds[0], w_kinds[1]];
                    self_st.border_image_width = wv2;
                    self_st.border_image_width_kind = wk2;
                } else if (w_cnt == 3) {
                    const wv3: [4]f32 = [w_vals[0], w_vals[1], w_vals[2], w_vals[1]];
                    const wk3: [4]u8 = [w_kinds[0], w_kinds[1], w_kinds[2], w_kinds[1]];
                    self_st.border_image_width = wv3;
                    self_st.border_image_width_kind = wk3;
                } else if (w_cnt == 4) {
                    self_st.border_image_width = w_vals;
                    self_st.border_image_width_kind = w_kinds;
                }
            }
            if (slash_n == 3 && slash_parts[2].len > 0 && self_st.tryClaimSlot(PROP_BORDER_IMAGE_OUTSET, weight)) {
                let o_vals: [4]f32 = [0.0; 4];
                let o_px: [4]bool = [false; 4];
                let o_cnt: usize = 0;
                let o_pos: usize = 0;
                while (ot := nextCssValueToken(slash_parts[2], &o_pos)) {
                    if (ot.len == 0) continue;
                    const rk: u8? = if (std.ascii.eqlIgnoreCase(ot, "stretch")) @as(u8, 0)
                        else if (std.ascii.eqlIgnoreCase(ot, "repeat")) @as(u8, 1)
                        else if (std.ascii.eqlIgnoreCase(ot, "round")) @as(u8, 2)
                        else if (std.ascii.eqlIgnoreCase(ot, "space")) @as(u8, 3)
                        else null;
                    if (rkv := rk) {
                        if (rep_cnt < 2) { rep_vals[rep_cnt] = rkv; rep_cnt += 1; }
                        continue;
                    }
                    if (o_cnt >= 4) continue;
                    if (len_v := CssLength.parse(ot)) {
                        o_vals[o_cnt] = @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                        o_px[o_cnt] = (len_v.unit != CssUnit.Unitless);
                        o_cnt += 1;
                    }
                }
                if (o_cnt == 1) {
                    self_st.border_image_outset = [o_vals[0]; 4];
                    self_st.border_image_outset_is_px = [o_px[0]; 4];
                } else if (o_cnt == 2) {
                    const ov2: [4]f32 = [o_vals[0], o_vals[1], o_vals[0], o_vals[1]];
                    const op2: [4]bool = [o_px[0], o_px[1], o_px[0], o_px[1]];
                    self_st.border_image_outset = ov2;
                    self_st.border_image_outset_is_px = op2;
                } else if (o_cnt == 3) {
                    const ov3: [4]f32 = [o_vals[0], o_vals[1], o_vals[2], o_vals[1]];
                    const op3: [4]bool = [o_px[0], o_px[1], o_px[2], o_px[1]];
                    self_st.border_image_outset = ov3;
                    self_st.border_image_outset_is_px = op3;
                } else if (o_cnt == 4) {
                    self_st.border_image_outset = o_vals;
                    self_st.border_image_outset_is_px = o_px;
                }
            }
            if (self_st.tryClaimSlot(PROP_BORDER_IMAGE_REPEAT, weight)) {
                if (rep_cnt == 1) {
                    self_st.border_image_repeat_x = rep_vals[0];
                    self_st.border_image_repeat_y = rep_vals[0];
                } else if (rep_cnt == 2) {
                    self_st.border_image_repeat_x = rep_vals[0];
                    self_st.border_image_repeat_y = rep_vals[1];
                } else {
                    self_st.border_image_repeat_x = 0;
                    self_st.border_image_repeat_y = 0;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "will-change")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_WILL_CHANGE, weight)) {
            self_st.will_change_backdrop_root = parseWillChangeBackdropRoot(tv);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mix-blend-mode")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MIX_BLEND_MODE, weight)) {
            self_st.has_mix_blend_mode = !std.ascii.eqlIgnoreCase(tv, "normal")
                && !std.ascii.eqlIgnoreCase(tv, "initial")
                && !std.ascii.eqlIgnoreCase(tv, "unset")
                && !std.ascii.eqlIgnoreCase(tv, "revert");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-image")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-image")
        || std.ascii.eqlIgnoreCase(name, "mask")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask"))
    {
        const is_shorthand = std.ascii.eqlIgnoreCase(name, "mask") || std.ascii.eqlIgnoreCase(name, "-webkit-mask");
        const tv = std.mem.trim(u8, val, " \t\r\n");
        let layers: [4][]const u8 = [""; 4];
        const layer_n = if (tv.len > 0) splitTopLevelCssCommas(tv, &layers) else 0;
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_IMAGE, weight)) {
            self_st.mask_extra_count = 0;
            self_st.mask_extra_kinds = [MaskImageKind.None; 3];
            self_st.mask_extra_urls = [""; 3];
            self_st.mask_extra_grads = [BgGradient{}; 3];
            self_st.mask_extra_filters = [FilterChain{}; 3];
            if (std.ascii.eqlIgnoreCase(tv, "none")
                || std.ascii.eqlIgnoreCase(tv, "initial")
                || std.ascii.eqlIgnoreCase(tv, "unset"))
            {
                self_st.mask_image_kind = MaskImageKind.None;
                self_st.mask_gradient = BgGradient{};
                self_st.mask_image_url = "";
                self_st.mask_filter_chain = FilterChain{};
            } else {
                let li: usize = 0;
                let valid_n: usize = 0;
                while (li < layer_n) : (li += 1) {
                    const lstr = layers[li];
                    let l_kind = MaskImageKind.None;
                    let l_url: []const u8 = "";
                    let l_grad = BgGradient{};
                    let l_filter = FilterChain{};
                    if (fi := parseCssFilterImage(lstr)) {
                        l_filter = fi.chain;
                        if (u := extractFirstCssUrl(fi.image_str)) {
                            l_kind = MaskImageKind.Url;
                            l_url = u;
                        } else if (gs := extractFirstCssGradient(fi.image_str)) {
                            if (mg := BgGradient.parse(gs)) {
                                l_kind = MaskImageKind.Gradient;
                                l_grad = mg;
                            }
                        }
                    } else if (u := extractFirstCssUrl(lstr)) {
                        l_kind = MaskImageKind.Url;
                        l_url = u;
                    } else if (gs := extractFirstCssGradient(lstr)) {
                        if (mg := BgGradient.parse(gs)) {
                            l_kind = MaskImageKind.Gradient;
                            l_grad = mg;
                        }
                    }
                    if (l_kind != MaskImageKind.None) {
                        if (valid_n == 0) {
                            self_st.mask_image_kind = l_kind;
                            self_st.mask_image_url = l_url;
                            self_st.mask_gradient = l_grad;
                            self_st.mask_filter_chain = l_filter;
                        } else if (valid_n <= 3) {
                            const ei = valid_n - 1;
                            self_st.mask_extra_kinds[ei] = l_kind;
                            self_st.mask_extra_urls[ei] = l_url;
                            self_st.mask_extra_grads[ei] = l_grad;
                            self_st.mask_extra_filters[ei] = l_filter;
                            self_st.mask_extra_count = @as(u8, @intCast(valid_n));
                        }
                        valid_n += 1;
                    }
                }
                if (valid_n == 0) {
                    self_st.mask_image_kind = MaskImageKind.None;
                    self_st.mask_gradient = BgGradient{};
                    self_st.mask_image_url = "";
                    self_st.mask_filter_chain = FilterChain{};
                }
            }
        }
        if (is_shorthand && layer_n > 0) {
            let any_sh_comp = false;
            let any_sh_clip = false;
            let sh_comps: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
            let sh_clips: [4]MaskClip = [MaskClip.BorderBox; 4];
            let sh_rep_x: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
            let sh_rep_y: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
            let any_sh_rep = false;
            let sh_pos_x: [4]MaskPosAxis = [MaskPosAxis{}; 4];
            let sh_pos_y: [4]MaskPosAxis = [MaskPosAxis{}; 4];
            let any_sh_pos = false;
            let sh_sw_kind: u8 = 0;
            let sh_sw_val: f32 = 0.0;
            let sh_sh_kind: u8 = 0;
            let sh_sh_val: f32 = 0.0;
            let any_sh_size = false;
            let sh_mode: MaskMode = MaskMode.MatchSource;
            let any_sh_mode = false;

            let li: usize = 0;
            while (li < layer_n) : (li += 1) {
                const layer = layers[li];
                let pos_toks: [4][]const u8 = [""; 4];
                let pos_n: usize = 0;
                let size_toks: [2][]const u8 = [""; 2];
                let size_n: usize = 0;
                let after_slash = false;
                let sh_rx: BgRepeatMode? = null;
                let sh_ry: BgRepeatMode? = null;
                let paren_depth: usize = 0;
                let pos: usize = 0;
                while (pos < layer.len) {
                    while (pos < layer.len && (layer[pos] == ' ' || layer[pos] == '\t' || layer[pos] == '\r' || layer[pos] == '\n')) : (pos += 1) {}
                    if (pos >= layer.len) break;
                    if (paren_depth == 0 && layer[pos] == '/') {
                        after_slash = true;
                        pos += 1;
                        continue;
                    }
                    const start = pos;
                    while (pos < layer.len) : (pos += 1) {
                        const ch = layer[pos];
                        if (ch == '(') {
                            paren_depth += 1;
                        } else if (ch == ')') {
                            if (paren_depth > 0) paren_depth -= 1;
                        } else if (paren_depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '/')) {
                            break;
                        }
                    }
                    const tok = layer[start..pos];
                    if (std.mem.indexOfScalar(u8, tok, '(') != null) {
                        after_slash = false;
                        continue;
                    }
                    if (after_slash) {
                        if (size_n < 2 && (std.ascii.eqlIgnoreCase(tok, "contain")
                            || std.ascii.eqlIgnoreCase(tok, "cover")
                            || std.ascii.eqlIgnoreCase(tok, "auto")
                            || parseMaskPosOffset(tok) != null))
                        {
                            size_toks[size_n] = tok;
                            size_n += 1;
                            if (std.ascii.eqlIgnoreCase(tok, "contain")
                                || std.ascii.eqlIgnoreCase(tok, "cover")
                                || size_n >= 2)
                            {
                                after_slash = false;
                            }
                            continue;
                        }
                        after_slash = false;
                    }
                    if (mm := parseMaskMode(tok)) {
                        if (li == 0 || !any_sh_mode) {
                            sh_mode = mm;
                            any_sh_mode = true;
                        }
                    } else if (mc := parseCssMaskCompositeSingle(tok)) {
                        sh_comps[li] = mc;
                        any_sh_comp = true;
                    } else if (mclip := parseMaskClipSingle(tok)) {
                        sh_clips[li] = mclip;
                        any_sh_clip = true;
                    } else if (std.ascii.eqlIgnoreCase(tok, "repeat-x")) {
                        sh_rx = BgRepeatMode.Repeat;
                        sh_ry = BgRepeatMode.NoRepeat;
                    } else if (std.ascii.eqlIgnoreCase(tok, "repeat-y")) {
                        sh_rx = BgRepeatMode.NoRepeat;
                        sh_ry = BgRepeatMode.Repeat;
                    } else if (rm := BgRepeatMode.parseSingle(tok)) {
                        if (sh_rx == null) {
                            sh_rx = rm;
                            sh_ry = rm;
                        } else {
                            sh_ry = rm;
                        }
                    } else if (std.ascii.eqlIgnoreCase(tok, "left")
                        || std.ascii.eqlIgnoreCase(tok, "right")
                        || std.ascii.eqlIgnoreCase(tok, "top")
                        || std.ascii.eqlIgnoreCase(tok, "bottom")
                        || std.ascii.eqlIgnoreCase(tok, "center")
                        || parseMaskPosOffset(tok) != null)
                    {
                        if (pos_n < 4) {
                            pos_toks[pos_n] = tok;
                            pos_n += 1;
                        }
                    }
                }
                if (size_n > 0 && (li == 0 || !any_sh_size)) {
                    sh_sw_kind = 0;
                    sh_sw_val = 0.0;
                    sh_sh_kind = 0;
                    sh_sh_val = 0.0;
                    const t1 = size_toks[0];
                    if (std.ascii.eqlIgnoreCase(t1, "contain")) {
                        sh_sw_kind = 3;
                        sh_sh_kind = 0;
                    } else if (std.ascii.eqlIgnoreCase(t1, "cover")) {
                        sh_sw_kind = 4;
                        sh_sh_kind = 0;
                    } else {
                        if (!std.ascii.eqlIgnoreCase(t1, "auto")) {
                            if (off1 := parseMaskPosOffset(t1)) {
                                sh_sw_kind = if (off1.is_percent) 2 else 1;
                                sh_sw_val = off1.value;
                            }
                        }
                        if (size_n >= 2 && !std.ascii.eqlIgnoreCase(size_toks[1], "auto")) {
                            if (off2 := parseMaskPosOffset(size_toks[1])) {
                                sh_sh_kind = if (off2.is_percent) 2 else 1;
                                sh_sh_val = off2.value;
                            }
                        }
                    }
                    any_sh_size = true;
                }
                if (rx := sh_rx) {
                    sh_rep_x[li] = rx;
                    sh_rep_y[li] = sh_ry ?? rx;
                    any_sh_rep = true;
                }
                if (pos_n > 0) {
                    let ax_x = MaskPosAxis{};
                    let ax_y = MaskPosAxis{};
                    let has_x = false;
                    let has_y = false;
                    let pi: usize = 0;
                    while (pi < pos_n) : (pi += 1) {
                        const pt = pos_toks[pi];
                        if (std.ascii.eqlIgnoreCase(pt, "left")) {
                            ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
                            has_x = true;
                            if (pi + 1 < pos_n) {
                                if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                    ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                    pi += 1;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(pt, "right")) {
                            ax_x = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
                            has_x = true;
                            if (pi + 1 < pos_n) {
                                if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                    ax_x = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                                    pi += 1;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(pt, "top")) {
                            ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
                            has_y = true;
                            if (pi + 1 < pos_n) {
                                if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                    ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                    pi += 1;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(pt, "bottom")) {
                            ax_y = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
                            has_y = true;
                            if (pi + 1 < pos_n) {
                                if (off := parseMaskPosOffset(pos_toks[pi + 1])) {
                                    ax_y = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                                    pi += 1;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(pt, "center")) {
                            if (pi == 0 && pos_n == 1) {
                                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                has_x = true;
                                has_y = true;
                            } else if (pi == 0) {
                                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                has_x = true;
                            } else {
                                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                                has_y = true;
                            }
                        } else if (off := parseMaskPosOffset(pt)) {
                            if (pi == 0) {
                                ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                has_x = true;
                            } else {
                                ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                                has_y = true;
                            }
                        }
                    }
                    if (has_x && !has_y) {
                        ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                    } else if (!has_x && has_y) {
                        ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                    }
                    sh_pos_x[li] = ax_x;
                    sh_pos_y[li] = ax_y;
                    any_sh_pos = true;
                }
            }
            if (any_sh_comp) {
                if (self_st.tryClaimSlot(PROP_MASK_COMPOSITE, weight)) {
                    self_st.mask_composites = sh_comps;
                    self_st.mask_composite_count = @as(u8, @intCast(layer_n));
                }
            }
            if (any_sh_clip) {
                if (self_st.tryClaimSlot(PROP_MASK_CLIP, weight)) {
                    self_st.mask_clips = sh_clips;
                    self_st.mask_clip_count = @as(u8, @intCast(layer_n));
                }
            }
            if (any_sh_rep) {
                if (self_st.tryClaimSlot(PROP_MASK_REPEAT, weight)) {
                    self_st.mask_repeat_x = sh_rep_x[0];
                    self_st.mask_repeat_y = sh_rep_y[0];
                    self_st.mask_repeat_x_list = sh_rep_x;
                    self_st.mask_repeat_y_list = sh_rep_y;
                    self_st.mask_repeat_count = @as(u8, @intCast(layer_n));
                }
            }
            if (any_sh_pos) {
                if (self_st.tryClaimSlot(PROP_MASK_POSITION, weight)) {
                    self_st.mask_pos_x = sh_pos_x[0];
                    self_st.mask_pos_y = sh_pos_y[0];
                    self_st.mask_pos_x_list = sh_pos_x;
                    self_st.mask_pos_y_list = sh_pos_y;
                    self_st.mask_pos_count = @as(u8, @intCast(layer_n));
                }
            }
            if (any_sh_size) {
                if (self_st.tryClaimSlot(PROP_MASK_SIZE, weight)) {
                    self_st.mask_size_w_kind = sh_sw_kind;
                    self_st.mask_size_w_val = sh_sw_val;
                    self_st.mask_size_h_kind = sh_sh_kind;
                    self_st.mask_size_h_val = sh_sh_val;
                }
            }
            if (any_sh_mode) {
                if (self_st.tryClaimSlot(PROP_MASK_MODE, weight)) {
                    self_st.mask_mode = sh_mode;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-composite")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-composite"))
    {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_COMPOSITE, weight)) {
            let parts: [4][]const u8 = [""; 4];
            const pn = splitTopLevelCssCommas(tv, &parts);
            let out_c: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
            let out_n: usize = 0;
            let pi: usize = 0;
            while (pi < pn) : (pi += 1) {
                if (mc := parseCssMaskCompositeSingle(parts[pi])) {
                    out_c[out_n] = mc;
                    out_n += 1;
                }
            }
            if (out_n > 0) {
                self_st.mask_composites = out_c;
                self_st.mask_composite_count = @as(u8, @intCast(out_n));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-clip")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-clip"))
    {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_CLIP, weight)) {
            let parts: [4][]const u8 = [""; 4];
            const pn = splitTopLevelCssCommas(tv, &parts);
            let out_cl: [4]MaskClip = [MaskClip.BorderBox; 4];
            let out_n: usize = 0;
            let pi: usize = 0;
            while (pi < pn) : (pi += 1) {
                if (mclip := parseMaskClipSingle(parts[pi])) {
                    out_cl[out_n] = mclip;
                    out_n += 1;
                }
            }
            if (out_n > 0) {
                self_st.mask_clips = out_cl;
                self_st.mask_clip_count = @as(u8, @intCast(out_n));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-mode")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-mode"))
    {
        if (mm := parseMaskMode(val)) {
            if (self_st.tryClaimSlot(PROP_MASK_MODE, weight)) {
                self_st.mask_mode = mm;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-position")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-position"))
    {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_POSITION, weight)) {
            let parts: [4][]const u8 = [""; 4];
            const pn = splitTopLevelCssCommas(tv, &parts);
            let px_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
            let py_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
            let pi: usize = 0;
            while (pi < pn) : (pi += 1) {
                const pair = parseMaskPosition(parts[pi]);
                px_list[pi] = pair.x;
                py_list[pi] = pair.y;
            }
            if (pn > 0) {
                self_st.mask_pos_x = px_list[0];
                self_st.mask_pos_y = py_list[0];
                self_st.mask_pos_x_list = px_list;
                self_st.mask_pos_y_list = py_list;
                self_st.mask_pos_count = @as(u8, @intCast(pn));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-size")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-size"))
    {
        let tv = std.mem.trim(u8, val, " \t\r\n");
        if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
            tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
        }
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_SIZE, weight)) {
            self_st.mask_size_w_kind = 0;
            self_st.mask_size_w_val = 0.0;
            self_st.mask_size_h_kind = 0;
            self_st.mask_size_h_val = 0.0;
            let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
            if (t1 := it.next()) {
                if (std.ascii.eqlIgnoreCase(t1, "contain")) {
                    self_st.mask_size_w_kind = 3;
                    self_st.mask_size_h_kind = 0;
                } else if (std.ascii.eqlIgnoreCase(t1, "cover")) {
                    self_st.mask_size_w_kind = 4;
                    self_st.mask_size_h_kind = 0;
                } else {
                    if (!std.ascii.eqlIgnoreCase(t1, "auto")) {
                        if (off1 := parseMaskPosOffset(t1)) {
                            self_st.mask_size_w_kind = if (off1.is_percent) 2 else 1;
                            self_st.mask_size_w_val = off1.value;
                        }
                    }
                    if (t2 := it.next()) {
                        if (!std.ascii.eqlIgnoreCase(t2, "auto")) {
                            if (off2 := parseMaskPosOffset(t2)) {
                                self_st.mask_size_h_kind = if (off2.is_percent) 2 else 1;
                                self_st.mask_size_h_val = off2.value;
                            }
                        }
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "mask-repeat")
        || std.ascii.eqlIgnoreCase(name, "-webkit-mask-repeat"))
    {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (tv.len > 0 && self_st.tryClaimSlot(PROP_MASK_REPEAT, weight)) {
            let parts: [4][]const u8 = [""; 4];
            const pn = splitTopLevelCssCommas(tv, &parts);
            let rx_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
            let ry_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
            let out_n: usize = 0;
            let pi: usize = 0;
            while (pi < pn) : (pi += 1) {
                const ptv = parts[pi];
                if (std.ascii.eqlIgnoreCase(ptv, "repeat-x")) {
                    rx_list[out_n] = BgRepeatMode.Repeat;
                    ry_list[out_n] = BgRepeatMode.NoRepeat;
                    out_n += 1;
                } else if (std.ascii.eqlIgnoreCase(ptv, "repeat-y")) {
                    rx_list[out_n] = BgRepeatMode.NoRepeat;
                    ry_list[out_n] = BgRepeatMode.Repeat;
                    out_n += 1;
                } else {
                    let it = std.mem.tokenizeAny(u8, ptv, " \t\r\n");
                    if (r0 := it.next()) {
                        if (m0 := BgRepeatMode.parseSingle(r0)) {
                            rx_list[out_n] = m0;
                            if (r1 := it.next()) {
                                ry_list[out_n] = BgRepeatMode.parseSingle(r1) ?? m0;
                            } else {
                                ry_list[out_n] = m0;
                            }
                            out_n += 1;
                        }
                    }
                }
            }
            if (out_n > 0) {
                self_st.mask_repeat_x = rx_list[0];
                self_st.mask_repeat_y = ry_list[0];
                self_st.mask_repeat_x_list = rx_list;
                self_st.mask_repeat_y_list = ry_list;
                self_st.mask_repeat_count = @as(u8, @intCast(out_n));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-collapse")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) self_st.border_collapse = BorderCollapse.Separate;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) self_st.border_collapse = self_st.parent_border_collapse;
            return true;
        }
        if (bc := BorderCollapse.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_BORDER_COLLAPSE, weight)) self_st.border_collapse = bc;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "word-spacing")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "normal") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                self_st.word_spacing_px = 0.0;
                self_st.has_own_word_spacing_lpa = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                self_st.word_spacing_px = self_st.parent_word_spacing_px;
                self_st.has_own_word_spacing_lpa = false;
            }
            return true;
        }
        if (l1 := CssLength.parse(tv)) {
            if (l1.unit == CssUnit.Percent) return true;
            const eff_fs: f64 = if (self_st.font_size_px > 0.0) @as(f64, self_st.font_size_px) else @as(f64, root_font_px);
            let ws_px_f64: f64 = 0.0;
            if (l1.unit == CssUnit.Em) {
                ws_px_f64 = l1.value * eff_fs;
            } else if (l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch) {
                ws_px_f64 = l1.value * eff_fs * 0.5;
            } else {
                ws_px_f64 = l1.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH()));
            }
            const ws_px: f32 = @floatCast(ws_px_f64);
            if (std.math.isFinite(ws_px) && self_st.tryClaimSlot(PROP_WORD_SPACING, weight)) {
                self_st.word_spacing_px = ws_px;
                const is_font_rel = (l1.unit == CssUnit.Em || l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch);
                if (is_font_rel) {
                    self_st.has_own_word_spacing_lpa = true;
                    self_st.own_word_spacing_lpa = LengthPercentageOrAuto{ is_auto: false, length: l1 };
                } else {
                    self_st.has_own_word_spacing_lpa = false;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-spacing")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_BORDER_SPACING, weight)) {
                self_st.border_spacing_h = 0.0;
                self_st.border_spacing_v = 0.0;
                self_st.has_own_border_spacing_lpa = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            return true;
        }
        let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
        if (t1 := it.next()) {
            if (l1 := CssLength.parse(t1)) {
                if (l1.unit == CssUnit.Percent || l1.value < 0.0) return true;
                const eff_fs: f64 = if (self_st.font_size_px > 0.0) @as(f64, self_st.font_size_px) else @as(f64, root_font_px);
                let h_px_f64: f64 = 0.0;
                if (l1.unit == CssUnit.Em) {
                    h_px_f64 = l1.value * eff_fs;
                } else if (l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch) {
                    h_px_f64 = l1.value * eff_fs * 0.5;
                } else {
                    h_px_f64 = l1.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH()));
                }
                const h_px: f32 = @floatCast(h_px_f64);
                let v_px: f32 = h_px;
                let l2_saved: CssLength = l1;
                if (t2 := it.next()) {
                    if (it.next() != null) return true;
                    if (l2 := CssLength.parse(t2)) {
                        if (l2.unit == CssUnit.Percent || l2.value < 0.0) return true;
                        l2_saved = l2;
                        let v_px_f64: f64 = 0.0;
                        if (l2.unit == CssUnit.Em) {
                            v_px_f64 = l2.value * eff_fs;
                        } else if (l2.unit == CssUnit.Ex || l2.unit == CssUnit.Ch) {
                            v_px_f64 = l2.value * eff_fs * 0.5;
                        } else {
                            v_px_f64 = l2.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH()));
                        }
                        v_px = @floatCast(v_px_f64);
                    } else {
                        return true;
                    }
                }
                if (h_px >= 0.0 && v_px >= 0.0 && self_st.tryClaimSlot(PROP_BORDER_SPACING, weight)) {
                    self_st.border_spacing_h = h_px;
                    self_st.border_spacing_v = v_px;
                    const is_font_rel = (l1.unit == CssUnit.Em || l1.unit == CssUnit.Ex || l1.unit == CssUnit.Ch
                        || l2_saved.unit == CssUnit.Em || l2_saved.unit == CssUnit.Ex || l2_saved.unit == CssUnit.Ch);
                    if (is_font_rel) {
                        self_st.has_own_border_spacing_lpa = true;
                        self_st.own_border_spacing_h_lpa = LengthPercentageOrAuto{ is_auto: false, length: l1 };
                        self_st.own_border_spacing_v_lpa = LengthPercentageOrAuto{ is_auto: false, length: l2_saved };
                    } else {
                        self_st.has_own_border_spacing_lpa = false;
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "caption-side")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_CAPTION_SIDE, weight)) self_st.caption_side = CaptionSide.Top;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_CAPTION_SIDE, weight)) self_st.caption_side = self_st.parent_caption_side;
            return true;
        }
        if (cs := CaptionSide.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_CAPTION_SIDE, weight)) self_st.caption_side = cs;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "empty-cells")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "show")) {
            if (self_st.tryClaimSlot(PROP_EMPTY_CELLS, weight)) self_st.empty_cells_hide = false;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "hide")) {
            if (self_st.tryClaimSlot(PROP_EMPTY_CELLS, weight)) self_st.empty_cells_hide = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_EMPTY_CELLS, weight)) self_st.empty_cells_hide = self_st.parent_empty_cells_hide;
            return true;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "table-layout")) {
        if (tl := TableLayout.parse(val)) {
            if (self_st.tryClaimSlot(PROP_TABLE_LAYOUT, weight)) self_st.table_layout = tl;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "float")) {
        if (fm := FloatMode.parse(val)) {
            if (self_st.tryClaimSlot(PROP_FLOAT, weight)) self_st.float_mode = fm;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "clear")) {
        if (cm := ClearMode.parse(val)) {
            if (self_st.tryClaimSlot(PROP_CLEAR, weight)) self_st.clear_mode = cm;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation-name")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_ANIMATION_NAME, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "none") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                self_st.animation_name_len = 0;
            } else {
                const unq = std.mem.trim(u8, tv, "\"'");
                const take = @min(unq.len, 64);
                if (take > 0) std.mem.copyForwards(u8, self_st.animation_name_buf[0..take], unq[0..take]);
                self_st.animation_name_len = take;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation-duration")) {
        if (dur := parseCssTimeSeconds(val)) {
            if (dur >= 0.0 && self_st.tryClaimSlot(PROP_ANIMATION_DURATION, weight)) {
                self_st.animation_duration_s = dur;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation-delay")) {
        if (del := parseCssTimeSeconds(val)) {
            if (self_st.tryClaimSlot(PROP_ANIMATION_DELAY, weight)) {
                self_st.animation_delay_s = del;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation-timing-function")) {
        let first_tf = std.mem.trim(u8, val, " \t\r\n");
        let depth: i32 = 0;
        let ci: usize = 0;
        while (ci < first_tf.len) : (ci += 1) {
            const c = first_tf[ci];
            if (c == '(') depth += 1
            else if (c == ')' && depth > 0) depth -= 1
            else if (c == ',' && depth == 0) {
                first_tf = std.mem.trim(u8, first_tf[0..ci], " \t\r\n");
                break;
            }
        }
        if (first_tf.len > 0 && self_st.tryClaimSlot(PROP_ANIMATION_TIMING_FUNCTION, weight)) {
            const take = @min(first_tf.len, 64);
            std.mem.copyForwards(u8, self_st.animation_timing_buf[0..take], first_tf[0..take]);
            self_st.animation_timing_len = take;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation-fill-mode")) {
        let first_fm = std.mem.trim(u8, val, " \t\r\n");
        if (comma := std.mem.indexOfScalar(u8, first_fm, ',')) {
            first_fm = std.mem.trim(u8, first_fm[0..comma], " \t\r\n");
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_FILL_MODE, weight)) {
            if (std.ascii.eqlIgnoreCase(first_fm, "forwards")) {
                self_st.animation_fill_mode = 1;
            } else if (std.ascii.eqlIgnoreCase(first_fm, "backwards")) {
                self_st.animation_fill_mode = 2;
            } else if (std.ascii.eqlIgnoreCase(first_fm, "both")) {
                self_st.animation_fill_mode = 3;
            } else {
                self_st.animation_fill_mode = 0;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "animation")) {
        let first_anim = std.mem.trim(u8, val, " \t\r\n");
        let depth: i32 = 0;
        let ci: usize = 0;
        while (ci < first_anim.len) : (ci += 1) {
            const c = first_anim[ci];
            if (c == '(') depth += 1
            else if (c == ')' && depth > 0) depth -= 1
            else if (c == ',' && depth == 0) {
                first_anim = std.mem.trim(u8, first_anim[0..ci], " \t\r\n");
                break;
            }
        }
        let parsed_name: []const u8 = "";
        let parsed_dur: f32 = 0.0;
        let parsed_delay: f32 = 0.0;
        let parsed_timing: []const u8 = "";
        let parsed_fill_mode: u8 = 0;
        let time_cnt: usize = 0;
        let pos: usize = 0;
        while (tok := nextCssValueToken(first_anim, &pos)) {
            if (t_s := parseCssTimeSeconds(tok)) {
                if (time_cnt == 0) {
                    parsed_dur = if (t_s >= 0.0) t_s else 0.0;
                    time_cnt += 1;
                } else if (time_cnt == 1) {
                    parsed_delay = t_s;
                    time_cnt += 1;
                }
            } else if (isAnimationTimingFuncToken(tok)) {
                parsed_timing = tok;
            } else if (std.ascii.eqlIgnoreCase(tok, "forwards")) {
                parsed_fill_mode = 1;
            } else if (std.ascii.eqlIgnoreCase(tok, "backwards")) {
                parsed_fill_mode = 2;
            } else if (std.ascii.eqlIgnoreCase(tok, "both")) {
                parsed_fill_mode = 3;
            } else if (!isAnimationKeywordOrNumber(tok)) {
                parsed_name = std.mem.trim(u8, tok, "\"'");
            }
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_NAME, weight)) {
            const take = @min(parsed_name.len, 64);
            if (take > 0) std.mem.copyForwards(u8, self_st.animation_name_buf[0..take], parsed_name[0..take]);
            self_st.animation_name_len = take;
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_DURATION, weight)) {
            self_st.animation_duration_s = parsed_dur;
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_DELAY, weight)) {
            self_st.animation_delay_s = parsed_delay;
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_TIMING_FUNCTION, weight)) {
            const take_tf = @min(parsed_timing.len, 64);
            if (take_tf > 0) std.mem.copyForwards(u8, self_st.animation_timing_buf[0..take_tf], parsed_timing[0..take_tf]);
            self_st.animation_timing_len = take_tf;
        }
        if (self_st.tryClaimSlot(PROP_ANIMATION_FILL_MODE, weight)) {
            self_st.animation_fill_mode = parsed_fill_mode;
        }
        return true;
    }
    return false;
}

pub fn applyTransform(self_st: *auto, val: []const u8) {
    const s = std.mem.trim(u8, val, " \t\r\n");
    self_st.transform_tx = LengthPercentageOrAuto.zeroPx();
    self_st.transform_ty = LengthPercentageOrAuto.zeroPx();
    self_st.transform_sx = 1.0;
    self_st.transform_sy = 1.0;
    self_st.has_transform_scale = false;
    self_st.has_transform_prop = false;
    if (s.len == 0
        || std.ascii.eqlIgnoreCase(s, "none")
        || std.ascii.eqlIgnoreCase(s, "initial")
        || std.ascii.eqlIgnoreCase(s, "unset")
        || std.ascii.eqlIgnoreCase(s, "revert")
        || std.ascii.eqlIgnoreCase(s, "revert-layer"))
    {
        return;
    }
    let pos: usize = 0;
    while (pos < s.len) {
        const open_opt = std.mem.indexOfScalarPos(u8, s, pos, '(');
        if (open_opt == null) break;
        const open_idx = open_opt.?;
        const close_opt = findClipClosingParen(s, open_idx);
        if (close_opt == null) break;
        const close_idx = close_opt.?;
        self_st.has_transform_prop = true;
        const fn_name = std.mem.trim(u8, s[pos..open_idx], " \t\r\n");
        const args = s[open_idx + 1 .. close_idx];
        pos = close_idx + 1;
        let it = std.mem.splitScalar(u8, args, ',');
        if (std.ascii.eqlIgnoreCase(fn_name, "translate3d") || std.ascii.eqlIgnoreCase(fn_name, "translate")) {
            if (x_str := it.next()) {
                if (p1 := LengthPercentageOrAuto.parse(x_str)) self_st.transform_tx = p1;
            }
            if (y_str := it.next()) {
                if (p2 := LengthPercentageOrAuto.parse(y_str)) self_st.transform_ty = p2;
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translateX")) {
            if (x_str := it.next()) {
                if (p1 := LengthPercentageOrAuto.parse(x_str)) self_st.transform_tx = p1;
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translateY")) {
            if (y_str := it.next()) {
                if (p2 := LengthPercentageOrAuto.parse(y_str)) self_st.transform_ty = p2;
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scale") || std.ascii.eqlIgnoreCase(fn_name, "scale3d")) {
            if (sx_str := it.next()) {
                const sx_trim = std.mem.trim(u8, sx_str, " \t\r\n");
                if (sx_val := std.fmt.parseFloat(f32, sx_trim) catch null) {
                    let sy_val = sx_val;
                    if (sy_str := it.next()) {
                        const sy_trim = std.mem.trim(u8, sy_str, " \t\r\n");
                        if (parsed_sy := std.fmt.parseFloat(f32, sy_trim) catch null) {
                            sy_val = parsed_sy;
                        }
                    }
                    self_st.transform_sx *= sx_val;
                    self_st.transform_sy *= sy_val;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scaleX")) {
            if (sx_str := it.next()) {
                const sx_trim = std.mem.trim(u8, sx_str, " \t\r\n");
                if (sx_val := std.fmt.parseFloat(f32, sx_trim) catch null) {
                    self_st.transform_sx *= sx_val;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "scaleY")) {
            if (sy_str := it.next()) {
                const sy_trim = std.mem.trim(u8, sy_str, " \t\r\n");
                if (sy_val := std.fmt.parseFloat(f32, sy_trim) catch null) {
                    self_st.transform_sy *= sy_val;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotate") || std.ascii.eqlIgnoreCase(fn_name, "rotateZ")) {
            if (ang_str := it.next()) {
                const ang_trim = std.mem.trim(u8, ang_str, " \t\r\n");
                if (ang_trim.len >= 3 && std.ascii.eqlIgnoreCase(ang_trim[ang_trim.len - 3 ..], "deg")) {
                    const num_str = std.mem.trim(u8, ang_trim[0 .. ang_trim.len - 3], " \t\r\n");
                    if (deg := std.fmt.parseFloat(f32, num_str) catch null) {
                        let norm = @mod(deg, @as(f32, 360.0));
                        if (norm < 0.0) norm += 360.0;
                        if (@abs(norm - 180.0) < 0.01) {
                            self_st.transform_sx *= -1.0;
                            self_st.transform_sy *= -1.0;
                        }
                    }
                }
            }
        }
    }
    self_st.has_transform_scale = (self_st.transform_sx != 1.0 || self_st.transform_sy != 1.0);
}

pub fn applyTransformOrigin(self_st: *auto, val: []const u8) {
    const s = std.mem.trim(u8, val, " \t\r\n");
    self_st.transform_origin_x = 0.5;
    self_st.transform_origin_y = 0.5;
    self_st.transform_origin_x_is_px = false;
    self_st.transform_origin_y_is_px = false;
    self_st.has_transform_origin = false;
    if (s.len == 0) return;

    let pos: usize = 0;
    const tok1_opt = nextCssValueToken(s, &pos);
    if (tok1_opt == null) return;
    const tok1 = tok1_opt.?;
    const tok2_opt = nextCssValueToken(s, &pos);

    if (tok2_opt == null) {
        if (std.ascii.eqlIgnoreCase(tok1, "top")) {
            self_st.transform_origin_y = 0.0;
            self_st.has_transform_origin = true;
        } else if (std.ascii.eqlIgnoreCase(tok1, "bottom")) {
            self_st.transform_origin_y = 1.0;
            self_st.has_transform_origin = true;
        } else {
            let ox: f32 = 0.5;
            let ox_px: bool = false;
            if (parseTransformOriginToken(tok1, false, &ox, &ox_px)) {
                self_st.transform_origin_x = ox;
                self_st.transform_origin_x_is_px = ox_px;
                self_st.has_transform_origin = true;
            }
        }
        return;
    }

    let t1 = tok1;
    let t2 = tok2_opt.?;
    // Handle vertical-then-horizontal keyword ordering (e.g. `top left`)
    if ((std.ascii.eqlIgnoreCase(t1, "top") || std.ascii.eqlIgnoreCase(t1, "bottom"))
        || (std.ascii.eqlIgnoreCase(t2, "left") || std.ascii.eqlIgnoreCase(t2, "right")))
    {
        const tmp = t1;
        t1 = t2;
        t2 = tmp;
    }

    let ox: f32 = 0.5;
    let ox_px: bool = false;
    let oy: f32 = 0.5;
    let oy_px: bool = false;
    const ok1 = parseTransformOriginToken(t1, false, &ox, &ox_px);
    const ok2 = parseTransformOriginToken(t2, true, &oy, &oy_px);
    if (ok1) {
        self_st.transform_origin_x = ox;
        self_st.transform_origin_x_is_px = ox_px;
    }
    if (ok2) {
        self_st.transform_origin_y = oy;
        self_st.transform_origin_y_is_px = oy_px;
    }
    if (ok1 || ok2) {
        self_st.has_transform_origin = true;
    }
}

