// src/js/dom_binding.cp
// CapSurf QuickJS DOM API Binding Layer
// Mounts W3C DOM Living Standard APIs onto QuickJS-NG for native headless execution.

import * as BuildProfile from "../build_profile.cp";
import { mountNativeWebApis } from "./native_webapis.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import { registerNativeDomException } from "./impl/core_events_impl.cp";
import { registerCanvas2dHelpers, registerCanvas2DClasses } from "./impl/canvas2d_impl.cp";
import { registerCssomHelpers } from "./impl/cssom_impl.cp";
import { registerCssStyleDeclHelpers } from "./impl/css_style_decl_impl.cp";
import { register_html_reflect_all, register_htmlfontelement_idl, register_htmldetailselement_idl } from "./gen/html_reflect_idl.cp";
import { registerEncodingClasses } from "./impl/encoding_impl.cp";
import { registerCompressionClasses } from "./impl/compression_impl.cp";
import { registerCryptoClasses } from "./impl/crypto_impl.cp";
import { registerCollectionClasses } from "./impl/collections_impl.cp";
import { registerURLClasses } from "./impl/url_impl.cp";
import { registerStandaloneEventSubclasses } from "./impl/events_sub_impl.cp";
import { registerMessagingClasses } from "./impl/messaging_impl.cp";
import { registerGeometryClasses } from "./impl/geometry_impl.cp";
import { registerRangeClasses } from "./impl/range_impl.cp";
import { registerStorageClasses } from "./impl/storage_impl.cp";
import { registerTraversalClasses } from "./impl/traversal_impl.cp";
import { registerAbortClasses } from "./impl/abort_impl.cp";
import { registerSelectionClasses } from "./impl/selection_impl.cp";
import { registerPerformanceClasses } from "./impl/performance_impl.cp";
import { registerObserverClasses } from "./impl/observer_impl.cp";
import { registerHighlightSchedulerClasses } from "./impl/highlight_scheduler_impl.cp";
import { registerAttrMapClasses } from "./impl/attr_map_impl.cp";
import { registerNavigatorClasses } from "./impl/navigator_impl.cp";
import { registerUiEventSubclasses } from "./impl/ui_events_impl.cp";
import { registerFetchClasses } from "./impl/fetch_impl.cp";
import { registerHistoryLocationClasses } from "./impl/history_location_impl.cp";
import { registerXhrSseClasses } from "./impl/xhr_sse_impl.cp";
import { registerBlobFileClasses } from "./impl/blob_file_impl.cp";
import { registerRequestResponseClasses } from "./impl/request_response_impl.cp";
import { registerFormDataFileReaderClasses } from "./impl/formdata_filereader_impl.cp";
import { registerStreamsCoreClasses } from "./impl/streams_core_impl.cp";
import { registerXPathClasses } from "./impl/xpath_impl.cp";
import { registerWebApisMiscClasses } from "./impl/web_apis_misc_impl.cp";
import { registerTrustedTypesClasses, ttConfigureCspFromHeader } from "./impl/trusted_types_impl.cp";
import { registerCssTypedOmClasses } from "./impl/css_typed_om_impl.cp";
import { registerCollectionsNodeClasses } from "./impl/collections_node_impl.cp";
import { registerFetchCore } from "./impl/fetch_core_impl.cp";
import { registerIndexedDBClasses } from "./impl/idb_impl.cp";
import { registerEventsCoreClasses } from "./impl/events_core_impl.cp";
import { registerSelectorHelpers } from "./impl/selector_impl.cp";
import { registerCustomElementAndDialogClasses } from "./impl/html_element_impl.cp";
import { registerCssomPropsHelpers } from "./impl/cssom_props_impl.cp";
import { registerCssomShorthandTok } from "./impl/cssom_shorthand_tok_impl.cp";
import { registerIndexBoot } from "./impl/index_boot_impl.cp";
import { registerIndexDocExt } from "./impl/index_doc_ext_impl.cp";
import { registerConstantsAndMasquerade } from "./impl/constants_impl.cp";
import { registerFormsInputGlue } from "./impl/forms_input_glue_impl.cp";
import { registerDomBindingTail } from "./impl/dom_binding_tail_impl.cp";
import { registerShimBootBridges } from "./impl/shim_boot_bridges_impl.cp";
import { registerWindowCoreEnv } from "./impl/window_core_env_impl.cp";
import { registerCssValuesValidHelpers } from "./impl/css_values_valid_impl.cp";
import { registerAnimationsClasses } from "./impl/animations_impl.cp";
import { registerAnimationsCssClasses } from "./impl/animations_css_impl.cp";
import { registerCssStyleDeclClass } from "./impl/cssom_style_decl_impl.cp";
import { registerDomParserAndSerializer } from "./impl/dom_parser_impl.cp";
import { registerElementCoreHelpers } from "./impl/element_core_impl.cp";
import { registerNodeCoreClasses, setNativeElIsConnectedFn } from "./impl/node_core_impl.cp";
import { registerNodeDomCore } from "./impl/node_dom_core_impl.cp";
import { registerCssomRuleClasses } from "./impl/cssom_rules_impl.cp";
import { registerHtmlClassesBatch1 } from "./impl/html_classes_batch1_impl.cp";
import { registerHtmlClassesBatch2 } from "./impl/html_classes_batch2_impl.cp";
import { registerHtmlClassesBatch3 } from "./impl/html_classes_batch3_impl.cp";
import { registerHtmlShimParser } from "./impl/html_shim_parser_impl.cp";
import { registerFontsClasses } from "./impl/fonts_impl.cp";
import { registerEditingModelContext } from "./impl/editing_modelcontext_impl.cp";
import { registerCssomNormHelpers } from "./impl/cssom_norm_impl.cp";
import { registerLocksAndWsClasses } from "./impl/locks_ws_impl.cp";
import { registerGeoAudioClasses } from "./impl/geo_audio_impl.cp";
import { registerSvgClasses } from "./impl/svg_classes_impl.cp";
import { registerElementStyleDirHelpers } from "./impl/element_style_dir_impl.cp";
import { registerCssomColorHelpers } from "./impl/cssom_color_impl.cp";
import { registerElementScrollGeomHelpers } from "./impl/element_scroll_geom_impl.cp";
import { registerCssomCascadeHelpers } from "./impl/cssom_cascade_impl.cp";
import { registerCssomComputedHelpers } from "./impl/cssom_computed_impl.cp";
import { registerTimersAndRaf } from "./impl/timers_raf_impl.cp";
import { registerFragmentAndShadowClasses } from "./impl/fragment_shadow_impl.cp";
import { registerHtmlInputElement } from "./impl/html_input_impl.cp";
import { registerHtmlFormsAux } from "./impl/html_forms_aux_impl.cp";
import { registerHtmlFormsCore } from "./impl/html_forms_core_impl.cp";
import { registerHtmlElementCore } from "./impl/html_element_impl.cp";
import { registerHtmlFormsExtra } from "./impl/html_forms_extra_impl.cp";
import { registerElementExt } from "./impl/element_ext_impl.cp";
import { registerHtmlInnerTextAndSlot } from "./impl/html_innertext_slot_impl.cp";
import { registerHtmlImageAndIframe } from "./impl/html_image_iframe_impl.cp";
import { registerHtmlMediaAndTrack } from "./impl/html_media_track_impl.cp";
import { registerWindowPageOps } from "./impl/window_page_ops_impl.cp";
import { registerWindowCssRules } from "./impl/window_css_rules_impl.cp";
import { registerWindowCssRawMap } from "./impl/window_css_rawmap_impl.cp";
import { registerWindowCssUsedGeom } from "./impl/window_css_used_geom_impl.cp";
import { registerWindowCssUsedP1 } from "./impl/window_css_used_p1_impl.cp";
import { registerWindowCssUsedMid } from "./impl/window_css_used_mid_impl.cp";
import { registerWindowCssUsedP2 } from "./impl/window_css_used_p2_impl.cp";
import { registerWindowCssGcs } from "./impl/window_css_gcs_impl.cp";
import { registerWindowCssTypedOm } from "./impl/window_css_typed_om_impl.cp";
import { registerWindowLifecycleAndDoc } from "./impl/window_lifecycle_doc_impl.cp";
import { registerWindowTailGlobals } from "./impl/window_tail_globals_impl.cp";
import { registerWindowKbdFocus } from "./impl/window_kbd_focus_impl.cp";
import { registerWindowHitPointer } from "./impl/window_hit_pointer_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSValue,
    JSClassDef,
    JSPropertyDescriptor,
    JsRuntime,
    JsContext,
    TaskQueueKind,
    ScheduledTask,
    TaskScheduler,
    jsNull,
    jsUndefined,
    jsTrue,
    jsFalse,
    jsBool,
    jsToBool,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_OBJECT,
    jsInt,
    jsFloat,
    jsException,
    jsIsException,
    jsIsUndefined,
    jsToSlice,
    jsNewString,
    defineMethod,
    defineGetterSetter,
    JS_NewClassID,
    JS_GetRuntime,
    JS_NewClass,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetOpaque,
    JS_GetOpaque,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPrototype,
    JS_IsFunction,
    JS_Call,
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
    JS_IsArray,
    JS_GetTypedArrayType,
    JS_GetGlobalObject,
    JS_DupValue,
    JS_FreeValue,
    JS_SetContextOpaque,
    JS_GetContextOpaque,
    JS_DefinePropertyValueStr,
    JS_Eval,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetUint8Array,
    JS_GetException,
    JS_ToInt32,
    JS_ToInt64,
    JS_ToFloat64,
    JS_NewError,
    JS_NewAtom,
    JS_FreeAtom,
    drainPendingJobs,
} from "./qjs_engine.cp";
import { HtmlParser } from "../html/parser.cp";
import { ParserHooks } from "../html/tree_builder.cp";

@c {
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

import { Document, NodeId, NULL_NODE, NodeType, containsDisplayNone } from "../dom/dom.cp";
import { Matcher, SelectorList } from "../css/matcher.cp";
import {
    StyleSheet,
    Cascade,
    ComputedStyle,
    CssPosition,
    Display,
    DisplayKeyword,
    DisplayOutside,
    DisplayInside,
    Visibility,
    BoxSizing,
    OverflowMode,
    FloatMode,
    ClearMode,
    FlexDirection,
    FlexWrap,
    JustifyContent,
    AlignItems,
    AlignSelf,
    WhiteSpace,
    WritingMode,
    TableLayout,
    BorderCollapse,
    LengthPercentageOrAuto,
    IntrinsicSizeKeyword,
    ClipPathKind,
    ClipRadiusKind,
    PROP_FONT_SIZE,
    PROP_FONT_FAMILY,
    PROP_JUSTIFY_CONTENT,
    PROP_ALIGN_ITEMS,
    UNLAYERED_ORDER,
} from "../css/cascade.cp";
import { Direction } from "../css/bidi.cp";
import { webidlThrowTypeError } from "./webidl_runtime.cp";
import {
    MediaQueryList,
    MediaEnv,
    MediaType,
    CssColor,
    CssUnit,
    SupportsTree,
    SupportsKind,
    evalCssMathExpr,
    isValidCssMathSyntax,
    isValidCssTransformValue,
    isValidCssRotateValue,
    isValidCssScaleValue,
    isValidCssTimeListValue,
    isValidCssLenPct,
    isValidCssTranslateValue,
    isValidCssOpacityValue,
    isValidCssColorSyntax,
    isValidCssZIndexValue,
    isValidCssFlexBasisValue,
    isValidCssGapValue,
    isValidCssAnimIterCountValue,
    isValidCssFilterValue,
    isValidCssBoxShadowValue,
    isValidCssFontWeightValue,
    isValidCssFontStretchValue,
    isValidCssLineHeightValue,
    isValidCssBorderRadiusShorthand,
    isValidCssBorderCornerRadius,
    isValidCssMarginShorthand,
    isValidCssPaddingShorthand,
    isValidCssBorderWidthValue,
    isValidCssBorderStyleValue,
    isValidCssOutlineStyleValue,
    isValidCssInsetValue,
    isValidCssOverflowValue,
    isValidCssBgSizeValue,
    isValidCssBgRepeatValue,
    isValidCssFlexNumberValue,
    isValidCssOrderValue,
    isValidCssTextAlignValue,
    isValidCssWordBreakValue,
    isValidCssOverflowWrapValue,
    isValidCssDisplayValue,
    isValidCssPositionValue,
    isValidCssVisibilityValue,
    isValidCssBoxSizingValue,
    isValidCssFlexDirectionValue,
    isValidCssFlexWrapValue,
    isValidCssAlignSelfOrItemsValue,
    isValidCssContentDistributionValue,
    isValidCssGridAutoFlowValue,
    isValidCssPointerEventsValue,
    isValidCssUserSelectValue,
    isValidCssResizeValue,
    isValidCssListStylePositionValue,
    isValidCssListStyleTypeValue,
    isValidCssWritingModeValue,
    isValidCssDirectionValue,
    isValidCssUnicodeBidiValue,
    isValidCssFloatValue,
    isValidCssClearValue,
    isValidCssObjectFitValue,
    isValidCssContainValue,
    isValidCssContentVisibilityValue,
    isValidCssIsolationValue,
    isValidCssMixBlendModeValue,
} from "cap:css";
import { LayoutTree, LayoutBox, Rect } from "../layout/layout.cp";
import { LayoutRect } from "../layout/layout_model.cp";
import { StickyConstraints, computeStickyOffsetWithMargins, computeStickyOffsetWithMarginsDir } from "../layout/paint_list.cp";
import { RUNTIME_CHUNKS } from "./runtime_source.cp";
import { MockFixtures } from "../net/mock_fixtures.cp";
import { CookieJar } from "../net/cookies.cp";
import { getHostMilliTimestamp } from "../eval/host_clock.cp";

pub fn getMilliTimestamp(): i64 {
    return getHostMilliTimestamp();
}

pub threadlocal let g_element_class_id: u32 = 0;
pub threadlocal let g_document_class_id: u32 = 0;

pub struct ConsoleRecord {
    level: [16]u8 = [0; 16],
    level_len: usize = 0,
    text: [512]u8 = [0; 512],
    text_len: usize = 0,
    args_json: [2048]u8 = [0; 2048],
    args_json_len: usize = 0,
    timestamp: i64 = 0,
    url: [512]u8 = [0; 512],
    url_len: usize = 0,
    func_name: [128]u8 = [0; 128],
    func_name_len: usize = 0,
    line_number: i32 = 0,
    column_number: i32 = 0,
    has_location: bool = false,

    fn getLevel(*_): []const u8 {
        return _.level[0.._.level_len];
    }

    fn getText(*_): []const u8 {
        return _.text[0.._.text_len];
    }

    fn getArgsJson(*_): []const u8 {
        return _.args_json[0.._.args_json_len];
    }

    fn getUrl(*_): []const u8 {
        return _.url[0.._.url_len];
    }

    fn getFuncName(*_): []const u8 {
        return _.func_name[0.._.func_name_len];
    }
}

pub const MAX_CONSOLE_RECORDS: usize = 128;
pub const MAX_FETCH_RECORDS: usize = 16;
pub const MAX_DOM_MUTATIONS: usize = 1024;

pub enum DomMutationKind {
    AttrModified,
    AttrRemoved,
    CharDataModified,
    ChildInserted,
    ChildRemoved,
    InnerHtmlRebuilt,
}

pub struct DomMutationRecord {
    kind: DomMutationKind = .AttrModified,
    node_id: NodeId = NULL_NODE,
    parent_id: NodeId = NULL_NODE,
    prev_node_id: NodeId = NULL_NODE,
    name_buf: [128]u8 = [0; 128],
    name_len: usize = 0,
    val_buf: [512]u8 = [0; 512],
    val_len: usize = 0,

    fn getName(*_): []const u8 {
        return _.name_buf[0.._.name_len];
    }

    fn getValue(*_): []const u8 {
        return _.val_buf[0.._.val_len];
    }
}

pub struct FetchRecord {
    url_buf: [512]u8 = [0; 512],
    url_len: usize = 0,
    mime_buf: [64]u8 = [0; 64],
    mime_len: usize = 0,
    frame_id_buf: [64]u8 = [0; 64],
    frame_id_len: usize = 0,
    loader_id_buf: [64]u8 = [0; 64],
    loader_id_len: usize = 0,
    method_buf: [16]u8 = [0; 16],
    method_len: usize = 0,
    post_data_buf: [2048]u8 = [0; 2048],
    post_data_len: usize = 0,
    has_post_data: bool = false,

    fn getUrl(*_): []const u8 {
        return _.url_buf[0.._.url_len];
    }

    fn getMimeType(*_): []const u8 {
        return if (_.mime_len > 0) _.mime_buf[0.._.mime_len] else "application/octet-stream";
    }

    fn getFrameId(*_): []const u8 {
        return _.frame_id_buf[0.._.frame_id_len];
    }

    fn getLoaderId(*_): []const u8 {
        return _.loader_id_buf[0.._.loader_id_len];
    }

    fn getMethod(*_): []const u8 {
        return if (_.method_len > 0) _.method_buf[0.._.method_len] else "GET";
    }

    fn getPostData(*_): []const u8 {
        return _.post_data_buf[0.._.post_data_len];
    }
}

pub const MAX_POPUP_RECORDS: usize = 8;
pub type CovHitHookFn = *const fn (opaque_ptr: *!?, sid: u32, range_idx: u32): bool;
pub type OnEvalHookFn = *const fn (opaque_ptr: *!?, code: []const u8, did_alloc: *bool): ([]u8)?;

pub struct JsDomContext {
    doc: *Document,
    layout: (*LayoutTree)? = null,
    cached_styles: ([]ComputedStyle)? = null,
    cached_css_buf: ([]u8)? = null,
    layout_dirty: bool = false,
    styles_dirty: bool = true,
    cached_sheet: (*StyleSheet)? = null,
    cached_sheet_css_hash: u64 = 0,
    cached_sheet_css_len: usize = 0,
    cached_sheet_vw: f32 = 0.0,
    cached_sheet_vh: f32 = 0.0,
    cached_sheet_print: bool = false,
    cached_sheet_dpr: f32 = 1.0,
    style_version: u64 = 1,
    cached_sheet_mutation_seq: u32 = 0,
    cached_sheet_style_version: u64 = 0,
    cached_sheet_sheet_epoch: f64 = -1.0,
    cached_sheet_ext_len: usize = 0,
    last_cssom_epoch: f64 = -1.0,
    last_anim_hash: u64 = 0,
    last_anim_len: usize = 0,
    css_transition_snapshots_inited: bool = false,
    emulated_media_print: bool = false,
    device_scale_factor: f32 = 1.0,
    paint_prepares: u64 = 0,
    cookie_jar: (*CookieJar)? = null,
    extra_headers: []const u8 = "",
    element_class_id: u32 = 0,
    document_class_id: u32 = 0,
    console_records: [MAX_CONSOLE_RECORDS]ConsoleRecord = [ConsoleRecord{}; MAX_CONSOLE_RECORDS],
    console_count: usize = 0,
    fetch_records: [MAX_FETCH_RECORDS]FetchRecord = [FetchRecord{}; MAX_FETCH_RECORDS],
    fetch_count: usize = 0,
    popup_urls: [MAX_POPUP_RECORDS][512]u8 = [[0; 512]; MAX_POPUP_RECORDS],
    popup_url_lens: [MAX_POPUP_RECORDS]usize = [0; MAX_POPUP_RECORDS],
    popup_noopener: [MAX_POPUP_RECORDS]bool = [false; MAX_POPUP_RECORDS],
    popup_count: usize = 0,
    frame_id_buf: [64]u8 = [0; 64],
    frame_id_len: usize = 0,
    loader_id_buf: [64]u8 = [0; 64],
    loader_id_len: usize = 0,
    dom_events_enabled: bool = false,
    dom_mutations: ManagedVec<DomMutationRecord> = ManagedVec<DomMutationRecord>.init(std.heap.c_allocator),
    adopted_css: ([]u8)? = null,
    external_css: []const u8 = "",
    raw_ctx: (*JSContext)? = null,
    scheduler: TaskScheduler = TaskScheduler{},
    session_opaque: *!? = null,
    cov_hit_hook: (CovHitHookFn)? = null,
    on_eval_hook: (OnEvalHookFn)? = null,

    pub fn setCovHooks(*_, opaq: *!?, cov_fn: CovHitHookFn, eval_fn: OnEvalHookFn) {
        _.session_opaque = opaq;
        _.cov_hit_hook = cov_fn;
        _.on_eval_hook = eval_fn;
    }

    fn recordDomMutation(*_, rec: DomMutationRecord) {
        if (!_.dom_events_enabled) return;
        if (_.dom_mutations.items.len >= MAX_DOM_MUTATIONS) return;
        _.dom_mutations.push(rec) catch {};
    }

    fn recordAttrModified(*_, node_id: NodeId, name: []const u8, value: []const u8) {
        if (!_.dom_events_enabled) return;
        let rec = DomMutationRecord{
            kind: .AttrModified,
            node_id: node_id,
        };
        const n_len = @min(name.len, rec.name_buf.len);
        @memcpy(rec.name_buf[0..n_len], name[0..n_len]);
        rec.name_len = n_len;
        const v_len = @min(value.len, rec.val_buf.len);
        @memcpy(rec.val_buf[0..v_len], value[0..v_len]);
        rec.val_len = v_len;
        _.recordDomMutation(rec);
    }

    fn recordAttrRemoved(*_, node_id: NodeId, name: []const u8) {
        if (!_.dom_events_enabled) return;
        let rec = DomMutationRecord{
            kind: .AttrRemoved,
            node_id: node_id,
        };
        const n_len = @min(name.len, rec.name_buf.len);
        @memcpy(rec.name_buf[0..n_len], name[0..n_len]);
        rec.name_len = n_len;
        _.recordDomMutation(rec);
    }

    fn recordCharDataModified(*_, node_id: NodeId, data: []const u8) {
        if (!_.dom_events_enabled) return;
        let rec = DomMutationRecord{
            kind: .CharDataModified,
            node_id: node_id,
        };
        const v_len = @min(data.len, rec.val_buf.len);
        @memcpy(rec.val_buf[0..v_len], data[0..v_len]);
        rec.val_len = v_len;
        _.recordDomMutation(rec);
    }

    fn recordChildInserted(*_, parent_id: NodeId, prev_node_id: NodeId, node_id: NodeId) {
        if (!_.dom_events_enabled) return;
        _.recordDomMutation(DomMutationRecord{
            kind: .ChildInserted,
            node_id: node_id,
            parent_id: parent_id,
            prev_node_id: prev_node_id,
        });
    }

    fn recordChildRemoved(*_, parent_id: NodeId, node_id: NodeId) {
        if (!_.dom_events_enabled) return;
        _.recordDomMutation(DomMutationRecord{
            kind: .ChildRemoved,
            node_id: node_id,
            parent_id: parent_id,
        });
    }

    fn recordInnerHtmlRebuilt(*_, node_id: NodeId) {
        if (!_.dom_events_enabled) return;
        _.recordDomMutation(DomMutationRecord{
            kind: .InnerHtmlRebuilt,
            node_id: node_id,
        });
    }

    fn clearDomMutations(*_) {
        _.dom_mutations.clearRetainingCapacity();
    }

    fn invalidateCachedStyles(*_) {
        if (cs := _.cached_styles) {
            unsafe { std.heap.page_allocator.free(cs); }
            _.cached_styles = null;
        }
        if (cb := _.cached_css_buf) {
            unsafe { std.heap.page_allocator.free(cb); }
            _.cached_css_buf = null;
        }
        if (sh := _.cached_sheet) {
            sh.deinit();
            unsafe { std.heap.c_allocator.destroy(sh); }
            _.cached_sheet = null;
        }
        _.cached_sheet_css_hash = 0;
        _.cached_sheet_css_len = 0;
        _.cached_sheet_vw = 0.0;
        _.cached_sheet_vh = 0.0;
        _.cached_sheet_print = false;
        _.cached_sheet_dpr = 1.0;
        _.cached_sheet_mutation_seq = 0;
        _.cached_sheet_style_version = 0;
        _.cached_sheet_sheet_epoch = -1.0;
        _.cached_sheet_ext_len = 0;
        _.style_version +%= 1;
        _.styles_dirty = true;
    }

    fn deinitDomMutations(*_) {
        _.dom_mutations.deinit();
        _.invalidateCachedStyles();
        if (ac := _.adopted_css) {
            unsafe { std.heap.c_allocator.free(ac); }
            _.adopted_css = null;
        }
        if (rc := _.raw_ctx) {
            _.scheduler.deinitValues(rc);
            _.raw_ctx = null;
        }
    }

    fn addFetchRecord(*_, url: []const u8, mime_type: []const u8) {
        _.addFetchRecordWithMethod(url, mime_type, "GET", "", false);
    }

    fn addFetchRecordWithMethod(*_, url: []const u8, mime_type: []const u8, method: []const u8, post_data: []const u8, has_post_data: bool) {
        if (_.fetch_count >= MAX_FETCH_RECORDS) return;
        let rec = &_.fetch_records[_.fetch_count];
        const u_len = @min(url.len, rec.url_buf.len);
        @memcpy(rec.url_buf[0..u_len], url[0..u_len]);
        rec.url_len = u_len;

        const m_len = @min(mime_type.len, rec.mime_buf.len);
        @memcpy(rec.mime_buf[0..m_len], mime_type[0..m_len]);
        rec.mime_len = m_len;

        const f_len = @min(_.frame_id_len, rec.frame_id_buf.len);
        @memcpy(rec.frame_id_buf[0..f_len], _.frame_id_buf[0..f_len]);
        rec.frame_id_len = f_len;

        const l_len = @min(_.loader_id_len, rec.loader_id_buf.len);
        @memcpy(rec.loader_id_buf[0..l_len], _.loader_id_buf[0..l_len]);
        rec.loader_id_len = l_len;

        const meth = if (method.len > 0) method else "GET";
        const meth_len = @min(meth.len, rec.method_buf.len);
        @memcpy(rec.method_buf[0..meth_len], meth[0..meth_len]);
        rec.method_len = meth_len;

        rec.has_post_data = has_post_data;
        if (has_post_data && post_data.len > 0) {
            const pd_len = @min(post_data.len, rec.post_data_buf.len);
            @memcpy(rec.post_data_buf[0..pd_len], post_data[0..pd_len]);
            rec.post_data_len = pd_len;
        } else {
            rec.post_data_len = 0;
        }

        _.fetch_count += 1;
    }

    fn clearFetchRecords(*_) {
        _.fetch_count = 0;
    }

    fn addPopupRecord(*_, url: []const u8) {
        _.addPopupRecordWithFlags(url, false);
    }

    fn addPopupRecordWithFlags(*_, url: []const u8, noopener: bool) {
        if (_.popup_count >= MAX_POPUP_RECORDS) return;
        const dst = &_.popup_urls[_.popup_count];
        const u_len = @min(url.len, dst.len);
        if (u_len > 0) @memcpy(dst[0..u_len], url[0..u_len]);
        _.popup_url_lens[_.popup_count] = u_len;
        _.popup_noopener[_.popup_count] = noopener;
        _.popup_count += 1;
    }

    fn clearPopupRecords(*_) {
        _.popup_count = 0;
    }

    fn addConsoleRecord(*_, level: []const u8, text: []const u8, args_json: []const u8) {
        _.addConsoleRecordWithLoc(level, text, args_json, "", "", 0, 0, false);
    }

    fn addConsoleRecordWithLoc(
        *_,
        level: []const u8,
        text: []const u8,
        args_json: []const u8,
        url: []const u8,
        func_name: []const u8,
        line_number: i32,
        column_number: i32,
        has_location: bool,
    ) {
        if (_.console_count >= MAX_CONSOLE_RECORDS) {
            let j: usize = 1;
            while (j < MAX_CONSOLE_RECORDS) : (j += 1) {
                _.console_records[j - 1] = _.console_records[j];
            }
            _.console_count = MAX_CONSOLE_RECORDS - 1;
        }
        let rec = &_.console_records[_.console_count];
        const l_len = @min(level.len, rec.level.len);
        @memcpy(rec.level[0..l_len], level[0..l_len]);
        rec.level_len = l_len;

        const t_len = @min(text.len, rec.text.len);
        @memcpy(rec.text[0..t_len], text[0..t_len]);
        rec.text_len = t_len;

        const a_len = @min(args_json.len, rec.args_json.len);
        @memcpy(rec.args_json[0..a_len], args_json[0..a_len]);
        rec.args_json_len = a_len;

        const u_len = @min(url.len, rec.url.len);
        if (u_len > 0) @memcpy(rec.url[0..u_len], url[0..u_len]);
        rec.url_len = u_len;

        const f_len = @min(func_name.len, rec.func_name.len);
        if (f_len > 0) @memcpy(rec.func_name[0..f_len], func_name[0..f_len]);
        rec.func_name_len = f_len;

        rec.line_number = line_number;
        rec.column_number = column_number;
        rec.has_location = has_location;

        rec.timestamp = getMilliTimestamp();
        _.console_count += 1;
    }

    fn clearConsoleRecords(*_) {
        _.console_count = 0;
    }
}

pub struct JsElement {
    dom_ctx: *JsDomContext,
    node_id: NodeId,
}

fn jsIsObject(v: JSValue): bool {
    return v.tag == -1;
}

fn getOwnDataPropStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const atom = JS_NewAtom(ctx, name);
    let desc: JSPropertyDescriptor = undefined;
    const rc = JS_GetOwnProperty(ctx, &desc, obj, atom);
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    if (rc == 0) {
        return jsUndefined();
    }
    JS_FreeValue(ctx, desc.getter);
    JS_FreeValue(ctx, desc.setter);
    if ((desc.flags & (1 << 4)) != 0) {
        JS_FreeValue(ctx, desc.value);
        return jsUndefined();
    }
    return desc.value;
}

fn incrementWrappersRevivedPending(ctx: *JSContext, global_obj: JSValue, delta: i32) {
    if (delta <= 0) return;
    let cur: i32 = 0;
    const prev_val = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers_revived_pending");
    * = JS_ToInt32(ctx, &cur, prev_val);
    JS_FreeValue(ctx, prev_val);
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_wrappers_revived_pending", jsInt(cur + delta));
}

fn reviveSubtreeFromWeakCache(ctx: *JSContext, dom_ctx: *JsDomContext, root_nid: NodeId) {
    if (root_nid == NULL_NODE || @as(usize, root_nid) >= dom_ctx.doc.nodes.items.len) return;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const weak_cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_weak_wrappers");
    if (!jsIsObject(weak_cache)) {
        JS_FreeValue(ctx, weak_cache);
        return;
    }
    defer JS_FreeValue(ctx, weak_cache);
    let cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers");
    if (!jsIsObject(cache)) {
        JS_FreeValue(ctx, cache);
        cache = JS_NewObject(ctx);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_wrappers", JS_DupValue(ctx, cache), 1);
    }
    defer JS_FreeValue(ctx, cache);

    let stack = ManagedVec<NodeId>.init(std.heap.c_allocator);
    stack.push(root_nid) catch return;

    let revived_count: i32 = 0;
    const doc_ptr = unsafe { @intFromPtr(dom_ctx) };
    while (stack.items.len > 0) {
        const nid = stack.pop().?;
        if (nid == NULL_NODE || @as(usize, nid) >= dom_ctx.doc.nodes.items.len) continue;

        let key_buf: [64]u8 = undefined;
        const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ doc_ptr, nid }) catch "";
        if (key.len > 0) {
            let key_z: [65]u8 = undefined;
            @memcpy(key_z[0..key.len], key);
            key_z[key.len] = 0;
            const wref = JS_GetPropertyStr(ctx, weak_cache, unsafe { @ptrCast(&key_z) });
            if (jsIsObject(wref)) {
                const deref_fn = JS_GetPropertyStr(ctx, wref, "deref");
                if (JS_IsFunction(ctx, deref_fn)) {
                    let dummy_args: [1]JSValue = [jsUndefined()];
                    const target = JS_Call(ctx, deref_fn, wref, 0, unsafe { @ptrCast(&dummy_args) });
                    if (jsIsObject(target)) {
                        * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) }, JS_DupValue(ctx, target));
                        const key_atom = JS_NewAtom(ctx, unsafe { @ptrCast(&key_z) });
                        * = JS_DeleteProperty(ctx, weak_cache, key_atom, 0);
                        JS_FreeAtom(ctx, key_atom);
                        const dp_atom = JS_NewAtom(ctx, "_detachedParent");
                        * = JS_DeleteProperty(ctx, target, dp_atom, 0);
                        JS_FreeAtom(ctx, dp_atom);
                        revived_count += 1;
                    }
                    JS_FreeValue(ctx, target);
                }
                JS_FreeValue(ctx, deref_fn);
            }
            JS_FreeValue(ctx, wref);
        }

        let child = dom_ctx.doc.nodes.items[@as(usize, nid)].first_child;
        while (child != NULL_NODE && @as(usize, child) < dom_ctx.doc.nodes.items.len) {
            stack.push(child) catch break;
            child = dom_ctx.doc.nodes.items[@as(usize, child)].next_sibling;
        }
    }

    if (revived_count > 0) {
        incrementWrappersRevivedPending(ctx, global_obj, revived_count);
    }
}

pub fn createJsElement(ctx: *JSContext, dom_ctx: *JsDomContext, node_id: NodeId): JSValue {
    if (node_id == NULL_NODE) {
        return jsNull();
    }
    // 包装器身份缓存：同一 (文档, 节点) 始终返回同一 JS 对象，保证 === 语义
    let key_z: [65]u8 = undefined;
    let key_len: usize = 0;
    key_z[key_len] = 'w';
    key_len += 1;
    let ptr_v: usize = unsafe { @intFromPtr(dom_ctx) };
    let tmp_p: [24]u8 = undefined;
    let pn: usize = 0;
    if (ptr_v == 0) {
        tmp_p[pn] = '0';
        pn += 1;
    } else {
        while (ptr_v > 0) : (ptr_v /= 10) {
            tmp_p[pn] = '0' + @as(u8, @intCast(ptr_v % 10));
            pn += 1;
        }
    }
    while (pn > 0) {
        pn -= 1;
        key_z[key_len] = tmp_p[pn];
        key_len += 1;
    }
    key_z[key_len] = ':';
    key_len += 1;
    let nid_v: usize = @as(usize, node_id);
    let tmp_n: [12]u8 = undefined;
    let nn: usize = 0;
    if (nid_v == 0) {
        tmp_n[nn] = '0';
        nn += 1;
    } else {
        while (nid_v > 0) : (nid_v /= 10) {
            tmp_n[nn] = '0' + @as(u8, @intCast(nid_v % 10));
            nn += 1;
        }
    }
    while (nn > 0) {
        nn -= 1;
        key_z[key_len] = tmp_n[nn];
        key_len += 1;
    }
    key_z[key_len] = 0;
    const key = key_z[0..key_len];
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers");
    if (!jsIsObject(cache)) {
        JS_FreeValue(ctx, cache);
        cache = JS_NewObject(ctx);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_wrappers", JS_DupValue(ctx, cache), 1);
    }
    defer JS_FreeValue(ctx, cache);
    if (key.len > 0) {
        const hit = JS_GetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) });
        if (jsIsObject(hit)) {
            return hit;
        }
        JS_FreeValue(ctx, hit);
        const weak_cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_weak_wrappers");
        if (jsIsObject(weak_cache)) {
            const wref = JS_GetPropertyStr(ctx, weak_cache, unsafe { @ptrCast(&key_z) });
            if (jsIsObject(wref)) {
                const deref_fn = JS_GetPropertyStr(ctx, wref, "deref");
                if (JS_IsFunction(ctx, deref_fn)) {
                    let dummy_args: [1]JSValue = [jsUndefined()];
                    const target = JS_Call(ctx, deref_fn, wref, 0, unsafe { @ptrCast(&dummy_args) });
                    JS_FreeValue(ctx, deref_fn);
                    if (jsIsObject(target)) {
                        if (dom_ctx.doc.isConnectedNode(node_id)) {
                            * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) }, JS_DupValue(ctx, target));
                            const key_atom = JS_NewAtom(ctx, unsafe { @ptrCast(&key_z) });
                            * = JS_DeleteProperty(ctx, weak_cache, key_atom, 0);
                            JS_FreeAtom(ctx, key_atom);
                            const dp_atom = JS_NewAtom(ctx, "_detachedParent");
                            * = JS_DeleteProperty(ctx, target, dp_atom, 0);
                            JS_FreeAtom(ctx, dp_atom);
                            incrementWrappersRevivedPending(ctx, global_obj, 1);
                        }
                        JS_FreeValue(ctx, wref);
                        JS_FreeValue(ctx, weak_cache);
                        return target;
                    }
                    JS_FreeValue(ctx, target);
                } else {
                    JS_FreeValue(ctx, deref_fn);
                }
            }
            JS_FreeValue(ctx, wref);
        }
        JS_FreeValue(ctx, weak_cache);
    }
    const el_val = JS_NewObjectClass(ctx, dom_ctx.element_class_id);
    if (jsIsException(el_val)) {
        return el_val;
    }
    let el = unsafe { std.heap.c_allocator.create(JsElement) } catch return jsNull();
    el.* = JsElement {
        dom_ctx: dom_ctx,
        node_id: node_id,
    };
    * = JS_SetOpaque(el_val, unsafe { @ptrCast(el) });
    * = JS_DefinePropertyValueStr(ctx, el_val, "_nid", jsInt(@intCast(node_id)), 3);
    * = JS_DefinePropertyValueStr(ctx, el_val, "_id", jsInt(@intCast(node_id)), 3);
    if (@as(usize, node_id) < dom_ctx.doc.nodes.items.len) {
        const node_ref = &dom_ctx.doc.nodes.items[@as(usize, node_id)];
        if (node_ref.parser_form_owner != NULL_NODE) {
            * = JS_DefinePropertyValueStr(ctx, el_val, "_parserFormOwner", jsInt(@intCast(node_ref.parser_form_owner)), 3);
        }
        const node_ns = node_ref.namespace;
        let resolved_ns: []const u8 = node_ns;
        if (node_ns.len > 0) {
            * = JS_SetPropertyStr(ctx, el_val, "_namespaceURI", jsNewString(ctx, node_ns));
        } else if (node_ref.node_type == NodeType.Element) {
            let inferred_ns: []const u8 = "http://www.w3.org/1999/xhtml";
            let cur_nid = node_id;
            let ns_guard: usize = 0;
            while (cur_nid != NULL_NODE && @as(usize, cur_nid) < dom_ctx.doc.nodes.items.len && ns_guard < 64) : (ns_guard += 1) {
                const cn = &dom_ctx.doc.nodes.items[@as(usize, cur_nid)];
                if (cn.namespace.len > 0) {
                    inferred_ns = cn.namespace;
                    break;
                }
                if (cn.node_type == NodeType.Element) {
                    if (std.ascii.eqlIgnoreCase(cn.tag_name, "svg")) {
                        inferred_ns = "http://www.w3.org/2000/svg";
                        break;
                    }
                    if (std.ascii.eqlIgnoreCase(cn.tag_name, "math")) {
                        inferred_ns = "http://www.w3.org/1998/Math/MathML";
                        break;
                    }
                }
                if (cn.parent == cur_nid) break;
                cur_nid = cn.parent;
            }
            resolved_ns = inferred_ns;
            * = JS_SetPropertyStr(ctx, el_val, "_namespaceURI", jsNewString(ctx, inferred_ns));
        }
        if (node_ref.node_type == NodeType.Element &&
            std.ascii.eqlIgnoreCase(node_ref.tag_name, "script") &&
            std.mem.eql(u8, resolved_ns, "http://www.w3.org/2000/svg"))
        {
            if (node_ref.text_content.len > 0) {
                * = JS_SetPropertyStr(ctx, el_val, "_capsurf_tt_script_trusted_text", jsNewString(ctx, node_ref.text_content));
            } else {
                let tt_buf = OwnedBytes.init(std.heap.c_allocator);
                let tt_ch = node_ref.first_child;
                while (tt_ch != NULL_NODE && @as(usize, tt_ch) < dom_ctx.doc.nodes.items.len) {
                    const cn = &dom_ctx.doc.nodes.items[@as(usize, tt_ch)];
                    if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                        tt_buf.appendSlice(cn.text_content) catch break;
                    }
                    tt_ch = cn.next_sibling;
                }
                if (tt_buf.items.len > 0) {
                    * = JS_SetPropertyStr(ctx, el_val, "_capsurf_tt_script_trusted_text", jsNewString(ctx, tt_buf.items));
                }
            }
        }
        if (node_ref.node_type == NodeType.Element) {
            let cer_nid = node_id;
            let cer_depth: usize = 0;
            while (cer_nid != NULL_NODE && @as(usize, cer_nid) < dom_ctx.doc.nodes.items.len && cer_depth < 128) : (cer_depth += 1) {
                const cn = &dom_ctx.doc.nodes.items[@as(usize, cer_nid)];
                if (cn.node_type == NodeType.Element && cn.getAttribute("customelementregistry") != null) {
                    * = JS_DefinePropertyValueStr(ctx, el_val, "_hasCustomElementRegistry", jsBool(true), 3);
                    * = JS_DefinePropertyValueStr(ctx, el_val, "_customElementRegistry", jsNull(), 3);
                    break;
                }
                if (cn.parent == cer_nid) break;
                cer_nid = cn.parent;
            }
        }
    }
    if (@as(usize, node_id) < dom_ctx.doc.nodes.items.len &&
        dom_ctx.doc.nodes.items[@as(usize, node_id)].node_type == NodeType.DocumentFragment)
    {
        const g_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_obj);
        const df_ctor = JS_GetPropertyStr(ctx, g_obj, "DocumentFragment");
        if (jsIsObject(df_ctor)) {
            const df_proto = JS_GetPropertyStr(ctx, df_ctor, "prototype");
            if (jsIsObject(df_proto)) {
                * = JS_SetPrototype(ctx, el_val, df_proto);
            }
            JS_FreeValue(ctx, df_proto);
        }
        JS_FreeValue(ctx, df_ctor);
    } else if (@as(usize, node_id) < dom_ctx.doc.nodes.items.len &&
        dom_ctx.doc.nodes.items[@as(usize, node_id)].node_type == NodeType.ProcessingInstruction)
    {
        const pi_node = &dom_ctx.doc.nodes.items[@as(usize, node_id)];
        * = JS_SetPropertyStr(ctx, el_val, "_target", jsNewString(ctx, pi_node.tag_name));
        * = JS_SetPropertyStr(ctx, el_val, "_data", jsNewString(ctx, pi_node.text_content));
        const g_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_obj);
        const pi_ctor = JS_GetPropertyStr(ctx, g_obj, "ProcessingInstruction");
        if (jsIsObject(pi_ctor)) {
            const pi_proto = JS_GetPropertyStr(ctx, pi_ctor, "prototype");
            if (jsIsObject(pi_proto)) {
                * = JS_SetPrototype(ctx, el_val, pi_proto);
            }
            JS_FreeValue(ctx, pi_proto);
        }
        JS_FreeValue(ctx, pi_ctor);
    } else if (@as(usize, node_id) < dom_ctx.doc.nodes.items.len &&
        (dom_ctx.doc.nodes.items[@as(usize, node_id)].node_type == NodeType.Text ||
            dom_ctx.doc.nodes.items[@as(usize, node_id)].node_type == NodeType.Comment))
    {
        // Text/Comment wrappers currently share Element.prototype; hide Element-only attribute
        // methods so callers like check-layout-th.js do not invoke Element-branded methods on them.
        * = JS_DefinePropertyValueStr(ctx, el_val, "getAttributeNames", jsUndefined(), 1);
        * = JS_DefinePropertyValueStr(ctx, el_val, "getAttribute", jsUndefined(), 1);
    }
    if (key.len > 0) {
        * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) }, JS_DupValue(ctx, el_val));
    }
    return el_val;
}

fn getNodeText(doc: *Document, node_id: NodeId): []const u8 {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return "";
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (node.node_type == NodeType.Text) {
        return node.text_content;
    }
    let child = node.first_child;
    if (child == NULL_NODE) {
        return node.text_content;
    }
    if (doc.nodes.items[@as(usize, child)].next_sibling == NULL_NODE &&
        doc.nodes.items[@as(usize, child)].node_type == NodeType.Text) {
        return doc.nodes.items[@as(usize, child)].text_content;
    }
    let buf = OwnedBytes.init(doc.allocator);
    while (child != NULL_NODE) {
        const cnode = &doc.nodes.items[@as(usize, child)];
        if (cnode.node_type == NodeType.Text) {
            buf.appendSlice(cnode.text_content) catch {};
        } else if (cnode.node_type == NodeType.Element) {
            const sub = getNodeText(doc, child);
            if (sub.len > 0) {
                buf.appendSlice(sub) catch {};
            }
        }
        child = cnode.next_sibling;
    }
    return buf.toOwnedSlice() catch "";
}

fn setNodeText(doc: *Document, node_id: NodeId, text: []const u8) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    while (doc.nodes.items[@as(usize, node_id)].first_child != NULL_NODE) {
        doc.removeChild(doc.nodes.items[@as(usize, node_id)].first_child);
    }
    doc.nodes.items[@as(usize, node_id)].text_content = "";
    if (text.len == 0) return;
    const text_id = doc.createTextNode(text) catch return;
    doc.appendChild(node_id, text_id);
}

@c fn js_element_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    const ptr = JS_GetOpaque(val, g_element_class_id);
    if (ptr != null) {
        const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
        unsafe { std.heap.c_allocator.destroy(el); }
    }
}

@c fn js_element_get_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(attr_name); }
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNull();
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    if (val := node.getAttribute(attr_name)) {
        return jsNewString(ctx, val);
    }
    return jsNull();
}

@c fn js_element_set_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let is_html_doc = true;
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (jsIsObject(od)) {
        const ih = JS_GetPropertyStr(ctx, od, "_isHtml");
        if (ih.tag == 1) {
            is_html_doc = jsToBool(ctx, ih);
        }
        JS_FreeValue(ctx, ih);
    }
    JS_FreeValue(ctx, od);

    let is_html_el = is_html_doc;
    if (is_html_el) {
        const ns_prop = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
        if (ns_prop.tag == -7) {
            let ns_len: usize = 0;
            const ns_cstr = JS_ToCStringLen2(ctx, &ns_len, ns_prop, 0);
            if (ns_cstr != null) {
                const ns_slice = unsafe { ns_cstr.?[0..ns_len] };
                if (!std.mem.eql(u8, ns_slice, "http://www.w3.org/1999/xhtml")) {
                    is_html_el = false;
                }
                JS_FreeCString(ctx, ns_cstr.?);
            }
        } else if (ns_prop.tag == JS_TAG_NULL) {
            is_html_el = false;
        }
        JS_FreeValue(ctx, ns_prop);
        if (is_html_el && @as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
            const doc = el.dom_ctx.doc;
            let cur_id = el.node_id;
            let depth: usize = 0;
            while (cur_id != NULL_NODE && @as(usize, cur_id) < doc.nodes.items.len && depth < 64) : (depth += 1) {
                const cn = &doc.nodes.items[@as(usize, cur_id)];
                if (cn.node_type == NodeType.Element) {
                    if (std.ascii.eqlIgnoreCase(cn.tag_name, "svg") || std.ascii.eqlIgnoreCase(cn.tag_name, "math")) {
                        is_html_el = false;
                        break;
                    }
                    if (cur_id != el.node_id && std.ascii.eqlIgnoreCase(cn.tag_name, "foreignobject")) {
                        break;
                    }
                }
                cur_id = cn.parent;
            }
        }
    }

    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(attr_name); }
    const attr_val = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(attr_val); }

    let effective_name = attr_name;
    let lower_buf: [256]u8 = undefined;
    let lower_heap: ([]u8)? = null;
    defer if (lh := lower_heap) unsafe { std.heap.page_allocator.free(lh); }
    if (is_html_el) {
        if (attr_name.len <= lower_buf.len) {
            let li: usize = 0;
            while (li < attr_name.len) : (li += 1) {
                lower_buf[li] = std.ascii.toLower(attr_name[li]);
            }
            effective_name = lower_buf[0..attr_name.len];
        } else {
            const heap_s = unsafe { std.heap.page_allocator.alloc(u8, attr_name.len) } catch null;
            if (heap_s != null) {
                let hs = heap_s.?;
                let li: usize = 0;
                while (li < attr_name.len) : (li += 1) {
                    hs[li] = std.ascii.toLower(attr_name[li]);
                }
                lower_heap = hs;
                effective_name = hs;
            }
        }
    }

    const attr_name_dup = el.dom_ctx.doc.allocString(effective_name) catch effective_name;
    const attr_val_dup = el.dom_ctx.doc.allocString(attr_val) catch attr_val;
    el.dom_ctx.doc.setAttribute(el.node_id, attr_name_dup, attr_val_dup);
    if (el.dom_ctx.cached_sheet != null &&
        el.dom_ctx.cached_sheet_mutation_seq +% 1 == el.dom_ctx.doc.mutation_seq &&
        @as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const ntag = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].tag_name;
        if (!std.ascii.eqlIgnoreCase(ntag, "style") && !std.ascii.eqlIgnoreCase(ntag, "link")) {
            el.dom_ctx.cached_sheet_mutation_seq = el.dom_ctx.doc.mutation_seq;
        }
    }
    el.dom_ctx.recordAttrModified(el.node_id, attr_name_dup, attr_val_dup);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    if (std.ascii.eqlIgnoreCase(attr_name, "style")) {
        if (lt := el.dom_ctx.layout) {
            if (@as(usize, el.node_id) < lt.boxes.items.len) {
                if (el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) {
                    lt.boxes.items[@as(usize, el.node_id)].rect = Rect.zero();
                }
            }
        }
    }
    return jsUndefined();
}

@c fn js_element_remove_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(attr_name); }
    if (el.dom_ctx.doc.removeAttribute(el.node_id, attr_name)) {
        el.dom_ctx.recordAttrRemoved(el.node_id, attr_name);
    }
    if (el.dom_ctx.cached_sheet != null &&
        el.dom_ctx.cached_sheet_mutation_seq +% 1 == el.dom_ctx.doc.mutation_seq &&
        @as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const ntag = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].tag_name;
        if (!std.ascii.eqlIgnoreCase(ntag, "style") && !std.ascii.eqlIgnoreCase(ntag, "link")) {
            el.dom_ctx.cached_sheet_mutation_seq = el.dom_ctx.doc.mutation_seq;
        }
    }
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_raw_attrs(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNull();
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < node.attr_count) : (i += 1) {
        const item_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, item_obj, "name", jsNewString(ctx, node.attrs[i].name));
        * = JS_SetPropertyStr(ctx, item_obj, "value", jsNewString(ctx, node.attrs[i].value));
        const ns_js = if (node.attrs[i].namespace.len > 0) jsNewString(ctx, node.attrs[i].namespace) else jsNull();
        * = JS_SetPropertyStr(ctx, item_obj, "namespace", ns_js);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), item_obj);
    }
    return arr;
}

@c fn js_element_has_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsFalse();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFalse();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(attr_name); }
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsFalse();
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsBool(node.getAttribute(attr_name) != null);
}

fn formatWrapperCacheKey(dom_ctx: *JsDomContext, node_id: NodeId, key_z: *[65]u8): []const u8 {
    let key_buf: [64]u8 = undefined;
    const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ unsafe { @intFromPtr(dom_ctx) }, node_id }) catch "";
    if (key.len > 0) {
        @memcpy(key_z[0..key.len], key);
        key_z[key.len] = 0;
    }
    return key_z[0..key.len];
}

fn cloneCrossDocSubtree(
    ctx: *JSContext,
    src_dom_ctx: *JsDomContext,
    dst_dom_ctx: *JsDomContext,
    src_nid: NodeId,
    cache: JSValue,
): NodeId {
    const src_doc = src_dom_ctx.doc;
    const dst_doc = dst_dom_ctx.doc;
    if (src_nid == NULL_NODE || @as(usize, src_nid) >= src_doc.nodes.items.len) return NULL_NODE;

    const sn_type = src_doc.nodes.items[@as(usize, src_nid)].node_type;
    const sn_first_child = src_doc.nodes.items[@as(usize, src_nid)].first_child;
    let new_id: NodeId = NULL_NODE;

    if (sn_type == NodeType.Element) {
        const src = &src_doc.nodes.items[@as(usize, src_nid)];
        const tag = dst_doc.allocString(src.tag_name) catch return NULL_NODE;
        new_id = dst_doc.createElement(tag) catch return NULL_NODE;
        const cloned_id = dst_doc.allocString(src.id_attr) catch "";
        const cloned_cls = dst_doc.allocString(src.class_attr) catch "";
        const cloned_sty = dst_doc.allocString(src.inline_style) catch "";
        const cloned_txt = dst_doc.allocString(src.text_content) catch "";
        let dst = &dst_doc.nodes.items[@as(usize, new_id)];
        dst.local_name_hash = src.local_name_hash;
        dst.id_attr = cloned_id;
        dst.class_attr = cloned_cls;
        dst.inline_style = cloned_sty;
        dst.text_content = cloned_txt;
        dst.is_display_none = src.is_display_none;
        dst.checked_state = src.checked_state;
        dst.selected_state = src.selected_state;
        dst.disabled_state = src.disabled_state;
        dst.source_line = src.source_line;
        if (src.namespace.len > 0) {
            dst.namespace = dst_doc.allocString(src.namespace) catch "";
        }
        dst.class_count = @min(src.class_count, 16);
        let ci: usize = 0;
        while (ci < dst.class_count) : (ci += 1) {
            dst.classes[ci] = dst_doc.allocString(src.classes[ci]) catch "";
        }
        dst.attr_count = @min(src.attr_count, 16);
        let ai: usize = 0;
        while (ai < dst.attr_count) : (ai += 1) {
            dst.attrs[ai].name = dst_doc.allocString(src.attrs[ai].name) catch "";
            dst.attrs[ai].value = dst_doc.allocString(src.attrs[ai].value) catch "";
            dst.attrs[ai].namespace = dst_doc.allocString(src.attrs[ai].namespace) catch "";
        }
        if (cloned_id.len > 0) {
            dst_doc.idMapAdd(cloned_id, new_id);
        }
    } else if (sn_type == NodeType.Text) {
        const txt = dst_doc.allocString(src_doc.nodes.items[@as(usize, src_nid)].text_content) catch return NULL_NODE;
        new_id = dst_doc.createTextNode(txt) catch return NULL_NODE;
    } else if (sn_type == NodeType.Comment) {
        const txt = dst_doc.allocString(src_doc.nodes.items[@as(usize, src_nid)].text_content) catch return NULL_NODE;
        new_id = dst_doc.createCommentNode(txt) catch return NULL_NODE;
    } else if (sn_type == NodeType.ProcessingInstruction) {
        const tgt = dst_doc.allocString(src_doc.nodes.items[@as(usize, src_nid)].tag_name) catch return NULL_NODE;
        const txt = dst_doc.allocString(src_doc.nodes.items[@as(usize, src_nid)].text_content) catch return NULL_NODE;
        new_id = dst_doc.createProcessingInstructionNode(tgt, txt) catch return NULL_NODE;
    } else if (sn_type == NodeType.DocumentFragment) {
        new_id = dst_doc.createDocumentFragment() catch return NULL_NODE;
    } else {
        return NULL_NODE;
    }

    if (jsIsObject(cache)) {
        let old_key_z: [65]u8 = undefined;
        let new_key_z: [65]u8 = undefined;
        const old_key = formatWrapperCacheKey(src_dom_ctx, src_nid, &old_key_z);
        const new_key = formatWrapperCacheKey(dst_dom_ctx, new_id, &new_key_z);
        if (old_key.len > 0 && new_key.len > 0) {
            const hit = JS_GetPropertyStr(ctx, cache, unsafe { @ptrCast(&old_key_z) });
            if (jsIsObject(hit)) {
                const w_ptr = JS_GetOpaque(hit, g_element_class_id);
                if (w_ptr != null) {
                    const w_el: *JsElement = unsafe { @ptrCast(@alignCast(w_ptr.?)) };
                    w_el.dom_ctx = dst_dom_ctx;
                    w_el.node_id = new_id;
                    * = JS_DefinePropertyValueStr(ctx, hit, "_nid", jsInt(@intCast(new_id)), 3);
                    * = JS_DefinePropertyValueStr(ctx, hit, "_id", jsInt(@intCast(new_id)), 3);
                    * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&new_key_z) }, JS_DupValue(ctx, hit));
                    const old_atom = JS_NewAtom(ctx, unsafe { @ptrCast(&old_key_z) });
                    * = JS_DeleteProperty(ctx, cache, old_atom, 0);
                    JS_FreeAtom(ctx, old_atom);
                }
            }
            JS_FreeValue(ctx, hit);
        }
    }

    let child = sn_first_child;
    while (child != NULL_NODE && @as(usize, child) < src_doc.nodes.items.len) {
        const next_child = src_doc.nodes.items[@as(usize, child)].next_sibling;
        const clone_child = cloneCrossDocSubtree(ctx, src_dom_ctx, dst_dom_ctx, child, cache);
        if (clone_child != NULL_NODE) {
            dst_doc.appendChild(new_id, clone_child);
        }
        child = next_child;
    }
    return new_id;
}

fn adoptCrossDocChild(ctx: *JSContext, dst_dom_ctx: *JsDomContext, child_val: JSValue, child_el: *JsElement): NodeId {
    const src_dom_ctx = child_el.dom_ctx;
    const src_nid = child_el.node_id;
    if (src_dom_ctx.doc == dst_dom_ctx.doc) return src_nid;
    if (src_nid == NULL_NODE || @as(usize, src_nid) >= src_dom_ctx.doc.nodes.items.len) return NULL_NODE;

    const old_parent = src_dom_ctx.doc.nodes.items[@as(usize, src_nid)].parent;
    src_dom_ctx.doc.removeChild(src_nid);
    if (old_parent != NULL_NODE) {
        src_dom_ctx.recordChildRemoved(old_parent, src_nid);
    }
    src_dom_ctx.layout_dirty = true;
    src_dom_ctx.styles_dirty = true;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers");
    defer JS_FreeValue(ctx, cache);
    const weak_cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_weak_wrappers");
    defer JS_FreeValue(ctx, weak_cache);

    const new_id = cloneCrossDocSubtree(ctx, src_dom_ctx, dst_dom_ctx, src_nid, cache);
    if (new_id != NULL_NODE) {
        child_el.dom_ctx = dst_dom_ctx;
        child_el.node_id = new_id;
        * = JS_DefinePropertyValueStr(ctx, child_val, "_nid", jsInt(@intCast(new_id)), 3);
        * = JS_DefinePropertyValueStr(ctx, child_val, "_id", jsInt(@intCast(new_id)), 3);
        let old_key_z: [65]u8 = undefined;
        const old_key = formatWrapperCacheKey(src_dom_ctx, src_nid, &old_key_z);
        if (old_key.len > 0) {
            const old_atom = JS_NewAtom(ctx, unsafe { @ptrCast(&old_key_z) });
            if (jsIsObject(cache)) {
                * = JS_DeleteProperty(ctx, cache, old_atom, 0);
            }
            if (jsIsObject(weak_cache)) {
                * = JS_DeleteProperty(ctx, weak_cache, old_atom, 0);
            }
            JS_FreeAtom(ctx, old_atom);
        }
        if (old_parent != NULL_NODE && jsIsObject(cache)) {
            let parent_key_z: [65]u8 = undefined;
            const parent_key = formatWrapperCacheKey(src_dom_ctx, old_parent, &parent_key_z);
            if (parent_key.len > 0) {
                const parent_hit = JS_GetPropertyStr(ctx, cache, unsafe { @ptrCast(&parent_key_z) });
                if (jsIsObject(parent_hit)) {
                    const ch_atom = JS_NewAtom(ctx, "_children");
                    * = JS_DeleteProperty(ctx, parent_hit, ch_atom, 0);
                    JS_FreeAtom(ctx, ch_atom);
                }
                JS_FreeValue(ctx, parent_hit);
            }
        }
        if (jsIsObject(cache)) {
            let new_key_z: [65]u8 = undefined;
            const new_key = formatWrapperCacheKey(dst_dom_ctx, new_id, &new_key_z);
            if (new_key.len > 0) {
                * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&new_key_z) }, JS_DupValue(ctx, child_val));
            }
        }
    }
    return new_id;
}

fn resolveOrCreateNativeChild(ctx: *JSContext, dom_ctx: *JsDomContext, child_val: JSValue): NodeId {
    const doc = dom_ctx.doc;
    const child_ptr = JS_GetOpaque(child_val, g_element_class_id);
    if (child_ptr != null) {
        const child_el: *JsElement = unsafe { @ptrCast(@alignCast(child_ptr.?)) };
        if (child_el.dom_ctx.doc != doc) {
            return adoptCrossDocChild(ctx, dom_ctx, child_val, child_el);
        }
        return child_el.node_id;
    }
    let nt_kind: u8 = 0;
    {
        const nt_val = JS_GetPropertyStr(ctx, child_val, "nodeType");
        defer JS_FreeValue(ctx, nt_val);
        const nt_str = jsToSlice(ctx, nt_val);
        defer unsafe { std.heap.c_allocator.free(nt_str); }
        if (std.mem.eql(u8, nt_str, "3")) nt_kind = 3
        else if (std.mem.eql(u8, nt_str, "8")) nt_kind = 8
        else if (std.mem.eql(u8, nt_str, "11")) nt_kind = 11;
    }
    if (nt_kind == 3 || nt_kind == 8) {
        const expected_type: NodeType = if (nt_kind == 3) .Text else .Comment;
        const existing_nid = resolveNodeIdArg(ctx, child_val);
        if (existing_nid != NULL_NODE && @as(usize, existing_nid) < doc.nodes.items.len && doc.nodes.items[@as(usize, existing_nid)].node_type == expected_type) {
            return existing_nid;
        }
        const data_val = JS_GetPropertyStr(ctx, child_val, "data");
        const data_str = jsToSlice(ctx, data_val);
        JS_FreeValue(ctx, data_val);
        defer unsafe { std.heap.c_allocator.free(data_str); }
        const duped = doc.allocString(data_str) catch return NULL_NODE;
        const new_id = if (nt_kind == 3)
            (doc.createTextNode(duped) catch return NULL_NODE)
        else
            (doc.createCommentNode(duped) catch return NULL_NODE);
        if (new_id != NULL_NODE) {
            * = JS_DefinePropertyValueStr(ctx, child_val, "_nid", jsInt(@intCast(new_id)), 3);
            * = JS_DefinePropertyValueStr(ctx, child_val, "_id", jsInt(@intCast(new_id)), 3);
        }
        return new_id;
    }
    if (nt_kind == 11) {
        const frag_id = doc.createDocumentFragment() catch return NULL_NODE;
        const kids_val = JS_GetPropertyStr(ctx, child_val, "childNodes");
        defer JS_FreeValue(ctx, kids_val);
        if (jsIsObject(kids_val)) {
            const len_val = JS_GetPropertyStr(ctx, kids_val, "length");
            defer JS_FreeValue(ctx, len_val);
            let len_i32: i32 = 0;
            if (JS_ToInt32(ctx, &len_i32, len_val) == 0 && len_i32 > 0) {
                let ki: u32 = 0;
                while (ki < @as(u32, @intCast(len_i32))) : (ki += 1) {
                    const kid_val = JS_GetPropertyUint32(ctx, kids_val, ki);
                    const kid_id = resolveOrCreateNativeChild(ctx, dom_ctx, kid_val);
                    JS_FreeValue(ctx, kid_val);
                    if (kid_id != NULL_NODE) {
                        doc.appendChild(frag_id, kid_id);
                    }
                }
            }
        }
        return frag_id;
    }
    return NULL_NODE;
}

fn resolveNodeIdArg(ctx: *JSContext, val: JSValue): NodeId {
    const ptr = JS_GetOpaque(val, g_element_class_id);
    if (ptr != null) {
        const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
        return el.node_id;
    }
    let nid_i32: i32 = 0;
    if (val.tag == JS_TAG_OBJECT) {
        const nid_val = JS_GetPropertyStr(ctx, val, "_nid");
        const rc = JS_ToInt32(ctx, &nid_i32, nid_val);
        JS_FreeValue(ctx, nid_val);
        if (rc == 0 && nid_i32 > 0) {
            return @intCast(nid_i32);
        }
        return NULL_NODE;
    }
    if (JS_ToInt32(ctx, &nid_i32, val) == 0 && nid_i32 > 0) {
        return @intCast(nid_i32);
    }
    return NULL_NODE;
}

@c fn js_capsurf_attach_shadow_native(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsInt(-1);
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsInt(-1);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const host_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    if (host_nid == NULL_NODE || @as(usize, host_nid) >= dom_ctx.doc.nodes.items.len) return jsInt(-1);
    const shadow_nid = dom_ctx.doc.attachShadowRoot(host_nid) catch return jsInt(-1);
    if (argc >= 2 && jsIsObject(unsafe { argv[1] })) {
        const sa_val = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "slotAssignment");
        defer JS_FreeValue(ctx, sa_val);
        let sa_len: usize = 0;
        const sa_ptr = JS_ToCStringLen2(ctx, &sa_len, sa_val, 0);
        if (sa_ptr != null) {
            const sa_slice = unsafe { sa_ptr.?[0..sa_len] };
            if (std.mem.eql(u8, sa_slice, "manual")) {
                dom_ctx.doc.setShadowSlotAssignment(shadow_nid, true);
            }
            JS_FreeCString(ctx, sa_ptr);
        }
        let key_buf: [64]u8 = undefined;
        const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ unsafe { @intFromPtr(dom_ctx) }, shadow_nid }) catch "";
        if (key.len > 0) {
            let key_z: [65]u8 = undefined;
            @memcpy(key_z[0..key.len], key);
            key_z[key.len] = 0;
            const global_obj = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_obj);
            let cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers");
            if (!jsIsObject(cache)) {
                JS_FreeValue(ctx, cache);
                cache = JS_NewObject(ctx);
                * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_wrappers", JS_DupValue(ctx, cache), 1);
            }
            defer JS_FreeValue(ctx, cache);
            * = JS_SetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) }, JS_DupValue(ctx, unsafe { argv[1] }));
        }
    }
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsInt(@intCast(shadow_nid));
}

@c fn js_capsurf_slot_assign_native(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsFalse();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const slot_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    if (slot_nid == NULL_NODE || @as(usize, slot_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    let list = ManagedVec<NodeId>.init(dom_ctx.doc.allocator);
    if (JS_IsArray(unsafe { argv[1] })) {
        const len_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "length");
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, len_v);
        JS_FreeValue(ctx, len_v);
        if (len_i > 0) {
            let i: u32 = 0;
            const n: u32 = @intCast(len_i);
            while (i < n) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, unsafe { argv[1] }, i);
                const item_nid = resolveNodeIdArg(ctx, item);
                JS_FreeValue(ctx, item);
                if (item_nid != NULL_NODE) {
                    list.push(item_nid) catch {};
                }
            }
        }
    }
    dom_ctx.doc.setManualSlotAssigned(slot_nid, list.items);
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsTrue();
}

@c fn js_capsurf_node_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const parent_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
    let dom_ctx_ptr: *!? = null;
    let parent_nid: NodeId = NULL_NODE;
    if (parent_ptr != null) {
        const el: *JsElement = unsafe { @ptrCast(@alignCast(parent_ptr.?)) };
        dom_ctx_ptr = unsafe { @ptrCast(el.dom_ctx) };
        parent_nid = el.node_id;
    } else {
        dom_ctx_ptr = JS_GetContextOpaque(ctx);
        parent_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    }
    if (dom_ctx_ptr == null) return jsFalse();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(dom_ctx_ptr.?)) };
    if (parent_nid == NULL_NODE || @as(usize, parent_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx, unsafe { argv[1] });
    if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const old_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (old_parent != NULL_NODE) {
        dom_ctx.doc.removeChild(child_nid);
        dom_ctx.recordChildRemoved(old_parent, child_nid);
    }
    dom_ctx.doc.appendChild(parent_nid, child_nid);
    if (dom_ctx.doc.isConnectedNode(parent_nid)) {
        reviveSubtreeFromWeakCache(ctx, dom_ctx, child_nid);
    }
    const prev_id = dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    dom_ctx.recordChildInserted(parent_nid, prev_id, child_nid);
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsTrue();
}

@c fn js_capsurf_node_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsFalse();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const parent_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    if (parent_nid == NULL_NODE || @as(usize, parent_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx, unsafe { argv[1] });
    if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    let ref_nid: NodeId = NULL_NODE;
    if (argc >= 3) {
        ref_nid = resolveNodeIdArg(ctx, unsafe { argv[2] });
    }
    const old_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (old_parent != NULL_NODE) {
        dom_ctx.doc.removeChild(child_nid);
        dom_ctx.recordChildRemoved(old_parent, child_nid);
    }
    dom_ctx.doc.insertBefore(parent_nid, child_nid, ref_nid);
    if (dom_ctx.doc.isConnectedNode(parent_nid)) {
        reviveSubtreeFromWeakCache(ctx, dom_ctx, child_nid);
    }
    const prev_id = dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    dom_ctx.recordChildInserted(parent_nid, prev_id, child_nid);
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsTrue();
}

@c fn js_capsurf_node_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsFalse();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const parent_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    const child_nid = resolveNodeIdArg(ctx, unsafe { argv[1] });
    if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const cur_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (parent_nid != NULL_NODE && cur_parent != parent_nid) return jsFalse();
    const eff_parent = if (cur_parent != NULL_NODE) cur_parent else parent_nid;
    dom_ctx.doc.removeChild(child_nid);
    if (eff_parent != NULL_NODE) {
        dom_ctx.recordChildRemoved(eff_parent, child_nid);
    }
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsTrue();
}

fn attachChildToDocumentRoot(ctx: *JSContext, dom_ctx: *JsDomContext, child_nid: NodeId) {
    if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return;
    const old_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (old_parent != NULL_NODE) {
        dom_ctx.doc.removeChild(child_nid);
        dom_ctx.recordChildRemoved(old_parent, child_nid);
    } else if (dom_ctx.doc.root_element == child_nid) {
        dom_ctx.doc.removeChild(child_nid);
    }
    const child_nt = dom_ctx.doc.nodes.items[@as(usize, child_nid)].node_type;
    if (child_nt == NodeType.Element) {
        dom_ctx.doc.root_element = child_nid;
        dom_ctx.doc.mutation_seq += 1;
        dom_ctx.doc.recordDamage(child_nid);
        reviveSubtreeFromWeakCache(ctx, dom_ctx, child_nid);
    } else if (child_nt == NodeType.DocumentFragment) {
        let fc = dom_ctx.doc.nodes.items[@as(usize, child_nid)].first_child;
        while (fc != NULL_NODE && @as(usize, fc) < dom_ctx.doc.nodes.items.len) {
            const next_fc = dom_ctx.doc.nodes.items[@as(usize, fc)].next_sibling;
            dom_ctx.doc.removeChild(fc);
            if (dom_ctx.doc.nodes.items[@as(usize, fc)].node_type == NodeType.Element) {
                dom_ctx.doc.root_element = fc;
                dom_ctx.doc.mutation_seq += 1;
                dom_ctx.doc.recordDamage(fc);
                reviveSubtreeFromWeakCache(ctx, dom_ctx, fc);
            }
            fc = next_fc;
        }
    }
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
}

fn applyDynamicMetaCsp(ctx: *JSContext, doc: *Document, node_id: NodeId) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    if (!doc.isConnectedNode(node_id)) return;
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (node.node_type != NodeType.Element) return;
    if (!std.ascii.eqlIgnoreCase(node.tag_name, "meta")) return;
    if (http_equiv := node.getAttribute("http-equiv")) {
        if (std.ascii.eqlIgnoreCase(http_equiv, "content-security-policy")) {
            if (content := node.getAttribute("content")) {
                if (content.len > 0) {
                    ttConfigureCspFromHeader(ctx, content);
                }
            }
        }
    }
}

@c fn js_element_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsUndefined();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx, unsafe { argv[0] });
        if (child_nid == NULL_NODE) return jsUndefined();
        attachChildToDocumentRoot(ctx, dom_ctx, child_nid);
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const child_nid = resolveOrCreateNativeChild(ctx, el.dom_ctx, unsafe { argv[0] });
    if (child_nid == NULL_NODE) return jsUndefined();
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, child_nid);
        }
    }
    el.dom_ctx.doc.appendChild(el.node_id, child_nid);
    if (el.dom_ctx.doc.isConnectedNode(el.node_id)) {
        reviveSubtreeFromWeakCache(ctx, el.dom_ctx, child_nid);
    }
    applyDynamicMetaCsp(ctx, el.dom_ctx.doc, child_nid);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, child_nid);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 1 present.");
    }
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsUndefined();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx, unsafe { argv[0] });
        if (child_nid == NULL_NODE) return jsUndefined();
        attachChildToDocumentRoot(ctx, dom_ctx, child_nid);
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const child_nid = resolveOrCreateNativeChild(ctx, el.dom_ctx, unsafe { argv[0] });
    if (child_nid == NULL_NODE) return jsUndefined();

    let ref_node_id: NodeId = NULL_NODE;
    if (argc >= 2) {
        const ref_ptr = JS_GetOpaque(unsafe { argv[1] }, g_element_class_id);
        if (ref_ptr != null) {
            const ref_el: *JsElement = unsafe { @ptrCast(@alignCast(ref_ptr.?)) };
            if (ref_el.dom_ctx.doc == el.dom_ctx.doc) {
                ref_node_id = ref_el.node_id;
            }
        } else {
            const rn = resolveNodeIdArg(ctx, unsafe { argv[1] });
            if (rn != NULL_NODE && @as(usize, rn) < el.dom_ctx.doc.nodes.items.len) {
                ref_node_id = rn;
            }
        }
    }
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, child_nid);
        }
    }
    el.dom_ctx.doc.insertBefore(el.node_id, child_nid, ref_node_id);
    if (el.dom_ctx.doc.isConnectedNode(el.node_id)) {
        reviveSubtreeFromWeakCache(ctx, el.dom_ctx, child_nid);
    }
    applyDynamicMetaCsp(ctx, el.dom_ctx.doc, child_nid);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, child_nid);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsUndefined();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        let child_nid: NodeId = NULL_NODE;
        const child_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
        if (child_ptr != null) {
            const child_el: *JsElement = unsafe { @ptrCast(@alignCast(child_ptr.?)) };
            if (child_el.dom_ctx.doc != dom_ctx.doc) return JS_DupValue(ctx, unsafe { argv[0] });
            child_nid = child_el.node_id;
        } else {
            child_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
            if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return jsUndefined();
            if (dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent != NULL_NODE) return JS_DupValue(ctx, unsafe { argv[0] });
        }
        let parent_id: NodeId = NULL_NODE;
        if (@as(usize, child_nid) < dom_ctx.doc.nodes.items.len) {
            parent_id = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
        }
        dom_ctx.doc.removeChild(child_nid);
        if (parent_id != NULL_NODE) {
            dom_ctx.recordChildRemoved(parent_id, child_nid);
        }
        dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let child_nid: NodeId = NULL_NODE;
    const child_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
    if (child_ptr != null) {
        const child_el: *JsElement = unsafe { @ptrCast(@alignCast(child_ptr.?)) };
        if (child_el.dom_ctx.doc != el.dom_ctx.doc) return JS_DupValue(ctx, unsafe { argv[0] });
        child_nid = child_el.node_id;
    } else {
        child_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
        if (child_nid == NULL_NODE || @as(usize, child_nid) >= el.dom_ctx.doc.nodes.items.len) return jsUndefined();
        if (el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent != el.node_id) return JS_DupValue(ctx, unsafe { argv[0] });
    }
    if (@as(usize, child_nid) >= el.dom_ctx.doc.nodes.items.len || el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent != el.node_id) {
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    const parent_id: NodeId = el.node_id;
    el.dom_ctx.doc.removeChild(child_nid);
    el.dom_ctx.recordChildRemoved(parent_id, child_nid);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 1 present.");
    }
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsUndefined();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        const new_nid = resolveOrCreateNativeChild(ctx, dom_ctx, unsafe { argv[0] });
        if (new_nid == NULL_NODE) return jsUndefined();
        let old_nid: NodeId = NULL_NODE;
        const old_ptr = JS_GetOpaque(unsafe { argv[1] }, g_element_class_id);
        if (old_ptr != null) {
            const old_el: *JsElement = unsafe { @ptrCast(@alignCast(old_ptr.?)) };
            if (old_el.dom_ctx.doc != dom_ctx.doc) return JS_DupValue(ctx, unsafe { argv[1] });
            old_nid = old_el.node_id;
        } else {
            old_nid = resolveNodeIdArg(ctx, unsafe { argv[1] });
            if (old_nid == NULL_NODE || @as(usize, old_nid) >= dom_ctx.doc.nodes.items.len) return jsUndefined();
            if (dom_ctx.doc.nodes.items[@as(usize, old_nid)].parent != NULL_NODE) return JS_DupValue(ctx, unsafe { argv[1] });
        }
        let old_parent: NodeId = NULL_NODE;
        if (@as(usize, old_nid) < dom_ctx.doc.nodes.items.len) {
            old_parent = dom_ctx.doc.nodes.items[@as(usize, old_nid)].parent;
        }
        dom_ctx.doc.removeChild(old_nid);
        if (old_parent != NULL_NODE) {
            dom_ctx.recordChildRemoved(old_parent, old_nid);
        }
        attachChildToDocumentRoot(ctx, dom_ctx, new_nid);
        return JS_DupValue(ctx, unsafe { argv[1] });
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_nid = resolveOrCreateNativeChild(ctx, el.dom_ctx, unsafe { argv[0] });
    if (new_nid == NULL_NODE) return jsUndefined();
    let old_nid: NodeId = NULL_NODE;
    const old_ptr = JS_GetOpaque(unsafe { argv[1] }, g_element_class_id);
    if (old_ptr != null) {
        const old_el: *JsElement = unsafe { @ptrCast(@alignCast(old_ptr.?)) };
        if (old_el.dom_ctx.doc != el.dom_ctx.doc) return JS_DupValue(ctx, unsafe { argv[1] });
        old_nid = old_el.node_id;
    } else {
        old_nid = resolveNodeIdArg(ctx, unsafe { argv[1] });
        if (old_nid == NULL_NODE || @as(usize, old_nid) >= el.dom_ctx.doc.nodes.items.len) return jsUndefined();
        if (el.dom_ctx.doc.nodes.items[@as(usize, old_nid)].parent != el.node_id) return JS_DupValue(ctx, unsafe { argv[1] });
    }
    if (@as(usize, new_nid) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, new_nid)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, new_nid);
        }
    }
    el.dom_ctx.recordChildRemoved(el.node_id, old_nid);
    el.dom_ctx.doc.replaceChild(el.node_id, new_nid, old_nid);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, new_nid) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, new_nid)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, new_nid);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[1] });
}

struct ViewportRectInfo {
    rect: Rect = Rect.zero(),
    win_x: f32 = 0.0,
    win_y: f32 = 0.0,
    anc_scroll_x: f32 = 0.0,
    anc_scroll_y: f32 = 0.0,
}

fn docHasContainerQuery(doc: *const Document): bool {
    let snid: usize = 0;
    while (snid < doc.nodes.items.len) : (snid += 1) {
        const sn = &doc.nodes.items[snid];
        if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
            if (std.mem.indexOf(u8, sn.text_content, "@container") != null) return true;
            let child = sn.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
                const scn = &doc.nodes.items[@as(usize, child)];
                if (scn.node_type == NodeType.Text && std.mem.indexOf(u8, scn.text_content, "@container") != null) return true;
            }
        }
    }
    return false;
}

fn linkMediaMatchesScreen(media_raw: []const u8, vw: f64, vh: f64): bool {
    const trimmed = std.mem.trim(u8, media_raw, " \t\r\n");
    if (trimmed.len == 0) return true;
    const mql = MediaQueryList.parse(trimmed) catch return false;
    const env = MediaEnv {
        media_type: MediaType.screen,
        width: vw,
        height: vh,
    };
    return mql.evaluate(env);
}

@c fn js_capsurf_eval_media_query(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const query_slice = jsToSlice(ctx, unsafe { argv[0] });
    defer if (query_slice.len > 0) unsafe { std.heap.c_allocator.free(query_slice); }
    const trimmed = std.mem.trim(u8, query_slice, " \t\r\n");
    if (trimmed.len == 0) return jsBool(true);

    let vw: f64 = 1280.0;
    let vh: f64 = 720.0;
    if (argc >= 2) {
        let w_val: f64 = 0.0;
        if (JS_ToFloat64(ctx, &w_val, unsafe { argv[1] }) == 0 && w_val > 0.0) vw = w_val;
    }
    if (argc >= 3) {
        let h_val: f64 = 0.0;
        if (JS_ToFloat64(ctx, &h_val, unsafe { argv[2] }) == 0 && h_val > 0.0) vh = h_val;
    }
    let mtype = MediaType.screen;
    if (argc >= 4) {
        const mt_slice = jsToSlice(ctx, unsafe { argv[3] });
        defer if (mt_slice.len > 0) unsafe { std.heap.c_allocator.free(mt_slice); }
        if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, mt_slice, " \t\r\n"), "print")) {
            mtype = MediaType.print;
        }
    }

    const mql = MediaQueryList.parse(trimmed) catch return jsNull();
    const env = MediaEnv {
        media_type: mtype,
        width: vw,
        height: vh,
    };
    return jsBool(mql.evaluate(env));
}

@c fn js_capsurf_parse_color(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const color_slice = jsToSlice(ctx, unsafe { argv[0] });
    defer if (color_slice.len > 0) unsafe { std.heap.c_allocator.free(color_slice); }
    const trimmed = std.mem.trim(u8, color_slice, " \t\r\n");
    if (trimmed.len == 0) return jsNull();
    let out_buf: [128]u8 = undefined;
    if (formatted := CssColor.parseColorToCssomString(trimmed, &out_buf)) {
        if (formatted.len > 0) return jsNewString(ctx, formatted);
    }
    return jsNull();
}

fn evalCssMathIsIdentChar(c: u8): bool {
    return std.ascii.isAlphanumeric(c) || c == '_' || c == '-';
}

fn evalCssMathContainsSignCI(s: []const u8): bool {
    if (s.len < 5) return false;
    let i: usize = 0;
    while (i + 5 <= s.len) : (i += 1) {
        if ((i == 0 || !evalCssMathIsIdentChar(s[i - 1])) && std.ascii.eqlIgnoreCase(s[i .. i + 5], "sign(")) {
            return true;
        }
    }
    return false;
}

fn evalCssMathWithSignNegZero(expr: []const u8, depth_guard: u32): f64! {
    if (depth_guard >= 32 || !evalCssMathContainsSignCI(expr)) {
        return evalCssMathExpr(expr);
    }
    const alloc = std.heap.page_allocator;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        if ((i == 0 || !evalCssMathIsIdentChar(expr[i - 1])) &&
            i + 5 <= expr.len &&
            std.ascii.eqlIgnoreCase(expr[i .. i + 5], "sign("))
        {
            let j: usize = i + 5;
            let pdepth: i32 = 1;
            while (j < expr.len && pdepth > 0) : (j += 1) {
                if (expr[j] == '(') pdepth += 1
                else if (expr[j] == ')') pdepth -= 1;
            }
            if (pdepth == 0) {
                const inner = std.mem.trim(u8, expr[i + 5 .. j - 1], " \t\r\n");
                if (sv := evalCssMathWithSignNegZero(inner, depth_guard + 1) catch null) {
                    const rep: []const u8 = if (std.math.isNan(sv)) "NaN"
                        else if (sv > 0.0) "1"
                        else if (sv < 0.0) "-1"
                        else if (std.math.signbit(sv)) "-0"
                        else "0";
                    out.appendSlice(rep) catch return evalCssMathExpr(expr);
                    i = j;
                    continue;
                }
            }
        }
        out.appendByte(expr[i]) catch return evalCssMathExpr(expr);
        i += 1;
    }
    return evalCssMathExpr(out.items);
}

@c fn js_capsurf_eval_css_math(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const expr_slice = jsToSlice(ctx, unsafe { argv[0] });
    defer if (expr_slice.len > 0) unsafe { std.heap.c_allocator.free(expr_slice); }
    const trimmed = std.mem.trim(u8, expr_slice, " \t\r\n");
    if (trimmed.len == 0) return jsNull();
    const val = evalCssMathWithSignNegZero(trimmed, 0) catch return jsNull();
    return jsFloat(val);
}

@c fn js_capsurf_is_valid_css_math(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const expr_slice = jsToSlice(ctx, unsafe { argv[0] });
    defer if (expr_slice.len > 0) unsafe { std.heap.c_allocator.free(expr_slice); }
    const trimmed = std.mem.trim(u8, expr_slice, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    return jsBool(isValidCssMathSyntax(trimmed));
}

fn callStrValidator1(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, pred: *const fn ([]const u8) bool): JSValue {
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    return jsBool(pred(trimmed));
}

@c fn js_capsurf_is_valid_css_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssTransformValue);
}
@c fn js_capsurf_is_valid_css_rotate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssRotateValue);
}
@c fn js_capsurf_is_valid_css_scale(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssScaleValue);
}
@c fn js_capsurf_is_valid_css_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssTranslateValue);
}
@c fn js_capsurf_is_valid_css_opacity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssOpacityValue);
}
@c fn js_capsurf_is_valid_css_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssColorSyntax);
}
@c fn js_capsurf_is_valid_css_z_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssZIndexValue);
}
@c fn js_capsurf_is_valid_css_flex_basis(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFlexBasisValue);
}
@c fn js_capsurf_is_valid_css_anim_iter_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssAnimIterCountValue);
}
@c fn js_capsurf_is_valid_css_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFilterValue);
}
@c fn js_capsurf_is_valid_css_box_shadow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBoxShadowValue);
}
@c fn js_capsurf_is_valid_css_font_weight(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFontWeightValue);
}
@c fn js_capsurf_is_valid_css_font_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFontStretchValue);
}
@c fn js_capsurf_is_valid_css_line_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssLineHeightValue);
}
@c fn js_capsurf_is_valid_css_border_radius(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBorderRadiusShorthand);
}
@c fn js_capsurf_is_valid_css_border_corner_radius(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBorderCornerRadius);
}
@c fn js_capsurf_is_valid_css_margin_shorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssMarginShorthand);
}
@c fn js_capsurf_is_valid_css_padding_shorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssPaddingShorthand);
}
@c fn js_capsurf_is_valid_css_outline_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssOutlineStyleValue);
}
@c fn js_capsurf_is_valid_css_border_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    let max_toks: i32 = 1;
    if (argc >= 2) * = JS_ToInt32(ctx, &max_toks, unsafe { argv[1] });
    return jsBool(isValidCssBorderWidthValue(trimmed, if (max_toks >= 4) 4 else if (max_toks >= 2) 2 else 1));
}
@c fn js_capsurf_is_valid_css_border_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    let max_toks: i32 = 1;
    if (argc >= 2) * = JS_ToInt32(ctx, &max_toks, unsafe { argv[1] });
    return jsBool(isValidCssBorderStyleValue(trimmed, if (max_toks >= 4) 4 else if (max_toks >= 2) 2 else 1));
}
@c fn js_capsurf_is_valid_css_inset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    let max_toks: i32 = 1;
    if (argc >= 2) * = JS_ToInt32(ctx, &max_toks, unsafe { argv[1] });
    return jsBool(isValidCssInsetValue(trimmed, if (max_toks >= 4) 4 else if (max_toks >= 2) 2 else 1));
}
@c fn js_capsurf_is_valid_css_overflow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    let max_toks: i32 = 1;
    if (argc >= 2) * = JS_ToInt32(ctx, &max_toks, unsafe { argv[1] });
    return jsBool(isValidCssOverflowValue(trimmed, if (max_toks >= 2) 2 else 1));
}
@c fn js_capsurf_is_valid_css_bg_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBgSizeValue);
}
@c fn js_capsurf_is_valid_css_bg_repeat(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBgRepeatValue);
}
@c fn js_capsurf_is_valid_css_flex_number(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFlexNumberValue);
}
@c fn js_capsurf_is_valid_css_order(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssOrderValue);
}
@c fn js_capsurf_is_valid_css_text_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssTextAlignValue);
}
@c fn js_capsurf_is_valid_css_word_break(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssWordBreakValue);
}
@c fn js_capsurf_is_valid_css_overflow_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssOverflowWrapValue);
}
@c fn js_capsurf_is_valid_css_display(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssDisplayValue);
}
@c fn js_capsurf_is_valid_css_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssPositionValue);
}
@c fn js_capsurf_is_valid_css_visibility(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssVisibilityValue);
}
@c fn js_capsurf_is_valid_css_box_sizing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssBoxSizingValue);
}
@c fn js_capsurf_is_valid_css_flex_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFlexDirectionValue);
}
@c fn js_capsurf_is_valid_css_flex_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFlexWrapValue);
}
@c fn js_capsurf_is_valid_css_align_self_or_items(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const allow_auto = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
    return jsBool(isValidCssAlignSelfOrItemsValue(trimmed, allow_auto));
}
@c fn js_capsurf_is_valid_css_content_dist(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const is_justify = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
    return jsBool(isValidCssContentDistributionValue(trimmed, is_justify));
}
@c fn js_capsurf_is_valid_css_grid_auto_flow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssGridAutoFlowValue);
}
@c fn js_capsurf_is_valid_css_pointer_events(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssPointerEventsValue);
}
@c fn js_capsurf_is_valid_css_user_select(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssUserSelectValue);
}
@c fn js_capsurf_is_valid_css_resize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssResizeValue);
}
@c fn js_capsurf_is_valid_css_list_style_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssListStylePositionValue);
}
@c fn js_capsurf_is_valid_css_list_style_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssListStyleTypeValue);
}
@c fn js_capsurf_is_valid_css_writing_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssWritingModeValue);
}
@c fn js_capsurf_is_valid_css_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssDirectionValue);
}
@c fn js_capsurf_is_valid_css_unicode_bidi(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssUnicodeBidiValue);
}
@c fn js_capsurf_is_valid_css_float(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssFloatValue);
}
@c fn js_capsurf_is_valid_css_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssClearValue);
}
@c fn js_capsurf_is_valid_css_object_fit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssObjectFitValue);
}
@c fn js_capsurf_is_valid_css_contain(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssContainValue);
}
@c fn js_capsurf_is_valid_css_content_visibility(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssContentVisibilityValue);
}
@c fn js_capsurf_is_valid_css_isolation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssIsolationValue);
}
@c fn js_capsurf_is_valid_css_mix_blend_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return callStrValidator1(ctx, argc, argv, isValidCssMixBlendModeValue);
}
@c fn js_capsurf_is_valid_css_len_pct(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const allow_neg = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else true;
    return jsBool(isValidCssLenPct(trimmed, allow_neg));
}
@c fn js_capsurf_is_valid_css_time_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const allow_neg = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
    const allow_auto = if (argc >= 3) jsToBool(ctx, unsafe { argv[2] }) else false;
    return jsBool(isValidCssTimeListValue(trimmed, allow_neg, allow_auto));
}
@c fn js_capsurf_is_valid_css_gap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    let max_toks: i32 = 1;
    if (argc >= 2) * = JS_ToInt32(ctx, &max_toks, unsafe { argv[1] });
    return jsBool(isValidCssGapValue(trimmed, if (max_toks >= 2) 2 else 1));
}

fn evalSupportsNodeTri(
    ctx: *JSContext,
    tree: *const SupportsTree,
    idx: u16,
    decl_fn: JSValue,
    sel_fn: JSValue,
): u8 {
    // 0 = false, 1 = true, 2 = unknown (Kleene 3-valued logic)
    const n = tree.nodes[idx];
    switch (n.kind) {
        .declaration => {
            const p_val = jsNewString(ctx, n.prop);
            const v_val = jsNewString(ctx, n.value);
            const args: [2]JSValue = [p_val, v_val];
            const res = JS_Call(ctx, decl_fn, jsNull(), 2, unsafe { @ptrCast(&args) });
            JS_FreeValue(ctx, p_val);
            JS_FreeValue(ctx, v_val);
            defer JS_FreeValue(ctx, res);
            let b: i32 = 0;
            if (JS_ToInt32(ctx, &b, res) == 0 && b != 0) return 1;
            return 0;
        },
        .selector => {
            const s_val = jsNewString(ctx, n.prop);
            const args: [1]JSValue = [s_val];
            const res = JS_Call(ctx, sel_fn, jsNull(), 1, unsafe { @ptrCast(&args) });
            JS_FreeValue(ctx, s_val);
            defer JS_FreeValue(ctx, res);
            let b: i32 = 0;
            if (JS_ToInt32(ctx, &b, res) == 0 && b != 0) return 1;
            return 0;
        },
        .unknown => return 2,
        .not_cond => {
            const c = evalSupportsNodeTri(ctx, tree, n.first_child, decl_fn, sel_fn);
            if (c == 2) return 2;
            return if (c == 0) 1 else 0;
        },
        .and_cond => {
            let has_unknown = false;
            let i: u16 = 0;
            while (i < n.child_count) : (i += 1) {
                const c = evalSupportsNodeTri(ctx, tree, tree.children[n.first_child + i], decl_fn, sel_fn);
                if (c == 0) return 0;
                if (c == 2) has_unknown = true;
            }
            return if (has_unknown) 2 else 1;
        },
        .or_cond => {
            let has_unknown = false;
            let i: u16 = 0;
            while (i < n.child_count) : (i += 1) {
                const c = evalSupportsNodeTri(ctx, tree, tree.children[n.first_child + i], decl_fn, sel_fn);
                if (c == 1) return 1;
                if (c == 2) has_unknown = true;
            }
            return if (has_unknown) 2 else 0;
        },
    }
}

@c fn js_capsurf_eval_supports(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    const cond_slice = jsToSlice(ctx, unsafe { argv[0] });
    defer if (cond_slice.len > 0) unsafe { std.heap.c_allocator.free(cond_slice); }
    const trimmed = std.mem.trim(u8, cond_slice, " \t\r\n");
    if (trimmed.len == 0) return jsBool(false);
    if (tree := SupportsTree.parse(trimmed)) {
        const tri = evalSupportsNodeTri(ctx, &tree, tree.root, unsafe { argv[1] }, unsafe { argv[2] });
        return jsBool(tri == 1);
    }
    return jsNull();
}

fn directShadowRoot(doc: *const Document, nid: NodeId): NodeId {
    let cur = nid;
    const total = doc.nodes.items.len;
    while (cur != NULL_NODE && @as(usize, cur) < total) {
        const cn = &doc.nodes.items[@as(usize, cur)];
        if (cn.node_type == NodeType.Document && std.mem.eql(u8, cn.tag_name, "#shadow-root")) {
            return cur;
        }
        cur = cn.parent;
    }
    return NULL_NODE;
}

fn collectShadowRootCssInto(doc: *const Document, sr_nid: NodeId, css_buf: []u8, vw: f64, vh: f64): usize {
    let css_len: usize = 0;
    let snid: usize = 1;
    while (snid < doc.nodes.items.len) : (snid += 1) {
        const sn = &doc.nodes.items[snid];
        if (sn.node_type != NodeType.Element) continue;
        if (!std.ascii.eqlIgnoreCase(sn.tag_name, "style")) continue;
        if (directShadowRoot(doc, @as(NodeId, @intCast(snid))) != sr_nid) continue;
        const media_attr = sn.getAttribute("media") ?? "";
        if (!linkMediaMatchesScreen(media_attr, vw, vh)) continue;
        if (sn.text_content.len > 0) {
            const copy_len = @min(sn.text_content.len, css_buf.len - css_len);
            @memcpy(css_buf[css_len .. css_len + copy_len], sn.text_content[0..copy_len]);
            css_len += copy_len;
        }
        let child = sn.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
            const scn = &doc.nodes.items[@as(usize, child)];
            if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                const copy_len = @min(scn.text_content.len, css_buf.len - css_len);
                @memcpy(css_buf[css_len .. css_len + copy_len], scn.text_content[0..copy_len]);
                css_len += copy_len;
            }
        }
        if (css_len < css_buf.len) {
            css_buf[css_len] = '\n';
            css_len += 1;
        }
    }
    return css_len;
}

fn applyShadowRootStyles(doc: *const Document, styles: []ComputedStyle, vw: f32, vh: f32) {
    const count = doc.nodes.items.len;
    if (count == 0 || styles.len < count) return;
    let has_shadow = false;
    let chk: usize = 1;
    while (chk < count) : (chk += 1) {
        const cn = &doc.nodes.items[chk];
        if (cn.node_type == NodeType.Document && std.mem.eql(u8, cn.tag_name, "#shadow-root")) {
            has_shadow = true;
            break;
        }
    }
    if (!has_shadow) return;

    const sr_css_buf = unsafe { std.heap.page_allocator.alloc(u8, 65536) } catch return;
    defer unsafe { std.heap.page_allocator.free(sr_css_buf); }
    const sr_styles = unsafe { std.heap.page_allocator.alloc(ComputedStyle, count) } catch return;
    defer unsafe { std.heap.page_allocator.free(sr_styles); }
    let sr_sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch return;
    sr_sheet_ptr.* = StyleSheet{};
    defer {
        sr_sheet_ptr.deinit();
        unsafe { std.heap.c_allocator.destroy(sr_sheet_ptr); }
    }

    let sr_idx: usize = 1;
    while (sr_idx < count) : (sr_idx += 1) {
        const srn = &doc.nodes.items[sr_idx];
        if (srn.node_type != NodeType.Document || !std.mem.eql(u8, srn.tag_name, "#shadow-root")) continue;
        const sr_nid: NodeId = @intCast(sr_idx);
        const sr_css_len = collectShadowRootCssInto(doc, sr_nid, sr_css_buf, @as(f64, vw), @as(f64, vh));
        if (sr_css_len == 0) continue;
        StyleSheet.parseInto(sr_sheet_ptr, sr_css_buf[0..sr_css_len], vw, false);
        if (vh > 0.0) {
            sr_sheet_ptr.viewport_h = vh;
        }
        if (sr_rules := sr_sheet_ptr.rules_ptr) {
            let ri: usize = 0;
            while (ri < sr_sheet_ptr.rule_count) : (ri += 1) {
                sr_rules[ri].scope_shadow_root = sr_nid;
            }
        }
        Cascade.computeStyles(doc, sr_sheet_ptr, sr_styles, 16.0);
        let ni: usize = 1;
        while (ni < count) : (ni += 1) {
            if (directShadowRoot(doc, @as(NodeId, @intCast(ni))) == sr_nid) {
                styles[ni] = sr_styles[ni];
            }
        }
    }
}

fn collectDocCssInto(doc: *const Document, cookie_jar: (*CookieJar)?, css_buf: []u8, vw: f64, vh: f64): usize {
    if (doc.root_element == NULL_NODE || @as(usize, doc.root_element) >= doc.nodes.items.len) return 0;
    let css_len: usize = 0;
    let dfs_stack: [4096]NodeId = [NULL_NODE; 4096];
    let dfs_sp: usize = 0;
    dfs_stack[0] = doc.root_element;
    dfs_sp = 1;
    let overflowed = false;
    while (dfs_sp > 0) {
        dfs_sp -= 1;
        const cur_id = dfs_stack[dfs_sp];
        const snid = @as(usize, cur_id);
        if (snid >= doc.nodes.items.len) continue;
        const sn = &doc.nodes.items[snid];
        if (sn.node_type != NodeType.Element) continue;
        if (!std.ascii.eqlIgnoreCase(sn.tag_name, "template")) {
            let ch = sn.last_child;
            while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                const ch_node = &doc.nodes.items[@as(usize, ch)];
                if (ch_node.node_type == NodeType.Element) {
                    if (dfs_sp < dfs_stack.len) {
                        dfs_stack[dfs_sp] = ch;
                        dfs_sp += 1;
                    } else {
                        overflowed = true;
                        break;
                    }
                }
                ch = ch_node.prev_sibling;
            }
            if (overflowed) break;
        }
        if (std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
            const media_attr = sn.getAttribute("media") ?? "";
            if (!linkMediaMatchesScreen(media_attr, vw, vh)) continue;
            if (sn.text_content.len > 0) {
                const copy_len = @min(sn.text_content.len, css_buf.len - css_len);
                @memcpy(css_buf[css_len .. css_len + copy_len], sn.text_content[0..copy_len]);
                css_len += copy_len;
            }
            let child = sn.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
                const scn = &doc.nodes.items[@as(usize, child)];
                if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                    const copy_len = @min(scn.text_content.len, css_buf.len - css_len);
                    @memcpy(css_buf[css_len .. css_len + copy_len], scn.text_content[0..copy_len]);
                    css_len += copy_len;
                }
            }
            if (css_len < css_buf.len) {
                css_buf[css_len] = '\n';
                css_len += 1;
            }
        } else if (std.ascii.eqlIgnoreCase(sn.tag_name, "link")) {
            if (rel := sn.getAttribute("rel")) {
                let is_sheet = false;
                let rit = std.mem.tokenizeAny(u8, rel, " \t\r\n");
                while (rtok := rit.next()) {
                    if (std.ascii.eqlIgnoreCase(rtok, "stylesheet")) {
                        is_sheet = true;
                        break;
                    }
                }
                if (is_sheet) {
                    const media_attr = sn.getAttribute("media") ?? "";
                    if (linkMediaMatchesScreen(media_attr, vw, vh)) {
                        if (href := sn.getAttribute("href")) {
                            let link_buf: [65536]u8 = undefined;
                            let res_opt: ([]const u8)? = null;
                            const href_trim = std.mem.trim(u8, href, " \t\r\n");
                            if (std.ascii.startsWithIgnoreCase(href_trim, "data:text/css")) {
                                if (comma_idx := std.mem.indexOfScalar(u8, href_trim, ',')) {
                                    const payload = href_trim[comma_idx + 1 ..];
                                    let out_len: usize = 0;
                                    let di: usize = 0;
                                    while (di < payload.len && out_len < link_buf.len) : (di += 1) {
                                        if (payload[di] == '%' && di + 2 < payload.len) {
                                            const hi = std.fmt.charToDigit(payload[di + 1], 16) catch null;
                                            const lo = std.fmt.charToDigit(payload[di + 2], 16) catch null;
                                            if (hi != null && lo != null) {
                                                link_buf[out_len] = (hi.? << 4) | lo.?;
                                                out_len += 1;
                                                di += 2;
                                                continue;
                                            }
                                        }
                                        link_buf[out_len] = payload[di];
                                        out_len += 1;
                                    }
                                    res_opt = link_buf[0..out_len];
                                }
                            }
                            if (res_opt == null) {
                                res_opt = MockFixtures.handleFixtureRequest(href, "", "", &link_buf, cookie_jar);
                            }
                            if (res_opt == null) {
                                let bin_href_buf: [512]u8 = undefined;
                                const bin_href = std.fmt.bufPrint(&bin_href_buf, "{s}.bin", .{ href }) catch "";
                                if (bin_href.len > 0) {
                                    res_opt = MockFixtures.handleFixtureRequest(bin_href, "", "", &link_buf, cookie_jar);
                                }
                            }
                            if (res := res_opt) {
                                let is_utf8 = true;
                                let ui: usize = 0;
                                while (ui < res.len) {
                                    const b = res[ui];
                                    if (b < 0x80) {
                                        ui += 1;
                                    } else if (b >= 0xC2 && b <= 0xDF && ui + 1 < res.len && (res[ui + 1] & 0xC0) == 0x80) {
                                        ui += 2;
                                    } else if (b >= 0xE0 && b <= 0xEF && ui + 2 < res.len && (res[ui + 1] & 0xC0) == 0x80 && (res[ui + 2] & 0xC0) == 0x80) {
                                        ui += 3;
                                    } else if (b >= 0xF0 && b <= 0xF4 && ui + 3 < res.len && (res[ui + 1] & 0xC0) == 0x80 && (res[ui + 2] & 0xC0) == 0x80 && (res[ui + 3] & 0xC0) == 0x80) {
                                        ui += 4;
                                    } else {
                                        is_utf8 = false;
                                        break;
                                    }
                                }
                                if (is_utf8) {
                                    const copy_len = @min(res.len, css_buf.len - css_len);
                                    @memcpy(css_buf[css_len .. css_len + copy_len], res[0..copy_len]);
                                    css_len += copy_len;
                                } else {
                                    let li: usize = 0;
                                    while (li < res.len) : (li += 1) {
                                        const lb = res[li];
                                        if (lb < 0x80) {
                                            if (css_len >= css_buf.len) break;
                                            css_buf[css_len] = lb;
                                            css_len += 1;
                                        } else {
                                            const cp: u21 = switch (lb) {
                                                0xA4 => 0x20AC,
                                                0xA6 => 0x0160,
                                                0xA8 => 0x0161,
                                                0xB4 => 0x017D,
                                                0xB8 => 0x017E,
                                                0xBC => 0x0152,
                                                0xBD => 0x0153,
                                                0xBE => 0x0178,
                                                * => @as(u21, lb),
                                            };
                                            if (cp < 0x800) {
                                                if (css_len + 2 > css_buf.len) break;
                                                css_buf[css_len] = @as(u8, @intCast(0xC0 | (cp >> 6)));
                                                css_buf[css_len + 1] = @as(u8, @intCast(0x80 | (cp & 0x3F)));
                                                css_len += 2;
                                            } else {
                                                if (css_len + 3 > css_buf.len) break;
                                                css_buf[css_len] = @as(u8, @intCast(0xE0 | (cp >> 12)));
                                                css_buf[css_len + 1] = @as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)));
                                                css_buf[css_len + 2] = @as(u8, @intCast(0x80 | (cp & 0x3F)));
                                                css_len += 3;
                                            }
                                        }
                                    }
                                }
                                if (css_len < css_buf.len) {
                                    css_buf[css_len] = '\n';
                                    css_len += 1;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    if (!overflowed) return css_len;
    // Fallback linear scan for pathological >4096-deep DOM trees
    css_len = 0;
    let fb_nid: usize = 0;
    while (fb_nid < doc.nodes.items.len) : (fb_nid += 1) {
        const sn = &doc.nodes.items[fb_nid];
        if (sn.node_type != NodeType.Element) continue;
        if (!doc.isConnectedNode(@as(NodeId, @intCast(fb_nid)))) continue;
        if (directShadowRoot(doc, @as(NodeId, @intCast(fb_nid))) != NULL_NODE) continue;
        if (std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
            const media_attr = sn.getAttribute("media") ?? "";
            if (!linkMediaMatchesScreen(media_attr, vw, vh)) continue;
            if (sn.text_content.len > 0) {
                const copy_len = @min(sn.text_content.len, css_buf.len - css_len);
                @memcpy(css_buf[css_len .. css_len + copy_len], sn.text_content[0..copy_len]);
                css_len += copy_len;
            }
            let child = sn.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) : (child = doc.nodes.items[@as(usize, child)].next_sibling) {
                const scn = &doc.nodes.items[@as(usize, child)];
                if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                    const copy_len = @min(scn.text_content.len, css_buf.len - css_len);
                    @memcpy(css_buf[css_len .. css_len + copy_len], scn.text_content[0..copy_len]);
                    css_len += copy_len;
                }
            }
            if (css_len < css_buf.len) {
                css_buf[css_len] = '\n';
                css_len += 1;
            }
        }
    }
    return css_len;
}

fn appendExternalCss(buf: []u8, cur_len: usize, ext: []const u8): usize {
    if (ext.len == 0) return cur_len;
    let len = cur_len;
    if (len < buf.len) {
        buf[len] = '\n';
        len += 1;
    }
    const copy_len = @min(ext.len, buf.len - len);
    if (copy_len > 0) {
        @memcpy(buf[len .. len + copy_len], ext[0..copy_len]);
        len += copy_len;
    }
    return len;
}

fn appendAdoptedCss(buf: []u8, cur_len: usize, adopted: ([]u8)?): usize {
    if (adopted == null) return cur_len;
    const ac = adopted.?;
    if (ac.len == 0 || cur_len >= buf.len) return cur_len;
    let pos = cur_len;
    if (pos > 0 && pos < buf.len) {
        buf[pos] = '\n';
        pos += 1;
    }
    const copy_len = @min(ac.len, buf.len - pos);
    if (copy_len > 0) {
        @memcpy(buf[pos .. pos + copy_len], ac[0..copy_len]);
        pos += copy_len;
    }
    return pos;
}

@c fn js_set_adopted_css(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    if (old_ac := dom_ctx.adopted_css) {
        unsafe { std.heap.c_allocator.free(old_ac); }
        dom_ctx.adopted_css = null;
    }
    if (argc >= 1) {
        const css_slice = jsToSlice(ctx, unsafe { argv[0] });
        defer if (css_slice.len > 0) unsafe { std.heap.c_allocator.free(css_slice); }
        if (css_slice.len > 0) {
            dom_ctx.adopted_css = unsafe { std.heap.c_allocator.dupe(u8, css_slice) } catch null;
        }
    }
    dom_ctx.style_version +%= 1;
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_set_popover_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_OBJECT) {
        const nid_val = JS_GetPropertyStr(ctx, arg0, "_nid");
        const rc = JS_ToInt32(ctx, &nid_i32, nid_val);
        JS_FreeValue(ctx, nid_val);
        if (rc != 0 || nid_i32 <= 0) return jsUndefined();
    } else {
        if (JS_ToInt32(ctx, &nid_i32, arg0) != 0 || nid_i32 <= 0) return jsUndefined();
    }
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= dom_ctx.doc.nodes.items.len) return jsUndefined();

    dom_ctx.doc.nodes.items[nid_u].popover_open = jsToBool(ctx, unsafe { argv[1] });
    dom_ctx.style_version +%= 1;
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_set_overlay_transition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_OBJECT) {
        const nid_val = JS_GetPropertyStr(ctx, arg0, "_nid");
        const rc = JS_ToInt32(ctx, &nid_i32, nid_val);
        JS_FreeValue(ctx, nid_val);
        if (rc != 0 || nid_i32 <= 0) return jsUndefined();
    } else {
        if (JS_ToInt32(ctx, &nid_i32, arg0) != 0 || nid_i32 <= 0) return jsUndefined();
    }
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= dom_ctx.doc.nodes.items.len) return jsUndefined();

    dom_ctx.doc.nodes.items[nid_u].overlay_transition_in = jsToBool(ctx, unsafe { argv[1] });
    dom_ctx.doc.nodes.items[nid_u].overlay_transition_out = jsToBool(ctx, unsafe { argv[2] });
    dom_ctx.style_version +%= 1;
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_set_checked_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_OBJECT) {
        const nid_val = JS_GetPropertyStr(ctx, arg0, "_nid");
        const rc = JS_ToInt32(ctx, &nid_i32, nid_val);
        JS_FreeValue(ctx, nid_val);
        if (rc != 0 || nid_i32 <= 0) return jsUndefined();
    } else {
        if (JS_ToInt32(ctx, &nid_i32, arg0) != 0 || nid_i32 <= 0) return jsUndefined();
    }
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= dom_ctx.doc.nodes.items.len) return jsUndefined();

    dom_ctx.doc.nodes.items[nid_u].checked_state = jsToBool(ctx, unsafe { argv[1] });
    dom_ctx.style_version +%= 1;
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_capsurf_set_focused_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let target_nid: NodeId = NULL_NODE;
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        let nid_i32: i32 = 0;
        if (arg0.tag == JS_TAG_OBJECT) {
            const nid_val = JS_GetPropertyStr(ctx, arg0, "_nid");
            const rc = JS_ToInt32(ctx, &nid_i32, nid_val);
            JS_FreeValue(ctx, nid_val);
            if (rc == 0 && nid_i32 > 0) {
                const nid_u = @as(usize, @intCast(nid_i32));
                if (nid_u < dom_ctx.doc.nodes.items.len) {
                    target_nid = @as(NodeId, @intCast(nid_i32));
                }
            }
        } else if (JS_ToInt32(ctx, &nid_i32, arg0) == 0 && nid_i32 > 0) {
            const nid_u = @as(usize, @intCast(nid_i32));
            if (nid_u < dom_ctx.doc.nodes.items.len) {
                target_nid = @as(NodeId, @intCast(nid_i32));
            }
        }
    }

    dom_ctx.doc.focused_node = target_nid;
    dom_ctx.invalidateCachedStyles();
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    return jsUndefined();
}

fn ensureLayoutUpToDate(dom_ctx: *JsDomContext) {
    let anim_buf: [4096]u8 = [0; 4096];
    let anim_len: usize = 0;
    if (dom_ctx.raw_ctx != null) {
        const global_obj = JS_GetGlobalObject(dom_ctx.raw_ctx.?);
        const anim_fn = JS_GetPropertyStr(dom_ctx.raw_ctx.?, global_obj, "__capsurf_sample_active_animations");
        if (JS_IsFunction(dom_ctx.raw_ctx.?, anim_fn)) {
            let dummy_args: [1]JSValue = [jsUndefined()];
            const anim_val = JS_Call(dom_ctx.raw_ctx.?, anim_fn, global_obj, 0, unsafe { @ptrCast(&dummy_args) });
            const raw_slice = jsToSlice(dom_ctx.raw_ctx.?, anim_val);
            const copy_n = @min(raw_slice.len, anim_buf.len);
            if (copy_n > 0) {
                @memcpy(anim_buf[0..copy_n], raw_slice[0..copy_n]);
                anim_len = copy_n;
            }
            if (raw_slice.len > 0) unsafe { std.heap.c_allocator.free(raw_slice); }
            JS_FreeValue(dom_ctx.raw_ctx.?, anim_val);
        }
        JS_FreeValue(dom_ctx.raw_ctx.?, anim_fn);
        const ep_v = JS_GetPropertyStr(dom_ctx.raw_ctx.?, global_obj, "__capsurf_cssom_epoch");
        if (!jsIsUndefined(ep_v) && ep_v.tag != JS_TAG_NULL) {
            let ep_f: f64 = 0.0;
            if (JS_ToFloat64(dom_ctx.raw_ctx.?, &ep_f, ep_v) == 0 && ep_f != dom_ctx.last_cssom_epoch) {
                dom_ctx.last_cssom_epoch = ep_f;
                dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
            }
        }
        JS_FreeValue(dom_ctx.raw_ctx.?, ep_v);
        JS_FreeValue(dom_ctx.raw_ctx.?, global_obj);
    }
    const anim_slice = anim_buf[0..anim_len];
    let anim_hash: u64 = 0xcbf29ce484222325;
    for (b of anim_slice) {
        anim_hash ^= @as(u64, b);
        anim_hash = anim_hash *% 0x100000001b3;
    }
    const anim_changed = (anim_slice.len != dom_ctx.last_anim_len) || (anim_hash != dom_ctx.last_anim_hash);

    const boxes_stale = if (lt_chk := dom_ctx.layout) (lt_chk.boxes.items.len < dom_ctx.doc.nodeCount()) else false;
    if (boxes_stale) {
        dom_ctx.layout_dirty = true;
        dom_ctx.styles_dirty = true;
    }

    if (!anim_changed && !dom_ctx.layout_dirty && (dom_ctx.paint_prepares > 0 || !docHasContainerQuery(dom_ctx.doc))) return;
    const was_layout_dirty = dom_ctx.layout_dirty;
    dom_ctx.last_anim_len = anim_slice.len;
    dom_ctx.last_anim_hash = anim_hash;
    dom_ctx.layout_dirty = false;
    if (lt := dom_ctx.layout) {
        const doc = dom_ctx.doc;
        const count = @max(@as(usize, 1), doc.nodeCount());
        const vw = lt.viewport_width;
        const vh = lt.viewport_height;
        const is_print = dom_ctx.emulated_media_print;
        const dpr = dom_ctx.device_scale_factor;
        const can_reuse_sheet_fast = anim_changed
            && !was_layout_dirty
            && !dom_ctx.styles_dirty
            && (dom_ctx.cached_sheet != null)
            && (dom_ctx.cached_css_buf != null)
            && (vw == dom_ctx.cached_sheet_vw)
            && (vh == dom_ctx.cached_sheet_vh)
            && (is_print == dom_ctx.cached_sheet_print)
            && (dpr == dom_ctx.cached_sheet_dpr);
        let css_buf: ([]u8)? = null;
        let css_buf_transferred = false;
        defer if (!css_buf_transferred && css_buf != null) unsafe { std.heap.page_allocator.free(css_buf.?); }
        let css_len: usize = 0;
        let css_hash: u64 = 0;
        let sheet_hit = can_reuse_sheet_fast;
        let new_sheet_ptr: (*StyleSheet)? = null;
        let new_sheet_transferred = false;
        defer if (!new_sheet_transferred && new_sheet_ptr != null) {
            new_sheet_ptr.?.deinit();
            unsafe { std.heap.c_allocator.destroy(new_sheet_ptr.?); }
        }
        if (!sheet_hit) {
            css_buf = unsafe { std.heap.page_allocator.alloc(u8, 65536) } catch null;
            if (css_buf != null) {
                css_len = appendExternalCss(css_buf.?, 0, dom_ctx.external_css);
                if (css_len > 0 && css_len < css_buf.?.len) {
                    css_buf.?[css_len] = '\n';
                    css_len += 1;
                }
                css_len += collectDocCssInto(doc, dom_ctx.cookie_jar, css_buf.?[css_len..], @as(f64, vw), @as(f64, vh));
                css_len = appendAdoptedCss(css_buf.?, css_len, dom_ctx.adopted_css);
            }
            const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
            let h: u64 = 0xcbf29ce484222325;
            for (b of full_css) {
                h ^= @as(u64, b);
                h = h *% 0x100000001b3;
            }
            css_hash = h;
            if ((dom_ctx.cached_sheet != null)
                && (dom_ctx.cached_css_buf != null)
                && (css_len == dom_ctx.cached_sheet_css_len)
                && (css_hash == dom_ctx.cached_sheet_css_hash)
                && (vw == dom_ctx.cached_sheet_vw)
                && (vh == dom_ctx.cached_sheet_vh)
                && (is_print == dom_ctx.cached_sheet_print)
                && (dpr == dom_ctx.cached_sheet_dpr)) {
                sheet_hit = true;
            } else {
                let sp = unsafe { std.heap.c_allocator.create(StyleSheet) } catch return;
                sp.* = StyleSheet{};
                sp.dpr = dpr;
                StyleSheet.parseIntoWithMedia(sp, full_css, vw, false, is_print);
                if (vh > 0.0) {
                    sp.viewport_h = vh;
                }
                new_sheet_ptr = sp;
            }
        }
        const sheet_ptr = if (sheet_hit) dom_ctx.cached_sheet.? else new_sheet_ptr.?;

        let anim_nids: [64]u32 = [0; 64];
        let anim_orig_styles: [64][]const u8 = [""; 64];
        let anim_alloc_bufs: [64]([]u8)? = [null; 64];
        let anim_override_count: usize = 0;
        if (anim_slice.len > 0) {
            let anim_lines = std.mem.splitScalar(u8, anim_slice, '\n');
            while (line := anim_lines.next()) {
                if (line.len == 0 || anim_override_count >= 64) continue;
                if (bar_idx := std.mem.indexOfScalar(u8, line, '|')) {
                    const nid_s = line[0..bar_idx];
                    const decls_s = line[bar_idx + 1 ..];
                    const anid = std.fmt.parseInt(u32, nid_s, 10) catch 0;
                    if (anid > 0 && @as(usize, anid) < doc.nodes.items.len && decls_s.len > 0) {
                        const orig = doc.nodes.items[@as(usize, anid)].inline_style;
                        const need_len = if (orig.len > 0) orig.len + 1 + decls_s.len else decls_s.len;
                        if (maybe_buf := unsafe { std.heap.c_allocator.alloc(u8, need_len) } catch null) {
                            let buf = maybe_buf;
                            if (orig.len > 0) {
                                @memcpy(buf[0..orig.len], orig);
                                buf[orig.len] = ';';
                                @memcpy(buf[orig.len + 1 .. need_len], decls_s);
                            } else {
                                @memcpy(buf[0..need_len], decls_s);
                            }
                            anim_nids[anim_override_count] = anid;
                            anim_orig_styles[anim_override_count] = orig;
                            anim_alloc_bufs[anim_override_count] = buf;
                            anim_override_count += 1;
                            doc.nodes.items[@as(usize, anid)].inline_style = buf;
                        }
                    }
                }
            }
        }
        defer {
            let ai = anim_override_count;
            while (ai > 0) {
                ai -= 1;
                const anid = anim_nids[ai];
                if (@as(usize, anid) < doc.nodes.items.len) {
                    doc.nodes.items[@as(usize, anid)].inline_style = anim_orig_styles[ai];
                }
                if (b := anim_alloc_bufs[ai]) {
                    unsafe { std.heap.c_allocator.free(b); }
                }
            }
        }

        let styles_reused = false;
        let styles: []ComputedStyle = undefined;
        if (sheet_hit) {
            if (old_cs := dom_ctx.cached_styles) {
                if (old_cs.len == count) {
                    styles = old_cs;
                    styles_reused = true;
                }
            }
        }
        if (!styles_reused) {
            styles = unsafe { std.heap.page_allocator.alloc(ComputedStyle, count) } catch return;
        }
        Cascade.computeStyles(doc, sheet_ptr, styles, 16.0);
        applyShadowRootStyles(doc, styles, vw, vh);
        lt.computeLayout(doc, styles) catch {};
        if (sheet_ptr.container_rule_count > 0) {
            let box_w = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            let box_h = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            let prev_w = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            let prev_h = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            let sticky_sb = unsafe { std.heap.c_allocator.alloc(u8, count) } catch null;
            defer if (box_w != null) unsafe { std.heap.c_allocator.free(box_w.?); }
            defer if (box_h != null) unsafe { std.heap.c_allocator.free(box_h.?); }
            defer if (prev_w != null) unsafe { std.heap.c_allocator.free(prev_w.?); }
            defer if (prev_h != null) unsafe { std.heap.c_allocator.free(prev_h.?); }
            defer if (sticky_sb != null) unsafe { std.heap.c_allocator.free(sticky_sb.?); }
            if (box_w != null && box_h != null && prev_w != null && prev_h != null && sticky_sb != null) {
                @memset(sticky_sb.?, 0);
                let pi: usize = 0;
                while (pi < count) : (pi += 1) {
                    prev_w.?[pi] = -1.0;
                    prev_h.?[pi] = -1.0;
                }
                lt.cq_sticky_sb = sticky_sb.?;
                defer lt.cq_sticky_sb = [];

                let cq_pass: usize = 0;
                while (cq_pass < 3) : (cq_pass += 1) {
                    let converged = (cq_pass > 0);
                    let bi: usize = 0;
                    while (bi < count) : (bi += 1) {
                        const br = lt.getBoundingClientRect(@as(u32, @intCast(bi)));
                        let cw = br.width;
                        let ch = br.height;
                        if (bi < lt.boxes.items.len) {
                            const lbox = &lt.boxes.items[bi];
                            const inner_w = @max(0.0, br.width - lbox.border_left - lbox.border_right);
                            const inner_h = @max(0.0, br.height - lbox.border_top - lbox.border_bottom);
                            if (lbox.client_width >= 0.0 && lbox.client_width + 0.5 < inner_w) {
                                sticky_sb.?[bi] |= 1;
                            }
                            if (lbox.client_height >= 0.0 && lbox.client_height + 0.5 < inner_h) {
                                sticky_sb.?[bi] |= 2;
                            }
                            cw = @max(0.0, inner_w - lbox.padding_left - lbox.padding_right);
                            ch = @max(0.0, inner_h - lbox.padding_top - lbox.padding_bottom);
                        }
                        box_w.?[bi] = cw;
                        box_h.?[bi] = ch;
                        if (converged && styles[bi].container_type != .Normal) {
                            if (@abs(cw - prev_w.?[bi]) >= 0.01 || @abs(ch - prev_h.?[bi]) >= 0.01) {
                                converged = false;
                            }
                        }
                        prev_w.?[bi] = cw;
                        prev_h.?[bi] = ch;
                    }
                    if (converged) break;
                    Cascade.computeStylesWithContainers(doc, sheet_ptr, styles, box_w.?, box_h.?, 16.0);
                    lt.computeLayout(doc, styles) catch {};
                }
            }
        }
        if (sheet_hit) {
            if (!styles_reused) {
                if (old_cs := dom_ctx.cached_styles) {
                    unsafe { std.heap.page_allocator.free(old_cs); }
                }
                dom_ctx.cached_styles = styles;
            }
            if (!can_reuse_sheet_fast) {
                const ep_upd = readCssomEpochsFast(dom_ctx);
                dom_ctx.cached_sheet_mutation_seq = doc.mutation_seq;
                dom_ctx.cached_sheet_style_version = dom_ctx.style_version;
                dom_ctx.cached_sheet_sheet_epoch = ep_upd.sheet_epoch;
                dom_ctx.cached_sheet_ext_len = dom_ctx.external_css.len;
            }
        } else {
            dom_ctx.invalidateCachedStyles();
            dom_ctx.cached_styles = styles;
            if (css_buf != null) {
                dom_ctx.cached_css_buf = css_buf;
                css_buf_transferred = true;
            }
            dom_ctx.cached_sheet = new_sheet_ptr;
            new_sheet_transferred = true;
            dom_ctx.cached_sheet_css_hash = css_hash;
            dom_ctx.cached_sheet_css_len = css_len;
            dom_ctx.cached_sheet_vw = vw;
            dom_ctx.cached_sheet_vh = vh;
            dom_ctx.cached_sheet_print = is_print;
            dom_ctx.cached_sheet_dpr = dpr;
            const ep_new = readCssomEpochsFast(dom_ctx);
            dom_ctx.cached_sheet_mutation_seq = doc.mutation_seq;
            dom_ctx.cached_sheet_style_version = dom_ctx.style_version;
            dom_ctx.cached_sheet_sheet_epoch = ep_new.sheet_epoch;
            dom_ctx.cached_sheet_ext_len = dom_ctx.external_css.len;
        }
        dom_ctx.styles_dirty = false;
        dom_ctx.paint_prepares += 1;
    }
}

fn ensureComputedStylesCached(dom_ctx: *JsDomContext): ([]ComputedStyle)? {
    const need_len = dom_ctx.doc.nodes.items.len;
    if (!dom_ctx.styles_dirty) {
        if (cs := dom_ctx.cached_styles) {
            if (cs.len >= need_len && (dom_ctx.paint_prepares > 0 || !docHasContainerQuery(dom_ctx.doc))) {
                return cs;
            }
        }
    }
    if (lt := dom_ctx.layout) {
        if ((dom_ctx.layout_dirty || lt.boxes.items.len < need_len || dom_ctx.paint_prepares == 0) && docHasContainerQuery(dom_ctx.doc)) {
            ensureLayoutUpToDate(dom_ctx);
            if (cs := dom_ctx.cached_styles) {
                if (cs.len >= need_len) return cs;
            }
        }
    }
    const doc = dom_ctx.doc;
    const count = @max(@as(usize, 1), doc.nodeCount());
    let css_buf = unsafe { std.heap.page_allocator.alloc(u8, 65536) } catch return null;
    let css_buf_transferred = false;
    defer if (!css_buf_transferred) unsafe { std.heap.page_allocator.free(css_buf); }
    let vw: f32 = 1280.0;
    let vh: f32 = 720.0;
    if (lt := dom_ctx.layout) {
        vw = lt.viewport_width;
        vh = lt.viewport_height;
    }
    let css_len = appendExternalCss(css_buf, 0, dom_ctx.external_css);
    if (css_len > 0 && css_len < css_buf.len) {
        css_buf[css_len] = '\n';
        css_len += 1;
    }
    css_len += collectDocCssInto(doc, dom_ctx.cookie_jar, css_buf[css_len..], @as(f64, vw), @as(f64, vh));
    css_len = appendAdoptedCss(css_buf, css_len, dom_ctx.adopted_css);
    const full_css = css_buf[0..css_len];
    let css_hash: u64 = 0xcbf29ce484222325;
    for (b of full_css) {
        css_hash ^= @as(u64, b);
        css_hash = css_hash *% 0x100000001b3;
    }
    const is_print = dom_ctx.emulated_media_print;
    const dpr = dom_ctx.device_scale_factor;
    const sheet_hit = (dom_ctx.cached_sheet != null)
        && (dom_ctx.cached_css_buf != null)
        && (css_len == dom_ctx.cached_sheet_css_len)
        && (css_hash == dom_ctx.cached_sheet_css_hash)
        && (vw == dom_ctx.cached_sheet_vw)
        && (vh == dom_ctx.cached_sheet_vh)
        && (is_print == dom_ctx.cached_sheet_print)
        && (dpr == dom_ctx.cached_sheet_dpr);
    let new_sheet_ptr: (*StyleSheet)? = null;
    let new_sheet_transferred = false;
    defer if (!new_sheet_transferred && new_sheet_ptr != null) {
        new_sheet_ptr.?.deinit();
        unsafe { std.heap.c_allocator.destroy(new_sheet_ptr.?); }
    }
    if (!sheet_hit) {
        let sp = unsafe { std.heap.c_allocator.create(StyleSheet) } catch return null;
        sp.* = StyleSheet{};
        sp.dpr = dpr;
        StyleSheet.parseIntoWithMedia(sp, full_css, vw, false, is_print);
        new_sheet_ptr = sp;
    }
    const sheet_ptr = if (sheet_hit) dom_ctx.cached_sheet.? else new_sheet_ptr.?;
    let styles_reused = false;
    let styles: []ComputedStyle = undefined;
    if (sheet_hit) {
        if (old_cs := dom_ctx.cached_styles) {
            if (old_cs.len == count) {
                styles = old_cs;
                styles_reused = true;
            }
        }
    }
    if (!styles_reused) {
        styles = unsafe { std.heap.page_allocator.alloc(ComputedStyle, count) } catch return null;
    }
    Cascade.computeStyles(doc, sheet_ptr, styles, 16.0);
    applyShadowRootStyles(doc, styles, vw, vh);
    if (lt := dom_ctx.layout) {
        if (sheet_ptr.container_rule_count > 0) {
            let box_w = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            let box_h = unsafe { std.heap.c_allocator.alloc(f32, count) } catch null;
            defer if (box_w != null) unsafe { std.heap.c_allocator.free(box_w.?); }
            defer if (box_h != null) unsafe { std.heap.c_allocator.free(box_h.?); }
            if (box_w != null && box_h != null) {
                let bi: usize = 0;
                while (bi < count) : (bi += 1) {
                    const br = lt.getBoundingClientRect(@as(u32, @intCast(bi)));
                    let cw = br.width;
                    let ch = br.height;
                    if (bi < lt.boxes.items.len) {
                        const lbox = &lt.boxes.items[bi];
                        cw = @max(0.0, br.width - lbox.border_left - lbox.border_right - lbox.padding_left - lbox.padding_right);
                        ch = @max(0.0, br.height - lbox.border_top - lbox.border_bottom - lbox.padding_top - lbox.padding_bottom);
                    }
                    box_w.?[bi] = cw;
                    box_h.?[bi] = ch;
                }
                Cascade.computeStylesWithContainers(doc, sheet_ptr, styles, box_w.?, box_h.?, 16.0);
            }
        }
    }
    if (sheet_hit) {
        if (!styles_reused) {
            if (old_cs := dom_ctx.cached_styles) {
                unsafe { std.heap.page_allocator.free(old_cs); }
            }
            dom_ctx.cached_styles = styles;
        }
        const ep_hit = readCssomEpochsFast(dom_ctx);
        dom_ctx.cached_sheet_mutation_seq = doc.mutation_seq;
        dom_ctx.cached_sheet_style_version = dom_ctx.style_version;
        dom_ctx.cached_sheet_sheet_epoch = ep_hit.sheet_epoch;
        dom_ctx.cached_sheet_ext_len = dom_ctx.external_css.len;
    } else {
        dom_ctx.invalidateCachedStyles();
        dom_ctx.cached_styles = styles;
        dom_ctx.cached_css_buf = css_buf;
        css_buf_transferred = true;
        dom_ctx.cached_sheet = new_sheet_ptr;
        new_sheet_transferred = true;
        dom_ctx.cached_sheet_css_hash = css_hash;
        dom_ctx.cached_sheet_css_len = css_len;
        dom_ctx.cached_sheet_vw = vw;
        dom_ctx.cached_sheet_vh = vh;
        dom_ctx.cached_sheet_print = is_print;
        dom_ctx.cached_sheet_dpr = dpr;
        const ep_miss = readCssomEpochsFast(dom_ctx);
        dom_ctx.cached_sheet_mutation_seq = doc.mutation_seq;
        dom_ctx.cached_sheet_style_version = dom_ctx.style_version;
        dom_ctx.cached_sheet_sheet_epoch = ep_miss.sheet_epoch;
        dom_ctx.cached_sheet_ext_len = dom_ctx.external_css.len;
    }
    dom_ctx.styles_dirty = false;
    return styles;
}

fn selectorIsPseudoElementFast(raw_sel: []const u8): bool {
    if (std.mem.indexOfScalar(u8, raw_sel, ':') == null) return false;
    if (std.mem.indexOf(u8, raw_sel, "::") != null) return true;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            const rest = raw_sel[i + 1 ..];
            if (std.ascii.startsWithIgnoreCase(rest, "before") ||
                std.ascii.startsWithIgnoreCase(rest, "after") ||
                std.ascii.startsWithIgnoreCase(rest, "first-letter") ||
                std.ascii.startsWithIgnoreCase(rest, "first-line")) {
                return true;
            }
        }
    }
    return false;
}

fn declNeedsFullCascadeFast(name_raw: []const u8, val_raw: []const u8): bool {
    const name = std.mem.trim(u8, name_raw, " \t\r\n");
    if (name.len >= 2 && name[0] == '-' && name[1] == '-') return true;
    if (std.ascii.eqlIgnoreCase(name, "all")) return true;
    const val = std.mem.trim(u8, val_raw, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(val, "revert") ||
        std.ascii.eqlIgnoreCase(val, "revert-layer") ||
        std.ascii.eqlIgnoreCase(val, "revert-rule")) {
        return true;
    }
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (c == 'v' || c == 'V') {
            if (i + 4 <= val.len && std.ascii.eqlIgnoreCase(val[i .. i + 4], "var(")) return true;
        } else if (c == 'a' || c == 'A') {
            if (i + 5 <= val.len && std.ascii.eqlIgnoreCase(val[i .. i + 5], "attr(")) return true;
        } else if (c == 'l' || c == 'L') {
            if (i + 11 <= val.len && std.ascii.eqlIgnoreCase(val[i .. i + 11], "light-dark(")) return true;
        } else if (c == 'c' || c == 'C') {
            if (i + 3 <= val.len && (val[i + 1] == 'q' || val[i + 1] == 'Q')) {
                const c2 = val[i + 2];
                if (c2 == 'w' || c2 == 'W' || c2 == 'h' || c2 == 'H' ||
                    c2 == 'i' || c2 == 'I' || c2 == 'b' || c2 == 'B' ||
                    c2 == 'm' || c2 == 'M') {
                    return true;
                }
            }
        } else if (i > 0 && ((val[i - 1] >= '0' && val[i - 1] <= '9') || val[i - 1] == '.')) {
            if ((c == 'v' || c == 'V') && i + 2 <= val.len) {
                const c1 = val[i + 1];
                if (c1 == 'w' || c1 == 'W' || c1 == 'h' || c1 == 'H' ||
                    c1 == 'i' || c1 == 'I' || c1 == 'b' || c1 == 'B' ||
                    c1 == 'm' || c1 == 'M') {
                    return true;
                }
            } else if ((c == 's' || c == 'S' || c == 'l' || c == 'L' || c == 'd' || c == 'D') && i + 3 <= val.len) {
                const c1 = val[i + 1];
                const c2 = val[i + 2];
                if ((c1 == 'v' || c1 == 'V') && (c2 == 'w' || c2 == 'W' || c2 == 'h' || c2 == 'H' || c2 == 'i' || c2 == 'I' || c2 == 'b' || c2 == 'B' || c2 == 'm' || c2 == 'M')) {
                    return true;
                }
            } else if ((c == 'l' || c == 'L') && i + 2 <= val.len && (val[i + 1] == 'h' || val[i + 1] == 'H')) {
                return true;
            } else if ((c == 'r' || c == 'R') && i + 3 <= val.len && (val[i + 1] == 'l' || val[i + 1] == 'L') && (val[i + 2] == 'h' || val[i + 2] == 'H')) {
                return true;
            }
        }
    }
    return false;
}

@tls let g_epoch_ctx_key: usize = 0;
@tls let g_cssom_epoch_atom: u32 = 0;
@tls let g_inline_epoch_atom: u32 = 0;

struct CssomEpochs {
    cssom_epoch: f64 = 0.0,
    sheet_epoch: f64 = 0.0,
}

fn readCssomEpochsFast(dom_ctx: *const JsDomContext): CssomEpochs {
    const raw_ctx = dom_ctx.raw_ctx ?? return CssomEpochs{};
    const ck = unsafe { @intFromPtr(raw_ctx) };
    if (g_epoch_ctx_key != ck || g_cssom_epoch_atom == 0) {
        g_epoch_ctx_key = ck;
        g_cssom_epoch_atom = JS_NewAtom(raw_ctx, "__capsurf_cssom_epoch");
        g_inline_epoch_atom = JS_NewAtom(raw_ctx, "__capsurf_inlineStyleEpoch");
    }
    const global_obj = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global_obj);
    let ce: f64 = 0.0;
    let ie: f64 = 0.0;
    const ce_v = JS_GetProperty(raw_ctx, global_obj, g_cssom_epoch_atom);
    if (!jsIsUndefined(ce_v) && ce_v.tag != JS_TAG_NULL) {
        * = JS_ToFloat64(raw_ctx, &ce, ce_v);
    }
    JS_FreeValue(raw_ctx, ce_v);
    const ie_v = JS_GetProperty(raw_ctx, global_obj, g_inline_epoch_atom);
    if (!jsIsUndefined(ie_v) && ie_v.tag != JS_TAG_NULL) {
        * = JS_ToFloat64(raw_ctx, &ie, ie_v);
    }
    JS_FreeValue(raw_ctx, ie_v);
    return CssomEpochs{
        cssom_epoch: ce,
        sheet_epoch: ce - ie,
    };
}

struct AcsCacheStamp {
    dom_ctx_ptr: usize = 0,
    sheet_ptr: usize = 0,
    doc_mutation_seq: u32 = 0,
    node_count: u32 = 0,
    focused_node: NodeId = NULL_NODE,
    style_version: u64 = 0,
    cssom_epoch_bits: u64 = 0,
    sheet_hash: u64 = 0,
    sheet_len: usize = 0,
    vw_bits: u32 = 0,
    vh_bits: u32 = 0,
    dpr_bits: u32 = 0,
    flags: u8 = 0,
}

fn acsStampEq(a: AcsCacheStamp, b: AcsCacheStamp): bool {
    return a.dom_ctx_ptr == b.dom_ctx_ptr &&
        a.sheet_ptr == b.sheet_ptr &&
        a.doc_mutation_seq == b.doc_mutation_seq &&
        a.node_count == b.node_count &&
        a.focused_node == b.focused_node &&
        a.style_version == b.style_version &&
        a.cssom_epoch_bits == b.cssom_epoch_bits &&
        a.sheet_hash == b.sheet_hash &&
        a.sheet_len == b.sheet_len &&
        a.vw_bits == b.vw_bits &&
        a.vh_bits == b.vh_bits &&
        a.dpr_bits == b.dpr_bits &&
        a.flags == b.flags;
}

fn buildAcsCacheStamp(dom_ctx: *const JsDomContext, cssom_epoch: f64): AcsCacheStamp {
    let vw: f32 = 1280.0;
    let vh: f32 = 720.0;
    if (lt := dom_ctx.layout) {
        vw = lt.viewport_width;
        vh = lt.viewport_height;
    }
    let fl: u8 = 0;
    if (dom_ctx.emulated_media_print) fl |= 1;
    if (dom_ctx.doc.in_quirks_mode) fl |= 2;
    const sp_addr: usize = if (sp := dom_ctx.cached_sheet) unsafe { @intFromPtr(sp) } else 0;
    const ce_bits = @as(u64, @bitCast(cssom_epoch));
    const vw_b = @as(u32, @bitCast(vw));
    const vh_b = @as(u32, @bitCast(vh));
    const dpr_b = @as(u32, @bitCast(dom_ctx.device_scale_factor));
    return AcsCacheStamp{
        dom_ctx_ptr: unsafe { @intFromPtr(dom_ctx) },
        sheet_ptr: sp_addr,
        doc_mutation_seq: dom_ctx.doc.mutation_seq,
        node_count: @as(u32, @intCast(dom_ctx.doc.nodes.items.len)),
        focused_node: dom_ctx.doc.focused_node,
        style_version: dom_ctx.style_version,
        cssom_epoch_bits: ce_bits,
        sheet_hash: dom_ctx.cached_sheet_css_hash,
        sheet_len: dom_ctx.cached_sheet_css_len,
        vw_bits: vw_b,
        vh_bits: vh_b,
        dpr_bits: dpr_b,
        flags: fl,
    };
}

const ACS_CACHE_SIZE: usize = 16;
@tls let g_acs_valid: [ACS_CACHE_SIZE]bool = [false; ACS_CACHE_SIZE];
@tls let g_acs_nid: [ACS_CACHE_SIZE]NodeId = [NULL_NODE; ACS_CACHE_SIZE];
@tls let g_acs_stamp: [ACS_CACHE_SIZE]AcsCacheStamp = undefined;
@tls let g_acs_root_font: [ACS_CACHE_SIZE]f32 = undefined;
@tls let g_acs_style: [ACS_CACHE_SIZE]ComputedStyle = undefined;
@tls let g_acs_nc_parent: [ACS_CACHE_SIZE]ComputedStyle = undefined;
@tls let g_acs_has_nc_parent: [ACS_CACHE_SIZE]bool = [false; ACS_CACHE_SIZE];

const PROP_CACHE_SIZE: usize = 64;
struct PropCacheEntry {
    valid: bool = false,
    nid: NodeId = NULL_NODE,
    prop_hash: u64 = 0,
    prop_len: u8 = 0,
    val_len: u8 = 0,
    prop_buf: [32]u8 = [0; 32],
    val_buf: [48]u8 = [0; 48],
    stamp: AcsCacheStamp = AcsCacheStamp{},
}
@tls let g_prop_cache: [PROP_CACHE_SIZE]PropCacheEntry = [PropCacheEntry{}; PROP_CACHE_SIZE];

fn hashPropNameFast(prop: []const u8): u64 {
    let h: u64 = 0xcbf29ce484222325;
    for (b of prop) {
        h ^= @as(u64, b);
        h = h *% 0x100000001b3;
    }
    return h;
}

fn cacheAndReturnPropStr(
    ctx: *JSContext,
    can_cache: bool,
    pslot: usize,
    nid: NodeId,
    prop: []const u8,
    prop_hash: u64,
    stamp: AcsCacheStamp,
    val: []const u8,
): JSValue {
    if (can_cache && prop.len <= 32 && val.len <= 48) {
        let pe = &g_prop_cache[pslot];
        pe.valid = true;
        pe.nid = nid;
        pe.prop_hash = prop_hash;
        pe.prop_len = @as(u8, @intCast(prop.len));
        @memcpy(pe.prop_buf[0..prop.len], prop);
        pe.val_len = @as(u8, @intCast(val.len));
        @memcpy(pe.val_buf[0..val.len], val);
        pe.stamp = stamp;
    }
    return jsNewString(ctx, val);
}

fn getCachedStyleSheetFast(dom_ctx: *JsDomContext, sheet_epoch: f64): (*StyleSheet)? {
    if (dom_ctx.cached_sheet == null || dom_ctx.cached_css_buf == null) return null;
    let vw: f32 = 1280.0;
    let vh: f32 = 720.0;
    if (lt := dom_ctx.layout) {
        vw = lt.viewport_width;
        vh = lt.viewport_height;
    }
    if (vw != dom_ctx.cached_sheet_vw || vh != dom_ctx.cached_sheet_vh ||
        dom_ctx.emulated_media_print != dom_ctx.cached_sheet_print ||
        dom_ctx.device_scale_factor != dom_ctx.cached_sheet_dpr) {
        return null;
    }
    if (dom_ctx.doc.mutation_seq == dom_ctx.cached_sheet_mutation_seq &&
        dom_ctx.style_version == dom_ctx.cached_sheet_style_version &&
        sheet_epoch == dom_ctx.cached_sheet_sheet_epoch &&
        dom_ctx.external_css.len == dom_ctx.cached_sheet_ext_len) {
        return dom_ctx.cached_sheet;
    }
    let css_buf: [65536]u8 = undefined;
    let css_len = appendExternalCss(&css_buf, 0, dom_ctx.external_css);
    if (css_len > 0 && css_len < css_buf.len) {
        css_buf[css_len] = '\n';
        css_len += 1;
    }
    css_len += collectDocCssInto(dom_ctx.doc, dom_ctx.cookie_jar, css_buf[css_len..], @as(f64, vw), @as(f64, vh));
    css_len = appendAdoptedCss(&css_buf, css_len, dom_ctx.adopted_css);
    if (css_len != dom_ctx.cached_sheet_css_len) return null;
    let css_hash: u64 = 0xcbf29ce484222325;
    for (b of css_buf[0..css_len]) {
        css_hash ^= @as(u64, b);
        css_hash = css_hash *% 0x100000001b3;
    }
    if (css_hash != dom_ctx.cached_sheet_css_hash) return null;
    dom_ctx.cached_sheet_mutation_seq = dom_ctx.doc.mutation_seq;
    dom_ctx.cached_sheet_style_version = dom_ctx.style_version;
    dom_ctx.cached_sheet_sheet_epoch = sheet_epoch;
    dom_ctx.cached_sheet_ext_len = dom_ctx.external_css.len;
    return dom_ctx.cached_sheet;
}

fn computeAncestorChainStyle(
    dom_ctx: *JsDomContext,
    target_nid: NodeId,
    out_style: *ComputedStyle,
    out_non_contents_parent: *ComputedStyle,
    out_has_non_contents_parent: *bool,
): bool {
    const doc = dom_ctx.doc;
    if (doc.in_quirks_mode) return false;
    if (target_nid == NULL_NODE || @as(usize, target_nid) >= doc.nodes.items.len) return false;
    if (doc.nodes.items[@as(usize, target_nid)].node_type != NodeType.Element) return false;

    const epochs = readCssomEpochsFast(dom_ctx);
    const cur_stamp = buildAcsCacheStamp(dom_ctx, epochs.cssom_epoch);
    const sheet_ptr = getCachedStyleSheetFast(dom_ctx, epochs.sheet_epoch) ?? return false;
    if (sheet_ptr.container_rule_count > 0 ||
        sheet_ptr.property_rule_count > 0 ||
        sheet_ptr.font_face_count > 0 ||
        sheet_ptr.counter_style_count > 0) {
        return false;
    }

    const target_slot = (@as(usize, target_nid) *% 2654435761) & (ACS_CACHE_SIZE - 1);
    if (g_acs_valid[target_slot] && g_acs_nid[target_slot] == target_nid && acsStampEq(g_acs_stamp[target_slot], cur_stamp)) {
        out_style.* = g_acs_style[target_slot];
        out_non_contents_parent.* = g_acs_nc_parent[target_slot];
        out_has_non_contents_parent.* = g_acs_has_nc_parent[target_slot];
        return true;
    }

    let chain: [128]NodeId = [NULL_NODE; 128];
    let depth: usize = 0;
    let cur = target_nid;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
        if (depth >= chain.len) return false;
        const cn = &doc.nodes.items[@as(usize, cur)];
        if (cn.node_type == NodeType.Document) {
            if (std.mem.eql(u8, cn.tag_name, "#shadow-root")) return false;
            break;
        }
        if (cn.node_type != NodeType.Element) return false;
        if (cn.shadow_root != NULL_NODE) return false;
        chain[depth] = cur;
        depth += 1;
        cur = cn.parent;
    }
    if (depth == 0) return false;

    let effective_root_font_px: f32 = 16.0;
    let prev_style = ComputedStyle{};
    let has_prev = false;
    let last_nc_parent = ComputedStyle{};
    let has_nc_parent = false;

    let idx = depth;
    while (idx > 0) {
        idx -= 1;
        const anc_id = chain[idx];
        const anc_slot = (@as(usize, anc_id) *% 2654435761) & (ACS_CACHE_SIZE - 1);
        if (g_acs_valid[anc_slot] && g_acs_nid[anc_slot] == anc_id && acsStampEq(g_acs_stamp[anc_slot], cur_stamp)) {
            prev_style = g_acs_style[anc_slot];
            has_prev = true;
            effective_root_font_px = g_acs_root_font[anc_slot];
            if (idx > 0 && !prev_style.display.isContents()) {
                last_nc_parent = prev_style;
                has_nc_parent = true;
            } else {
                last_nc_parent = g_acs_nc_parent[anc_slot];
                has_nc_parent = g_acs_has_nc_parent[anc_slot];
            }
            continue;
        }
        const node = &doc.nodes.items[@as(usize, anc_id)];
        if (node.hasTag("bdi") || node.hasTag("bdo") ||
            node.hasTag("table") || node.hasTag("td") || node.hasTag("th") ||
            node.hasTag("img") || node.hasTag("iframe") || node.hasTag("object") ||
            node.hasTag("embed") || node.hasTag("video") ||
            node.hasTag("details") || node.hasTag("summary")) {
            return false;
        }
        if (node.hasAttribute("dir") || node.hasAttribute("fill") ||
            node.hasAttribute("stroke-width") || node.hasAttribute("clip")) {
            return false;
        }
        if (node.inline_style.len > 0 && std.mem.indexOf(u8, node.inline_style, "/*") != null) {
            return false;
        }

        let style = ComputedStyle{};
        const p_ptr: (*const ComputedStyle)? = if (has_prev) &prev_style else null;
        style.initForNode(node, p_ptr);

        let matched_rules: [64]usize = [0; 64];
        let matched_specs: [64]u32 = [0; 64];
        let matched_rule_cnt: usize = 0;
        let r_i: usize = 0;
        while (r_i < sheet_ptr.rule_count) : (r_i += 1) {
            const rules = sheet_ptr.rules_ptr ?? break;
            const rule = &rules[r_i];
            if (rule.scope_shadow_root != NULL_NODE) continue;
            let has_non_pseudo = false;
            let si_p: usize = 0;
            while (si_p < rule.selectors.count) : (si_p += 1) {
                if (!selectorIsPseudoElementFast(rule.selectors.selectors[si_p].raw)) {
                    has_non_pseudo = true;
                    break;
                }
            }
            if (!has_non_pseudo && rule.selectors.count > 0) continue;
            let vis_only = false;
            if (best_spec := Matcher.matchBestSpecificityWithVisited(doc, anc_id, &rule.selectors, &vis_only)) {
                if (vis_only) return false;
                if (matched_rule_cnt >= 64) return false;
                matched_rules[matched_rule_cnt] = r_i;
                matched_specs[matched_rule_cnt] = best_spec;
                matched_rule_cnt += 1;
                let cd_c: usize = 0;
                while (cd_c < rule.decl_count) : (cd_c += 1) {
                    if (declNeedsFullCascadeFast(rule.declarations[cd_c].name, rule.declarations[cd_c].value)) return false;
                }
                let ci_c: usize = 0;
                while (ci_c < rule.important_count) : (ci_c += 1) {
                    if (declNeedsFullCascadeFast(rule.important_declarations[ci_c].name, rule.important_declarations[ci_c].value)) return false;
                }
            }
        }

        const clean_inline = node.inline_style;
        if (clean_inline.len > 0) {
            let it_chk = std.mem.splitScalar(u8, clean_inline, ';');
            while (raw_decl := it_chk.next()) {
                if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                    if (declNeedsFullCascadeFast(prop.name, prop.value)) return false;
                }
            }
        }

        let source_order: u32 = 1;
        // Pass 2a: font-size, font, line-height, direction, writing-mode
        let fs_pass: u8 = 0;
        while (fs_pass < 5) : (fs_pass += 1) {
            const target_prop = if (fs_pass == 0) "font-size" else if (fs_pass == 1) "font" else if (fs_pass == 2) "line-height" else if (fs_pass == 3) "direction" else "writing-mode";
            let fs_order: u32 = source_order;
            let fs_mr_i: usize = 0;
            while (fs_mr_i < matched_rule_cnt) : (fs_mr_i += 1) {
                const rules = sheet_ptr.rules_ptr ?? break;
                const rule = &rules[matched_rules[fs_mr_i]];
                const best_spec = matched_specs[fs_mr_i];
                let d_i: usize = 0;
                while (d_i < rule.decl_count) : (d_i += 1) {
                    const w = Cascade.packWeightLayered(false, false, rule.layer_order, best_spec, fs_order);
                    fs_order += 1;
                    const dname = std.mem.trim(u8, rule.declarations[d_i].name, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(dname, target_prop)) {
                        style.applyProperty(&rule.declarations[d_i], w, effective_root_font_px);
                    }
                }
                let imp_i: usize = 0;
                while (imp_i < rule.important_count) : (imp_i += 1) {
                    const w = Cascade.packWeightLayered(true, false, rule.layer_order, best_spec, fs_order);
                    fs_order += 1;
                    const iname = std.mem.trim(u8, rule.important_declarations[imp_i].name, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(iname, target_prop)) {
                        style.applyProperty(&rule.important_declarations[imp_i], w, effective_root_font_px);
                    }
                }
            }
            if (clean_inline.len > 0) {
                let it_fs = std.mem.splitScalar(u8, clean_inline, ';');
                while (raw_decl := it_fs.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const w = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, fs_order);
                        fs_order += 1;
                        const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(pname, target_prop)) {
                            style.applyProperty(&prop, w, effective_root_font_px);
                        }
                    }
                }
            }
        }

        // Pass 2b: regular declarations
        let mr_i: usize = 0;
        while (mr_i < matched_rule_cnt) : (mr_i += 1) {
            const rules = sheet_ptr.rules_ptr ?? break;
            const rule = &rules[matched_rules[mr_i]];
            const best_spec = matched_specs[mr_i];
            let d_i: usize = 0;
            while (d_i < rule.decl_count) : (d_i += 1) {
                const w = Cascade.packWeightLayered(false, false, rule.layer_order, best_spec, source_order);
                source_order += 1;
                const dname = std.mem.trim(u8, rule.declarations[d_i].name, " \t\r\n");
                if (!std.ascii.eqlIgnoreCase(dname, "font-size") &&
                    !std.ascii.eqlIgnoreCase(dname, "font") &&
                    !std.ascii.eqlIgnoreCase(dname, "line-height")) {
                    style.applyProperty(&rule.declarations[d_i], w, effective_root_font_px);
                }
            }
            let imp_i: usize = 0;
            while (imp_i < rule.important_count) : (imp_i += 1) {
                const w = Cascade.packWeightLayered(true, false, rule.layer_order, best_spec, source_order);
                source_order += 1;
                const iname = std.mem.trim(u8, rule.important_declarations[imp_i].name, " \t\r\n");
                if (!std.ascii.eqlIgnoreCase(iname, "font-size") &&
                    !std.ascii.eqlIgnoreCase(iname, "font") &&
                    !std.ascii.eqlIgnoreCase(iname, "line-height")) {
                    style.applyProperty(&rule.important_declarations[imp_i], w, effective_root_font_px);
                }
            }
        }
        if (clean_inline.len > 0) {
            let it = std.mem.splitScalar(u8, clean_inline, ';');
            while (raw_decl := it.next()) {
                if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                    const w = Cascade.packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, source_order);
                    source_order += 1;
                    const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                    if (!std.ascii.eqlIgnoreCase(pname, "font-size") &&
                        !std.ascii.eqlIgnoreCase(pname, "font") &&
                        !std.ascii.eqlIgnoreCase(pname, "line-height")) {
                        style.applyProperty(&prop, w, effective_root_font_px);
                    }
                }
            }
        }

        // Bail to full cascade on rare post-processing edge cases
        if (style.weights[PROP_FONT_SIZE] == 0 && style.weights[PROP_FONT_FAMILY] > 0 && style.font_size_px == 16.0 && style.isPrimaryGenericMonospace()) return false;
        if (style.has_own_tab_size_lpa || style.has_own_border_spacing_lpa || style.has_own_word_spacing_lpa) return false;
        if (style.has_bg_light_dark || style.has_color_light_dark ||
            style.has_border_top_light_dark || style.has_border_right_light_dark ||
            style.has_border_bottom_light_dark || style.has_border_left_light_dark) return false;
        if (style.color_scheme.isDarkUsed()) return false;
        if (style.display.isWebkitBox()) return false;
        if (style.parent_zoom * style.zoom != 1.0) return false;
        if (style.animation_name_len > 0) return false;
        if (anc_id == doc.root_element && style.display.isContents()) {
            style.display = Display.block();
        }
        style.finalizeBorders();
        if (anc_id == doc.root_element) {
            if (style.overflow_x == OverflowMode.Scroll || style.overflow_y == OverflowMode.Scroll || style.scrollbar_gutter_stable) {
                return false;
            }
            if (std.math.isFinite(style.font_size_px) && style.font_size_px > 0.0) {
                effective_root_font_px = style.font_size_px;
            }
        }

        g_acs_valid[anc_slot] = true;
        g_acs_nid[anc_slot] = anc_id;
        g_acs_stamp[anc_slot] = cur_stamp;
        g_acs_root_font[anc_slot] = effective_root_font_px;
        g_acs_style[anc_slot] = style;
        g_acs_nc_parent[anc_slot] = last_nc_parent;
        g_acs_has_nc_parent[anc_slot] = has_nc_parent;

        if (idx > 0) {
            if (!style.display.isContents()) {
                last_nc_parent = style;
                has_nc_parent = true;
            }
        }
        prev_style = style;
        has_prev = true;
    }

    out_style.* = prev_style;
    out_non_contents_parent.* = last_nc_parent;
    out_has_non_contents_parent.* = has_nc_parent;
    return true;
}

fn formatCssPxVal(out_buf: []u8, px_in: f32): []const u8 {
    const n = @as(f64, px_in);
    if (std.math.isNan(n) || std.math.isInf(n) || @abs(n) < 1.0e-9) return "0px";
    const scaled = @round(n * 10000.0) / 10000.0;
    if (@abs(scaled) < 1.0e-9) return "0px";
    const s = std.fmt.bufPrint(out_buf, "{d:.4}", .{scaled}) catch return "0px";
    let end = s.len;
    if (std.mem.indexOfScalar(u8, s, '.') != null) {
        while (end > 0 && s[end - 1] == '0') {
            end -= 1;
        }
        if (end > 0 && s[end - 1] == '.') {
            end -= 1;
        }
    }
    if (std.mem.eql(u8, s[0..end], "-0")) return "0px";
    if (end + 2 <= out_buf.len) {
        out_buf[end] = 'p';
        out_buf[end + 1] = 'x';
        return out_buf[0 .. end + 2];
    }
    return "0px";
}

fn formatCssNumVal(out_buf: []u8, val_in: f32): []const u8 {
    let v = val_in;
    if (std.math.isNan(v) || std.math.isInf(v)) return "0";
    if (@abs(v) < 0.00005) v = 0.0;
    const rounded = @round(v);
    if (@abs(v - rounded) < 0.0005) {
        const iv = @as(i32, @intFromFloat(rounded));
        return std.fmt.bufPrint(out_buf, "{d}", .{iv}) catch "0";
    }
    const s = std.fmt.bufPrint(out_buf, "{d:.4}", .{v}) catch return "0";
    let end = s.len;
    while (end > 0 && s[end - 1] == '0') {
        end -= 1;
    }
    if (end > 0 && s[end - 1] == '.') {
        end -= 1;
    }
    return s[0..end];
}

fn formatCssLengthOrAuto(out_buf: []u8, len: *const LengthPercentageOrAuto, parent_px: f32, font_px: f32, vw: f32, vh: f32): []const u8 {
    if (len.is_auto) return "auto";
    if (len.is_none) return "none";
    if (len.intrinsic != IntrinsicSizeKeyword.None) {
        if (len.intrinsic == IntrinsicSizeKeyword.MinContent) return "min-content";
        if (len.intrinsic == IntrinsicSizeKeyword.MaxContent) return "max-content";
        if (len.intrinsic == IntrinsicSizeKeyword.FitContent) return "fit-content";
        if (len.intrinsic == IntrinsicSizeKeyword.Stretch) return "stretch";
        if (len.intrinsic == IntrinsicSizeKeyword.Content) return "content";
        return "auto";
    }
    if (len.is_calc) {
        if (std.mem.indexOfScalar(u8, len.calc_expr, '%') != null) {
            return len.calc_expr;
        }
    }
    if (!len.is_calc && len.length.unit == CssUnit.Percent) {
        const pct: f32 = @floatCast(len.length.value);
        const num_s = formatCssNumVal(out_buf, pct);
        if (num_s.len + 1 <= out_buf.len) {
            out_buf[num_s.len] = '%';
            return out_buf[0 .. num_s.len + 1];
        }
        return "0%";
    }
    const px = len.resolvePx(parent_px, font_px, 16.0, vw, vh);
    return formatCssPxVal(out_buf, px);
}

fn formatUsedGridTracks(out_buf: []u8, vals: [16]f32, count: u8): ([]const u8)? {
    if (count == 0) return null;
    const eff_cnt: usize = @min(@as(usize, count), 16);
    let pos: usize = 0;
    let tmp_buf: [64]u8 = undefined;
    let i: usize = 0;
    while (i < eff_cnt) : (i += 1) {
        if (i > 0) {
            if (pos + 1 >= out_buf.len) return null;
            out_buf[pos] = ' ';
            pos += 1;
        }
        const s = formatCssPxVal(&tmp_buf, vals[i]);
        if (pos + s.len > out_buf.len) return null;
        @memcpy(out_buf[pos .. pos + s.len], s);
        pos += s.len;
    }
    return out_buf[0..pos];
}

fn formatGridTemplateTracks(
    out_buf: []u8,
    tracks: []const LengthPercentageOrAuto,
    track_count: u32,
    container_sz: f32,
    gap: f32,
    font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
): ([]const u8)? {
    if (track_count == 0) return null;
    const eff_cnt: usize = @min(@as(usize, track_count), 16);
    if (eff_cnt == 0) return null;

    let sizes: [16]f32 = [0.0; 16];
    let fixed_sum: f32 = 0.0;
    let flex_count: u32 = 0;
    let i: usize = 0;
    while (i < eff_cnt) : (i += 1) {
        const tr = tracks[i];
        if (tr.is_none) return null;
        if (!tr.is_auto && !tr.isIntrinsic()) {
            const px = tr.resolvePx(container_sz, font_px, root_font_px, vw, vh);
            sizes[i] = if (px >= 0.0) px else 0.0;
            fixed_sum += sizes[i];
        } else {
            flex_count += 1;
        }
    }

    if (flex_count > 0) {
        const total_gaps = if (eff_cnt > 1) @as(f32, @floatFromInt(eff_cnt - 1)) * gap else 0.0;
        const rem = if (container_sz > fixed_sum + total_gaps) (container_sz - fixed_sum - total_gaps) else 0.0;
        const flex_sz = rem / @as(f32, @floatFromInt(flex_count));
        i = 0;
        while (i < eff_cnt) : (i += 1) {
            const tr = tracks[i];
            if (tr.is_auto || tr.isIntrinsic()) {
                sizes[i] = flex_sz;
            }
        }
    }

    let pos: usize = 0;
    let tmp_buf: [64]u8 = undefined;
    i = 0;
    while (i < eff_cnt) : (i += 1) {
        if (i > 0) {
            if (pos + 1 >= out_buf.len) return null;
            out_buf[pos] = ' ';
            pos += 1;
        }
        const s = formatCssPxVal(&tmp_buf, sizes[i]);
        if (pos + s.len > out_buf.len) return null;
        @memcpy(out_buf[pos .. pos + s.len], s);
        pos += s.len;
    }
    return out_buf[0..pos];
}

fn formatCssColorVal(out_buf: []u8, c: CssColor): []const u8 {
    if (c.a == 255) {
        return std.fmt.bufPrint(out_buf, "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) catch "rgb(0, 0, 0)";
    }
    if (c.a == 0) {
        return std.fmt.bufPrint(out_buf, "rgba({d}, {d}, {d}, 0)", .{ c.r, c.g, c.b }) catch "rgba(0, 0, 0, 0)";
    }
    const alpha: f32 = @as(f32, @floatFromInt(c.a)) / 255.0;
    let a_buf: [24]u8 = undefined;
    const a_str = formatCssNumVal(&a_buf, alpha);
    return std.fmt.bufPrint(out_buf, "rgba({d}, {d}, {d}, {s})", .{ c.r, c.g, c.b, a_str }) catch "rgba(0, 0, 0, 0)";
}

fn formatDisplayVal(st: *const ComputedStyle): []const u8 {
    if (st.display.is_keyword) {
        if (st.display.keyword == DisplayKeyword.Contents) return "contents";
        return "none";
    }
    if (st.display.pair.is_list_item) return "list-item";
    const ins = st.display.pair.inside;
    if (st.display.pair.outside == DisplayOutside.Inline) {
        if (ins == DisplayInside.Flow) return "inline";
        if (ins == DisplayInside.FlowRoot) return "inline-block";
        if (ins == DisplayInside.Flex) return "inline-flex";
        if (ins == DisplayInside.Grid) return "inline-grid";
        if (ins == DisplayInside.Table) return "inline-table";
        if (ins == DisplayInside.WebkitBox) return "-webkit-inline-box";
    }
    if (ins == DisplayInside.Flow) return "block";
    if (ins == DisplayInside.FlowRoot) return "flow-root";
    if (ins == DisplayInside.Flex) return "flex";
    if (ins == DisplayInside.Grid) return "grid";
    if (ins == DisplayInside.Table) return "table";
    if (ins == DisplayInside.TableRowGroup) return "table-row-group";
    if (ins == DisplayInside.TableHeaderGroup) return "table-header-group";
    if (ins == DisplayInside.TableFooterGroup) return "table-footer-group";
    if (ins == DisplayInside.TableRow) return "table-row";
    if (ins == DisplayInside.TableCell) return "table-cell";
    if (ins == DisplayInside.TableCaption) return "table-caption";
    if (ins == DisplayInside.TableColumn) return "table-column";
    if (ins == DisplayInside.TableColumnGroup) return "table-column-group";
    if (ins == DisplayInside.WebkitBox) return "-webkit-box";
    return "block";
}

fn formatOverflowVal(m: OverflowMode): []const u8 {
    if (m == OverflowMode.Clip) return "clip";
    if (m == OverflowMode.Hidden) return "hidden";
    if (m == OverflowMode.Scroll) return "scroll";
    if (m == OverflowMode.Auto) return "auto";
    return "visible";
}

fn normalizePropToKebab(raw: []const u8, out_buf: []u8): []const u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return "";
    let out_len: usize = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (ch >= 'A' && ch <= 'Z') {
            if (i > 0 && out_len < out_buf.len) {
                out_buf[out_len] = '-';
                out_len += 1;
            }
            if (out_len < out_buf.len) {
                out_buf[out_len] = ch + 32;
                out_len += 1;
            }
        } else {
            if (out_len < out_buf.len) {
                out_buf[out_len] = ch;
                out_len += 1;
            }
        }
    }
    return out_buf[0..out_len];
}

fn isReplacedElementTag(tag_name: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag_name, "img") ||
        std.ascii.eqlIgnoreCase(tag_name, "svg") ||
        std.ascii.eqlIgnoreCase(tag_name, "video") ||
        std.ascii.eqlIgnoreCase(tag_name, "canvas") ||
        std.ascii.eqlIgnoreCase(tag_name, "iframe") ||
        std.ascii.eqlIgnoreCase(tag_name, "embed") ||
        std.ascii.eqlIgnoreCase(tag_name, "object") ||
        std.ascii.eqlIgnoreCase(tag_name, "input") ||
        std.ascii.eqlIgnoreCase(tag_name, "textarea") ||
        std.ascii.eqlIgnoreCase(tag_name, "select") ||
        std.ascii.eqlIgnoreCase(tag_name, "button") ||
        std.ascii.eqlIgnoreCase(tag_name, "meter") ||
        std.ascii.eqlIgnoreCase(tag_name, "progress") ||
        std.ascii.eqlIgnoreCase(tag_name, "audio");
}

fn isFlexOrGridItem(doc: *const Document, styles: []const ComputedStyle, nid_u: usize, st: *const ComputedStyle): bool {
    if (st.position == CssPosition.Absolute || st.position == CssPosition.Fixed) return false;
    let cur = doc.nodes.items[nid_u].parent;
    while (cur != NULL_NODE) {
        const p_u = @as(usize, cur);
        if (p_u >= styles.len) break;
        const pst = &styles[p_u];
        if (pst.display.is_keyword && pst.display.keyword == DisplayKeyword.Contents) {
            cur = doc.nodes.items[p_u].parent;
            continue;
        }
        return !pst.display.is_keyword &&
            (pst.display.pair.inside == DisplayInside.Flex || pst.display.pair.inside == DisplayInside.Grid);
    }
    return false;
}

@c fn js_capsurf_has_native_transform_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsBool(false);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const el_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
    if (el_ptr == null) return jsBool(false);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(el_ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE) return jsBool(false);
    let single_st = ComputedStyle{};
    let single_p = ComputedStyle{};
    let single_has_p = false;
    let cs: *const ComputedStyle = &single_st;
    const has_clean_full = !dom_ctx.styles_dirty && dom_ctx.cached_styles != null && nid_u < dom_ctx.cached_styles.?.len;
    if (has_clean_full) {
        cs = &dom_ctx.cached_styles.?[nid_u];
    } else if (!computeAncestorChainStyle(dom_ctx, el.node_id, &single_st, &single_p, &single_has_p)) {
        const styles_opt = ensureComputedStylesCached(dom_ctx);
        if (styles_opt == null) return jsBool(false);
        const styles = styles_opt.?;
        if (nid_u >= styles.len) return jsBool(false);
        cs = &styles[nid_u];
    }
    const has_tx = !cs.transform_tx.is_auto && !cs.transform_tx.is_none &&
        (cs.transform_tx.length.value != 0.0 || cs.transform_tx.is_calc || cs.transform_tx.has_anim_mix);
    const has_ty = !cs.transform_ty.is_auto && !cs.transform_ty.is_none &&
        (cs.transform_ty.length.value != 0.0 || cs.transform_ty.is_calc || cs.transform_ty.has_anim_mix);
    return jsBool(has_tx || has_ty);
}

fn isNativeComputedProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "display") ||
        std.mem.eql(u8, prop, "position") ||
        std.mem.eql(u8, prop, "box-sizing") ||
        std.mem.eql(u8, prop, "visibility") ||
        std.mem.eql(u8, prop, "overflow-x") ||
        std.mem.eql(u8, prop, "overflow-y") ||
        std.mem.eql(u8, prop, "overflow-inline") ||
        std.mem.eql(u8, prop, "overflow-block") ||
        std.mem.eql(u8, prop, "z-index") ||
        std.mem.eql(u8, prop, "float") ||
        std.mem.eql(u8, prop, "clear") ||
        std.mem.eql(u8, prop, "width") ||
        std.mem.eql(u8, prop, "height") ||
        std.mem.eql(u8, prop, "min-width") ||
        std.mem.eql(u8, prop, "max-width") ||
        std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "max-height") ||
        std.mem.eql(u8, prop, "margin-top") ||
        std.mem.eql(u8, prop, "margin-right") ||
        std.mem.eql(u8, prop, "margin-bottom") ||
        std.mem.eql(u8, prop, "margin-left") ||
        std.mem.eql(u8, prop, "padding-top") ||
        std.mem.eql(u8, prop, "padding-right") ||
        std.mem.eql(u8, prop, "padding-bottom") ||
        std.mem.eql(u8, prop, "padding-left") ||
        std.mem.eql(u8, prop, "border-top-width") ||
        std.mem.eql(u8, prop, "border-right-width") ||
        std.mem.eql(u8, prop, "border-bottom-width") ||
        std.mem.eql(u8, prop, "border-left-width") ||
        std.mem.eql(u8, prop, "flex-direction") ||
        std.mem.eql(u8, prop, "flex-wrap") ||
        std.mem.eql(u8, prop, "align-content") ||
        std.mem.eql(u8, prop, "align-items") ||
        std.mem.eql(u8, prop, "align-self") ||
        std.mem.eql(u8, prop, "justify-content") ||
        std.mem.eql(u8, prop, "justify-items") ||
        std.mem.eql(u8, prop, "justify-self") ||
        std.mem.eql(u8, prop, "flex-grow") ||
        std.mem.eql(u8, prop, "flex-shrink") ||
        std.mem.eql(u8, prop, "font-size") ||
        std.mem.eql(u8, prop, "font-weight") ||
        std.mem.eql(u8, prop, "line-height") ||
        std.mem.eql(u8, prop, "white-space") ||
        std.mem.eql(u8, prop, "direction") ||
        std.mem.eql(u8, prop, "overflow-wrap") ||
        std.mem.eql(u8, prop, "word-wrap") ||
        std.mem.eql(u8, prop, "text-transform") ||
        std.mem.eql(u8, prop, "writing-mode") ||
        std.mem.eql(u8, prop, "opacity") ||
        std.mem.eql(u8, prop, "pointer-events") ||
        std.mem.eql(u8, prop, "table-layout") ||
        std.mem.eql(u8, prop, "border-collapse") ||
        std.mem.eql(u8, prop, "container-type") ||
        std.mem.eql(u8, prop, "container-name") ||
        std.mem.eql(u8, prop, "color") ||
        std.mem.eql(u8, prop, "background-color") ||
        std.mem.eql(u8, prop, "border-color") ||
        std.mem.eql(u8, prop, "border-top-color") ||
        std.mem.eql(u8, prop, "border-right-color") ||
        std.mem.eql(u8, prop, "border-bottom-color") ||
        std.mem.eql(u8, prop, "border-left-color") ||
        std.mem.eql(u8, prop, "grid-template-columns") ||
        std.mem.eql(u8, prop, "grid-template-rows");
}

fn isLayoutBoxComputedProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "width") ||
        std.mem.eql(u8, prop, "height") ||
        std.mem.eql(u8, prop, "margin-top") ||
        std.mem.eql(u8, prop, "margin-right") ||
        std.mem.eql(u8, prop, "margin-bottom") ||
        std.mem.eql(u8, prop, "margin-left") ||
        std.mem.eql(u8, prop, "padding-top") ||
        std.mem.eql(u8, prop, "padding-right") ||
        std.mem.eql(u8, prop, "padding-bottom") ||
        std.mem.eql(u8, prop, "padding-left") ||
        std.mem.eql(u8, prop, "border-top-width") ||
        std.mem.eql(u8, prop, "border-right-width") ||
        std.mem.eql(u8, prop, "border-bottom-width") ||
        std.mem.eql(u8, prop, "border-left-width") ||
        std.mem.eql(u8, prop, "grid-template-columns") ||
        std.mem.eql(u8, prop, "grid-template-rows");
}

@c fn js_get_computed_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    if (JS_ToInt32(ctx, &nid_i32, unsafe { argv[0] }) != 0 || nid_i32 <= 0) return jsNull();
    const prop_slice = jsToSlice(ctx, unsafe { argv[1] });
    defer if (prop_slice.len > 0) unsafe { std.heap.c_allocator.free(prop_slice); }
    if (prop_slice.len == 0 || prop_slice.len > 60) return jsNull();
    if (prop_slice.len >= 2 && prop_slice[0] == '-' && prop_slice[1] == '-') return jsNull();

    const doc = dom_ctx.doc;
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= doc.nodes.items.len) return jsNull();

    let prop_buf: [64]u8 = undefined;
    const prop = normalizePropToKebab(prop_slice, &prop_buf);
    if (prop.len == 0) return jsNull();
    if (!isNativeComputedProp(prop)) return jsNull();

    let single_style = ComputedStyle{};
    let single_parent_style = ComputedStyle{};
    let single_has_parent = false;
    let use_single_style = false;

    const is_layout_prop = isLayoutBoxComputedProp(prop);
    const nid_val = @as(NodeId, @intCast(nid_u));
    const can_prop_cache = !is_layout_prop && prop.len <= 32;
    let prop_hash: u64 = 0;
    let pslot: usize = 0;
    let prop_epochs = CssomEpochs{};
    let prop_stamp = AcsCacheStamp{};
    if (can_prop_cache) {
        prop_hash = hashPropNameFast(prop);
        pslot = ((nid_u *% 2654435761) ^ @as(usize, @truncate(prop_hash))) & (PROP_CACHE_SIZE - 1);
        prop_epochs = readCssomEpochsFast(dom_ctx);
        prop_stamp = buildAcsCacheStamp(dom_ctx, prop_epochs.cssom_epoch);
        const pe = &g_prop_cache[pslot];
        if (pe.valid && pe.nid == nid_val && pe.prop_hash == prop_hash &&
            @as(usize, pe.prop_len) == prop.len &&
            std.mem.eql(u8, pe.prop_buf[0..@as(usize, pe.prop_len)], prop) &&
            acsStampEq(pe.stamp, prop_stamp)) {
            return jsNewString(ctx, pe.val_buf[0..@as(usize, pe.val_len)]);
        }
    }
    if (!is_layout_prop || dom_ctx.layout == null) {
        const has_clean_full = !dom_ctx.styles_dirty &&
            dom_ctx.cached_styles != null &&
            nid_u < dom_ctx.cached_styles.?.len &&
            (dom_ctx.paint_prepares > 0 || !docHasContainerQuery(doc));
        if (!has_clean_full) {
            if (computeAncestorChainStyle(dom_ctx, @as(NodeId, @intCast(nid_u)), &single_style, &single_parent_style, &single_has_parent)) {
                use_single_style = true;
            }
        }
    } else if (dom_ctx.layout_dirty && dom_ctx.last_anim_len == 0 &&
        (std.mem.eql(u8, prop, "width") || std.mem.eql(u8, prop, "height"))) {
        if (computeAncestorChainStyle(dom_ctx, @as(NodeId, @intCast(nid_u)), &single_style, &single_parent_style, &single_has_parent)) {
            const is_normal_block = !single_style.display.is_keyword &&
                single_style.display.pair.outside == DisplayOutside.Block &&
                single_style.display.pair.inside == DisplayInside.Flow &&
                single_style.box_sizing == BoxSizing.ContentBox &&
                single_style.writing_mode == WritingMode.HorizontalTb &&
                single_style.aspect_ratio == 0.0 &&
                !isReplacedElementTag(doc.nodes.items[nid_u].tag_name);
            const parent_normal_block = single_has_parent &&
                !single_parent_style.display.is_keyword &&
                single_parent_style.display.pair.outside == DisplayOutside.Block &&
                single_parent_style.display.pair.inside == DisplayInside.Flow;
            if (is_normal_block && parent_normal_block) {
                if (std.mem.eql(u8, prop, "height") &&
                    !single_style.height.is_auto && !single_style.height.is_none &&
                    !single_style.height.is_calc && !single_style.height.has_anim_mix &&
                    single_style.height.length.unit == CssUnit.Px &&
                    single_style.height.length.value >= 0.0 &&
                    single_style.min_height.is_auto && single_style.max_height.is_none) {
                    let out_buf_fast: [128]u8 = undefined;
                    const h_px: f32 = @floatCast(single_style.height.length.value);
                    return jsNewString(ctx, formatCssPxVal(&out_buf_fast, h_px));
                }
                if (std.mem.eql(u8, prop, "width") &&
                    !single_style.width.is_auto && !single_style.width.is_none &&
                    !single_style.width.is_calc && !single_style.width.has_anim_mix &&
                    single_style.width.length.unit == CssUnit.Px &&
                    single_style.width.length.value >= 0.0 &&
                    single_style.min_width.is_auto && single_style.max_width.is_none) {
                    let out_buf_fast: [128]u8 = undefined;
                    const w_px: f32 = @floatCast(single_style.width.length.value);
                    return jsNewString(ctx, formatCssPxVal(&out_buf_fast, w_px));
                }
            }
        }
    }

    let empty_styles_arr: [0]ComputedStyle = [];
    let styles: []ComputedStyle = empty_styles_arr[0..0];
    let st: *const ComputedStyle = &single_style;
    if (!use_single_style) {
        if (is_layout_prop) {
            ensureLayoutUpToDate(dom_ctx);
        }
        const styles_opt = ensureComputedStylesCached(dom_ctx);
        if (styles_opt == null) return jsNull();
        styles = styles_opt.?;
        if (nid_u >= styles.len) return jsNull();
        st = &styles[nid_u];
    }
    if (st.has_all_shorthand) return jsNull();
    if (can_prop_cache && !use_single_style) {
        prop_stamp = buildAcsCacheStamp(dom_ctx, prop_epochs.cssom_epoch);
    }
    let vw: f32 = 1280.0;
    let vh: f32 = 720.0;
    let has_box: bool = false;
    let box_val = LayoutBox{};
    if (lt := dom_ctx.layout) {
        vw = lt.viewport_width;
        vh = lt.viewport_height;
        if (nid_u < lt.boxes.items.len && !lt.boxes.items[nid_u].no_box) {
            has_box = true;
            box_val = lt.boxes.items[nid_u];
        }
    }

    let out_buf: [128]u8 = undefined;

    // Layout & positioning
    if (std.mem.eql(u8, prop, "display")) {
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, formatDisplayVal(st));
    }
    if (std.mem.eql(u8, prop, "position")) {
        const pos_s = if (st.position == CssPosition.Relative) "relative"
            else if (st.position == CssPosition.Absolute) "absolute"
            else if (st.position == CssPosition.Fixed) "fixed"
            else if (st.position == CssPosition.Sticky) "sticky"
            else "static";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, pos_s);
    }
    if (std.mem.eql(u8, prop, "box-sizing")) {
        const bs_s = if (st.box_sizing == BoxSizing.BorderBox) "border-box" else "content-box";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, bs_s);
    }
    if (std.mem.eql(u8, prop, "visibility")) {
        const vis_s = if (st.visibility == Visibility.Hidden) "hidden"
            else if (st.visibility == Visibility.Collapse) "collapse"
            else "visible";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, vis_s);
    }
    if (std.mem.eql(u8, prop, "overflow-x")) {
        if (st.overflow_logical_needs_js) return jsNull();
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, formatOverflowVal(st.resolvedOverflowX()));
    }
    if (std.mem.eql(u8, prop, "overflow-y")) {
        if (st.overflow_logical_needs_js) return jsNull();
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, formatOverflowVal(st.resolvedOverflowY()));
    }
    if (std.mem.eql(u8, prop, "overflow-inline")) {
        if (st.overflow_logical_needs_js) return jsNull();
        const m = if (st.writing_mode.isVertical()) st.resolvedOverflowY() else st.resolvedOverflowX();
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, formatOverflowVal(m));
    }
    if (std.mem.eql(u8, prop, "overflow-block")) {
        if (st.overflow_logical_needs_js) return jsNull();
        const m = if (st.writing_mode.isVertical()) st.resolvedOverflowX() else st.resolvedOverflowY();
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, formatOverflowVal(m));
    }
    if (std.mem.eql(u8, prop, "z-index")) {
        if (st.z_index_needs_js) return jsNull();
        if (!st.has_z_index) return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, "auto");
        const s = std.fmt.bufPrint(&out_buf, "{d}", .{st.z_index}) catch return jsNull();
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, s);
    }
    if (std.mem.eql(u8, prop, "float")) {
        const fl_s = if (st.float_mode == FloatMode.Left) "left"
            else if (st.float_mode == FloatMode.Right) "right"
            else "none";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, fl_s);
    }
    if (std.mem.eql(u8, prop, "clear")) {
        const cl_s = if (st.clear_mode == ClearMode.Left) "left"
            else if (st.clear_mode == ClearMode.Right) "right"
            else if (st.clear_mode == ClearMode.Both) "both"
            else "none";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, cl_s);
    }

    // Box dimensions
    const is_inline_flow = !st.display.is_keyword &&
        st.display.pair.outside == DisplayOutside.Inline &&
        st.display.pair.inside == DisplayInside.Flow;
    const is_out_of_flow = st.position == CssPosition.Absolute || st.position == CssPosition.Fixed;
    const is_non_replaced_inline = is_inline_flow &&
        st.float_mode == FloatMode.None &&
        !is_out_of_flow &&
        !isReplacedElementTag(doc.nodes.items[nid_u].tag_name);
    const is_table_internal = !st.display.is_keyword && (
        st.display.pair.inside == DisplayInside.TableRow ||
        st.display.pair.inside == DisplayInside.TableRowGroup ||
        st.display.pair.inside == DisplayInside.TableHeaderGroup ||
        st.display.pair.inside == DisplayInside.TableFooterGroup ||
        st.display.pair.inside == DisplayInside.TableColumn ||
        st.display.pair.inside == DisplayInside.TableColumnGroup ||
        st.display.pair.inside == DisplayInside.TableCell
    );

    if (std.mem.eql(u8, prop, "width")) {
        if (has_box && !is_non_replaced_inline) {
            const w = if (st.box_sizing == BoxSizing.BorderBox) box_val.rect.width else box_val.content_width;
            return jsNewString(ctx, formatCssPxVal(&out_buf, w));
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "height")) {
        if (has_box && !is_non_replaced_inline) {
            const h = if (st.box_sizing == BoxSizing.BorderBox) box_val.rect.height else box_val.content_height;
            return jsNewString(ctx, formatCssPxVal(&out_buf, h));
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.height, vh, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "min-width")) {
        const is_fg_w = if (use_single_style)
            (st.position != CssPosition.Absolute && st.position != CssPosition.Fixed &&
             single_has_parent && !single_parent_style.display.is_keyword &&
             (single_parent_style.display.pair.inside == DisplayInside.Flex || single_parent_style.display.pair.inside == DisplayInside.Grid))
        else
            isFlexOrGridItem(doc, styles, nid_u, st);
        if (st.min_width.is_auto && !is_fg_w) {
            return jsNewString(ctx, "0px");
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.min_width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "max-width")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.max_width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "min-height")) {
        const is_fg_h = if (use_single_style)
            (st.position != CssPosition.Absolute && st.position != CssPosition.Fixed &&
             single_has_parent && !single_parent_style.display.is_keyword &&
             (single_parent_style.display.pair.inside == DisplayInside.Flex || single_parent_style.display.pair.inside == DisplayInside.Grid))
        else
            isFlexOrGridItem(doc, styles, nid_u, st);
        if (st.min_height.is_auto && !is_fg_h) {
            return jsNewString(ctx, "0px");
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.min_height, vh, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "max-height")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.max_height, vh, st.font_size_px, vw, vh));
    }

    // Margins
    if (std.mem.eql(u8, prop, "margin-top")) {
        if (has_box && !is_non_replaced_inline && !is_table_internal) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_top));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_top, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-right")) {
        if (has_box && !is_non_replaced_inline && !is_table_internal) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_right));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_right, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-bottom")) {
        if (has_box && !is_non_replaced_inline && !is_table_internal) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_bottom));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_bottom, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-left")) {
        if (has_box && !is_non_replaced_inline && !is_table_internal) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_left));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_left, vw, st.font_size_px, vw, vh));
    }

    // Paddings
    if (std.mem.eql(u8, prop, "padding-top")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.padding_top));
        const px = st.padding_top.resolvePx(vw, st.font_size_px, 16.0, vw, vh);
        return jsNewString(ctx, formatCssPxVal(&out_buf, px));
    }
    if (std.mem.eql(u8, prop, "padding-right")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.padding_right));
        const px = st.padding_right.resolvePx(vw, st.font_size_px, 16.0, vw, vh);
        return jsNewString(ctx, formatCssPxVal(&out_buf, px));
    }
    if (std.mem.eql(u8, prop, "padding-bottom")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.padding_bottom));
        const px = st.padding_bottom.resolvePx(vw, st.font_size_px, 16.0, vw, vh);
        return jsNewString(ctx, formatCssPxVal(&out_buf, px));
    }
    if (std.mem.eql(u8, prop, "padding-left")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.padding_left));
        const px = st.padding_left.resolvePx(vw, st.font_size_px, 16.0, vw, vh);
        return jsNewString(ctx, formatCssPxVal(&out_buf, px));
    }

    // Border widths
    if (std.mem.eql(u8, prop, "border-top-width")) {
        const bw = if (has_box) box_val.border_top else st.border_top_width;
        return jsNewString(ctx, formatCssPxVal(&out_buf, bw));
    }
    if (std.mem.eql(u8, prop, "border-right-width")) {
        const bw = if (has_box) box_val.border_right else st.border_right_width;
        return jsNewString(ctx, formatCssPxVal(&out_buf, bw));
    }
    if (std.mem.eql(u8, prop, "border-bottom-width")) {
        const bw = if (has_box) box_val.border_bottom else st.border_bottom_width;
        return jsNewString(ctx, formatCssPxVal(&out_buf, bw));
    }
    if (std.mem.eql(u8, prop, "border-left-width")) {
        const bw = if (has_box) box_val.border_left else st.border_left_width;
        return jsNewString(ctx, formatCssPxVal(&out_buf, bw));
    }

    // Flexbox
    if (std.mem.eql(u8, prop, "flex-direction")) {
        const fd_s = if (st.flex_direction == FlexDirection.RowReverse) "row-reverse"
            else if (st.flex_direction == FlexDirection.Column) "column"
            else if (st.flex_direction == FlexDirection.ColumnReverse) "column-reverse"
            else "row";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, fd_s);
    }
    if (std.mem.eql(u8, prop, "flex-wrap")) {
        if (st.flex_wrap == FlexWrap.Wrap) return jsNewString(ctx, "wrap");
        if (st.flex_wrap == FlexWrap.WrapReverse) return jsNewString(ctx, "wrap-reverse");
        return jsNewString(ctx, "nowrap");
    }
    if (std.mem.eql(u8, prop, "align-content")) {
        if ((st.align_needs_js_mask & (1 << 0)) != 0) return jsNull();
        return jsNewString(ctx, st.alignContentStr());
    }
    if (std.mem.eql(u8, prop, "align-items")) {
        if ((st.align_needs_js_mask & (1 << 1)) != 0) return jsNull();
        return jsNewString(ctx, st.alignItemsStr());
    }
    if (std.mem.eql(u8, prop, "align-self")) {
        if ((st.align_needs_js_mask & (1 << 2)) != 0) return jsNull();
        return jsNewString(ctx, st.alignSelfStr());
    }
    if (std.mem.eql(u8, prop, "justify-content")) {
        if ((st.align_needs_js_mask & (1 << 3)) != 0) return jsNull();
        return jsNewString(ctx, st.justifyContentStr());
    }
    if (std.mem.eql(u8, prop, "justify-items")) {
        if ((st.align_needs_js_mask & (1 << 4)) != 0) return jsNull();
        return jsNewString(ctx, st.justifyItemsStr());
    }
    if (std.mem.eql(u8, prop, "justify-self")) {
        if ((st.align_needs_js_mask & (1 << 5)) != 0) return jsNull();
        return jsNewString(ctx, st.justifySelfStr());
    }
    if (std.mem.eql(u8, prop, "flex-grow")) {
        return jsNewString(ctx, formatCssNumVal(&out_buf, st.flex_grow));
    }
    if (std.mem.eql(u8, prop, "flex-shrink")) {
        return jsNewString(ctx, formatCssNumVal(&out_buf, st.flex_shrink));
    }

    // Typography, writing mode, visual & table
    if (std.mem.eql(u8, prop, "font-size")) {
        if (st.font_size_needs_js) return jsNull();
        return jsNewString(ctx, formatCssPxVal(&out_buf, st.font_size_px));
    }
    if (std.mem.eql(u8, prop, "font-weight")) {
        if (st.font_weight_needs_js) return jsNull();
        return jsNewString(ctx, formatCssNumVal(&out_buf, st.font_weight));
    }
    if (std.mem.eql(u8, prop, "line-height")) {
        if (!st.has_line_height) return jsNewString(ctx, "normal");
        return jsNewString(ctx, formatCssPxVal(&out_buf, st.resolvedLineHeight()));
    }
    if (std.mem.eql(u8, prop, "white-space")) {
        if (st.white_space == WhiteSpace.NoWrap) return jsNewString(ctx, "nowrap");
        if (st.white_space == WhiteSpace.Pre) return jsNewString(ctx, "pre");
        if (st.white_space == WhiteSpace.PreWrap) return jsNewString(ctx, "pre-wrap");
        if (st.white_space == WhiteSpace.PreLine) return jsNewString(ctx, "pre-line");
        if (st.white_space == WhiteSpace.BreakSpaces) return jsNewString(ctx, "break-spaces");
        return jsNewString(ctx, "normal");
    }
    if (std.mem.eql(u8, prop, "direction")) {
        if (st.direction_needs_js) return jsNull();
        const dir_s = if (st.direction == Direction.Rtl) "rtl" else "ltr";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, dir_s);
    }
    if (std.mem.eql(u8, prop, "overflow-wrap") || std.mem.eql(u8, prop, "word-wrap")) {
        if (st.overflow_wrap_needs_js) return jsNull();
        return jsNewString(ctx, st.overflow_wrap.asStr());
    }
    if (std.mem.eql(u8, prop, "text-transform")) {
        if (st.text_transform_needs_js) return jsNull();
        return jsNewString(ctx, st.formatTextTransform(&out_buf));
    }
    if (std.mem.eql(u8, prop, "writing-mode")) {
        const wm_s = if (st.writing_mode == WritingMode.VerticalRl) "vertical-rl"
            else if (st.writing_mode == WritingMode.VerticalLr) "vertical-lr"
            else if (st.writing_mode == WritingMode.SidewaysRl) "sideways-rl"
            else if (st.writing_mode == WritingMode.SidewaysLr) "sideways-lr"
            else "horizontal-tb";
        return cacheAndReturnPropStr(ctx, can_prop_cache, pslot, nid_val, prop, prop_hash, prop_stamp, wm_s);
    }
    if (std.mem.eql(u8, prop, "opacity")) {
        return jsNewString(ctx, formatCssNumVal(&out_buf, st.opacity));
    }
    if (std.mem.eql(u8, prop, "pointer-events")) {
        return jsNewString(ctx, if (st.pointer_events_none) "none" else "auto");
    }
    if (std.mem.eql(u8, prop, "table-layout")) {
        if (st.table_layout == TableLayout.Fixed) return jsNewString(ctx, "fixed");
        return jsNewString(ctx, "auto");
    }
    if (std.mem.eql(u8, prop, "border-collapse")) {
        if (st.border_collapse == BorderCollapse.Collapse) return jsNewString(ctx, "collapse");
        return jsNewString(ctx, "separate");
    }

    // Container queries & colors (preserved from prior native impl)
    if (std.mem.eql(u8, prop, "container-type")) {
        return jsNewString(ctx, st.containerTypeStr());
    }
    if (std.mem.eql(u8, prop, "container-name")) {
        const cn = st.container_name_buf[0..st.container_name_len];
        return jsNewString(ctx, if (cn.len > 0) cn else "none");
    }
    if (std.mem.eql(u8, prop, "color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.color));
    }
    if (std.mem.eql(u8, prop, "background-color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.background_color));
    }
    if (std.mem.eql(u8, prop, "border-color")) {
        const tc = st.border_top_color;
        const rc = st.border_right_color;
        const bc = st.border_bottom_color;
        const lc = st.border_left_color;
        const all_same = (tc.r == rc.r && tc.g == rc.g && tc.b == rc.b && tc.a == rc.a) &&
            (tc.r == bc.r && tc.g == bc.g && tc.b == bc.b && tc.a == bc.a) &&
            (tc.r == lc.r && tc.g == lc.g && tc.b == lc.b && tc.a == lc.a);
        return jsNewString(ctx, formatCssColorVal(&out_buf, if (all_same) tc else st.border_color));
    }
    if (std.mem.eql(u8, prop, "border-top-color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.border_top_color));
    }
    if (std.mem.eql(u8, prop, "border-right-color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.border_right_color));
    }
    if (std.mem.eql(u8, prop, "border-bottom-color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.border_bottom_color));
    }
    if (std.mem.eql(u8, prop, "border-left-color")) {
        return jsNewString(ctx, formatCssColorVal(&out_buf, st.border_left_color));
    }

    // CSS Grid resolved track sizes
    if (std.mem.eql(u8, prop, "grid-template-columns")) {
        const is_grid = !st.display.is_keyword && st.display.pair.inside == DisplayInside.Grid;
        if (!is_grid || !has_box || st.grid_col_track_count == 0) return jsNull();
        let grid_buf: [512]u8 = undefined;
        if (box_val.grid_used_col_count > 0) {
            if (used_s := formatUsedGridTracks(&grid_buf, box_val.grid_used_cols, box_val.grid_used_col_count)) {
                return jsNewString(ctx, used_s);
            }
        }
        let root_font_px: f32 = 16.0;
        if (lt := dom_ctx.layout) {
            root_font_px = lt.root_font_px;
        }
        if (s := formatGridTemplateTracks(
            &grid_buf,
            st.grid_col_tracks[0..],
            st.grid_col_track_count,
            box_val.content_width,
            st.column_gap,
            st.font_size_px,
            root_font_px,
            vw,
            vh,
        )) {
            return jsNewString(ctx, s);
        }
        return jsNull();
    }
    if (std.mem.eql(u8, prop, "grid-template-rows")) {
        const is_grid = !st.display.is_keyword && st.display.pair.inside == DisplayInside.Grid;
        if (!is_grid || !has_box || st.grid_row_track_count == 0) return jsNull();
        let grid_buf: [512]u8 = undefined;
        if (box_val.grid_used_row_count > 0) {
            if (used_s := formatUsedGridTracks(&grid_buf, box_val.grid_used_rows, box_val.grid_used_row_count)) {
                return jsNewString(ctx, used_s);
            }
        }
        let root_font_px: f32 = 16.0;
        if (lt := dom_ctx.layout) {
            root_font_px = lt.root_font_px;
        }
        if (s := formatGridTemplateTracks(
            &grid_buf,
            st.grid_row_tracks[0..],
            st.grid_row_track_count,
            box_val.content_height,
            st.row_gap,
            st.font_size_px,
            root_font_px,
            vw,
            vh,
        )) {
            return jsNewString(ctx, s);
        }
        return jsNull();
    }

    return jsNull();
}

@c fn js_get_layout_box(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    if (JS_ToInt32(ctx, &nid_i32, unsafe { argv[0] }) != 0 || nid_i32 <= 0) return jsNull();
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= dom_ctx.doc.nodes.items.len) return jsNull();

    ensureLayoutUpToDate(dom_ctx);
    const styles_opt = ensureComputedStylesCached(dom_ctx);
    if (lt := dom_ctx.layout) {
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(@floatCast(box.rect.x)));
            * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(@floatCast(box.rect.y)));
            * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(@floatCast(box.rect.width)));
            * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(@floatCast(box.rect.height)));
            * = JS_SetPropertyStr(ctx, obj, "borderLeft", jsFloat(@floatCast(box.border_left)));
            * = JS_SetPropertyStr(ctx, obj, "borderTop", jsFloat(@floatCast(box.border_top)));
            * = JS_SetPropertyStr(ctx, obj, "marginTop", jsFloat(@floatCast(box.margin_top)));
            * = JS_SetPropertyStr(ctx, obj, "marginRight", jsFloat(@floatCast(box.margin_right)));
            * = JS_SetPropertyStr(ctx, obj, "marginBottom", jsFloat(@floatCast(box.margin_bottom)));
            * = JS_SetPropertyStr(ctx, obj, "marginLeft", jsFloat(@floatCast(box.margin_left)));
            * = JS_SetPropertyStr(ctx, obj, "visible", jsBool(box.rect.visible));
            const pos_str: []const u8 = switch (box.position) {
                .Static => "static",
                .Relative => "relative",
                .Absolute => "absolute",
                .Fixed => "fixed",
                .Sticky => "sticky",
            };
            * = JS_SetPropertyStr(ctx, obj, "position", jsNewString(ctx, pos_str));
            * = JS_SetPropertyStr(ctx, obj, "noBox", jsBool(box.no_box));
            return obj;
        }
    }
    return jsNull();
}

@c fn js_capsurf_get_root_scroll_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    ensureLayoutUpToDate(dom_ctx);
    const lt = dom_ctx.layout ?? return jsNull();
    const doc = dom_ctx.doc;

    const vw: f32 = if (lt.viewport_width > 0.0) lt.viewport_width else 1280.0;
    const vh: f32 = if (lt.viewport_height > 0.0) lt.viewport_height else 720.0;

    let root_nid_i32: i32 = 0;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &root_nid_i32, unsafe { argv[0] });
    }
    let is_doc_el_i32: i32 = 1;
    if (argc >= 2) {
        * = JS_ToInt32(ctx, &is_doc_el_i32, unsafe { argv[1] });
    }
    const is_doc_el = (is_doc_el_i32 != 0);

    let max_w: f32 = vw;
    let max_h: f32 = vh;

    if (root_nid_i32 > 0) {
        const root_u = @as(usize, @intCast(root_nid_i32));
        if (root_u < doc.nodes.items.len && root_u < lt.boxes.items.len) {
            const root_box = &lt.boxes.items[root_u];
            const origin_x: f32 = root_box.rect.x;
            const origin_y: f32 = root_box.rect.y;

            if (!is_doc_el) {
                if (root_box.rect.width > max_w) max_w = @round(root_box.rect.width);
                if (root_box.rect.height > max_h) max_h = @round(root_box.rect.height);
            }

            const root_nid = @as(NodeId, @intCast(root_nid_i32));
            let cur: NodeId = doc.nodes.items[root_u].first_child;
            while (cur != NULL_NODE) {
                const cur_u = @as(usize, cur);
                if (cur_u >= doc.nodes.items.len || cur_u >= lt.boxes.items.len) break;
                const node = &doc.nodes.items[cur_u];
                const box = &lt.boxes.items[cur_u];

                let skip_node = false;
                let skip_children = false;

                if (node.node_type != NodeType.Element) {
                    skip_node = true;
                    skip_children = true;
                } else if (node.hasTag("head") || node.hasTag("style") || node.hasTag("script") ||
                    node.hasTag("meta") || node.hasTag("link") || node.hasTag("title") || node.hasTag("template")) {
                    skip_node = true;
                    skip_children = true;
                } else if (node.is_display_none || (node.inline_style.len > 0 && containsDisplayNone(node.inline_style))) {
                    skip_node = true;
                    skip_children = true;
                } else if (box.position == CssPosition.Fixed) {
                    skip_node = true;
                    skip_children = true;
                }

                if (!skip_node) {
                    if (!node.hasTag("br") && !node.hasTag("wbr")) {
                        if (box.rect.width > 0.0 || box.rect.height > 0.0) {
                            const rel_right = (box.rect.x + box.rect.width) - origin_x;
                            const rel_bottom = (box.rect.y + box.rect.height) - origin_y;
                            if (rel_right > max_w) max_w = rel_right;
                            if (rel_bottom > max_h) max_h = rel_bottom;
                        }
                    }
                    const propagates_to_viewport = is_doc_el && node.hasTag("body") && root_box.overflow_visible;
                    if (!box.overflow_visible && !propagates_to_viewport) {
                        skip_children = true;
                    }
                }

                if (!skip_children && node.first_child != NULL_NODE) {
                    cur = node.first_child;
                } else {
                    while (cur != NULL_NODE) {
                        const n_cur = &doc.nodes.items[@as(usize, cur)];
                        if (n_cur.next_sibling != NULL_NODE) {
                            cur = n_cur.next_sibling;
                            break;
                        }
                        const p = n_cur.parent;
                        if (p == NULL_NODE || p == root_nid) {
                            cur = NULL_NODE;
                            break;
                        }
                        cur = p;
                    }
                }
            }
        }
    }

    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(@floatCast(@round(max_w))));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(@floatCast(@round(max_h))));
    return obj;
}

fn computeRootScrollExtentsNative(dom_ctx: *JsDomContext, lt: *LayoutTree, root_nid: NodeId, is_doc_el: bool): [2]f32 {
    const doc = dom_ctx.doc;
    const vw: f32 = if (lt.viewport_width > 0.0) lt.viewport_width else 1280.0;
    const vh: f32 = if (lt.viewport_height > 0.0) lt.viewport_height else 720.0;
    let max_w: f32 = vw;
    let max_h: f32 = vh;

    const root_u = @as(usize, root_nid);
    if (root_nid != NULL_NODE && root_u < doc.nodes.items.len && root_u < lt.boxes.items.len) {
        const root_box = &lt.boxes.items[root_u];
        const origin_x: f32 = root_box.rect.x;
        const origin_y: f32 = root_box.rect.y;

        if (!is_doc_el) {
            if (root_box.rect.width > max_w) max_w = @round(root_box.rect.width);
            if (root_box.rect.height > max_h) max_h = @round(root_box.rect.height);
        }

        let cur: NodeId = doc.nodes.items[root_u].first_child;
        while (cur != NULL_NODE) {
            const cur_u = @as(usize, cur);
            if (cur_u >= doc.nodes.items.len || cur_u >= lt.boxes.items.len) break;
            const node = &doc.nodes.items[cur_u];
            const box = &lt.boxes.items[cur_u];

            let skip_node = false;
            let skip_children = false;

            if (node.node_type != NodeType.Element) {
                skip_node = true;
                skip_children = true;
            } else if (node.hasTag("head") || node.hasTag("style") || node.hasTag("script") ||
                node.hasTag("meta") || node.hasTag("link") || node.hasTag("title") || node.hasTag("template")) {
                skip_node = true;
                skip_children = true;
            } else if (node.is_display_none || (node.inline_style.len > 0 && containsDisplayNone(node.inline_style))) {
                skip_node = true;
                skip_children = true;
            } else if (box.position == CssPosition.Fixed) {
                skip_node = true;
                skip_children = true;
            }

            if (!skip_node) {
                if (!node.hasTag("br") && !node.hasTag("wbr")) {
                    if (box.rect.width > 0.0 || box.rect.height > 0.0) {
                        const rel_right = (box.rect.x + box.rect.width) - origin_x;
                        const rel_bottom = (box.rect.y + box.rect.height) - origin_y;
                        if (rel_right > max_w) max_w = rel_right;
                        if (rel_bottom > max_h) max_h = rel_bottom;
                    }
                }
                const propagates_to_viewport = is_doc_el && node.hasTag("body") && root_box.overflow_visible;
                if (!box.overflow_visible && !propagates_to_viewport) {
                    skip_children = true;
                }
            }

            if (!skip_children && node.first_child != NULL_NODE) {
                cur = node.first_child;
            } else {
                while (cur != NULL_NODE) {
                    const n_cur = &doc.nodes.items[@as(usize, cur)];
                    if (n_cur.next_sibling != NULL_NODE) {
                        cur = n_cur.next_sibling;
                        break;
                    }
                    const p = n_cur.parent;
                    if (p == NULL_NODE || p == root_nid) {
                        cur = NULL_NODE;
                        break;
                    }
                    cur = p;
                }
            }
        }
    }
    let res: [2]f32 = [ @round(max_w), @round(max_h) ];
    return res;
}

@c fn js_element_get_offset_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            return jsFloat(@floatCast(@round(box.rect.width)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_offset_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            return jsFloat(@floatCast(@round(box.rect.height)));
        }
    }
    return jsFloat(0.0);
}

fn isTableDisplayBox(dom_ctx: *JsDomContext, nid_u: usize): bool {
    if (styles_tbl := ensureComputedStylesCached(dom_ctx)) {
        if (nid_u < styles_tbl.len) {
            return styles_tbl[nid_u].display.isTable();
        }
    }
    if (nid_u < dom_ctx.doc.nodes.items.len) {
        return dom_ctx.doc.nodes.items[nid_u].hasTag("table");
    }
    return false;
}

fn computeCollapsedTableClientExtent(dom_ctx: *JsDomContext, lt: *LayoutTree, nid_u: usize, is_height: bool): f32? {
    if (nid_u >= lt.boxes.items.len || nid_u >= dom_ctx.doc.nodes.items.len) return null;
    if (styles_tbl := ensureComputedStylesCached(dom_ctx)) {
        if (nid_u >= styles_tbl.len) return null;
        const tst = &styles_tbl[nid_u];
        if (!tst.display.isTable()) return null;
        if (tst.border_collapse != BorderCollapse.Collapse || tst.box_sizing != BoxSizing.ContentBox) return null;

        const box = &lt.boxes.items[nid_u];
        const node = &dom_ctx.doc.nodes.items[nid_u];
        let eff: f32 = 0.0;
        if (!is_height) {
            const half_bw = (tst.border_left_width + tst.border_right_width) * 0.5;
            let base_cw: f32 = box.content_width + box.padding_left + box.padding_right;
            if (!tst.width.is_auto && !tst.width.is_none && tst.width.length.unit != CssUnit.Percent) {
                const spec_w = tst.width.resolvePx(box.rect.width, tst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                const full_bw = tst.border_left_width + tst.border_right_width;
                const p_nid = node.parent;
                const is_flex_item = (p_nid != NULL_NODE && @as(usize, p_nid) < styles_tbl.len && styles_tbl[@as(usize, p_nid)].display.isFlex());
                if (is_flex_item && full_bw > 0.0 && @abs(box.content_width - (spec_w + full_bw)) < 0.5) {
                    base_cw = spec_w + box.padding_left + box.padding_right;
                } else if (spec_w > base_cw) {
                    base_cw = spec_w;
                }
            }
            eff = base_cw + half_bw;
            let ch_nid = node.first_child;
            while (ch_nid != NULL_NODE && @as(usize, ch_nid) < dom_ctx.doc.nodes.items.len) {
                const ch_u = @as(usize, ch_nid);
                const ch_node = &dom_ctx.doc.nodes.items[ch_u];
                if (ch_node.node_type == NodeType.Element && ch_node.hasTag("caption") && ch_u < lt.boxes.items.len) {
                    const cbox = &lt.boxes.items[ch_u];
                    if (!cbox.no_box) {
                        const cw_cap = cbox.rect.width + cbox.margin_left + cbox.margin_right;
                        if (cw_cap > eff) eff = cw_cap;
                    }
                }
                ch_nid = ch_node.next_sibling;
            }
        } else {
            const half_bh = (tst.border_top_width + tst.border_bottom_width) * 0.5;
            let base_ch: f32 = box.content_height + box.padding_top + box.padding_bottom;
            if (!tst.height.is_auto && !tst.height.is_none && tst.height.length.unit != CssUnit.Percent) {
                const spec_h = tst.height.resolvePx(box.rect.height, tst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                const full_bh = tst.border_top_width + tst.border_bottom_width;
                const p_nid = node.parent;
                const is_flex_item = (p_nid != NULL_NODE && @as(usize, p_nid) < styles_tbl.len && styles_tbl[@as(usize, p_nid)].display.isFlex());
                if (is_flex_item && full_bh > 0.0 && @abs(box.content_height - (spec_h + full_bh)) < 0.5) {
                    base_ch = spec_h + box.padding_top + box.padding_bottom;
                } else if (spec_h > base_ch) {
                    base_ch = spec_h;
                }
            }
            eff = base_ch + half_bh;
            let ch_nid = node.first_child;
            while (ch_nid != NULL_NODE && @as(usize, ch_nid) < dom_ctx.doc.nodes.items.len) {
                const ch_u = @as(usize, ch_nid);
                const ch_node = &dom_ctx.doc.nodes.items[ch_u];
                if (ch_node.node_type == NodeType.Element && ch_node.hasTag("caption") && ch_u < lt.boxes.items.len) {
                    const cbox = &lt.boxes.items[ch_u];
                    if (!cbox.no_box) {
                        const cap_top = cbox.rect.y - cbox.margin_top;
                        const cap_bot = cbox.rect.y + cbox.rect.height + cbox.margin_bottom;
                        const tbl_top = box.rect.y;
                        const tbl_bot = box.rect.y + eff;
                        const union_h = @max(tbl_bot, cap_bot) - @min(tbl_top, cap_top);
                        if (union_h > eff) eff = union_h;
                    }
                }
                ch_nid = ch_node.next_sibling;
            }
        }
        return eff;
    }
    return null;
}

@c fn js_element_get_client_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    if (el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (isTableDisplayBox(el.dom_ctx, nid_u)) return jsFloat(0.0);
            return jsFloat(@floatCast(@round(box.border_left)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_client_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    if (el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (isTableDisplayBox(el.dom_ctx, nid_u)) return jsFloat(0.0);
            return jsFloat(@floatCast(@round(box.border_top)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_client_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    const node = &el.dom_ctx.doc.nodes.items[nid_u];
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (node.hasTag("html") || node.hasTag("body")) {
            let vw: f32 = if (lt.viewport_width > 0.0) lt.viewport_width else 1280.0;
            if (node.hasTag("html") && nid_u < lt.boxes.items.len) {
                const r_w = lt.boxes.items[nid_u].rect.width;
                if (r_w > 0.0 && r_w < vw) vw = r_w;
            }
            return jsFloat(@floatCast(@round(vw)));
        }
        if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (tbl_cw := computeCollapsedTableClientExtent(el.dom_ctx, lt, nid_u, false)) {
                return jsFloat(@floatCast(@round(tbl_cw)));
            }
            const raw_w = if (box.client_width >= 0.0) box.client_width else (box.rect.width - box.border_left - box.border_right);
            const cw: f32 = if (raw_w > 0.0) raw_w else 0.0;
            return jsFloat(@floatCast(@round(cw)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_client_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    const node = &el.dom_ctx.doc.nodes.items[nid_u];
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (node.hasTag("html") || node.hasTag("body")) {
            let vh: f32 = if (lt.viewport_height > 0.0) lt.viewport_height else 720.0;
            if (node.hasTag("html") && nid_u < lt.boxes.items.len) {
                const box = &lt.boxes.items[nid_u];
                if (box.client_height > 0.0 && box.rect.height >= vh - 20.0 && box.client_height < vh) {
                    vh = box.client_height;
                }
            }
            return jsFloat(@floatCast(@round(vh)));
        }
        if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (tbl_ch := computeCollapsedTableClientExtent(el.dom_ctx, lt, nid_u, true)) {
                return jsFloat(@floatCast(@round(tbl_ch)));
            }
            const raw_h = if (box.client_height >= 0.0) box.client_height else (box.rect.height - box.border_top - box.border_bottom);
            const ch: f32 = if (raw_h > 0.0) raw_h else 0.0;
            return jsFloat(@floatCast(@round(ch)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_scroll_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    const node = &el.dom_ctx.doc.nodes.items[nid_u];
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (node.hasTag("html") || node.hasTag("body")) {
            const ext = computeRootScrollExtentsNative(el.dom_ctx, lt, el.node_id, node.hasTag("html"));
            return jsFloat(@floatCast(ext[0]));
        }
        if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (node.hasTag("table") && box.overflow_visible) {
                let tw: f32 = box.rect.width;
                if (styles_tbl := ensureComputedStylesCached(el.dom_ctx)) {
                    if (nid_u < styles_tbl.len) {
                        const tst = &styles_tbl[nid_u];
                        if (tst.border_collapse == BorderCollapse.Collapse && tst.box_sizing == BoxSizing.ContentBox) {
                            const half_bw = (tst.border_left_width + tst.border_right_width) * 0.5;
                            let base_cw: f32 = box.content_width + box.padding_left + box.padding_right;
                            if (!tst.width.is_auto && !tst.width.is_none && tst.width.length.unit != CssUnit.Percent) {
                                const spec_w = tst.width.resolvePx(box.rect.width, tst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                if (spec_w > base_cw) base_cw = spec_w;
                            }
                            const eff_bw = base_cw + half_bw;
                            if (eff_bw > tw) tw = eff_bw;
                        }
                    }
                }
                let ch_nid = node.first_child;
                while (ch_nid != NULL_NODE && @as(usize, ch_nid) < el.dom_ctx.doc.nodes.items.len) {
                    const ch_u = @as(usize, ch_nid);
                    const ch_node = &el.dom_ctx.doc.nodes.items[ch_u];
                    if (ch_node.node_type == NodeType.Element && ch_node.hasTag("caption") && ch_u < lt.boxes.items.len) {
                        const cbox = &lt.boxes.items[ch_u];
                        if (!cbox.no_box) {
                            const cw_cap = cbox.rect.width + cbox.margin_left + cbox.margin_right;
                            if (cw_cap > tw) tw = cw_cap;
                        }
                    }
                    ch_nid = ch_node.next_sibling;
                }
                if (box.scroll_content_width > tw) tw = box.scroll_content_width;
                return jsFloat(@floatCast(@round(tw)));
            }
            const raw_w = if (box.client_width >= 0.0) box.client_width else (box.rect.width - box.border_left - box.border_right);
            const cw: f32 = if (raw_w > 0.0) raw_w else 0.0;
            const sw: f32 = if (box.scroll_content_width > cw) box.scroll_content_width else cw;
            return jsFloat(@floatCast(@round(sw)));
        }
    }
    return jsFloat(0.0);
}

@c fn js_element_get_scroll_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const nid_u = @as(usize, el.node_id);
    if (el.node_id == NULL_NODE || nid_u >= el.dom_ctx.doc.nodes.items.len) return jsFloat(0.0);
    const node = &el.dom_ctx.doc.nodes.items[nid_u];
    ensureLayoutUpToDate(el.dom_ctx);
    if (lt := el.dom_ctx.layout) {
        if (node.hasTag("html") || node.hasTag("body")) {
            const ext = computeRootScrollExtentsNative(el.dom_ctx, lt, el.node_id, node.hasTag("html"));
            return jsFloat(@floatCast(ext[1]));
        }
        if (!el.dom_ctx.doc.isConnectedNode(el.node_id) || el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) return jsFloat(0.0);
        if (nid_u < lt.boxes.items.len) {
            const box = &lt.boxes.items[nid_u];
            if (box.no_box) return jsFloat(0.0);
            if (node.hasTag("table") && box.overflow_visible) {
                let th: f32 = box.rect.height;
                if (styles_tbl := ensureComputedStylesCached(el.dom_ctx)) {
                    if (nid_u < styles_tbl.len) {
                        const tst = &styles_tbl[nid_u];
                        if (tst.border_collapse == BorderCollapse.Collapse && tst.box_sizing == BoxSizing.ContentBox) {
                            const half_bh = (tst.border_top_width + tst.border_bottom_width) * 0.5;
                            let base_ch: f32 = box.content_height + box.padding_top + box.padding_bottom;
                            if (!tst.height.is_auto && !tst.height.is_none && tst.height.length.unit != CssUnit.Percent) {
                                const spec_h = tst.height.resolvePx(box.rect.height, tst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                if (spec_h > base_ch) base_ch = spec_h;
                            }
                            const eff_bh = base_ch + half_bh;
                            if (eff_bh > th) th = eff_bh;
                        }
                    }
                }
                let ch_nid = node.first_child;
                while (ch_nid != NULL_NODE && @as(usize, ch_nid) < el.dom_ctx.doc.nodes.items.len) {
                    const ch_u = @as(usize, ch_nid);
                    const ch_node = &el.dom_ctx.doc.nodes.items[ch_u];
                    if (ch_node.node_type == NodeType.Element && ch_node.hasTag("caption") && ch_u < lt.boxes.items.len) {
                        const cbox = &lt.boxes.items[ch_u];
                        if (!cbox.no_box) {
                            const cap_top = cbox.rect.y - cbox.margin_top;
                            const cap_bot = cbox.rect.y + cbox.rect.height + cbox.margin_bottom;
                            const tbl_top = box.rect.y;
                            const tbl_bot = box.rect.y + box.rect.height;
                            const min_y = @min(tbl_top, cap_top);
                            const max_y = @max(tbl_bot, cap_bot);
                            const union_h = max_y - min_y;
                            if (union_h > th) th = union_h;
                        }
                    }
                    ch_nid = ch_node.next_sibling;
                }
                if (box.scroll_content_height > th) th = box.scroll_content_height;
                return jsFloat(@floatCast(@round(th)));
            }
            const raw_h = if (box.client_height >= 0.0) box.client_height else (box.rect.height - box.border_top - box.border_bottom);
            const ch: f32 = if (raw_h > 0.0) raw_h else 0.0;
            const sh: f32 = if (box.scroll_content_height > ch) box.scroll_content_height else ch;
            return jsFloat(@floatCast(@round(sh)));
        }
    }
    return jsFloat(0.0);
}

fn computeOffsetCoordNative(ctx: *JSContext, dom_ctx: *JsDomContext, nid: NodeId, is_y: bool): f32 {
    const doc = dom_ctx.doc;
    const nid_u = @as(usize, nid);
    if (nid == NULL_NODE || nid_u >= doc.nodes.items.len) return 0.0;
    if (!doc.isConnectedNode(nid) || doc.isNodeDisplayNone(nid)) return 0.0;
    const node = &doc.nodes.items[nid_u];
    if (node.node_type != NodeType.Element) return 0.0;
    if (node.hasTag("body")) return 0.0;
    if (node.hasTag("html")) {
        const is_root = (node.parent == NULL_NODE) ||
            (@as(usize, node.parent) < doc.nodes.items.len && doc.nodes.items[@as(usize, node.parent)].node_type == NodeType.Document);
        if (is_root) return 0.0;
    }

    ensureLayoutUpToDate(dom_ctx);
    const lt = dom_ctx.layout ?? return 0.0;
    if (nid_u >= lt.boxes.items.len) return 0.0;
    const box = &lt.boxes.items[nid_u];
    if (box.no_box) return 0.0;

    let target_nid: NodeId = nid;
    if (node.first_child == NULL_NODE &&
        box.rect.width == 0.0 && box.rect.height == 0.0 &&
        box.padding_top == 0.0 && box.padding_bottom == 0.0 &&
        box.border_top == 0.0 && box.border_bottom == 0.0)
    {
        let self_is_inline = false;
        if (cstyles := dom_ctx.cached_styles) {
            if (nid_u < cstyles.len) {
                self_is_inline = cstyles[nid_u].display.isInline();
            }
        }
        if (self_is_inline && node.next_sibling != NULL_NODE && @as(usize, node.next_sibling) < doc.nodes.items.len) {
            const ns_u = @as(usize, node.next_sibling);
            const ns_node = &doc.nodes.items[ns_u];
            if (ns_node.node_type == NodeType.Element && !ns_node.hasTag("br") && ns_u < lt.boxes.items.len) {
                let ns_is_inline = false;
                if (cstyles := dom_ctx.cached_styles) {
                    if (ns_u < cstyles.len) {
                        ns_is_inline = cstyles[ns_u].display.isInline();
                    }
                }
                const ns_box = &lt.boxes.items[ns_u];
                if (ns_is_inline && !ns_box.no_box && ns_box.rect.visible &&
                    ns_box.position != CssPosition.Absolute && ns_box.position != CssPosition.Fixed &&
                    (ns_box.rect.width > 0.0 || ns_box.rect.height > 0.0))
                {
                    target_nid = node.next_sibling;
                }
            }
        }
    }

    const el_coord: f32 = if (is_y) box.rect.y else box.rect.x;
    if (box.position == CssPosition.Fixed) {
        return @round(el_coord);
    }

    const el_info = computeViewportRect(ctx, dom_ctx, lt, target_nid, false, false);
    const el_doc_coord: f32 = if (is_y) (el_info.rect.y + el_info.win_y + el_info.anc_scroll_y) else (el_info.rect.x + el_info.win_x + el_info.anc_scroll_x);

    let op_nid: NodeId = NULL_NODE;
    let anc: NodeId = node.parent;
    while (anc != NULL_NODE && @as(usize, anc) < doc.nodes.items.len) {
        const anc_u = @as(usize, anc);
        const anc_node = &doc.nodes.items[anc_u];
        if (anc_node.node_type == NodeType.Element) {
            if (anc_node.hasTag("body")) {
                op_nid = anc;
                break;
            }
            if (anc_u < lt.boxes.items.len && lt.boxes.items[anc_u].position != CssPosition.Static) {
                op_nid = anc;
                break;
            }
            if (anc_node.hasTag("html")) {
                op_nid = NULL_NODE;
                break;
            }
            if (box.position == CssPosition.Static && (anc_node.hasTag("td") || anc_node.hasTag("th") || anc_node.hasTag("table"))) {
                op_nid = anc;
                break;
            }
        }
        anc = anc_node.parent;
    }

    if (op_nid == NULL_NODE || @as(usize, op_nid) >= lt.boxes.items.len) {
        return @round(el_doc_coord);
    }
    const op_u = @as(usize, op_nid);
    const op_node = &doc.nodes.items[op_u];
    const op_box = &lt.boxes.items[op_u];
    if (op_node.hasTag("body") && op_box.position == CssPosition.Static) {
        return @round(el_doc_coord);
    }
    const op_info = computeViewportRect(ctx, dom_ctx, lt, op_nid, false, false);
    const op_origin: f32 = if (is_y) (op_info.rect.y + op_box.border_top + op_info.win_y + op_info.anc_scroll_y) else (op_info.rect.x + op_box.border_left + op_info.win_x + op_info.anc_scroll_x);
    return @round(el_doc_coord - op_origin);
}

fn ensureCssTransitionSnapshotsOnFlush(ctx: *JSContext, dom_ctx: *JsDomContext) {
    if (dom_ctx.css_transition_snapshots_inited) return;
    dom_ctx.css_transition_snapshots_inited = true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const init_fn = JS_GetPropertyStr(ctx, global, "__capsurf_initCssTransitionSnapshots");
    if (jsIsException(init_fn)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, init_fn);
    if (JS_IsFunction(ctx, init_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = JS_Call(ctx, init_fn, global, 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(r)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

@c fn js_element_get_offset_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    ensureCssTransitionSnapshotsOnFlush(ctx, el.dom_ctx);
    return jsFloat(@floatCast(computeOffsetCoordNative(ctx, el.dom_ctx, el.node_id, false)));
}

@c fn js_element_get_offset_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    ensureCssTransitionSnapshotsOnFlush(ctx, el.dom_ctx);
    return jsFloat(@floatCast(computeOffsetCoordNative(ctx, el.dom_ctx, el.node_id, true)));
}

fn getJsNumberProp(ctx: *JSContext, obj: JSValue, prop: [*c]const u8): f32 {
    const val = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, val);
    if (val.tag == JS_TAG_UNDEFINED || val.tag == JS_TAG_NULL) return 0.0;
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, val) == 0 && !std.math.isNan(num) && !std.math.isInf(num)) {
        return @floatCast(num);
    }
    return 0.0;
}

fn getNodeScrollOffsets(ctx: *JSContext, cache: JSValue, dom_ctx: *JsDomContext, node_id: NodeId, out_sx: *f32, out_sy: *f32) {
    out_sx.* = 0.0;
    out_sy.* = 0.0;
    if (!jsIsObject(cache)) return;
    let key_buf: [64]u8 = undefined;
    const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ unsafe { @intFromPtr(dom_ctx) }, node_id }) catch return;
    if (key.len == 0) return;
    let key_z: [65]u8 = undefined;
    @memcpy(key_z[0..key.len], key);
    key_z[key.len] = 0;
    const el_val = JS_GetPropertyStr(ctx, cache, unsafe { @ptrCast(&key_z) });
    defer JS_FreeValue(ctx, el_val);
    if (!jsIsObject(el_val)) return;
    out_sx.* = getJsNumberProp(ctx, el_val, "_scrollLeft");
    out_sy.* = getJsNumberProp(ctx, el_val, "_scrollTop");
}

fn computeViewportRect(ctx: *JSContext, dom_ctx: *JsDomContext, lt: *LayoutTree, node_id: NodeId, ignore_sticky: bool, apply_scale: bool): ViewportRectInfo {
    let info = ViewportRectInfo{};
    if (node_id == NULL_NODE || @as(usize, node_id) >= lt.boxes.items.len) return info;

    const doc = dom_ctx.doc;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let win_x = getJsNumberProp(ctx, global_obj, "scrollX");
    if (win_x == 0.0) win_x = getJsNumberProp(ctx, global_obj, "pageXOffset");
    let win_y = getJsNumberProp(ctx, global_obj, "scrollY");
    if (win_y == 0.0) win_y = getJsNumberProp(ctx, global_obj, "pageYOffset");
    info.win_x = win_x;
    info.win_y = win_y;

    // Clamp document scroll offsets for layout/sticky calculation to actual scrollable document bounds
    if (win_x < 0.0) win_x = 0.0;
    if (win_y < 0.0) win_y = 0.0;
    if (win_x > 0.0 || win_y > 0.0) {
        let max_doc_w: f32 = lt.viewport_width;
        let max_doc_h: f32 = lt.viewport_height;
        let scan_i: usize = 1;
        while (scan_i < doc.nodes.items.len && scan_i < lt.boxes.items.len) : (scan_i += 1) {
            const sn = &doc.nodes.items[scan_i];
            if (sn.node_type == NodeType.Element) {
                const sb = &lt.boxes.items[scan_i];
                if (sn.hasTag("html") || sn.hasTag("body")) {
                    const bw = @max(sb.rect.width, @max(sb.content_width, sb.scroll_content_width));
                    const bh = @max(sb.rect.height, @max(sb.content_height, sb.scroll_content_height));
                    if (bw > max_doc_w) max_doc_w = bw;
                    if (bh > max_doc_h) max_doc_h = bh;
                } else if (sb.rect.visible && sb.position != CssPosition.Fixed) {
                    const er = sb.rect.x + sb.rect.width;
                    const eb = sb.rect.y + sb.rect.height;
                    if (er > max_doc_w) max_doc_w = er;
                    if (eb > max_doc_h) max_doc_h = eb;
                }
            }
        }
        const max_scroll_x = @max(0.0, max_doc_w - lt.viewport_width);
        const max_scroll_y = @max(0.0, max_doc_h - lt.viewport_height);
        if (win_x > max_scroll_x) win_x = max_scroll_x;
        if (win_y > max_scroll_y) win_y = max_scroll_y;
    }

    const cache = getOwnDataPropStr(ctx, global_obj, "__capsurf_wrappers");
    defer JS_FreeValue(ctx, cache);

    // Collect ancestor chain from root element down to node_id
    let rev_chain: [64]NodeId = [NULL_NODE; 64];
    let depth: usize = 0;
    let cur = node_id;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && depth < 64) {
        if (doc.nodes.items[@as(usize, cur)].node_type == NodeType.Element) {
            rev_chain[depth] = cur;
            depth += 1;
        }
        cur = doc.nodes.items[@as(usize, cur)].parent;
    }
    if (depth == 0) {
        info.rect = lt.getBoundingClientRect(node_id);
        return info;
    }

    let chain: [64]NodeId = [NULL_NODE; 64];
    let node_sx: [64]f32 = [0.0; 64];
    let node_sy: [64]f32 = [0.0; 64];
    let vp_x: [64]f32 = [0.0; 64];
    let vp_y: [64]f32 = [0.0; 64];
    let acc_tx: [64]f32 = [0.0; 64];
    let acc_ty: [64]f32 = [0.0; 64];

    let ci: usize = 0;
    let run_tx: f32 = 0.0;
    let run_ty: f32 = 0.0;
    let run_sx: f32 = 1.0;
    let run_sy: f32 = 1.0;
    while (ci < depth) : (ci += 1) {
        const nid = rev_chain[depth - 1 - ci];
        chain[ci] = nid;
        getNodeScrollOffsets(ctx, cache, dom_ctx, nid, &node_sx[ci], &node_sy[ci]);
        if (cstyles := dom_ctx.cached_styles) {
            const nu = @as(usize, nid);
            if (nu < cstyles.len && nu < lt.boxes.items.len) {
                const cs = &cstyles[nu];
                const nb = &lt.boxes.items[nu];
                const font_px: f32 = if (std.math.isFinite(cs.font_size_px) && cs.font_size_px > 0.0) cs.font_size_px else 16.0;
                if (!cs.transform_tx.is_auto && !cs.transform_tx.is_none) {
                    const ltx = cs.transform_tx.resolvePx(nb.rect.width, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                    if (std.math.isFinite(ltx)) run_tx += ltx;
                }
                if (!cs.transform_ty.is_auto && !cs.transform_ty.is_none) {
                    const lty = cs.transform_ty.resolvePx(nb.rect.height, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                    if (std.math.isFinite(lty)) run_ty += lty;
                }
                if (apply_scale && cs.has_transform_scale) {
                    if (std.math.isFinite(cs.transform_sx)) run_sx *= cs.transform_sx;
                    if (std.math.isFinite(cs.transform_sy)) run_sy *= cs.transform_sy;
                }
            }
        }
        acc_tx[ci] = run_tx;
        acc_ty[ci] = run_ty;
    }

    let cum_scroll_x: f32 = win_x;
    let cum_scroll_y: f32 = win_y;
    let cum_sticky_x: f32 = 0.0;
    let cum_sticky_y: f32 = 0.0;
    let anc_scroll_x: f32 = 0.0;
    let anc_scroll_y: f32 = 0.0;

    let i: usize = 0;
    while (i < depth) : (i += 1) {
        const nid = chain[i];
        const box = &lt.boxes.items[@as(usize, nid)];
        const node = &doc.nodes.items[@as(usize, nid)];
        let vx: f32 = box.rect.x;
        let vy: f32 = box.rect.y;

        if (box.position == CssPosition.Fixed) {
            // Fixed boxes escape ancestor scroll and sticky offsets
            vx = box.rect.x;
            vy = box.rect.y;
            cum_scroll_x = 0.0;
            cum_scroll_y = 0.0;
            cum_sticky_x = 0.0;
            cum_sticky_y = 0.0;
            if (i + 1 == depth) {
                anc_scroll_x = 0.0;
                anc_scroll_y = 0.0;
            }
        } else {
            // Compute sticky positioning in untransformed flow coordinates, then re-apply accumulated CSS translate
            const untrans_x = box.rect.x - acc_tx[i];
            const untrans_y = box.rect.y - acc_ty[i];
            const base_x = untrans_x + cum_sticky_x - cum_scroll_x;
            const base_y = untrans_y + cum_sticky_y - cum_scroll_y;
            let sticky_dx: f32 = 0.0;
            let sticky_dy: f32 = 0.0;

            if (box.position == CssPosition.Sticky && !ignore_sticky) {
                // Find nearest non-root scrollport ancestor per axis (X and Y independently),
                // skipping `overflow: clip` and respecting `position: absolute` / `fixed` CB chains.
                let sp_left: f32 = 0.0;
                let sp_top: f32 = 0.0;
                let sp_right: f32 = lt.viewport_width;
                let sp_bottom: f32 = lt.viewport_height;
                let found_sp_x = false;
                let found_sp_y = false;
                let skip_static_sp = false;

                let k: usize = i;
                while (k > 0) {
                    k -= 1;
                    const anc_nid = chain[k];
                    const anc_u = @as(usize, anc_nid);
                    const anc_node = &doc.nodes.items[anc_u];
                    const anc_box = &lt.boxes.items[anc_u];
                    if (skip_static_sp) {
                        if (!anc_node.hasTag("html") && anc_box.position == CssPosition.Static) {
                            continue;
                        }
                        skip_static_sp = false;
                    }
                    if (!anc_node.hasTag("html") && !anc_node.hasTag("body")) {
                        let x_scrolls = !anc_box.overflow_visible;
                        let y_scrolls = !anc_box.overflow_visible;
                        if (cstyles := dom_ctx.cached_styles) {
                            if (anc_u < cstyles.len) {
                                const ast = &cstyles[anc_u];
                                const ox = ast.resolvedOverflowX();
                                const oy = ast.resolvedOverflowY();
                                x_scrolls = (ox == OverflowMode.Auto || ox == OverflowMode.Scroll || ox == OverflowMode.Hidden);
                                y_scrolls = (oy == OverflowMode.Auto || oy == OverflowMode.Scroll || oy == OverflowMode.Hidden);
                            }
                        }
                        const anc_untrans_vx = vp_x[k] - acc_tx[k];
                        const anc_untrans_vy = vp_y[k] - acc_ty[k];
                        if (!found_sp_x && x_scrolls) {
                            sp_left = anc_untrans_vx + anc_box.border_left + anc_box.padding_left;
                            sp_right = anc_untrans_vx + anc_box.rect.width - anc_box.border_right - anc_box.padding_right;
                            found_sp_x = true;
                        }
                        if (!found_sp_y && y_scrolls) {
                            sp_top = anc_untrans_vy + anc_box.border_top + anc_box.padding_top;
                            sp_bottom = anc_untrans_vy + anc_box.rect.height - anc_box.border_bottom - anc_box.padding_bottom;
                            found_sp_y = true;
                        }
                        if (found_sp_x && found_sp_y) {
                            break;
                        }
                    }
                    if (anc_box.position == CssPosition.Fixed) {
                        break;
                    }
                    if (anc_box.position == CssPosition.Absolute) {
                        skip_static_sp = true;
                    }
                }

                // Determine sticky containing block bounds in viewport coordinates
                // (walk up to nearest non-inline, non-contents ancestor; for internal table
                // elements such as td/th/tr/thead/tbody/tfoot, skip internal table wrappers
                // up to the enclosing table box per CSS Positioned Layout 3).
                let cb_left: f32 = -1000000.0;
                let cb_top: f32 = -1000000.0;
                let cb_right: f32 = 1000000.0;
                let cb_bottom: f32 = 1000000.0;
                let cb_is_rtl: bool = false;

                let self_is_table_part = false;
                if (cstyles := dom_ctx.cached_styles) {
                    const nid_u0 = @as(usize, nid);
                    if (nid_u0 < cstyles.len) {
                        const d0 = cstyles[nid_u0].display;
                        self_is_table_part = d0.isTableRowGroup() || d0.isTableRow() || d0.isTableCell();
                    }
                }

                if (i > 0) {
                    let p_idx: usize = i - 1;
                    if (cstyles := dom_ctx.cached_styles) {
                        while (p_idx > 0) {
                            const cand_u = @as(usize, chain[p_idx]);
                            if (cand_u < cstyles.len) {
                                const cst = &cstyles[cand_u];
                                const skip_table_part = self_is_table_part && (cst.display.isTableRowGroup() || cst.display.isTableRow() || cst.display.isTableCell());
                                if (!cst.display.isInline() && !cst.display.isContents() && !skip_table_part) {
                                    break;
                                }
                            } else {
                                break;
                            }
                            p_idx -= 1;
                        }
                    }
                    const p_nid = chain[p_idx];
                    const p_u = @as(usize, p_nid);
                    const p_node = &doc.nodes.items[p_u];
                    const p_box = &lt.boxes.items[p_u];
                    const p_untrans_vx = vp_x[p_idx] - acc_tx[p_idx];
                    const p_untrans_vy = vp_y[p_idx] - acc_ty[p_idx];
                    let p_is_scroller = !p_box.overflow_visible;
                    if (cstyles := dom_ctx.cached_styles) {
                        if (p_u < cstyles.len) {
                            const pst = &cstyles[p_u];
                            cb_is_rtl = (pst.direction == Direction.Rtl);
                            const pox = pst.resolvedOverflowX();
                            const poy = pst.resolvedOverflowY();
                            p_is_scroller = (pox == OverflowMode.Auto || pox == OverflowMode.Scroll || pox == OverflowMode.Hidden ||
                                poy == OverflowMode.Auto || poy == OverflowMode.Scroll || poy == OverflowMode.Hidden);
                        }
                    }
                    if (p_node.hasTag("html") || p_node.hasTag("body")) {
                        cb_left = (p_box.rect.x - acc_tx[p_idx]) + p_box.border_left + p_box.padding_left - win_x;
                        cb_top = (p_box.rect.y - acc_ty[p_idx]) + p_box.border_top + p_box.padding_top - win_y;
                        cb_right = cb_left + @max(p_box.content_width, p_box.scroll_content_width);
                        cb_bottom = cb_top + @max(p_box.content_height, p_box.scroll_content_height);
                    } else if (p_is_scroller) {
                        cb_left = p_untrans_vx + p_box.border_left + p_box.padding_left - node_sx[p_idx];
                        cb_top = p_untrans_vy + p_box.border_top + p_box.padding_top - node_sy[p_idx];
                        cb_right = cb_left + @max(p_box.content_width, p_box.scroll_content_width);
                        cb_bottom = cb_top + @max(p_box.content_height, p_box.scroll_content_height);
                    } else {
                        cb_left = p_untrans_vx + p_box.border_left + p_box.padding_left;
                        cb_top = p_untrans_vy + p_box.border_top + p_box.padding_top;
                        cb_right = cb_left + p_box.content_width;
                        cb_bottom = cb_top + p_box.content_height;
                    }
                }

                const sp_w = @max(0.0, sp_right - sp_left);
                const sp_h = @max(0.0, sp_bottom - sp_top);
                let c_top: f32? = if (box.has_sticky_top) box.sticky_top else null;
                let c_right: f32? = if (box.has_sticky_right) box.sticky_right else null;
                let c_bottom: f32? = if (box.has_sticky_bottom) box.sticky_bottom else null;
                let c_left: f32? = if (box.has_sticky_left) box.sticky_left else null;
                let eff_mt: f32 = box.margin_top;
                let eff_mr: f32 = box.margin_right;
                let eff_mb: f32 = box.margin_bottom;
                let eff_ml: f32 = box.margin_left;
                if (cstyles := dom_ctx.cached_styles) {
                    const nid_u = @as(usize, nid);
                    if (nid_u < cstyles.len) {
                        const nst = &cstyles[nid_u];
                        const font_px: f32 = if (std.math.isFinite(nst.font_size_px) && nst.font_size_px > 0.0) nst.font_size_px else 16.0;
                        if (box.has_sticky_top) c_top = nst.top.resolvePx(sp_h, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                        if (box.has_sticky_right) c_right = nst.right.resolvePx(sp_w, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                        if (box.has_sticky_bottom) c_bottom = nst.bottom.resolvePx(sp_h, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                        if (box.has_sticky_left) c_left = nst.left.resolvePx(sp_w, font_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                        if (nst.margin_top.is_auto) eff_mt = 0.0;
                        if (nst.margin_right.is_auto) eff_mr = 0.0;
                        if (nst.margin_bottom.is_auto) eff_mb = 0.0;
                        if (nst.margin_left.is_auto) eff_ml = 0.0;
                    }
                }
                const constraints = StickyConstraints{
                    top: c_top,
                    right: c_right,
                    bottom: c_bottom,
                    left: c_left,
                };
                if (constraints.hasAny()) {
                    const sticky_box_rect = LayoutRect.new(base_x, base_y, box.rect.width, box.rect.height);
                    const sticky_cb_rect = LayoutRect.new(cb_left, cb_top, cb_right - cb_left, cb_bottom - cb_top);
                    const sticky_sp_rect = LayoutRect.new(sp_left, sp_top, sp_right - sp_left, sp_bottom - sp_top);
                    const sticky_delta = computeStickyOffsetWithMarginsDir(
                        sticky_box_rect,
                        sticky_cb_rect,
                        sticky_sp_rect,
                        constraints,
                        eff_mt,
                        eff_mr,
                        eff_mb,
                        eff_ml,
                        cb_is_rtl,
                    );
                    sticky_dx = sticky_delta[0];
                    sticky_dy = sticky_delta[1];
                }
            }

            vx = base_x + sticky_dx + acc_tx[i];
            vy = base_y + sticky_dy + acc_ty[i];
            cum_sticky_x += sticky_dx;
            cum_sticky_y += sticky_dy;
        }

        vp_x[i] = vx;
        vp_y[i] = vy;

        if (i + 1 < depth) {
            if (!node.hasTag("html") && !node.hasTag("body")) {
                cum_scroll_x += node_sx[i];
                cum_scroll_y += node_sy[i];
                anc_scroll_x += node_sx[i];
                anc_scroll_y += node_sy[i];
            }
        }
    }

    const last_box = &lt.boxes.items[@as(usize, node_id)];
    info.rect = Rect {
        x: vp_x[depth - 1] * run_sx,
        y: vp_y[depth - 1] * run_sy,
        width: last_box.rect.width * run_sx,
        height: last_box.rect.height * run_sy,
        visible: last_box.rect.visible,
    };
    info.anc_scroll_x = anc_scroll_x;
    info.anc_scroll_y = anc_scroll_y;
    return info;
}

@c fn js_element_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (el.dom_ctx.doc.isNodeDisplayNone(el.node_id)) {
        const obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(0.0));
        return obj;
    }
    const global_obj = JS_GetGlobalObject(ctx);
    const fast_val = getOwnDataPropStr(ctx, global_obj, "__capsurf_reconcile_snap_fast");
    const layout_has_all_nodes = if (lt_chk := el.dom_ctx.layout) (lt_chk.boxes.items.len >= el.dom_ctx.doc.nodeCount()) else false;
    const skip_layout_check = !el.dom_ctx.layout_dirty && layout_has_all_nodes && jsToBool(ctx, fast_val);
    JS_FreeValue(ctx, fast_val);
    if (!skip_layout_check) {
        ensureLayoutUpToDate(el.dom_ctx);
    }
    let rect = Rect.zero();
    if (lt := el.dom_ctx.layout) {
        const ignore_val = getOwnDataPropStr(ctx, global_obj, "__capsurf_ignore_sticky");
        const ignore_sticky = jsToBool(ctx, ignore_val);
        JS_FreeValue(ctx, ignore_val);

        const info = computeViewportRect(ctx, el.dom_ctx, lt, el.node_id, ignore_sticky, false);
        // runtime.js subtracts (win_x + anc_scroll_x, win_y + anc_scroll_y) from the returned rect,
        // so return pre-compensated coordinates so the final JS rect equals info.rect exactly.
        rect = Rect {
            x: info.rect.x + info.win_x + info.anc_scroll_x,
            y: info.rect.y + info.win_y + info.anc_scroll_y,
            width: info.rect.width,
            height: info.rect.height,
            visible: info.rect.visible,
        };
    }
    JS_FreeValue(ctx, global_obj);
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(@floatCast(rect.x)));
    * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(@floatCast(rect.y)));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(@floatCast(rect.width)));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(@floatCast(rect.height)));
    * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(@floatCast(rect.x)));
    * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(@floatCast(rect.y)));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(@floatCast(rect.right())));
    * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(@floatCast(rect.bottom())));
    return obj;
}

fn pointInsideNodeClipPath(st: ComputedStyle, r: Rect, px: f32, py: f32, vw: f32, vh: f32): bool {
    if (st.clip_path_inset.has_clip) {
        const cp = st.clip_path_inset;
        const t_px = cp.top.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
        const r_px = cp.right.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
        const b_px = cp.bottom.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
        const l_px = cp.left.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
        if (px < r.x + l_px || px >= r.x + r.width - r_px || py < r.y + t_px || py >= r.y + r.height - b_px) {
            return false;
        }
    }
    if (st.clip_path.kind == ClipPathKind.Circle) {
        const lcx = st.clip_path.cx.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
        const lcy = st.clip_path.cy.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
        const cx = r.x + lcx;
        const cy = r.y + lcy;
        const dx_l = @abs(lcx);
        const dx_r = @abs(r.width - lcx);
        const dy_t = @abs(lcy);
        const dy_b = @abs(r.height - lcy);
        let rad: f32 = 0.0;
        if (st.clip_path.rx.kind == ClipRadiusKind.ClosestSide) {
            rad = @min(@min(dx_l, dx_r), @min(dy_t, dy_b));
        } else if (st.clip_path.rx.kind == ClipRadiusKind.FarthestSide) {
            rad = @max(@max(dx_l, dx_r), @max(dy_t, dy_b));
        } else {
            const diag_ref = @sqrt(r.width * r.width + r.height * r.height) / @sqrt(@as(f32, 2.0));
            rad = @max(0.0, st.clip_path.rx.value.resolvePx(diag_ref, st.font_size_px, 16.0, vw, vh));
        }
        if (rad <= 0.0) return false;
        const dx = px - cx;
        const dy = py - cy;
        if (dx * dx + dy * dy > rad * rad) return false;
    } else if (st.clip_path.kind == ClipPathKind.Ellipse) {
        const lcx = st.clip_path.cx.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
        const lcy = st.clip_path.cy.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
        const cx = r.x + lcx;
        const cy = r.y + lcy;
        const dx_l = @abs(lcx);
        const dx_r = @abs(r.width - lcx);
        const dy_t = @abs(lcy);
        const dy_b = @abs(r.height - lcy);
        let rx: f32 = 0.0;
        let ry: f32 = 0.0;
        if (st.clip_path.rx.kind == ClipRadiusKind.ClosestSide) {
            rx = @min(dx_l, dx_r);
        } else if (st.clip_path.rx.kind == ClipRadiusKind.FarthestSide) {
            rx = @max(dx_l, dx_r);
        } else {
            rx = @max(0.0, st.clip_path.rx.value.resolvePx(r.width, st.font_size_px, 16.0, vw, vh));
        }
        if (st.clip_path.ry.kind == ClipRadiusKind.ClosestSide) {
            ry = @min(dy_t, dy_b);
        } else if (st.clip_path.ry.kind == ClipRadiusKind.FarthestSide) {
            ry = @max(dy_t, dy_b);
        } else {
            ry = @max(0.0, st.clip_path.ry.value.resolvePx(r.height, st.font_size_px, 16.0, vw, vh));
        }
        if (rx <= 0.0 || ry <= 0.0) return false;
        const nx = (px - cx) / rx;
        const ny = (py - cy) / ry;
        if (nx * nx + ny * ny > 1.0) return false;
    } else if (st.clip_path.kind == ClipPathKind.Polygon) {
        const cnt = @min(@as(usize, st.clip_path.point_count), 32);
        if (cnt < 3) return false;
        if (st.clip_path.fill_rule_evenodd) {
            let inside = false;
            let i: usize = 0;
            let j: usize = cnt - 1;
            while (i < cnt) : (i += 1) {
                const xi = r.x + st.clip_path.points[i].x.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
                const yi = r.y + st.clip_path.points[i].y.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
                const xj = r.x + st.clip_path.points[j].x.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
                const yj = r.y + st.clip_path.points[j].y.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
                if ((yi > py) != (yj > py)) {
                    const intersect_x = xj + (py - yj) * (xi - xj) / (yi - yj);
                    if (px < intersect_x) {
                        inside = !inside;
                    }
                }
                j = i;
            }
            if (!inside) return false;
        } else {
            let winding: i32 = 0;
            let i: usize = 0;
            let j: usize = cnt - 1;
            while (i < cnt) : (i += 1) {
                const xj = r.x + st.clip_path.points[j].x.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
                const yj = r.y + st.clip_path.points[j].y.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
                const xi = r.x + st.clip_path.points[i].x.resolvePx(r.width, st.font_size_px, 16.0, vw, vh);
                const yi = r.y + st.clip_path.points[i].y.resolvePx(r.height, st.font_size_px, 16.0, vw, vh);
                if (yj <= py) {
                    if (yi > py) {
                        const cross = (xi - xj) * (py - yj) - (px - xj) * (yi - yj);
                        if (cross > 0.0) winding += 1;
                    }
                } else {
                    if (yi <= py) {
                        const cross = (xi - xj) * (py - yj) - (px - xj) * (yi - yj);
                        if (cross < 0.0) winding -= 1;
                    }
                }
                j = i;
            }
            if (winding == 0) return false;
        }
    }
    return true;
}

@c fn js_caret_pos_get_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const rng = JS_GetPropertyStr(ctx, this_val, "__range");
    defer JS_FreeValue(ctx, rng);
    if (rng.tag != JS_TAG_NULL && !jsIsUndefined(rng) && jsIsObject(rng)) {
        const fn_v = JS_GetPropertyStr(ctx, rng, "getBoundingClientRect");
        defer JS_FreeValue(ctx, fn_v);
        if (JS_IsFunction(ctx, fn_v)) {
            let no_args: [1]JSValue = [jsUndefined()];
            return unsafe { JS_Call(ctx, fn_v, rng, 0, @ptrCast(&no_args[0])) };
        }
    }
    return jsNull();
}

@c fn js_document_caret_position_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return jsNull();
    let px_f64: f64 = 0.0;
    let py_f64: f64 = 0.0;
    if (JS_ToFloat64(ctx, &px_f64, unsafe { argv[0] }) != 0 || JS_ToFloat64(ctx, &py_f64, unsafe { argv[1] }) != 0) {
        return jsNull();
    }
    if (!std.math.isFinite(px_f64) || !std.math.isFinite(py_f64)) return jsNull();

    const crf_fn = JS_GetPropertyStr(ctx, this_val, "caretRangeFromPoint");
    defer JS_FreeValue(ctx, crf_fn);
    if (JS_IsFunction(ctx, crf_fn)) {
        let call_args: [2]JSValue = [jsFloat(px_f64), jsFloat(py_f64)];
        const rng = JS_Call(ctx, crf_fn, this_val, 2, unsafe { @ptrCast(&call_args[0]) });
        if (jsIsException(rng)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsNull();
        }
        if (rng.tag == JS_TAG_NULL || jsIsUndefined(rng)) {
            JS_FreeValue(ctx, rng);
            return jsNull();
        }
        const offset_node = JS_GetPropertyStr(ctx, rng, "startContainer");
        const offset_val = JS_GetPropertyStr(ctx, rng, "startOffset");
        const res = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, res, "offsetNode", offset_node);
        * = JS_SetPropertyStr(ctx, res, "offset", offset_val);
        * = JS_SetPropertyStr(ctx, res, "__range", rng);
        defineMethod(ctx, res, "getClientRect", js_caret_pos_get_client_rect, 0);
        return res;
    }

    const efp_fn = JS_GetPropertyStr(ctx, this_val, "elementFromPoint");
    defer JS_FreeValue(ctx, efp_fn);
    if (JS_IsFunction(ctx, efp_fn)) {
        let call_args: [2]JSValue = [jsFloat(px_f64), jsFloat(py_f64)];
        const el = JS_Call(ctx, efp_fn, this_val, 2, unsafe { @ptrCast(&call_args[0]) });
        if (jsIsException(el)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsNull();
        }
        if (el.tag == JS_TAG_NULL || jsIsUndefined(el)) {
            JS_FreeValue(ctx, el);
            return jsNull();
        }
        const fc = JS_GetPropertyStr(ctx, el, "firstChild");
        let node = el;
        if (fc.tag != JS_TAG_NULL && !jsIsUndefined(fc)) {
            JS_FreeValue(ctx, el);
            node = fc;
        } else {
            JS_FreeValue(ctx, fc);
        }
        const res = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, res, "offsetNode", node);
        * = JS_SetPropertyStr(ctx, res, "offset", jsInt(0));
        defineMethod(ctx, res, "getClientRect", js_caret_pos_get_client_rect, 0);
        return res;
    }
    return jsNull();
}

@c fn js_document_element_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return jsNull();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let px_f64: f64 = 0.0;
    let py_f64: f64 = 0.0;
    if (JS_ToFloat64(ctx, &px_f64, unsafe { argv[0] }) != 0 || JS_ToFloat64(ctx, &py_f64, unsafe { argv[1] }) != 0) {
        return jsNull();
    }
    if (std.math.isNan(px_f64) || std.math.isNan(py_f64)) return jsNull();
    const px: f32 = @floatCast(px_f64);
    const py: f32 = @floatCast(py_f64);

    ensureLayoutUpToDate(dom_ctx);
    const styles_opt = ensureComputedStylesCached(dom_ctx);
    if (lt := dom_ctx.layout) {
        if (px < 0.0 || py < 0.0 || px >= lt.viewport_width || py >= lt.viewport_height) {
            return jsNull();
        }
        const doc = dom_ctx.doc;
        let best_node: NodeId = NULL_NODE;
        let best_sc_root: NodeId = NULL_NODE;
        let best_sc_z: i32 = -2147483647;
        let best_sc_pos: i32 = -1;
        let best_sc_float: i32 = -1;
        let best_local_z: i32 = -2147483647;
        let best_local_pos: i32 = -1;
        let best_chain: [64]NodeId = [NULL_NODE; 64];
        let best_depth: usize = 0;

        let stack: [512]NodeId = [NULL_NODE; 512];
        let sp: usize = 0;
        if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < doc.nodes.items.len) {
            stack[sp] = doc.root_element;
            sp += 1;
        }
        let steps: usize = 0;
        while (sp > 0 && steps < 65536) : (steps += 1) {
            sp -= 1;
            const node_id = stack[sp];
            const nid: usize = @as(usize, node_id);
            if (node_id == NULL_NODE || nid >= doc.nodes.items.len || nid >= lt.boxes.items.len) continue;
            const node = &doc.nodes.items[nid];
            if (node.next_sibling != NULL_NODE && sp < 512) {
                stack[sp] = node.next_sibling;
                sp += 1;
            }
            if (node.first_child != NULL_NODE && sp < 512) {
                stack[sp] = node.first_child;
                sp += 1;
            }
            if (node.node_type != NodeType.Element) continue;
            if (node.hasTag("head") || node.hasTag("style") || node.hasTag("script") || node.hasTag("title") || node.hasTag("meta") || node.hasTag("link")) continue;
            const box = &lt.boxes.items[nid];
            if (box.pointer_events_none) continue;
            let hit_self = box.rect.visible && box.rect.width > 0.0 && box.rect.height > 0.0;
            let r = Rect{};
            if (hit_self) {
                const info = computeViewportRect(ctx, dom_ctx, lt, node_id, false, true);
                r = info.rect;
                if (px < @floor(r.x) || px >= @ceil(r.x + r.width) || py < @floor(r.y) || py >= @ceil(r.y + r.height)) {
                    hit_self = false;
                } else if (cs_slice := dom_ctx.cached_styles) {
                    if (nid < cs_slice.len) {
                        if (!pointInsideNodeClipPath(cs_slice[nid], r, px, py, lt.viewport_width, lt.viewport_height)) hit_self = false;
                    }
                }
            }
            if (!hit_self) {
                // Check ::before / ::after pseudo-element box attributed to this host element
                if (cs_slice := dom_ctx.cached_styles) {
                    if (nid < cs_slice.len) {
                        const st = cs_slice[nid];
                        const has_pseudo = st.has_before_content || st.has_after_content;
                        if (has_pseudo && !st.display.isNone()) {
                            const pinfo = computeViewportRect(ctx, dom_ctx, lt, node_id, false, true);
                            const base_r = pinfo.rect;
                            let pw: f32 = base_r.width;
                            let ph: f32 = base_r.height;
                            let before_not_none = true;
                            if (bd := st.before_display) {
                                before_not_none = !bd.isNone();
                            }
                            const before_vis = st.before_visibility ?? st.visibility;
                            if (st.has_before_content && before_not_none && before_vis == Visibility.Visible) {
                                let bst = st;
                                if (bfs := st.before_font_size_px) bst.font_size_px = bfs;
                                if (st.before_line_height_is_normal) {
                                    bst.has_line_height = false;
                                    bst.line_height_is_number = false;
                                    bst.line_height_number = 0.0;
                                    bst.line_height_px = 0.0;
                                } else if (blh := st.before_line_height_px) {
                                    bst.has_line_height = true;
                                    bst.line_height_is_number = false;
                                    bst.line_height_px = blh;
                                }
                                const b_pad_l = st.before_padding_left.resolvePx(base_r.width, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const b_pad_r = st.before_padding_right.resolvePx(base_r.width, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const b_pad_t = st.before_padding_top.resolvePx(base_r.height, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const b_pad_b = st.before_padding_bottom.resolvePx(base_r.height, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                let bw: f32 = if (st.before_content_len > 0) LayoutTree.measureTextSegmentWithTabs(st.getBeforeContent(), &bst, 0.0) else 0.0;
                                let bh: f32 = if (st.before_content_len > 0) bst.resolvedLineHeight() else 0.0;
                                if (!st.before_width.is_auto) {
                                    bw = st.before_width.resolvePx(base_r.width, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                }
                                if (!st.before_height.is_auto) {
                                    bh = st.before_height.resolvePx(base_r.height, bst.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                }
                                pw = @max(pw, bw + b_pad_l + b_pad_r + st.before_border_left + st.before_border_right);
                                ph = @max(ph, bh + b_pad_t + b_pad_b + st.before_border_top + st.before_border_bottom);
                            }
                            let after_not_none = true;
                            if (ad := st.after_display) {
                                after_not_none = !ad.isNone();
                            }
                            const after_vis = st.after_visibility ?? st.visibility;
                            if (st.has_after_content && after_not_none && after_vis == Visibility.Visible) {
                                let ast = st;
                                if (afs := st.after_font_size_px) ast.font_size_px = afs;
                                if (st.after_line_height_is_normal) {
                                    ast.has_line_height = false;
                                    ast.line_height_is_number = false;
                                    ast.line_height_number = 0.0;
                                    ast.line_height_px = 0.0;
                                } else if (alh := st.after_line_height_px) {
                                    ast.has_line_height = true;
                                    ast.line_height_is_number = false;
                                    ast.line_height_px = alh;
                                }
                                const a_pad_l = st.after_padding_left.resolvePx(base_r.width, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const a_pad_r = st.after_padding_right.resolvePx(base_r.width, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const a_pad_t = st.after_padding_top.resolvePx(base_r.height, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                const a_pad_b = st.after_padding_bottom.resolvePx(base_r.height, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                let aw: f32 = if (st.after_content_len > 0) LayoutTree.measureTextSegmentWithTabs(st.getAfterContent(), &ast, 0.0) else 0.0;
                                let ah: f32 = if (st.after_content_len > 0) ast.resolvedLineHeight() else 0.0;
                                if (!st.after_width.is_auto) {
                                    aw = st.after_width.resolvePx(base_r.width, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                }
                                if (!st.after_height.is_auto) {
                                    ah = st.after_height.resolvePx(base_r.height, ast.font_size_px, lt.root_font_px, lt.viewport_width, lt.viewport_height);
                                }
                                pw = @max(pw, aw + a_pad_l + a_pad_r + st.after_border_left + st.after_border_right);
                                ph = @max(ph, ah + a_pad_t + a_pad_b + st.after_border_top + st.after_border_bottom);
                            }
                            if (pw > 0.0 && ph > 0.0 &&
                                px >= @floor(base_r.x) && px < @ceil(base_r.x + pw) &&
                                py >= @floor(base_r.y) && py < @ceil(base_r.y + ph)) {
                                const pseudo_r = Rect{ x: base_r.x, y: base_r.y, width: pw, height: ph, visible: true };
                                if (pointInsideNodeClipPath(st, pseudo_r, px, py, lt.viewport_width, lt.viewport_height)) {
                                    hit_self = true;
                                }
                            }
                        }
                    }
                }
            }
            if (!hit_self) {
                // IB-split inline elements (e.g. <a><div>...</div></a>) wrap block children whose
                // margin boxes remain part of the inline element's hit-test region.
                let is_inline = false;
                if (cs_slice := dom_ctx.cached_styles) {
                    if (nid < cs_slice.len) is_inline = cs_slice[nid].display.isInline();
                }
                if (!is_inline) continue;
                let hit_ib_child = false;
                let cid = node.first_child;
                while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
                    const cnode = &doc.nodes.items[@as(usize, cid)];
                    const cnid = @as(usize, cid);
                    if (cnode.node_type == NodeType.Element && cnid < lt.boxes.items.len) {
                        const cbox = &lt.boxes.items[cnid];
                        let child_is_block = true;
                        if (cs_slice := dom_ctx.cached_styles) {
                            if (cnid < cs_slice.len && cs_slice[cnid].display.isInline()) child_is_block = false;
                        }
                        if (child_is_block && cbox.rect.visible && !cbox.pointer_events_none) {
                            const cinfo = computeViewportRect(ctx, dom_ctx, lt, cid, false, true);
                            const cr = cinfo.rect;
                            const mx0 = cr.x - cbox.margin_left;
                            const my0 = cr.y - cbox.margin_top;
                            const mx1 = cr.x + cr.width + cbox.margin_right;
                            const my1 = cr.y + cr.height + cbox.margin_bottom;
                            if (mx1 > mx0 && my1 > my0 && px >= @floor(mx0) && px < @ceil(mx1) && py >= @floor(my0) && py < @ceil(my1)) {
                                hit_ib_child = true;
                                break;
                            }
                        }
                    }
                    cid = cnode.next_sibling;
                }
                if (!hit_ib_child) continue;
            }

            // Build ancestor chain (from root down to node_id) for overflow clipping & stacking context
            let chain: [64]NodeId = [NULL_NODE; 64];
            let depth: usize = 0;
            let cur_a = node_id;
            while (cur_a != NULL_NODE && @as(usize, cur_a) < doc.nodes.items.len && @as(usize, cur_a) < lt.boxes.items.len && depth < 64) {
                chain[depth] = cur_a;
                depth += 1;
                cur_a = doc.nodes.items[@as(usize, cur_a)].parent;
            }
            // Reverse chain so chain[0] is outermost ancestor, chain[depth - 1] is node_id
            let li: usize = 0;
            while (li < depth / 2) : (li += 1) {
                const tmp = chain[li];
                chain[li] = chain[depth - 1 - li];
                chain[depth - 1 - li] = tmp;
            }

            // Check ancestor overflow clipping (fixed escapes all ancestor clips)
            let clipped = false;
            if (box.position != CssPosition.Fixed) {
                let ci: usize = depth;
                while (ci > 1) {
                    ci -= 1;
                    const anc = chain[ci - 1];
                    const child_id = chain[ci];
                    if (lt.boxes.items[@as(usize, child_id)].position == CssPosition.Fixed) {
                        break;
                    }
                    const anc_node = &doc.nodes.items[@as(usize, anc)];
                    const anc_box = &lt.boxes.items[@as(usize, anc)];
                    if (anc_node.node_type == NodeType.Element && !anc_node.hasTag("html") && !anc_node.hasTag("body") && !anc_box.overflow_visible) {
                        const ar = computeViewportRect(ctx, dom_ctx, lt, anc, false, true).rect;
                        if (px < ar.x || px >= ar.x + ar.width || py < ar.y || py >= ar.y + ar.height) {
                            clipped = true;
                            break;
                        }
                    }
                    if (cs_slice := dom_ctx.cached_styles) {
                        const anc_idx = @as(usize, anc);
                        if (anc_idx < cs_slice.len) {
                            const anc_st = cs_slice[anc_idx];
                            if (anc_st.clip_path_inset.has_clip || anc_st.clip_path.kind != ClipPathKind.None) {
                                const ar_cp = computeViewportRect(ctx, dom_ctx, lt, anc, false, true).rect;
                                if (!pointInsideNodeClipPath(anc_st, ar_cp, px, py, lt.viewport_width, lt.viewport_height)) {
                                    clipped = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            if (clipped) continue;

            // Compute CSS stacking order:
            // Positioned elements (fixed/absolute/relative/sticky) share the same layer (1) when z-index is auto;
            // descendants inherit their positioned/stacking-context ancestor's layer.
            let sc_root: NodeId = NULL_NODE;
            let sc_z: i32 = 0;
            let sc_pos: i32 = 0;
            let sc_float: i32 = 0;
            let local_z: i32 = 0;
            let local_pos: i32 = 0;
            let ci2: usize = 0;
            while (ci2 < depth) : (ci2 += 1) {
                const aid = chain[ci2];
                const anode = &doc.nodes.items[@as(usize, aid)];
                if (anode.node_type != NodeType.Element || anode.hasTag("html") || anode.hasTag("body")) continue;
                const abox = &lt.boxes.items[@as(usize, aid)];
                const is_pos = (abox.position != CssPosition.Static);
                const is_float = if (styles := styles_opt) (@as(usize, aid) < styles.len && styles[@as(usize, aid)].float_mode != FloatMode.None) else false;
                if (sc_root == NULL_NODE) {
                    if (is_pos) sc_pos = 1;
                    if (is_float) sc_float = 1;
                    if (abox.creates_stacking_context) {
                        sc_root = aid;
                        sc_z = if (abox.has_z_index) abox.z_index else 0;
                    }
                } else {
                    if (is_pos) local_pos = 1;
                    if (abox.has_z_index) local_z = abox.z_index;
                }
            }

            let wins = false;
            if (best_node == NULL_NODE) {
                wins = true;
            } else if (sc_z != best_sc_z) {
                wins = (sc_z > best_sc_z);
            } else if (sc_pos != best_sc_pos) {
                wins = (sc_pos > best_sc_pos);
            } else if (sc_pos == 0 && sc_float != best_sc_float) {
                wins = (sc_float > best_sc_float);
            } else if (sc_root != NULL_NODE && sc_root == best_sc_root && local_z != best_local_z) {
                wins = (local_z > best_local_z);
            } else if (sc_root != NULL_NODE && sc_root == best_sc_root && local_pos != best_local_pos) {
                wins = (local_pos > best_local_pos);
            } else {
                // Same stacking level: compare CSS `order` at the lowest common flex/grid ancestor,
                // falling back to DOM tree order (later node wins).
                wins = true;
                if (styles := styles_opt) {
                    const min_d = if (depth < best_depth) depth else best_depth;
                    let k: usize = 0;
                    while (k < min_d && chain[k] == best_chain[k]) : (k += 1) {}
                    if (k > 0 && k < depth && k < best_depth) {
                        const lca = @as(usize, chain[k - 1]);
                        const anc_new = @as(usize, chain[k]);
                        const anc_best = @as(usize, best_chain[k]);
                        if (lca < styles.len && anc_new < styles.len && anc_best < styles.len) {
                            if (styles[lca].display.isFlex() || styles[lca].display.isGrid()) {
                                const ord_new = styles[anc_new].order;
                                const ord_best = styles[anc_best].order;
                                if (ord_new != ord_best) {
                                    wins = (ord_new > ord_best);
                                }
                            }
                        }
                    }
                }
            }

            if (wins) {
                best_node = node_id;
                best_sc_root = sc_root;
                best_sc_z = sc_z;
                best_sc_pos = sc_pos;
                best_sc_float = sc_float;
                best_local_z = local_z;
                best_local_pos = local_pos;
                best_depth = depth;
                let bi: usize = 0;
                while (bi < depth) : (bi += 1) {
                    best_chain[bi] = chain[bi];
                }
            }
        }

        if (best_node != NULL_NODE) {
            return createJsElement(ctx, dom_ctx, best_node);
        }
    }
    return jsNull();
}

@c fn js_element_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsNewString(ctx, node.id_attr);
}

@c fn js_element_set_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_id = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(new_id); }
    const new_id_dup = el.dom_ctx.doc.allocString(new_id) catch new_id;
    el.dom_ctx.doc.setAttribute(el.node_id, "id", new_id_dup);
    el.dom_ctx.recordAttrModified(el.node_id, "id", new_id_dup);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsNewString(ctx, node.class_attr);
}

@c fn js_element_set_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_cls = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(new_cls); }
    const new_cls_dup = el.dom_ctx.doc.allocString(new_cls) catch new_cls;
    el.dom_ctx.doc.setAttribute(el.node_id, "class", new_cls_dup);
    el.dom_ctx.recordAttrModified(el.node_id, "class", new_cls_dup);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_node_set_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc >= 1 && jsIsObject(this_val)) {
        * = JS_DefinePropertyValueStr(ctx, this_val, "nodeType", JS_DupValue(ctx, unsafe { argv[0] }), 3);
    }
    return jsUndefined();
}

@c fn js_element_get_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsInt(1);
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    switch (node.node_type) {
        NodeType.Document => return jsInt(9),
        NodeType.Element => return jsInt(1),
        NodeType.Text => return jsInt(3),
        NodeType.Comment => return jsInt(8),
        NodeType.ProcessingInstruction => return jsInt(7),
        NodeType.DocumentFragment => return jsInt(11),
    }
}

@c fn js_element_get_owner_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (JS_GetOpaque(this_val, g_document_class_id) != null) return jsNull();
    const od = getOwnDataPropStr(ctx, this_val, "_ownerDocument");
    if (jsIsObject(od)) return od;
    JS_FreeValue(ctx, od);
    const g = JS_GetGlobalObject(ctx);
    const doc = JS_GetPropertyStr(ctx, g, "document");
    JS_FreeValue(ctx, g);
    return doc;
}

@tls let g_tag_ctx_key: usize = 0;
@tls let g_tag_ns_atom: u32 = 0;
@tls let g_tag_owner_doc_atom: u32 = 0;
@tls let g_tag_ct_atom: u32 = 0;
@tls let g_tag_doc_atom: u32 = 0;

fn ensureTagNameAtoms(ctx: *JSContext) {
    const ck = unsafe { @intFromPtr(ctx) };
    if (g_tag_ctx_key != ck || g_tag_ns_atom == 0) {
        g_tag_ctx_key = ck;
        g_tag_ns_atom = JS_NewAtom(ctx, "_namespaceURI");
        g_tag_owner_doc_atom = JS_NewAtom(ctx, "_ownerDocument");
        g_tag_ct_atom = JS_NewAtom(ctx, "_contentType");
        g_tag_doc_atom = JS_NewAtom(ctx, "document");
    }
}

fn getOwnDataPropAtom(ctx: *JSContext, obj: JSValue, atom: u32): JSValue {
    let desc: JSPropertyDescriptor = undefined;
    const rc = JS_GetOwnProperty(ctx, &desc, obj, atom);
    if (rc < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    if (rc == 0) {
        return jsUndefined();
    }
    JS_FreeValue(ctx, desc.getter);
    JS_FreeValue(ctx, desc.setter);
    if ((desc.flags & (1 << 4)) != 0) {
        JS_FreeValue(ctx, desc.value);
        return jsUndefined();
    }
    return desc.value;
}

@c fn js_element_get_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const doc = el.dom_ctx.doc;
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.node_type == NodeType.Element && (std.ascii.eqlIgnoreCase(node.tag_name, "svg") || std.ascii.eqlIgnoreCase(node.tag_name, "math"))) {
        return jsNewString(ctx, node.tag_name);
    }
    ensureTagNameAtoms(ctx);
    let is_html_ns = true;
    let explicit_ns = false;
    const ns_prop = getOwnDataPropAtom(ctx, this_val, g_tag_ns_atom);
    if (ns_prop.tag == -7) {
        explicit_ns = true;
        let ns_len: usize = 0;
        const ns_cstr = JS_ToCStringLen2(ctx, &ns_len, ns_prop, 0);
        if (ns_cstr != null) {
            const ns_slice = unsafe { ns_cstr.?[0..ns_len] };
            if (!std.mem.eql(u8, ns_slice, "http://www.w3.org/1999/xhtml")) {
                is_html_ns = false;
            }
            JS_FreeCString(ctx, ns_cstr.?);
        }
    } else if (ns_prop.tag == JS_TAG_NULL) {
        explicit_ns = true;
        is_html_ns = false;
    }
    JS_FreeValue(ctx, ns_prop);
    if (is_html_ns && !explicit_ns) {
        let owner_doc = getOwnDataPropAtom(ctx, this_val, g_tag_owner_doc_atom);
        let used_main_doc = false;
        let main_doc = jsUndefined();
        if (owner_doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, owner_doc);
            const g = JS_GetGlobalObject(ctx);
            owner_doc = JS_GetProperty(ctx, g, g_tag_doc_atom);
            JS_FreeValue(ctx, g);
            main_doc = owner_doc;
            used_main_doc = true;
        }
        if (owner_doc.tag == JS_TAG_OBJECT) {
            const ct = getOwnDataPropAtom(ctx, owner_doc, g_tag_ct_atom);
            if (ct.tag == -7) {
                let ct_len: usize = 0;
                const ct_cstr = JS_ToCStringLen2(ctx, &ct_len, ct, 0);
                if (ct_cstr != null) {
                    const ct_slice = unsafe { ct_cstr.?[0..ct_len] };
                    if (ct_slice.len > 0 && !std.mem.eql(u8, ct_slice, "text/html")) {
                        is_html_ns = false;
                    }
                    JS_FreeCString(ctx, ct_cstr.?);
                }
                JS_FreeValue(ctx, ct);
            } else {
                JS_FreeValue(ctx, ct);
                if (!used_main_doc) {
                    const g = JS_GetGlobalObject(ctx);
                    const g_doc = JS_GetProperty(ctx, g, g_tag_doc_atom);
                    JS_FreeValue(ctx, g);
                    const is_main = (g_doc.tag == JS_TAG_OBJECT && unsafe { owner_doc.u.uint64 == g_doc.u.uint64 });
                    JS_FreeValue(ctx, g_doc);
                    if (!is_main) {
                        const ct_get = JS_GetPropertyStr(ctx, owner_doc, "contentType");
                        if (ct_get.tag == -7) {
                            let ct_len: usize = 0;
                            const ct_cstr = JS_ToCStringLen2(ctx, &ct_len, ct_get, 0);
                            if (ct_cstr != null) {
                                const ct_slice = unsafe { ct_cstr.?[0..ct_len] };
                                if (ct_slice.len > 0 && !std.mem.eql(u8, ct_slice, "text/html")) {
                                    is_html_ns = false;
                                }
                                JS_FreeCString(ctx, ct_cstr.?);
                            }
                        }
                        JS_FreeValue(ctx, ct_get);
                    }
                }
            }
        }
        JS_FreeValue(ctx, owner_doc);
        * = main_doc;
    }
    if (is_html_ns) {
        let cur_id = el.node_id;
        let depth: usize = 0;
        while (cur_id != NULL_NODE && @as(usize, cur_id) < doc.nodes.items.len && depth < 64) : (depth += 1) {
            const cn = &doc.nodes.items[@as(usize, cur_id)];
            if (cn.node_type == NodeType.Element) {
                if (std.ascii.eqlIgnoreCase(cn.tag_name, "svg") || std.ascii.eqlIgnoreCase(cn.tag_name, "math")) {
                    is_html_ns = false;
                    break;
                }
                if (cur_id != el.node_id && std.ascii.eqlIgnoreCase(cn.tag_name, "foreignobject")) {
                    break;
                }
            }
            cur_id = cn.parent;
        }
    }
    if (!is_html_ns) {
        return jsNewString(ctx, node.tag_name);
    }
    let buf: [64]u8 = [0; 64];
    const len = @min(node.tag_name.len, buf.len);
    let i: usize = 0;
    while (i < len) : (i += 1) {
        buf[i] = std.ascii.toUpper(node.tag_name[i]);
    }
    return jsNewString(ctx, buf[0..len]);
}

@c fn js_element_get_node_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
        if (node.node_type == NodeType.Text || node.node_type == NodeType.Comment || node.node_type == NodeType.ProcessingInstruction) {
            return jsNewString(ctx, node.text_content);
        }
    }
    return jsNull();
}

@c fn js_element_set_node_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const ntype = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].node_type;
        if (ntype == NodeType.Text || ntype == NodeType.Comment || ntype == NodeType.ProcessingInstruction) {
            return js_element_set_text_content(ctx, this_val, argc, argv);
        }
    }
    return jsUndefined();
}

@c fn js_element_get_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const text = getNodeText(el.dom_ctx.doc, el.node_id);
    return jsNewString(ctx, text);
}

@c fn js_element_set_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_text = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(new_text); }
    const new_text_dup = el.dom_ctx.doc.allocString(new_text) catch new_text;
    if (@as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const ntype = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].node_type;
        if (ntype == NodeType.Text || ntype == NodeType.Comment || ntype == NodeType.ProcessingInstruction) {
            el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].text_content = new_text_dup;
            el.dom_ctx.doc.mutation_seq +%= 1;
            el.dom_ctx.style_version +%= 1;
            el.dom_ctx.recordCharDataModified(el.node_id, new_text_dup);
            el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
            return jsUndefined();
        }
    }
    setNodeText(el.dom_ctx.doc, el.node_id, new_text_dup);
    el.dom_ctx.recordInnerHtmlRebuilt(el.node_id);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const html = el.dom_ctx.doc.getInnerHtml(el.node_id) catch return jsNewString(ctx, "");
    defer unsafe { el.dom_ctx.doc.allocator.free(html); }
    return jsNewString(ctx, html);
}

@c fn js_element_set_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let ns_hint: u8 = 0;
    const ns_prop = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
    if (ns_prop.tag == -7) {
        let ns_len: usize = 0;
        const ns_cstr = JS_ToCStringLen2(ctx, &ns_len, ns_prop, 0);
        if (ns_cstr != null) {
            const ns_slice = unsafe { ns_cstr.?[0..ns_len] };
            if (std.mem.eql(u8, ns_slice, "http://www.w3.org/2000/svg")) {
                ns_hint = 1;
            } else if (std.mem.eql(u8, ns_slice, "http://www.w3.org/1998/Math/MathML")) {
                ns_hint = 2;
            } else if (std.mem.eql(u8, ns_slice, "http://www.w3.org/1999/xhtml")) {
                ns_hint = 3;
            }
            JS_FreeCString(ctx, ns_cstr.?);
        }
    }
    JS_FreeValue(ctx, ns_prop);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_NULL) {
        el.dom_ctx.doc.setInnerHtmlWithNs(el.node_id, "", ns_hint) catch return jsUndefined();
    } else {
        const html = jsToSlice(ctx, arg0);
        defer unsafe { std.heap.c_allocator.free(html); }
        el.dom_ctx.doc.setInnerHtmlWithNs(el.node_id, html, ns_hint) catch return jsUndefined();
    }
    el.dom_ctx.recordInnerHtmlRebuilt(el.node_id);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_outer_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const html = el.dom_ctx.doc.getOuterHtml(el.node_id) catch return jsNewString(ctx, "");
    defer unsafe { el.dom_ctx.doc.allocator.free(html); }
    return jsNewString(ctx, html);
}

@c fn js_element_clone_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let deep = false;
    if (argc >= 1) {
        deep = jsToBool(ctx, unsafe { argv[0] });
    }
    const clone_id = el.dom_ctx.doc.cloneNode(el.node_id, deep) catch return jsNull();
    if (clone_id == NULL_NODE) return jsNull();
    const clone_js = createJsElement(ctx, el.dom_ctx, clone_id);
    if (clone_js.tag == JS_TAG_OBJECT) {
        const cn = el.dom_ctx.doc.nodes.items[@as(usize, clone_id)].cryptographic_nonce;
        if (cn.len > 0) {
            const cn_js = jsNewString(ctx, cn);
            * = JS_DefinePropertyValueStr(ctx, clone_js, "_cryptographicNonce", cn_js, 3);
        }
    }
    return clone_js;
}

@c fn js_element_get_attribute_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const names = el.dom_ctx.doc.getAttributeNames(el.node_id) catch return JS_NewArray(ctx);
    defer unsafe { el.dom_ctx.doc.allocator.free(names); }
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < names.len) : (i += 1) {
        const item_str = jsNewString(ctx, names[i]);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), item_str);
    }
    return arr;
}

fn bumpDomMutationEpoch(ctx: *JSContext) {
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const ep_val = getOwnDataPropStr(ctx, global_obj, "__capsurf_domMutationEpoch");
    defer JS_FreeValue(ctx, ep_val);
    let ep: i32 = 0;
    * = JS_ToInt32(ctx, &ep, ep_val);
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_domMutationEpoch", jsInt(ep + 1));
}

fn matchesXmlnsPrefixOnAncestors(doc: *Document, node_id: NodeId, prefix: []const u8, target_ns: []const u8): bool {
    if (prefix.len == 0 || target_ns.len == 0) return false;
    let cur_id = node_id;
    let depth: usize = 0;
    while (cur_id != NULL_NODE && @as(usize, cur_id) < doc.nodes.items.len && depth < 64) : (depth += 1) {
        const n = &doc.nodes.items[@as(usize, cur_id)];
        if (n.node_type == NodeType.Element) {
            let ai: usize = 0;
            while (ai < n.attr_count) : (ai += 1) {
                const aname = n.attrs[ai].name;
                if (aname.len == 6 + prefix.len && std.mem.startsWith(u8, aname, "xmlns:") && std.mem.eql(u8, aname[6..], prefix)) {
                    return std.mem.eql(u8, n.attrs[ai].value, target_ns);
                }
            }
        }
        cur_id = n.parent;
    }
    return false;
}

fn findAttrIndexByAncestorXmlns(doc: *Document, node_id: NodeId, ns: []const u8, local_name: []const u8): usize? {
    if (ns.len == 0) return null;
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return null;
    const node = &doc.nodes.items[@as(usize, node_id)];
    let i: usize = 0;
    while (i < node.attr_count) : (i += 1) {
        if (node.attrs[i].namespace.len > 0) continue;
        const aname = node.attrs[i].name;
        if (colon := std.mem.indexOfScalar(u8, aname, ':')) {
            const pfx = aname[0..colon];
            const loc = aname[colon + 1 ..];
            if (std.mem.eql(u8, loc, local_name) && matchesXmlnsPrefixOnAncestors(doc, node_id, pfx, ns)) {
                return i;
            }
        }
    }
    return null;
}

@c fn js_element_get_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let ns: []const u8 = "";
    let free_ns = false;
    if (unsafe { argv[0] }.tag != JS_TAG_NULL && unsafe { argv[0] }.tag != JS_TAG_UNDEFINED) {
        ns = jsToSlice(ctx, unsafe { argv[0] });
        free_ns = true;
    }
    defer {
        if (free_ns) unsafe { std.heap.c_allocator.free(ns); }
    }

    const local_name = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(local_name); }

    if (val := el.dom_ctx.doc.getAttributeNS(el.node_id, ns, local_name)) {
        return jsNewString(ctx, val);
    }
    if (ns.len > 0) {
        if (idx := findAttrIndexByAncestorXmlns(el.dom_ctx.doc, el.node_id, ns, local_name)) {
            return jsNewString(ctx, el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].attrs[idx].value);
        }
    }
    return jsNull();
}

@c fn js_element_has_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsFalse();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFalse();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let ns: []const u8 = "";
    let free_ns = false;
    if (unsafe { argv[0] }.tag != JS_TAG_NULL && unsafe { argv[0] }.tag != JS_TAG_UNDEFINED) {
        ns = jsToSlice(ctx, unsafe { argv[0] });
        free_ns = true;
    }
    defer {
        if (free_ns) unsafe { std.heap.c_allocator.free(ns); }
    }

    const local_name = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(local_name); }

    if (el.dom_ctx.doc.getAttributeNS(el.node_id, ns, local_name) != null) {
        return jsTrue();
    }
    if (ns.len > 0) {
        if (findAttrIndexByAncestorXmlns(el.dom_ctx.doc, el.node_id, ns, local_name) != null) {
            return jsTrue();
        }
    }
    return jsFalse();
}

@c fn js_element_set_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 3) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let ns: []const u8 = "";
    let free_ns = false;
    if (unsafe { argv[0] }.tag != JS_TAG_NULL && unsafe { argv[0] }.tag != JS_TAG_UNDEFINED) {
        ns = jsToSlice(ctx, unsafe { argv[0] });
        free_ns = true;
    }
    defer {
        if (free_ns) unsafe { std.heap.c_allocator.free(ns); }
    }

    const qname = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(qname); }

    const val = jsToSlice(ctx, unsafe { argv[2] });
    defer unsafe { std.heap.c_allocator.free(val); }

    const ns_dup = if (ns.len > 0) el.dom_ctx.doc.allocString(ns) catch ns else "";
    const qname_dup = el.dom_ctx.doc.allocString(qname) catch qname;
    const val_dup = el.dom_ctx.doc.allocString(val) catch val;

    el.dom_ctx.doc.setAttributeNS(el.node_id, ns_dup, qname_dup, val_dup);
    el.dom_ctx.recordAttrModified(el.node_id, qname_dup, val_dup);
    el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
    bumpDomMutationEpoch(ctx);
    return jsUndefined();
}

@c fn js_element_remove_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let ns: []const u8 = "";
    let free_ns = false;
    if (unsafe { argv[0] }.tag != JS_TAG_NULL && unsafe { argv[0] }.tag != JS_TAG_UNDEFINED) {
        ns = jsToSlice(ctx, unsafe { argv[0] });
        free_ns = true;
    }
    defer {
        if (free_ns) unsafe { std.heap.c_allocator.free(ns); }
    }

    const local_name = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(local_name); }

    let removed = el.dom_ctx.doc.removeAttributeNS(el.node_id, ns, local_name);
    if (!removed && ns.len > 0) {
        if (idx := findAttrIndexByAncestorXmlns(el.dom_ctx.doc, el.node_id, ns, local_name)) {
            const qname = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].attrs[idx].name;
            const qname_dup = el.dom_ctx.doc.allocString(qname) catch qname;
            removed = el.dom_ctx.doc.removeAttribute(el.node_id, qname_dup);
        }
    }
    if (removed) {
        el.dom_ctx.recordAttrRemoved(el.node_id, local_name);
        el.dom_ctx.layout_dirty = true;
    el.dom_ctx.styles_dirty = true;
        bumpDomMutationEpoch(ctx);
    }
    return jsUndefined();
}

@c fn js_element_get_parent_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    const parent_id = node.parent;
    if (parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) return jsNull();
    const parent_node = &doc.nodes.items[@as(usize, parent_id)];
    if (parent_node.node_type != NodeType.Element) return jsNull();
    return createJsElement(ctx, el.dom_ctx, parent_id);
}

fn nativeElIsConnected(obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_element_class_id);
    if (ptr == null) return -1;
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return 0;
    let cur_id: NodeId = el.node_id;
    if (cur_id == doc.root_element && doc.root_element != NULL_NODE) return 1;
    if (doc.nodes.items[@as(usize, cur_id)].parent == NULL_NODE) return -1;
    let guard: i32 = 0;
    while (cur_id != NULL_NODE && @as(usize, cur_id) < doc.nodes.items.len && guard < 100000) : (guard += 1) {
        if (cur_id == doc.root_element && doc.root_element != NULL_NODE) return 1;
        cur_id = doc.nodes.items[@as(usize, cur_id)].parent;
    }
    return 0;
}

@c fn js_element_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const custom_parent = JS_GetPropertyStr(ctx, this_val, "_parentNode");
        if (jsIsObject(custom_parent)) {
            return custom_parent;
        }
        JS_FreeValue(ctx, custom_parent);
        const frag = JS_GetPropertyStr(ctx, this_val, "_ownerFragment");
        if (jsIsObject(frag)) {
            return frag;
        }
        JS_FreeValue(ctx, frag);
        return jsNull();
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    const parent_id = node.parent;
    if (parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) {
        if (el.node_id == doc.root_element && doc.root_element != NULL_NODE) {
            const od = getOwnDataPropStr(ctx, this_val, "ownerDocument");
            if (jsIsObject(od)) return od;
            JS_FreeValue(ctx, od);
            const global_obj = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_obj);
            return JS_GetPropertyStr(ctx, global_obj, "document");
        }
        const custom_parent = JS_GetPropertyStr(ctx, this_val, "_parentNode");
        if (jsIsObject(custom_parent)) {
            return custom_parent;
        }
        JS_FreeValue(ctx, custom_parent);
        const frag = JS_GetPropertyStr(ctx, this_val, "_ownerFragment");
        if (jsIsObject(frag)) {
            return frag;
        }
        JS_FreeValue(ctx, frag);
        return jsNull();
    }
    const parent_node = &doc.nodes.items[@as(usize, parent_id)];
    if (parent_node.node_type == NodeType.Document) {
        if (std.mem.eql(u8, parent_node.tag_name, "#shadow-root")) {
            const sr_el = createJsElement(ctx, el.dom_ctx, parent_id);
            propagateOwnerDocIfNonGlobal(ctx, this_val, sr_el);
            return sr_el;
        }
        const od = getOwnDataPropStr(ctx, this_val, "ownerDocument");
        if (jsIsObject(od)) return od;
        JS_FreeValue(ctx, od);
        const global_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global_obj);
        return JS_GetPropertyStr(ctx, global_obj, "document");
    }
    const parent_el = createJsElement(ctx, el.dom_ctx, parent_id);
    propagateOwnerDocIfNonGlobal(ctx, this_val, parent_el);
    return parent_el;
}

@c fn js_element_set_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc >= 1) {
        * = JS_DefinePropertyValueStr(ctx, this_val, "_parentNode", JS_DupValue(ctx, unsafe { argv[0] }), 3);
    }
    return jsUndefined();
}

@c fn js_element_get_first_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsNull();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        if (dom_ctx.doc.root_element != NULL_NODE && @as(usize, dom_ctx.doc.root_element) < dom_ctx.doc.nodes.items.len) {
            const root_el = createJsElement(ctx, dom_ctx, dom_ctx.doc.root_element);
            attachOwnerDocIfNonGlobal(ctx, this_val, root_el);
            return root_el;
        }
        return jsNull();
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.first_child == NULL_NODE) return jsNull();
    const fc = createJsElement(ctx, el.dom_ctx, node.first_child);
    propagateOwnerDocIfNonGlobal(ctx, this_val, fc);
    return fc;
}

@c fn js_element_get_first_element_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    let ch = doc.nodes.items[@as(usize, el.node_id)].first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, ch)];
        if (cn.node_type == NodeType.Element) {
            const fec = createJsElement(ctx, el.dom_ctx, ch);
            propagateOwnerDocIfNonGlobal(ctx, this_val, fec);
            return fec;
        }
        ch = cn.next_sibling;
    }
    return jsNull();
}

@c fn js_element_get_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) {
        const doc_ptr = JS_GetOpaque(this_val, g_document_class_id);
        if (doc_ptr == null) return jsNull();
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_ptr.?)) };
        if (dom_ctx.doc.root_element != NULL_NODE && @as(usize, dom_ctx.doc.root_element) < dom_ctx.doc.nodes.items.len) {
            const root_el = createJsElement(ctx, dom_ctx, dom_ctx.doc.root_element);
            attachOwnerDocIfNonGlobal(ctx, this_val, root_el);
            return root_el;
        }
        return jsNull();
    }
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.last_child == NULL_NODE) return jsNull();
    const lc = createJsElement(ctx, el.dom_ctx, node.last_child);
    propagateOwnerDocIfNonGlobal(ctx, this_val, lc);
    return lc;
}

@c fn js_element_get_previous_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.prev_sibling == NULL_NODE) return jsNull();
    const ps = createJsElement(ctx, el.dom_ctx, node.prev_sibling);
    propagateOwnerDocIfNonGlobal(ctx, this_val, ps);
    return ps;
}

@c fn js_element_get_next_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.next_sibling == NULL_NODE) return jsNull();
    const ns = createJsElement(ctx, el.dom_ctx, node.next_sibling);
    propagateOwnerDocIfNonGlobal(ctx, this_val, ns);
    return ns;
}

@c fn js_document_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn js_document_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'querySelector' on 'Document': 1 argument required, but only 0 present.");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const sel_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(sel_str); }
    const target_id = Matcher.querySelector(dom_ctx.doc, sel_str);
    if (target_id == NULL_NODE) return jsNull();
    const el_val = createJsElement(ctx, dom_ctx, target_id);
    attachOwnerDocIfNonGlobal(ctx, this_val, el_val);
    return el_val;
}

@c fn js_document_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'querySelectorAll' on 'Document': 1 argument required, but only 0 present.");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = dom_ctx.doc;
    const max_cap = doc.nodes.items.len;
    if (max_cap == 0 || doc.root_element == NULL_NODE || @as(usize, doc.root_element) >= max_cap) return JS_NewArray(ctx);

    let stack_ids: [256]NodeId = [NULL_NODE; 256];
    let heap_ids = ManagedVec<NodeId>.init(std.heap.c_allocator);
    let use_heap = false;
    let matched_count: usize = 0;
    {
        const sel_str = jsToSlice(ctx, unsafe { argv[0] });
        defer unsafe { std.heap.c_allocator.free(sel_str); }
        matched_count = Matcher.querySelectorAll(doc, sel_str, stack_ids[0..]);
        if (matched_count == stack_ids.len && max_cap > stack_ids.len) {
            let cap: usize = @min(@as(usize, 1024), max_cap);
            while (true) {
                if (heap_ids.buf.len < cap) {
                    heap_ids.reserve(cap) catch break;
                }
                const target_cap = @min(cap, heap_ids.buf.len);
                const count = Matcher.querySelectorAll(doc, sel_str, heap_ids.buf[0..target_cap]);
                use_heap = true;
                matched_count = count;
                if (count < target_cap || target_cap >= max_cap) {
                    break;
                }
                const next_cap = std.math.mul(usize, cap, 2) catch max_cap;
                cap = @min(next_cap, max_cap);
            }
        }
    }
    const arr = JS_NewArray(ctx);
    if (matched_count == 0) return arr;
    const result_ids: []const NodeId = if (use_heap) heap_ids.buf[0..matched_count] else stack_ids[0..matched_count];
    const non_global_doc = isNonGlobalDoc(ctx, this_val);
    let i: u32 = 0;
    while (i < result_ids.len) : (i += 1) {
        const el_val = createJsElement(ctx, dom_ctx, result_ids[@as(usize, i)]);
        if (non_global_doc && el_val.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, el_val, "ownerDocument", JS_DupValue(ctx, this_val), 3);
        }
        * = JS_SetPropertyUint32(ctx, arr, i, el_val);
    }
    return arr;
}

@c fn js_element_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const sel_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(sel_str); }
    const target_id = Matcher.querySelectorScoped(doc, el.node_id, sel_str);
    if (target_id == NULL_NODE) return jsNull();
    const res_el = createJsElement(ctx, el.dom_ctx, target_id);
    propagateOwnerDocIfNonGlobal(ctx, this_val, res_el);
    return res_el;
}

@c fn js_element_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return JS_NewArray(ctx);
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    const max_cap = doc.nodes.items.len;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= max_cap || max_cap == 0) return JS_NewArray(ctx);
    if (doc.nodes.items[@as(usize, el.node_id)].first_child == NULL_NODE) return JS_NewArray(ctx);

    let stack_ids: [256]NodeId = [NULL_NODE; 256];
    let heap_ids = ManagedVec<NodeId>.init(std.heap.c_allocator);
    let use_heap = false;
    let matched_count: usize = 0;
    {
        const sel_str = jsToSlice(ctx, unsafe { argv[0] });
        defer unsafe { std.heap.c_allocator.free(sel_str); }
        matched_count = Matcher.querySelectorAllScoped(doc, el.node_id, sel_str, stack_ids[0..]);
        if (matched_count == stack_ids.len && max_cap > stack_ids.len) {
            let cap: usize = @min(@as(usize, 1024), max_cap);
            while (true) {
                if (heap_ids.buf.len < cap) {
                    heap_ids.reserve(cap) catch break;
                }
                const target_cap = @min(cap, heap_ids.buf.len);
                const count = Matcher.querySelectorAllScoped(doc, el.node_id, sel_str, heap_ids.buf[0..target_cap]);
                use_heap = true;
                matched_count = count;
                if (count < target_cap || target_cap >= max_cap) {
                    break;
                }
                const next_cap = std.math.mul(usize, cap, 2) catch max_cap;
                cap = @min(next_cap, max_cap);
            }
        }
    }
    const arr = JS_NewArray(ctx);
    if (matched_count == 0) return arr;
    const result_ids: []const NodeId = if (use_heap) heap_ids.buf[0..matched_count] else stack_ids[0..matched_count];
    let non_global_od = getOwnDataPropStr(ctx, this_val, "ownerDocument");
    if (!jsIsObject(non_global_od)) {
        JS_FreeValue(ctx, non_global_od);
        non_global_od = getOwnDataPropStr(ctx, this_val, "_ownerDocument");
    }
    defer JS_FreeValue(ctx, non_global_od);
    const has_non_global_od = jsIsObject(non_global_od) && isNonGlobalDoc(ctx, non_global_od);
    let i: u32 = 0;
    while (i < result_ids.len) : (i += 1) {
        const el_val = createJsElement(ctx, el.dom_ctx, result_ids[@as(usize, i)]);
        if (has_non_global_od && el_val.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, el_val, "ownerDocument", JS_DupValue(ctx, non_global_od), 3);
        }
        * = JS_SetPropertyUint32(ctx, arr, i, el_val);
    }
    return arr;
}

@c fn js_element_matches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsBool(false);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsBool(false);
    if (doc.nodes.items[@as(usize, el.node_id)].node_type != NodeType.Element) return jsBool(false);
    const sel_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(sel_str); }
    const list = SelectorList.parse(sel_str);
    if (list.count == 0) return jsBool(false);
    return jsBool(Matcher.matchesSelectorList(doc, el.node_id, list));
}

@c fn js_element_closest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const sel_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(sel_str); }
    const list = SelectorList.parse(sel_str);
    if (list.count == 0) return jsNull();
    let curr: NodeId = el.node_id;
    while (curr != NULL_NODE && @as(usize, curr) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, curr)];
        if (cn.node_type == NodeType.Element) {
            if (Matcher.matchesSelectorList(doc, curr, list)) {
                return createJsElement(ctx, el.dom_ctx, curr);
            }
        } else {
            break;
        }
        curr = cn.parent;
    }
    return jsNull();
}

@c fn js_document_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getElementById' on 'Document': 1 argument required, but only 0 present.");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const id_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(id_str); }
    const target_id = dom_ctx.doc.getElementById(id_str);
    if (target_id == NULL_NODE) return jsNull();
    const el_val = createJsElement(ctx, dom_ctx, target_id);
    attachOwnerDocIfNonGlobal(ctx, this_val, el_val);
    return el_val;
}

fn isNonGlobalDoc(ctx: *JSContext, doc_val: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    const gdoc = JS_GetPropertyStr(ctx, g, "document");
    const non_global = doc_val.u.uint64 != gdoc.u.uint64;
    JS_FreeValue(ctx, gdoc);
    JS_FreeValue(ctx, g);
    return non_global;
}

fn attachOwnerDocIfNonGlobal(ctx: *JSContext, doc_val: JSValue, node_val: JSValue) {
    if (node_val.tag != JS_TAG_OBJECT) return;
    if (isNonGlobalDoc(ctx, doc_val)) {
        * = JS_DefinePropertyValueStr(ctx, node_val, "ownerDocument", JS_DupValue(ctx, doc_val), 3);
    }
}

fn propagateOwnerDocIfNonGlobal(ctx: *JSContext, src_el: JSValue, dst_el: JSValue) {
    if (dst_el.tag != JS_TAG_OBJECT || src_el.tag != JS_TAG_OBJECT) return;
    let od = getOwnDataPropStr(ctx, src_el, "ownerDocument");
    if (!jsIsObject(od)) {
        JS_FreeValue(ctx, od);
        od = getOwnDataPropStr(ctx, src_el, "_ownerDocument");
    }
    if (jsIsObject(od)) {
        attachOwnerDocIfNonGlobal(ctx, od, dst_el);
    }
    JS_FreeValue(ctx, od);
}

@c fn js_document_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createElement' on 'Document': 1 argument required, but only 0 present.");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const tag_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(tag_str); }
    const tag_dup = dom_ctx.doc.allocString(tag_str) catch tag_str;
    const had_root = dom_ctx.doc.root_element != NULL_NODE;
    const new_id = dom_ctx.doc.createElement(tag_dup) catch return jsNull();
    if (!had_root && dom_ctx.doc.root_element == new_id) {
        dom_ctx.doc.root_element = NULL_NODE;
    }
    const el = createJsElement(ctx, dom_ctx, new_id);
    attachOwnerDocIfNonGlobal(ctx, this_val, el);
    return el;
}

@c fn js_document_create_document_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_id = dom_ctx.doc.createDocumentFragment() catch return jsNull();
    const frag = createJsElement(ctx, dom_ctx, new_id);
    attachOwnerDocIfNonGlobal(ctx, this_val, frag);
    return frag;
}

fn requireDocBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (JS_GetOpaque(this_val, g_document_class_id) != null) return true;
    if (!jsIsObject(this_val)) return false;
    const is_js_doc = JS_GetPropertyStr(ctx, this_val, "_isJsDocument");
    defer JS_FreeValue(ctx, is_js_doc);
    return jsToBool(ctx, is_js_doc);
}

@c fn js_document_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNull();
}

@c fn js_document_get_body(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const root = dom_ctx.doc.root_element;
    if (root == NULL_NODE || @as(usize, root) >= dom_ctx.doc.nodes.items.len) return jsNull();
    let cur = dom_ctx.doc.nodes.items[@as(usize, root)].first_child;
    while (cur != NULL_NODE && @as(usize, cur) < dom_ctx.doc.nodes.items.len) {
        const node = &dom_ctx.doc.nodes.items[@as(usize, cur)];
        if (node.node_type == NodeType.Element &&
            (std.ascii.eqlIgnoreCase(node.tag_name, "body") || std.ascii.eqlIgnoreCase(node.tag_name, "frameset")))
        {
            const body_el = createJsElement(ctx, dom_ctx, cur);
            attachOwnerDocIfNonGlobal(ctx, this_val, body_el);
            return body_el;
        }
        cur = node.next_sibling;
    }
    return jsNull();
}

fn findDocumentHead(doc: *Document): NodeId {
    const root = doc.root_element;
    if (root == NULL_NODE || @as(usize, root) >= doc.nodes.items.len) return NULL_NODE;
    let cur = doc.nodes.items[@as(usize, root)].first_child;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
        const node = &doc.nodes.items[@as(usize, cur)];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "head")) {
            return cur;
        }
        cur = node.next_sibling;
    }
    return NULL_NODE;
}

fn findFirstTitleInTree(doc: *Document, root: NodeId): NodeId {
    if (root == NULL_NODE || @as(usize, root) >= doc.nodes.items.len) return NULL_NODE;
    let stack: [256]NodeId = [NULL_NODE; 256];
    let sp: usize = 0;
    stack[0] = root;
    sp = 1;
    while (sp > 0) {
        sp -= 1;
        const nid = stack[sp];
        if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) continue;
        const node = &doc.nodes.items[@as(usize, nid)];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "title")) {
            return nid;
        }
        // Push children in reverse order so first_child is popped first
        let kids: [128]NodeId = [NULL_NODE; 128];
        let kc: usize = 0;
        let c = node.first_child;
        while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len && kc < kids.len) {
            kids[kc] = c;
            kc += 1;
            c = doc.nodes.items[@as(usize, c)].next_sibling;
        }
        while (kc > 0 && sp < stack.len) {
            kc -= 1;
            stack[sp] = kids[kc];
            sp += 1;
        }
    }
    return NULL_NODE;
}

@c fn js_document_get_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const title_nid = findFirstTitleInTree(dom_ctx.doc, dom_ctx.doc.root_element);
    if (title_nid != NULL_NODE) {
        const raw = getNodeText(dom_ctx.doc, title_nid);
        if (raw.len == 0) return jsNewString(ctx, "");
        let stack_buf: [1024]u8 = undefined;
        let heap_buf: ([]u8)? = null;
        let title_buf: []u8 = stack_buf[0..];
        if (raw.len > stack_buf.len) {
            const hb = unsafe { std.heap.c_allocator.alloc(u8, raw.len) } catch return jsNewString(ctx, "");
            heap_buf = hb;
            title_buf = hb;
        }
        defer {
            if (hb := heap_buf) unsafe { std.heap.c_allocator.free(hb); }
        }
        let tlen: usize = 0;
        let in_ws = true;
        let ri: usize = 0;
        while (ri < raw.len && tlen < title_buf.len) : (ri += 1) {
            const c = raw[ri];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c) {
                if (!in_ws) {
                    title_buf[tlen] = ' ';
                    tlen += 1;
                    in_ws = true;
                }
            } else {
                title_buf[tlen] = c;
                tlen += 1;
                in_ws = false;
            }
        }
        if (tlen > 0 && title_buf[tlen - 1] == ' ') tlen -= 1;
        return jsNewString(ctx, title_buf[0..tlen]);
    }
    return jsNewString(ctx, "");
}

@c fn js_document_set_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(str); }
    const str_dup = dom_ctx.doc.allocString(str) catch str;

    const existing_tid = findFirstTitleInTree(dom_ctx.doc, dom_ctx.doc.root_element);
    if (existing_tid != NULL_NODE) {
        setNodeText(dom_ctx.doc, existing_tid, str_dup);
        return jsUndefined();
    }

    const head_id = findDocumentHead(dom_ctx.doc);
    if (head_id == NULL_NODE) return jsUndefined();

    const title_id = dom_ctx.doc.createElement("title") catch return jsUndefined();
    dom_ctx.doc.appendChild(head_id, title_id);
    setNodeText(dom_ctx.doc, title_id, str_dup);
    return jsUndefined();
}

@c fn js_document_get_compat_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNewString(ctx, "CSS1Compat");
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.doc.in_quirks_mode) {
        return jsNewString(ctx, "BackCompat");
    }
    return jsNewString(ctx, "CSS1Compat");
}

@c fn js_document_get_document_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.doc.root_element != NULL_NODE && @as(usize, dom_ctx.doc.root_element) < dom_ctx.doc.nodes.items.len) {
        const root_node = &dom_ctx.doc.nodes.items[@as(usize, dom_ctx.doc.root_element)];
        if (root_node.node_type == NodeType.Element) {
            const html_el = createJsElement(ctx, dom_ctx, dom_ctx.doc.root_element);
            attachOwnerDocIfNonGlobal(ctx, this_val, html_el);
            return html_el;
        }
    }
    return jsNull();
}

@c fn js_document_get_elements_by_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return arr;
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const name_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(name_str); }
    const ids = dom_ctx.doc.getElementsByName(name_str) catch return arr;
    defer unsafe { dom_ctx.doc.allocator.free(ids); }
    let i: usize = 0;
    while (i < ids.len) : (i += 1) {
        const el_val = createJsElement(ctx, dom_ctx, ids[i]);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), el_val);
    }
    return arr;
}

@c fn js_document_get_head(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const head_nid = findDocumentHead(dom_ctx.doc);
    if (head_nid != NULL_NODE) {
        const head_el = createJsElement(ctx, dom_ctx, head_nid);
        attachOwnerDocIfNonGlobal(ctx, this_val, head_el);
        return head_el;
    }
    return jsNull();
}

@c fn js_implementation_create_html_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };
    const alloc = std.heap.c_allocator;
    let new_doc = unsafe { alloc.create(Document) } catch return jsNull();
    new_doc.* = Document.init(alloc) catch return jsNull();
    const html_id = new_doc.createElement("html") catch return jsNull();
    const head_id = new_doc.createElement("head") catch return jsNull();
    const body_id = new_doc.createElement("body") catch return jsNull();
    new_doc.appendChild(html_id, head_id);
    new_doc.appendChild(html_id, body_id);
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const title_str = jsToSlice(ctx, unsafe { argv[0] });
        defer unsafe { std.heap.c_allocator.free(title_str); }
        const title_dup = new_doc.allocString(title_str) catch return jsNull();
        const title_id = new_doc.createElement("title") catch return jsNull();
        const text_id = new_doc.createTextNode(title_dup) catch return jsNull();
        new_doc.appendChild(head_id, title_id);
        new_doc.appendChild(title_id, text_id);
    }
    let new_ctx = unsafe { alloc.create(JsDomContext) } catch return jsNull();
    new_ctx.* = JsDomContext {
        doc: new_doc,
        layout: null,
        element_class_id: parent_ctx.element_class_id,
        document_class_id: parent_ctx.document_class_id,
    };
    const doc_val = JS_NewObjectClass(ctx, parent_ctx.document_class_id);
    * = JS_SetOpaque(doc_val, unsafe { @ptrCast(new_ctx) });
    * = JS_SetPropertyStr(ctx, doc_val, "_nid", jsInt(0));
    return doc_val;
}

struct StreamingParseCtx {
    ctx: *JSContext,
    dom_ctx: *JsDomContext,
    doc_val: JSValue,
    win_val: JSValue,
    opts_val: JSValue,
    parser_scripts_blocked: bool,
}

fn wrapStreamingNode(sctx: *StreamingParseCtx, nid: NodeId): JSValue {
    const el = createJsElement(sctx.ctx, sctx.dom_ctx, nid);
    if (!jsIsException(el) && el.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(sctx.ctx, el, "_ownerDocument", JS_DupValue(sctx.ctx, sctx.doc_val));
        * = JS_SetPropertyStr(sctx.ctx, el, "ownerDocument", JS_DupValue(sctx.ctx, sctx.doc_val));
    }
    return el;
}

fn streamingOnBeforeInsertElement(userdata: *void, doc: *Document, parent_id: NodeId, elem_id: NodeId) {
    * = parent_id;
    let sctx: *StreamingParseCtx = unsafe { @ptrCast(@alignCast(userdata)) };
    const ctx = sctx.ctx;
    if (@as(usize, elem_id) >= doc.nodes.items.len) return;
    const nd = doc.nodes.items[@as(usize, elem_id)];
    if (nd.node_type != .Element) return;
    let ce_name: []const u8 = "";
    if (std.mem.indexOfScalar(u8, nd.tag_name, '-') != null) {
        ce_name = nd.tag_name;
    } else if (is_val := doc.getAttribute(elem_id, "is")) {
        if (std.mem.indexOfScalar(u8, is_val, '-') != null) {
            ce_name = is_val;
        }
    }
    if (ce_name.len == 0) return;

    const cer = JS_GetPropertyStr(ctx, sctx.win_val, "customElements");
    defer JS_FreeValue(ctx, cer);
    if (cer.tag != JS_TAG_OBJECT) return;
    const get_fn = JS_GetPropertyStr(ctx, cer, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return;
    const name_js = jsNewString(ctx, ce_name);
    defer JS_FreeValue(ctx, name_js);
    let gargs: [1]JSValue = [name_js];
    const ctor = JS_Call(ctx, get_fn, cer, 1, unsafe { @ptrCast(&gargs[0]) });
    defer JS_FreeValue(ctx, ctor);
    if (jsIsException(ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (!JS_IsFunction(ctx, ctor)) return;

    // HTML spec: perform a microtask checkpoint before invoking parser-created CE constructor.
    drainPendingJobs(JS_GetRuntime(ctx));

    const el = wrapStreamingNode(sctx, elem_id);
    defer JS_FreeValue(ctx, el);
    if (jsIsException(el) || el.tag != JS_TAG_OBJECT) return;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upg_fn = JS_GetPropertyStr(ctx, g, "upgradeCustomElement");
    defer JS_FreeValue(ctx, upg_fn);
    if (!JS_IsFunction(ctx, upg_fn)) return;

    const upg_opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, upg_opts);
    * = JS_SetPropertyStr(ctx, upg_opts, "registry", JS_DupValue(ctx, cer));
    * = JS_SetPropertyStr(ctx, upg_opts, "tagName", jsNewString(ctx, nd.tag_name));
    * = JS_SetPropertyStr(ctx, upg_opts, "ownerDocument", JS_DupValue(ctx, sctx.doc_val));
    * = JS_SetPropertyStr(ctx, upg_opts, "hideAttributesInConstructor", jsTrue());
    * = JS_SetPropertyStr(ctx, upg_opts, "fireConnectedCallback", jsFalse());
    let uargs: [3]JSValue = [el, ctor, upg_opts];
    const ur = JS_Call(ctx, upg_fn, g, 3, unsafe { @ptrCast(&uargs[0]) });
    if (jsIsException(ur)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, ur);
    }
}

fn streamingOnNodeInserted(userdata: *void, doc: *Document, parent_id: NodeId, child_id: NodeId, prev_sib_id: NodeId) {
    * = doc;
    let sctx: *StreamingParseCtx = unsafe { @ptrCast(@alignCast(userdata)) };
    const ctx = sctx.ctx;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const has_obs_fn = JS_GetPropertyStr(ctx, g, "__capsurf_hasActiveMutationObservers");
    if (!JS_IsFunction(ctx, has_obs_fn)) {
        JS_FreeValue(ctx, has_obs_fn);
        return;
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const has_obs_r = JS_Call(ctx, has_obs_fn, g, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, has_obs_fn);
    const active = if (jsIsException(has_obs_r)) false else jsToBool(ctx, has_obs_r);
    if (jsIsException(has_obs_r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, has_obs_r);
    if (!active) return;

    const create_mr = JS_GetPropertyStr(ctx, g, "__capsurf_createMutationRecord");
    const set_field = JS_GetPropertyStr(ctx, g, "__capsurf_mrSetField");
    const notify_mr = JS_GetPropertyStr(ctx, g, "__capsurf_notifyMutation");
    defer JS_FreeValue(ctx, create_mr);
    defer JS_FreeValue(ctx, set_field);
    defer JS_FreeValue(ctx, notify_mr);
    if (!JS_IsFunction(ctx, create_mr) || !JS_IsFunction(ctx, set_field) || !JS_IsFunction(ctx, notify_mr)) return;

    const target = wrapStreamingNode(sctx, parent_id);
    const added = wrapStreamingNode(sctx, child_id);
    const prev = if (prev_sib_id != NULL_NODE) wrapStreamingNode(sctx, prev_sib_id) else jsNull();
    defer JS_FreeValue(ctx, target);
    defer JS_FreeValue(ctx, added);
    defer JS_FreeValue(ctx, prev);

    const type_s = jsNewString(ctx, "childList");
    defer JS_FreeValue(ctx, type_s);
    let cargs: [2]JSValue = [type_s, target];
    const rec = JS_Call(ctx, create_mr, g, 2, unsafe { @ptrCast(&cargs[0]) });
    if (jsIsException(rec)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, rec);

    const added_arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, added_arr, 0, JS_DupValue(ctx, added));
    const k_added = jsNewString(ctx, "addedNodes");
    let sf1: [3]JSValue = [rec, k_added, added_arr];
    const r1 = JS_Call(ctx, set_field, g, 3, unsafe { @ptrCast(&sf1[0]) });
    JS_FreeValue(ctx, k_added);
    JS_FreeValue(ctx, added_arr);
    if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r1);

    const k_prev = jsNewString(ctx, "previousSibling");
    let sf2: [3]JSValue = [rec, k_prev, prev];
    const r2 = JS_Call(ctx, set_field, g, 3, unsafe { @ptrCast(&sf2[0]) });
    JS_FreeValue(ctx, k_prev);
    if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r2);

    const k_next = jsNewString(ctx, "nextSibling");
    let sf3: [3]JSValue = [rec, k_next, jsNull()];
    const r3 = JS_Call(ctx, set_field, g, 3, unsafe { @ptrCast(&sf3[0]) });
    JS_FreeValue(ctx, k_next);
    if (jsIsException(r3)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r3);

    let nargs: [1]JSValue = [rec];
    const nr = JS_Call(ctx, notify_mr, g, 1, unsafe { @ptrCast(&nargs[0]) });
    if (jsIsException(nr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, nr);
}

fn streamingOnScriptEnd(userdata: *void, doc: *Document, script_id: NodeId) {
    let sctx: *StreamingParseCtx = unsafe { @ptrCast(@alignCast(userdata)) };
    if (sctx.parser_scripts_blocked) return;
    if (@as(usize, script_id) >= doc.nodes.items.len) return;

    if (doc.getAttribute(script_id, "src") != null ||
        doc.getAttribute(script_id, "defer") != null ||
        doc.getAttribute(script_id, "async") != null)
    {
        sctx.parser_scripts_blocked = true;
        return;
    }
    if (type_v := doc.getAttribute(script_id, "type")) {
        const trimmed = std.mem.trim(u8, type_v, " \t\r\n");
        if (trimmed.len > 0 &&
            !std.ascii.eqlIgnoreCase(trimmed, "text/javascript") &&
            !std.ascii.eqlIgnoreCase(trimmed, "application/javascript") &&
            !std.ascii.eqlIgnoreCase(trimmed, "text/ecmascript") &&
            !std.ascii.eqlIgnoreCase(trimmed, "application/ecmascript"))
        {
            sctx.parser_scripts_blocked = true;
            return;
        }
    }

    const ctx = sctx.ctx;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const exec_fn = JS_GetPropertyStr(ctx, g, "__capsurf_executeIframeInlineScripts");
    defer JS_FreeValue(ctx, exec_fn);
    if (!JS_IsFunction(ctx, exec_fn)) return;

    const sc = wrapStreamingNode(sctx, script_id);
    defer JS_FreeValue(ctx, sc);
    if (jsIsException(sc) || sc.tag != JS_TAG_OBJECT) return;

    const sc_arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, sc_arr, 0, JS_DupValue(ctx, sc));
    const run_opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, run_opts, "scripts", sc_arr);
    * = JS_SetPropertyStr(ctx, run_opts, "syncInline", jsTrue());
    if (sctx.opts_val.tag == JS_TAG_OBJECT) {
        const csp_h = JS_GetPropertyStr(ctx, sctx.opts_val, "cspHeader");
        * = JS_SetPropertyStr(ctx, run_opts, "cspHeader", csp_h);
        const csp_ro = JS_GetPropertyStr(ctx, sctx.opts_val, "cspRoHeader");
        * = JS_SetPropertyStr(ctx, run_opts, "cspRoHeader", csp_ro);
    }
    defer JS_FreeValue(ctx, run_opts);

    let eargs: [3]JSValue = [sctx.win_val, sctx.doc_val, run_opts];
    const er = JS_Call(ctx, exec_fn, g, 3, unsafe { @ptrCast(&eargs[0]) });
    if (jsIsException(er)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, er);
    drainPendingJobs(JS_GetRuntime(ctx));
    * = JS_SetPropertyStr(ctx, sc, "_capsurf_parser_executed", jsTrue());
}

@c fn js_capsurf_create_empty_html_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };

    const alloc = std.heap.c_allocator;
    let new_doc = unsafe { alloc.create(Document) } catch return jsNull();
    new_doc.* = Document.init(alloc) catch {
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    let new_ctx = unsafe { alloc.create(JsDomContext) } catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    new_ctx.* = JsDomContext {
        doc: new_doc,
        layout: null,
        element_class_id: parent_ctx.element_class_id,
        document_class_id: parent_ctx.document_class_id,
        raw_ctx: ctx,
    };

    const doc_val = JS_NewObjectClass(ctx, parent_ctx.document_class_id);
    * = JS_SetOpaque(doc_val, unsafe { @ptrCast(new_ctx) });
    * = JS_SetPropertyStr(ctx, doc_val, "_nid", jsInt(0));
    * = JS_SetPropertyStr(ctx, doc_val, "_isHtml", jsTrue());
    * = JS_SetPropertyStr(ctx, doc_val, "_contentType", jsNewString(ctx, "text/html"));
    * = JS_DefinePropertyValueStr(ctx, doc_val, "contentType", jsNewString(ctx, "text/html"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "characterSet", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "charset", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "inputEncoding", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "location", jsNull(), 7);
    * = JS_SetPropertyStr(ctx, doc_val, "_doctypeInfo", jsNull());

    if (argc >= 1 && unsafe { argv[0] }.tag != JS_TAG_NULL && unsafe { argv[0] }.tag != JS_TAG_UNDEFINED) {
        const url_str = jsToSlice(ctx, unsafe { argv[0] });
        defer unsafe { std.heap.c_allocator.free(url_str); }
        const eff_url = if (url_str.len > 0) url_str else "about:blank";
        * = JS_DefinePropertyValueStr(ctx, doc_val, "URL", jsNewString(ctx, eff_url), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "documentURI", jsNewString(ctx, eff_url), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "baseURI", jsNewString(ctx, eff_url), 7);
    } else {
        * = JS_DefinePropertyValueStr(ctx, doc_val, "URL", jsNewString(ctx, "about:blank"), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "documentURI", jsNewString(ctx, "about:blank"), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "baseURI", jsNewString(ctx, "about:blank"), 7);
    }
    return doc_val;
}

@c fn js_capsurf_parse_html_streaming(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const doc_val = unsafe { argv[0] };
    const win_val = unsafe { argv[1] };
    const html_val = unsafe { argv[2] };
    const opts_val = if (argc >= 4) unsafe { argv[3] } else jsUndefined();

    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsUndefined();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };
    const doc_opaque = JS_GetOpaque(doc_val, parent_ctx.document_class_id);
    if (doc_opaque == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(doc_opaque)) };

    const html_str = jsToSlice(ctx, html_val);
    defer unsafe { std.heap.c_allocator.free(html_str); }

    const owned_html = dom_ctx.doc.allocString(html_str) catch return jsUndefined();
    let sctx = StreamingParseCtx{
        ctx: ctx,
        dom_ctx: dom_ctx,
        doc_val: doc_val,
        win_val: win_val,
        opts_val: opts_val,
        parser_scripts_blocked: false,
    };
    const hooks = ParserHooks{
        userdata: unsafe { @ptrCast(&sctx) },
        on_before_insert_element: streamingOnBeforeInsertElement,
        on_node_inserted: streamingOnNodeInserted,
        on_script_end: streamingOnScriptEnd,
    };
    HtmlParser.parseWithHooks(dom_ctx.doc, owned_html, &hooks) catch {};

    const new_doc = dom_ctx.doc;
    if (new_doc.root_element == NULL_NODE) {
        const html_nid = new_doc.createElement("html") catch NULL_NODE;
        if (html_nid != NULL_NODE) {
            new_doc.appendChild(0, html_nid);
            new_doc.root_element = html_nid;
        }
    }
    if (new_doc.root_element != NULL_NODE) {
        let has_head = false;
        let has_body = false;
        let cur = new_doc.nodes.items[new_doc.root_element].first_child;
        while (cur != NULL_NODE) {
            const nd = new_doc.nodes.items[cur];
            if (nd.node_type == .Element) {
                if (std.ascii.eqlIgnoreCase(nd.tag_name, "head")) has_head = true;
                if (std.ascii.eqlIgnoreCase(nd.tag_name, "body") || std.ascii.eqlIgnoreCase(nd.tag_name, "frameset")) has_body = true;
            }
            cur = nd.next_sibling;
        }
        if (!has_head) {
            const head_nid = new_doc.createElement("head") catch NULL_NODE;
            if (head_nid != NULL_NODE) new_doc.appendChild(new_doc.root_element, head_nid);
        }
        if (!has_body) {
            const body_nid = new_doc.createElement("body") catch NULL_NODE;
            if (body_nid != NULL_NODE) new_doc.appendChild(new_doc.root_element, body_nid);
        }
    }
    if (new_doc.has_doctype) {
        const dt_info = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, dt_info, "name", jsNewString(ctx, new_doc.doctype_name));
        * = JS_SetPropertyStr(ctx, dt_info, "publicId", jsNewString(ctx, new_doc.doctype_public_id));
        * = JS_SetPropertyStr(ctx, dt_info, "systemId", jsNewString(ctx, new_doc.doctype_system_id));
        * = JS_SetPropertyStr(ctx, doc_val, "_doctypeInfo", dt_info);
    }
    if (new_doc.leading_comments.items.len > 0) {
        const kids = JS_NewArray(ctx);
        let idx: u32 = 0;
        for (cid of new_doc.leading_comments.items) {
            const c_val = createJsElement(ctx, dom_ctx, cid);
            * = JS_SetPropertyStr(ctx, c_val, "ownerDocument", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyStr(ctx, c_val, "parentNode", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyUint32(ctx, kids, idx, c_val);
            idx += 1;
        }
        if (new_doc.root_element != NULL_NODE) {
            const r_val = createJsElement(ctx, dom_ctx, new_doc.root_element);
            * = JS_SetPropertyStr(ctx, r_val, "ownerDocument", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyStr(ctx, r_val, "parentNode", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyUint32(ctx, kids, idx, r_val);
            idx += 1;
        }
        * = JS_DefinePropertyValueStr(ctx, doc_val, "_children", kids, 3);
    }
    drainPendingJobs(JS_GetRuntime(ctx));
    return jsUndefined();
}

@c fn js_capsurf_parse_html_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };

    const html_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(html_str); }

    const alloc = std.heap.c_allocator;
    let new_doc = unsafe { alloc.create(Document) } catch return jsNull();
    new_doc.* = Document.init(alloc) catch {
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    const owned_html = new_doc.allocString(html_str) catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    new_doc.parseHtml(owned_html) catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    // Ensure DOMParser/XHR HTML documents have the minimal html/head/body skeleton
    // without touching top-level document quirks behavior.
    if (new_doc.root_element == NULL_NODE) {
        const html_nid = new_doc.createElement("html") catch NULL_NODE;
        if (html_nid != NULL_NODE) {
            new_doc.appendChild(0, html_nid);
            new_doc.root_element = html_nid;
        }
    }
    if (new_doc.root_element != NULL_NODE) {
        let has_head = false;
        let has_body = false;
        let cur = new_doc.nodes.items[new_doc.root_element].first_child;
        while (cur != NULL_NODE) {
            const nd = new_doc.nodes.items[cur];
            if (nd.node_type == .Element) {
                if (std.ascii.eqlIgnoreCase(nd.tag_name, "head")) has_head = true;
                if (std.ascii.eqlIgnoreCase(nd.tag_name, "body") || std.ascii.eqlIgnoreCase(nd.tag_name, "frameset")) has_body = true;
            }
            cur = nd.next_sibling;
        }
        if (!has_head) {
            const head_nid = new_doc.createElement("head") catch NULL_NODE;
            if (head_nid != NULL_NODE) {
                new_doc.appendChild(new_doc.root_element, head_nid);
            }
        }
        if (!has_body) {
            const body_nid = new_doc.createElement("body") catch NULL_NODE;
            if (body_nid != NULL_NODE) {
                new_doc.appendChild(new_doc.root_element, body_nid);
            }
        }
    }

    let new_ctx = unsafe { alloc.create(JsDomContext) } catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    new_ctx.* = JsDomContext {
        doc: new_doc,
        layout: null,
        element_class_id: parent_ctx.element_class_id,
        document_class_id: parent_ctx.document_class_id,
        raw_ctx: ctx,
    };

    const doc_val = JS_NewObjectClass(ctx, parent_ctx.document_class_id);
    * = JS_SetOpaque(doc_val, unsafe { @ptrCast(new_ctx) });
    * = JS_SetPropertyStr(ctx, doc_val, "_nid", jsInt(0));
    * = JS_SetPropertyStr(ctx, doc_val, "_isHtml", jsTrue());
    * = JS_SetPropertyStr(ctx, doc_val, "_contentType", jsNewString(ctx, "text/html"));
    * = JS_DefinePropertyValueStr(ctx, doc_val, "contentType", jsNewString(ctx, "text/html"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "characterSet", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "charset", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "inputEncoding", jsNewString(ctx, "UTF-8"), 7);
    * = JS_DefinePropertyValueStr(ctx, doc_val, "location", jsNull(), 7);
    if (new_doc.has_doctype) {
        const dt_info = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, dt_info, "name", jsNewString(ctx, new_doc.doctype_name));
        * = JS_SetPropertyStr(ctx, dt_info, "publicId", jsNewString(ctx, new_doc.doctype_public_id));
        * = JS_SetPropertyStr(ctx, dt_info, "systemId", jsNewString(ctx, new_doc.doctype_system_id));
        * = JS_SetPropertyStr(ctx, doc_val, "_doctypeInfo", dt_info);
    } else {
        * = JS_SetPropertyStr(ctx, doc_val, "_doctypeInfo", jsNull());
    }
    if (new_doc.leading_comments.items.len > 0) {
        const kids = JS_NewArray(ctx);
        let idx: u32 = 0;
        for (cid of new_doc.leading_comments.items) {
            const c_val = createJsElement(ctx, new_ctx, cid);
            * = JS_SetPropertyStr(ctx, c_val, "ownerDocument", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyStr(ctx, c_val, "parentNode", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyUint32(ctx, kids, idx, c_val);
            idx += 1;
        }
        if (new_doc.root_element != NULL_NODE) {
            const r_val = createJsElement(ctx, new_ctx, new_doc.root_element);
            * = JS_SetPropertyStr(ctx, r_val, "ownerDocument", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyStr(ctx, r_val, "parentNode", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyUint32(ctx, kids, idx, r_val);
            idx += 1;
        }
        * = JS_DefinePropertyValueStr(ctx, doc_val, "_children", kids, 3);
    }

    if (argc >= 2 && unsafe { argv[1] }.tag != JS_TAG_NULL && unsafe { argv[1] }.tag != JS_TAG_UNDEFINED) {
        const url_str = jsToSlice(ctx, unsafe { argv[1] });
        defer unsafe { std.heap.c_allocator.free(url_str); }
        const eff_url = if (url_str.len > 0) url_str else "about:blank";
        * = JS_DefinePropertyValueStr(ctx, doc_val, "URL", jsNewString(ctx, eff_url), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "documentURI", jsNewString(ctx, eff_url), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "baseURI", jsNewString(ctx, eff_url), 7);
    } else {
        * = JS_DefinePropertyValueStr(ctx, doc_val, "URL", jsNewString(ctx, "about:blank"), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "documentURI", jsNewString(ctx, "about:blank"), 7);
        * = JS_DefinePropertyValueStr(ctx, doc_val, "baseURI", jsNewString(ctx, "about:blank"), 7);
    }
    return doc_val;
}

@c fn js_capsurf_parse_html_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };

    const html_str = jsToSlice(ctx, unsafe { argv[0] });
    defer unsafe { std.heap.c_allocator.free(html_str); }
    const ctx_tag = jsToSlice(ctx, unsafe { argv[1] });
    defer unsafe { std.heap.c_allocator.free(ctx_tag); }

    let ns_hint: u8 = 0;
    if (argc >= 3 && unsafe { argv[2] }.tag == 0) {
        const iv: i32 = @bitCast(@as(u32, @truncate(unsafe { argv[2].u.uint64 })));
        if (iv == 1 || iv == 2 || iv == 3) ns_hint = @intCast(iv);
    }

    const alloc = std.heap.c_allocator;
    let new_doc = unsafe { alloc.create(Document) } catch return jsNull();
    new_doc.* = Document.init(alloc) catch {
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    const owned_html = new_doc.allocString(html_str) catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    const owned_tag = new_doc.allocString(ctx_tag) catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    new_doc.parseHtmlFragment(owned_tag, ns_hint == 1, ns_hint == 2, owned_html) catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };

    let new_ctx = unsafe { alloc.create(JsDomContext) } catch {
        new_doc.deinit();
        unsafe { alloc.destroy(new_doc); }
        return jsNull();
    };
    new_ctx.* = JsDomContext {
        doc: new_doc,
        layout: null,
        element_class_id: parent_ctx.element_class_id,
        document_class_id: parent_ctx.document_class_id,
        raw_ctx: ctx,
    };

    const doc_val = JS_NewObjectClass(ctx, parent_ctx.document_class_id);
    * = JS_SetOpaque(doc_val, unsafe { @ptrCast(new_ctx) });
    * = JS_SetPropertyStr(ctx, doc_val, "_nid", jsInt(0));
    * = JS_SetPropertyStr(ctx, doc_val, "_isHtml", jsTrue());

    const kids = JS_NewArray(ctx);
    let idx: u32 = 0;
    if (new_doc.root_element != NULL_NODE && @as(usize, new_doc.root_element) < new_doc.nodes.items.len) {
        let c = new_doc.nodes.items[@as(usize, new_doc.root_element)].first_child;
        while (c != NULL_NODE) {
            const c_val = createJsElement(ctx, new_ctx, c);
            * = JS_SetPropertyStr(ctx, c_val, "ownerDocument", JS_DupValue(ctx, doc_val));
            * = JS_SetPropertyUint32(ctx, kids, idx, c_val);
            idx += 1;
            c = new_doc.nodes.items[@as(usize, c)].next_sibling;
        }
    }
    JS_FreeValue(ctx, doc_val);
    return kids;
}

@c fn js_document_get_implementation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const impl_obj = JS_NewObject(ctx);
    defineMethod(ctx, impl_obj, "createHTMLDocument", js_implementation_create_html_document, 1);
    return impl_obj;
}

@c fn js_document_get_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(9); // Node.DOCUMENT_NODE
}

@c fn js_document_get_node_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!requireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "#document");
}

fn handleJsConsole(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, level: []const u8): JSValue {
    let loc_url_buf: [512]u8 = [0; 512];
    let loc_url_len: usize = 0;
    let loc_fn_buf: [128]u8 = [0; 128];
    let loc_fn_len: usize = 0;
    let loc_line: i32 = 0;
    let loc_col: i32 = 0;
    let has_loc = false;
    {
        const err_val = JS_NewError(ctx);
        defer JS_FreeValue(ctx, err_val);
        const stack_val = JS_GetPropertyStr(ctx, err_val, "stack");
        defer JS_FreeValue(ctx, stack_val);
        let slen: usize = 0;
        const sptr = JS_ToCStringLen2(ctx, &slen, stack_val, 0);
        if (sptr != null) {
            defer JS_FreeCString(ctx, sptr);
            const stack_str = unsafe { sptr.?[0..slen] };
            let skip_frames: usize = if (std.mem.eql(u8, level, "timeEnd")) 1 else 0;
            let pos: usize = 0;
            while (pos < stack_str.len) {
                const nl = std.mem.indexOfScalarPos(u8, stack_str, pos, '\n') ?? stack_str.len;
                const line_raw = std.mem.trim(u8, stack_str[pos..nl], " \t\r");
                pos = if (nl < stack_str.len) nl + 1 else stack_str.len;
                if (!std.mem.startsWith(u8, line_raw, "at ")) continue;
                const rest = line_raw[3..];
                const lp = std.mem.lastIndexOf(u8, rest, " (") orelse continue;
                if (rest.len == 0 || rest[rest.len - 1] != ')') continue;
                const fname = rest[0..lp];
                const loc = rest[lp + 2 .. rest.len - 1];
                if (std.mem.eql(u8, loc, "native") || std.mem.eql(u8, loc, "missing")) continue;
                if (skip_frames > 0) {
                    skip_frames -= 1;
                    continue;
                }
                let u_slice: []const u8 = loc;
                if (c2 := std.mem.lastIndexOfScalar(u8, loc, ':')) {
                    if (c1 := std.mem.lastIndexOfScalar(u8, loc[0..c2], ':')) {
                        const l_num = std.fmt.parseInt(i32, loc[c1 + 1 .. c2], 10) catch 0;
                        const c_num = std.fmt.parseInt(i32, loc[c2 + 1 ..], 10) catch 0;
                        if (l_num > 0) {
                            loc_line = l_num - 1;
                            loc_col = if (c_num > 0) c_num - 1 else 0;
                            u_slice = loc[0..c1];
                        }
                    }
                }
                const fn_clean = if (std.mem.eql(u8, fname, "<anonymous>")) "" else fname;
                loc_fn_len = @min(fn_clean.len, loc_fn_buf.len);
                if (loc_fn_len > 0) @memcpy(loc_fn_buf[0..loc_fn_len], fn_clean[0..loc_fn_len]);
                loc_url_len = @min(u_slice.len, loc_url_buf.len);
                if (loc_url_len > 0) @memcpy(loc_url_buf[0..loc_url_len], u_slice[0..loc_url_len]);
                has_loc = true;
                break;
            }
        }
    }

    let text_buf: [512]u8 = [0; 512];
    let offset: usize = 0;
    let i: usize = 0;
    const n: usize = @intCast(argc);
    while (i < n) : (i += 1) {
        if (i > 0 && offset < text_buf.len) {
            text_buf[offset] = ' ';
            offset += 1;
        }
        const arg_val = unsafe { argv[i] };
        let summary_buf: [64]u8 = [0; 64];
        let summary_slice: ([]const u8)? = null;
        const is_arr = JS_IsArray(arg_val);
        const ta_type: i32 = if (is_arr) -1 else JS_GetTypedArrayType(arg_val);
        if (is_arr || ta_type >= 0) {
            const len_val = JS_GetPropertyStr(ctx, arg_val, "length");
            let arr_len: i64 = 0;
            const len_ok = JS_ToInt64(ctx, &arr_len, len_val) == 0;
            JS_FreeValue(ctx, len_val);
            if (len_ok && arr_len > 1024) {
                let type_name: []const u8 = "Array";
                if (!is_arr) {
                    if (ta_type == 0) {
                        type_name = "Uint8ClampedArray";
                    } else if (ta_type == 1) {
                        type_name = "Int8Array";
                    } else if (ta_type == 2) {
                        type_name = "Uint8Array";
                    } else if (ta_type == 3) {
                        type_name = "Int16Array";
                    } else if (ta_type == 4) {
                        type_name = "Uint16Array";
                    } else if (ta_type == 5) {
                        type_name = "Int32Array";
                    } else if (ta_type == 6) {
                        type_name = "Uint32Array";
                    } else if (ta_type == 7) {
                        type_name = "BigInt64Array";
                    } else if (ta_type == 8) {
                        type_name = "BigUint64Array";
                    } else if (ta_type == 9) {
                        type_name = "Float16Array";
                    } else if (ta_type == 10) {
                        type_name = "Float32Array";
                    } else if (ta_type == 11) {
                        type_name = "Float64Array";
                    } else {
                        type_name = "TypedArray";
                    }
                }
                summary_slice = std.fmt.bufPrint(&summary_buf, "{s}({d})", .{ type_name, arr_len }) catch type_name;
            }
        }
        if (sum := summary_slice) {
            const to_copy = @min(sum.len, text_buf.len - offset);
            if (to_copy > 0) {
                @memcpy(text_buf[offset .. offset + to_copy], sum[0..to_copy]);
                offset += to_copy;
            }
        } else {
            const str = jsToSlice(ctx, arg_val);
            defer unsafe { std.heap.c_allocator.free(str); }
            const to_copy = @min(str.len, text_buf.len - offset);
            if (to_copy > 0) {
                @memcpy(text_buf[offset .. offset + to_copy], str[0..to_copy]);
                offset += to_copy;
            }
        }
    }
    const full_text = text_buf[0..offset];
    
    // Format arguments
    const args_array = JS_NewArray(ctx);
    let j: usize = 0;
    while (j < n) : (j += 1) {
        * = JS_SetPropertyUint32(ctx, args_array, @intCast(j), JS_DupValue(ctx, unsafe { argv[j] }));
    }
    
    // Store array in temp for format helper
    * = JS_SetPropertyStr(ctx, JS_GetGlobalObject(ctx), "__capsurf_temp_args", args_array);
    const format_script = "(function(){" +
        "  const args = globalThis.__capsurf_temp_args;" +
        "  const formatted = [];" +
        "  for(let i=0; i<args.length; i++) {" +
        "    formatted.push(globalThis.__capsurf_format_remote_object(args[i], false));" +
        "  }" +
        "  return JSON.stringify(formatted);" +
        "})()";
    const format_res = JS_Eval(ctx, unsafe { @ptrCast(format_script) }, format_script.len, "format.js", 0);
    let args_buf: [4096]u8 = [0; 4096];
    let args_len: usize = 0;
    let cstr_len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &cstr_len, format_res, 0);
    if (cstr != null) {
        args_len = @min(cstr_len, args_buf.len);
        @memcpy(args_buf[0..args_len], cstr.?[0..args_len]);
        JS_FreeCString(ctx, cstr);
    }
    JS_FreeValue(ctx, format_res);

    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr != null) {
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr)) };
        dom_ctx.addConsoleRecordWithLoc(
            level,
            full_text,
            args_buf[0..args_len],
            loc_url_buf[0..loc_url_len],
            loc_fn_buf[0..loc_fn_len],
            loc_line,
            loc_col,
            has_loc,
        );
    }
    return jsUndefined();
}

@c fn js_capsurf_set_quirks_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr)) };
    dom_ctx.doc.in_quirks_mode = jsToBool(ctx, unsafe { argv[0] });
    return jsUndefined();
}

@c fn js_report_exception(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr)) };

    let cstr_len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &cstr_len, unsafe { argv[0] }, 0);
    if (cstr == null) return jsUndefined();
    const raw_str = cstr.?[0..cstr_len];
    defer JS_FreeCString(ctx, cstr);

    let class_name: []const u8 = "Error";
    if (colon_idx := std.mem.indexOf(u8, raw_str, ":")) {
        const prefix = raw_str[0..colon_idx];
        if (prefix.len > 0 && std.mem.indexOf(u8, prefix, " ") == null) {
            class_name = prefix;
        }
    }

    let esc_buf: [1536]u8 = [0; 1536];
    let esc_len: usize = 0;
    let si: usize = 0;
    const max_src = @min(raw_str.len, 1000);
    while (si < max_src && esc_len + 2 < esc_buf.len) : (si += 1) {
        const ch = raw_str[si];
        if (ch == '"' || ch == '\\') {
            esc_buf[esc_len] = '\\';
            esc_buf[esc_len + 1] = ch;
            esc_len += 2;
        } else if (ch == '\n') {
            esc_buf[esc_len] = '\\';
            esc_buf[esc_len + 1] = 'n';
            esc_len += 2;
        } else if (ch == '\r') {
            esc_buf[esc_len] = '\\';
            esc_buf[esc_len + 1] = 'r';
            esc_len += 2;
        } else if (ch == '\t') {
            esc_buf[esc_len] = '\\';
            esc_buf[esc_len + 1] = 't';
            esc_len += 2;
        } else if (ch >= 0x20) {
            esc_buf[esc_len] = ch;
            esc_len += 1;
        }
    }

    let details_buf: [2048]u8 = [0; 2048];
    const details_json = std.fmt.bufPrint(
        &details_buf,
        "{{\"exceptionId\":1,\"text\":\"Uncaught\",\"lineNumber\":0,\"columnNumber\":0,\"executionContextId\":1,\"exception\":{{\"type\":\"object\",\"subtype\":\"error\",\"className\":\"{s}\",\"description\":\"{s}\"}}}}",
        .{ class_name, esc_buf[0..esc_len] },
    ) catch return jsUndefined();
    dom_ctx.addConsoleRecord("__exception", class_name, details_json);
    return jsUndefined();
}

@c fn js_console_log(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "log");
}

@c fn js_console_info(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "info");
}

@c fn js_console_warn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "warning");
}

@c fn js_console_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "error");
}

@c fn js_console_debug(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "debug");
}

@c fn js_console_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "dir");
}

@c fn js_console_trace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "trace");
}

@c fn js_console_time_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return handleJsConsole(ctx, argc, argv, "timeEnd");
}

@c fn js_capsurf_find_node_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let nid: i32 = 0;
    if (JS_ToInt32(ctx, &nid, unsafe { argv[0] }) != 0) return jsNull();
    if (nid <= 0) return jsNull();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const node_id = @as(NodeId, @intCast(nid));
    if (@as(usize, node_id) >= dom_ctx.doc.nodes.items.len) return jsNull();
    return createJsElement(ctx, dom_ctx, node_id);
}

@c fn js_capsurf_load_fixture(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr != null) {
        defer JS_FreeCString(ctx, ptr);
        let url_buf: [4096]u8 = [0; 4096];
        const actual_len = @min(len, url_buf.len);
        @memcpy(url_buf[0..actual_len], ptr.?[0..actual_len]);
        const url_slice = url_buf[0..actual_len];

        let cookie_jar_ptr: (*CookieJar)? = null;
        if (opaq := JS_GetContextOpaque(ctx)) {
            const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
            cookie_jar_ptr = dom_ctx.cookie_jar;
        }

        let out_buf: [65536]u8 = [0; 65536];
        if (res := MockFixtures.handleFixtureRequest(url_slice, "", "", &out_buf, cookie_jar_ptr)) {
            return jsNewString(ctx, res);
        }
    }
    return jsNull();
}

@c fn js_capsurf_get_cookie_header(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.cookie_jar == null) return jsNull();

    let len: usize = 0;
    const str_ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (str_ptr != null) {
        defer JS_FreeCString(ctx, str_ptr);
        let url_buf: [4096]u8 = [0; 4096];
        const actual_len = @min(len, url_buf.len);
        @memcpy(url_buf[0..actual_len], str_ptr.?[0..actual_len]);
        const url_slice = url_buf[0..actual_len];

        const jar = dom_ctx.cookie_jar.?;
        const maybe_hdr = jar.cookieHeaderForUrl(url_slice, null, std.heap.page_allocator);
        if (hdr := maybe_hdr) {
            defer unsafe { std.heap.page_allocator.free(hdr); }
            return jsNewString(ctx, hdr);
        }
    }
    return jsNull();
}

@c fn js_capsurf_set_cookie(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.cookie_jar == null) return jsNull();

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);

    let val_len: usize = 0;
    const val_ptr = JS_ToCStringLen2(ctx, &val_len, unsafe { argv[1] }, 0);
    if (val_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, val_ptr);

    let url_buf: [4096]u8 = [0; 4096];
    const actual_url_len = @min(url_len, url_buf.len);
    @memcpy(url_buf[0..actual_url_len], url_ptr.?[0..actual_url_len]);
    const url_slice = url_buf[0..actual_url_len];

    let val_buf: [4096]u8 = [0; 4096];
    const actual_val_len = @min(val_len, val_buf.len);
    @memcpy(val_buf[0..actual_val_len], val_ptr.?[0..actual_val_len]);
    const val_slice = val_buf[0..actual_val_len];

    const jar = dom_ctx.cookie_jar.?;
    * = jar.setFromDocumentCookie(url_slice, val_slice);
    return jsNull();
}

@c fn js_capsurf_open_popup(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let url_str: []const u8 = "about:blank";
    let u_ptr: ([*c]const u8)? = null;
    if (argc >= 1) {
        let u_len: usize = 0;
        u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[0] }, 0);
        if (u_ptr != null && u_len > 0) {
            url_str = unsafe { u_ptr.?[0..u_len] };
        }
    }
    defer if (u_ptr != null) JS_FreeCString(ctx, u_ptr);
    let noopener = false;
    if (argc >= 2) {
        let flag: i32 = 0;
        if ((JS_ToInt32(ctx, &flag, unsafe { argv[1] })) == 0) {
            noopener = flag != 0;
        }
    }
    dom_ctx.addPopupRecordWithFlags(url_str, noopener);
    return jsNull();
}

@c fn js_capsurf_cov_hit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.cov_hit_hook == null || dom_ctx.session_opaque == null) return jsUndefined();
    let sid: i32 = 0;
    let ridx: i32 = 0;
    if ((JS_ToInt32(ctx, &sid, unsafe { argv[0] })) != 0) return jsUndefined();
    if ((JS_ToInt32(ctx, &ridx, unsafe { argv[1] })) != 0) return jsUndefined();
    if (sid >= 0 && ridx >= 0) {
        * = dom_ctx.cov_hit_hook.?(dom_ctx.session_opaque.?, @as(u32, @intCast(sid)), @as(u32, @intCast(ridx)));
    }
    return jsUndefined();
}

@c fn js_capsurf_on_eval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return JS_DupValue(ctx, unsafe { argv[0] });
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.on_eval_hook == null || dom_ctx.session_opaque == null) {
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    let len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (c_ptr == null) return JS_DupValue(ctx, unsafe { argv[0] });
    defer JS_FreeCString(ctx, c_ptr);
    const code_slice: []const u8 = if (len > 0) unsafe { c_ptr.?[0..len] } else "";
    let did_alloc = false;
    if (out := dom_ctx.on_eval_hook.?(dom_ctx.session_opaque.?, code_slice, &did_alloc)) {
        const js_s = jsNewString(ctx, out);
        if (did_alloc) {
            unsafe { std.heap.c_allocator.free(out); }
        }
        return js_s;
    }
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_capsurf_native_record_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr != null) {
        defer JS_FreeCString(ctx, u_ptr);
        let m_str: []const u8 = "application/octet-stream";
        let m_ptr: ([*c]const u8)? = null;
        if (argc >= 2) {
            let m_len: usize = 0;
            m_ptr = JS_ToCStringLen2(ctx, &m_len, unsafe { argv[1] }, 0);
            if (m_ptr != null) {
                m_str = unsafe { m_ptr.?[0..m_len] };
            }
        }
        defer if (m_ptr != null) JS_FreeCString(ctx, m_ptr);

        let meth_str: []const u8 = "GET";
        let meth_ptr: ([*c]const u8)? = null;
        if (argc >= 3) {
            let meth_len: usize = 0;
            meth_ptr = JS_ToCStringLen2(ctx, &meth_len, unsafe { argv[2] }, 0);
            if (meth_ptr != null && meth_len > 0) {
                meth_str = unsafe { meth_ptr.?[0..meth_len] };
            }
        }
        defer if (meth_ptr != null) JS_FreeCString(ctx, meth_ptr);

        let pd_str: []const u8 = "";
        let pd_ptr: ([*c]const u8)? = null;
        let has_pd = false;
        if (argc >= 4 && unsafe { argv[3].tag != 2 && argv[3].tag != 3 }) {
            const arg3 = unsafe { argv[3] };
            let got_u8 = false;
            if (arg3.tag == JS_TAG_OBJECT) {
                let u8_len: usize = 0;
                const u8_ptr = JS_GetUint8Array(ctx, &u8_len, arg3);
                if (u8_ptr != null) {
                    if (u8_len > 0) {
                        pd_str = unsafe { u8_ptr.?[0..u8_len] };
                    }
                    has_pd = true;
                    got_u8 = true;
                } else {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                }
            }
            if (!got_u8) {
                let pd_len: usize = 0;
                pd_ptr = JS_ToCStringLen2(ctx, &pd_len, arg3, 0);
                if (pd_ptr != null) {
                    pd_str = unsafe { pd_ptr.?[0..pd_len] };
                    has_pd = true;
                }
            }
        }
        defer if (pd_ptr != null) JS_FreeCString(ctx, pd_ptr);

        dom_ctx.addFetchRecordWithMethod(u_ptr.?[0..u_len], m_str, meth_str, pd_str, has_pd);
    }
    return jsNull();
}

@c fn js_capsurf_get_external_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNewString(ctx, "");
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    return jsNewString(ctx, dom_ctx.external_css);
}

@c fn js_capsurf_get_extra_headers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (dom_ctx.extra_headers.len == 0 || std.mem.eql(u8, dom_ctx.extra_headers, "{}")) {
        return jsNull();
    }
    return jsNewString(ctx, dom_ctx.extra_headers);
}

@c fn js_capsurf_native_set_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsInt(0);
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsInt(0);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };

    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) return jsInt(0);

    let delay_ms: i64 = 0;
    if (argc >= 2) {
        let d: i64 = 0;
        if (JS_ToInt64(ctx, &d, unsafe { argv[1] }) == 0) {
            delay_ms = d;
        }
    }
    let is_interval = false;
    if (argc >= 3) {
        is_interval = jsToBool(ctx, unsafe { argv[2] });
    }
    const now_ms = getMilliTimestamp();
    const kind = if (!is_interval && delay_ms <= 0) TaskQueueKind.Immediate else TaskQueueKind.Timed;
    const tid = dom_ctx.scheduler.schedule(ctx, kind, cb, delay_ms, now_ms, is_interval);
    if (tid <= 0x7FFFFFFF) {
        return jsInt(@as(i32, @intCast(tid)));
    }
    return jsFloat(@as(f64, @floatFromInt(tid)));
}

@c fn js_capsurf_native_clear_timer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let tid: i64 = 0;
    if (JS_ToInt64(ctx, &tid, unsafe { argv[0] }) == 0 && tid > 0) {
        * = dom_ctx.scheduler.cancel(ctx, @as(u64, @intCast(tid)));
    }
    return jsUndefined();
}

@tls let g_dom_raw_rt_ptr: *!? = null;

@c fn js_capsurf_register_event_subclasses(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerStandaloneEventSubclasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_messaging_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerMessagingClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_abort_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerAbortClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_performance_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerPerformanceClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_highlight_scheduler_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerHighlightSchedulerClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_navigator_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerNavigatorClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_ui_event_subclasses(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerUiEventSubclasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_history_location_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerHistoryLocationClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_xhr_sse_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerXhrSseClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_pure_html_reflect_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        register_htmlfontelement_idl(ctx, rt, g);
        register_htmldetailselement_idl(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_request_response_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerRequestResponseClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_formdata_filereader_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerFormDataFileReaderClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_web_apis_misc_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerWebApisMiscClasses(ctx, rt, g);
        registerTrustedTypesClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_fetch_core(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerFetchCore(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_indexeddb_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerIndexedDBClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_register_custom_element_and_dialog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (ptr := g_dom_raw_rt_ptr) {
        const rt = unsafe { @as(*JSRuntime, @ptrCast(ptr)) };
        const g = JS_GetGlobalObject(ctx);
        registerCustomElementAndDialogClasses(ctx, rt, g);
        JS_FreeValue(ctx, g);
    }
    return jsUndefined();
}

@c fn js_capsurf_native_pump_timers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const ptr = JS_GetContextOpaque(ctx);
    if (ptr == null) return jsInt(0);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };

    let max_steps: u32 = 256;
    if (argc >= 1) {
        let ms: i32 = 0;
        if (JS_ToInt32(ctx, &ms, unsafe { argv[0] }) == 0 && ms > 0) {
            max_steps = @as(u32, @intCast(ms));
        }
    }
    let now_ms = getMilliTimestamp();
    if (argc >= 2) {
        let nm: i64 = 0;
        if (JS_ToInt64(ctx, &nm, unsafe { argv[1] }) == 0) {
            now_ms = nm;
        }
    }

    let executed: u32 = 0;
    while (executed < max_steps) : (executed += 1) {
        if (!dom_ctx.scheduler.stepScheduler(ctx, now_ms)) {
            break;
        }
    }
    return jsInt(@as(i32, @intCast(executed)));
}

fn alignWebIdlCtorPrototypes(ctx: *JSContext, global: JSValue) {
    const et_ctor = JS_GetPropertyStr(ctx, global, "EventTarget");
    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
    const html_ctor = JS_GetPropertyStr(ctx, global, "HTMLElement");
    const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
    const ce_ctor = JS_GetPropertyStr(ctx, global, "CustomEvent");
    const as_ctor = JS_GetPropertyStr(ctx, global, "AbortSignal");

    if (JS_IsFunction(ctx, node_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, node_ctor, et_ctor);
    }
    if (JS_IsFunction(ctx, el_ctor) && JS_IsFunction(ctx, node_ctor)) {
        * = JS_SetPrototype(ctx, el_ctor, node_ctor);
    }
    if (JS_IsFunction(ctx, doc_ctor) && JS_IsFunction(ctx, node_ctor)) {
        * = JS_SetPrototype(ctx, doc_ctor, node_ctor);
    }
    if (JS_IsFunction(ctx, html_ctor) && JS_IsFunction(ctx, el_ctor)) {
        * = JS_SetPrototype(ctx, html_ctor, el_ctor);
    }
    if (JS_IsFunction(ctx, ce_ctor) && JS_IsFunction(ctx, ev_ctor)) {
        * = JS_SetPrototype(ctx, ce_ctor, ev_ctor);
    }
    if (JS_IsFunction(ctx, as_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, as_ctor, et_ctor);
    }

    JS_FreeValue(ctx, et_ctor);
    JS_FreeValue(ctx, node_ctor);
    JS_FreeValue(ctx, el_ctor);
    JS_FreeValue(ctx, doc_ctor);
    JS_FreeValue(ctx, html_ctor);
    JS_FreeValue(ctx, ev_ctor);
    JS_FreeValue(ctx, ce_ctor);
    JS_FreeValue(ctx, as_ctor);
}

pub fn mountDom(
    ctx: *JsContext,
    doc: *Document,
    layout: *LayoutTree?,
    cookie_jar: (*CookieJar)? = null,
    extra_headers: []const u8 = "",
): (*JsDomContext)! {
    const raw_ctx = ctx.raw_ctx;
    const raw_rt = ctx.runtime.raw_rt;
    g_dom_raw_rt_ptr = unsafe { @ptrCast(raw_rt) };

    if (g_element_class_id == 0) {
        * = JS_NewClassID(raw_rt, &g_element_class_id);
    }
    const el_class_def = JSClassDef {
        class_name: "Element",
        finalizer: js_element_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(raw_rt, g_element_class_id, &el_class_def);

    if (g_document_class_id == 0) {
        * = JS_NewClassID(raw_rt, &g_document_class_id);
    }
    const doc_class_def = JSClassDef {
        class_name: "Document",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(raw_rt, g_document_class_id, &doc_class_def);

    // Setup Element Prototype
    const el_proto = JS_NewObject(raw_ctx);
    defineMethod(raw_ctx, el_proto, "getAttribute", js_element_get_attribute, 1);
    defineMethod(raw_ctx, el_proto, "setAttribute", js_element_set_attribute, 2);
    defineMethod(raw_ctx, el_proto, "removeAttribute", js_element_remove_attribute, 1);
    defineMethod(raw_ctx, el_proto, "hasAttribute", js_element_has_attribute, 1);
    defineMethod(raw_ctx, el_proto, "getAttributeNames", js_element_get_attribute_names, 0);
    defineMethod(raw_ctx, el_proto, "getAttributeNS", js_element_get_attribute_ns, 2);
    defineMethod(raw_ctx, el_proto, "setAttributeNS", js_element_set_attribute_ns, 3);
    defineMethod(raw_ctx, el_proto, "removeAttributeNS", js_element_remove_attribute_ns, 2);
    defineMethod(raw_ctx, el_proto, "hasAttributeNS", js_element_has_attribute_ns, 2);
    defineMethod(raw_ctx, el_proto, "cloneNode", js_element_clone_node, 1);
    defineMethod(raw_ctx, el_proto, "_getRawAttrs", js_element_get_raw_attrs, 0);
    defineMethod(raw_ctx, el_proto, "appendChild", js_element_append_child, 1);
    defineMethod(raw_ctx, el_proto, "insertBefore", js_element_insert_before, 2);
    defineMethod(raw_ctx, el_proto, "removeChild", js_element_remove_child, 1);
    defineMethod(raw_ctx, el_proto, "replaceChild", js_element_replace_child, 2);
    defineMethod(raw_ctx, el_proto, "getBoundingClientRect", js_element_get_bounding_client_rect, 0);
    defineMethod(raw_ctx, el_proto, "querySelector", js_element_query_selector, 1);
    defineMethod(raw_ctx, el_proto, "querySelectorAll", js_element_query_selector_all, 1);
    defineMethod(raw_ctx, el_proto, "matches", js_element_matches, 1);
    defineMethod(raw_ctx, el_proto, "closest", js_element_closest, 1);

    defineGetterSetter(raw_ctx, el_proto, "id", js_element_get_id, js_element_set_id);
    defineGetterSetter(raw_ctx, el_proto, "className", js_element_get_class_name, js_element_set_class_name);
    defineGetterSetter(raw_ctx, el_proto, "tagName", js_element_get_tag_name, null);
    defineGetterSetter(raw_ctx, el_proto, "nodeType", js_element_get_node_type, null);
    defineGetterSetter(raw_ctx, el_proto, "nodeValue", js_element_get_node_value, js_element_set_node_value);
    defineGetterSetter(raw_ctx, el_proto, "textContent", js_element_get_text_content, js_element_set_text_content);
    defineGetterSetter(raw_ctx, el_proto, "innerHTML", js_element_get_inner_html, js_element_set_inner_html);
    defineGetterSetter(raw_ctx, el_proto, "outerHTML", js_element_get_outer_html, null);
    defineGetterSetter(raw_ctx, el_proto, "parentElement", js_element_get_parent_element, null);
    defineGetterSetter(raw_ctx, el_proto, "parentNode", js_element_get_parent_node, js_element_set_parent_node);
    defineGetterSetter(raw_ctx, el_proto, "ownerDocument", js_element_get_owner_document, null);
    defineGetterSetter(raw_ctx, el_proto, "firstChild", js_element_get_first_child, null);
    defineGetterSetter(raw_ctx, el_proto, "firstElementChild", js_element_get_first_element_child, null);
    defineGetterSetter(raw_ctx, el_proto, "lastChild", js_element_get_last_child, null);
    defineGetterSetter(raw_ctx, el_proto, "previousSibling", js_element_get_previous_sibling, null);
    defineGetterSetter(raw_ctx, el_proto, "nextSibling", js_element_get_next_sibling, null);
    defineGetterSetter(raw_ctx, el_proto, "offsetWidth", js_element_get_offset_width, null);
    defineGetterSetter(raw_ctx, el_proto, "offsetHeight", js_element_get_offset_height, null);
    defineGetterSetter(raw_ctx, el_proto, "offsetLeft", js_element_get_offset_left, null);
    defineGetterSetter(raw_ctx, el_proto, "offsetTop", js_element_get_offset_top, null);
    defineGetterSetter(raw_ctx, el_proto, "clientWidth", js_element_get_client_width, null);
    defineGetterSetter(raw_ctx, el_proto, "clientHeight", js_element_get_client_height, null);
    defineGetterSetter(raw_ctx, el_proto, "clientLeft", js_element_get_client_left, null);
    defineGetterSetter(raw_ctx, el_proto, "clientTop", js_element_get_client_top, null);
    defineGetterSetter(raw_ctx, el_proto, "scrollWidth", js_element_get_scroll_width, null);
    defineGetterSetter(raw_ctx, el_proto, "scrollHeight", js_element_get_scroll_height, null);

    JS_SetClassProto(raw_ctx, g_element_class_id, el_proto);

    // Setup Document Prototype
    const doc_proto = JS_NewObject(raw_ctx);
    defineMethod(raw_ctx, doc_proto, "querySelector", js_document_query_selector, 1);
    defineMethod(raw_ctx, doc_proto, "querySelectorAll", js_document_query_selector_all, 1);
    defineMethod(raw_ctx, doc_proto, "getElementById", js_document_get_element_by_id, 1);
    defineMethod(raw_ctx, doc_proto, "createElement", js_document_create_element, 1);
    defineMethod(raw_ctx, doc_proto, "createDocumentFragment", js_document_create_document_fragment, 0);
    defineGetterSetter(raw_ctx, doc_proto, "parentNode", js_document_get_parent_node, null);
    defineMethod(raw_ctx, doc_proto, "getElementsByName", js_document_get_elements_by_name, 1);
    defineMethod(raw_ctx, doc_proto, "elementFromPoint", js_document_element_from_point, 2);
    defineMethod(raw_ctx, doc_proto, "caretPositionFromPoint", js_document_caret_position_from_point, 2);
    defineGetterSetter(raw_ctx, doc_proto, "head", js_document_get_head, null);
    defineGetterSetter(raw_ctx, doc_proto, "implementation", js_document_get_implementation, null);
    defineGetterSetter(raw_ctx, doc_proto, "body", js_document_get_body, null);
    defineGetterSetter(raw_ctx, doc_proto, "title", js_document_get_title, js_document_set_title);
    defineGetterSetter(raw_ctx, doc_proto, "nodeType", js_document_get_node_type, null);
    defineGetterSetter(raw_ctx, doc_proto, "nodeName", js_document_get_node_name, null);
    defineGetterSetter(raw_ctx, doc_proto, "documentElement", js_document_get_document_element, null);
    defineGetterSetter(raw_ctx, doc_proto, "compatMode", js_document_get_compat_mode, null);
    defineGetterSetter(raw_ctx, doc_proto, "firstChild", js_element_get_first_child, null);
    defineGetterSetter(raw_ctx, doc_proto, "lastChild", js_element_get_last_child, null);
    defineMethod(raw_ctx, doc_proto, "appendChild", js_element_append_child, 1);
    defineMethod(raw_ctx, doc_proto, "insertBefore", js_element_insert_before, 2);
    defineMethod(raw_ctx, doc_proto, "removeChild", js_element_remove_child, 1);
    defineMethod(raw_ctx, doc_proto, "replaceChild", js_element_replace_child, 2);

    JS_SetClassProto(raw_ctx, g_document_class_id, doc_proto);

    // Allocate JsDomContext
    let dom_ctx = unsafe { std.heap.c_allocator.create(JsDomContext) } catch return error.DomContextAllocFailed;
    dom_ctx.* = JsDomContext {
        doc: doc,
        layout: layout,
        cookie_jar: cookie_jar,
        extra_headers: extra_headers,
        element_class_id: g_element_class_id,
        document_class_id: g_document_class_id,
        raw_ctx: raw_ctx,
    };
    JS_SetContextOpaque(raw_ctx, unsafe { @ptrCast(dom_ctx) });

    // Create document instance
    const doc_val = JS_NewObjectClass(raw_ctx, g_document_class_id);
    * = JS_SetOpaque(doc_val, unsafe { @ptrCast(dom_ctx) });
    * = JS_SetPropertyStr(raw_ctx, doc_val, "_nid", jsInt(0));
    if (doc.has_doctype) {
        const dt_info = JS_NewObject(raw_ctx);
        * = JS_SetPropertyStr(raw_ctx, dt_info, "name", jsNewString(raw_ctx, doc.doctype_name));
        * = JS_SetPropertyStr(raw_ctx, dt_info, "publicId", jsNewString(raw_ctx, doc.doctype_public_id));
        * = JS_SetPropertyStr(raw_ctx, dt_info, "systemId", jsNewString(raw_ctx, doc.doctype_system_id));
        * = JS_SetPropertyStr(raw_ctx, doc_val, "_doctypeInfo", dt_info);
    } else {
        * = JS_SetPropertyStr(raw_ctx, doc_val, "_doctypeInfo", jsNull());
    }
    if (doc.leading_comments.items.len > 0) {
        const kids = JS_NewArray(raw_ctx);
        let idx: u32 = 0;
        for (cid of doc.leading_comments.items) {
            const c_val = createJsElement(raw_ctx, dom_ctx, cid);
            * = JS_SetPropertyStr(raw_ctx, c_val, "ownerDocument", JS_DupValue(raw_ctx, doc_val));
            * = JS_SetPropertyStr(raw_ctx, c_val, "parentNode", JS_DupValue(raw_ctx, doc_val));
            * = JS_SetPropertyUint32(raw_ctx, kids, idx, c_val);
            idx += 1;
        }
        if (doc.root_element != NULL_NODE) {
            const r_val = createJsElement(raw_ctx, dom_ctx, doc.root_element);
            * = JS_SetPropertyStr(raw_ctx, r_val, "ownerDocument", JS_DupValue(raw_ctx, doc_val));
            * = JS_SetPropertyStr(raw_ctx, r_val, "parentNode", JS_DupValue(raw_ctx, doc_val));
            * = JS_SetPropertyUint32(raw_ctx, kids, idx, r_val);
            idx += 1;
        }
        * = JS_DefinePropertyValueStr(raw_ctx, doc_val, "_children", kids, 3);
    }

    // Register globals
    const global_obj = ctx.getGlobal();
    defer ctx.freeValue(global_obj);

    * = JS_SetPropertyStr(raw_ctx, global_obj, "_nid", jsInt(-1));
    defineMethod(raw_ctx, global_obj, "__capsurf_get_computed_prop", js_get_computed_prop, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_has_native_transform_translate", js_capsurf_has_native_transform_translate, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_layout_box", js_get_layout_box, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_root_scroll_size", js_capsurf_get_root_scroll_size, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_adopted_css", js_set_adopted_css, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_popover_open", js_set_popover_open, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_overlay_transition", js_set_overlay_transition, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_checked_state", js_set_checked_state, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_setFocusedNode", js_capsurf_set_focused_node, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_attach_shadow_native", js_capsurf_attach_shadow_native, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_slot_assign_native", js_capsurf_slot_assign_native, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_node_append_child", js_capsurf_node_append_child, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_node_insert_before", js_capsurf_node_insert_before, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_node_remove_child", js_capsurf_node_remove_child, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_set_timeout", js_capsurf_native_set_timeout, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_clear_timer", js_capsurf_native_clear_timer, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_pump_timers", js_capsurf_native_pump_timers, 2);

    // Expose Element and Document constructors
    const el_ctor = JS_NewObject(raw_ctx);
    * = JS_SetPropertyStr(raw_ctx, el_ctor, "prototype", JS_DupValue(raw_ctx, el_proto));
    * = JS_SetPropertyStr(raw_ctx, el_proto, "constructor", JS_DupValue(raw_ctx, el_ctor));
    * = JS_SetPropertyStr(raw_ctx, global_obj, "Element", el_ctor);

    const doc_ctor = JS_NewObject(raw_ctx);
    * = JS_SetPropertyStr(raw_ctx, doc_ctor, "prototype", JS_DupValue(raw_ctx, doc_proto));
    * = JS_SetPropertyStr(raw_ctx, doc_proto, "constructor", JS_DupValue(raw_ctx, doc_ctor));
    * = JS_SetPropertyStr(raw_ctx, global_obj, "Document", doc_ctor);

    const win_proto = JS_NewObject(raw_ctx);
    const win_ctor = JS_NewObject(raw_ctx);
    * = JS_SetPropertyStr(raw_ctx, win_ctor, "prototype", JS_DupValue(raw_ctx, win_proto));
    * = JS_SetPropertyStr(raw_ctx, win_proto, "constructor", JS_DupValue(raw_ctx, win_ctor));
    * = JS_SetPropertyStr(raw_ctx, global_obj, "Window", win_ctor);

    * = JS_DefinePropertyValueStr(raw_ctx, global_obj, "document", doc_val, 1 | 4);
    * = JS_SetPropertyStr(raw_ctx, global_obj, "window", JS_DupValue(raw_ctx, global_obj));
    * = JS_SetPropertyStr(raw_ctx, global_obj, "globalThis", JS_DupValue(raw_ctx, global_obj));
    * = JS_SetPropertyStr(raw_ctx, global_obj, "self", JS_DupValue(raw_ctx, global_obj));

    // Register console
    const console_obj = JS_NewObject(raw_ctx);
    defineMethod(raw_ctx, console_obj, "log", js_console_log, 1);
    defineMethod(raw_ctx, console_obj, "info", js_console_info, 1);
    defineMethod(raw_ctx, console_obj, "warn", js_console_warn, 1);
    defineMethod(raw_ctx, console_obj, "error", js_console_error, 1);
    defineMethod(raw_ctx, console_obj, "debug", js_console_debug, 1);
    defineMethod(raw_ctx, console_obj, "dir", js_console_dir, 1);
    defineMethod(raw_ctx, console_obj, "trace", js_console_trace, 1);
    defineMethod(raw_ctx, console_obj, "__capsurf_timeEnd", js_console_time_end, 1);
    * = JS_SetPropertyStr(raw_ctx, global_obj, "console", console_obj);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_find_node_by_id", js_capsurf_find_node_by_id, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_load_fixture", js_capsurf_load_fixture, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_cookie_header", js_capsurf_get_cookie_header, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_extra_headers", js_capsurf_get_extra_headers, 0);
    defineGetterSetter(raw_ctx, global_obj, "__capsurf_external_css_text", js_capsurf_get_external_css_text, null);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_cookie", js_capsurf_set_cookie, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_native_record_fetch", js_capsurf_native_record_fetch, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_open_popup", js_capsurf_open_popup, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_cov_hit", js_capsurf_cov_hit, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_on_eval", js_capsurf_on_eval, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_report_exception", js_report_exception, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_quirks_mode", js_capsurf_set_quirks_mode, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_media_query", js_capsurf_eval_media_query, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_parse_color", js_capsurf_parse_color, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_supports", js_capsurf_eval_supports, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_css_math", js_capsurf_eval_css_math, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_math", js_capsurf_is_valid_css_math, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_transform", js_capsurf_is_valid_css_transform, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_rotate", js_capsurf_is_valid_css_rotate, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_scale", js_capsurf_is_valid_css_scale, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_translate", js_capsurf_is_valid_css_translate, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_opacity", js_capsurf_is_valid_css_opacity, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_color", js_capsurf_is_valid_css_color, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_z_index", js_capsurf_is_valid_css_z_index, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_flex_basis", js_capsurf_is_valid_css_flex_basis, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_anim_iter_count", js_capsurf_is_valid_css_anim_iter_count, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_len_pct", js_capsurf_is_valid_css_len_pct, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_time_list", js_capsurf_is_valid_css_time_list, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_gap", js_capsurf_is_valid_css_gap, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_filter", js_capsurf_is_valid_css_filter, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_box_shadow", js_capsurf_is_valid_css_box_shadow, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_font_weight", js_capsurf_is_valid_css_font_weight, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_font_stretch", js_capsurf_is_valid_css_font_stretch, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_line_height", js_capsurf_is_valid_css_line_height, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_border_radius", js_capsurf_is_valid_css_border_radius, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_border_corner_radius", js_capsurf_is_valid_css_border_corner_radius, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_margin_shorthand", js_capsurf_is_valid_css_margin_shorthand, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_padding_shorthand", js_capsurf_is_valid_css_padding_shorthand, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_outline_style", js_capsurf_is_valid_css_outline_style, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_border_width", js_capsurf_is_valid_css_border_width, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_border_style", js_capsurf_is_valid_css_border_style, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_inset", js_capsurf_is_valid_css_inset, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_overflow", js_capsurf_is_valid_css_overflow, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_bg_size", js_capsurf_is_valid_css_bg_size, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_bg_repeat", js_capsurf_is_valid_css_bg_repeat, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_flex_number", js_capsurf_is_valid_css_flex_number, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_order", js_capsurf_is_valid_css_order, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_text_align", js_capsurf_is_valid_css_text_align, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_word_break", js_capsurf_is_valid_css_word_break, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_overflow_wrap", js_capsurf_is_valid_css_overflow_wrap, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_display", js_capsurf_is_valid_css_display, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_position", js_capsurf_is_valid_css_position, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_visibility", js_capsurf_is_valid_css_visibility, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_box_sizing", js_capsurf_is_valid_css_box_sizing, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_flex_direction", js_capsurf_is_valid_css_flex_direction, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_flex_wrap", js_capsurf_is_valid_css_flex_wrap, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_align_self_or_items", js_capsurf_is_valid_css_align_self_or_items, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_content_dist", js_capsurf_is_valid_css_content_dist, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_grid_auto_flow", js_capsurf_is_valid_css_grid_auto_flow, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_pointer_events", js_capsurf_is_valid_css_pointer_events, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_user_select", js_capsurf_is_valid_css_user_select, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_resize", js_capsurf_is_valid_css_resize, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_list_style_position", js_capsurf_is_valid_css_list_style_position, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_list_style_type", js_capsurf_is_valid_css_list_style_type, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_writing_mode", js_capsurf_is_valid_css_writing_mode, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_direction", js_capsurf_is_valid_css_direction, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_unicode_bidi", js_capsurf_is_valid_css_unicode_bidi, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_float", js_capsurf_is_valid_css_float, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_clear", js_capsurf_is_valid_css_clear, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_object_fit", js_capsurf_is_valid_css_object_fit, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_contain", js_capsurf_is_valid_css_contain, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_content_visibility", js_capsurf_is_valid_css_content_visibility, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_isolation", js_capsurf_is_valid_css_isolation, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_is_valid_css_mix_blend_mode", js_capsurf_is_valid_css_mix_blend_mode, 1);

    registerNativeDomException(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCanvas2dHelpers(raw_ctx, global_obj);
    registerXPathClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    comptime if (BuildProfile.ENABLE_CSSOM_FULL_JS) {
        registerCssTypedOmClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    }
    registerCollectionsNodeClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerSelectorHelpers(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomPropsHelpers(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomShorthandTok(raw_ctx, global_obj);
    registerIndexBoot(raw_ctx, global_obj);
    registerIndexDocExt(raw_ctx, global_obj);
    registerWindowCoreEnv(raw_ctx, global_obj);
    registerCssValuesValidHelpers(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomNormHelpers(raw_ctx, global_obj);
    registerCssomColorHelpers(raw_ctx, global_obj);
    registerCssomCascadeHelpers(raw_ctx, global_obj);
    registerCssomComputedHelpers(raw_ctx, global_obj);
    registerCssStyleDeclClass(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomRuleClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerDomParserAndSerializer(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerHtmlShimParser(raw_ctx, global_obj);
    registerElementCoreHelpers(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerElementStyleDirHelpers(raw_ctx, global_obj);
    registerElementScrollGeomHelpers(raw_ctx, global_obj);
    setNativeElIsConnectedFn(nativeElIsConnected);
    registerNodeCoreClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerConstantsAndMasquerade(raw_ctx, global_obj);
    registerFormsInputGlue(raw_ctx, global_obj);
    registerEventsCoreClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerStandaloneEventSubclasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerUiEventSubclasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerNodeDomCore(raw_ctx, global_obj);
    registerFragmentAndShadowClasses(raw_ctx, global_obj);
    comptime if (BuildProfile.ENABLE_ANIMATIONS_CSS) {
        registerAnimationsClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    }
    registerAnimationsCssClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomHelpers(raw_ctx, global_obj);
    registerCssStyleDeclHelpers(raw_ctx, global_obj);
    register_html_reflect_all(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerHtmlClassesBatch1(raw_ctx, global_obj);
    registerHtmlClassesBatch2(raw_ctx, global_obj);
    registerHtmlClassesBatch3(raw_ctx, global_obj);
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        registerSvgClasses(raw_ctx, global_obj);
    }
    registerHtmlInputElement(raw_ctx, global_obj);
    registerHtmlFormsAux(raw_ctx, global_obj);
    registerHtmlFormsCore(raw_ctx, global_obj);
    registerHtmlElementCore(raw_ctx, global_obj);
    registerHtmlFormsExtra(raw_ctx, global_obj);
    registerElementExt(raw_ctx, global_obj);
    registerHtmlInnerTextAndSlot(raw_ctx, global_obj);
    registerHtmlImageAndIframe(raw_ctx, global_obj);
    registerHtmlMediaAndTrack(raw_ctx, global_obj);
    registerWindowPageOps(raw_ctx, global_obj);
    registerWindowCssRules(raw_ctx, global_obj);
    registerWindowCssRawMap(raw_ctx, global_obj);
    registerWindowCssUsedGeom(raw_ctx, global_obj);
    registerWindowCssUsedP1(raw_ctx, global_obj);
    registerWindowCssUsedMid(raw_ctx, global_obj);
    registerWindowCssUsedP2(raw_ctx, global_obj);
    registerWindowCssGcs(raw_ctx, global_obj);
    comptime if (BuildProfile.ENABLE_CSSOM_FULL_JS) {
        registerWindowCssTypedOm(raw_ctx, global_obj);
    }
    registerWindowLifecycleAndDoc(raw_ctx, global_obj);
    registerWindowTailGlobals(raw_ctx, global_obj);
    registerWindowKbdFocus(raw_ctx, global_obj);
    registerWindowHitPointer(raw_ctx, global_obj);
    registerCanvas2DClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        registerFontsClasses(raw_ctx, global_obj);
    }
    registerEditingModelContext(raw_ctx, global_obj);
    registerLocksAndWsClasses(raw_ctx, global_obj);
    registerGeoAudioClasses(raw_ctx, global_obj);
    registerTimersAndRaf(raw_ctx, global_obj);
    registerEncodingClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCompressionClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCryptoClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCollectionClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerURLClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerGeometryClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerRangeClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerStorageClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerTraversalClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerSelectionClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerObserverClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerAttrMapClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerFetchClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerBlobFileClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerStreamsCoreClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_pure_html_reflect_classes", js_capsurf_register_pure_html_reflect_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_request_response_classes", js_capsurf_register_request_response_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_formdata_filereader_classes", js_capsurf_register_formdata_filereader_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_web_apis_misc_classes", js_capsurf_register_web_apis_misc_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_fetch_core", js_capsurf_register_fetch_core, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_indexeddb_classes", js_capsurf_register_indexeddb_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_custom_element_and_dialog", js_capsurf_register_custom_element_and_dialog, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_parse_html_doc", js_capsurf_parse_html_doc, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_create_empty_html_doc", js_capsurf_create_empty_html_doc, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_parse_html_streaming", js_capsurf_parse_html_streaming, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_parse_html_fragment", js_capsurf_parse_html_fragment, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_event_subclasses", js_capsurf_register_event_subclasses, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_messaging_classes", js_capsurf_register_messaging_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_abort_classes", js_capsurf_register_abort_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_performance_classes", js_capsurf_register_performance_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_highlight_scheduler_classes", js_capsurf_register_highlight_scheduler_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_navigator_classes", js_capsurf_register_navigator_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_ui_event_subclasses", js_capsurf_register_ui_event_subclasses, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_history_location_classes", js_capsurf_register_history_location_classes, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_register_xhr_sse_classes", js_capsurf_register_xhr_sse_classes, 0);

    const saved_limit = ctx.runtime.state.reduction_limit;
    ctx.runtime.state.reduction_limit = 0;
    ctx.runtime.resetReductions();

    let shim_val = jsUndefined();
    let used_ext = false;
    if (ext_cstr := std.c.getenv("CAPSURF_RUNTIME_JS")) {
        const ext_path = std.mem.span(ext_cstr);
        if (ext_path.len > 0) {
            const fd = std.c.open(ext_cstr, .{});
            if (fd >= 0) {
                defer * = std.c.close(fd);
                let out = OwnedBytes.init(std.heap.page_allocator);
                let chunk: [8192]u8 = [0; 8192];
                while (true) {
                    const n = std.c.read(fd, &chunk, chunk.len);
                    if (n <= 0) break;
                    const un: usize = @intCast(n);
                    out.appendSlice(chunk[0..un]) catch break;
                }
                if (out.items.len > 0) {
                    shim_val = ctx.eval(out.items);
                    used_ext = true;
                }
            }
        }
    }
    if (!used_ext) {
        // Assemble and evaluate modular runtime shim
        let total_len: usize = 0;
        let chunk_idx: usize = 0;
        while (chunk_idx < RUNTIME_CHUNKS.len) : (chunk_idx += 1) {
            total_len += RUNTIME_CHUNKS[chunk_idx].len;
        }

        const runtime_buf = unsafe { std.heap.page_allocator.alloc(u8, total_len) } catch return error.RuntimeSourceAllocFailed;
        defer unsafe { std.heap.page_allocator.free(runtime_buf); }

        let offset: usize = 0;
        let copy_idx: usize = 0;
        while (copy_idx < RUNTIME_CHUNKS.len) : (copy_idx += 1) {
            const chunk = RUNTIME_CHUNKS[copy_idx];
            @memcpy(runtime_buf[offset .. offset + chunk.len], chunk);
            offset += chunk.len;
        }

        shim_val = ctx.eval(runtime_buf);
    }

    ctx.runtime.state.reduction_limit = saved_limit;
    ctx.runtime.resetReductions();

    if (jsIsException(shim_val)) {
        const exc = ctx.getException();
        const exc_str = ctx.toCString(exc);
        defer unsafe { std.heap.c_allocator.free(exc_str); }
        defer ctx.freeValue(exc);
        std.debug.print("Runtime shim eval error: {s}\n", .{exc_str});
    }
    ctx.freeValue(shim_val);

    registerShimBootBridges(raw_ctx, global_obj);
    registerDomBindingTail(raw_ctx, global_obj);

    mountNativeWebApis(ctx) catch {};
    alignWebIdlCtorPrototypes(raw_ctx, global_obj);

    if (lt := layout) {
        if (lt.viewport_width > 0.0 && lt.viewport_height > 0.0) {
            const global_sync = ctx.getGlobal();
            defer ctx.freeValue(global_sync);
            * = JS_DefinePropertyValueStr(raw_ctx, global_sync, "__capsurf_viewportWidth", jsFloat(@floatCast(lt.viewport_width)), 3);
            * = JS_DefinePropertyValueStr(raw_ctx, global_sync, "__capsurf_viewportHeight", jsFloat(@floatCast(lt.viewport_height)), 3);
        }
    }

    return dom_ctx;
}
