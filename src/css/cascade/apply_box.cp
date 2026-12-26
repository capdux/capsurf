// src/css/cascade/apply_box.cp
// Box model, sizing, margin/padding, border, outline, clip/clip-path, and inset property handlers.

import { CssColor, CssLength } from "cap:css";
import {
    ListStylePosition,
    ListStyleType,
    decodeCssStringInto,
    parseQuotesPair,
    CornerShape,
    parseCounterOps,
    Display,
    Visibility,
    BoxSizing,
    CssPosition,
    cascadeViewportW,
    cascadeViewportH,
    cascadeRootLhPx,
    parseViewportLength,
    resolveViewportUnitPx,
    PROP_DISPLAY,
    PROP_VISIBILITY,
    PROP_BOX_SIZING,
    PROP_POSITION,
    PROP_WIDTH,
    PROP_HEIGHT,
    PROP_MIN_WIDTH,
    PROP_MIN_HEIGHT,
    PROP_MAX_WIDTH,
    PROP_MAX_HEIGHT,
    PROP_MARGIN_TOP,
    PROP_MARGIN_RIGHT,
    PROP_MARGIN_BOTTOM,
    PROP_MARGIN_LEFT,
    PROP_PADDING_TOP,
    PROP_PADDING_RIGHT,
    PROP_PADDING_BOTTOM,
    PROP_PADDING_LEFT,
    PROP_BORDER_TOP,
    PROP_BORDER_RIGHT,
    PROP_BORDER_BOTTOM,
    PROP_BORDER_LEFT,
    PROP_TOP,
    PROP_RIGHT,
    PROP_BOTTOM,
    PROP_LEFT,
    PROP_BORDER_COLOR,
    PROP_BORDER_RADIUS,
    PROP_CLIP,
    PROP_CLIP_PATH,
    PROP_OUTLINE_WIDTH,
    PROP_OUTLINE_COLOR,
    PROP_OUTLINE_STYLE,
    PROP_OUTLINE_OFFSET,
    PROP_BORDER_TOP_COLOR,
    PROP_BORDER_RIGHT_COLOR,
    PROP_BORDER_BOTTOM_COLOR,
    PROP_BORDER_LEFT_COLOR,
    PROP_BORDER_TL_RADIUS,
    PROP_BORDER_TR_RADIUS,
    PROP_BORDER_BR_RADIUS,
    PROP_BORDER_BL_RADIUS,
    PROP_CORNER_SHAPE,
    PROP_BOX_SHADOW,
    PROP_COUNTER_RESET,
    PROP_COUNTER_INCREMENT,
    PROP_COUNTER_SET,
    PROP_LIST_STYLE_TYPE,
    PROP_LIST_STYLE_POSITION,
    PROP_LIST_STYLE_IMAGE,
    PROP_QUOTES,
    PROP_ZOOM,
    PROP_BORDER_TOP_STYLE,
    PROP_BORDER_RIGHT_STYLE,
    PROP_BORDER_BOTTOM_STYLE,
    PROP_BORDER_LEFT_STYLE,
    ParsedBorderWidth,
    nextCssValueToken,
} from "./types.cp";
import {
    LegacyClipRect,
    ClipRefBox,
    ClipPathInset,
    ClipPathKind,
    ClipPath,
    CssBoxShadow,
    LengthPercentageOrAuto,
    parseBorderStyleKeyword,
    parseSingleBorderWidth,
    parseBorderShorthand,
    parseLightDarkPairFromShorthand,
    parseBoxQuad,
    parseBorderWidthToken,
    parseColorTokenFromShorthand,
} from "./values.cp";
import { findClipClosingParen, parseCornerRadiusPair, parseClipRefBox, parseClipPathValue } from "./shapes_grad.cp";

