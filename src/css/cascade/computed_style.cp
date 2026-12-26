// src/css/cascade/computed_style.cp
// ComputedStyle struct, accessors, initForNode, pseudo decls, extractPaintStyle, var() resolution, and applyProperty dispatch.

import { NodeData, NodeType } from "../../dom/dom.cp";
import { HtmlTag } from "../../html/tags.cp";
import { WebfontStyleMetrics } from "../font_face.cp";
import { lookupLoadedWebfontVMetrics } from "../webfont_metrics.cp";
import { BreakValue, BreakInsideValue } from "../paged_media.cp";
import { Direction, UnicodeBidi } from "../bidi.cp";
import { CssColor, CssUnit, CssLength, CssProperty } from "cap:css";
import {
    OverflowWrapMode,
    isCssWideKeyword,
    copyAlignBuf,
    isValidObliqueAngleToken,
    parseFontSizeKeywordPx,
    ListStylePosition,
    BackgroundClip,
    ListStyleType,
    WhiteSpace,
    CssTextAlign,
    BoxOrient,
    BorderCollapse,
    CaptionSide,
    TableLayout,
    FloatMode,
    ClearMode,
    FlexWrap,
    CornerShape,
    CssCounterOp,
    Display,
    Visibility,
    BoxSizing,
    CssPosition,
    VerticalAlignKind,
    FlexDirection,
    JustifyContent,
    AlignItems,
    AlignSelf,
    cascadeViewportW,
    cascadeViewportH,
    cssIsIdentChar,
    internResolvedCustomProp,
    parseViewportLength,
    resolveViewportUnitPx,
    OverflowMode,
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
    PROP_COLOR,
    PROP_BG_COLOR,
    PROP_BG_IMAGE,
    PROP_OVERFLOW_X,
    PROP_BORDER_TOP_COLOR,
    PROP_BORDER_RIGHT_COLOR,
    PROP_BORDER_BOTTOM_COLOR,
    PROP_BORDER_LEFT_COLOR,
    PROP_OVERFLOW_Y,
    WritingMode,
    PROP_OVERFLOW_BLOCK,
    PROP_OVERFLOW_INLINE,
    PROP_BORDER_TOP_STYLE,
    PROP_BORDER_RIGHT_STYLE,
    PROP_BORDER_BOTTOM_STYLE,
    PROP_BORDER_LEFT_STYLE,
    BoxDecorationBreak,
    ColumnFill,
    TextBoxTrim,
    CssFontFeature,
    CssFontVariantCaps,
    TOTAL_PROP_SLOTS,
    ParsedBorderWidth,
    ObjectViewBox,
    BgRepeatMode,
    ObjectFit,
    BgSizeKeyword,
    ColorScheme,
    ContainerType,
    MaskImageKind,
    MaskMode,
    CssMaskComposite,
    MaskClip,
    MaskPosAxis,
    FilterChain,
    nextCssValueToken,
    canonicalizeCssPropertyName,
    CustomProp,
} from "./types.cp";
import {
    LegacyClipRect,
    ClipPathInset,
    ClipPath,
    CssBoxShadow,
    LengthPercentageOrAuto,
    resolveRawBorderWidth,
    ObjectPos,
    parseBoxQuad,
    parseBorderWidthToken,
} from "./values.cp";
import { ConicGradient, BgGradientKind, BgGradient, ResolvedPaintStyle } from "./shapes_grad.cp";
import { applyBoxProperty } from "./apply_box.cp";
import { applyLayoutProperty } from "./apply_layout.cp";
import { applyVisualProperty } from "./apply_visual.cp";
import { applyEffectsProperty, applyTransform, applyTransformOrigin } from "./apply_effects.cp";

pub struct ComputedStyle {
    display: Display = Display.block();
    visibility: Visibility = Visibility.Visible;
    box_sizing: BoxSizing = BoxSizing.ContentBox;
    position: CssPosition = CssPosition.Static;

    width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    width_reverted_to_ua: bool = false;
    height_reverted_to_ua: bool = false;
    min_width: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    min_height: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    max_width: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    max_height: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();

    margin_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    margin_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();

    padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();

    border_top_width: f32 = 0.0;
    border_right_width: f32 = 0.0;
    border_bottom_width: f32 = 0.0;
    border_left_width: f32 = 0.0;
    border_top_width_raw: f32 = 3.0;
    border_right_width_raw: f32 = 3.0;
    border_bottom_width_raw: f32 = 3.0;
    border_left_width_raw: f32 = 3.0;
    border_top_width_unit: u8 = 0;
    border_right_width_unit: u8 = 0;
    border_bottom_width_unit: u8 = 0;
    border_left_width_unit: u8 = 0;
    border_top_style: u8 = 0;
    border_right_style: u8 = 0;
    border_bottom_style: u8 = 0;
    border_left_style: u8 = 0;
    border_color: CssColor = CssColor.rgb(0, 0, 0);
    has_explicit_border_color: bool = false;
    border_top_color: CssColor = CssColor.rgb(0, 0, 0);
    border_right_color: CssColor = CssColor.rgb(0, 0, 0);
    border_bottom_color: CssColor = CssColor.rgb(0, 0, 0);
    border_left_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_top_color: bool = false;
    has_border_right_color: bool = false;
    has_border_bottom_color: bool = false;
    has_border_left_color: bool = false;
    border_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tl_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tr_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_br_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_bl_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tl_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_tr_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_br_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    border_bl_radius_y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    has_border_tl_radius_y: bool = false;
    has_border_tr_radius_y: bool = false;
    has_border_br_radius_y: bool = false;
    has_border_bl_radius_y: bool = false;
    corner_shape_tl: CornerShape = CornerShape.Round;
    corner_shape_tr: CornerShape = CornerShape.Round;
    corner_shape_br: CornerShape = CornerShape.Round;
    corner_shape_bl: CornerShape = CornerShape.Round;

    outline_width: f32 = 0.0;
    outline_color: CssColor = CssColor.rgb(0, 0, 0);
    has_explicit_outline_color: bool = false;
    outline_style_none: bool = true;
    outline_style_auto: bool = false;
    outline_color_auto: bool = false;
    outline_color_invert: bool = false;
    outline_offset: f32 = 0.0;

    legacy_clip: LegacyClipRect = LegacyClipRect{};
    clip_path_inset: ClipPathInset = ClipPathInset{};
    clip_path: ClipPath = ClipPath{};
    box_shadow: CssBoxShadow = CssBoxShadow{};

    top: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();

    flex_direction: FlexDirection = FlexDirection.Row;
    flex_wrap: FlexWrap = FlexWrap.NoWrap;
    justify_content: JustifyContent = JustifyContent.FlexStart;
    align_items: AlignItems = AlignItems.Stretch;
    align_self: AlignSelf = AlignSelf.Auto;
    flex_grow: f32 = 0.0;
    flex_shrink: f32 = 1.0;
    flex_basis: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();

    row_gap: f32 = 0.0;
    column_gap: f32 = 0.0;
    row_gap_pct: f32 = -1.0;
    column_gap_pct: f32 = -1.0;
    row_gap_calc_px: f32 = 0.0;
    row_gap_calc_pct: f32 = 0.0;
    row_gap_has_calc: bool = false;
    row_gap_is_normal: bool = true;
    column_gap_calc_px: f32 = 0.0;
    column_gap_calc_pct: f32 = 0.0;
    column_gap_has_calc: bool = false;
    column_gap_is_normal: bool = true;
    order: i32 = 0;
    parent_order: i32 = 0;
    grid_cols: u32 = 1;
    grid_col_span: u32 = 1;
    grid_row_span: u32 = 1;
    grid_col_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
    grid_col_track_count: u32 = 0;
    grid_row_tracks: [16]LengthPercentageOrAuto = [LengthPercentageOrAuto.autoVal(); 16];
    grid_row_track_count: u32 = 0;
    grid_template_columns_buf: [1024]u8 = [0; 1024];
    grid_template_columns_len: u16 = 0;
    grid_template_rows_buf: [1024]u8 = [0; 1024];
    grid_template_rows_len: u16 = 0;
    grid_template_areas_buf: [256]u8 = [0; 256];
    grid_template_areas_len: u16 = 0;
    grid_auto_columns_buf: [64]u8 = [0; 64];
    grid_auto_columns_len: u8 = 0;
    grid_auto_rows_buf: [64]u8 = [0; 64];
    grid_auto_rows_len: u8 = 0;
    grid_auto_flow: u8 = 0;
    grid_col_start: i32 = 0;
    grid_col_end: i32 = 0;
    grid_row_start: i32 = 0;
    grid_row_end: i32 = 0;
    grid_col_start_raw_buf: [48]u8 = [0; 48];
    grid_col_start_raw_len: u8 = 0;
    grid_col_end_raw_buf: [48]u8 = [0; 48];
    grid_col_end_raw_len: u8 = 0;
    grid_row_start_raw_buf: [48]u8 = [0; 48];
    grid_row_start_raw_len: u8 = 0;
    grid_row_end_raw_buf: [48]u8 = [0; 48];
    grid_row_end_raw_len: u8 = 0;
    grid_area_raw_buf: [64]u8 = [0; 64];
    grid_area_raw_len: u8 = 0;

