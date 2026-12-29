// src/css/cascade/apply_visual.cp
// Typography, Colors, Background, Contain/Container, SVG geometry, and Content property handlers.

import { BreakValue, BreakInsideValue } from "../paged_media.cp";
import { Direction, UnicodeBidi } from "../bidi.cp";
import { CssColor, CssUnit, CssLength } from "cap:css";
import {
    OverflowWrapMode,
    isCssWideKeyword,
    isCssRevertKeyword,
    hasCssMathOrEnvFunc,
    cssFonts4Weight,
    isValidObliqueAngleToken,
    parseFontSizeKeywordPx,
    parseTextTransform,
    BackgroundClip,
    WhiteSpace,
    CssTextAlign,
    BoxOrient,
    VerticalAlignKind,
    cascadeViewportW,
    cascadeViewportH,
    cascadeRootLhPx,
    parseViewportLength,
    resolveViewportUnitPx,
    PROP_FONT_SIZE,
    PROP_COLOR,
    PROP_BG_COLOR,
    PROP_LINE_HEIGHT,
    PROP_BG_IMAGE,
    PROP_FONT_FAMILY,
    PROP_FONT_WEIGHT,
    PROP_VERTICAL_ALIGN,
    PROP_WHITE_SPACE,
    PROP_BOX_ORIENT,
    PROP_LINE_CLAMP,
    PROP_CONTAINER_TYPE,
    PROP_CONTAINER_NAME,
    PROP_TEXT_FILL_COLOR,
    PROP_TEXT_DECORATION,
    PROP_BG_CLIP,
    PROP_BG_SIZE,
    PROP_POINTER_EVENTS,
    PROP_ISOLATION,
    PROP_TEXT_DECORATION_COLOR,
    PROP_TEXT_DECORATION_THICKNESS,
    PROP_TEXT_UNDERLINE_OFFSET,
    PROP_COLOR_SCHEME,
    PROP_BREAK_BEFORE,
    PROP_BREAK_AFTER,
    PROP_BREAK_INSIDE,
    PROP_DIRECTION,
    PROP_UNICODE_BIDI,
    PROP_OBJECT_FIT,
    PROP_OBJECT_POS,
    PROP_BG_POS,
    PROP_OBJECT_VIEW_BOX,
    PROP_BG_REPEAT,
    PROP_CONTAIN,
    PROP_OVERFLOW_WRAP,
    PROP_TEXT_TRANSFORM,
    PROP_TAB_SIZE,
    PROP_SVG_CX,
    PROP_SVG_CY,
    PROP_SVG_R,
    PROP_SVG_RX,
    PROP_SVG_RY,
    PROP_SVG_X,
    PROP_SVG_Y,
    PROP_SVG_STROKE_WIDTH,
    PROP_CONTENT,
    PROP_TEXT_ALIGN,
    PROP_LINE_BREAK,
    PROP_BG_ATTACHMENT,
    BoxDecorationBreak,
    TextBoxTrim,
    CssFontVariantCaps,
    PROP_WORD_BREAK,
    PROP_BOX_DECORATION_BREAK,
    PROP_TEXT_BOX_TRIM,
    PROP_FONT_VARIANT_CAPS,
    PROP_FONT_FEATURE_SETTINGS,
    parseGradColor,
    parseGradPxToken,
    ObjectViewBox,
    BgRepeatMode,
    ObjectFit,
    BgSizeKeyword,
    ColorScheme,
    ContainerType,
    FilterChain,
    nextCssValueToken,
} from "./types.cp";
import {
    LengthPercentageOrAuto,
    parseCssFontFeatureSettings,
    parseCssFontVariantShorthandCaps,
    evalCalcLinearPxPct,
    ObjectPos,
    parseSystemOrLightDarkPair,
    parseLightDarkPairFromShorthand,
    extractFirstCssUrl,
    parseCssFilterImage,
    parseColorTokenFromShorthand,
} from "./values.cp";
import { ConicGradient, BgGradient } from "./shapes_grad.cp";