pub fn applyBoxProperty(self_st: *auto, name: []const u8, val: []const u8, weight: u64, root_font_px: f32): bool {
    if (std.ascii.eqlIgnoreCase(name, "all")) {
        self_st.has_all_shorthand = true;
        return true;
    }

    if (std.ascii.eqlIgnoreCase(name, "display")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_DISPLAY, weight)) {
                self_st.display = self_st.parent_display;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_DISPLAY, weight)) {
                self_st.display = Display.inlineFlow();
            }
            return true;
        }
        if (d := Display.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_DISPLAY, weight)) {
                self_st.display = d;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "visibility")) {
        if (v := Visibility.parse(val)) {
            if (self_st.tryClaimSlot(PROP_VISIBILITY, weight)) {
                self_st.visibility = v;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "list-style-type")) {
        const trimmed_lt = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_lt, "inherit")) return true;
        if (std.ascii.eqlIgnoreCase(trimmed_lt, "initial") || std.ascii.eqlIgnoreCase(trimmed_lt, "unset") || std.ascii.eqlIgnoreCase(trimmed_lt, "revert")) {
            if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                self_st.list_style_type = ListStyleType.Disc;
                self_st.has_list_style_string = false;
                self_st.list_style_string_len = 0;
                self_st.custom_list_style_len = 0;
            }
            return true;
        }
        if (trimmed_lt.len >= 2 && ((trimmed_lt[0] == '"' && trimmed_lt[trimmed_lt.len - 1] == '"') || (trimmed_lt[0] == '\'' && trimmed_lt[trimmed_lt.len - 1] == '\''))) {
            if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                const inner = trimmed_lt[1 .. trimmed_lt.len - 1];
                self_st.list_style_string_len = decodeCssStringInto(inner, self_st.list_style_string_buf[0..]);
                self_st.has_list_style_string = true;
                self_st.custom_list_style_len = 0;
                self_st.list_style_type = ListStyleType.Decimal;
            }
        } else if (lt := ListStyleType.parse(trimmed_lt)) {
            if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                self_st.list_style_type = lt;
                self_st.has_list_style_string = false;
                self_st.list_style_string_len = 0;
                self_st.custom_list_style_len = 0;
            }
        } else if (trimmed_lt.len > 0 && trimmed_lt.len <= 32 && std.mem.indexOfAny(u8, trimmed_lt, " \t\r\n\"'") == null) {
            if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                std.mem.copyForwards(u8, self_st.custom_list_style_buf[0..trimmed_lt.len], trimmed_lt);
                self_st.custom_list_style_len = trimmed_lt.len;
                self_st.has_list_style_string = false;
                self_st.list_style_string_len = 0;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
        if (lp := ListStylePosition.parse(val)) {
            if (self_st.tryClaimSlot(PROP_LIST_STYLE_POSITION, weight)) {
                self_st.list_style_position = lp;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "list-style-image")) {
        const trimmed_li = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_li, "inherit")) return true;
        if (self_st.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
            if (trimmed_li.len == 0 || std.ascii.eqlIgnoreCase(trimmed_li, "none") || std.ascii.eqlIgnoreCase(trimmed_li, "initial") || std.ascii.eqlIgnoreCase(trimmed_li, "unset")) {
                self_st.has_list_style_image = false;
            } else {
                self_st.has_list_style_image = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "quotes")) {
        const trimmed_q = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_q, "inherit")) return true;
        if (self_st.tryClaimSlot(PROP_QUOTES, weight)) {
            if (parseQuotesPair(trimmed_q, &self_st.quote_open_buf, &self_st.quote_open_len, &self_st.quote_close_buf, &self_st.quote_close_len)) {
                self_st.has_quotes = true;
            } else {
                self_st.has_quotes = false;
                self_st.quote_open_len = 0;
                self_st.quote_close_len = 0;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "zoom")) {
        const trimmed_z = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_ZOOM, weight)) {
            if (std.ascii.eqlIgnoreCase(trimmed_z, "normal") || std.ascii.eqlIgnoreCase(trimmed_z, "reset")) {
                self_st.zoom = 1.0;
            } else if (trimmed_z.len > 1 && trimmed_z[trimmed_z.len - 1] == '%') {
                const num_s = std.mem.trim(u8, trimmed_z[0 .. trimmed_z.len - 1], " \t\r\n");
                if (pz := std.fmt.parseFloat(f32, num_s) catch null) {
                    if (std.math.isFinite(pz) && pz > 0.0) {
                        self_st.zoom = pz / 100.0;
                    }
                }
            } else {
                if (nz := std.fmt.parseFloat(f32, trimmed_z) catch null) {
                    if (std.math.isFinite(nz) && nz > 0.0) {
                        self_st.zoom = nz;
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "list-style")) {
        let li_pos: usize = 0;
        while (li_pos < val.len) {
            while (li_pos < val.len && (val[li_pos] == ' ' || val[li_pos] == '\t' || val[li_pos] == '\r' || val[li_pos] == '\n')) : (li_pos += 1) {}
            if (li_pos >= val.len) break;
            const qch = val[li_pos];
            if (qch == '"' || qch == '\'') {
                let qend = li_pos + 1;
                while (qend < val.len) {
                    if (val[qend] == '\\' && qend + 1 < val.len) {
                        qend += 2;
                        continue;
                    }
                    if (val[qend] == qch) break;
                    qend += 1;
                }
                const inner = val[li_pos + 1 .. qend];
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    self_st.list_style_string_len = decodeCssStringInto(inner, self_st.list_style_string_buf[0..]);
                    self_st.has_list_style_string = true;
                    self_st.custom_list_style_len = 0;
                    self_st.list_style_type = ListStyleType.Decimal;
                }
                li_pos = if (qend < val.len) qend + 1 else val.len;
                continue;
            }
            const tok_start = li_pos;
            while (li_pos < val.len && val[li_pos] != ' ' && val[li_pos] != '\t' && val[li_pos] != '\r' && val[li_pos] != '\n') : (li_pos += 1) {}
            const ltok = val[tok_start..li_pos];
            if (lp := ListStylePosition.parse(ltok)) {
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_POSITION, weight)) {
                    self_st.list_style_position = lp;
                }
            } else if (lt := ListStyleType.parse(ltok)) {
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    self_st.list_style_type = lt;
                    self_st.has_list_style_string = false;
                    self_st.list_style_string_len = 0;
                    self_st.custom_list_style_len = 0;
                }
                if (lt == ListStyleType.None) {
                    if (self_st.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
                        self_st.has_list_style_image = false;
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(ltok, "inherit")) {
                return true;
            } else if (std.ascii.eqlIgnoreCase(ltok, "initial") || std.ascii.eqlIgnoreCase(ltok, "unset") || std.ascii.eqlIgnoreCase(ltok, "revert")) {
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    self_st.list_style_type = ListStyleType.Disc;
                    self_st.has_list_style_string = false;
                    self_st.list_style_string_len = 0;
                    self_st.custom_list_style_len = 0;
                }
            } else if (std.ascii.startsWithIgnoreCase(ltok, "url(")) {
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_IMAGE, weight)) {
                    self_st.has_list_style_image = true;
                }
            } else if (ltok.len > 0 && ltok.len <= 32 && !std.ascii.startsWithIgnoreCase(ltok, "url(") && std.mem.indexOfAny(u8, ltok, "\"'") == null) {
                if (self_st.tryClaimSlot(PROP_LIST_STYLE_TYPE, weight)) {
                    std.mem.copyForwards(u8, self_st.custom_list_style_buf[0..ltok.len], ltok);
                    self_st.custom_list_style_len = ltok.len;
                    self_st.has_list_style_string = false;
                    self_st.list_style_string_len = 0;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "counter-reset")) {
        if (self_st.tryClaimSlot(PROP_COUNTER_RESET, weight)) {
            self_st.counter_reset_count = parseCounterOps(val, 0, true, &self_st.counter_resets);
            self_st.has_counter_reset = true;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "counter-increment")) {
        if (self_st.tryClaimSlot(PROP_COUNTER_INCREMENT, weight)) {
            self_st.counter_inc_count = parseCounterOps(val, 1, false, &self_st.counter_incs);
            self_st.has_counter_inc = true;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "counter-set")) {
        if (self_st.tryClaimSlot(PROP_COUNTER_SET, weight)) {
            self_st.counter_set_count = parseCounterOps(val, 0, false, &self_st.counter_sets);
            self_st.has_counter_set = true;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "box-sizing")) {
        if (bs := BoxSizing.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BOX_SIZING, weight)) {
                self_st.box_sizing = bs;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "position")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert")) {
            if (self_st.tryClaimSlot(PROP_POSITION, weight)) {
                self_st.position = CssPosition.Static;
            }
            return true;
        }
        if (pos := CssPosition.parse(tv)) {
            if (self_st.tryClaimSlot(PROP_POSITION, weight)) {
                self_st.position = pos;
            }
        }
        return true;
    }
    let size_name = name;
    if (self_st.writing_mode.isVertical()) {
        if (std.ascii.eqlIgnoreCase(name, "inline-size")) {
            size_name = "height";
        } else if (std.ascii.eqlIgnoreCase(name, "block-size")) {
            size_name = "width";
        } else if (std.ascii.eqlIgnoreCase(name, "min-inline-size")) {
            size_name = "min-height";
        } else if (std.ascii.eqlIgnoreCase(name, "min-block-size")) {
            size_name = "min-width";
        } else if (std.ascii.eqlIgnoreCase(name, "max-inline-size")) {
            size_name = "max-height";
        } else if (std.ascii.eqlIgnoreCase(name, "max-block-size")) {
            size_name = "max-width";
        }
    }
    if (std.ascii.eqlIgnoreCase(size_name, "width") || std.ascii.eqlIgnoreCase(size_name, "inline-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_WIDTH, weight)) {
                self_st.width = self_st.parent_width;
                self_st.width_reverted_to_ua = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_WIDTH, weight)) {
                self_st.width = LengthPercentageOrAuto.autoVal();
                self_st.width_reverted_to_ua = false;
                if (std.ascii.eqlIgnoreCase(name, "width")) self_st.svg_width = "";
            }
            return true;
        }
        if (tv.len > 3 && std.ascii.endsWithIgnoreCase(tv, "rlh") && !std.ascii.isAlphabetic(tv[tv.len - 4])) {
            const num_s = std.mem.trim(u8, tv[0 .. tv.len - 3], " \t\r\n");
            if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (self_st.tryClaimSlot(PROP_WIDTH, weight)) {
                    self_st.width = LengthPercentageOrAuto.px(rlh_v * cascadeRootLhPx());
                    self_st.width_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "width")) self_st.svg_width = tv;
                }
                return true;
            }
        }
        if (tv.len > 2 && std.ascii.endsWithIgnoreCase(tv, "lh") && !std.ascii.isAlphabetic(tv[tv.len - 3])) {
            const num_s = std.mem.trim(u8, tv[0 .. tv.len - 2], " \t\r\n");
            if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (self_st.tryClaimSlot(PROP_WIDTH, weight)) {
                    self_st.width = LengthPercentageOrAuto.px(lh_v * self_st.resolvedLineHeight());
                    self_st.width_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "width")) self_st.svg_width = tv;
                }
                return true;
            }
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_WIDTH, weight)) {
                self_st.width = lpa;
                self_st.width_reverted_to_ua = false;
                if (std.ascii.eqlIgnoreCase(name, "width")) self_st.svg_width = tv;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(size_name, "height") || std.ascii.eqlIgnoreCase(size_name, "block-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_HEIGHT, weight)) {
                self_st.height = self_st.parent_height;
                self_st.height_reverted_to_ua = false;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_HEIGHT, weight)) {
                self_st.height = LengthPercentageOrAuto.autoVal();
                self_st.height_reverted_to_ua = false;
                if (std.ascii.eqlIgnoreCase(name, "height")) self_st.svg_height = "";
            }
            return true;
        }
        if (tv.len > 3 && std.ascii.endsWithIgnoreCase(tv, "rlh") && !std.ascii.isAlphabetic(tv[tv.len - 4])) {
            const num_s = std.mem.trim(u8, tv[0 .. tv.len - 3], " \t\r\n");
            if (rlh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (self_st.tryClaimSlot(PROP_HEIGHT, weight)) {
                    self_st.height = LengthPercentageOrAuto.px(rlh_v * cascadeRootLhPx());
                    self_st.height_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "height")) self_st.svg_height = tv;
                }
                return true;
            }
        }
        if (tv.len > 2 && std.ascii.endsWithIgnoreCase(tv, "lh") && !std.ascii.isAlphabetic(tv[tv.len - 3])) {
            const num_s = std.mem.trim(u8, tv[0 .. tv.len - 2], " \t\r\n");
            if (lh_v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (self_st.tryClaimSlot(PROP_HEIGHT, weight)) {
                    self_st.height = LengthPercentageOrAuto.px(lh_v * self_st.resolvedLineHeight());
                    self_st.height_reverted_to_ua = false;
                    if (std.ascii.eqlIgnoreCase(name, "height")) self_st.svg_height = tv;
                }
                return true;
            }
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_HEIGHT, weight)) {
                self_st.height = lpa;
                self_st.height_reverted_to_ua = false;
                if (std.ascii.eqlIgnoreCase(name, "height")) self_st.svg_height = tv;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(size_name, "min-width") || std.ascii.eqlIgnoreCase(size_name, "min-inline-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                self_st.min_width = self_st.parent_min_width;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                self_st.min_width = LengthPercentageOrAuto.autoVal();
            }
            return true;
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MIN_WIDTH, weight)) {
                self_st.min_width = lpa;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(size_name, "min-height") || std.ascii.eqlIgnoreCase(size_name, "min-block-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                self_st.min_height = self_st.parent_min_height;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                self_st.min_height = LengthPercentageOrAuto.autoVal();
            }
            return true;
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MIN_HEIGHT, weight)) {
                self_st.min_height = lpa;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(size_name, "max-width") || std.ascii.eqlIgnoreCase(size_name, "max-inline-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                self_st.max_width = self_st.parent_max_width;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                self_st.max_width = LengthPercentageOrAuto.noneVal();
            }
            return true;
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MAX_WIDTH, weight)) {
                self_st.max_width = lpa;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(size_name, "max-height") || std.ascii.eqlIgnoreCase(size_name, "max-block-size")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                self_st.max_height = self_st.parent_max_height;
            }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
            if (self_st.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                self_st.max_height = LengthPercentageOrAuto.noneVal();
            }
            return true;
        }
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MAX_HEIGHT, weight)) {
                self_st.max_height = lpa;
            }
        }
        return true;
    }

    // Margin shorthand & longhands
    if (std.ascii.eqlIgnoreCase(name, "margin")) {
        if (quad := parseBoxQuad(val)) {
            if (self_st.tryClaimSlot(PROP_MARGIN_TOP, weight)) self_st.margin_top = quad.top;
            if (self_st.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) self_st.margin_right = quad.right;
            if (self_st.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) self_st.margin_bottom = quad.bottom;
            if (self_st.tryClaimSlot(PROP_MARGIN_LEFT, weight)) self_st.margin_left = quad.left;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-top")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MARGIN_TOP, weight)) self_st.margin_top = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-right")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) self_st.margin_right = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-bottom")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) self_st.margin_bottom = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-left")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_MARGIN_LEFT, weight)) self_st.margin_left = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-block-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalMargin(0, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-block-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalMargin(1, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-inline-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalMargin(2, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-inline-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalMargin(3, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-inline")) {
        if (quad := parseBoxQuad(val)) {
            // For 1 token: top=t1, right=t1. For 2 tokens: top=t1, right=t2.
            self_st.recordLogicalMargin(2, quad.top, weight);
            self_st.recordLogicalMargin(3, quad.right, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "margin-block")) {
        if (quad := parseBoxQuad(val)) {
            self_st.recordLogicalMargin(0, quad.top, weight);
            self_st.recordLogicalMargin(1, quad.right, weight);
        }
        return true;
    }

    // Padding shorthand & longhands
    if (std.ascii.eqlIgnoreCase(name, "padding")) {
        if (quad := parseBoxQuad(val)) {
            if (self_st.tryClaimSlot(PROP_PADDING_TOP, weight)) self_st.padding_top = quad.top;
            if (self_st.tryClaimSlot(PROP_PADDING_RIGHT, weight)) self_st.padding_right = quad.right;
            if (self_st.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) self_st.padding_bottom = quad.bottom;
            if (self_st.tryClaimSlot(PROP_PADDING_LEFT, weight)) self_st.padding_left = quad.left;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-top")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_PADDING_TOP, weight)) self_st.padding_top = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-right")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_PADDING_RIGHT, weight)) self_st.padding_right = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-bottom")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) self_st.padding_bottom = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-left")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_PADDING_LEFT, weight)) self_st.padding_left = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-block-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalPadding(0, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-block-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalPadding(1, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-inline-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalPadding(2, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-inline-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.recordLogicalPadding(3, lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-inline")) {
        if (quad := parseBoxQuad(val)) {
            self_st.recordLogicalPadding(2, quad.top, weight);
            self_st.recordLogicalPadding(3, quad.right, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "padding-block")) {
        if (quad := parseBoxQuad(val)) {
            self_st.recordLogicalPadding(0, quad.top, weight);
            self_st.recordLogicalPadding(1, quad.right, weight);
        }
        return true;
    }

    // Border width & color shorthand & longhands
    if (std.ascii.eqlIgnoreCase(name, "border")) {
        const tv_b = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_b, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = self_st.parent_border_top_width; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = self_st.parent_border_right_width; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = self_st.parent_border_bottom_width; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = self_st.parent_border_left_width; self_st.border_left_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = self_st.parent_border_top_style;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = self_st.parent_border_right_style;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = self_st.parent_border_bottom_style;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = self_st.parent_border_left_style;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = self_st.parent_border_top_color; self_st.has_border_top_color = self_st.parent_has_border_top_color; self_st.has_border_top_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = self_st.parent_border_right_color; self_st.has_border_right_color = self_st.parent_has_border_right_color; self_st.has_border_right_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = self_st.parent_border_bottom_color; self_st.has_border_bottom_color = self_st.parent_has_border_bottom_color; self_st.has_border_bottom_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = self_st.parent_border_left_color; self_st.has_border_left_color = self_st.parent_has_border_left_color; self_st.has_border_left_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv_b, "initial") || std.ascii.eqlIgnoreCase(tv_b, "unset") || std.ascii.eqlIgnoreCase(tv_b, "revert") || std.ascii.eqlIgnoreCase(tv_b, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = 3.0; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = 3.0; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = 3.0; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = 3.0; self_st.border_left_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) self_st.has_explicit_border_color = false;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.has_border_top_color = false; self_st.has_border_top_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.has_border_right_color = false; self_st.has_border_right_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.has_border_bottom_color = false; self_st.has_border_bottom_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.has_border_left_color = false; self_st.has_border_left_light_dark = false; }
            return true;
        }
        if (sh := parseBorderShorthand(val, root_font_px)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = sh.width.value; self_st.border_top_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = sh.width.value; self_st.border_right_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = sh.width.value; self_st.border_bottom_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = sh.width.value; self_st.border_left_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = sh.style;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = sh.style;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = sh.style;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = sh.style;
            if (sh.has_light_dark) {
                const resolved = if (self_st.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color;
                if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) { self_st.border_color = resolved; self_st.has_explicit_border_color = true; }
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = resolved; self_st.has_border_top_color = true; self_st.has_border_top_light_dark = true; self_st.border_top_light_color = sh.light_color; self_st.border_top_dark_color = sh.dark_color; }
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = resolved; self_st.has_border_right_color = true; self_st.has_border_right_light_dark = true; self_st.border_right_light_color = sh.light_color; self_st.border_right_dark_color = sh.dark_color; }
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = resolved; self_st.has_border_bottom_color = true; self_st.has_border_bottom_light_dark = true; self_st.border_bottom_light_color = sh.light_color; self_st.border_bottom_dark_color = sh.dark_color; }
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = resolved; self_st.has_border_left_color = true; self_st.has_border_left_light_dark = true; self_st.border_left_light_color = sh.light_color; self_st.border_left_dark_color = sh.dark_color; }
            } else if (sh.has_color) {
                if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) { self_st.border_color = sh.color; self_st.has_explicit_border_color = true; }
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = sh.color; self_st.has_border_top_color = true; self_st.has_border_top_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = sh.color; self_st.has_border_right_color = true; self_st.has_border_right_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = sh.color; self_st.has_border_bottom_color = true; self_st.has_border_bottom_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = sh.color; self_st.has_border_left_color = true; self_st.has_border_left_light_dark = false; }
            } else {
                if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) self_st.has_explicit_border_color = false;
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.has_border_top_color = false; self_st.has_border_top_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.has_border_right_color = false; self_st.has_border_right_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.has_border_bottom_color = false; self_st.has_border_bottom_light_dark = false; }
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.has_border_left_color = false; self_st.has_border_left_light_dark = false; }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-width")) {
        const tv_bw = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_bw, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = self_st.parent_border_top_width; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = self_st.parent_border_right_width; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = self_st.parent_border_bottom_width; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = self_st.parent_border_left_width; self_st.border_left_width_unit = 0; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv_bw, "initial") || std.ascii.eqlIgnoreCase(tv_bw, "unset") || std.ascii.eqlIgnoreCase(tv_bw, "revert") || std.ascii.eqlIgnoreCase(tv_bw, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = 3.0; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = 3.0; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = 3.0; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = 3.0; self_st.border_left_width_unit = 0; }
            return true;
        }
        let bws: [4]ParsedBorderWidth = [ParsedBorderWidth {}; 4];
        let cnt: usize = 0;
        let pos: usize = 0;
        let valid = true;
        while (tok := nextCssValueToken(val, &pos)) {
            if (cnt >= 4) { valid = false; break; }
            if (bw := parseSingleBorderWidth(tok, root_font_px)) {
                bws[cnt] = bw;
                cnt += 1;
            } else {
                valid = false;
                break;
            }
        }
        if (valid && cnt > 0) {
            const t_w = bws[0];
            const r_w = if (cnt >= 2) bws[1] else bws[0];
            const b_w = if (cnt >= 3) bws[2] else bws[0];
            const l_w = if (cnt >= 4) bws[3] else r_w;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = t_w.value; self_st.border_top_width_unit = t_w.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = r_w.value; self_st.border_right_width_unit = r_w.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = b_w.value; self_st.border_bottom_width_unit = b_w.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = l_w.value; self_st.border_left_width_unit = l_w.unit; }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = self_st.parent_border_top_width; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = self_st.parent_border_top_style;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = self_st.parent_border_top_color; self_st.has_border_top_color = self_st.parent_has_border_top_color; self_st.has_border_top_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = 3.0; self_st.border_top_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.has_border_top_color = false; self_st.has_border_top_light_dark = false; }
            return true;
        }
        if (sh := parseBorderShorthand(val, root_font_px)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = sh.width.value; self_st.border_top_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = sh.style;
            if (sh.has_light_dark) {
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = if (self_st.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; self_st.has_border_top_color = true; self_st.has_border_top_light_dark = true; self_st.border_top_light_color = sh.light_color; self_st.border_top_dark_color = sh.dark_color; }
            } else if (sh.has_color) {
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = sh.color; self_st.has_border_top_color = true; self_st.has_border_top_light_dark = false; }
            } else {
                if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.has_border_top_color = false; self_st.has_border_top_light_dark = false; }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = self_st.parent_border_top_width; self_st.border_top_width_unit = 0; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = 3.0; self_st.border_top_width_unit = 0; }
            return true;
        }
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(tv, &pos)) {
            if (nextCssValueToken(tv, &pos) == null) {
                if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                    if (self_st.tryClaimSlot(PROP_BORDER_TOP, weight)) { self_st.border_top_width_raw = bw.value; self_st.border_top_width_unit = bw.unit; }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-right")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = self_st.parent_border_right_width; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = self_st.parent_border_right_style;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = self_st.parent_border_right_color; self_st.has_border_right_color = self_st.parent_has_border_right_color; self_st.has_border_right_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = 3.0; self_st.border_right_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.has_border_right_color = false; self_st.has_border_right_light_dark = false; }
            return true;
        }
        if (sh := parseBorderShorthand(val, root_font_px)) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = sh.width.value; self_st.border_right_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = sh.style;
            if (sh.has_light_dark) {
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = if (self_st.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; self_st.has_border_right_color = true; self_st.has_border_right_light_dark = true; self_st.border_right_light_color = sh.light_color; self_st.border_right_dark_color = sh.dark_color; }
            } else if (sh.has_color) {
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = sh.color; self_st.has_border_right_color = true; self_st.has_border_right_light_dark = false; }
            } else {
                if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.has_border_right_color = false; self_st.has_border_right_light_dark = false; }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-right-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = self_st.parent_border_right_width; self_st.border_right_width_unit = 0; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = 3.0; self_st.border_right_width_unit = 0; }
            return true;
        }
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(tv, &pos)) {
            if (nextCssValueToken(tv, &pos) == null) {
                if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                    if (self_st.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { self_st.border_right_width_raw = bw.value; self_st.border_right_width_unit = bw.unit; }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = self_st.parent_border_bottom_width; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = self_st.parent_border_bottom_style;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = self_st.parent_border_bottom_color; self_st.has_border_bottom_color = self_st.parent_has_border_bottom_color; self_st.has_border_bottom_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = 3.0; self_st.border_bottom_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.has_border_bottom_color = false; self_st.has_border_bottom_light_dark = false; }
            return true;
        }
        if (sh := parseBorderShorthand(val, root_font_px)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = sh.width.value; self_st.border_bottom_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = sh.style;
            if (sh.has_light_dark) {
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = if (self_st.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; self_st.has_border_bottom_color = true; self_st.has_border_bottom_light_dark = true; self_st.border_bottom_light_color = sh.light_color; self_st.border_bottom_dark_color = sh.dark_color; }
            } else if (sh.has_color) {
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = sh.color; self_st.has_border_bottom_color = true; self_st.has_border_bottom_light_dark = false; }
            } else {
                if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.has_border_bottom_color = false; self_st.has_border_bottom_light_dark = false; }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = self_st.parent_border_bottom_width; self_st.border_bottom_width_unit = 0; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = 3.0; self_st.border_bottom_width_unit = 0; }
            return true;
        }
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(tv, &pos)) {
            if (nextCssValueToken(tv, &pos) == null) {
                if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                    if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { self_st.border_bottom_width_raw = bw.value; self_st.border_bottom_width_unit = bw.unit; }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-left")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = self_st.parent_border_left_width; self_st.border_left_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = self_st.parent_border_left_style;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = self_st.parent_border_left_color; self_st.has_border_left_color = self_st.parent_has_border_left_color; self_st.has_border_left_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = 3.0; self_st.border_left_width_unit = 0; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.has_border_left_color = false; self_st.has_border_left_light_dark = false; }
            return true;
        }
        if (sh := parseBorderShorthand(val, root_font_px)) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = sh.width.value; self_st.border_left_width_unit = sh.width.unit; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = sh.style;
            if (sh.has_light_dark) {
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = if (self_st.color_scheme.isDarkUsed()) sh.dark_color else sh.light_color; self_st.has_border_left_color = true; self_st.has_border_left_light_dark = true; self_st.border_left_light_color = sh.light_color; self_st.border_left_dark_color = sh.dark_color; }
            } else if (sh.has_color) {
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = sh.color; self_st.has_border_left_color = true; self_st.has_border_left_light_dark = false; }
            } else {
                if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.has_border_left_color = false; self_st.has_border_left_light_dark = false; }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-left-width")) {
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = self_st.parent_border_left_width; self_st.border_left_width_unit = 0; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset") || std.ascii.eqlIgnoreCase(tv, "revert") || std.ascii.eqlIgnoreCase(tv, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = 3.0; self_st.border_left_width_unit = 0; }
            return true;
        }
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(tv, &pos)) {
            if (nextCssValueToken(tv, &pos) == null) {
                if (bw := parseSingleBorderWidth(tok0, root_font_px)) {
                    if (self_st.tryClaimSlot(PROP_BORDER_LEFT, weight)) { self_st.border_left_width_raw = bw.value; self_st.border_left_width_unit = bw.unit; }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-color")) {
        const tv_bc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_bc, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) { self_st.border_color = self_st.parent_border_top_color; self_st.has_explicit_border_color = self_st.parent_has_border_top_color; }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = self_st.parent_border_top_color; self_st.has_border_top_color = self_st.parent_has_border_top_color; self_st.has_border_top_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = self_st.parent_border_right_color; self_st.has_border_right_color = self_st.parent_has_border_right_color; self_st.has_border_right_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = self_st.parent_border_bottom_color; self_st.has_border_bottom_color = self_st.parent_has_border_bottom_color; self_st.has_border_bottom_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = self_st.parent_border_left_color; self_st.has_border_left_color = self_st.parent_has_border_left_color; self_st.has_border_left_light_dark = false; }
            return true;
        }
        if (std.ascii.eqlIgnoreCase(tv_bc, "initial") || std.ascii.eqlIgnoreCase(tv_bc, "unset") || std.ascii.eqlIgnoreCase(tv_bc, "revert") || std.ascii.eqlIgnoreCase(tv_bc, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) self_st.has_explicit_border_color = false;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.has_border_top_color = false; self_st.has_border_top_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.has_border_right_color = false; self_st.has_border_right_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.has_border_bottom_color = false; self_st.has_border_bottom_light_dark = false; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.has_border_left_color = false; self_st.has_border_left_light_dark = false; }
            return true;
        }
        let cols: [4]CssColor = [CssColor.rgb(0, 0, 0); 4];
        let cnt: usize = 0;
        let pos: usize = 0;
        while (cnt < 4) {
            const tok_opt = nextCssValueToken(val, &pos);
            if (tok_opt == null) break;
            if (c := CssColor.parse(tok_opt.?)) {
                cols[cnt] = c;
                cnt += 1;
            }
        }
        if (cnt > 0) {
            const tc = cols[0];
            const rc = if (cnt >= 2) cols[1] else cols[0];
            const bc = if (cnt >= 3) cols[2] else cols[0];
            const lc = if (cnt >= 4) cols[3] else rc;
            if (self_st.tryClaimSlot(PROP_BORDER_COLOR, weight)) {
                self_st.border_color = tc;
                self_st.has_explicit_border_color = true;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { self_st.border_top_color = tc; self_st.has_border_top_color = true; }
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { self_st.border_right_color = rc; self_st.has_border_right_color = true; }
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { self_st.border_bottom_color = bc; self_st.has_border_bottom_color = true; }
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { self_st.border_left_color = lc; self_st.has_border_left_color = true; }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top-color")) {
        const tv_btc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_btc, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                self_st.border_top_color = self_st.parent_border_top_color;
                self_st.has_border_top_color = self_st.parent_has_border_top_color;
                self_st.has_border_top_light_dark = false;
            }
            return true;
        }
        if (ld := parseLightDarkPairFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                self_st.border_top_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
                self_st.has_border_top_color = true;
                self_st.has_border_top_light_dark = true;
                self_st.border_top_light_color = ld.light;
                self_st.border_top_dark_color = ld.dark;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) {
                self_st.border_top_color = c;
                self_st.has_border_top_color = true;
                self_st.has_border_top_light_dark = false;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-right-color")) {
        const tv_brc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_brc, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                self_st.border_right_color = self_st.parent_border_right_color;
                self_st.has_border_right_color = self_st.parent_has_border_right_color;
                self_st.has_border_right_light_dark = false;
            }
            return true;
        }
        if (ld := parseLightDarkPairFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                self_st.border_right_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
                self_st.has_border_right_color = true;
                self_st.has_border_right_light_dark = true;
                self_st.border_right_light_color = ld.light;
                self_st.border_right_dark_color = ld.dark;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) {
                self_st.border_right_color = c;
                self_st.has_border_right_color = true;
                self_st.has_border_right_light_dark = false;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom-color")) {
        const tv_bbc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_bbc, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                self_st.border_bottom_color = self_st.parent_border_bottom_color;
                self_st.has_border_bottom_color = self_st.parent_has_border_bottom_color;
                self_st.has_border_bottom_light_dark = false;
            }
            return true;
        }
        if (ld := parseLightDarkPairFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                self_st.border_bottom_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
                self_st.has_border_bottom_color = true;
                self_st.has_border_bottom_light_dark = true;
                self_st.border_bottom_light_color = ld.light;
                self_st.border_bottom_dark_color = ld.dark;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) {
                self_st.border_bottom_color = c;
                self_st.has_border_bottom_color = true;
                self_st.has_border_bottom_light_dark = false;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-left-color")) {
        const tv_blc = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(tv_blc, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                self_st.border_left_color = self_st.parent_border_left_color;
                self_st.has_border_left_color = self_st.parent_has_border_left_color;
                self_st.has_border_left_light_dark = false;
            }
            return true;
        }
        if (ld := parseLightDarkPairFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                self_st.border_left_color = if (self_st.color_scheme.isDarkUsed()) ld.dark else ld.light;
                self_st.has_border_left_color = true;
                self_st.has_border_left_light_dark = true;
                self_st.border_left_light_color = ld.light;
                self_st.border_left_dark_color = ld.dark;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) {
                self_st.border_left_color = c;
                self_st.has_border_left_color = true;
                self_st.has_border_left_light_dark = false;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-style")) {
        const trimmed_bs = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_bs, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = self_st.parent_border_top_style;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = self_st.parent_border_right_style;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = self_st.parent_border_bottom_style;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = self_st.parent_border_left_style;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_bs, "initial") ||
            std.ascii.eqlIgnoreCase(trimmed_bs, "unset") ||
            std.ascii.eqlIgnoreCase(trimmed_bs, "revert") ||
            std.ascii.eqlIgnoreCase(trimmed_bs, "revert-layer"))
        {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = 0;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = 0;
            return true;
        }
        let sts: [4]u8 = [0; 4];
        let cnt: usize = 0;
        let pos: usize = 0;
        let valid = true;
        while (tok := nextCssValueToken(val, &pos)) {
            if (cnt >= 4) { valid = false; break; }
            if (st := parseBorderStyleKeyword(tok)) {
                sts[cnt] = st;
                cnt += 1;
            } else {
                valid = false;
                break;
            }
        }
        if (valid && cnt > 0) {
            const t_st = sts[0];
            const r_st = if (cnt >= 2) sts[1] else sts[0];
            const b_st = if (cnt >= 3) sts[2] else sts[0];
            const l_st = if (cnt >= 4) sts[3] else r_st;
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = t_st;
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = r_st;
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = b_st;
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = l_st;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top-style")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = self_st.parent_border_top_style;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = 0;
        } else if (st := parseBorderStyleKeyword(trimmed)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) self_st.border_top_style = st;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-right-style")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = self_st.parent_border_right_style;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = 0;
        } else if (st := parseBorderStyleKeyword(trimmed)) {
            if (self_st.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) self_st.border_right_style = st;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom-style")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = self_st.parent_border_bottom_style;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = 0;
        } else if (st := parseBorderStyleKeyword(trimmed)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) self_st.border_bottom_style = st;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-left-style")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed, "inherit")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = self_st.parent_border_left_style;
        } else if (std.ascii.eqlIgnoreCase(trimmed, "initial") || std.ascii.eqlIgnoreCase(trimmed, "unset") || std.ascii.eqlIgnoreCase(trimmed, "revert") || std.ascii.eqlIgnoreCase(trimmed, "revert-layer")) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = 0;
        } else if (st := parseBorderStyleKeyword(trimmed)) {
            if (self_st.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) self_st.border_left_style = st;
        }
        return true;
    }
    // Logical border properties (mapped via writing_mode + direction)
    if (std.ascii.eqlIgnoreCase(name, "border-block-start") || std.ascii.eqlIgnoreCase(name, "border-block-end") ||
        std.ascii.eqlIgnoreCase(name, "border-inline-start") || std.ascii.eqlIgnoreCase(name, "border-inline-end"))
    {
        const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
            @as(u8, 0)
        else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
            @as(u8, 1)
        else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
            @as(u8, 2)
        else
            @as(u8, 3);
        const pside = self_st.resolveLogicalSide(lside);
        if (sh := parseBorderShorthand(val, root_font_px)) {
            self_st.applyPhysicalBorderWidthParsed(pside, sh.width, weight);
            self_st.applyPhysicalBorderStyle(pside, sh.style, weight);
            if (sh.has_color) {
                self_st.applyPhysicalBorderColor(pside, sh.color, weight);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-start-width") || std.ascii.eqlIgnoreCase(name, "border-block-end-width") ||
        std.ascii.eqlIgnoreCase(name, "border-inline-start-width") || std.ascii.eqlIgnoreCase(name, "border-inline-end-width"))
    {
        const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
            @as(u8, 0)
        else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
            @as(u8, 1)
        else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
            @as(u8, 2)
        else
            @as(u8, 3);
        const pside = self_st.resolveLogicalSide(lside);
        const tv = std.mem.trim(u8, val, " \t\r\n");
        if (bw := parseSingleBorderWidth(tv, root_font_px)) {
            self_st.applyPhysicalBorderWidthParsed(pside, bw, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-start-color") || std.ascii.eqlIgnoreCase(name, "border-block-end-color") ||
        std.ascii.eqlIgnoreCase(name, "border-inline-start-color") || std.ascii.eqlIgnoreCase(name, "border-inline-end-color"))
    {
        const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
            @as(u8, 0)
        else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
            @as(u8, 1)
        else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
            @as(u8, 2)
        else
            @as(u8, 3);
        const pside = self_st.resolveLogicalSide(lside);
        if (c := parseColorTokenFromShorthand(val)) {
            self_st.applyPhysicalBorderColor(pside, c, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-start-style") || std.ascii.eqlIgnoreCase(name, "border-block-end-style") ||
        std.ascii.eqlIgnoreCase(name, "border-inline-start-style") || std.ascii.eqlIgnoreCase(name, "border-inline-end-style"))
    {
        const lside: u8 = if (std.ascii.startsWithIgnoreCase(name, "border-block-start"))
            @as(u8, 0)
        else if (std.ascii.startsWithIgnoreCase(name, "border-block-end"))
            @as(u8, 1)
        else if (std.ascii.startsWithIgnoreCase(name, "border-inline-start"))
            @as(u8, 2)
        else
            @as(u8, 3);
        const pside = self_st.resolveLogicalSide(lside);
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (st := parseBorderStyleKeyword(trimmed)) {
            self_st.applyPhysicalBorderStyle(pside, st, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block") || std.ascii.eqlIgnoreCase(name, "border-inline")) {
        const is_block = std.ascii.eqlIgnoreCase(name, "border-block");
        const p_start = self_st.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
        const p_end = self_st.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
        if (sh := parseBorderShorthand(val, root_font_px)) {
            self_st.applyPhysicalBorderWidthParsed(p_start, sh.width, weight);
            self_st.applyPhysicalBorderWidthParsed(p_end, sh.width, weight);
            self_st.applyPhysicalBorderStyle(p_start, sh.style, weight);
            self_st.applyPhysicalBorderStyle(p_end, sh.style, weight);
            if (sh.has_color) {
                self_st.applyPhysicalBorderColor(p_start, sh.color, weight);
                self_st.applyPhysicalBorderColor(p_end, sh.color, weight);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-width") || std.ascii.eqlIgnoreCase(name, "border-inline-width")) {
        const is_block = std.ascii.eqlIgnoreCase(name, "border-block-width");
        const p_start = self_st.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
        const p_end = self_st.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(val, &pos)) {
            if (w0 := parseSingleBorderWidth(tok0, root_font_px)) {
                let w1 = w0;
                let ok = true;
                if (tok1 := nextCssValueToken(val, &pos)) {
                    if (pw1 := parseSingleBorderWidth(tok1, root_font_px)) {
                        w1 = pw1;
                    } else {
                        ok = false;
                    }
                }
                if (ok && nextCssValueToken(val, &pos) == null) {
                    self_st.applyPhysicalBorderWidthParsed(p_start, w0, weight);
                    self_st.applyPhysicalBorderWidthParsed(p_end, w1, weight);
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-color") || std.ascii.eqlIgnoreCase(name, "border-inline-color")) {
        const is_block = std.ascii.eqlIgnoreCase(name, "border-block-color");
        const p_start = self_st.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
        const p_end = self_st.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(val, &pos)) {
            if (c0 := CssColor.parse(tok0)) {
                let c1 = c0;
                if (tok1 := nextCssValueToken(val, &pos)) {
                    if (parsed_c1 := CssColor.parse(tok1)) c1 = parsed_c1;
                }
                self_st.applyPhysicalBorderColor(p_start, c0, weight);
                self_st.applyPhysicalBorderColor(p_end, c1, weight);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-block-style") || std.ascii.eqlIgnoreCase(name, "border-inline-style")) {
        const is_block = std.ascii.eqlIgnoreCase(name, "border-block-style");
        const p_start = self_st.resolveLogicalSide(if (is_block) @as(u8, 0) else @as(u8, 2));
        const p_end = self_st.resolveLogicalSide(if (is_block) @as(u8, 1) else @as(u8, 3));
        let pos: usize = 0;
        if (tok0 := nextCssValueToken(val, &pos)) {
            if (st0 := parseBorderStyleKeyword(tok0)) {
                let st1 = st0;
                let ok = true;
                if (tok1 := nextCssValueToken(val, &pos)) {
                    if (pst1 := parseBorderStyleKeyword(tok1)) {
                        st1 = pst1;
                    } else {
                        ok = false;
                    }
                }
                if (ok && nextCssValueToken(val, &pos) == null) {
                    self_st.applyPhysicalBorderStyle(p_start, st0, weight);
                    self_st.applyPhysicalBorderStyle(p_end, st1, weight);
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-radius")) {
        // Take the horizontal radii part (before optional top-level '/')
        let slash_idx: usize? = null;
        let s_depth: i32 = 0;
        let s_i: usize = 0;
        while (s_i < val.len) : (s_i += 1) {
            const ch = val[s_i];
            if (ch == '(') {
                s_depth += 1;
            } else if (ch == ')' && s_depth > 0) {
                s_depth -= 1;
            } else if (s_depth == 0 && ch == '/') {
                slash_idx = s_i;
                break;
            }
        }
        const part = if (s_idx_h := slash_idx) val[0..s_idx_h] else val;
        let rads: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
        let cnt: usize = 0;
        let tok_pos: usize = 0;
        while (cnt < 4) {
            const tok_opt = nextCssValueToken(part, &tok_pos);
            if (tok_opt == null) break;
            if (lpa := LengthPercentageOrAuto.parse(tok_opt.?)) {
                rads[cnt] = lpa;
                cnt += 1;
            }
        }
        if (cnt > 0) {
            const tl = rads[0];
            const tr = if (cnt >= 2) rads[1] else rads[0];
            const br = if (cnt >= 3) rads[2] else rads[0];
            const bl = if (cnt >= 4) rads[3] else tr;
            if (self_st.tryClaimSlot(PROP_BORDER_RADIUS, weight)) self_st.border_radius = tl;
            if (self_st.tryClaimSlot(PROP_BORDER_TL_RADIUS, weight)) {
                self_st.border_tl_radius = tl;
                self_st.has_border_tl_radius_y = false;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_TR_RADIUS, weight)) {
                self_st.border_tr_radius = tr;
                self_st.has_border_tr_radius_y = false;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_BR_RADIUS, weight)) {
                self_st.border_br_radius = br;
                self_st.has_border_br_radius_y = false;
            }
            if (self_st.tryClaimSlot(PROP_BORDER_BL_RADIUS, weight)) {
                self_st.border_bl_radius = bl;
                self_st.has_border_bl_radius_y = false;
            }
            if (s_idx := slash_idx) {
                const part_y = val[s_idx + 1 ..];
                let rads_y: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
                let cnt_y: usize = 0;
                let tok_pos_y: usize = 0;
                while (cnt_y < 4) {
                    const tok_y = nextCssValueToken(part_y, &tok_pos_y);
                    if (tok_y == null) break;
                    if (lpa_y := LengthPercentageOrAuto.parse(tok_y.?)) {
                        rads_y[cnt_y] = lpa_y;
                        cnt_y += 1;
                    }
                }
                if (cnt_y > 0) {
                    const tly = rads_y[0];
                    const try_v = if (cnt_y >= 2) rads_y[1] else rads_y[0];
                    const bry = if (cnt_y >= 3) rads_y[2] else rads_y[0];
                    const bly = if (cnt_y >= 4) rads_y[3] else try_v;
                    self_st.border_tl_radius_y = tly;
                    self_st.has_border_tl_radius_y = true;
                    self_st.border_tr_radius_y = try_v;
                    self_st.has_border_tr_radius_y = true;
                    self_st.border_br_radius_y = bry;
                    self_st.has_border_br_radius_y = true;
                    self_st.border_bl_radius_y = bly;
                    self_st.has_border_bl_radius_y = true;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top-left-radius")) {
        let rx_v = LengthPercentageOrAuto.zeroPx();
        let ry_v = LengthPercentageOrAuto.zeroPx();
        let has_y = false;
        if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TL_RADIUS, weight)) {
                self_st.border_tl_radius = rx_v;
                self_st.border_tl_radius_y = ry_v;
                self_st.has_border_tl_radius_y = has_y;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-top-right-radius")) {
        let rx_v = LengthPercentageOrAuto.zeroPx();
        let ry_v = LengthPercentageOrAuto.zeroPx();
        let has_y = false;
        if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
            if (self_st.tryClaimSlot(PROP_BORDER_TR_RADIUS, weight)) {
                self_st.border_tr_radius = rx_v;
                self_st.border_tr_radius_y = ry_v;
                self_st.has_border_tr_radius_y = has_y;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom-right-radius")) {
        let rx_v = LengthPercentageOrAuto.zeroPx();
        let ry_v = LengthPercentageOrAuto.zeroPx();
        let has_y = false;
        if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BR_RADIUS, weight)) {
                self_st.border_br_radius = rx_v;
                self_st.border_br_radius_y = ry_v;
                self_st.has_border_br_radius_y = has_y;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "border-bottom-left-radius")) {
        let rx_v = LengthPercentageOrAuto.zeroPx();
        let ry_v = LengthPercentageOrAuto.zeroPx();
        let has_y = false;
        if (parseCornerRadiusPair(val, &rx_v, &ry_v, &has_y)) {
            if (self_st.tryClaimSlot(PROP_BORDER_BL_RADIUS, weight)) {
                self_st.border_bl_radius = rx_v;
                self_st.border_bl_radius_y = ry_v;
                self_st.has_border_bl_radius_y = has_y;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "corner-shape")) {
        let shapes: [4]CornerShape = [CornerShape.Round; 4];
        let cnt: usize = 0;
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        while (cnt < 4) {
            const tok_opt = it.next();
            if (tok_opt == null) break;
            if (cs := CornerShape.parse(tok_opt.?)) {
                shapes[cnt] = cs;
                cnt += 1;
            }
        }
        if (cnt > 0 && self_st.tryClaimSlot(PROP_CORNER_SHAPE, weight)) {
            self_st.corner_shape_tl = shapes[0];
            self_st.corner_shape_tr = if (cnt >= 2) shapes[1] else shapes[0];
            self_st.corner_shape_br = if (cnt >= 3) shapes[2] else shapes[0];
            self_st.corner_shape_bl = if (cnt >= 4) shapes[3] else self_st.corner_shape_tr;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "box-shadow")) {
        if (self_st.tryClaimSlot(PROP_BOX_SHADOW, weight)) {
            const trimmed = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed, "none") || trimmed.len == 0) {
                self_st.box_shadow = CssBoxShadow{};
            } else {
                let sh = CssBoxShadow{ has_shadow: true };
                let nums: [4]f32 = [0.0; 4];
                let n_cnt: usize = 0;
                let pos: usize = 0;
                while (true) {
                    const tok_opt = nextCssValueToken(trimmed, &pos);
                    if (tok_opt == null) break;
                    const tok = tok_opt.?;
                    if (std.ascii.eqlIgnoreCase(tok, "inset")) {
                        sh.inset = true;
                    } else if (std.ascii.eqlIgnoreCase(tok, "currentcolor")) {
                        sh.has_color = false;
                    } else if (c := CssColor.parse(tok)) {
                        sh.color = c;
                        sh.has_color = true;
                    } else if (l := CssLength.parse(tok)) {
                        if (n_cnt < 4) {
                            nums[n_cnt] = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                            n_cnt += 1;
                        }
                    } else if (vp := parseViewportLength(tok)) {
                        if (n_cnt < 4) {
                            nums[n_cnt] = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
                            n_cnt += 1;
                        }
                    }
                }
                if (n_cnt >= 2) {
                    sh.offset_x = nums[0];
                    sh.offset_y = nums[1];
                    if (n_cnt >= 3) sh.blur = nums[2];
                    if (n_cnt >= 4) sh.spread = nums[3];
                    self_st.box_shadow = sh;
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "outline")) {
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed, "none")) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                self_st.outline_style_none = true;
                self_st.outline_style_auto = false;
            }
            if (self_st.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) self_st.outline_width = 0.0;
            return true;
        }
        let pos: usize = 0;
        let saw_style = false;
        let saw_width = false;
        while (true) {
            const tok_opt = nextCssValueToken(trimmed, &pos);
            if (tok_opt == null) break;
            const tok = tok_opt.?;
            if (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "hidden")) {
                if (self_st.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                    self_st.outline_style_none = true;
                    self_st.outline_style_auto = false;
                }
                saw_style = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "solid") || std.ascii.eqlIgnoreCase(tok, "dashed") || std.ascii.eqlIgnoreCase(tok, "dotted") || std.ascii.eqlIgnoreCase(tok, "double") || std.ascii.eqlIgnoreCase(tok, "auto") || std.ascii.eqlIgnoreCase(tok, "groove") || std.ascii.eqlIgnoreCase(tok, "ridge") || std.ascii.eqlIgnoreCase(tok, "inset") || std.ascii.eqlIgnoreCase(tok, "outset")) {
                if (self_st.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
                    self_st.outline_style_none = false;
                    self_st.outline_style_auto = std.ascii.eqlIgnoreCase(tok, "auto");
                }
                saw_style = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "invert")) {
                if (self_st.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                    self_st.outline_color_invert = true;
                    self_st.outline_color_auto = false;
                    self_st.has_explicit_outline_color = true;
                }
            } else if (c := CssColor.parse(tok)) {
                if (self_st.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                    self_st.outline_color = c;
                    self_st.outline_color_invert = false;
                    self_st.outline_color_auto = false;
                    self_st.has_explicit_outline_color = true;
                }
            } else {
                const ow = parseBorderWidthToken(tok, root_font_px);
                if (ow > 0.0 || std.mem.eql(u8, tok, "0") || std.ascii.eqlIgnoreCase(tok, "0px")) {
                    if (self_st.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) self_st.outline_width = ow;
                    saw_width = true;
                }
            }
        }
        if (saw_style && !self_st.outline_style_none && !saw_width) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) self_st.outline_width = 3.0;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "outline-width")) {
        const ow = parseBorderWidthToken(val, root_font_px);
        if (self_st.tryClaimSlot(PROP_OUTLINE_WIDTH, weight)) self_st.outline_width = ow;
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "outline-style")) {
        const s = std.mem.trim(u8, val, " \t\r\n");
        if (self_st.tryClaimSlot(PROP_OUTLINE_STYLE, weight)) {
            self_st.outline_style_none = std.ascii.eqlIgnoreCase(s, "none") || std.ascii.eqlIgnoreCase(s, "hidden");
            self_st.outline_style_auto = std.ascii.eqlIgnoreCase(s, "auto");
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "outline-color")) {
        const s = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "auto")) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                self_st.outline_color_auto = true;
                self_st.outline_color_invert = false;
                self_st.has_explicit_outline_color = true;
            }
        } else if (std.ascii.eqlIgnoreCase(s, "invert")) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                self_st.outline_color_invert = true;
                self_st.outline_color_auto = false;
                self_st.has_explicit_outline_color = true;
            }
        } else if (c := parseColorTokenFromShorthand(val)) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_COLOR, weight)) {
                self_st.outline_color = c;
                self_st.outline_color_auto = false;
                self_st.outline_color_invert = false;
                self_st.has_explicit_outline_color = true;
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "outline-offset")) {
        if (l := CssLength.parse(val)) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_OFFSET, weight)) {
                self_st.outline_offset = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
            }
        } else if (vp := parseViewportLength(val)) {
            if (self_st.tryClaimSlot(PROP_OUTLINE_OFFSET, weight)) {
                self_st.outline_offset = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), self_st.writing_mode.isVertical()));
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "clip")) {
        const s = std.mem.trim(u8, val, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(s, "auto") || std.ascii.eqlIgnoreCase(s, "none")) {
            if (self_st.tryClaimSlot(PROP_CLIP, weight)) {
                self_st.legacy_clip = LegacyClipRect{};
            }
        } else if (std.ascii.startsWithIgnoreCase(s, "rect(")) {
            if (close_idx := std.mem.lastIndexOfScalar(u8, s, ')')) {
                if (close_idx > 5) {
                    const inner = s[5..close_idx];
                    let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 4];
                    let cnt: usize = 0;
                    let valid = true;
                    if (std.mem.indexOfScalar(u8, inner, ',') != null) {
                        let cit = std.mem.splitScalar(u8, inner, ',');
                        while (raw_seg := cit.next()) {
                            if (cnt >= 4) { valid = false; break; }
                            const seg = std.mem.trim(u8, raw_seg, " \t\r\n");
                            if (seg.len == 0 || std.mem.indexOfAny(u8, seg, " \t\r\n") != null) {
                                valid = false;
                                break;
                            }
                            if (lpa := LengthPercentageOrAuto.parse(seg)) {
                                args[cnt] = lpa;
                                cnt += 1;
                            } else {
                                valid = false;
                                break;
                            }
                        }
                    } else {
                        let it = std.mem.tokenizeAny(u8, inner, " \t\r\n");
                        while (tok_opt := it.next()) {
                            if (cnt >= 4) { valid = false; break; }
                            if (lpa := LengthPercentageOrAuto.parse(tok_opt)) {
                                args[cnt] = lpa;
                                cnt += 1;
                            } else {
                                valid = false;
                                break;
                            }
                        }
                    }
                    if (valid && cnt == 4) {
                        if (self_st.tryClaimSlot(PROP_CLIP, weight)) {
                            self_st.legacy_clip = LegacyClipRect {
                                has_clip: true,
                                top: args[0],
                                right: args[1],
                                bottom: args[2],
                                left: args[3],
                            };
                        }
                    }
                }
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "clip-path")) {
        if (self_st.tryClaimSlot(PROP_CLIP_PATH, weight)) {
            self_st.clip_path_inset = ClipPathInset{};
            self_st.clip_path = ClipPath{};
            const s_orig = std.mem.trim(u8, val, " \t\r\n");
            let s = s_orig;
            if (std.ascii.eqlIgnoreCase(s, "none")) {
                // Already cleared above
            } else {
                let ref_box = ClipRefBox.BorderBox;
                let has_ref_box = false;
                let lead_pos: usize = 0;
                if (first_tok := nextCssValueToken(s, &lead_pos)) {
                    if (rb := parseClipRefBox(first_tok)) {
                        ref_box = rb;
                        has_ref_box = true;
                        s = std.mem.trim(u8, s[lead_pos..], " \t\r\n");
                    }
                }
                if (std.ascii.startsWithIgnoreCase(s, "inset(")) {
                    if (close_idx := findClipClosingParen(s, 5)) {
                        const tail = std.mem.trim(u8, s[close_idx + 1 ..], " \t\r\n");
                        let valid_tail = true;
                        if (tail.len > 0) {
                            if (has_ref_box) {
                                valid_tail = false;
                            } else if (rb := parseClipRefBox(tail)) {
                                ref_box = rb;
                            } else {
                                valid_tail = false;
                            }
                        }
                        if (valid_tail && close_idx > 6) {
                            const inner = s[6..close_idx];
                            let args: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
                            let cnt: usize = 0;
                            let pos: usize = 0;
                            while (cnt < 4) {
                                const tok_opt = nextCssValueToken(inner, &pos);
                                if (tok_opt == null) break;
                                if (std.ascii.eqlIgnoreCase(tok_opt.?, "round")) break;
                                if (lpa := LengthPercentageOrAuto.parse(tok_opt.?)) {
                                    args[cnt] = lpa;
                                    cnt += 1;
                                }
                            }
                            if (cnt > 0) {
                                const t = args[0];
                                const r = if (cnt >= 2) args[1] else args[0];
                                const b = if (cnt >= 3) args[2] else args[0];
                                const l = if (cnt >= 4) args[3] else r;
                                self_st.clip_path_inset = ClipPathInset {
                                    has_clip: true,
                                    ref_box: ref_box,
                                    top: t,
                                    right: r,
                                    bottom: b,
                                    left: l,
                                };
                            }
                        }
                    }
                } else if (std.ascii.startsWithIgnoreCase(s, "url(")) {
                    if (close_idx := findClipClosingParen(s, 3)) {
                        let inner = std.mem.trim(u8, s[4..close_idx], " \t\r\n");
                        if (inner.len >= 2 && ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\''))) {
                            inner = std.mem.trim(u8, inner[1 .. inner.len - 1], " \t\r\n");
                        }
                        if (inner.len > 1 && inner[0] == '#') {
                            self_st.clip_path = ClipPath {
                                kind: ClipPathKind.Url,
                                ref_box: ref_box,
                                url_id: inner[1..],
                            };
                        }
                    }
                } else if (cp := parseClipPathValue(s_orig)) {
                    self_st.clip_path = cp;
                }
            }
        }
        return true;
    }
    // Inset / Top / Right / Bottom / Left
    if (std.ascii.eqlIgnoreCase(name, "inset")) {
        if (quad := parseBoxQuad(val)) {
            if (self_st.tryClaimSlot(PROP_TOP, weight)) self_st.top = quad.top;
            if (self_st.tryClaimSlot(PROP_RIGHT, weight)) self_st.right = quad.right;
            if (self_st.tryClaimSlot(PROP_BOTTOM, weight)) self_st.bottom = quad.bottom;
            if (self_st.tryClaimSlot(PROP_LEFT, weight)) self_st.left = quad.left;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "top")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_TOP, weight)) self_st.top = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "right")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_RIGHT, weight)) self_st.right = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "bottom")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_BOTTOM, weight)) self_st.bottom = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "left")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            if (self_st.tryClaimSlot(PROP_LEFT, weight)) self_st.left = lpa;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-block")) {
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        if (tok1 := it.next()) {
            if (v1 := LengthPercentageOrAuto.parse(tok1)) {
                let v2 = v1;
                if (tok2 := it.next()) {
                    v2 = LengthPercentageOrAuto.parse(tok2) ?? v1;
                }
                self_st.applyPhysicalInset(self_st.resolveLogicalSide(0), v1, weight);
                self_st.applyPhysicalInset(self_st.resolveLogicalSide(1), v2, weight);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-block-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.applyPhysicalInset(self_st.resolveLogicalSide(0), lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-block-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.applyPhysicalInset(self_st.resolveLogicalSide(1), lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-inline")) {
        let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
        if (tok1 := it.next()) {
            if (v1 := LengthPercentageOrAuto.parse(tok1)) {
                let v2 = v1;
                if (tok2 := it.next()) {
                    v2 = LengthPercentageOrAuto.parse(tok2) ?? v1;
                }
                self_st.applyPhysicalInset(self_st.resolveLogicalSide(2), v1, weight);
                self_st.applyPhysicalInset(self_st.resolveLogicalSide(3), v2, weight);
            }
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-inline-start")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.applyPhysicalInset(self_st.resolveLogicalSide(2), lpa, weight);
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(name, "inset-inline-end")) {
        if (lpa := LengthPercentageOrAuto.parse(val)) {
            self_st.applyPhysicalInset(self_st.resolveLogicalSide(3), lpa, weight);
        }
        return true;
    }

    return false;
}