    font_size_px: f32 = 16.0;
    line_height_px: f32 = 0.0;
    has_line_height: bool = false;
    line_height_is_number: bool = false;
    line_height_number: f32 = 0.0;
    text_box_trim: TextBoxTrim = TextBoxTrim.None;
    vertical_align_kind: VerticalAlignKind = VerticalAlignKind.Baseline;
    vertical_align_length: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    white_space: WhiteSpace = WhiteSpace.Normal;
    tab_size: f32 = 8.0;
    tab_size_is_length: bool = false;
    has_own_tab_size_lpa: bool = false;
    own_tab_size_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    direction: Direction = Direction.Ltr;
    unicode_bidi: UnicodeBidi = UnicodeBidi.Normal;
    is_dir_auto: bool = false;
    has_explicit_direction: bool = false;
    box_orient: BoxOrient = BoxOrient.Horizontal;
    webkit_line_clamp: u32 = 0;
    is_line_clamped: bool = false;
    font_family_buf: [256]u8 = [0; 256],
    font_family_len: usize = 0,
    font_variant_caps: CssFontVariantCaps = CssFontVariantCaps.Normal,
    font_feature_settings: [16]CssFontFeature = [CssFontFeature{}; 16],
    font_feature_count: u8 = 0,
    webfont: WebfontStyleMetrics = WebfontStyleMetrics{},
    before_content_buf: [64]u8 = [0; 64],
    before_content_len: usize = 0,
    has_before_content: bool = false,
    before_visibility: Visibility? = null,
    before_display: Display? = null,
    before_direction: Direction? = null,
    before_flex_direction: FlexDirection? = null,
    before_font_size_px: f32? = null,
    before_line_height_px: f32? = null,
    before_line_height_is_normal: bool = false,
    before_border_top: f32 = 0.0,
    before_border_right: f32 = 0.0,
    before_border_bottom: f32 = 0.0,
    before_border_left: f32 = 0.0,
    before_padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    before_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    before_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    before_background_color: CssColor? = null,
    before_grid_area_buf: [64]u8 = [0; 64],
    before_grid_area_len: usize = 0,
    before_content_expr_buf: [128]u8 = [0; 128],
    before_content_expr_len: usize = 0,
    before_list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_before_list_style_position: bool = false,
    before_resolved_list_item_val: i32 = 0,
    has_before_resolved_list_item_val: bool = false,
    has_before_marker_content: bool = false,
    before_marker_content_buf: [128]u8 = [0; 128],
    before_marker_content_len: usize = 0,
    after_content_buf: [64]u8 = [0; 64],
    after_content_len: usize = 0,
    has_after_content: bool = false,
    after_visibility: Visibility? = null,
    after_display: Display? = null,
    after_font_size_px: f32? = null,
    after_line_height_px: f32? = null,
    after_line_height_is_normal: bool = false,
    after_border_top: f32 = 0.0,
    after_border_right: f32 = 0.0,
    after_border_bottom: f32 = 0.0,
    after_border_left: f32 = 0.0,
    after_padding_top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_padding_left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx(),
    after_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    after_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal(),
    after_content_expr_buf: [128]u8 = [0; 128],
    after_content_expr_len: usize = 0,
    after_list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_after_list_style_position: bool = false,
    after_resolved_list_item_val: i32 = 0,
    has_after_resolved_list_item_val: bool = false,
    has_after_marker_content: bool = false,
    after_marker_content_buf: [128]u8 = [0; 128],
    after_marker_content_len: usize = 0,
    logical_pad: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4],
    logical_pad_weights: [4]u64 = [0; 4],
    logical_margin: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4],
    logical_margin_weights: [4]u64 = [0; 4],
    list_style_type: ListStyleType = ListStyleType.Decimal,
    list_style_position: ListStylePosition = ListStylePosition.Outside,
    has_list_style_image: bool = false,
    has_list_style_string: bool = false,
    list_style_string_buf: [128]u8 = [0; 128],
    list_style_string_len: usize = 0,
    has_marker_content_none: bool = false,
    has_marker_content: bool = false,
    marker_content_expr_buf: [128]u8 = [0; 128],
    marker_content_expr_len: usize = 0,
    marker_resolved_content_buf: [128]u8 = [0; 128],
    marker_resolved_content_len: usize = 0,
    has_marker_resolved_content: bool = false,
    marker_counter_resets: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_reset_count: usize = 0,
    marker_counter_incs: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_inc_count: usize = 0,
    marker_counter_sets: [4]CssCounterOp = [CssCounterOp{}; 4],
    marker_counter_set_count: usize = 0,
    has_quotes: bool = false,
    quote_open_buf: [16]u8 = [0; 16],
    quote_open_len: usize = 0,
    quote_close_buf: [16]u8 = [0; 16],
    quote_close_len: usize = 0,
    marker_has_quotes: bool = false,
    marker_quote_open_buf: [16]u8 = [0; 16],
    marker_quote_open_len: usize = 0,
    marker_quote_close_buf: [16]u8 = [0; 16],
    marker_quote_close_len: usize = 0,
    has_marker_font_size: bool = false,
    marker_font_size_px: f32 = 0.0,
    has_marker_color: bool = false,
    marker_color: CssColor = CssColor.rgba(0, 0, 0, 0),
    has_first_letter_color: bool = false,
    first_letter_color: CssColor = CssColor.rgba(0, 0, 0, 0),
    has_first_line_color: bool = false,
    first_line_color: CssColor = CssColor.rgba(0, 0, 0, 0),
    custom_list_style_buf: [32]u8 = [0; 32],
    custom_list_style_len: usize = 0,
    before_counter_resets: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_reset_count: usize = 0,
    before_counter_incs: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_inc_count: usize = 0,
    before_counter_sets: [2]CssCounterOp = [CssCounterOp{}; 2],
    before_counter_set_count: usize = 0,
    after_counter_resets: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_reset_count: usize = 0,
    after_counter_incs: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_inc_count: usize = 0,
    after_counter_sets: [2]CssCounterOp = [CssCounterOp{}; 2],
    after_counter_set_count: usize = 0,
    counter_prefix_buf: [16]u8 = [0; 16],
    counter_prefix_len: usize = 0,
    has_custom_counter_prefix: bool = false,
    counter_suffix_buf: [16]u8 = [0; 16],
    counter_suffix_len: usize = 0,
    has_custom_counter_suffix: bool = false,
    has_counter_reset: bool = false,
    counter_resets: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_reset_count: usize = 0,
    has_counter_inc: bool = false,
    counter_incs: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_inc_count: usize = 0,
    has_counter_set: bool = false,
    counter_sets: [4]CssCounterOp = [CssCounterOp{}; 4],
    counter_set_count: usize = 0,
    resolved_list_item_val: i32 = 0,
    has_resolved_list_item_val: bool = false,
    font_weight: f32 = 400.0,
    color: CssColor = CssColor.rgb(0, 0, 0);
    inherited_color: CssColor = CssColor.rgb(0, 0, 0);
    text_fill_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_text_fill_color: bool = false;
    text_decoration_underline: bool = false;
    text_decoration_line_through: bool = false;
    text_decoration_overline: bool = false;
    text_decoration_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_text_decoration_color: bool = false;
    text_decoration_thickness: f32 = 0.0;
    text_underline_offset: f32 = 0.0;
    pointer_events_none: bool = false;
    isolation_isolate: bool = false;
    background_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    accent_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_accent_color: bool = false;
    caret_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_caret_color: bool = false;
    placeholder_color: CssColor = CssColor.rgb(117, 117, 117);
    has_placeholder_color: bool = false;
    backdrop_background_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    backdrop_visibility: Visibility? = null;
    has_backdrop_rule: bool = false;
    has_fill_current_color: bool = false,
    has_fill_none: bool = false,
    svg_cx: []const u8 = "",
    svg_cy: []const u8 = "",
    svg_r: []const u8 = "",
    svg_rx: []const u8 = "",
    svg_ry: []const u8 = "",
    svg_x: []const u8 = "",
    svg_y: []const u8 = "",
    svg_width: []const u8 = "",
    svg_height: []const u8 = "",
    svg_stroke_width: []const u8 = "",
    opacity: f32 = 1.0;
    z_index: i32 = 0;
    has_z_index: bool = false;
    conic_gradient: ConicGradient = ConicGradient{};
    bg_gradient: BgGradient = BgGradient{};
    bg_gradient_layer_idx: usize = 0;
    bg_clip_is_text: [4]bool = [false; 4];
    bg_clip_count: usize = 0;
    background_clip: BackgroundClip = BackgroundClip.BorderBox;
    bg_image_url_buf: [1024]u8 = [0; 1024];
    bg_image_url_len: usize = 0;
    bg_filter_chain: FilterChain = FilterChain{};
    content_url: []const u8 = "";
    content_filter_chain: FilterChain = FilterChain{};
    bg_size_kw: BgSizeKeyword = BgSizeKeyword.Auto;
    bg_size_w_kind: u8 = 0; // 0=auto, 1=px, 2=pct, 5=mixed calc (val=px, pct=ratio*100.0)
    bg_size_w_val: f32 = 0.0;
    bg_size_w_pct: f32 = 0.0; // used when bg_size_w_kind == 5: percentage in [0..100] (ratio * 100.0)
    bg_size_h_kind: u8 = 0;
    bg_size_h_val: f32 = 0.0;
    bg_size_h_pct: f32 = 0.0; // used when bg_size_h_kind == 5: percentage in [0..100] (ratio * 100.0)
    bg_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    bg_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    bg_attachment_fixed: bool = false;
    bg_pos: ObjectPos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
    object_fit: ObjectFit = ObjectFit.Fill;
    object_pos: ObjectPos = ObjectPos {};
    object_view_box: ObjectViewBox = ObjectViewBox {};
    container_type: ContainerType = ContainerType.Normal;
    container_name_buf: [64]u8 = [0; 64];
    container_name_len: usize = 0;
    parent_container_type: ContainerType = ContainerType.Normal;
    parent_container_name_buf: [64]u8 = [0; 64];
    parent_container_name_len: usize = 0;
    contain_style: bool = false;
    contain_layout: bool = false;
    contain_paint: bool = false;
    animation_name_buf: [64]u8 = [0; 64];
    animation_name_len: usize = 0;
    animation_duration_s: f32 = 0.0;
    animation_delay_s: f32 = 0.0;
    animation_timing_buf: [64]u8 = [0; 64];
    animation_timing_len: usize = 0;
    animation_fill_mode: u8 = 0; // 0 = none, 1 = forwards, 2 = backwards, 3 = both
    contain_size: bool = false;
    contain_inline_size: bool = false;
    overflow_visible: bool = true;
    overflow_x: OverflowMode = OverflowMode.Visible;
    overflow_y: OverflowMode = OverflowMode.Visible;
    scrollbar_width: u8 = 0; // 0 = auto, 1 = thin, 2 = none
    scrollbar_gutter_stable: bool = false;
    scrollbar_gutter_both_edges: bool = false;
    scrollbar_color_non_auto: bool = false;
    parent_scrollbar_color_non_auto: bool = false;
    webkit_scrollbar_hidden: bool = false;
    transform_tx: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    transform_ty: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    transform_sx: f32 = 1.0;
    transform_sy: f32 = 1.0;
    has_transform_scale: bool = false;
    has_transform_prop: bool = false;
    transform_origin_x: f32 = 0.5;
    transform_origin_y: f32 = 0.5;
    transform_origin_x_is_px: bool = false;
    transform_origin_y_is_px: bool = false;
    has_transform_origin: bool = false;
    has_filter_effect: bool = false;
    filter_chain: FilterChain = FilterChain{};
    parent_has_filter_effect: bool = false;
    parent_filter_chain: FilterChain = FilterChain{};
    has_backdrop_filter: bool = false;
    backdrop_filter_chain: FilterChain = FilterChain{};
    parent_has_backdrop_filter: bool = false;
    parent_backdrop_filter_chain: FilterChain = FilterChain{};
    color_interpolation_filters: u8 = 0; // 0=linearrgb, 1=srgb, 2=auto
    parent_color_interpolation_filters: u8 = 0;
    flood_color: CssColor = CssColor.rgb(0, 0, 0);
    parent_flood_color: CssColor = CssColor.rgb(0, 0, 0);
    flood_opacity: f32 = 1.0;
    parent_flood_opacity: f32 = 1.0;
    lighting_color: CssColor = CssColor.rgb(255, 255, 255);
    parent_lighting_color: CssColor = CssColor.rgb(255, 255, 255);
    border_image_source_url: []const u8 = "";
    border_image_filter_chain: FilterChain = FilterChain{};
    border_image_gradient: BgGradient = BgGradient{};
    has_border_image_gradient: bool = false;
    border_image_slice: [4]f32 = [100.0; 4];
    border_image_slice_is_pct: [4]bool = [true; 4];
    border_image_slice_fill: bool = false;
    border_image_width: [4]f32 = [1.0; 4];
    border_image_width_kind: [4]u8 = [1; 4]; // 0=auto, 1=number, 2=px, 3=pct
    border_image_outset: [4]f32 = [0.0; 4];
    border_image_outset_is_px: [4]bool = [false; 4];
    border_image_repeat_x: u8 = 0; // 0=stretch, 1=repeat, 2=round, 3=space
    border_image_repeat_y: u8 = 0;
    will_change_backdrop_root: bool = false;
    has_mix_blend_mode: bool = false;
    mask_image_kind: MaskImageKind = MaskImageKind.None;
    mask_gradient: BgGradient = BgGradient{};
    mask_image_url: []const u8 = "";
    mask_filter_chain: FilterChain = FilterChain{};
    mask_mode: MaskMode = MaskMode.MatchSource;
    mask_pos_x: MaskPosAxis = MaskPosAxis{};
    mask_pos_y: MaskPosAxis = MaskPosAxis{};
    mask_size_w_kind: u8 = 0; // 0 = auto, 1 = px, 2 = percent
    mask_size_w_val: f32 = 0.0;
    mask_size_h_kind: u8 = 0;
    mask_size_h_val: f32 = 0.0;
    mask_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    mask_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    mask_extra_count: u8 = 0;
    mask_extra_kinds: [3]MaskImageKind = [MaskImageKind.None; 3];
    mask_extra_urls: [3][]const u8 = [""; 3];
    mask_extra_grads: [3]BgGradient = [BgGradient{}; 3];
    mask_extra_filters: [3]FilterChain = [FilterChain{}; 3];
    mask_pos_x_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
    mask_pos_y_list: [4]MaskPosAxis = [MaskPosAxis{}; 4];
    mask_pos_count: u8 = 0;
    mask_repeat_x_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
    mask_repeat_y_list: [4]BgRepeatMode = [BgRepeatMode.Repeat; 4];
    mask_repeat_count: u8 = 0;
    mask_composites: [4]CssMaskComposite = [CssMaskComposite.Add; 4];
    mask_composite_count: u8 = 0;
    mask_clips: [4]MaskClip = [MaskClip.BorderBox; 4];
    mask_clip_count: u8 = 0;
    aspect_ratio: f32 = 0.0;
    writing_mode: WritingMode = WritingMode.HorizontalTb;
    parent_writing_mode: WritingMode = WritingMode.HorizontalTb;
    ruby_position: u8 = 0; // 0=alternate/alternate over, 1=over, 2=under, 3=alternate under
    parent_ruby_position: u8 = 0;
    text_emphasis: u8 = 0; // bit 0=has emphasis style (!= none), bit 1=under (0=over)
    parent_text_emphasis: u8 = 0;
    text_orientation: u8 = 0; // 0=mixed, 1=upright, 2=sideways
    parent_text_orientation: u8 = 0;
    column_count: u32 = 0;
    column_fill: ColumnFill = ColumnFill.Balance;

    // Table & float properties
    color_scheme: ColorScheme = ColorScheme.Normal;
    has_bg_light_dark: bool = false;
    bg_light_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    bg_dark_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    has_color_light_dark: bool = false;
    color_light: CssColor = CssColor.rgb(0, 0, 0);
    color_dark: CssColor = CssColor.rgb(0, 0, 0);
    has_border_top_light_dark: bool = false;
    border_top_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_top_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_right_light_dark: bool = false;
    border_right_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_right_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_bottom_light_dark: bool = false;
    border_bottom_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_bottom_dark_color: CssColor = CssColor.rgb(0, 0, 0);
    has_border_left_light_dark: bool = false;
    border_left_light_color: CssColor = CssColor.rgb(0, 0, 0);
    border_left_dark_color: CssColor = CssColor.rgb(0, 0, 0);

    border_collapse: BorderCollapse = BorderCollapse.Separate;
    parent_border_collapse: BorderCollapse = BorderCollapse.Separate;
    border_spacing_h: f32 = 0.0;
    border_spacing_v: f32 = 0.0;
    has_own_border_spacing_lpa: bool = false;
    own_border_spacing_h_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    own_border_spacing_v_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    word_spacing_px: f32 = 0.0;
    parent_word_spacing_px: f32 = 0.0;
    has_own_word_spacing_lpa: bool = false;
    own_word_spacing_lpa: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    caption_side: CaptionSide = CaptionSide.Top;
    parent_caption_side: CaptionSide = CaptionSide.Top;
    empty_cells_hide: bool = false;
    parent_empty_cells_hide: bool = false;
    table_layout: TableLayout = TableLayout.Auto;
    float_mode: FloatMode = FloatMode.None;
    clear_mode: ClearMode = ClearMode.None;
    break_before: BreakValue = BreakValue.Auto;
    break_after: BreakValue = BreakValue.Auto;
    break_inside: BreakInsideValue = BreakInsideValue.Auto;
    box_decoration_break: BoxDecorationBreak = BoxDecorationBreak.Slice;

    // Parent values & native computed property serialization fields
    parent_display: Display = Display.inlineFlow();
    parent_font_size_px: f32 = 16.0;
    parent_line_height_px: f32 = 22.0;
    parent_font_weight: f32 = 400.0;
    parent_font_variant_caps: CssFontVariantCaps = CssFontVariantCaps.Normal;
    parent_font_feature_settings: [16]CssFontFeature = [CssFontFeature{}; 16];
    parent_font_feature_count: u8 = 0;
    parent_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_min_width: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_min_height: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    parent_max_width: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    parent_max_height: LengthPercentageOrAuto = LengthPercentageOrAuto.noneVal();
    parent_bg_pos: ObjectPos = ObjectPos { x_pct: 0.0, x_px: 0.0, y_pct: 0.0, y_px: 0.0 };
    parent_bg_color: CssColor = CssColor.rgba(0, 0, 0, 0);
    parent_bg_image_url_buf: [1024]u8 = [0; 1024];
    parent_bg_image_url_len: usize = 0;
    parent_bg_repeat_x: BgRepeatMode = BgRepeatMode.Repeat;
    parent_bg_repeat_y: BgRepeatMode = BgRepeatMode.Repeat;
    parent_bg_attachment_fixed: bool = false;
    parent_bg_size_kw: BgSizeKeyword = BgSizeKeyword.Auto;
    parent_bg_size_w_kind: u8 = 0;
    parent_bg_size_w_val: f32 = 0.0;
    parent_bg_size_w_pct: f32 = 0.0;
    parent_bg_size_h_kind: u8 = 0;
    parent_bg_size_h_val: f32 = 0.0;
    parent_bg_size_h_pct: f32 = 0.0;
    parent_bg_clip: BackgroundClip = BackgroundClip.BorderBox;
    parent_border_top_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_right_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_bottom_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_border_left_color: CssColor = CssColor.rgba(0, 0, 0, 255);
    parent_has_border_top_color: bool = false;
    parent_has_border_right_color: bool = false;
    parent_has_border_bottom_color: bool = false;
    parent_has_border_left_color: bool = false;
    parent_border_top_width: f32 = 0.0;
    parent_border_right_width: f32 = 0.0;
    parent_border_bottom_width: f32 = 0.0;
    parent_border_left_width: f32 = 0.0;
    parent_border_top_style: u8 = 0;
    parent_border_right_style: u8 = 0;
    parent_border_bottom_style: u8 = 0;
    parent_border_left_style: u8 = 0;
    parent_direction: Direction = Direction.Ltr;
    parent_text_align: CssTextAlign = CssTextAlign.Start;
    parent_overflow_wrap: OverflowWrapMode = OverflowWrapMode.Normal;
    parent_word_break: u8 = 0;
    parent_line_break: u8 = 0;
    parent_text_transform_case: u8 = 0;
    parent_text_transform_full_width: bool = false;
    parent_text_transform_full_size_kana: bool = false;
    parent_z_index: i32 = 0;
    parent_has_z_index: bool = false;
    parent_align_content_buf: [48]u8 = [0; 48];
    parent_align_content_len: u8 = 0;
    parent_align_items_buf: [48]u8 = [0; 48];
    parent_align_items_len: u8 = 0;
    parent_align_self_buf: [48]u8 = [0; 48];
    parent_align_self_len: u8 = 0;
    parent_justify_content_buf: [48]u8 = [0; 48];
    parent_justify_content_len: u8 = 0;
    parent_justify_items_buf: [48]u8 = [0; 48];
    parent_justify_items_len: u8 = 0;
    parent_justify_self_buf: [48]u8 = [0; 48];
    parent_justify_self_len: u8 = 0;

    align_content_buf: [48]u8 = [0; 48];
    align_content_len: u8 = 0;
    align_items_buf: [48]u8 = [0; 48];
    align_items_len: u8 = 0;
    align_self_buf: [48]u8 = [0; 48];
    align_self_len: u8 = 0;
    justify_content_buf: [48]u8 = [0; 48];
    justify_content_len: u8 = 0;
    justify_items_buf: [48]u8 = [0; 48];
    justify_items_len: u8 = 0;
    justify_self_buf: [48]u8 = [0; 48];
    justify_self_len: u8 = 0;

    overflow_wrap: OverflowWrapMode = OverflowWrapMode.Normal;
    word_break: u8 = 0; // 0=normal, 1=break-all, 2=keep-all, 3=break-word
    line_break: u8 = 0; // 0=auto, 1=loose, 2=normal, 3=strict, 4=anywhere
    text_align: CssTextAlign = CssTextAlign.Start;
    text_transform_case: u8 = 0;
    text_transform_full_width: bool = false;
    text_transform_full_size_kana: bool = false;
    overflow_inline_val: OverflowMode = OverflowMode.Visible;
    overflow_block_val: OverflowMode = OverflowMode.Visible;

    has_all_shorthand: bool = false;
    align_needs_js_mask: u8 = 0;
    font_size_needs_js: bool = false;
    font_weight_needs_js: bool = false;
    z_index_needs_js: bool = false;
    direction_needs_js: bool = false;
    text_align_needs_js: bool = false;
    overflow_wrap_needs_js: bool = false;
    text_transform_needs_js: bool = false;
    overflow_logical_needs_js: bool = false;

    // 64-bit packed cascade weight per property slot
    weights: [TOTAL_PROP_SLOTS]u64 = [0; TOTAL_PROP_SLOTS];
    zoom: f32 = 1.0;
    parent_zoom: f32 = 1.0;

    // Inherited CSS custom properties (`--*`)
    custom_props: [16]CustomProp = [CustomProp{}; 16],
    custom_prop_count: usize = 0,

    fn clipsOverflowX(): bool {
        if (_.overflow_x != OverflowMode.Visible) return true;
        if (_.overflow_y != OverflowMode.Visible && _.overflow_y != OverflowMode.Clip) return true;
        return false;
    }

    fn bgImageUrl(): []const u8 {
        return _.bg_image_url_buf[0.._.bg_image_url_len];
    }

    fn containerName(): []const u8 {
        return _.container_name_buf[0.._.container_name_len];
    }

    fn containerTypeStr(): []const u8 {
        return _.container_type.asStr();
    }

    fn clipsOverflowY(): bool {
        if (_.overflow_y != OverflowMode.Visible) return true;
        if (_.overflow_x != OverflowMode.Visible && _.overflow_x != OverflowMode.Clip) return true;
        return false;
    }

    fn syncOverflowVisible(*_) {
        _.overflow_visible = (_.overflow_x == OverflowMode.Visible && _.overflow_y == OverflowMode.Visible);
    }

    fn alignContentStr(): []const u8 {
        if (_.align_content_len == 0) return "normal";
        return _.align_content_buf[0.._.align_content_len];
    }

    fn alignItemsStr(): []const u8 {
        if (_.align_items_len == 0) return "normal";
        return _.align_items_buf[0.._.align_items_len];
    }

    fn alignSelfStr(): []const u8 {
        if (_.align_self_len == 0) return "auto";
        return _.align_self_buf[0.._.align_self_len];
    }

    fn justifyContentStr(): []const u8 {
        if (_.justify_content_len == 0) return "normal";
        return _.justify_content_buf[0.._.justify_content_len];
    }

    fn justifyItemsStr(): []const u8 {
        if (_.justify_items_len == 0) return "normal";
        return _.justify_items_buf[0.._.justify_items_len];
    }

    fn justifySelfStr(): []const u8 {
        if (_.justify_self_len == 0) return "auto";
        return _.justify_self_buf[0.._.justify_self_len];
    }

    fn gridTemplateColumnsStr(): []const u8 {
        if (_.grid_template_columns_len == 0) return "";
        return _.grid_template_columns_buf[0.._.grid_template_columns_len];
    }

    fn gridTemplateRowsStr(): []const u8 {
        if (_.grid_template_rows_len == 0) return "";
        return _.grid_template_rows_buf[0.._.grid_template_rows_len];
    }

    fn setGridTemplateColumns(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_columns_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_columns_buf.len);
        @memcpy(_.grid_template_columns_buf[0..n], trimmed[0..n]);
        _.grid_template_columns_len = @intCast(n);
    }

    fn setGridTemplateRows(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_rows_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_rows_buf.len);
        @memcpy(_.grid_template_rows_buf[0..n], trimmed[0..n]);
        _.grid_template_rows_len = @intCast(n);
    }

    fn gridTemplateAreasStr(): []const u8 {
        if (_.grid_template_areas_len == 0) return "";
        return _.grid_template_areas_buf[0.._.grid_template_areas_len];
    }

    fn setGridTemplateAreas(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) {
            _.grid_template_areas_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_template_areas_buf.len);
        @memcpy(_.grid_template_areas_buf[0..n], trimmed[0..n]);
        _.grid_template_areas_len = @intCast(n);
    }

    fn gridAutoColumnsStr(): []const u8 {
        if (_.grid_auto_columns_len == 0) return "";
        return _.grid_auto_columns_buf[0.._.grid_auto_columns_len];
    }

    fn setGridAutoColumns(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_auto_columns_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_auto_columns_buf.len);
        @memcpy(_.grid_auto_columns_buf[0..n], trimmed[0..n]);
        _.grid_auto_columns_len = @intCast(n);
    }

    fn gridAutoRowsStr(): []const u8 {
        if (_.grid_auto_rows_len == 0) return "";
        return _.grid_auto_rows_buf[0.._.grid_auto_rows_len];
    }

    fn setGridAutoRows(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_auto_rows_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_auto_rows_buf.len);
        @memcpy(_.grid_auto_rows_buf[0..n], trimmed[0..n]);
        _.grid_auto_rows_len = @intCast(n);
    }

    fn gridColStartRawStr(): []const u8 {
        if (_.grid_col_start_raw_len == 0) return "";
        return _.grid_col_start_raw_buf[0.._.grid_col_start_raw_len];
    }

    fn gridColEndRawStr(): []const u8 {
        if (_.grid_col_end_raw_len == 0) return "";
        return _.grid_col_end_raw_buf[0.._.grid_col_end_raw_len];
    }

    fn gridRowStartRawStr(): []const u8 {
        if (_.grid_row_start_raw_len == 0) return "";
        return _.grid_row_start_raw_buf[0.._.grid_row_start_raw_len];
    }

    fn gridRowEndRawStr(): []const u8 {
        if (_.grid_row_end_raw_len == 0) return "";
        return _.grid_row_end_raw_buf[0.._.grid_row_end_raw_len];
    }

    fn gridAreaRawStr(): []const u8 {
        if (_.grid_area_raw_len == 0) return "";
        return _.grid_area_raw_buf[0.._.grid_area_raw_len];
    }

    static fn setGridLineRaw(buf: *[48]u8, len_out: *u8, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            len_out.* = 0;
            return;
        }
        const n = @min(trimmed.len, 48);
        @memcpy(buf[0..n], trimmed[0..n]);
        len_out.* = @intCast(n);
    }

    fn setGridAreaRaw(*_, raw: []const u8) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "auto")) {
            _.grid_area_raw_len = 0;
            return;
        }
        const n = @min(trimmed.len, _.grid_area_raw_buf.len);
        @memcpy(_.grid_area_raw_buf[0..n], trimmed[0..n]);
        _.grid_area_raw_len = @intCast(n);
    }

    fn resolvedOverflowX(): OverflowMode {
        const is_vert = _.writing_mode.isVertical();
        let ox = _.overflow_x;
        let oy = _.overflow_y;
        const log_x_slot = if (is_vert) PROP_OVERFLOW_BLOCK else PROP_OVERFLOW_INLINE;
        const log_x_val = if (is_vert) _.overflow_block_val else _.overflow_inline_val;
        const log_y_slot = if (is_vert) PROP_OVERFLOW_INLINE else PROP_OVERFLOW_BLOCK;
        const log_y_val = if (is_vert) _.overflow_inline_val else _.overflow_block_val;
        if (_.weights[log_x_slot] > 0 && _.weights[log_x_slot] >= _.weights[PROP_OVERFLOW_X]) ox = log_x_val;
        if (_.weights[log_y_slot] > 0 && _.weights[log_y_slot] >= _.weights[PROP_OVERFLOW_Y]) oy = log_y_val;
        if (ox == OverflowMode.Visible && oy != OverflowMode.Visible && oy != OverflowMode.Clip) return OverflowMode.Auto;
        return ox;
    }

    fn resolvedOverflowY(): OverflowMode {
        const is_vert = _.writing_mode.isVertical();
        let ox = _.overflow_x;
        let oy = _.overflow_y;
        const log_x_slot = if (is_vert) PROP_OVERFLOW_BLOCK else PROP_OVERFLOW_INLINE;
        const log_x_val = if (is_vert) _.overflow_block_val else _.overflow_inline_val;
        const log_y_slot = if (is_vert) PROP_OVERFLOW_INLINE else PROP_OVERFLOW_BLOCK;
        const log_y_val = if (is_vert) _.overflow_inline_val else _.overflow_block_val;
        if (_.weights[log_x_slot] > 0 && _.weights[log_x_slot] >= _.weights[PROP_OVERFLOW_X]) ox = log_x_val;
        if (_.weights[log_y_slot] > 0 && _.weights[log_y_slot] >= _.weights[PROP_OVERFLOW_Y]) oy = log_y_val;
        if (oy == OverflowMode.Visible && ox != OverflowMode.Visible && ox != OverflowMode.Clip) return OverflowMode.Auto;
        return oy;
    }

    fn formatTextTransform(out_buf: []u8): []const u8 {
        if (_.text_transform_case == 4) return "math-auto";
        if (_.text_transform_case == 0 && !_.text_transform_full_width && !_.text_transform_full_size_kana) return "none";
        let pos: usize = 0;
        const case_str: []const u8 = if (_.text_transform_case == 1) "capitalize"
            else if (_.text_transform_case == 2) "uppercase"
            else if (_.text_transform_case == 3) "lowercase"
            else "";
        if (case_str.len > 0 && pos + case_str.len <= out_buf.len) {
            @memcpy(out_buf[pos .. pos + case_str.len], case_str);
            pos += case_str.len;
        }
        if (_.text_transform_full_width) {
            if (pos > 0 && pos < out_buf.len) { out_buf[pos] = ' '; pos += 1; }
            const s = "full-width";
            if (pos + s.len <= out_buf.len) { @memcpy(out_buf[pos .. pos + s.len], s); pos += s.len; }
        }
        if (_.text_transform_full_size_kana) {
            if (pos > 0 && pos < out_buf.len) { out_buf[pos] = ' '; pos += 1; }
            const s = "full-size-kana";
            if (pos + s.len <= out_buf.len) { @memcpy(out_buf[pos .. pos + s.len], s); pos += s.len; }
        }
        return out_buf[0..pos];
    }

    fn naturalAscent(): f32 {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        if (_.font_family_len > 0) {
            if (wf := lookupLoadedWebfontVMetrics(_.font_family_buf[0.._.font_family_len])) {
                return fs * wf.ascent_ratio;
            }
        }
        return @round(fs * (17.0 / 16.0));
    }

    fn naturalDescent(): f32 {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        if (_.font_family_len > 0) {
            if (wf := lookupLoadedWebfontVMetrics(_.font_family_buf[0.._.font_family_len])) {
                return fs * wf.descent_ratio;
            }
        }
        return @round(fs * (5.0 / 16.0));
    }

    fn naturalLineHeight(): f32 {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        if (_.font_family_len > 0) {
            if (wf := lookupLoadedWebfontVMetrics(_.font_family_buf[0.._.font_family_len])) {
                return fs * (wf.ascent_ratio + wf.descent_ratio + wf.line_gap_ratio);
            }
        }
        return _.naturalAscent() + _.naturalDescent();
    }

    fn xHeightRatio(): f32 {
        if (_.hasFontFamily("Bungee")) return 0.72;
        if (_.hasFontFamily("serif") && !_.hasFontFamily("sans-serif")) return 0.45;
        return 0.50;
    }

    fn resolvedLineHeight(): f32 {
        if (!_.has_line_height) {
            return _.naturalLineHeight();
        }
        if (_.line_height_is_number) {
            const fs = if (_.font_size_px >= 0.0 && std.math.isFinite(_.font_size_px)) _.font_size_px else 16.0;
            return fs * _.line_height_number;
        }
        return _.line_height_px;
    }

    fn applyPseudoStyleDecl(*_, is_before: bool, is_after: bool, name: []const u8, val: []const u8, root_font_px: f32) {
        if (std.ascii.eqlIgnoreCase(name, "font-size")) {
            const trimmed_fs = std.mem.trim(u8, val, " \t\r\n");
            let parsed_fs: f32? = null;
            if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
                parsed_fs = 16.0;
            } else if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
                parsed_fs = _.font_size_px;
            } else if (kw_px := parseFontSizeKeywordPx(trimmed_fs, _.font_size_px)) {
                parsed_fs = kw_px;
            } else if (l := CssLength.parse(trimmed_fs)) {
                if (l.value >= 0.0 && !(l.unit == CssUnit.Unitless && l.value != 0.0)) {
                    let fs: f32 = 16.0;
                    if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        fs = _.font_size_px * ratio;
                    } else if (l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        fs = _.font_size_px * mult;
                    } else {
                        fs = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                    }
                    parsed_fs = @max(@as(f32, 0.0), fs);
                }
            } else if (vp_fs := parseViewportLength(trimmed_fs)) {
                const fs: f32 = @floatCast(resolveViewportUnitPx(vp_fs.value, vp_fs.kind, cascadeViewportW(), cascadeViewportH(), _.writing_mode.isVertical()));
                parsed_fs = @max(@as(f32, 0.0), fs);
            }
            if (fs := parsed_fs) {
                if (is_before) _.before_font_size_px = fs;
                if (is_after) _.after_font_size_px = fs;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "line-height")) {
            const trimmed_lh = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(trimmed_lh, "normal")) {
                if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
            } else if (l := CssLength.parse(trimmed_lh)) {
                if (is_before) {
                    const base_fs = _.before_font_size_px ?? _.font_size_px;
                    let lh_px: f32 = 0.0;
                    if (l.unit == CssUnit.Unitless || l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        lh_px = base_fs * mult;
                    } else if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        lh_px = base_fs * ratio;
                    } else {
                        lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                    }
                    _.before_line_height_is_normal = false;
                    _.before_line_height_px = lh_px;
                }
                if (is_after) {
                    const base_fs = _.after_font_size_px ?? _.font_size_px;
                    let lh_px: f32 = 0.0;
                    if (l.unit == CssUnit.Unitless || l.unit == CssUnit.Em) {
                        const mult: f32 = @floatCast(l.value);
                        lh_px = base_fs * mult;
                    } else if (l.unit == CssUnit.Percent) {
                        const ratio: f32 = @floatCast(l.value / 100.0);
                        lh_px = base_fs * ratio;
                    } else {
                        lh_px = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                    }
                    _.after_line_height_is_normal = false;
                    _.after_line_height_px = lh_px;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "font")) {
            let it = std.mem.tokenizeAny(u8, val, " \t\r\n");
            let found_size = false;
            let expect_lh = false;
            while (tok := it.next()) {
                if (!found_size) {
                    if (slash_idx := std.mem.indexOfScalar(u8, tok, '/')) {
                        const sz_str = tok[0..slash_idx];
                        const lh_str = tok[slash_idx + 1 ..];
                        _.applyPseudoStyleDecl(is_before, is_after, "font-size", sz_str, root_font_px);
                        found_size = true;
                        if (lh_str.len == 0) {
                            expect_lh = true;
                        } else {
                            _.applyPseudoStyleDecl(is_before, is_after, "line-height", lh_str, root_font_px);
                        }
                    } else if (std.ascii.endsWithIgnoreCase(tok, "deg") || std.ascii.endsWithIgnoreCase(tok, "rad") || std.ascii.endsWithIgnoreCase(tok, "grad") || std.ascii.endsWithIgnoreCase(tok, "turn")) {
                        if (!isValidObliqueAngleToken(tok)) return;
                        continue;
                    } else if (l := CssLength.parse(tok)) {
                        if (l.unit != CssUnit.Unitless) {
                            _.applyPseudoStyleDecl(is_before, is_after, "font-size", tok, root_font_px);
                            if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                            if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
                            found_size = true;
                        }
                    } else if (parseFontSizeKeywordPx(tok, _.font_size_px) != null) {
                        _.applyPseudoStyleDecl(is_before, is_after, "font-size", tok, root_font_px);
                        if (is_before) { _.before_line_height_is_normal = true; _.before_line_height_px = null; }
                        if (is_after) { _.after_line_height_is_normal = true; _.after_line_height_px = null; }
                        found_size = true;
                    }
                } else if (expect_lh) {
                    _.applyPseudoStyleDecl(is_before, is_after, "line-height", tok, root_font_px);
                    expect_lh = false;
                } else {
                    break;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
            if (lp := ListStylePosition.parse(val)) {
                if (is_before) {
                    _.before_list_style_position = lp;
                    _.has_before_list_style_position = true;
                }
                if (is_after) {
                    _.after_list_style_position = lp;
                    _.has_after_list_style_position = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "list-style-position")) {
            if (lp := ListStylePosition.parse(val)) {
                if (is_before) {
                    _.before_list_style_position = lp;
                    _.has_before_list_style_position = true;
                }
                if (is_after) {
                    _.after_list_style_position = lp;
                    _.has_after_list_style_position = true;
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border")) {
            const bw = parseBorderWidthToken(val, root_font_px);
            if (is_before) { _.before_border_top = bw; _.before_border_right = bw; _.before_border_bottom = bw; _.before_border_left = bw; }
            if (is_after) { _.after_border_top = bw; _.after_border_right = bw; _.after_border_bottom = bw; _.after_border_left = bw; }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-width")) {
            let bws: [4]f32 = [0.0; 4];
            let cnt: usize = 0;
            let pos: usize = 0;
            while (cnt < 4) {
                const tok_opt = nextCssValueToken(val, &pos);
                if (tok_opt == null) break;
                bws[cnt] = parseBorderWidthToken(tok_opt.?, root_font_px);
                cnt += 1;
            }
            if (cnt > 0) {
                const t_w = bws[0];
                const r_w = if (cnt >= 2) bws[1] else bws[0];
                const b_w = if (cnt >= 3) bws[2] else bws[0];
                const l_w = if (cnt >= 4) bws[3] else r_w;
                if (is_before) { _.before_border_top = t_w; _.before_border_right = r_w; _.before_border_bottom = b_w; _.before_border_left = l_w; }
                if (is_after) { _.after_border_top = t_w; _.after_border_right = r_w; _.after_border_bottom = b_w; _.after_border_left = l_w; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-top") || std.ascii.eqlIgnoreCase(name, "border-top-width")) {
            const bw = parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_top = bw;
            if (is_after) _.after_border_top = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-right") || std.ascii.eqlIgnoreCase(name, "border-right-width")) {
            const bw = parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_right = bw;
            if (is_after) _.after_border_right = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-bottom") || std.ascii.eqlIgnoreCase(name, "border-bottom-width")) {
            const bw = parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_bottom = bw;
            if (is_after) _.after_border_bottom = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "border-left") || std.ascii.eqlIgnoreCase(name, "border-left-width")) {
            const bw = parseBorderWidthToken(val, root_font_px);
            if (is_before) _.before_border_left = bw;
            if (is_after) _.after_border_left = bw;
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding")) {
            if (quad := parseBoxQuad(val)) {
                if (is_before) { _.before_padding_top = quad.top; _.before_padding_right = quad.right; _.before_padding_bottom = quad.bottom; _.before_padding_left = quad.left; }
                if (is_after) { _.after_padding_top = quad.top; _.after_padding_right = quad.right; _.after_padding_bottom = quad.bottom; _.after_padding_left = quad.left; }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-top")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_top = lpa;
                if (is_after) _.after_padding_top = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-right")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_right = lpa;
                if (is_after) _.after_padding_right = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-bottom")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_bottom = lpa;
                if (is_after) _.after_padding_bottom = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "padding-left")) {
            if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_padding_left = lpa;
                if (is_after) _.after_padding_left = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "width")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_width = LengthPercentageOrAuto.autoVal();
                if (is_after) _.after_width = LengthPercentageOrAuto.autoVal();
            } else if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_width = lpa;
                if (is_after) _.after_width = lpa;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "direction")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_direction = null;
            } else if (dir_v := Direction.parse(tv)) {
                if (is_before) _.before_direction = dir_v;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "flex-direction")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_flex_direction = null;
            } else if (fd := FlexDirection.parse(tv)) {
                if (is_before) _.before_flex_direction = fd;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "background-color") || std.ascii.eqlIgnoreCase(name, "background")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_background_color = null;
            } else if (c := CssColor.parse(tv)) {
                if (is_before) _.before_background_color = c;
            } else if (std.ascii.eqlIgnoreCase(name, "background")) {
                let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
                while (tok := it.next()) {
                    if (c := CssColor.parse(tok)) {
                        if (is_before) _.before_background_color = c;
                        break;
                    }
                }
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "grid-area")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (is_before) {
                const gl = @min(tv.len, _.before_grid_area_buf.len);
                if (gl > 0) @memcpy(_.before_grid_area_buf[0..gl], tv[0..gl]);
                _.before_grid_area_len = gl;
            }
            return;
        }
        if (std.ascii.eqlIgnoreCase(name, "height")) {
            const tv = std.mem.trim(u8, val, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
                if (is_before) _.before_height = LengthPercentageOrAuto.autoVal();
                if (is_after) _.after_height = LengthPercentageOrAuto.autoVal();
            } else if (lpa := LengthPercentageOrAuto.parse(val)) {
                if (is_before) _.before_height = lpa;
                if (is_after) _.after_height = lpa;
            }
            return;
        }
    }

    /// Returns the raw `grid-area` string from `::before` pseudo-element rules.
    fn beforeGridAreaRawStr(): []const u8 {
        return _.before_grid_area_buf[0.._.before_grid_area_len];
    }

    /// Initializes UA default display, margins, paddings, and typography per W3C HTML5 spec.
    fn finalizeTabSize(*_, root_font_px: f32) {
        if (_.has_own_tab_size_lpa) {
            const ts_px = _.own_tab_size_lpa.resolvePx(0.0, _.font_size_px, root_font_px, 0.0, 0.0);
            if (std.math.isFinite(ts_px) && ts_px >= 0.0) {
                _.tab_size = ts_px;
                _.tab_size_is_length = true;
            }
        }
    }

    fn initForNode(*_, node: *const NodeData, parent_style: (*const ComputedStyle)?) {
        // [hidden] attribute takes absolute precedence
        if (node.hasAttribute("hidden")) {
            _.display = Display.none();
            return;
        }

        const tag = HtmlTag.fromStr(node.tag_name);

        switch (tag) {
            .Head, .Style, .Script, .Meta, .Link, .Title, .Template,
            .Param, .Track, .Source, .Noscript, .Datalist => {
                _.display = Display.none();
            },
            .Dialog => {
                if (node.hasAttribute("open")) {
                    _.display = Display.block();
                } else {
                    _.display = Display.none();
                }
            },
            .A, .Abbr, .B, .Bdi, .Bdo, .Cite, .Code, .Data, .Dfn, .Em,
            .I, .Kbd, .Mark, .Q, .S, .Samp, .Small, .Span, .Strong,
            .Sub, .Sup, .Time, .U, .Var, .Wbr, .Label => {
                _.display = Display.inlineFlow();
            },
            .Input => {
                if (t_attr := node.getAttribute("type")) {
                    const t_trim = std.mem.trim(u8, t_attr, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(t_trim, "hidden")) {
                        _.display = Display.none();
                    } else {
                        _.display = Display.inlineBlock();
                    }
                } else {
                    _.display = Display.inlineBlock();
                }
            },
            .Button, .Select, .Textarea, .Img, .Video, .Audio,
            .Canvas, .Iframe, .Embed, .Object, .Progress, .Meter => {
                _.display = Display.inlineBlock();
            },
            .Table => {
                _.display = Display.table();
                _.box_sizing = BoxSizing.BorderBox;
                _.border_spacing_h = 2.0;
                _.border_spacing_v = 2.0;
            },
            .Thead => {
                _.display = Display.tableHeaderGroup();
            },
            .Tbody => {
                _.display = Display.tableRowGroup();
            },
            .Tfoot => {
                _.display = Display.tableFooterGroup();
            },
            .Tr => {
                _.display = Display.tableRow();
            },
            .Td, .Th => {
                _.display = Display.tableCell();
                _.padding_top = LengthPercentageOrAuto.px(1.0);
                _.padding_right = LengthPercentageOrAuto.px(1.0);
                _.padding_bottom = LengthPercentageOrAuto.px(1.0);
                _.padding_left = LengthPercentageOrAuto.px(1.0);
            },
            .Caption => {
                _.display = Display.tableCaption();
            },
            .Col => {
                _.display = Display.tableColumn();
            },
            .Colgroup => {
                _.display = Display.tableColumnGroup();
            },
            .Unknown => {
                // Non-Element nodes (e.g. `#shadow-root` Document) and HTML5/legacy block tags
                // absent from HtmlTag stay block; true unknown/custom elements (e.g. `<x>`, `<m>`)
                // default to `inline` per CSS Display 3.
                if (node.node_type != NodeType.Element
                    || node.hasTag("search")
                    || node.hasTag("dir")
                    || node.hasTag("listing"))
                {
                    _.display = Display.block();
                } else {
                    _.display = Display.inlineFlow();
                }
            },
            * => {
                _.display = Display.block();
            },
        }

        if (node.hasTag("ruby") || node.hasTag("rb") || node.hasTag("rt") || node.hasTag("rtc")) {
            _.display = Display.inlineFlow();
        } else if (node.hasTag("rp")) {
            _.display = Display.none();
        }

        if (node.hasAttribute("popover")) {
            const in_top_layer = (node.popover_open || node.overlay_transition_out) && !node.overlay_transition_in;
            if (!in_top_layer) {
                _.display = Display.none();
            } else {
                _.position = CssPosition.Fixed;
                _.top = LengthPercentageOrAuto.zeroPx();
                _.right = LengthPercentageOrAuto.zeroPx();
                _.bottom = LengthPercentageOrAuto.zeroPx();
                _.left = LengthPercentageOrAuto.zeroPx();
                _.z_index = 2147483647;
                _.has_z_index = true;
            }
        }

        switch (tag) {
            .Body => {
                _.margin_top = LengthPercentageOrAuto.px(8.0);
                _.margin_right = LengthPercentageOrAuto.px(8.0);
                _.margin_bottom = LengthPercentageOrAuto.px(8.0);
                _.margin_left = LengthPercentageOrAuto.px(8.0);
            },
            .H1 => {
                _.font_size_px = 32.0;
                _.margin_top = LengthPercentageOrAuto.px(21.44);
                _.margin_bottom = LengthPercentageOrAuto.px(21.44);
            },
            .H2 => {
                _.font_size_px = 24.0;
                _.margin_top = LengthPercentageOrAuto.px(19.92);
                _.margin_bottom = LengthPercentageOrAuto.px(19.92);
            },
            .H3 => {
                _.font_size_px = 18.72;
                _.margin_top = LengthPercentageOrAuto.px(18.72);
                _.margin_bottom = LengthPercentageOrAuto.px(18.72);
            },
            .H4 => {
                _.font_size_px = 16.0;
                _.margin_top = LengthPercentageOrAuto.px(21.28);
                _.margin_bottom = LengthPercentageOrAuto.px(21.28);
            },
            .H5 => {
                _.font_size_px = 13.28;
                _.margin_top = LengthPercentageOrAuto.px(22.17);
                _.margin_bottom = LengthPercentageOrAuto.px(22.17);
            },
            .H6 => {
                _.font_size_px = 10.72;
                _.margin_top = LengthPercentageOrAuto.px(24.97);
                _.margin_bottom = LengthPercentageOrAuto.px(24.97);
            },
            .P => {
                _.margin_top = LengthPercentageOrAuto.em(1.0);
                _.margin_bottom = LengthPercentageOrAuto.em(1.0);
            },
            .Ul, .Ol => {
                _.margin_top = LengthPercentageOrAuto.px(16.0);
                _.margin_bottom = LengthPercentageOrAuto.px(16.0);
                _.recordLogicalPadding(2, LengthPercentageOrAuto.px(40.0), 1);
            },
            .Blockquote, .Figure => {
                _.margin_top = LengthPercentageOrAuto.px(16.0);
                _.margin_bottom = LengthPercentageOrAuto.px(16.0);
                _.margin_left = LengthPercentageOrAuto.px(40.0);
                _.margin_right = LengthPercentageOrAuto.px(40.0);
            },
            .Hr => {
                _.margin_top = LengthPercentageOrAuto.px(8.0);
                _.margin_bottom = LengthPercentageOrAuto.px(8.0);
                _.border_top_width = 1.0;
                _.border_top_width_raw = 1.0;
                _.border_top_style = 1;
                _.border_color = CssColor.rgb(204, 204, 204);
                _.has_explicit_border_color = true;
            },
            .Button => {
                _.box_sizing = BoxSizing.BorderBox;
                _.padding_top = LengthPercentageOrAuto.px(1.0);
                _.padding_right = LengthPercentageOrAuto.px(6.0);
                _.padding_bottom = LengthPercentageOrAuto.px(1.0);
                _.padding_left = LengthPercentageOrAuto.px(6.0);
                _.background_color = CssColor.rgb(239, 239, 239);
                _.border_top_width = 1.0;
                _.border_right_width = 1.0;
                _.border_bottom_width = 1.0;
                _.border_left_width = 1.0;
                _.border_top_width_raw = 1.0;
                _.border_right_width_raw = 1.0;
                _.border_bottom_width_raw = 1.0;
                _.border_left_width_raw = 1.0;
                _.border_top_style = 1;
                _.border_right_style = 1;
                _.border_bottom_style = 1;
                _.border_left_style = 1;
                _.border_color = CssColor.rgb(118, 118, 118);
                _.has_explicit_border_color = true;
            },
            .Input, .Textarea, .Select => {
                let is_radio_or_checkbox = false;
                if (tag == .Input) {
                    if (t_attr := node.getAttribute("type")) {
                        const t_trim = std.mem.trim(u8, t_attr, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(t_trim, "radio") || std.ascii.eqlIgnoreCase(t_trim, "checkbox")) {
                            is_radio_or_checkbox = true;
                        }
                    }
                }
                if (!is_radio_or_checkbox) {
                    _.padding_top = LengthPercentageOrAuto.px(2.0);
                    _.padding_right = LengthPercentageOrAuto.px(4.0);
                    _.padding_bottom = LengthPercentageOrAuto.px(2.0);
                    _.padding_left = LengthPercentageOrAuto.px(4.0);
                    _.background_color = CssColor.rgb(255, 255, 255);
                    _.border_top_width = 1.0;
                    _.border_right_width = 1.0;
                    _.border_bottom_width = 1.0;
                    _.border_left_width = 1.0;
                    _.border_top_width_raw = 1.0;
                    _.border_right_width_raw = 1.0;
                    _.border_bottom_width_raw = 1.0;
                    _.border_left_width_raw = 1.0;
                    _.border_top_style = 1;
                    _.border_right_style = 1;
                    _.border_bottom_style = 1;
                    _.border_left_style = 1;
                    _.border_color = CssColor.rgb(118, 118, 118);
                    _.has_explicit_border_color = true;
                }
            },
            .Iframe => {
                let hide_border = false;
                if (fb_attr := node.getAttribute("frameborder")) {
                    const fb = std.mem.trim(u8, fb_attr, " \t\r\n");
                    if (std.mem.eql(u8, fb, "0") || std.ascii.eqlIgnoreCase(fb, "no")) {
                        hide_border = true;
                    }
                }
                if (!hide_border) {
                    _.border_top_width = 2.0;
                    _.border_right_width = 2.0;
                    _.border_bottom_width = 2.0;
                    _.border_left_width = 2.0;
                    _.border_top_width_raw = 2.0;
                    _.border_right_width_raw = 2.0;
                    _.border_bottom_width_raw = 2.0;
                    _.border_left_width_raw = 2.0;
                    _.border_top_style = 1;
                    _.border_right_style = 1;
                    _.border_bottom_style = 1;
                    _.border_left_style = 1;
                }
            },
            * => {},
        }

        if (node.hasTag("br")) {
            _.display = Display.inlineFlow();
        }
        if (tag == .Svg || node.hasTag("svg")) {
            _.display = Display.inlineFlow();
            _.overflow_x = OverflowMode.Hidden;
            _.overflow_y = OverflowMode.Hidden;
            _.overflow_visible = false;
        }

        if (node.hasTag("pre")) {
            _.white_space = WhiteSpace.Pre;
        }

        if (p := parent_style) {
            _.visibility = p.visibility;
            _.direction = p.direction;
            _.parent_direction = p.direction;
            _.text_align = p.text_align;
            _.parent_text_align = p.text_align;
            _.overflow_wrap = p.overflow_wrap;
            _.parent_overflow_wrap = p.overflow_wrap;
            _.word_break = p.word_break;
            _.parent_word_break = p.word_break;
            _.line_break = p.line_break;
            _.parent_line_break = p.line_break;
            _.text_transform_case = p.text_transform_case;
            _.text_transform_full_width = p.text_transform_full_width;
            _.text_transform_full_size_kana = p.text_transform_full_size_kana;
            _.parent_text_transform_case = p.text_transform_case;
            _.parent_text_transform_full_width = p.text_transform_full_width;
            _.parent_text_transform_full_size_kana = p.text_transform_full_size_kana;
            _.parent_z_index = p.z_index;
            _.parent_has_z_index = p.has_z_index;
            _.parent_order = p.order;
            _.scrollbar_color_non_auto = p.scrollbar_color_non_auto;
            _.parent_scrollbar_color_non_auto = p.scrollbar_color_non_auto;
            copyAlignBuf(&_.parent_align_content_buf, &_.parent_align_content_len, p.alignContentStr());
            copyAlignBuf(&_.parent_align_items_buf, &_.parent_align_items_len, p.alignItemsStr());
            copyAlignBuf(&_.parent_align_self_buf, &_.parent_align_self_len, p.alignSelfStr());
            copyAlignBuf(&_.parent_justify_content_buf, &_.parent_justify_content_len, p.justifyContentStr());
            copyAlignBuf(&_.parent_justify_items_buf, &_.parent_justify_items_len, p.justifyItemsStr());
            copyAlignBuf(&_.parent_justify_self_buf, &_.parent_justify_self_len, p.justifySelfStr());
            const p_ji = p.justifyItemsStr();
            if (std.mem.startsWith(u8, p_ji, "legacy ")) {
                copyAlignBuf(&_.justify_items_buf, &_.justify_items_len, p_ji);
            }
            _.parent_display = p.display;
            _.parent_font_size_px = p.font_size_px;
            _.parent_line_height_px = p.resolvedLineHeight();
            _.parent_font_weight = p.font_weight;
            _.parent_font_variant_caps = p.font_variant_caps;
            _.parent_font_feature_settings = p.font_feature_settings;
            _.parent_font_feature_count = p.font_feature_count;
            _.parent_zoom = p.parent_zoom * p.zoom;
            _.parent_width = p.width;
            _.parent_height = p.height;
            _.parent_min_width = p.min_width;
            _.parent_min_height = p.min_height;
            _.parent_max_width = p.max_width;
            _.parent_max_height = p.max_height;
            _.parent_bg_pos = p.bg_pos;
            _.parent_bg_color = p.background_color;
            if (p.bg_image_url_len > 0) {
                const pclen = @min(p.bg_image_url_len, _.parent_bg_image_url_buf.len);
                @memcpy(_.parent_bg_image_url_buf[0..pclen], p.bg_image_url_buf[0..pclen]);
                _.parent_bg_image_url_len = pclen;
            } else {
                _.parent_bg_image_url_len = 0;
            }
            _.parent_bg_repeat_x = p.bg_repeat_x;
            _.parent_bg_repeat_y = p.bg_repeat_y;
            _.parent_bg_attachment_fixed = p.bg_attachment_fixed;
            _.parent_bg_size_kw = p.bg_size_kw;
            _.parent_bg_size_w_kind = p.bg_size_w_kind;
            _.parent_bg_size_w_val = p.bg_size_w_val;
            _.parent_bg_size_w_pct = p.bg_size_w_pct;
            _.parent_bg_size_h_kind = p.bg_size_h_kind;
            _.parent_bg_size_h_val = p.bg_size_h_val;
            _.parent_bg_size_h_pct = p.bg_size_h_pct;
            _.parent_bg_clip = p.background_clip;
            _.parent_border_top_color = if (p.has_border_top_color) p.border_top_color else p.color;
            _.parent_border_right_color = if (p.has_border_right_color) p.border_right_color else p.color;
            _.parent_border_bottom_color = if (p.has_border_bottom_color) p.border_bottom_color else p.color;
            _.parent_border_left_color = if (p.has_border_left_color) p.border_left_color else p.color;
            _.parent_has_border_top_color = p.has_border_top_color;
            _.parent_has_border_right_color = p.has_border_right_color;
            _.parent_has_border_bottom_color = p.has_border_bottom_color;
            _.parent_has_border_left_color = p.has_border_left_color;
            _.parent_border_top_width = p.border_top_width;
            _.parent_border_right_width = p.border_right_width;
            _.parent_border_bottom_width = p.border_bottom_width;
            _.parent_border_left_width = p.border_left_width;
            _.parent_border_top_style = p.border_top_style;
            _.parent_border_right_style = p.border_right_style;
            _.parent_border_bottom_style = p.border_bottom_style;
            _.parent_border_left_style = p.border_left_style;
            _.writing_mode = p.writing_mode;
            _.parent_writing_mode = p.writing_mode;
            _.ruby_position = p.ruby_position;
            _.parent_ruby_position = p.ruby_position;
            _.text_emphasis = p.text_emphasis;
            _.parent_text_emphasis = p.text_emphasis;
            _.text_orientation = p.text_orientation;
            _.parent_text_orientation = p.text_orientation;
            _.parent_has_filter_effect = p.has_filter_effect;
            _.parent_filter_chain = p.filter_chain;
            _.parent_has_backdrop_filter = p.has_backdrop_filter;
            _.parent_backdrop_filter_chain = p.backdrop_filter_chain;
            _.color_interpolation_filters = p.color_interpolation_filters;
            _.parent_color_interpolation_filters = p.color_interpolation_filters;
            _.parent_flood_color = p.flood_color;
            _.parent_flood_opacity = p.flood_opacity;
            _.parent_lighting_color = p.lighting_color;
            _.list_style_type = p.list_style_type;
            _.list_style_position = p.list_style_position;
            _.has_list_style_image = p.has_list_style_image;
            _.has_quotes = p.has_quotes;
            _.quote_open_len = p.quote_open_len;
            if (p.quote_open_len > 0) {
                std.mem.copyForwards(u8, _.quote_open_buf[0..p.quote_open_len], p.quote_open_buf[0..p.quote_open_len]);
            }
            _.quote_close_len = p.quote_close_len;
            if (p.quote_close_len > 0) {
                std.mem.copyForwards(u8, _.quote_close_buf[0..p.quote_close_len], p.quote_close_buf[0..p.quote_close_len]);
            }
            _.has_list_style_string = p.has_list_style_string;
            _.list_style_string_len = p.list_style_string_len;
            if (p.list_style_string_len > 0) {
                std.mem.copyForwards(u8, _.list_style_string_buf[0..p.list_style_string_len], p.list_style_string_buf[0..p.list_style_string_len]);
            }
            _.custom_list_style_len = p.custom_list_style_len;
            if (p.custom_list_style_len > 0) {
                std.mem.copyForwards(u8, _.custom_list_style_buf[0..p.custom_list_style_len], p.custom_list_style_buf[0..p.custom_list_style_len]);
            }
            _.has_custom_counter_prefix = p.has_custom_counter_prefix;
            _.counter_prefix_len = p.counter_prefix_len;
            if (p.counter_prefix_len > 0) {
                std.mem.copyForwards(u8, _.counter_prefix_buf[0..p.counter_prefix_len], p.counter_prefix_buf[0..p.counter_prefix_len]);
            }
            _.has_custom_counter_suffix = p.has_custom_counter_suffix;
            _.counter_suffix_len = p.counter_suffix_len;
            if (p.counter_suffix_len > 0) {
                std.mem.copyForwards(u8, _.counter_suffix_buf[0..p.counter_suffix_len], p.counter_suffix_buf[0..p.counter_suffix_len]);
            }
            if (!node.hasTag("pre")) {
                _.white_space = p.white_space;
            }
            _.tab_size = p.tab_size;
            _.tab_size_is_length = p.tab_size_is_length;
            if (tag != .H1 && tag != .H2 && tag != .H3 && tag != .H4 && tag != .H5 && tag != .H6) {
                _.font_size_px = p.font_size_px;
            }
            if (node.hasTag("rt") || node.hasTag("rtc")) {
                _.font_size_px = p.font_size_px * 0.5;
            }
            if (node.hasTag("font")) {
                if (size_attr := node.getAttribute("size")) {
                    const fs_trim = std.mem.trim(u8, size_attr, " \t\r\n");
                    if (std.mem.eql(u8, fs_trim, "1")) { _.font_size_px = 9.0; }
                    else if (std.mem.eql(u8, fs_trim, "2")) { _.font_size_px = 13.0; }
                    else if (std.mem.eql(u8, fs_trim, "3")) { _.font_size_px = 16.0; }
                    else if (std.mem.eql(u8, fs_trim, "4")) { _.font_size_px = 18.0; }
                    else if (std.mem.eql(u8, fs_trim, "5")) { _.font_size_px = 24.0; }
                    else if (std.mem.eql(u8, fs_trim, "6")) { _.font_size_px = 32.0; }
                    else if (std.mem.eql(u8, fs_trim, "7")) { _.font_size_px = 48.0; }
                }
            }
            _.has_line_height = p.has_line_height;
            _.line_height_is_number = p.line_height_is_number;
            _.line_height_number = p.line_height_number;
            if (p.line_height_is_number) {
                _.line_height_px = _.font_size_px * p.line_height_number;
            } else {
                _.line_height_px = p.line_height_px;
            }
            _.color = p.color;
            _.inherited_color = p.color;
            _.color_scheme = p.color_scheme;
            _.text_fill_color = p.text_fill_color;
            _.has_text_fill_color = p.has_text_fill_color;
            _.accent_color = p.accent_color;
            _.has_accent_color = p.has_accent_color;
            _.caret_color = p.caret_color;
            _.has_caret_color = p.has_caret_color;
            _.pointer_events_none = p.pointer_events_none;
            _.svg_stroke_width = p.svg_stroke_width;
            if (p.has_fill_current_color) {
                _.has_fill_current_color = true;
                _.background_color = p.color;
            } else if (p.background_color.a > 0 && (tag == .Svg || node.hasTag("use") || node.hasTag("path") || node.hasTag("rect") || node.hasTag("circle") || node.hasTag("g") || node.hasTag("polygon"))) {
                _.background_color = p.background_color;
            }
            if (p.font_family_len > 0) {
                const copy_len = @min(p.font_family_len, _.font_family_buf.len);
                @memcpy(_.font_family_buf[0..copy_len], p.font_family_buf[0..copy_len]);
                _.font_family_len = copy_len;
            }
            _.webfont = p.webfont;
            _.font_variant_caps = p.font_variant_caps;
            _.font_feature_settings = p.font_feature_settings;
            _.font_feature_count = p.font_feature_count;
            if (tag != .B && tag != .Strong) {
                _.font_weight = p.font_weight;
            }
            _.border_collapse = p.border_collapse;
            _.parent_border_collapse = p.border_collapse;
            _.parent_container_type = p.container_type;
            const pcn_len = @min(p.container_name_len, _.parent_container_name_buf.len);
            if (pcn_len > 0) {
                @memcpy(_.parent_container_name_buf[0..pcn_len], p.container_name_buf[0..pcn_len]);
            }
            _.parent_container_name_len = pcn_len;
            if (tag != .Table) {
                _.border_spacing_h = p.border_spacing_h;
                _.border_spacing_v = p.border_spacing_v;
            }
            _.word_spacing_px = p.word_spacing_px;
            _.parent_word_spacing_px = p.word_spacing_px;
            _.caption_side = p.caption_side;
            _.parent_caption_side = p.caption_side;
            _.empty_cells_hide = p.empty_cells_hide;
            _.parent_empty_cells_hide = p.empty_cells_hide;
            let dst_cpi: usize = 0;
            let cpi: usize = 0;
            while (cpi < p.custom_prop_count && cpi < 16) : (cpi += 1) {
                const p_cp = p.custom_props[cpi];
                if (!p_cp.is_unset && p_cp.value.len > 0) {
                    _.custom_props[dst_cpi] = CustomProp{
                        name: p_cp.name,
                        value: p_cp.value,
                        inherited_value: p_cp.value,
                        is_unset: false,
                        weight: 0,
                    };
                    dst_cpi += 1;
                }
            }
            _.custom_prop_count = dst_cpi;
        }
        if (tag == .B || tag == .Strong) {
            _.font_weight = 700.0;
        }
        if (tag == .A) {
            if (href := node.getAttribute("href")) {
                const trimmed = std.mem.trim(u8, href, " \t\r\n");
                if (trimmed.len == 0 || trimmed[0] == '#') {
                    _.color = CssColor.rgb(85, 26, 139);
                } else {
                    _.color = CssColor.rgb(0, 0, 238);
                }
                _.text_decoration_underline = true;
            }
        }
    }

    fn getFontFamily(): []const u8 {
        return _.font_family_buf[0.._.font_family_len];
    }

    fn getBeforeContent(): []const u8 {
        if (!_.has_before_content) return "";
        return _.before_content_buf[0.._.before_content_len];
    }

    fn getAfterContent(): []const u8 {
        if (!_.has_after_content) return "";
        return _.after_content_buf[0.._.after_content_len];
    }

    fn hasFontFamily(name: []const u8): bool {
        if (_.font_family_len == 0) return false;
        const ff = _.font_family_buf[0.._.font_family_len];
        let it = std.mem.splitScalar(u8, ff, ',');
        while (tok := it.next()) {
            const trimmed = std.mem.trim(u8, tok, " \t\r\n'\"");
            if (std.ascii.eqlIgnoreCase(trimmed, name)) return true;
        }
        return false;
    }

    fn isPrimaryGenericMonospace(): bool {
        if (_.font_family_len == 0) return false;
        const ff = _.font_family_buf[0.._.font_family_len];
        let it = std.mem.splitScalar(u8, ff, ',');
        if (first := it.next()) {
            const trimmed = std.mem.trim(u8, first, " \t\r\n'\"");
            return std.ascii.eqlIgnoreCase(trimmed, "monospace");
        }
        return false;
    }

    fn tryClaimSlot(*_, slot: usize, weight: u64): bool {
        if (weight >= _.weights[slot]) {
            _.weights[slot] = weight;
            return true;
        }
        return false;
    }

    /// Maps logical side (0=block-start, 1=block-end, 2=inline-start, 3=inline-end)
    /// to physical side (0=top, 1=right, 2=bottom, 3=left) per writing-mode and direction.
    fn resolveLogicalSide(logical: u8): u8 {
        const is_rtl = _.direction == Direction.Rtl;
        if (_.writing_mode == WritingMode.HorizontalTb) {
            if (logical == 0) return 0;
            if (logical == 1) return 2;
            if (logical == 2) return if (is_rtl) @as(u8, 1) else @as(u8, 3);
            return if (is_rtl) @as(u8, 3) else @as(u8, 1);
        }
        if (_.writing_mode == WritingMode.VerticalRl || _.writing_mode == WritingMode.SidewaysRl) {
            if (logical == 0) return 1;
            if (logical == 1) return 3;
            if (logical == 2) return if (is_rtl) @as(u8, 2) else @as(u8, 0);
            return if (is_rtl) @as(u8, 0) else @as(u8, 2);
        }
        if (_.writing_mode == WritingMode.SidewaysLr) {
            if (logical == 0) return 3;
            if (logical == 1) return 1;
            if (logical == 2) return if (is_rtl) @as(u8, 0) else @as(u8, 2);
            return if (is_rtl) @as(u8, 2) else @as(u8, 0);
        }
        // VerticalLr
        if (logical == 0) return 3;
        if (logical == 1) return 1;
        if (logical == 2) return if (is_rtl) @as(u8, 2) else @as(u8, 0);
        return if (is_rtl) @as(u8, 0) else @as(u8, 2);
    }

    fn applyPhysicalInset(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_TOP, weight)) _.top = lpa;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_RIGHT, weight)) _.right = lpa;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BOTTOM, weight)) _.bottom = lpa;
        } else {
            if (_.tryClaimSlot(PROP_LEFT, weight)) _.left = lpa;
        }
    }

    fn recordLogicalPadding(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        const idx = @as(usize, side);
        if (idx < 4 && weight >= _.logical_pad_weights[idx]) {
            _.logical_pad[idx] = lpa;
            _.logical_pad_weights[idx] = weight;
        }
    }

    fn recordLogicalMargin(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        const idx = @as(usize, side);
        if (idx < 4 && weight >= _.logical_margin_weights[idx]) {
            _.logical_margin[idx] = lpa;
            _.logical_margin_weights[idx] = weight;
        }
    }

    fn applyPhysicalMargin(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_MARGIN_TOP, weight)) _.margin_top = lpa;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_MARGIN_RIGHT, weight)) _.margin_right = lpa;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_MARGIN_BOTTOM, weight)) _.margin_bottom = lpa;
        } else {
            if (_.tryClaimSlot(PROP_MARGIN_LEFT, weight)) _.margin_left = lpa;
        }
    }

    fn finalizeBorders(*_) {
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        _.border_top_width = if (_.border_top_style != 1) 0.0 else resolveRawBorderWidth(_.border_top_width_raw, _.border_top_width_unit, fs);
        _.border_right_width = if (_.border_right_style != 1) 0.0 else resolveRawBorderWidth(_.border_right_width_raw, _.border_right_width_unit, fs);
        _.border_bottom_width = if (_.border_bottom_style != 1) 0.0 else resolveRawBorderWidth(_.border_bottom_width_raw, _.border_bottom_width_unit, fs);
        _.border_left_width = if (_.border_left_style != 1) 0.0 else resolveRawBorderWidth(_.border_left_width_raw, _.border_left_width_unit, fs);
        let lside: u8 = 0;
        while (lside < 4) : (lside += 1) {
            const pside = _.resolveLogicalSide(lside);
            const w = _.logical_pad_weights[@as(usize, lside)];
            if (w > 0) {
                _.applyPhysicalPadding(pside, _.logical_pad[@as(usize, lside)], w);
            }
            const mw = _.logical_margin_weights[@as(usize, lside)];
            if (mw > 0) {
                _.applyPhysicalMargin(pside, _.logical_margin[@as(usize, lside)], mw);
            }
        }
    }

    fn clampPermissionElementBounds(*_, node: *const NodeData) {
        if (!node.hasTag("permission") && !node.hasTag("usermedia") && !node.hasTag("geolocation") && !node.hasTag("install")) return;
        if (_.font_weight < 200.0) {
            _.font_weight = 200.0;
            _.font_weight_needs_js = false;
        }
        const fs = if (_.font_size_px > 0.0) _.font_size_px else 16.0;
        const max_ws = fs * 0.5;
        if (_.word_spacing_px < 0.0) {
            _.word_spacing_px = 0.0;
        } else if (_.word_spacing_px > max_ws) {
            _.word_spacing_px = max_ws;
        }
        if (_.box_shadow.has_shadow && _.box_shadow.inset) {
            _.box_shadow = CssBoxShadow{};
        }
    }

    fn applyPhysicalBorderWidthParsed(*_, side: u8, bw: ParsedBorderWidth, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP, weight)) { _.border_top_width_raw = bw.value; _.border_top_width_unit = bw.unit; }
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT, weight)) { _.border_right_width_raw = bw.value; _.border_right_width_unit = bw.unit; }
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM, weight)) { _.border_bottom_width_raw = bw.value; _.border_bottom_width_unit = bw.unit; }
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT, weight)) { _.border_left_width_raw = bw.value; _.border_left_width_unit = bw.unit; }
        }
    }

    fn applyPhysicalBorderStyle(*_, side: u8, st: u8, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP_STYLE, weight)) _.border_top_style = st;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT_STYLE, weight)) _.border_right_style = st;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM_STYLE, weight)) _.border_bottom_style = st;
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT_STYLE, weight)) _.border_left_style = st;
        }
    }

    fn applyPhysicalBorderWidth(*_, side: u8, bw: f32, weight: u64) {
        _.applyPhysicalBorderWidthParsed(side, ParsedBorderWidth { value: bw, unit: 0 }, weight);
    }

    fn applyPhysicalBorderColor(*_, side: u8, c: CssColor, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_BORDER_TOP_COLOR, weight)) { _.border_top_color = c; _.has_border_top_color = true; }
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_BORDER_RIGHT_COLOR, weight)) { _.border_right_color = c; _.has_border_right_color = true; }
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_BORDER_BOTTOM_COLOR, weight)) { _.border_bottom_color = c; _.has_border_bottom_color = true; }
        } else {
            if (_.tryClaimSlot(PROP_BORDER_LEFT_COLOR, weight)) { _.border_left_color = c; _.has_border_left_color = true; }
        }
    }

    fn applyPhysicalPadding(*_, side: u8, lpa: LengthPercentageOrAuto, weight: u64) {
        if (side == 0) {
            if (_.tryClaimSlot(PROP_PADDING_TOP, weight)) _.padding_top = lpa;
        } else if (side == 1) {
            if (_.tryClaimSlot(PROP_PADDING_RIGHT, weight)) _.padding_right = lpa;
        } else if (side == 2) {
            if (_.tryClaimSlot(PROP_PADDING_BOTTOM, weight)) _.padding_bottom = lpa;
        } else {
            if (_.tryClaimSlot(PROP_PADDING_LEFT, weight)) _.padding_left = lpa;
        }
    }

    /// Extracts resolved visual paint parameters for software rasterization (`painter.cp`).
    fn extractPaintStyle(
        box_width: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): ResolvedPaintStyle {
        let bg = if (_.has_fill_current_color) _.color else _.background_color;
        let txt = _.color;
        let txt_fill = if (_.has_text_fill_color) _.text_fill_color else _.color;
        // Per CSS spec, if border-color is not explicitly set, it defaults to `currentColor` (`_.color`)
        let bdr = if (_.has_explicit_border_color) _.border_color else _.color;
        let bdr_t = if (_.has_border_top_color) _.border_top_color else bdr;
        let bdr_r = if (_.has_border_right_color) _.border_right_color else bdr;
        let bdr_b = if (_.has_border_bottom_color) _.border_bottom_color else bdr;
        let bdr_l = if (_.has_border_left_color) _.border_left_color else bdr;
        let out_col = if (_.outline_style_none || _.outline_width <= 0.0)
            CssColor.rgba(0, 0, 0, 0)
        else if (_.outline_color_auto)
            (if (_.outline_style_auto) CssColor.rgba(0, 0, 0, 0) else _.color)
        else if (_.outline_color_invert)
            CssColor.rgba(0, 0, 0, 0)
        else if (_.has_explicit_outline_color)
            _.outline_color
        else
            _.color;
        let shadow = _.box_shadow;
        if (shadow.has_shadow && !shadow.has_color) {
            shadow.color = _.color;
        }

        const op = std.math.clamp(_.opacity, 0.0, 1.0);
        let cg = _.conic_gradient;
        let bg_grad = _.bg_gradient;
        if (bg_grad.kind != BgGradientKind.None) {
            bg_grad.no_repeat_x = (_.bg_repeat_x == BgRepeatMode.NoRepeat);
            bg_grad.no_repeat_y = (_.bg_repeat_y == BgRepeatMode.NoRepeat);
        }
        if (bg_grad.kind != BgGradientKind.None && _.bg_clip_count > 0) {
            bg_grad.clip_text = _.bg_clip_is_text[_.bg_gradient_layer_idx % _.bg_clip_count];
        } else {
            bg_grad.clip_text = false;
        }
        if (op < 1.0) {
            bg.a = @intFromFloat(@as(f32, @floatFromInt(bg.a)) * op);
            txt.a = @intFromFloat(@as(f32, @floatFromInt(txt.a)) * op);
            txt_fill.a = @intFromFloat(@as(f32, @floatFromInt(txt_fill.a)) * op);
            bdr.a = @intFromFloat(@as(f32, @floatFromInt(bdr.a)) * op);
            bdr_t.a = @intFromFloat(@as(f32, @floatFromInt(bdr_t.a)) * op);
            bdr_r.a = @intFromFloat(@as(f32, @floatFromInt(bdr_r.a)) * op);
            bdr_b.a = @intFromFloat(@as(f32, @floatFromInt(bdr_b.a)) * op);
            bdr_l.a = @intFromFloat(@as(f32, @floatFromInt(bdr_l.a)) * op);
            out_col.a = @intFromFloat(@as(f32, @floatFromInt(out_col.a)) * op);
            if (shadow.has_shadow) {
                shadow.color.a = @intFromFloat(@as(f32, @floatFromInt(shadow.color.a)) * op);
            }
            if (cg.has_gradient) {
                let si: usize = 0;
                while (si < cg.stop_count) : (si += 1) {
                    cg.stops[si].color.a = @intFromFloat(@as(f32, @floatFromInt(cg.stops[si].color.a)) * op);
                }
            }
            if (bg_grad.kind != BgGradientKind.None) {
                let gi: usize = 0;
                while (gi < bg_grad.stop_count) : (gi += 1) {
                    bg_grad.stops[gi].color.a = @intFromFloat(@as(f32, @floatFromInt(bg_grad.stops[gi].color.a)) * op);
                }
            }
        }

        const radius_px = _.border_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tl_r = _.border_tl_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tr_r = _.border_tr_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const br_r = _.border_br_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const bl_r = _.border_bl_radius.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const tl_ry = if (_.has_border_tl_radius_y) _.border_tl_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else tl_r;
        const tr_ry = if (_.has_border_tr_radius_y) _.border_tr_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else tr_r;
        const br_ry = if (_.has_border_br_radius_y) _.border_br_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else br_r;
        const bl_ry = if (_.has_border_bl_radius_y) _.border_bl_radius_y.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h) else bl_r;
        const has_elliptical_r = (tl_ry != tl_r || tr_ry != tr_r || br_ry != br_r || bl_ry != bl_r);
        const bw_px = @max(@max(_.border_top_width, _.border_right_width), @max(_.border_bottom_width, _.border_left_width));
        const pad_t = _.padding_top.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_r = _.padding_right.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_b = _.padding_bottom.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);
        const pad_l = _.padding_left.resolvePx(box_width, _.font_size_px, root_font_px, viewport_w, viewport_h);

        return ResolvedPaintStyle {
            bg_color: bg,
            border_color: bdr,
            border_top_color: bdr_t,
            border_right_color: bdr_r,
            border_bottom_color: bdr_b,
            border_left_color: bdr_l,
            border_top_width: _.border_top_width,
            border_right_width: _.border_right_width,
            border_bottom_width: _.border_bottom_width,
            border_left_width: _.border_left_width,
            text_color: txt,
            text_fill_color: txt_fill,
            has_text_fill_color: _.has_text_fill_color,
            text_decoration_underline: _.text_decoration_underline,
            text_decoration_line_through: _.text_decoration_line_through,
            text_decoration_overline: _.text_decoration_overline,
            accent_color: _.accent_color,
            has_accent_color: _.has_accent_color,
            caret_color: _.caret_color,
            has_caret_color: _.has_caret_color,
            border_width: bw_px,
            border_radius: radius_px,
            border_tl_radius: tl_r,
            border_tr_radius: tr_r,
            border_br_radius: br_r,
            border_bl_radius: bl_r,
            border_tl_radius_y: tl_ry,
            border_tr_radius_y: tr_ry,
            border_br_radius_y: br_ry,
            border_bl_radius_y: bl_ry,
            has_elliptical_border_radius: has_elliptical_r,
            corner_shape_tl: _.corner_shape_tl,
            corner_shape_tr: _.corner_shape_tr,
            corner_shape_br: _.corner_shape_br,
            corner_shape_bl: _.corner_shape_bl,
            outline_width: if (_.outline_style_none) 0.0 else _.outline_width,
            outline_color: out_col,
            outline_offset: _.outline_offset,
            box_shadow: shadow,
            font_size_px: _.font_size_px,
            conic_gradient: cg,
            bg_gradient: bg_grad,
            bg_filter_chain: _.bg_filter_chain,
            background_clip: _.background_clip,
            mask_image_kind: _.mask_image_kind,
            mask_gradient: _.mask_gradient,
            mask_image_url: _.mask_image_url,
            mask_filter_chain: _.mask_filter_chain,
            padding_top: pad_t,
            padding_right: pad_r,
            padding_bottom: pad_b,
            padding_left: pad_l,
            bg_size_w_pct: _.bg_size_w_pct,
            bg_size_h_pct: _.bg_size_h_pct,
            transform_sx: _.transform_sx,
            transform_sy: _.transform_sy,
            has_transform_scale: _.has_transform_scale,
            transform_origin_x: _.transform_origin_x,
            transform_origin_y: _.transform_origin_y,
            transform_origin_x_is_px: _.transform_origin_x_is_px,
            transform_origin_y_is_px: _.transform_origin_y_is_px,
            has_transform_origin: _.has_transform_origin,
        };
    }

    fn serializeAccentColor(buf: []u8): []const u8 {
        if (!_.has_accent_color) return "auto";
        if (_.accent_color.a == 255) {
            return std.fmt.bufPrint(buf, "rgb({d}, {d}, {d})", .{ _.accent_color.r, _.accent_color.g, _.accent_color.b }) catch "auto";
        }
        const a_f: f32 = @as(f32, @floatFromInt(_.accent_color.a)) / 255.0;
        return std.fmt.bufPrint(buf, "rgba({d}, {d}, {d}, {d:.2})", .{ _.accent_color.r, _.accent_color.g, _.accent_color.b, a_f }) catch "auto";
    }

    static fn unescapeCssIdentBuf(raw: []const u8, out: []u8): []const u8 {
        if (std.mem.indexOfScalar(u8, raw, '\\') == null) {
            const take = @min(raw.len, out.len);
            @memcpy(out[0..take], raw[0..take]);
            return out[0..take];
        }
        let i: usize = 0;
        let len: usize = 0;
        while (i < raw.len && len < out.len) {
            if (raw[i] == '\\' && i + 1 < raw.len) {
                i += 1;
                const c = raw[i];
                const is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (is_hex) {
                    let cp: u32 = 0;
                    let digits: usize = 0;
                    while (i < raw.len && digits < 6) : (digits += 1) {
                        const h = raw[i];
                        let d: u32 = 0;
                        if (h >= '0' && h <= '9') d = @as(u32, h - '0');
                        else if (h >= 'a' && h <= 'f') d = @as(u32, h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') d = @as(u32, h - 'A' + 10);
                        else break;
                        cp = (cp << 4) | d;
                        i += 1;
                    }
                    if (i < raw.len && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n')) {
                        i += 1;
                    }
                    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                    let utf8_buf: [4]u8 = undefined;
                    const ulen = std.unicode.utf8Encode(@as(u21, @intCast(cp)), &utf8_buf) catch 0;
                    const take = @min(ulen, out.len - len);
                    @memcpy(out[len .. len + take], utf8_buf[0..take]);
                    len += take;
                } else {
                    out[len] = c;
                    len += 1;
                    i += 1;
                }
            } else {
                out[len] = raw[i];
                len += 1;
                i += 1;
            }
        }
        return out[0..len];
    }

    static fn eqlCssCustomPropName(a: []const u8, b: []const u8): bool {
        if (std.mem.indexOfScalar(u8, a, '\\') == null && std.mem.indexOfScalar(u8, b, '\\') == null) {
            return std.mem.eql(u8, a, b);
        }
        let ba: [128]u8 = undefined;
        let bb: [128]u8 = undefined;
        return std.mem.eql(u8, ComputedStyle.unescapeCssIdentBuf(a, &ba), ComputedStyle.unescapeCssIdentBuf(b, &bb));
    }

    static fn isCustomPropName(raw_name: []const u8): bool {
        if (std.mem.indexOfScalar(u8, raw_name, '\\') == null) {
            return raw_name.len > 2 && std.mem.startsWith(u8, raw_name, "--");
        }
        let buf: [128]u8 = undefined;
        const unesc = ComputedStyle.unescapeCssIdentBuf(raw_name, &buf);
        return unesc.len > 2 && std.mem.startsWith(u8, unesc, "--");
    }

    fn setCustomProp(*_, name: []const u8, value: []const u8, weight: u64) {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (weight >= _.custom_props[i].weight) {
                    _.custom_props[i].value = value;
                    _.custom_props[i].is_unset = false;
                    _.custom_props[i].weight = weight;
                }
                return;
            }
        }
        if (_.custom_prop_count < 16) {
            _.custom_props[_.custom_prop_count] = CustomProp{
                name: name,
                value: value,
                inherited_value: "",
                is_unset: false,
                weight: weight,
            };
            _.custom_prop_count += 1;
        }
    }

    fn setCustomPropWide(*_, name: []const u8, use_inherit: bool, weight: u64) {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (weight >= _.custom_props[i].weight) {
                    if (use_inherit && _.custom_props[i].inherited_value.len > 0) {
                        _.custom_props[i].value = _.custom_props[i].inherited_value;
                        _.custom_props[i].is_unset = false;
                    } else {
                        _.custom_props[i].value = "";
                        _.custom_props[i].is_unset = true;
                    }
                    _.custom_props[i].weight = weight;
                }
                return;
            }
        }
        if (!use_inherit && _.custom_prop_count < 16) {
            _.custom_props[_.custom_prop_count] = CustomProp{
                name: name,
                value: "",
                inherited_value: "",
                is_unset: true,
                weight: weight,
            };
            _.custom_prop_count += 1;
        }
    }

    fn getCustomProp(name: []const u8): ([]const u8)? {
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.custom_props[i].name, name)) {
                if (_.custom_props[i].is_unset) return null;
                return _.custom_props[i].value;
            }
        }
        return null;
    }

    static fn hasVarCallIgnoreCase(raw: []const u8): bool {
        if (raw.len < 4) return false;
        let i: usize = 0;
        while (i + 4 <= raw.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(raw[i .. i + 4], "var(")) return true;
        }
        return false;
    }

    static fn stripCssCommentsBuf(raw: []const u8, out: []u8): []const u8 {
        if (std.mem.indexOf(u8, raw, "/*") == null) {
            const take = @min(raw.len, out.len);
            @memcpy(out[0..take], raw[0..take]);
            return out[0..take];
        }
        let i: usize = 0;
        let len: usize = 0;
        let in_sq = false;
        let in_dq = false;
        while (i < raw.len && len < out.len) {
            const c = raw[i];
            if (in_sq) {
                out[len] = c;
                len += 1;
                if (c == '\\' && i + 1 < raw.len && len < out.len) {
                    i += 1;
                    out[len] = raw[i];
                    len += 1;
                } else if (c == '\'') {
                    in_sq = false;
                }
                i += 1;
                continue;
            }
            if (in_dq) {
                out[len] = c;
                len += 1;
                if (c == '\\' && i + 1 < raw.len && len < out.len) {
                    i += 1;
                    out[len] = raw[i];
                    len += 1;
                } else if (c == '"') {
                    in_dq = false;
                }
                i += 1;
                continue;
            }
            if (c == '\'') { in_sq = true; out[len] = c; len += 1; i += 1; continue; }
            if (c == '"') { in_dq = true; out[len] = c; len += 1; i += 1; continue; }
            if (c == '/' && i + 1 < raw.len && raw[i + 1] == '*') {
                i += 2;
                while (i + 1 < raw.len) : (i += 1) {
                    if (raw[i] == '*' && raw[i + 1] == '/') {
                        i += 2;
                        break;
                    }
                }
                if (i + 1 >= raw.len) i = raw.len;
                continue;
            }
            out[len] = c;
            len += 1;
            i += 1;
        }
        return out[0..len];
    }

    fn customPropHasCycle(target_name: []const u8, depth: u32): bool {
        if (depth >= 8) return true;
        const val = _.getCustomProp(target_name) ?? return false;
        if (!ComputedStyle.hasVarCallIgnoreCase(val)) return false;
        let i: usize = 0;
        while (i + 4 <= val.len) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(val[i .. i + 4], "var(")) {
                let k: usize = i + 4;
                while (k < val.len && val[k] != ',' && val[k] != ')') : (k += 1) {}
                const dep_name = std.mem.trim(u8, val[i + 4 .. k], " \t\r\n");
                if (ComputedStyle.eqlCssCustomPropName(dep_name, target_name)) return true;
                if (_.customPropHasCycle(dep_name, depth + 1)) return true;
            }
        }
        return false;
    }

    fn resolveVarExprBuf(
        raw: []const u8,
        out_buf: []u8,
        syntax_invalid: *bool,
        computed_invalid: *bool,
    ): []const u8 {
        syntax_invalid.* = false;
        computed_invalid.* = false;
        if (!ComputedStyle.hasVarCallIgnoreCase(raw)) {
            return std.mem.trim(u8, raw, " \t\r\n");
        }
        let work_a: [1024]u8 = undefined;
        let work_b: [1024]u8 = undefined;
        const stripped = ComputedStyle.stripCssCommentsBuf(raw, &work_a);
        let cur_len: usize = stripped.len;
        let use_a = true;
        let pass: u32 = 0;
        while (pass < 8) : (pass += 1) {
            const cur = if (use_a) work_a[0..cur_len] else work_b[0..cur_len];
            let dst = if (use_a) work_b[0..] else work_a[0..];
            let out_len: usize = 0;
            let i: usize = 0;
            let replaced = false;
            while (i < cur.len) {
                if (i + 4 <= cur.len && std.ascii.eqlIgnoreCase(cur[i .. i + 4], "var(")) {
                    let depth: i32 = 1;
                    let j: usize = i + 4;
                    let in_sq = false;
                    let in_dq = false;
                    let had_bad_str = false;
                    while (j < cur.len && depth > 0) : (j += 1) {
                        const c = cur[j];
                        if (in_sq) {
                            if (c == '\\' && j + 1 < cur.len) { j += 1; continue; }
                            if (c == '\n' || c == '\r') { had_bad_str = true; in_sq = false; continue; }
                            if (c == '\'') in_sq = false;
                            continue;
                        }
                        if (in_dq) {
                            if (c == '\\' && j + 1 < cur.len) { j += 1; continue; }
                            if (c == '\n' || c == '\r') { had_bad_str = true; in_dq = false; continue; }
                            if (c == '"') in_dq = false;
                            continue;
                        }
                        if (c == '\'') { in_sq = true; continue; }
                        if (c == '"') { in_dq = true; continue; }
                        if (c == '(') depth += 1;
                        else if (c == ')') depth -= 1;
                    }
                    if (had_bad_str) {
                        syntax_invalid.* = true;
                        return "";
                    }
                    let closed_buf: [1024]u8 = undefined;
                    let inner: []const u8 = "";
                    if (depth == 0) {
                        inner = cur[i + 4 .. j - 1];
                    } else {
                        // CSS Syntax Level 3: EOF implicitly closes open strings and var( functions
                        const raw_inner = cur[i + 4 .. cur.len];
                        const take_in = @min(raw_inner.len, closed_buf.len - 10);
                        @memcpy(closed_buf[0..take_in], raw_inner[0..take_in]);
                        let clen: usize = take_in;
                        if (in_sq && clen < closed_buf.len) {
                            closed_buf[clen] = '\'';
                            clen += 1;
                        } else if (in_dq && clen < closed_buf.len) {
                            closed_buf[clen] = '"';
                            clen += 1;
                        }
                        let extra: i32 = 1;
                        while (extra < depth && clen < closed_buf.len) : (extra += 1) {
                            closed_buf[clen] = ')';
                            clen += 1;
                        }
                        inner = closed_buf[0..clen];
                    }
                    if (!ComputedStyle.isValidVarCall(inner)) {
                        syntax_invalid.* = true;
                        return "";
                    }
                    // Find top-level comma
                    let cdepth: i32 = 0;
                    let c_sq = false;
                    let c_dq = false;
                    let comma_idx: usize? = null;
                    let k: usize = 0;
                    while (k < inner.len) : (k += 1) {
                        const ch = inner[k];
                        if (c_sq) {
                            if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; }
                            if (ch == '\'') c_sq = false;
                            continue;
                        }
                        if (c_dq) {
                            if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; }
                            if (ch == '"') c_dq = false;
                            continue;
                        }
                        if (ch == '\'') { c_sq = true; continue; }
                        if (ch == '"') { c_dq = true; continue; }
                        if (ch == '(' || ch == '[' || ch == '{') cdepth += 1;
                        else if (ch == ')' || ch == ']' || ch == '}') { if (cdepth > 0) cdepth -= 1; }
                        else if (ch == ',' && cdepth == 0) { comma_idx = k; break; }
                    }
                    const var_name = std.mem.trim(u8, if (comma_idx != null) inner[0..comma_idx.?] else inner, " \t\r\n");
                    let sub_val: []const u8 = "";
                    let have_val = false;
                    if (resolved := _.getCustomProp(var_name)) {
                        if (!_.customPropHasCycle(var_name, 0)) {
                            sub_val = resolved;
                            have_val = true;
                        }
                    }
                    if (!have_val) {
                        if (comma_idx != null) {
                            sub_val = inner[comma_idx.? + 1 ..];
                        } else {
                            computed_invalid.* = true;
                            return "";
                        }
                    }
                    const take = @min(sub_val.len, dst.len - out_len);
                    @memcpy(dst[out_len .. out_len + take], sub_val[0..take]);
                    out_len += take;
                    if (j < cur.len && out_len < dst.len) {
                        const next_is_var = (j + 4 <= cur.len && std.ascii.eqlIgnoreCase(cur[j .. j + 4], "var("));
                        const prev_ident = (take > 0 && cssIsIdentChar(dst[out_len - 1]));
                        const next_ident = cssIsIdentChar(cur[j]);
                        if (next_is_var || (prev_ident && next_ident)) {
                            dst[out_len] = ' ';
                            out_len += 1;
                        }
                    }
                    i = j;
                    replaced = true;
                } else {
                    if (out_len < dst.len) {
                        dst[out_len] = cur[i];
                        out_len += 1;
                    }
                    i += 1;
                }
            }
            cur_len = out_len;
            use_a = !use_a;
            if (!replaced) break;
        }
        const final_slice = if (use_a) work_a[0..cur_len] else work_b[0..cur_len];
        if (ComputedStyle.hasVarCallIgnoreCase(final_slice)) {
            computed_invalid.* = true;
            return "";
        }
        const trimmed = std.mem.trim(u8, final_slice, " \t\r\n");
        const take_out = @min(trimmed.len, out_buf.len);
        @memcpy(out_buf[0..take_out], trimmed[0..take_out]);
        return out_buf[0..take_out];
    }

    fn resolveVarValue(raw: []const u8): []const u8 {
        let cur = std.mem.trim(u8, raw, " \t\r\n");
        let depth: u32 = 0;
        while (depth < 8) : (depth += 1) {
            if (cur.len < 6) break;
            if (!std.ascii.startsWithIgnoreCase(cur, "var(")) break;
            if (cur[cur.len - 1] != ')') break;
            const inner = std.mem.trim(u8, cur[4 .. cur.len - 1], " \t\r\n");
            let var_name = inner;
            let fallback: []const u8 = "";
            if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                var_name = std.mem.trim(u8, inner[0..comma], " \t\r\n");
                fallback = std.mem.trim(u8, inner[comma + 1 ..], " \t\r\n");
            }
            if (resolved := _.getCustomProp(var_name)) {
                cur = std.mem.trim(u8, resolved, " \t\r\n");
            } else if (fallback.len > 0) {
                cur = fallback;
            } else {
                return "";
            }
        }
        return cur;
    }

    /// Applies a single `CssProperty` with prepacked 64-bit `weight` onto this ComputedStyle.
    static fn isValidVarCall(inner: []const u8): bool {
        // Split top-level comma inside var(...)
        let depth: i32 = 0;
        let in_sq = false;
        let in_dq = false;
        let comma_idx: usize? = null;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (in_sq) {
                if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
                if (c == '\'') in_sq = false;
                continue;
            }
            if (in_dq) {
                if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
                if (c == '"') in_dq = false;
                continue;
            }
            if (c == '\'') { in_sq = true; continue; }
            if (c == '"') { in_dq = true; continue; }
            if (c == '(' || c == '[' || c == '{') { depth += 1; continue; }
            if (c == ')' || c == ']' || c == '}') {
                if (depth == 0) return false;
                depth -= 1;
                continue;
            }
            if (c == ',' && depth == 0) {
                comma_idx = i;
                break;
            }
        }
        if (in_sq || in_dq || depth != 0) return false;
        const name_raw = if (comma_idx != null) inner[0..comma_idx.?] else inner;
        const name_trim = std.mem.trim(u8, name_raw, " \t\r\n");
        if (name_trim.len == 0) return false;
        if (name_trim[0] == '{') {
            if (name_trim[name_trim.len - 1] != '}') return false;
            const b_inner = std.mem.trim(u8, name_trim[1 .. name_trim.len - 1], " \t\r\n");
            if (b_inner.len == 0) return false;
        } else {
            if (std.mem.indexOfAny(u8, name_trim, "{}") != null) return false;
        }
        if (comma_idx != null) {
            const fb = inner[comma_idx.? + 1 ..];
            if (!ComputedStyle.isValidDeclValueInner(fb, true)) return false;
        }
        return true;
    }

    static fn isValidDeclValueInner(raw: []const u8, allow_empty: bool): bool {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (!allow_empty && raw.len == 0) return false;
        if (!allow_empty && trimmed.len == 0 && raw.len == 0) return false;
        let stack: [64]u8 = undefined;
        let sp: usize = 0;
        let in_sq = false;
        let in_dq = false;
        let i: usize = 0;
        while (i < raw.len) : (i += 1) {
            const c = raw[i];
            if (in_sq) {
                if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
                if (c == '\n' || c == '\r') return false;
                if (c == '\'') in_sq = false;
                continue;
            }
            if (in_dq) {
                if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
                if (c == '\n' || c == '\r') return false;
                if (c == '"') in_dq = false;
                continue;
            }
            if (c == '\'') { in_sq = true; continue; }
            if (c == '"') { in_dq = true; continue; }
            if (sp == 0 && (c == '!' || c == ';')) {
                const is_cdo = (c == '!' && i >= 1 && raw[i - 1] == '<' && i + 2 < raw.len && raw[i + 1] == '-' && raw[i + 2] == '-');
                if (!is_cdo) return false;
            }
            if (c == '(' || c == '[' || c == '{') {
                // Check var(...)
                if (c == '(' && i >= 3) {
                    const prev3 = raw[i - 3 .. i];
                    const is_ident_boundary = (i == 3) || (!std.ascii.isAlphanumeric(raw[i - 4]) && raw[i - 4] != '_' && raw[i - 4] != '-');
                    if (is_ident_boundary && std.ascii.eqlIgnoreCase(prev3, "var")) {
                        // Find matching ')'
                        let vdepth: i32 = 1;
                        let vsq = false;
                        let vdq = false;
                        let j = i + 1;
                        while (j < raw.len && vdepth > 0) : (j += 1) {
                            const vc = raw[j];
                            if (vsq) {
                                if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                                if (vc == '\'') vsq = false;
                                continue;
                            }
                            if (vdq) {
                                if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                                if (vc == '"') vdq = false;
                                continue;
                            }
                            if (vc == '\'') { vsq = true; continue; }
                            if (vc == '"') { vdq = true; continue; }
                            if (vc == '(') vdepth += 1;
                            else if (vc == ')') vdepth -= 1;
                        }
                        if (vdepth != 0) return false;
                        if (!ComputedStyle.isValidVarCall(raw[i + 1 .. j - 1])) return false;
                        i = j - 1;
                        continue;
                    }
                }
                if (sp >= 64) return false;
                stack[sp] = c;
                sp += 1;
                continue;
            }
            if (c == ')' || c == ']' || c == '}') {
                if (sp == 0) return false;
                const open = stack[sp - 1];
                if ((c == ')' && open != '(') || (c == ']' && open != '[') || (c == '}' && open != '{')) return false;
                sp -= 1;
                continue;
            }
        }
        return !in_sq && !in_dq && sp == 0;
    }

    static fn isValidCustomPropValue(raw: []const u8): bool {
        if (raw.len == 0) return false;
        return ComputedStyle.isValidDeclValueInner(raw, false);
    }

    fn resolveAllCustomProps(*_) {
        if (_.custom_prop_count == 0) return;
        let has_any_var = false;
        let ci: usize = 0;
        while (ci < _.custom_prop_count) : (ci += 1) {
            if (!_.custom_props[ci].is_unset && ComputedStyle.hasVarCallIgnoreCase(_.custom_props[ci].value)) {
                has_any_var = true;
                break;
            }
        }
        if (!has_any_var) return;
        let new_vals: [16][]const u8 = [""; 16];
        let new_unset: [16]bool = [false; 16];
        let i: usize = 0;
        while (i < _.custom_prop_count) : (i += 1) {
            const cp = _.custom_props[i];
            if (cp.is_unset) {
                new_unset[i] = true;
                continue;
            }
            if (!ComputedStyle.hasVarCallIgnoreCase(cp.value)) {
                new_vals[i] = cp.value;
                continue;
            }
            if (_.customPropHasCycle(cp.name, 0)) {
                new_unset[i] = true;
                continue;
            }
            let tmp_buf: [1024]u8 = undefined;
            let syn_inv = false;
            let cmp_inv = false;
            const resolved = _.resolveVarExprBuf(cp.value, &tmp_buf, &syn_inv, &cmp_inv);
            if (syn_inv || cmp_inv) {
                new_unset[i] = true;
            } else if (isCssWideKeyword(resolved)) {
                const use_inherit = !std.ascii.eqlIgnoreCase(resolved, "initial");
                if (use_inherit && cp.inherited_value.len > 0) {
                    new_vals[i] = cp.inherited_value;
                } else {
                    new_unset[i] = true;
                }
            } else {
                new_vals[i] = internResolvedCustomProp(resolved);
            }
        }
        let j: usize = 0;
        while (j < _.custom_prop_count) : (j += 1) {
            if (new_unset[j]) {
                _.custom_props[j].value = "";
                _.custom_props[j].is_unset = true;
            } else {
                _.custom_props[j].value = new_vals[j];
            }
        }
    }

    fn applyProperty(*_, prop: *const CssProperty, weight: u64, root_font_px: f32) {
        const raw_name = std.mem.trim(u8, prop.name, " \t\r\n");
        if (ComputedStyle.isCustomPropName(raw_name)) {
            if (!ComputedStyle.isValidCustomPropValue(prop.value)) return;
            const trimmed_cp = std.mem.trim(u8, prop.value, " \t\r\n");
            if (isCssWideKeyword(trimmed_cp)) {
                const use_inherit = !std.ascii.eqlIgnoreCase(trimmed_cp, "initial");
                _.setCustomPropWide(raw_name, use_inherit, weight);
                return;
            }
            if (ComputedStyle.hasVarCallIgnoreCase(trimmed_cp)) {
                let cp_buf: [1024]u8 = undefined;
                let cp_syn_inv = false;
                let cp_cmp_inv = false;
                const resolved_cp = _.resolveVarExprBuf(trimmed_cp, &cp_buf, &cp_syn_inv, &cp_cmp_inv);
                if (cp_syn_inv) return;
                if (!cp_cmp_inv && isCssWideKeyword(resolved_cp)) {
                    const use_inherit = !std.ascii.eqlIgnoreCase(resolved_cp, "initial");
                    _.setCustomPropWide(raw_name, use_inherit, weight);
                    return;
                }
            }
            const stored_cp = if (trimmed_cp.len == 0 && prop.value.len > 0) " " else trimmed_cp;
            _.setCustomProp(raw_name, stored_cp, weight);
            return;
        }
        const name = canonicalizeCssPropertyName(raw_name);
        let var_buf: [1024]u8 = undefined;
        let var_syntax_invalid = false;
        let var_computed_invalid = false;
        const val_raw = _.resolveVarExprBuf(prop.value, &var_buf, &var_syntax_invalid, &var_computed_invalid);
        if (var_syntax_invalid) return;
        if (var_computed_invalid) {
            if (std.ascii.eqlIgnoreCase(name, "background-color") || std.ascii.eqlIgnoreCase(name, "background")) {
                if (_.tryClaimSlot(PROP_BG_COLOR, weight)) {
                    _.has_bg_light_dark = false;
                    _.background_color = CssColor.rgba(0, 0, 0, 0);
                }
                if (std.ascii.eqlIgnoreCase(name, "background") && _.tryClaimSlot(PROP_BG_IMAGE, weight)) {
                    _.bg_image_url_len = 0;
                    _.conic_gradient = ConicGradient{};
                    _.bg_gradient = BgGradient{};
                    _.bg_gradient_layer_idx = 0;
                }
            } else if (std.ascii.eqlIgnoreCase(name, "color")) {
                if (_.tryClaimSlot(PROP_COLOR, weight)) {
                    _.has_color_light_dark = false;
                    _.color = _.inherited_color;
                }
            }
            return;
        }
        const val = if (val_raw.len > 0 && ComputedStyle.hasVarCallIgnoreCase(prop.value)) internResolvedCustomProp(val_raw) else val_raw;


        const prop_has_var = ComputedStyle.hasVarCallIgnoreCase(prop.value);
        if (applyBoxProperty(_, name, val, weight, root_font_px)) return;
        if (applyLayoutProperty(_, name, val, weight, root_font_px)) return;
        if (applyVisualProperty(_, name, val, prop_has_var, weight, root_font_px)) return;
        * = applyEffectsProperty(_, name, val, weight, root_font_px);
    }

    fn parseTransform(*_, val: []const u8) {
        applyTransform(_, val);
    }

    fn parseTransformOrigin(*_, val: []const u8) {
        applyTransformOrigin(_, val);
    }
}