pub fn applyVisualProperty(
    self_st: *auto,
    name: []const u8,
    val: []const u8,
    prop_has_var: bool,
    weight: u64,
    root_font_px: f32,
): bool {
    // Typography & Visuals
    if (std.ascii.eqlIgnoreCase(name, "font-family")) {
        if (self_st.tryClaimSlot(PROP_FONT_FAMILY, weight)) {
            const copy_len = @min(val.len, self_st.font_family_buf.len);
            @memcpy(self_st.font_family_buf[0..copy_len], val[0..copy_len]);
            self_st.font_family_len = copy_len;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font-variant-caps")) {
        const tv = std.mem.trim(u8, val, " \t\r\n\x0c");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = CssFontVariantCaps.Normal;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset") || isCssRevertKeyword(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = self_st.parent_font_variant_caps;
            }
            return true;
        }
        if (fvc := CssFontVariantCaps.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = fvc;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font-variant")) {
        const tv = std.mem.trim(u8, val, " \t\r\n\x0c");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = CssFontVariantCaps.Normal;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset") || isCssRevertKeyword(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = self_st.parent_font_variant_caps;
            }
            return true;
        }
        if (fvc := parseCssFontVariantShorthandCaps(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = fvc;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font-feature-settings")) {
        const tv = std.mem.trim(u8, val, " \t\r\n\x0c");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_FONT_FEATURE_SETTINGS, weight)) {
                self_st.font_feature_count = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset") || isCssRevertKeyword(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_FEATURE_SETTINGS, weight)) {
                self_st.font_feature_settings = self_st.parent_font_feature_settings;
                self_st.font_feature_count = self_st.parent_font_feature_count;
            }
            return true;
        }
        if (parsed_ff := parseCssFontFeatureSettings(tv)) {
            if (self_st.tryClaimSlot(PROP_FONT_FEATURE_SETTINGS, weight)) {
                self_st.font_feature_settings = parsed_ff.items;
                self_st.font_feature_count = parsed_ff.count;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font-weight")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(trimmed) || hasCssMathOrEnvFunc(trimmed)) {
            if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) self_st.font_weight_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed, "initial")) {
            if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                self_st.font_weight_needs_js = false;
                self_st.font_weight = 400.0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed, "inherit") || std.ascii.eqlIgnoreCase(trimmed, "unset")) {
            if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                self_st.font_weight_needs_js = false;
                self_st.font_weight = self_st.parent_font_weight;
            }
            return true;
        }
        let fw: f32 = 400.0;
        let valid_fw = true;
        if (std.ascii.eqlIgnoreCase(trimmed, "bold")) {
            fw = 700.0;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "normal")) {
            fw = 400.0;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "lighter")) {
            fw = cssFonts4Weight(self_st.parent_font_weight, false);
        } else if (std.ascii.eqlIgnoreCase(trimmed, "bolder")) {
            fw = cssFonts4Weight(self_st.parent_font_weight, true);
        } else {
            if (p_val := std.fmt.parseFloat(f32, trimmed) catch null) {
                if (p_val >= 1.0 && p_val <= 1000.0) {
                    fw = p_val;
                } else {
                    valid_fw = false;
                }
            } else {
                valid_fw = false;
            }
        }
        if (valid_fw && self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
            self_st.font_weight_needs_js = false;
            self_st.font_weight = fw;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font")) {
        if (hasCssMathOrEnvFunc(val)) {
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) self_st.font_size_needs_js = true;
            if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) self_st.font_weight_needs_js = true;
            return true;
        }
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        let found_size = false;
        let expect_lh = false;
        let fam_pos: usize = 0;
        let shorthand_caps: CssFontVariantCaps = CssFontVariantCaps.Normal;
        while (tok := it.next()) {
            if (!found_size) {
                if (slash_idx := std.mem.indexOfScalar(u8, tok, '/')) {
                    const sz_str = tok[0..slash_idx];
                    const lh_str = tok[slash_idx + 1 ..];
                    if (l := CssLength.parse(sz_str)) {
                        let fs: f32 = 16.0;
                        if (l.unit == CssUnit.Percent) {
                            const ratio: f32 = @floatCast(l.value / 100.0);
                            fs = self_st.font_size_px * ratio;
                        } else if (l.unit == CssUnit.Em) {
                            const mult: f32 = @floatCast(l.value);
                            fs = self_st.font_size_px * mult;
                        } else {
                            fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                        }
                        if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) self_st.font_size_px = fs;
                        found_size = true;
                    }
                    if (lh_str.len == 0) {
                        expect_lh = true;
                    } else if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, lh_str, " \t\r\n"), "normal")) {
                        if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                            self_st.has_line_height = false;
                            self_st.line_height_is_number = false;
                            self_st.line_height_number = 0.0;
                            self_st.line_height_px = 0.0;
                        }
                    } else if (lh_l := CssLength.parse(lh_str)) {
                        let lh_px: f32 = 0.0;
                        let is_num = false;
                        let num_v: f32 = 0.0;
                        if (lh_l.unit == CssUnit.Unitless) {
                            is_num = true;
                            num_v = @floatCast(lh_l.value);
                            lh_px = self_st.font_size_px * num_v;
                        } else if (lh_l.unit == CssUnit.Em) {
                            const mult: f32 = @floatCast(lh_l.value);
                            lh_px = self_st.font_size_px * mult;
                        } else if (lh_l.unit == CssUnit.Percent) {
                            const ratio: f32 = @floatCast(lh_l.value / 100.0);
                            lh_px = self_st.font_size_px * ratio;
                        } else {
                            lh_px = @floatCast(lh_l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                        }
                        if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                            self_st.has_line_height = true;
                            self_st.line_height_is_number = is_num;
                            self_st.line_height_number = num_v;
                            self_st.line_height_px = lh_px;
                        }
                    }
                } else if (std.ascii.endsWithIgnoreCase(tok, "deg") || std.ascii.endsWithIgnoreCase(tok, "rad") || std.ascii.endsWithIgnoreCase(tok, "grad") || std.ascii.endsWithIgnoreCase(tok, "turn")) {
                    if (!isValidObliqueAngleToken(tok)) return true;
                    continue;
                } else if (l := CssLength.parse(tok)) {
                    if (l.unit == CssUnit.Unitless) {
                        if (l.value >= 1.0 && l.value <= 1000.0) {
                            if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                                self_st.font_weight = @floatCast(l.value);
                                self_st.font_weight_needs_js = false;
                            }
                        } else {
                            return true;
                        }
                    } else {
                        let fs: f32 = 16.0;
                        if (l.unit == CssUnit.Percent) {
                            const ratio: f32 = @floatCast(l.value / 100.0);
                            fs = self_st.font_size_px * ratio;
                        } else if (l.unit == CssUnit.Em) {
                            const mult: f32 = @floatCast(l.value);
                            fs = self_st.font_size_px * mult;
                        } else {
                            fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                        }
                        if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) self_st.font_size_px = fs;
                        if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                            self_st.has_line_height = false;
                            self_st.line_height_is_number = false;
                            self_st.line_height_number = 0.0;
                            self_st.line_height_px = 0.0;
                        }
                        found_size = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(tok, "bold")) {
                    if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) {
                        self_st.font_weight = 700.0;
                        self_st.font_weight_needs_js = false;
                    }
                } else if (std.ascii.eqlIgnoreCase(tok, "bolder") || std.ascii.eqlIgnoreCase(tok, "lighter")) {
                    if (self_st.tryClaimSlot(PROP_FONT_WEIGHT, weight)) self_st.font_weight_needs_js = true;
                } else if (std.ascii.eqlIgnoreCase(tok, "small-caps")) {
                    shorthand_caps = CssFontVariantCaps.SmallCaps;
                }
            } else if (fam_pos == 0 && (expect_lh || std.mem.eql(u8, tok, "/") || std.mem.startsWith(u8, tok, "/"))) {
                if (std.mem.eql(u8, tok, "/")) {
                    expect_lh = true;
                    continue;
                }
                expect_lh = false;
                const lh_str = if (std.mem.startsWith(u8, tok, "/")) tok[1..] else tok;
                if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, lh_str, " \t\r\n"), "normal")) {
                    if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                        self_st.has_line_height = false;
                        self_st.line_height_is_number = false;
                        self_st.line_height_number = 0.0;
                        self_st.line_height_px = 0.0;
                    }
                } else if (lh_l := CssLength.parse(lh_str)) {
                    let lh_px: f32 = 0.0;
                    let is_num = false;
                    let num_v: f32 = 0.0;
                    if (lh_l.unit == CssUnit.Unitless) {
                        is_num = true;
                        num_v = @floatCast(lh_l.value);
                        lh_px = self_st.font_size_px * num_v;
                    } else if (lh_l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(lh_l.value);
                        lh_px = self_st.font_size_px * mult;
                    } else if (lh_l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(lh_l.value / 100.0);
                        lh_px = self_st.font_size_px * ratio;
                    } else {
                        lh_px = @floatCast(lh_l.toPx(@as(f64, root_font_px), 1280.0, 800.0));
                    }
                    if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                        self_st.has_line_height = true;
                        self_st.line_height_is_number = is_num;
                        self_st.line_height_number = num_v;
                        self_st.line_height_px = lh_px;
                    }
                }
            } else {
                if (fam_pos == 0) {
                    if (idx := std.mem.indexOf(u8, val, tok)) {
                        const fam = std.mem.trim(u8, val[idx..], " \t\r\n");
                        if (self_st.tryClaimSlot(PROP_FONT_FAMILY, weight)) {
                            const copy_len = @min(fam.len, self_st.font_family_buf.len);
                            @memcpy(self_st.font_family_buf[0..copy_len], fam[0..copy_len]);
                            self_st.font_family_len = copy_len;
                        }
                        fam_pos = 1;
                    }
                }
            }
        }
        if (found_size) {
            if (self_st.tryClaimSlot(PROP_FONT_VARIANT_CAPS, weight)) {
                self_st.font_variant_caps = shorthand_caps;
            }
            if (self_st.tryClaimSlot(PROP_FONT_FEATURE_SETTINGS, weight)) {
                self_st.font_feature_count = 0;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "font-size")) {
        const trimmed_fs = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(trimmed_fs)) {
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) self_st.font_size_needs_js = true;
            return true;
        }
        if (hasCssMathOrEnvFunc(trimmed_fs)) {
            if (v := LengthPercentageOrAuto.evalCalcPxWithWritingMode(
                trimmed_fs,
                self_st.parent_font_size_px,
                self_st.parent_font_size_px,
                root_font_px,
                cascadeViewportW(),
                cascadeViewportH(),
                self_st.writing_mode.isVertical(),
            )) {
                if (std.math.isFinite(v)) {
                    if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                        self_st.font_size_needs_js = false;
                        const v_f32: f32 = @floatCast(v);
                        self_st.font_size_px = @max(@as(f32, 0.0), v_f32);
                    }
                    return true;
                }
            }
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) self_st.font_size_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                self_st.font_size_needs_js = false;
                self_st.font_size_px = 16.0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                self_st.font_size_needs_js = false;
                self_st.font_size_px = self_st.parent_font_size_px;
            }
            return true;
        }
        if (kw_px := parseFontSizeKeywordPx(trimmed_fs, self_st.parent_font_size_px)) {
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                self_st.font_size_needs_js = false;
                self_st.font_size_px = kw_px;
            }
            return true;
        }
        if (l := CssLength.parse(trimmed_fs)) {
            if (l.value < 0.0) return true;
            if (l.unit == CssUnit.Unitless && l.value != 0.0) return true;
            let fs: f32 = 16.0;
            if (l.unit == CssUnit.Percent) {
                const ratio: f32 = @floatCast(l.value / 100.0);
                fs = self_st.parent_font_size_px * ratio;
            } else if (l.unit == CssUnit.Em) {
                const mult: f32 = @floatCast(l.value);
                fs = self_st.parent_font_size_px * mult;
            } else {
                fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
            }
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                self_st.font_size_needs_js = false;
                self_st.font_size_px = @max(@as(f32, 0.0), fs);
            }
        } else if (vp_fs := parseViewportLength(trimmed_fs)) {
            const fs: f32 = @floatCast(resolveViewportUnitPx(vp_fs.value, vp_fs.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
            if (self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                self_st.font_size_needs_js = false;
                self_st.font_size_px = @max(@as(f32, 0.0), fs);
            }
        } else if (trimmed_fs.len > 3 && std.ascii.endsWithIgnoreCase(trimmed_fs, "rlh") && !std.ascii.isAlphabetic(trimmed_fs[trimmed_fs.len - 4])) {
            const num_s = std.mem.trim(u8, trimmed_fs[0 .. trimmed_fs.len - 3], " \t\r\n");
            if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (rlh_v >= 0.0 && self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    self_st.font_size_needs_js = false;
                    self_st.font_size_px = rlh_v * cascadeRootLhPx();
                }
            }
        } else if (trimmed_fs.len > 2 && std.ascii.endsWithIgnoreCase(trimmed_fs, "lh") && !std.ascii.isAlphabetic(trimmed_fs[trimmed_fs.len - 3])) {
            const num_s = std.mem.trim(u8, trimmed_fs[0 .. trimmed_fs.len - 2], " \t\r\n");
            if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (lh_v >= 0.0 && self_st.tryClaimSlot(PROP_FONT_SIZE, weight)) {
                    self_st.font_size_needs_js = false;
                    self_st.font_size_px = lh_v * self_st.parent_line_height_px;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "line-height")) {
        const trimmed_lh = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_lh, "normal")) {
            if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                self_st.has_line_height = false;
                self_st.line_height_is_number = false;
                self_st.line_height_number = 0.0;
                self_st.line_height_px = 0.0;
            }
        } else if (trimmed_lh.len > 3 && std.ascii.endsWithIgnoreCase(trimmed_lh, "rlh") && !std.ascii.isAlphabetic(trimmed_lh[trimmed_lh.len - 4])) {
            const num_s = std.mem.trim(u8, trimmed_lh[0 .. trimmed_lh.len - 3], " \t\r\n");
            if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (rlh_v >= 0.0 && self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                    self_st.has_line_height = true;
                    self_st.line_height_is_number = false;
                    self_st.line_height_number = 0.0;
                    self_st.line_height_px = rlh_v * cascadeRootLhPx();
                }
            }
        } else if (trimmed_lh.len > 2 && std.ascii.endsWithIgnoreCase(trimmed_lh, "lh") && !std.ascii.isAlphabetic(trimmed_lh[trimmed_lh.len - 3])) {
            const num_s = std.mem.trim(u8, trimmed_lh[0 .. trimmed_lh.len - 2], " \t\r\n");
            if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (lh_v >= 0.0 && self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                    self_st.has_line_height = true;
                    self_st.line_height_is_number = false;
                    self_st.line_height_number = 0.0;
                    self_st.line_height_px = lh_v * self_st.parent_line_height_px;
                }
            }
        } else if (l := CssLength.parse(trimmed_lh)) {
            let lh_px: f32 = 0.0;
            let is_num = false;
            let num_v: f32 = 0.0;
            if (l.unit == CssUnit.Unitless) {
                is_num = true;
                num_v = @floatCast(l.value);
                lh_px = self_st.font_size_px * num_v;
            } else if (l.unit == CssUnit.Em) {
                const mult: f32 = @floatCast(l.value);
                lh_px = self_st.font_size_px * mult;
            } else if (l.unit == CssUnit.Percent) {
                const ratio: f32 = @floatCast(l.value / 100.0);
                lh_px = self_st.font_size_px * ratio;
            } else {
                lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
            }
            if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                self_st.has_line_height = true;
                self_st.line_height_is_number = is_num;
                self_st.line_height_number = num_v;
                self_st.line_height_px = lh_px;
            }
        } else if (lpa := LengthPercentageOrAuto.parse(trimmed_lh)) {
            if (self_st.tryClaimSlot(PROP_LINE_HEIGHT, weight)) {
                self_st.has_line_height = true;
                self_st.line_height_is_number = false;
                self_st.line_height_number = 0.0;
                self_st.line_height_px = lpa.resolvePxWithWritingMode(self_st.font_size_px, self_st.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical());
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-box-trim")) {
        if (tbt := TextBoxTrim.parse(val)) {
            if (self_st.tryClaimSlot(PROP_TEXT_BOX_TRIM, weight)) self_st.text_box_trim = tbt;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "vertical-align")) {
        const trimmed_va = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_va, "baseline")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Baseline;
                self_st.vertical_align_length = LengthPercentageOrAuto.zeroPx();
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "top")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Top;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "bottom")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Bottom;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "middle")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Middle;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "text-top")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.TextTop;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "text-bottom")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.TextBottom;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "super")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Super;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_va, "sub")) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                self_st.vertical_align_kind = VerticalAlignKind.Sub;
            }
        } else if (lpa := LengthPercentageOrAuto.parse(trimmed_va)) {
            if (self_st.tryClaimSlot(PROP_VERTICAL_ALIGN, weight)) {
                if (lpa.length.unit == CssUnit.Percent) {
                    self_st.vertical_align_kind = VerticalAlignKind.Percent;
                } else {
                    self_st.vertical_align_kind = VerticalAlignKind.Length;
                }
                self_st.vertical_align_length = lpa;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "white-space")) {
        if (ws := WhiteSpace.parse(val)) {
            if (self_st.tryClaimSlot(PROP_WHITE_SPACE, weight)) {
                self_st.white_space = ws;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "tab-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                self_st.tab_size = 8.0;
                self_st.tab_size_is_length = false;
                self_st.has_own_tab_size_lpa = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                // Inherited by default; inheritFrom already copied parent's resolved value.
                self_st.has_own_tab_size_lpa = false;
            }
            return true;
        }
        if (num := std.fmt.parseFloat(f32, tv) catch null) {
            if (std.math.isFinite(num) && num >= 0.0) {
                if (self_st.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                    self_st.tab_size = num;
                    self_st.tab_size_is_length = false;
                    self_st.has_own_tab_size_lpa = false;
                }
            }
            return true;
        }
        if (lpa := LengthPercentageOrAuto.parse(tv)) {
            if (!lpa.is_auto && !lpa.is_none && lpa.length.unit != CssUnit.Percent) {
                const px = lpa.resolvePx(0.0, self_st.font_size_px, root_font_px, 0.0, 0.0);
                if (std.math.isFinite(px) && px >= 0.0) {
                    if (self_st.tryClaimSlot(PROP_TAB_SIZE, weight)) {
                        self_st.tab_size = px;
                        self_st.tab_size_is_length = true;
                        self_st.has_own_tab_size_lpa = true;
                        self_st.own_tab_size_lpa = lpa;
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "direction")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_DIRECTION, weight)) self_st.direction_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_DIRECTION, weight)) {
                self_st.direction_needs_js = false;
                self_st.direction = Direction.Ltr;
                self_st.is_dir_auto = false;
                self_st.has_explicit_direction = true;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_DIRECTION, weight)) {
                self_st.direction_needs_js = false;
                self_st.direction = self_st.parent_direction;
                self_st.is_dir_auto = false;
            }
            return true;
        }
        if (dir_v := Direction.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_DIRECTION, weight)) {
                self_st.direction_needs_js = false;
                self_st.direction = dir_v;
                self_st.is_dir_auto = false;
                self_st.has_explicit_direction = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-align")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_TEXT_ALIGN, weight)) self_st.text_align_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                self_st.text_align_needs_js = false;
                self_st.text_align = CssTextAlign.Start;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                self_st.text_align_needs_js = false;
                self_st.text_align = self_st.parent_text_align;
            }
            return true;
        }
        if (ta_v := CssTextAlign.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_TEXT_ALIGN, weight)) {
                self_st.text_align_needs_js = false;
                self_st.text_align = ta_v;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "overflow-wrap") || std.ascii.eqlIgnoreCase(name, "word-wrap")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) self_st.overflow_wrap_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                self_st.overflow_wrap_needs_js = false;
                self_st.overflow_wrap = OverflowWrapMode.Normal;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                self_st.overflow_wrap_needs_js = false;
                self_st.overflow_wrap = self_st.parent_overflow_wrap;
            }
            return true;
        }
        if (ow := OverflowWrapMode.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_OVERFLOW_WRAP, weight)) {
                self_st.overflow_wrap_needs_js = false;
                self_st.overflow_wrap = ow;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "line-break")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "auto")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) {
                self_st.line_break = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) {
                self_st.line_break = self_st.parent_line_break;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "loose")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) self_st.line_break = 1;
        } else if (std.ascii.eqlIgnoreCase(tv, "normal")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) self_st.line_break = 2;
        } else if (std.ascii.eqlIgnoreCase(tv, "strict")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) self_st.line_break = 3;
        } else if (std.ascii.eqlIgnoreCase(tv, "anywhere")) {
            if (self_st.tryClaimSlot(PROP_LINE_BREAK, weight)) self_st.line_break = 4;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "word-break")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "normal")) {
            if (self_st.tryClaimSlot(PROP_WORD_BREAK, weight)) {
                self_st.word_break = 0;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_WORD_BREAK, weight)) {
                self_st.word_break = self_st.parent_word_break;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "break-all")) {
            if (self_st.tryClaimSlot(PROP_WORD_BREAK, weight)) self_st.word_break = 1;
        } else if (std.ascii.eqlIgnoreCase(tv, "keep-all")) {
            if (self_st.tryClaimSlot(PROP_WORD_BREAK, weight)) self_st.word_break = 2;
        } else if (std.ascii.eqlIgnoreCase(tv, "break-word")) {
            if (self_st.tryClaimSlot(PROP_WORD_BREAK, weight)) self_st.word_break = 3;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-transform")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (isCssRevertKeyword(tv) || hasCssMathOrEnvFunc(tv)) {
            if (self_st.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) self_st.text_transform_needs_js = true;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial")) {
            if (self_st.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                self_st.text_transform_needs_js = false;
                self_st.text_transform_case = 0;
                self_st.text_transform_full_width = false;
                self_st.text_transform_full_size_kana = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "inherit") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                self_st.text_transform_needs_js = false;
                self_st.text_transform_case = self_st.parent_text_transform_case;
                self_st.text_transform_full_width = self_st.parent_text_transform_full_width;
                self_st.text_transform_full_size_kana = self_st.parent_text_transform_full_size_kana;
            }
            return true;
        }
        let tt_c: u8 = 0;
        let tt_fw = false;
        let tt_fsk = false;
        if (parseTextTransform(tv, &tt_c, &tt_fw, &tt_fsk)) {
            if (self_st.tryClaimSlot(PROP_TEXT_TRANSFORM, weight)) {
                self_st.text_transform_needs_js = false;
                self_st.text_transform_case = tt_c;
                self_st.text_transform_full_width = tt_fw;
                self_st.text_transform_full_size_kana = tt_fsk;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "unicode-bidi")) {
        if (ub := UnicodeBidi.parse(val)) {
            if (self_st.tryClaimSlot(PROP_UNICODE_BIDI, weight)) {
                self_st.unicode_bidi = ub;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "-webkit-box-orient") || std.ascii.eqlIgnoreCase(name, "box-orient")) {
        if (bo := BoxOrient.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BOX_ORIENT, weight)) {
                self_st.box_orient = bo;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "-webkit-line-clamp") || std.ascii.eqlIgnoreCase(name, "line-clamp")) {
        const trimmed_lc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_lc, "none")) {
            if (self_st.tryClaimSlot(PROP_LINE_CLAMP, weight)) {
                self_st.webkit_line_clamp = 0;
            }
        } else if (n := std.fmt.parseInt(u32, trimmed_lc, 10) catch null) {
            if (n > 0 && self_st.tryClaimSlot(PROP_LINE_CLAMP, weight)) {
                self_st.webkit_line_clamp = n;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "color-scheme")) {
        if (cs := ColorScheme.parse(val)) {
            if (self_st.tryClaimSlot(PROP_COLOR_SCHEME, weight)) self_st.color_scheme = cs;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "break-before") || std.ascii.eqlIgnoreCase(name, "page-break-before")) {
        if (bv := BreakValue.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BREAK_BEFORE, weight)) self_st.break_before = bv;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "break-after") || std.ascii.eqlIgnoreCase(name, "page-break-after")) {
        if (bv := BreakValue.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BREAK_AFTER, weight)) self_st.break_after = bv;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "break-inside") || std.ascii.eqlIgnoreCase(name, "page-break-inside")) {
        if (bi := BreakInsideValue.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BREAK_INSIDE, weight)) self_st.break_inside = bi;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "box-decoration-break")) {
        if (bdb := BoxDecorationBreak.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BOX_DECORATION_BREAK, weight)) self_st.box_decoration_break = bdb;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "color")) {
        const trimmed_cv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_cv, "initial")) {
            if (self_st.tryClaimSlot(PROP_COLOR, weight)) {
                self_st.has_color_light_dark = true;
                self_st.color_light = CssColor.rgb(0, 0, 0);
                self_st.color_dark = CssColor.rgb(255, 255, 255);
                self_st.color = if (self_st.color_scheme.isDarkUsed()) self_st.color_dark else self_st.color_light;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_cv, "inherit") ||
            std.ascii.eqlIgnoreCase(trimmed_cv, "unset") ||
            std.ascii.eqlIgnoreCase(trimmed_cv, "revert") ||
            std.ascii.eqlIgnoreCase(trimmed_cv, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_COLOR, weight)) {
                self_st.has_color_light_dark = false;
                self_st.color = self_st.inherited_color;
            }
            return true;
        }
        if (ld := parseSystemOrLightDarkPair(val)) {
            if (self_st.tryClaimSlot(PROP_COLOR, weight)) {
                self_st.has_color_light_dark = true;
                self_st.color_light = ld.light;
                self_st.color_dark = ld.dark;
                self_st.color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
            }
        } else if (c := CssColor.parse(val)) {
            if (self_st.tryClaimSlot(PROP_COLOR, weight)) {
                self_st.has_color_light_dark = false;
                self_st.color = c;
            }
        } else if (prop_has_var) {
            if (self_st.tryClaimSlot(PROP_COLOR, weight)) {
                self_st.has_color_light_dark = false;
                self_st.color = self_st.inherited_color;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "-webkit-text-fill-color") || std.ascii.eqlIgnoreCase(name, "text-fill-color")) {
        const tfv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tfv, "currentcolor")) {
            if (self_st.tryClaimSlot(PROP_TEXT_FILL_COLOR, weight)) {
                self_st.has_text_fill_color = false;
            }
        } else if (c := parseGradColor(tfv)) {
            if (self_st.tryClaimSlot(PROP_TEXT_FILL_COLOR, weight)) {
                self_st.text_fill_color = c;
                self_st.has_text_fill_color = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-decoration") || std.ascii.eqlIgnoreCase(name, "text-decoration-line")) {
        const is_shorthand = std.ascii.eqlIgnoreCase(name, "text-decoration");
        let ul = false;
        let lt = false;
        let ol = false;
        let parsed_color: CssColor? = null;
        let parsed_thickness: f32 = 0.0;
        let dit = std.mem.tokenizeAny(u8, val, " \t\r\n");
        while (dtok := dit.next()) {
            if (std.ascii.eqlIgnoreCase(dtok, "underline")) {
                ul = true;
            } else if (std.ascii.eqlIgnoreCase(dtok, "line-through")) {
                lt = true;
            } else if (std.ascii.eqlIgnoreCase(dtok, "overline")) {
                ol = true;
            } else if (std.ascii.eqlIgnoreCase(dtok, "none")) {
                ul = false;
                lt = false;
                ol = false;
            } else if (is_shorthand) {
                if (std.ascii.eqlIgnoreCase(dtok, "solid") || std.ascii.eqlIgnoreCase(dtok, "double") ||
                    std.ascii.eqlIgnoreCase(dtok, "dotted") || std.ascii.eqlIgnoreCase(dtok, "dashed") ||
                    std.ascii.eqlIgnoreCase(dtok, "wavy") || std.ascii.eqlIgnoreCase(dtok, "auto")) {
                    // decoration style keyword
                } else if (px_v := parseGradPxToken(dtok)) {
                    if (px_v > 0.0) parsed_thickness = px_v;
                } else if (c := CssColor.parse(dtok)) {
                    parsed_color = c;
                }
            }
        }
        if (self_st.tryClaimSlot(PROP_TEXT_DECORATION, weight)) {
            self_st.text_decoration_underline = ul;
            self_st.text_decoration_line_through = lt;
            self_st.text_decoration_overline = ol;
        }
        if (is_shorthand) {
            if (pc := parsed_color) {
                if (self_st.tryClaimSlot(PROP_TEXT_DECORATION_COLOR, weight)) {
                    self_st.text_decoration_color = pc;
                    self_st.has_text_decoration_color = true;
                }
            }
            if (parsed_thickness > 0.0) {
                if (self_st.tryClaimSlot(PROP_TEXT_DECORATION_THICKNESS, weight)) {
                    self_st.text_decoration_thickness = parsed_thickness;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-decoration-color")) {
        if (c := CssColor.parse(std.mem.trim(u8, val, " \t\r\n"))) {
            if (self_st.tryClaimSlot(PROP_TEXT_DECORATION_COLOR, weight)) {
                self_st.text_decoration_color = c;
                self_st.has_text_decoration_color = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-decoration-thickness")) {
        if (px_v := parseGradPxToken(std.mem.trim(u8, val, " \t\r\n"))) {
            if (px_v > 0.0 && self_st.tryClaimSlot(PROP_TEXT_DECORATION_THICKNESS, weight)) {
                self_st.text_decoration_thickness = px_v;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "text-underline-offset")) {
        if (px_v := parseGradPxToken(std.mem.trim(u8, val, " \t\r\n"))) {
            if (self_st.tryClaimSlot(PROP_TEXT_UNDERLINE_OFFSET, weight)) {
                self_st.text_underline_offset = px_v;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "pointer-events")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_POINTER_EVENTS, weight)) {
            self_st.pointer_events_none = std.ascii.eqlIgnoreCase(tv, "none");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "isolation")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_ISOLATION, weight)) {
            self_st.isolation_isolate = std.ascii.eqlIgnoreCase(tv, "isolate");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-clip") || std.ascii.eqlIgnoreCase(name, "-webkit-background-clip")) {
        if (self_st.tryClaimSlot(PROP_BG_CLIP, weight)) {
            self_st.bg_clip_count = 0;
            let last_clip = BackgroundClip.BorderBox;
            let any_parsed = false;
            let cit = std.mem.splitScalar(u8, val, ',');
            while (seg := cit.next()) {
                const t = std.mem.trim(u8, seg, " \t\r\n");
                if (bc := BackgroundClip.parse(t)) {
                    last_clip = bc;
                    any_parsed = true;
                }
                if (self_st.bg_clip_count < 4) {
                    self_st.bg_clip_is_text[self_st.bg_clip_count] = std.ascii.eqlIgnoreCase(t, "text");
                    self_st.bg_clip_count += 1;
                }
            }
            if (any_parsed) {
                self_st.background_clip = last_clip;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "object-fit")) {
        if (ofit := ObjectFit.parse(val)) {
            if (self_st.tryClaimSlot(PROP_OBJECT_FIT, weight)) {
                self_st.object_fit = ofit;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "object-position")) {
        if (self_st.tryClaimSlot(PROP_OBJECT_POS, weight)) {
            self_st.object_pos = ObjectPos.parse(val, 0.5);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "object-view-box")) {
        if (ovb := ObjectViewBox.parse(val)) {
            if (self_st.tryClaimSlot(PROP_OBJECT_VIEW_BOX, weight)) {
                self_st.object_view_box = ovb;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-position")) {
        const tv_bp = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_bp, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
                self_st.bg_pos = self_st.parent_bg_pos;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv_bp, "initial") ||
            std.ascii.eqlIgnoreCase(tv_bp, "unset") ||
            std.ascii.eqlIgnoreCase(tv_bp, "revert") ||
            std.ascii.eqlIgnoreCase(tv_bp, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
                self_st.bg_pos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
            }
            return true;
        }
        if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
            self_st.bg_pos = ObjectPos.parseWithFont(val, 0.0, self_st.font_size_px);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-attachment")) {
        const ta = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(ta, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                self_st.bg_attachment_fixed = self_st.parent_bg_attachment_fixed;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(ta, "initial") ||
            std.ascii.eqlIgnoreCase(ta, "unset") ||
            std.ascii.eqlIgnoreCase(ta, "revert") ||
            std.ascii.eqlIgnoreCase(ta, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                self_st.bg_attachment_fixed = false;
            }
            return true;
        }
        if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
            let ait = std.mem.tokenizeAny(u8, ta, " \t\r\n,");
            if (a0 := ait.next()) {
                if (std.ascii.eqlIgnoreCase(a0, "fixed")) {
                    self_st.bg_attachment_fixed = true;
                } else if (std.ascii.eqlIgnoreCase(a0, "scroll") || std.ascii.eqlIgnoreCase(a0, "local")) {
                    self_st.bg_attachment_fixed = false;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-repeat")) {
        if (self_st.tryClaimSlot(PROP_BG_REPEAT, weight)) {
            const tr = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tr, "inherit")) {
                self_st.bg_repeat_x = self_st.parent_bg_repeat_x;
                self_st.bg_repeat_y = self_st.parent_bg_repeat_y;
            } else if (std.ascii.eqlIgnoreCase(tr, "initial") ||
                std.ascii.eqlIgnoreCase(tr, "unset") ||
                std.ascii.eqlIgnoreCase(tr, "revert") ||
                std.ascii.eqlIgnoreCase(tr, "revert-layer"))
            {
                self_st.bg_repeat_x = BgRepeatMode.Repeat;
                self_st.bg_repeat_y = BgRepeatMode.Repeat;
            } else if (std.ascii.eqlIgnoreCase(tr, "repeat-x")) {
                self_st.bg_repeat_x = BgRepeatMode.Repeat;
                self_st.bg_repeat_y = BgRepeatMode.NoRepeat;
            } else if (std.ascii.eqlIgnoreCase(tr, "repeat-y")) {
                self_st.bg_repeat_x = BgRepeatMode.NoRepeat;
                self_st.bg_repeat_y = BgRepeatMode.Repeat;
            } else {
                let rit = std.mem.tokenizeAny(u8, tr, " \t\r\n");
                if (r0 := rit.next()) {
                    if (m0 := BgRepeatMode.parseSingle(r0)) {
                        self_st.bg_repeat_x = m0;
                        if (r1 := rit.next()) {
                            self_st.bg_repeat_y = BgRepeatMode.parseSingle(r1) ?? m0;
                        } else {
                            self_st.bg_repeat_y = m0;
                        }
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-size")) {
        if (self_st.tryClaimSlot(PROP_BG_SIZE, weight)) {
            const trim_bs = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trim_bs, "contain")) {
                self_st.bg_size_kw = BgSizeKeyword.Contain;
                self_st.bg_size_w_kind = 0;
                self_st.bg_size_h_kind = 0;
            } else if (std.ascii.eqlIgnoreCase(trim_bs, "cover")) {
                self_st.bg_size_kw = BgSizeKeyword.Cover;
                self_st.bg_size_w_kind = 0;
                self_st.bg_size_h_kind = 0;
            } else {
                self_st.bg_size_kw = BgSizeKeyword.Auto;
                self_st.bg_size_w_kind = 0;
                self_st.bg_size_w_val = 0.0;
                self_st.bg_size_w_pct = 0.0;
                self_st.bg_size_h_kind = 0;
                self_st.bg_size_h_val = 0.0;
                self_st.bg_size_h_pct = 0.0;
                let bs_pos: usize = 0;
                if (s0 := nextCssValueToken(val, &bs_pos)) {
                    if (std.ascii.eqlIgnoreCase(s0, "auto")) {
                        self_st.bg_size_w_kind = 0;
                    } else if (s0.len > 0 && s0[s0.len - 1] == '%') {
                        if (p0 := std.fmt.parseFloat(f32, s0[0 .. s0.len - 1]) catch null) {
                            if (p0 >= 0.0) {
                                self_st.bg_size_w_kind = 2;
                                self_st.bg_size_w_val = p0;
                            }
                        }
                    } else if (v0 := parseGradPxToken(s0)) {
                        if (v0 >= 0.0) {
                            self_st.bg_size_w_kind = 1;
                            self_st.bg_size_w_val = v0;
                            if (v0 > 0.0) {
                                self_st.bg_gradient.tile_w = v0;
                                self_st.bg_gradient.tile_h = v0;
                            }
                        }
                    } else if (c0 := evalCalcLinearPxPct(s0, self_st.font_size_px, root_font_px)) {
                        if (c0.pct_ratio == 0.0) {
                            const cv0 = @max(0.0, c0.px);
                            self_st.bg_size_w_kind = 1;
                            self_st.bg_size_w_val = cv0;
                            self_st.bg_size_w_pct = 0.0;
                            if (cv0 > 0.0) {
                                self_st.bg_gradient.tile_w = cv0;
                                self_st.bg_gradient.tile_h = cv0;
                            }
                        } else if (c0.px == 0.0) {
                            self_st.bg_size_w_kind = 2;
                            self_st.bg_size_w_val = @max(0.0, c0.pct_ratio * 100.0);
                            self_st.bg_size_w_pct = 0.0;
                        } else {
                            // kind = 5: mixed calc(px + pct). val = px offset, pct = percentage in [0..100] (ratio * 100.0).
                            self_st.bg_size_w_kind = 5;
                            self_st.bg_size_w_val = c0.px;
                            self_st.bg_size_w_pct = c0.pct_ratio * 100.0;
                        }
                    } else if (lpa0 := LengthPercentageOrAuto.parse(s0)) {
                        if (!lpa0.is_auto && !lpa0.is_none && !lpa0.is_calc) {
                            const px0 = @max(0.0, lpa0.resolvePxWithWritingMode(0.0, self_st.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
                            self_st.bg_size_w_kind = 1;
                            self_st.bg_size_w_val = px0;
                            if (px0 > 0.0) {
                                self_st.bg_gradient.tile_w = px0;
                                self_st.bg_gradient.tile_h = px0;
                            }
                        }
                    }
                }
                if (s1 := nextCssValueToken(val, &bs_pos)) {
                    if (std.ascii.eqlIgnoreCase(s1, "auto")) {
                        self_st.bg_size_h_kind = 0;
                    } else if (s1.len > 0 && s1[s1.len - 1] == '%') {
                        if (p1 := std.fmt.parseFloat(f32, s1[0 .. s1.len - 1]) catch null) {
                            if (p1 >= 0.0) {
                                self_st.bg_size_h_kind = 2;
                                self_st.bg_size_h_val = p1;
                            }
                        }
                    } else if (v1 := parseGradPxToken(s1)) {
                        if (v1 >= 0.0) {
                            self_st.bg_size_h_kind = 1;
                            self_st.bg_size_h_val = v1;
                            if (v1 > 0.0) {
                                self_st.bg_gradient.tile_h = v1;
                            }
                        }
                    } else if (c1 := evalCalcLinearPxPct(s1, self_st.font_size_px, root_font_px)) {
                        if (c1.pct_ratio == 0.0) {
                            const cv1 = @max(0.0, c1.px);
                            self_st.bg_size_h_kind = 1;
                            self_st.bg_size_h_val = cv1;
                            self_st.bg_size_h_pct = 0.0;
                            if (cv1 > 0.0) {
                                self_st.bg_gradient.tile_h = cv1;
                            }
                        } else if (c1.px == 0.0) {
                            self_st.bg_size_h_kind = 2;
                            self_st.bg_size_h_val = @max(0.0, c1.pct_ratio * 100.0);
                            self_st.bg_size_h_pct = 0.0;
                        } else {
                            // kind = 5: mixed calc(px + pct). val = px offset, pct = percentage in [0..100] (ratio * 100.0).
                            self_st.bg_size_h_kind = 5;
                            self_st.bg_size_h_val = c1.px;
                            self_st.bg_size_h_pct = c1.pct_ratio * 100.0;
                        }
                    } else if (lpa1 := LengthPercentageOrAuto.parse(s1)) {
                        if (!lpa1.is_auto && !lpa1.is_none && !lpa1.is_calc) {
                            const px1 = @max(0.0, lpa1.resolvePxWithWritingMode(0.0, self_st.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
                            self_st.bg_size_h_kind = 1;
                            self_st.bg_size_h_val = px1;
                            if (px1 > 0.0) {
                                self_st.bg_gradient.tile_h = px1;
                            }
                        }
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-image")) {
        const trimmed_bg = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_bg, "none")) {
            if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                self_st.bg_image_url_len = 0;
                self_st.bg_filter_chain = FilterChain{};
                self_st.conic_gradient = ConicGradient{};
                self_st.bg_gradient = BgGradient{};
                self_st.bg_gradient_layer_idx = 0;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_bg, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                if (self_st.parent_bg_image_url_len > 0) {
                    const iclen = @min(self_st.parent_bg_image_url_len, self_st.bg_image_url_buf.len);
                    @memcpy(self_st.bg_image_url_buf[0..iclen], self_st.parent_bg_image_url_buf[0..iclen]);
                    self_st.bg_image_url_len = iclen;
                } else {
                    self_st.bg_image_url_len = 0;
                }
                self_st.conic_gradient = ConicGradient{};
                self_st.bg_gradient = BgGradient{};
                self_st.bg_gradient_layer_idx = 0;
            }
        } else {
            // Split top-level comma-separated background-image layers
            let layer_idx: usize = 0;
            let seg_start: usize = 0;
            let pdepth: usize = 0;
            let idx: usize = 0;
            let found_grad = false;
            let found_conic = false;
            let found_url = false;
            let found_bg_filter = false;
            let parsed_bg = BgGradient{};
            let parsed_bg_layer: usize = 0;
            let parsed_cg = ConicGradient{};
            let parsed_url: []const u8 = "";
            let parsed_sri: []const u8 = "";
            let parsed_bg_filter = FilterChain{};

            while (idx <= trimmed_bg.len) : (idx += 1) {
                const is_end = (idx == trimmed_bg.len);
                const c: u8 = if (is_end) 0 else trimmed_bg[idx];
                if (!is_end && c == '(') {
                    pdepth += 1;
                } else if (!is_end && c == ')') {
                    if (pdepth > 0) pdepth -= 1;
                } else if (is_end || (c == ',' && pdepth == 0)) {
                    const layer = std.mem.trim(u8, trimmed_bg[seg_start..idx], " \t\r\n");
                    if (layer.len > 0 && !std.ascii.eqlIgnoreCase(layer, "none")) {
                        let img_src = layer;
                        let layer_filter = FilterChain{};
                        let has_layer_filter = false;
                        if (fi := parseCssFilterImage(layer)) {
                            img_src = fi.image_str;
                            layer_filter = fi.chain;
                            has_layer_filter = true;
                        }
                        if (!found_conic) {
                            if (cg := ConicGradient.parse(img_src)) {
                                parsed_cg = cg;
                                found_conic = true;
                                if (has_layer_filter && !found_bg_filter) {
                                    parsed_bg_filter = layer_filter;
                                    found_bg_filter = true;
                                }
                            }
                        }
                        if (!found_grad) {
                            if (bg := BgGradient.parse(img_src)) {
                                parsed_bg = bg;
                                parsed_bg_layer = layer_idx;
                                found_grad = true;
                                if (has_layer_filter && !found_bg_filter) {
                                    parsed_bg_filter = layer_filter;
                                    found_bg_filter = true;
                                }
                            }
                        }
                        if (!found_url) {
                            if (u_pos := std.mem.indexOf(u8, img_src, "url(")) {
                                let up = u_pos + 4;
                                while (up < img_src.len && (img_src[up] == ' ' || img_src[up] == '\t' || img_src[up] == '\r' || img_src[up] == '\n')) : (up += 1) {}
                                let raw_u: []const u8 = "";
                                let after_u = up;
                                if (up < img_src.len && (img_src[up] == '"' || img_src[up] == '\'')) {
                                    const uq = img_src[up];
                                    up += 1;
                                    const us = up;
                                    while (up < img_src.len) : (up += 1) {
                                        if (img_src[up] == '\\' && up + 1 < img_src.len) {
                                            up += 1;
                                            continue;
                                        }
                                        if (img_src[up] == uq) break;
                                    }
                                    raw_u = std.mem.trim(u8, img_src[us..up], " \t\r\n");
                                    if (up < img_src.len && img_src[up] == uq) up += 1;
                                    after_u = up;
                                } else if (end_p := std.mem.indexOfScalarPos(u8, img_src, up, ')')) {
                                    raw_u = std.mem.trim(u8, img_src[up..end_p], " \t\r\n\"'");
                                    after_u = end_p + 1;
                                    const tail = std.mem.trim(u8, img_src[after_u..], " \t\r\n");
                                    if (tail.len > 0 && !std.mem.startsWith(u8, tail, "integrity(")) {
                                        return true;
                                    }
                                }
                                if (raw_u.len > 0) {
                                    parsed_url = raw_u;
                                    // Check for integrity("...") modifier inside url(...)
                                    const mod_tail = img_src[after_u..];
                                    if (ip_opt := std.mem.indexOf(u8, mod_tail, "integrity(")) {
                                        let ip = ip_opt + 10;
                                        while (ip < mod_tail.len && (mod_tail[ip] == ' ' || mod_tail[ip] == '\t' || mod_tail[ip] == '\r' || mod_tail[ip] == '\n')) : (ip += 1) {}
                                        if (ip < mod_tail.len && (mod_tail[ip] == '"' || mod_tail[ip] == '\'')) {
                                            const iq = mod_tail[ip];
                                            ip += 1;
                                            const hs = ip;
                                            while (ip < mod_tail.len && mod_tail[ip] != iq) : (ip += 1) {}
                                            if (ip < mod_tail.len) {
                                                parsed_sri = std.mem.trim(u8, mod_tail[hs..ip], " \t\r\n");
                                            }
                                        }
                                    }
                                    found_url = true;
                                    if (has_layer_filter && !found_bg_filter) {
                                        parsed_bg_filter = layer_filter;
                                        found_bg_filter = true;
                                    }
                                }
                            }
                        }
                    }
                    layer_idx += 1;
                    seg_start = idx + 1;
                }
            }
            if (found_conic || found_grad || found_url) {
                if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    self_st.bg_filter_chain = if (found_bg_filter) parsed_bg_filter else FilterChain{};
                    if (found_conic) {
                        self_st.conic_gradient = parsed_cg;
                        self_st.bg_gradient = BgGradient{};
                        self_st.bg_image_url_len = 0;
                    } else if (found_grad) {
                        // Preserve previously set background-size if gradient itself didn't specify one
                        if (parsed_bg.tile_w <= 0.0 && self_st.bg_gradient.tile_w > 0.0) {
                            parsed_bg.tile_w = self_st.bg_gradient.tile_w;
                            parsed_bg.tile_h = self_st.bg_gradient.tile_h;
                        }
                        self_st.bg_gradient = parsed_bg;
                        self_st.bg_gradient_layer_idx = parsed_bg_layer;
                        self_st.conic_gradient = ConicGradient{};
                        self_st.bg_image_url_len = 0;
                    } else if (found_url) {
                        let clen = @min(parsed_url.len, self_st.bg_image_url_buf.len);
                        @memcpy(self_st.bg_image_url_buf[0..clen], parsed_url[0..clen]);
                        if (parsed_sri.len > 0 && clen + 1 + parsed_sri.len <= self_st.bg_image_url_buf.len) {
                            self_st.bg_image_url_buf[clen] = '\t';
                            clen += 1;
                            @memcpy(self_st.bg_image_url_buf[clen .. clen + parsed_sri.len], parsed_sri);
                            clen += @as(@TypeOf(clen), @intCast(parsed_sri.len));
                        }
                        self_st.bg_image_url_len = clen;
                        self_st.conic_gradient = ConicGradient{};
                        self_st.bg_gradient = BgGradient{};
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "contain")) {
        if (self_st.tryClaimSlot(PROP_CONTAIN, weight)) {
            let cs = false;
            let cl = false;
            let cp = false;
            let csz = false;
            let cisz = false;
            let cit = std.mem.tokenizeAny(u8, val, " \t\r\n");
            while (ctok := cit.next()) {
                if (std.ascii.eqlIgnoreCase(ctok, "style")) {
                    cs = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "layout")) {
                    cl = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "paint")) {
                    cp = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "size")) {
                    csz = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "inline-size")) {
                    cisz = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "content")) {
                    cl = true;
                    cp = true;
                    cs = true;
                } else if (std.ascii.eqlIgnoreCase(ctok, "strict")) {
                    csz = true;
                    cl = true;
                    cp = true;
                    cs = true;
                }
            }
            self_st.contain_style = cs;
            self_st.contain_layout = cl;
            self_st.contain_paint = cp;
            self_st.contain_size = csz;
            self_st.contain_inline_size = cisz;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "content-visibility")) {
        const tr_cv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tr_cv, "hidden")) {
            if (self_st.tryClaimSlot(PROP_CONTAIN, weight)) {
                self_st.contain_size = true;
                self_st.contain_layout = true;
                self_st.contain_paint = true;
                self_st.contain_style = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "container-type")) {
        const cvt = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(cvt, "inherit")) {
            if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                self_st.container_type = self_st.parent_container_type;
            }
        } else if (std.ascii.eqlIgnoreCase(cvt, "initial") ||
            std.ascii.eqlIgnoreCase(cvt, "unset") ||
            std.ascii.eqlIgnoreCase(cvt, "revert"))
        {
            if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                self_st.container_type = ContainerType.Normal;
            }
        } else if (ct := ContainerType.parse(cvt)) {
            if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                self_st.container_type = ct;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "container-name")) {
        const cn = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(cn, "inherit")) {
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                const clen = @min(self_st.parent_container_name_len, self_st.container_name_buf.len);
                if (clen > 0) {
                    @memcpy(self_st.container_name_buf[0..clen], self_st.parent_container_name_buf[0..clen]);
                }
                self_st.container_name_len = clen;
            }
        } else if (cn.len == 0 ||
            std.ascii.eqlIgnoreCase(cn, "none") ||
            std.ascii.eqlIgnoreCase(cn, "initial") ||
            std.ascii.eqlIgnoreCase(cn, "unset") ||
            std.ascii.eqlIgnoreCase(cn, "revert"))
        {
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                self_st.container_name_len = 0;
            }
        } else {
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                const clen = @min(cn.len, self_st.container_name_buf.len);
                @memcpy(self_st.container_name_buf[0..clen], cn[0..clen]);
                self_st.container_name_len = clen;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "container")) {
        const cv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(cv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                const clen = @min(self_st.parent_container_name_len, self_st.container_name_buf.len);
                if (clen > 0) {
                    @memcpy(self_st.container_name_buf[0..clen], self_st.parent_container_name_buf[0..clen]);
                }
                self_st.container_name_len = clen;
            }
            if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                self_st.container_type = self_st.parent_container_type;
            }
            return true;
        }
        if (slash := std.mem.indexOfScalar(u8, cv, '/')) {
            const name_part = std.mem.trim(u8, cv[0..slash], " \t\r\n");
            const type_part = std.mem.trim(u8, cv[slash + 1 ..], " \t\r\n");
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                if (name_part.len == 0 ||
                    std.ascii.eqlIgnoreCase(name_part, "none") ||
                    std.ascii.eqlIgnoreCase(name_part, "initial") ||
                    std.ascii.eqlIgnoreCase(name_part, "unset") ||
                    std.ascii.eqlIgnoreCase(name_part, "revert"))
                {
                    self_st.container_name_len = 0;
                } else {
                    const clen = @min(name_part.len, self_st.container_name_buf.len);
                    @memcpy(self_st.container_name_buf[0..clen], name_part[0..clen]);
                    self_st.container_name_len = clen;
                }
            }
            if (std.ascii.eqlIgnoreCase(type_part, "initial") ||
                std.ascii.eqlIgnoreCase(type_part, "unset") ||
                std.ascii.eqlIgnoreCase(type_part, "revert"))
            {
                if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    self_st.container_type = ContainerType.Normal;
                }
            } else if (ct := ContainerType.parse(type_part)) {
                if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                    self_st.container_type = ct;
                }
            }
        } else {
            if (self_st.tryClaimSlot(PROP_CONTAINER_NAME, weight)) {
                if (cv.len == 0 ||
                    std.ascii.eqlIgnoreCase(cv, "none") ||
                    std.ascii.eqlIgnoreCase(cv, "initial") ||
                    std.ascii.eqlIgnoreCase(cv, "unset") ||
                    std.ascii.eqlIgnoreCase(cv, "revert"))
                {
                    self_st.container_name_len = 0;
                } else {
                    const clen = @min(cv.len, self_st.container_name_buf.len);
                    @memcpy(self_st.container_name_buf[0..clen], cv[0..clen]);
                    self_st.container_name_len = clen;
                }
            }
            if (self_st.tryClaimSlot(PROP_CONTAINER_TYPE, weight)) {
                self_st.container_type = ContainerType.Normal;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "fill")) {
        const fv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(fv, "none")) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.background_color = CssColor.rgba(0, 0, 0, 0);
                self_st.has_fill_current_color = false;
                self_st.has_fill_none = true;
            }
        } else if (std.ascii.eqlIgnoreCase(fv, "currentcolor")) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.background_color = self_st.color;
                self_st.has_fill_current_color = true;
                self_st.has_fill_none = false;
            }
        } else if (c_opt := CssColor.parse(fv)) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.background_color = c_opt;
                self_st.has_fill_current_color = false;
                self_st.has_fill_none = false;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "cx")) {
        if (self_st.tryClaimSlot(PROP_SVG_CX, weight)) {
            self_st.svg_cx = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "cy")) {
        if (self_st.tryClaimSlot(PROP_SVG_CY, weight)) {
            self_st.svg_cy = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "r")) {
        if (self_st.tryClaimSlot(PROP_SVG_R, weight)) {
            self_st.svg_r = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "rx")) {
        if (self_st.tryClaimSlot(PROP_SVG_RX, weight)) {
            self_st.svg_rx = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "ry")) {
        if (self_st.tryClaimSlot(PROP_SVG_RY, weight)) {
            self_st.svg_ry = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "x")) {
        if (self_st.tryClaimSlot(PROP_SVG_X, weight)) {
            self_st.svg_x = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "y")) {
        if (self_st.tryClaimSlot(PROP_SVG_Y, weight)) {
            self_st.svg_y = std.mem.trim(u8, val, " \t\r\n");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "stroke-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_SVG_STROKE_WIDTH, weight)) {
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                self_st.svg_stroke_width = "";
            } else if (!std.ascii.eqlIgnoreCase(tv, "inherit")) {
                self_st.svg_stroke_width = tv;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "content")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "normal") || std.ascii.eqlIgnoreCase(tv, "none") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_CONTENT, weight)) {
                self_st.content_url = "";
                self_st.content_filter_chain = FilterChain{};
            }
            return true;
        }
        if (fi := parseCssFilterImage(tv)) {
            if (u := extractFirstCssUrl(fi.image_str)) {
                if (self_st.tryClaimSlot(PROP_CONTENT, weight)) {
                    self_st.content_url = u;
                    self_st.content_filter_chain = fi.chain;
                }
            }
            return true;
        }
        if (tv.len >= 5 && std.ascii.startsWithIgnoreCase(tv, "url(")) {
            if (end_p := std.mem.lastIndexOfScalar(u8, tv, ')')) {
                if (end_p >= 4) {
                    const raw_u = std.mem.trim(u8, tv[4..end_p], " \t\r\n\"'");
                    if (self_st.tryClaimSlot(PROP_CONTENT, weight)) {
                        self_st.content_url = raw_u;
                        self_st.content_filter_chain = FilterChain{};
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "background-color") || std.ascii.eqlIgnoreCase(name, "background")) {
        const trimmed_bg = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(name, "background")) {
            if (isCssWideKeyword(trimmed_bg)) {
                if (std.ascii.eqlIgnoreCase(trimmed_bg, "inherit")) {
                    if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                        self_st.has_bg_light_dark = false;
                        self_st.background_color = self_st.parent_bg_color;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        if (self_st.parent_bg_image_url_len > 0) {
                            const iclen = @min(self_st.parent_bg_image_url_len, self_st.bg_image_url_buf.len);
                            @memcpy(self_st.bg_image_url_buf[0..iclen], self_st.parent_bg_image_url_buf[0..iclen]);
                            self_st.bg_image_url_len = iclen;
                        } else {
                            self_st.bg_image_url_len = 0;
                        }
                        self_st.conic_gradient = ConicGradient{};
                        self_st.bg_gradient = BgGradient{};
                        self_st.bg_gradient_layer_idx = 0;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                        self_st.bg_repeat_x = self_st.parent_bg_repeat_x;
                        self_st.bg_repeat_y = self_st.parent_bg_repeat_y;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
                        self_st.bg_pos = self_st.parent_bg_pos;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                        self_st.bg_attachment_fixed = self_st.parent_bg_attachment_fixed;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_SIZE, weight)) {
                        self_st.bg_size_kw = self_st.parent_bg_size_kw;
                        self_st.bg_size_w_kind = self_st.parent_bg_size_w_kind;
                        self_st.bg_size_w_val = self_st.parent_bg_size_w_val;
                        self_st.bg_size_w_pct = self_st.parent_bg_size_w_pct;
                        self_st.bg_size_h_kind = self_st.parent_bg_size_h_kind;
                        self_st.bg_size_h_val = self_st.parent_bg_size_h_val;
                        self_st.bg_size_h_pct = self_st.parent_bg_size_h_pct;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_CLIP, weight)) {
                        self_st.background_clip = self_st.parent_bg_clip;
                        self_st.bg_clip_count = 1;
                        self_st.bg_clip_is_text[0] = (self_st.parent_bg_clip == BackgroundClip.Text);
                    }
                } else {
                    if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                        self_st.has_bg_light_dark = false;
                        self_st.background_color = CssColor.rgba(0, 0, 0, 0);
                    }
                    if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        self_st.bg_image_url_len = 0;
                        self_st.conic_gradient = ConicGradient{};
                        self_st.bg_gradient = BgGradient{};
                        self_st.bg_gradient_layer_idx = 0;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                        self_st.bg_repeat_x = BgRepeatMode.Repeat;
                        self_st.bg_repeat_y = BgRepeatMode.Repeat;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
                        self_st.bg_pos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
                    }
                    if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                        self_st.bg_attachment_fixed = false;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_SIZE, weight)) {
                        self_st.bg_size_kw = BgSizeKeyword.Auto;
                        self_st.bg_size_w_kind = 0;
                        self_st.bg_size_w_val = 0.0;
                        self_st.bg_size_w_pct = 0.0;
                        self_st.bg_size_h_kind = 0;
                        self_st.bg_size_h_val = 0.0;
                        self_st.bg_size_h_pct = 0.0;
                    }
                    if (self_st.tryClaimSlot(PROP_BG_CLIP, weight)) {
                        self_st.background_clip = BackgroundClip.BorderBox;
                        self_st.bg_clip_count = 0;
                        self_st.bg_clip_is_text[0] = false;
                    }
                }
                return true;
            }
            // Detect top-level `/ <bg-size>` in `background` shorthand (e.g. `center / 0 0`)
            let has_zero_bg_size = false;
            let slash_pos: usize? = null;
            let p_depth: usize = 0;
            let in_sq = false;
            let in_dq = false;
            let si: usize = 0;
            while (si < trimmed_bg.len) : (si += 1) {
                const ch = trimmed_bg[si];
                if (in_sq) {
                    if (ch == '\\' && si + 1 < trimmed_bg.len) { si += 1; continue; }
                    if (ch == '\'') in_sq = false;
                    continue;
                }
                if (in_dq) {
                    if (ch == '\\' && si + 1 < trimmed_bg.len) { si += 1; continue; }
                    if (ch == '"') in_dq = false;
                    continue;
                }
                if (ch == '\'') { in_sq = true; continue; }
                if (ch == '"') { in_dq = true; continue; }
                if (ch == '(') { p_depth += 1; continue; }
                if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
                if (ch == '/' && p_depth == 0) {
                    slash_pos = si;
                    break;
                }
            }
            if (sp := slash_pos) {
                const after_slash = std.mem.trim(u8, trimmed_bg[sp + 1 ..], " \t\r\n");
                let sit = std.mem.tokenizeAny(u8, after_slash, " \t\r\n,");
                if (s0 := sit.next()) {
                    if (s0.len > 0 && s0[s0.len - 1] == '%') {
                        if (p0 := std.fmt.parseFloat(f32, s0[0 .. s0.len - 1]) catch null) {
                            if (p0 == 0.0) has_zero_bg_size = true;
                        }
                    } else if (v0 := parseGradPxToken(s0)) {
                        if (v0 == 0.0) has_zero_bg_size = true;
                    }
                }
                if (s1 := sit.next()) {
                    if (s1.len > 0 && s1[s1.len - 1] == '%') {
                        if (p1 := std.fmt.parseFloat(f32, s1[0 .. s1.len - 1]) catch null) {
                            if (p1 == 0.0) has_zero_bg_size = true;
                        }
                    } else if (v1 := parseGradPxToken(s1)) {
                        if (v1 == 0.0) has_zero_bg_size = true;
                    }
                }
            }

            // Scan top-level shorthand tokens for url(...), filter(...), repeat, attachment, clip, and position.
            let found_url: []const u8 = "";
            let found_bg_filter = FilterChain{};
            let has_bg_filter = false;
            let has_repeat = false;
            let parsed_rep_x = BgRepeatMode.Repeat;
            let parsed_rep_y = BgRepeatMode.Repeat;
            let rep_tok_count: u8 = 0;
            let has_attach = false;
            let parsed_attach_fixed = false;
            let has_clip = false;
            let parsed_clip = BackgroundClip.BorderBox;
            let has_pos = false;
            let pos_buf: [128]u8 = [0; 128];
            let pos_len: usize = 0;

            const scan_slice = if (sp := slash_pos) trimmed_bg[0..sp] else trimmed_bg;
            let tok_pos: usize = 0;
            while (tok := nextCssValueToken(scan_slice, &tok_pos)) {
                if (tok.len == 0) continue;
                if (found_url.len == 0) {
                    if (fi := parseCssFilterImage(tok)) {
                        if (u := extractFirstCssUrl(fi.image_str)) {
                            if (u.len > 0) {
                                found_url = u;
                                found_bg_filter = fi.chain;
                                has_bg_filter = true;
                            }
                        }
                        continue;
                    }
                }
                if (found_url.len == 0 && tok.len >= 5 && std.ascii.startsWithIgnoreCase(tok, "url(") && tok[tok.len - 1] == ')') {
                    const inner_u = std.mem.trim(u8, tok[4 .. tok.len - 1], " \t\r\n\"'");
                    if (inner_u.len > 0) {
                        found_url = inner_u;
                    }
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "repeat-x")) {
                    parsed_rep_x = BgRepeatMode.Repeat;
                    parsed_rep_y = BgRepeatMode.NoRepeat;
                    has_repeat = true;
                    rep_tok_count = 2;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "repeat-y")) {
                    parsed_rep_x = BgRepeatMode.NoRepeat;
                    parsed_rep_y = BgRepeatMode.Repeat;
                    has_repeat = true;
                    rep_tok_count = 2;
                    continue;
                }
                if (rm := BgRepeatMode.parseSingle(tok)) {
                    if (rep_tok_count == 0) {
                        parsed_rep_x = rm;
                        parsed_rep_y = rm;
                        rep_tok_count = 1;
                    } else if (rep_tok_count == 1) {
                        parsed_rep_y = rm;
                        rep_tok_count = 2;
                    }
                    has_repeat = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "fixed")) {
                    parsed_attach_fixed = true;
                    has_attach = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "scroll") || std.ascii.eqlIgnoreCase(tok, "local")) {
                    parsed_attach_fixed = false;
                    has_attach = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "border-box")) {
                    parsed_clip = BackgroundClip.BorderBox;
                    has_clip = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "padding-box")) {
                    parsed_clip = BackgroundClip.PaddingBox;
                    has_clip = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "content-box")) {
                    parsed_clip = BackgroundClip.ContentBox;
                    has_clip = true;
                    continue;
                }
                if (std.ascii.eqlIgnoreCase(tok, "text")) {
                    parsed_clip = BackgroundClip.Text;
                    has_clip = true;
                    continue;
                }
                const is_pos_kw = std.ascii.eqlIgnoreCase(tok, "left")
                    || std.ascii.eqlIgnoreCase(tok, "right")
                    || std.ascii.eqlIgnoreCase(tok, "top")
                    || std.ascii.eqlIgnoreCase(tok, "bottom")
                    || std.ascii.eqlIgnoreCase(tok, "center");
                const is_pos_num = (tok[0] >= '0' && tok[0] <= '9')
                    || tok[0] == '+' || tok[0] == '-' || tok[0] == '.';
                if (is_pos_kw || is_pos_num) {
                    if (pos_len > 0 && pos_len + 1 < pos_buf.len) {
                        pos_buf[pos_len] = ' ';
                        pos_len += 1;
                    }
                    const copy_n = @min(tok.len, pos_buf.len - pos_len);
                    if (copy_n > 0) {
                        @memcpy(pos_buf[pos_len .. pos_len + copy_n], tok[0..copy_n]);
                        pos_len += copy_n;
                        has_pos = true;
                    }
                }
            }

            let has_img = false;
            if (has_zero_bg_size) {
                if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    self_st.bg_image_url_len = 0;
                    self_st.conic_gradient = ConicGradient{};
                    self_st.bg_gradient = BgGradient{};
                    self_st.bg_gradient_layer_idx = 0;
                }
                has_img = true;
            } else if (cg := ConicGradient.parse(trimmed_bg)) {
                if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    self_st.conic_gradient = cg;
                    self_st.bg_gradient = BgGradient{};
                    self_st.bg_image_url_len = 0;
                }
                has_img = true;
            } else if (bg := BgGradient.parse(trimmed_bg)) {
                if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    self_st.bg_gradient = bg;
                    self_st.bg_gradient_layer_idx = 0;
                    self_st.conic_gradient = ConicGradient{};
                    self_st.bg_image_url_len = 0;
                }
                has_img = true;
            } else if (found_url.len > 0) {
                if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    const clen = @min(found_url.len, self_st.bg_image_url_buf.len);
                    @memcpy(self_st.bg_image_url_buf[0..clen], found_url[0..clen]);
                    self_st.bg_image_url_len = clen;
                    self_st.bg_filter_chain = if (has_bg_filter) found_bg_filter else FilterChain{};
                    self_st.conic_gradient = ConicGradient{};
                    self_st.bg_gradient = BgGradient{};
                    self_st.bg_gradient_layer_idx = 0;
                }
                has_img = true;
            }

            let has_color = false;
            if (ld := parseLightDarkPairFromShorthand(trimmed_bg)) {
                if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    self_st.has_bg_light_dark = true;
                    self_st.bg_light_color = ld.light;
                    self_st.bg_dark_color = ld.dark;
                    self_st.background_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
                }
                has_color = true;
            } else if (c := parseColorTokenFromShorthand(trimmed_bg)) {
                if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    self_st.has_bg_light_dark = false;
                    self_st.background_color = c;
                }
                has_color = true;
            }

            const has_any_bg = has_color || has_img || has_repeat || has_attach || has_pos || has_clip
                || slash_pos != null
                || std.ascii.eqlIgnoreCase(trimmed_bg, "none")
                || prop_has_var;
            if (has_any_bg) {
                if (!has_color) {
                    if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                        self_st.has_bg_light_dark = false;
                        self_st.background_color = CssColor.rgba(0, 0, 0, 0);
                    }
                }
                if (!has_img) {
                    if (self_st.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                        self_st.bg_image_url_len = 0;
                        self_st.conic_gradient = ConicGradient{};
                        self_st.bg_gradient = BgGradient{};
                        self_st.bg_gradient_layer_idx = 0;
                    }
                }
                if (self_st.tryClaimSlot(PROP_BG_REPEAT, weight)) {
                    self_st.bg_repeat_x = if (has_repeat) parsed_rep_x else BgRepeatMode.Repeat;
                    self_st.bg_repeat_y = if (has_repeat) parsed_rep_y else BgRepeatMode.Repeat;
                }
                if (self_st.tryClaimSlot(PROP_BG_POS, weight)) {
                    self_st.bg_pos = if (has_pos)
                        ObjectPos.parseWithFont(pos_buf[0..pos_len], 0.0, self_st.font_size_px)
                    else
                        ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
                }
                if (self_st.tryClaimSlot(PROP_BG_ATTACHMENT, weight)) {
                    self_st.bg_attachment_fixed = if (has_attach) parsed_attach_fixed else false;
                }
                if (self_st.tryClaimSlot(PROP_BG_CLIP, weight)) {
                    const final_clip = if (has_clip) parsed_clip else BackgroundClip.BorderBox;
                    self_st.background_clip = final_clip;
                    if (final_clip == BackgroundClip.Text) {
                        self_st.bg_clip_count = 1;
                        self_st.bg_clip_is_text[0] = true;
                    } else {
                        self_st.bg_clip_count = 0;
                        self_st.bg_clip_is_text[0] = false;
                    }
                }
                if (self_st.tryClaimSlot(PROP_BG_SIZE, weight)) {
                    self_st.bg_size_kw = BgSizeKeyword.Auto;
                    self_st.bg_size_w_kind = 0;
                    self_st.bg_size_w_val = 0.0;
                    self_st.bg_size_w_pct = 0.0;
                    self_st.bg_size_h_kind = 0;
                    self_st.bg_size_h_val = 0.0;
                    self_st.bg_size_h_pct = 0.0;
                    if (sp := slash_pos) {
                        const after_s = std.mem.trim(u8, trimmed_bg[sp + 1 ..], " \t\r\n");
                        let bsit = std.mem.tokenizeAny(u8, after_s, " \t\r\n,");
                        if (b0 := bsit.next()) {
                            if (std.ascii.eqlIgnoreCase(b0, "contain")) {
                                self_st.bg_size_kw = BgSizeKeyword.Contain;
                            } else if (std.ascii.eqlIgnoreCase(b0, "cover")) {
                                self_st.bg_size_kw = BgSizeKeyword.Cover;
                            } else if (!std.ascii.eqlIgnoreCase(b0, "auto")) {
                                if (b0.len > 0 && b0[b0.len - 1] == '%') {
                                    if (p0 := std.fmt.parseFloat(f32, b0[0 .. b0.len - 1]) catch null) {
                                        if (p0 >= 0.0) { self_st.bg_size_w_kind = 2; self_st.bg_size_w_val = p0; }
                                    }
                                } else if (v0 := parseGradPxToken(b0)) {
                                    if (v0 >= 0.0) { self_st.bg_size_w_kind = 1; self_st.bg_size_w_val = v0; }
                                }
                                if (b1 := bsit.next()) {
                                    if (!std.ascii.eqlIgnoreCase(b1, "auto")) {
                                        if (b1.len > 0 && b1[b1.len - 1] == '%') {
                                            if (p1 := std.fmt.parseFloat(f32, b1[0 .. b1.len - 1]) catch null) {
                                                if (p1 >= 0.0) { self_st.bg_size_h_kind = 2; self_st.bg_size_h_val = p1; }
                                            }
                                        } else if (v1 := parseGradPxToken(b1)) {
                                            if (v1 >= 0.0) { self_st.bg_size_h_kind = 1; self_st.bg_size_h_val = v1; }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_bg, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = false;
                self_st.background_color = self_st.parent_bg_color;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_bg, "initial") ||
            std.ascii.eqlIgnoreCase(trimmed_bg, "unset") ||
            std.ascii.eqlIgnoreCase(trimmed_bg, "revert") ||
            std.ascii.eqlIgnoreCase(trimmed_bg, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = false;
                self_st.background_color = CssColor.rgba(0, 0, 0, 0);
            }
            return true;
        }
        if (ld := parseSystemOrLightDarkPair(val)) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = true;
                self_st.bg_light_color = ld.light;
                self_st.bg_dark_color = ld.dark;
                self_st.background_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
            }
        } else if (std.ascii.eqlIgnoreCase(trimmed_bg, "currentcolor")) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = false;
                self_st.background_color = self_st.color;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = false;
                self_st.background_color = c;
            }
        } else if (prop_has_var) {
            if (self_st.tryClaimSlot(PROP_BG_COLOR, weight)) {
                self_st.has_bg_light_dark = false;
                self_st.background_color = CssColor.rgba(0, 0, 0, 0);
            }
        }
        return true;
    }
    return false;
}
