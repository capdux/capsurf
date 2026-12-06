// src/js/dom_binding.cp
// CapSurf QuickJS DOM API Binding Layer
// Mounts W3C DOM Living Standard APIs onto QuickJS-NG for native headless execution.

import { mountNativeWebApis } from "./native_webapis.cp";
import { registerNativeDomException } from "./impl/core_events_impl.cp";
import { registerCanvas2dHelpers, registerCanvas2DClasses } from "./impl/canvas2d_impl.cp";
import { registerCssomHelpers } from "./impl/cssom_impl.cp";
import { registerCssStyleDeclHelpers } from "./impl/css_style_decl_impl.cp";
import { register_html_reflect_all, register_htmlfontelement_idl, register_htmldetailselement_idl } from "./gen/html_reflect_idl.cp";
import { registerEncodingClasses } from "./impl/encoding_impl.cp";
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
import { registerWindowCoreEnv } from "./impl/window_core_env_impl.cp";
import { registerCssValuesValidHelpers } from "./impl/css_values_valid_impl.cp";
import { registerAnimationsClasses } from "./impl/animations_impl.cp";
import { registerAnimationsCssClasses } from "./impl/animations_css_impl.cp";
import { registerCssStyleDeclClass } from "./impl/cssom_style_decl_impl.cp";
import { registerDomParserAndSerializer } from "./impl/dom_parser_impl.cp";
import { registerElementCoreHelpers } from "./impl/element_core_impl.cp";
import { registerNodeCoreClasses } from "./impl/node_core_impl.cp";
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
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPrototype,
    JS_IsFunction,
    JS_Call,
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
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
} from "./qjs_engine.cp";

import { Document, NodeId, NULL_NODE, NodeType, containsDisplayNone } from "../dom/dom.cp";
import { Matcher, SelectorList } from "../css/matcher.cp";
import {
    StyleSheet,
    Cascade,
    ComputedStyle,
    CssPosition,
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
    PROP_JUSTIFY_CONTENT,
    PROP_ALIGN_ITEMS,
} from "../css/cascade.cp";
import { Direction } from "../css/bidi.cp";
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
import { StickyConstraints, computeStickyOffsetWithMargins } from "../layout/paint_list.cp";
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
    dom_mutations: std.ArrayListUnmanaged(DomMutationRecord) = std.ArrayListUnmanaged(DomMutationRecord).empty,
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
        _.dom_mutations.append(std.heap.c_allocator, rec) catch {};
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
            std.heap.page_allocator.free(cs);
            _.cached_styles = null;
        }
        if (cb := _.cached_css_buf) {
            std.heap.page_allocator.free(cb);
            _.cached_css_buf = null;
        }
    }

    fn deinitDomMutations(*_) {
        _.dom_mutations.deinit(std.heap.c_allocator);
        _.dom_mutations = std.ArrayListUnmanaged(DomMutationRecord).empty;
        _.invalidateCachedStyles();
        if (ac := _.adopted_css) {
            std.heap.c_allocator.free(ac);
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

pub fn createJsElement(ctx: *JSContext, dom_ctx: *JsDomContext, node_id: NodeId): JSValue {
    if (node_id == NULL_NODE) {
        return jsNull();
    }
    // 包装器身份缓存：同一 (文档, 节点) 始终返回同一 JS 对象，保证 === 语义
    let key_buf: [64]u8 = undefined;
    const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ unsafe { @intFromPtr(dom_ctx) }, node_id }) catch "";
    let key_z: [65]u8 = undefined;
    if (key.len > 0) {
        @memcpy(key_z[0..key.len], key);
        key_z[key.len] = 0;
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let cache = JS_GetPropertyStr(ctx, global_obj, "__capsurf_wrappers");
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
        const weak_cache = JS_GetPropertyStr(ctx, global_obj, "__capsurf_weak_wrappers");
        if (jsIsObject(weak_cache)) {
            const wref = JS_GetPropertyStr(ctx, weak_cache, unsafe { @ptrCast(&key_z) });
            if (jsIsObject(wref)) {
                const deref_fn = JS_GetPropertyStr(ctx, wref, "deref");
                if (JS_IsFunction(ctx, deref_fn)) {
                    let dummy_args: [1]JSValue = [jsUndefined()];
                    const target = JS_Call(ctx, deref_fn, wref, 0, unsafe { @ptrCast(&dummy_args) });
                    JS_FreeValue(ctx, deref_fn);
                    if (jsIsObject(target)) {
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
    let el = std.heap.c_allocator.create(JsElement) catch return jsNull();
    el.* = JsElement {
        dom_ctx: dom_ctx,
        node_id: node_id,
    };
    * = JS_SetOpaque(el_val, unsafe { @ptrCast(el) });
    * = JS_DefinePropertyValueStr(ctx, el_val, "_nid", jsInt(@intCast(node_id)), 3);
    * = JS_DefinePropertyValueStr(ctx, el_val, "_id", jsInt(@intCast(node_id)), 3);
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
    let buf = std.ArrayListUnmanaged(u8).empty;
    errdefer buf.deinit(doc.allocator);
    while (child != NULL_NODE) {
        const cnode = &doc.nodes.items[@as(usize, child)];
        if (cnode.node_type == NodeType.Text) {
            buf.appendSlice(doc.allocator, cnode.text_content) catch {};
        } else if (cnode.node_type == NodeType.Element) {
            const sub = getNodeText(doc, child);
            if (sub.len > 0) {
                buf.appendSlice(doc.allocator, sub) catch {};
            }
        }
        child = cnode.next_sibling;
    }
    return buf.toOwnedSlice(doc.allocator) catch "";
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
        std.heap.c_allocator.destroy(el);
    }
}

@c fn js_element_get_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(attr_name);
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
    const attr_name = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(attr_name);
    const attr_val = jsToSlice(ctx, unsafe { argv[1] });
    defer std.heap.page_allocator.free(attr_val);
    const attr_name_dup = el.dom_ctx.doc.allocString(attr_name) catch attr_name;
    const attr_val_dup = el.dom_ctx.doc.allocString(attr_val) catch attr_val;
    el.dom_ctx.doc.setAttribute(el.node_id, attr_name_dup, attr_val_dup);
    el.dom_ctx.recordAttrModified(el.node_id, attr_name_dup, attr_val_dup);
    el.dom_ctx.layout_dirty = true;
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
    defer std.heap.page_allocator.free(attr_name);
    if (el.dom_ctx.doc.removeAttribute(el.node_id, attr_name)) {
        el.dom_ctx.recordAttrRemoved(el.node_id, attr_name);
    }
    el.dom_ctx.layout_dirty = true;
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
    defer std.heap.page_allocator.free(attr_name);
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsFalse();
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsBool(node.getAttribute(attr_name) != null);
}

fn resolveOrCreateNativeChild(ctx: *JSContext, doc: *Document, child_val: JSValue): NodeId {
    const child_ptr = JS_GetOpaque(child_val, g_element_class_id);
    if (child_ptr != null) {
        const child_el: *JsElement = unsafe { @ptrCast(@alignCast(child_ptr.?)) };
        return child_el.node_id;
    }
    let nt_kind: u8 = 0;
    {
        const nt_val = JS_GetPropertyStr(ctx, child_val, "nodeType");
        defer JS_FreeValue(ctx, nt_val);
        const nt_str = jsToSlice(ctx, nt_val);
        defer std.heap.page_allocator.free(nt_str);
        if (std.mem.eql(u8, nt_str, "3")) nt_kind = 3
        else if (std.mem.eql(u8, nt_str, "8")) nt_kind = 8
        else if (std.mem.eql(u8, nt_str, "11")) nt_kind = 11;
    }
    if (nt_kind == 3 || nt_kind == 8) {
        const data_val = JS_GetPropertyStr(ctx, child_val, "data");
        const data_str = jsToSlice(ctx, data_val);
        JS_FreeValue(ctx, data_val);
        defer std.heap.page_allocator.free(data_str);
        const duped = doc.allocString(data_str) catch return NULL_NODE;
        if (nt_kind == 3) return doc.createTextNode(duped) catch NULL_NODE;
        return doc.createCommentNode(duped) catch NULL_NODE;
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
                    const kid_id = resolveOrCreateNativeChild(ctx, doc, kid_val);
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
        let key_buf: [64]u8 = undefined;
        const key = std.fmt.bufPrint(&key_buf, "w{d}:{d}", .{ unsafe { @intFromPtr(dom_ctx) }, shadow_nid }) catch "";
        if (key.len > 0) {
            let key_z: [65]u8 = undefined;
            @memcpy(key_z[0..key.len], key);
            key_z[key.len] = 0;
            const global_obj = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_obj);
            let cache = JS_GetPropertyStr(ctx, global_obj, "__capsurf_wrappers");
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
    return jsInt(@intCast(shadow_nid));
}

@c fn js_capsurf_node_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsFalse();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    const parent_nid = resolveNodeIdArg(ctx, unsafe { argv[0] });
    if (parent_nid == NULL_NODE || @as(usize, parent_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx.doc, unsafe { argv[1] });
    if (child_nid == NULL_NODE || @as(usize, child_nid) >= dom_ctx.doc.nodes.items.len) return jsFalse();
    const old_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (old_parent != NULL_NODE) {
        dom_ctx.doc.removeChild(child_nid);
        dom_ctx.recordChildRemoved(old_parent, child_nid);
    }
    dom_ctx.doc.appendChild(parent_nid, child_nid);
    const prev_id = dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    dom_ctx.recordChildInserted(parent_nid, prev_id, child_nid);
    dom_ctx.layout_dirty = true;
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
    const child_nid = resolveOrCreateNativeChild(ctx, dom_ctx.doc, unsafe { argv[1] });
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
    const prev_id = dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    dom_ctx.recordChildInserted(parent_nid, prev_id, child_nid);
    dom_ctx.layout_dirty = true;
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
    let eff_parent = parent_nid;
    const cur_parent = dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
    if (cur_parent != NULL_NODE) eff_parent = cur_parent;
    dom_ctx.doc.removeChild(child_nid);
    if (eff_parent != NULL_NODE) {
        dom_ctx.recordChildRemoved(eff_parent, child_nid);
    }
    dom_ctx.layout_dirty = true;
    return jsTrue();
}

@c fn js_element_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const child_nid = resolveOrCreateNativeChild(ctx, el.dom_ctx.doc, unsafe { argv[0] });
    if (child_nid == NULL_NODE) return jsUndefined();
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, child_nid);
        }
    }
    el.dom_ctx.doc.appendChild(el.node_id, child_nid);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, child_nid);
    el.dom_ctx.layout_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const child_nid = resolveOrCreateNativeChild(ctx, el.dom_ctx.doc, unsafe { argv[0] });
    if (child_nid == NULL_NODE) return jsUndefined();

    let ref_node_id: NodeId = NULL_NODE;
    if (argc >= 2) {
        const ref_ptr = JS_GetOpaque(unsafe { argv[1] }, g_element_class_id);
        if (ref_ptr != null) {
            const ref_el: *JsElement = unsafe { @ptrCast(@alignCast(ref_ptr.?)) };
            ref_node_id = ref_el.node_id;
        }
    }
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, child_nid);
        }
    }
    el.dom_ctx.doc.insertBefore(el.node_id, child_nid, ref_node_id);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, child_nid) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, child_nid)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, child_nid);
    el.dom_ctx.layout_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const child_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
    if (child_ptr == null) return jsUndefined();
    const child_el: *JsElement = unsafe { @ptrCast(@alignCast(child_ptr.?)) };
    let parent_id: NodeId = el.node_id;
    if (@as(usize, child_el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const p = el.dom_ctx.doc.nodes.items[@as(usize, child_el.node_id)].parent;
        if (p != NULL_NODE) parent_id = p;
    }
    el.dom_ctx.doc.removeChild(child_el.node_id);
    el.dom_ctx.recordChildRemoved(parent_id, child_el.node_id);
    el.dom_ctx.layout_dirty = true;
    return JS_DupValue(ctx, unsafe { argv[0] });
}

@c fn js_element_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_ptr = JS_GetOpaque(unsafe { argv[0] }, g_element_class_id);
    if (new_ptr == null) return jsUndefined();
    const new_el: *JsElement = unsafe { @ptrCast(@alignCast(new_ptr.?)) };
    const old_ptr = JS_GetOpaque(unsafe { argv[1] }, g_element_class_id);
    if (old_ptr == null) return jsUndefined();
    const old_el: *JsElement = unsafe { @ptrCast(@alignCast(old_ptr.?)) };
    if (@as(usize, new_el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const old_parent = el.dom_ctx.doc.nodes.items[@as(usize, new_el.node_id)].parent;
        if (old_parent != NULL_NODE) {
            el.dom_ctx.recordChildRemoved(old_parent, new_el.node_id);
        }
    }
    el.dom_ctx.recordChildRemoved(el.node_id, old_el.node_id);
    el.dom_ctx.doc.replaceChild(el.node_id, new_el.node_id, old_el.node_id);
    let prev_id: NodeId = NULL_NODE;
    if (@as(usize, new_el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        prev_id = el.dom_ctx.doc.nodes.items[@as(usize, new_el.node_id)].prev_sibling;
    }
    el.dom_ctx.recordChildInserted(el.node_id, prev_id, new_el.node_id);
    el.dom_ctx.layout_dirty = true;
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

fn linkMediaMatchesScreen(media_raw: []const u8): bool {
    const trimmed = std.mem.trim(u8, media_raw, " \t\r\n");
    if (trimmed.len == 0) return true;
    const mql = MediaQueryList.parse(trimmed) catch return false;
    const env = MediaEnv {
        media_type: MediaType.screen,
        width: 1280.0,
        height: 720.0,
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
    defer if (query_slice.len > 0) std.heap.page_allocator.free(query_slice);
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
        defer if (mt_slice.len > 0) std.heap.page_allocator.free(mt_slice);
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
    defer if (color_slice.len > 0) std.heap.page_allocator.free(color_slice);
    const trimmed = std.mem.trim(u8, color_slice, " \t\r\n");
    if (trimmed.len == 0) return jsNull();
    let out_buf: [128]u8 = undefined;
    if (formatted := CssColor.parseColorToCssomString(trimmed, &out_buf)) {
        if (formatted.len > 0) return jsNewString(ctx, formatted);
    }
    return jsNull();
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
    defer if (expr_slice.len > 0) std.heap.page_allocator.free(expr_slice);
    const trimmed = std.mem.trim(u8, expr_slice, " \t\r\n");
    if (trimmed.len == 0) return jsNull();
    const val = evalCssMathExpr(trimmed) catch return jsNull();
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
    defer if (expr_slice.len > 0) std.heap.page_allocator.free(expr_slice);
    const trimmed = std.mem.trim(u8, expr_slice, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    return jsBool(isValidCssMathSyntax(trimmed));
}

fn callStrValidator1(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, pred: *const fn ([]const u8) bool): JSValue {
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const allow_auto = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
    return jsBool(isValidCssAlignSelfOrItemsValue(trimmed, allow_auto));
}
@c fn js_capsurf_is_valid_css_content_dist(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
    const trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len == 0) return jsFalse();
    const allow_neg = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else true;
    return jsBool(isValidCssLenPct(trimmed, allow_neg));
}
@c fn js_capsurf_is_valid_css_time_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    const s = jsToSlice(ctx, unsafe { argv[0] });
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (s.len > 0) std.heap.page_allocator.free(s);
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
    defer if (cond_slice.len > 0) std.heap.page_allocator.free(cond_slice);
    const trimmed = std.mem.trim(u8, cond_slice, " \t\r\n");
    if (trimmed.len == 0) return jsBool(false);
    if (tree := SupportsTree.parse(trimmed)) {
        const tri = evalSupportsNodeTri(ctx, &tree, tree.root, unsafe { argv[1] }, unsafe { argv[2] });
        return jsBool(tri == 1);
    }
    return jsNull();
}

fn collectDocCssInto(doc: *const Document, cookie_jar: (*CookieJar)?, css_buf: []u8): usize {
    let css_len: usize = 0;
    let snid: usize = 0;
    while (snid < doc.nodes.items.len) : (snid += 1) {
        const sn = &doc.nodes.items[snid];
        if (sn.node_type != NodeType.Element) continue;
        if (std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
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
                    if (linkMediaMatchesScreen(media_attr)) {
                        if (href := sn.getAttribute("href")) {
                            let link_buf: [65536]u8 = undefined;
                            let res_opt = MockFixtures.handleFixtureRequest(href, "", "", &link_buf, cookie_jar);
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
        std.heap.c_allocator.free(old_ac);
        dom_ctx.adopted_css = null;
    }
    if (argc >= 1) {
        const css_slice = jsToSlice(ctx, unsafe { argv[0] });
        defer if (css_slice.len > 0) std.heap.page_allocator.free(css_slice);
        if (css_slice.len > 0) {
            dom_ctx.adopted_css = std.heap.c_allocator.dupe(u8, css_slice) catch null;
        }
    }
    dom_ctx.layout_dirty = true;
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
    dom_ctx.layout_dirty = true;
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
            if (raw_slice.len > 0) std.heap.page_allocator.free(raw_slice);
            JS_FreeValue(dom_ctx.raw_ctx.?, anim_val);
        }
        JS_FreeValue(dom_ctx.raw_ctx.?, anim_fn);
        JS_FreeValue(dom_ctx.raw_ctx.?, global_obj);
    }
    const anim_slice = anim_buf[0..anim_len];

    if (anim_slice.len == 0 && !dom_ctx.layout_dirty && (dom_ctx.paint_prepares > 0 || !docHasContainerQuery(dom_ctx.doc))) return;
    dom_ctx.layout_dirty = (anim_slice.len > 0);
    if (lt := dom_ctx.layout) {
        const doc = dom_ctx.doc;
        const count = @max(@as(usize, 1), doc.nodeCount());
        let css_buf = std.heap.page_allocator.alloc(u8, 65536) catch null;
        let css_buf_transferred = false;
        defer if (!css_buf_transferred && css_buf != null) std.heap.page_allocator.free(css_buf.?);
        let css_len: usize = 0;
        if (css_buf != null) {
            css_len = collectDocCssInto(doc, dom_ctx.cookie_jar, css_buf.?);
            css_len = appendExternalCss(css_buf.?, css_len, dom_ctx.external_css);
            css_len = appendAdoptedCss(css_buf.?, css_len, dom_ctx.adopted_css);
        }
        const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
        let sheet_ptr = std.heap.c_allocator.create(StyleSheet) catch return;
        defer std.heap.c_allocator.destroy(sheet_ptr);
        StyleSheet.parseInto(sheet_ptr, full_css, lt.viewport_width, false);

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
                        if (maybe_buf := std.heap.page_allocator.alloc(u8, need_len) catch null) {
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
                    std.heap.page_allocator.free(b);
                }
            }
        }

        let styles = std.heap.page_allocator.alloc(ComputedStyle, count) catch return;
        Cascade.computeStyles(doc, sheet_ptr, styles, 16.0);
        lt.computeLayout(doc, styles) catch {};
        if (sheet_ptr.container_rule_count > 0) {
            let box_w = std.heap.page_allocator.alloc(f32, count) catch null;
            let box_h = std.heap.page_allocator.alloc(f32, count) catch null;
            defer if (box_w != null) std.heap.page_allocator.free(box_w.?);
            defer if (box_h != null) std.heap.page_allocator.free(box_h.?);
            if (box_w != null && box_h != null) {
                let cq_pass: usize = 0;
                while (cq_pass < 3) : (cq_pass += 1) {
                    let bi: usize = 0;
                    while (bi < count) : (bi += 1) {
                        const br = lt.getBoundingClientRect(@as(u32, @intCast(bi)));
                        box_w.?[bi] = br.width;
                        box_h.?[bi] = br.height;
                    }
                    Cascade.computeStylesWithContainers(doc, sheet_ptr, styles, box_w.?, box_h.?, 16.0);
                    lt.computeLayout(doc, styles) catch {};
                }
            }
        }
        dom_ctx.invalidateCachedStyles();
        dom_ctx.cached_styles = styles;
        dom_ctx.cached_css_buf = css_buf;
        css_buf_transferred = true;
        dom_ctx.paint_prepares += 1;
    }
}

fn ensureComputedStylesCached(dom_ctx: *JsDomContext): ([]ComputedStyle)? {
    const need_len = dom_ctx.doc.nodes.items.len;
    if (!dom_ctx.layout_dirty) {
        if (cs := dom_ctx.cached_styles) {
            if (cs.len >= need_len && (dom_ctx.paint_prepares > 0 || !docHasContainerQuery(dom_ctx.doc))) {
                return cs;
            }
        }
    }
    if (dom_ctx.layout != null && dom_ctx.layout_dirty) {
        ensureLayoutUpToDate(dom_ctx);
        if (cs := dom_ctx.cached_styles) {
            if (cs.len >= need_len) return cs;
        }
    }
    const doc = dom_ctx.doc;
    const count = @max(@as(usize, 1), doc.nodeCount());
    const css_buf = std.heap.page_allocator.alloc(u8, 65536) catch return null;
    let css_buf_transferred = false;
    defer if (!css_buf_transferred) std.heap.page_allocator.free(css_buf);
    let css_len = collectDocCssInto(doc, dom_ctx.cookie_jar, css_buf);
    css_len = appendExternalCss(css_buf, css_len, dom_ctx.external_css);
    css_len = appendAdoptedCss(css_buf, css_len, dom_ctx.adopted_css);
    const full_css = css_buf[0..css_len];
    let vw: f32 = 1280.0;
    if (lt := dom_ctx.layout) {
        vw = lt.viewport_width;
    }
    let sheet_ptr = std.heap.c_allocator.create(StyleSheet) catch return null;
    defer std.heap.c_allocator.destroy(sheet_ptr);
    StyleSheet.parseInto(sheet_ptr, full_css, vw, false);
    const styles = std.heap.page_allocator.alloc(ComputedStyle, count) catch return null;
    Cascade.computeStyles(doc, sheet_ptr, styles, 16.0);
    if (lt := dom_ctx.layout) {
        if (sheet_ptr.container_rule_count > 0) {
            let box_w = std.heap.page_allocator.alloc(f32, count) catch null;
            let box_h = std.heap.page_allocator.alloc(f32, count) catch null;
            defer if (box_w != null) std.heap.page_allocator.free(box_w.?);
            defer if (box_h != null) std.heap.page_allocator.free(box_h.?);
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
    dom_ctx.invalidateCachedStyles();
    dom_ctx.cached_styles = styles;
    dom_ctx.cached_css_buf = css_buf;
    css_buf_transferred = true;
    return styles;
}

fn formatCssPxVal(out_buf: []u8, px_in: f32): []const u8 {
    let px = px_in;
    if (std.math.isNan(px) || std.math.isInf(px)) return "0px";
    if (@abs(px) < 0.0005) px = 0.0;
    const rounded = @round(px);
    if (@abs(px - rounded) < 0.005) {
        const iv = @as(i32, @intFromFloat(rounded));
        return std.fmt.bufPrint(out_buf, "{d}px", .{iv}) catch "0px";
    }
    const s = std.fmt.bufPrint(out_buf, "{d:.2}", .{px}) catch return "0px";
    let end = s.len;
    while (end > 0 && s[end - 1] == '0') {
        end -= 1;
    }
    if (end > 0 && s[end - 1] == '.') {
        end -= 1;
    }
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

@c fn js_get_computed_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const opaque_ptr = JS_GetContextOpaque(ctx);
    if (opaque_ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };

    let nid_i32: i32 = 0;
    if (JS_ToInt32(ctx, &nid_i32, unsafe { argv[0] }) != 0 || nid_i32 <= 0) return jsNull();
    const prop_slice = jsToSlice(ctx, unsafe { argv[1] });
    defer if (prop_slice.len > 0) std.heap.page_allocator.free(prop_slice);
    if (prop_slice.len == 0 || prop_slice.len > 60) return jsNull();
    if (prop_slice.len >= 2 && prop_slice[0] == '-' && prop_slice[1] == '-') return jsNull();

    const doc = dom_ctx.doc;
    const nid_u = @as(usize, @intCast(nid_i32));
    if (nid_u >= doc.nodes.items.len) return jsNull();

    let prop_buf: [64]u8 = undefined;
    const prop = normalizePropToKebab(prop_slice, &prop_buf);
    if (prop.len == 0) return jsNull();

    const styles_opt = ensureComputedStylesCached(dom_ctx);
    if (styles_opt == null) return jsNull();
    const styles = styles_opt.?;
    if (nid_u >= styles.len) return jsNull();

    const st = &styles[nid_u];
    if (st.has_all_shorthand) return jsNull();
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
        return jsNewString(ctx, formatDisplayVal(st));
    }
    if (std.mem.eql(u8, prop, "position")) {
        if (st.position == CssPosition.Relative) return jsNewString(ctx, "relative");
        if (st.position == CssPosition.Absolute) return jsNewString(ctx, "absolute");
        if (st.position == CssPosition.Fixed) return jsNewString(ctx, "fixed");
        if (st.position == CssPosition.Sticky) return jsNewString(ctx, "sticky");
        return jsNewString(ctx, "static");
    }
    if (std.mem.eql(u8, prop, "box-sizing")) {
        if (st.box_sizing == BoxSizing.BorderBox) return jsNewString(ctx, "border-box");
        return jsNewString(ctx, "content-box");
    }
    if (std.mem.eql(u8, prop, "visibility")) {
        if (st.visibility == Visibility.Hidden) return jsNewString(ctx, "hidden");
        if (st.visibility == Visibility.Collapse) return jsNewString(ctx, "collapse");
        return jsNewString(ctx, "visible");
    }
    if (std.mem.eql(u8, prop, "overflow-x")) {
        if (st.overflow_logical_needs_js) return jsNull();
        return jsNewString(ctx, formatOverflowVal(st.resolvedOverflowX()));
    }
    if (std.mem.eql(u8, prop, "overflow-y")) {
        if (st.overflow_logical_needs_js) return jsNull();
        return jsNewString(ctx, formatOverflowVal(st.resolvedOverflowY()));
    }
    if (std.mem.eql(u8, prop, "overflow-inline")) {
        if (st.overflow_logical_needs_js) return jsNull();
        const m = if (st.writing_mode.isVertical()) st.resolvedOverflowY() else st.resolvedOverflowX();
        return jsNewString(ctx, formatOverflowVal(m));
    }
    if (std.mem.eql(u8, prop, "overflow-block")) {
        if (st.overflow_logical_needs_js) return jsNull();
        const m = if (st.writing_mode.isVertical()) st.resolvedOverflowX() else st.resolvedOverflowY();
        return jsNewString(ctx, formatOverflowVal(m));
    }
    if (std.mem.eql(u8, prop, "z-index")) {
        if (st.z_index_needs_js) return jsNull();
        if (!st.has_z_index) return jsNewString(ctx, "auto");
        const s = std.fmt.bufPrint(&out_buf, "{d}", .{st.z_index}) catch return jsNull();
        return jsNewString(ctx, s);
    }
    if (std.mem.eql(u8, prop, "float")) {
        if (st.float_mode == FloatMode.Left) return jsNewString(ctx, "left");
        if (st.float_mode == FloatMode.Right) return jsNewString(ctx, "right");
        return jsNewString(ctx, "none");
    }
    if (std.mem.eql(u8, prop, "clear")) {
        if (st.clear_mode == ClearMode.Left) return jsNewString(ctx, "left");
        if (st.clear_mode == ClearMode.Right) return jsNewString(ctx, "right");
        if (st.clear_mode == ClearMode.Both) return jsNewString(ctx, "both");
        return jsNewString(ctx, "none");
    }

    // Box dimensions
    if (std.mem.eql(u8, prop, "width")) {
        if (has_box) {
            const w = if (st.box_sizing == BoxSizing.BorderBox) box_val.rect.width else box_val.content_width;
            return jsNewString(ctx, formatCssPxVal(&out_buf, w));
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "height")) {
        if (has_box) {
            const h = if (st.box_sizing == BoxSizing.BorderBox) box_val.rect.height else box_val.content_height;
            return jsNewString(ctx, formatCssPxVal(&out_buf, h));
        }
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.height, vh, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "min-width")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.min_width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "max-width")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.max_width, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "min-height")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.min_height, vh, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "max-height")) {
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.max_height, vh, st.font_size_px, vw, vh));
    }

    // Margins
    if (std.mem.eql(u8, prop, "margin-top")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_top));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_top, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-right")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_right));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_right, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-bottom")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_bottom));
        return jsNewString(ctx, formatCssLengthOrAuto(&out_buf, &st.margin_bottom, vw, st.font_size_px, vw, vh));
    }
    if (std.mem.eql(u8, prop, "margin-left")) {
        if (has_box) return jsNewString(ctx, formatCssPxVal(&out_buf, box_val.margin_left));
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
        if (st.flex_direction == FlexDirection.RowReverse) return jsNewString(ctx, "row-reverse");
        if (st.flex_direction == FlexDirection.Column) return jsNewString(ctx, "column");
        if (st.flex_direction == FlexDirection.ColumnReverse) return jsNewString(ctx, "column-reverse");
        return jsNewString(ctx, "row");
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
        if (st.direction == Direction.Rtl) return jsNewString(ctx, "rtl");
        return jsNewString(ctx, "ltr");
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
        if (st.writing_mode == WritingMode.VerticalRl) return jsNewString(ctx, "vertical-rl");
        if (st.writing_mode == WritingMode.VerticalLr) return jsNewString(ctx, "vertical-lr");
        if (st.writing_mode == WritingMode.SidewaysRl) return jsNewString(ctx, "sideways-rl");
        if (st.writing_mode == WritingMode.SidewaysLr) return jsNewString(ctx, "sideways-lr");
        return jsNewString(ctx, "horizontal-tb");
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
    if (node.hasTag("html") || node.hasTag("body")) return 0.0;

    ensureLayoutUpToDate(dom_ctx);
    const lt = dom_ctx.layout ?? return 0.0;
    if (nid_u >= lt.boxes.items.len) return 0.0;
    const box = &lt.boxes.items[nid_u];
    if (box.no_box) return 0.0;

    const el_coord: f32 = if (is_y) box.rect.y else box.rect.x;
    if (box.position == CssPosition.Fixed) {
        return @round(el_coord);
    }

    const el_info = computeViewportRect(ctx, dom_ctx, lt, nid, false);
    const el_doc_coord: f32 = if (is_y) (el_info.rect.y + el_info.anc_scroll_y) else (el_info.rect.x + el_info.anc_scroll_x);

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
            if (anc_node.hasTag("html")) {
                op_nid = NULL_NODE;
                break;
            }
            if (anc_u < lt.boxes.items.len && lt.boxes.items[anc_u].position != CssPosition.Static) {
                op_nid = anc;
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
    const op_info = computeViewportRect(ctx, dom_ctx, lt, op_nid, false);
    const op_origin: f32 = if (is_y) (op_info.rect.y + op_box.border_top + op_info.anc_scroll_y) else (op_info.rect.x + op_box.border_left + op_info.anc_scroll_x);
    return @round(el_doc_coord - op_origin);
}

@c fn js_element_get_offset_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    return jsFloat(@floatCast(computeOffsetCoordNative(ctx, el.dom_ctx, el.node_id, false)));
}

@c fn js_element_get_offset_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsFloat(0.0);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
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

fn computeViewportRect(ctx: *JSContext, dom_ctx: *JsDomContext, lt: *LayoutTree, node_id: NodeId, ignore_sticky: bool): ViewportRectInfo {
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
    if (win_x < 0.0) win_x = 0.0;
    if (win_x > max_scroll_x) win_x = max_scroll_x;
    if (win_y < 0.0) win_y = 0.0;
    if (win_y > max_scroll_y) win_y = max_scroll_y;

    const cache = JS_GetPropertyStr(ctx, global_obj, "__capsurf_wrappers");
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

    let ci: usize = 0;
    while (ci < depth) : (ci += 1) {
        const nid = rev_chain[depth - 1 - ci];
        chain[ci] = nid;
        getNodeScrollOffsets(ctx, cache, dom_ctx, nid, &node_sx[ci], &node_sy[ci]);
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
        } else {
            const base_x = box.rect.x + cum_sticky_x - cum_scroll_x;
            const base_y = box.rect.y + cum_sticky_y - cum_scroll_y;
            let sticky_dx: f32 = 0.0;
            let sticky_dy: f32 = 0.0;

            if (box.position == CssPosition.Sticky && !ignore_sticky) {
                // Find nearest non-root scrollport ancestor (html/body overflow propagates to viewport)
                let sp_left: f32 = 0.0;
                let sp_top: f32 = 0.0;
                let sp_right: f32 = lt.viewport_width;
                let sp_bottom: f32 = lt.viewport_height;

                let k: usize = i;
                while (k > 0) {
                    k -= 1;
                    const anc_nid = chain[k];
                    const anc_node = &doc.nodes.items[@as(usize, anc_nid)];
                    const anc_box = &lt.boxes.items[@as(usize, anc_nid)];
                    if (!anc_node.hasTag("html") && !anc_node.hasTag("body") && !anc_box.overflow_visible) {
                        sp_left = vp_x[k] + anc_box.border_left;
                        sp_top = vp_y[k] + anc_box.border_top;
                        sp_right = vp_x[k] + anc_box.rect.width - anc_box.border_right;
                        sp_bottom = vp_y[k] + anc_box.rect.height - anc_box.border_bottom;
                        break;
                    }
                }

                // Determine sticky containing block bounds in viewport coordinates
                let cb_left: f32 = -1000000.0;
                let cb_top: f32 = -1000000.0;
                let cb_right: f32 = 1000000.0;
                let cb_bottom: f32 = 1000000.0;

                if (i > 0) {
                    const p_idx = i - 1;
                    const p_nid = chain[p_idx];
                    const p_node = &doc.nodes.items[@as(usize, p_nid)];
                    const p_box = &lt.boxes.items[@as(usize, p_nid)];
                    if (p_node.hasTag("html") || p_node.hasTag("body")) {
                        cb_left = p_box.rect.x + p_box.border_left + p_box.padding_left - win_x;
                        cb_top = p_box.rect.y + p_box.border_top + p_box.padding_top - win_y;
                        cb_right = cb_left + @max(p_box.content_width, p_box.scroll_content_width);
                        cb_bottom = cb_top + @max(p_box.content_height, p_box.scroll_content_height);
                    } else if (!p_box.overflow_visible) {
                        cb_left = vp_x[p_idx] + p_box.border_left + p_box.padding_left - node_sx[p_idx];
                        cb_top = vp_y[p_idx] + p_box.border_top + p_box.padding_top - node_sy[p_idx];
                        cb_right = cb_left + @max(p_box.content_width, p_box.scroll_content_width);
                        cb_bottom = cb_top + @max(p_box.content_height, p_box.scroll_content_height);
                    } else {
                        cb_left = vp_x[p_idx] + p_box.border_left + p_box.padding_left;
                        cb_top = vp_y[p_idx] + p_box.border_top + p_box.padding_top;
                        cb_right = cb_left + p_box.content_width;
                        cb_bottom = cb_top + p_box.content_height;
                    }
                }

                const constraints = StickyConstraints{
                    top: if (box.has_sticky_top) box.sticky_top else null,
                    right: if (box.has_sticky_right) box.sticky_right else null,
                    bottom: if (box.has_sticky_bottom) box.sticky_bottom else null,
                    left: if (box.has_sticky_left) box.sticky_left else null,
                };
                if (constraints.hasAny()) {
                    const sticky_box_rect = LayoutRect.new(base_x, base_y, box.rect.width, box.rect.height);
                    const sticky_cb_rect = LayoutRect.new(cb_left, cb_top, cb_right - cb_left, cb_bottom - cb_top);
                    const sticky_sp_rect = LayoutRect.new(sp_left, sp_top, sp_right - sp_left, sp_bottom - sp_top);
                    const sticky_delta = computeStickyOffsetWithMargins(
                        sticky_box_rect,
                        sticky_cb_rect,
                        sticky_sp_rect,
                        constraints,
                        box.margin_top,
                        box.margin_right,
                        box.margin_bottom,
                        box.margin_left,
                    );
                    sticky_dx = sticky_delta[0];
                    sticky_dy = sticky_delta[1];
                }
            }

            vx = base_x + sticky_dx;
            vy = base_y + sticky_dy;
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
        x: vp_x[depth - 1],
        y: vp_y[depth - 1],
        width: last_box.rect.width,
        height: last_box.rect.height,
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
    ensureLayoutUpToDate(el.dom_ctx);
    let rect = Rect.zero();
    if (lt := el.dom_ctx.layout) {
        const global_obj = JS_GetGlobalObject(ctx);
        const ignore_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_ignore_sticky");
        const ignore_sticky = jsToBool(ctx, ignore_val);
        JS_FreeValue(ctx, ignore_val);
        JS_FreeValue(ctx, global_obj);

        const info = computeViewportRect(ctx, el.dom_ctx, lt, el.node_id, ignore_sticky);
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

@c fn js_document_element_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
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
                const info = computeViewportRect(ctx, dom_ctx, lt, node_id, false);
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
                            const cinfo = computeViewportRect(ctx, dom_ctx, lt, cid, false);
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
                        const ar = computeViewportRect(ctx, dom_ctx, lt, anc, false).rect;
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
                                const ar_cp = computeViewportRect(ctx, dom_ctx, lt, anc, false).rect;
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
            } else if (sc_root != NULL_NODE && sc_root == best_sc_root) {
                if (local_z != best_local_z) {
                    wins = (local_z > best_local_z);
                } else {
                    wins = (local_pos >= best_local_pos);
                }
            } else {
                // Same root stacking level, different or no sub-context -> later in DOM tree order wins
                wins = true;
            }

            if (wins) {
                best_node = node_id;
                best_sc_root = sc_root;
                best_sc_z = sc_z;
                best_sc_pos = sc_pos;
                best_sc_float = sc_float;
                best_local_z = local_z;
                best_local_pos = local_pos;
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
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsNewString(ctx, node.id_attr);
}

@c fn js_element_set_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_id = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(new_id);
    const new_id_dup = el.dom_ctx.doc.allocString(new_id) catch new_id;
    el.dom_ctx.doc.setAttribute(el.node_id, "id", new_id_dup);
    el.dom_ctx.recordAttrModified(el.node_id, "id", new_id_dup);
    el.dom_ctx.layout_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    return jsNewString(ctx, node.class_attr);
}

@c fn js_element_set_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_cls = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(new_cls);
    const new_cls_dup = el.dom_ctx.doc.allocString(new_cls) catch new_cls;
    el.dom_ctx.doc.setAttribute(el.node_id, "class", new_cls_dup);
    el.dom_ctx.recordAttrModified(el.node_id, "class", new_cls_dup);
    el.dom_ctx.layout_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsInt(1);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsInt(1);
    const node = &el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)];
    switch (node.node_type) {
        NodeType.Document => return jsInt(9),
        NodeType.Element => return jsInt(1),
        NodeType.Text => return jsInt(3),
        NodeType.Comment => return jsInt(8),
        NodeType.DocumentFragment => return jsInt(11),
    }
}

@c fn js_element_get_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    if (@as(usize, el.node_id) >= el.dom_ctx.doc.nodes.items.len) return jsNewString(ctx, "");
    const doc = el.dom_ctx.doc;
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    let is_html_ns = true;
    let explicit_ns = false;
    const ns_prop = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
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
        if (node.node_type == NodeType.Text || node.node_type == NodeType.Comment) {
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
        if (ntype == NodeType.Text || ntype == NodeType.Comment) {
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
    defer std.heap.page_allocator.free(new_text);
    const new_text_dup = el.dom_ctx.doc.allocString(new_text) catch new_text;
    if (@as(usize, el.node_id) < el.dom_ctx.doc.nodes.items.len) {
        const ntype = el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].node_type;
        if (ntype == NodeType.Text || ntype == NodeType.Comment) {
            el.dom_ctx.doc.nodes.items[@as(usize, el.node_id)].text_content = new_text_dup;
            el.dom_ctx.recordCharDataModified(el.node_id, new_text_dup);
            el.dom_ctx.layout_dirty = true;
            return jsUndefined();
        }
    }
    setNodeText(el.dom_ctx.doc, el.node_id, new_text_dup);
    el.dom_ctx.recordInnerHtmlRebuilt(el.node_id);
    el.dom_ctx.layout_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const html = el.dom_ctx.doc.getInnerHtml(el.node_id) catch return jsNewString(ctx, "");
    defer el.dom_ctx.doc.allocator.free(html);
    return jsNewString(ctx, html);
}

@c fn js_element_set_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsUndefined();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const html = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(html);
    el.dom_ctx.doc.setInnerHtml(el.node_id, html) catch return jsUndefined();
    el.dom_ctx.recordInnerHtmlRebuilt(el.node_id);
    el.dom_ctx.layout_dirty = true;
    return jsUndefined();
}

@c fn js_element_get_outer_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const html = el.dom_ctx.doc.getOuterHtml(el.node_id) catch return jsNewString(ctx, "");
    defer el.dom_ctx.doc.allocator.free(html);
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
    return createJsElement(ctx, el.dom_ctx, clone_id);
}

@c fn js_element_get_attribute_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const names = el.dom_ctx.doc.getAttributeNames(el.node_id) catch return JS_NewArray(ctx);
    defer el.dom_ctx.doc.allocator.free(names);
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < names.len) : (i += 1) {
        const item_str = jsNewString(ctx, names[i]);
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), item_str);
    }
    return arr;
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
        if (free_ns) std.heap.page_allocator.free(ns);
    }

    const local_name = jsToSlice(ctx, unsafe { argv[1] });
    defer std.heap.page_allocator.free(local_name);

    if (val := el.dom_ctx.doc.getAttributeNS(el.node_id, ns, local_name)) {
        return jsNewString(ctx, val);
    }
    return jsNull();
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
        if (free_ns) std.heap.page_allocator.free(ns);
    }

    const qname = jsToSlice(ctx, unsafe { argv[1] });
    defer std.heap.page_allocator.free(qname);

    const val = jsToSlice(ctx, unsafe { argv[2] });
    defer std.heap.page_allocator.free(val);

    const ns_dup = if (ns.len > 0) el.dom_ctx.doc.allocString(ns) catch ns else "";
    const qname_dup = el.dom_ctx.doc.allocString(qname) catch qname;
    const val_dup = el.dom_ctx.doc.allocString(val) catch val;

    el.dom_ctx.doc.setAttributeNS(el.node_id, ns_dup, qname_dup, val_dup);
    el.dom_ctx.recordAttrModified(el.node_id, qname_dup, val_dup);
    el.dom_ctx.layout_dirty = true;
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
        if (free_ns) std.heap.page_allocator.free(ns);
    }

    const local_name = jsToSlice(ctx, unsafe { argv[1] });
    defer std.heap.page_allocator.free(local_name);

    if (el.dom_ctx.doc.removeAttributeNS(el.node_id, ns, local_name)) {
        el.dom_ctx.recordAttrRemoved(el.node_id, local_name);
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
    if (parent_node.node_type == NodeType.Document) return jsNull();
    return createJsElement(ctx, el.dom_ctx, parent_id);
}

@c fn js_element_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    const parent_id = node.parent;
    if (parent_id == NULL_NODE || @as(usize, parent_id) >= doc.nodes.items.len) {
        if (el.node_id == doc.root_element && doc.root_element != NULL_NODE) {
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
            return createJsElement(ctx, el.dom_ctx, parent_id);
        }
        const global_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global_obj);
        return JS_GetPropertyStr(ctx, global_obj, "document");
    }
    return createJsElement(ctx, el.dom_ctx, parent_id);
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
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.first_child == NULL_NODE) return jsNull();
    return createJsElement(ctx, el.dom_ctx, node.first_child);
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
            return createJsElement(ctx, el.dom_ctx, ch);
        }
        ch = cn.next_sibling;
    }
    return jsNull();
}

@c fn js_element_get_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return jsNull();
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return jsNull();
    const node = &doc.nodes.items[@as(usize, el.node_id)];
    if (node.last_child == NULL_NODE) return jsNull();
    return createJsElement(ctx, el.dom_ctx, node.last_child);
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
    return createJsElement(ctx, el.dom_ctx, node.prev_sibling);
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
    return createJsElement(ctx, el.dom_ctx, node.next_sibling);
}

@c fn js_document_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn js_document_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const sel_str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(sel_str);
    const target_id = Matcher.querySelector(dom_ctx.doc, sel_str);
    if (target_id == NULL_NODE) return jsNull();
    return createJsElement(ctx, dom_ctx, target_id);
}

@c fn js_document_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return JS_NewArray(ctx);
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const max_cap = dom_ctx.doc.nodes.items.len;
    if (max_cap == 0) return JS_NewArray(ctx);
    const matched_ids = std.heap.page_allocator.alloc(NodeId, max_cap) catch return JS_NewArray(ctx);
    defer std.heap.page_allocator.free(matched_ids);
    let matched_count: usize = 0;
    {
        const sel_str = jsToSlice(ctx, unsafe { argv[0] });
        defer std.heap.page_allocator.free(sel_str);
        matched_count = Matcher.querySelectorAll(dom_ctx.doc, sel_str, matched_ids);
    }
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < matched_count) : (i += 1) {
        const el_val = createJsElement(ctx, dom_ctx, matched_ids[@as(usize, i)]);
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
    defer std.heap.page_allocator.free(sel_str);
    const target_id = Matcher.querySelectorScoped(doc, el.node_id, sel_str);
    if (target_id == NULL_NODE) return jsNull();
    return createJsElement(ctx, el.dom_ctx, target_id);
}

@c fn js_element_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return JS_NewArray(ctx);
    const ptr = JS_GetOpaque(this_val, g_element_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const el: *JsElement = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const doc = el.dom_ctx.doc;
    if (el.node_id == NULL_NODE || @as(usize, el.node_id) >= doc.nodes.items.len) return JS_NewArray(ctx);
    const max_cap = doc.nodes.items.len;
    if (max_cap == 0) return JS_NewArray(ctx);
    const matched_ids = std.heap.page_allocator.alloc(NodeId, max_cap) catch return JS_NewArray(ctx);
    defer std.heap.page_allocator.free(matched_ids);
    let matched_count: usize = 0;
    {
        const sel_str = jsToSlice(ctx, unsafe { argv[0] });
        defer std.heap.page_allocator.free(sel_str);
        matched_count = Matcher.querySelectorAllScoped(doc, el.node_id, sel_str, matched_ids);
    }
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < matched_count) : (i += 1) {
        const el_val = createJsElement(ctx, el.dom_ctx, matched_ids[@as(usize, i)]);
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
    defer std.heap.page_allocator.free(sel_str);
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
    defer std.heap.page_allocator.free(sel_str);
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
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const id_str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(id_str);
    const target_id = dom_ctx.doc.getElementById(id_str);
    if (target_id == NULL_NODE) return jsNull();
    return createJsElement(ctx, dom_ctx, target_id);
}

@c fn js_document_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const tag_str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(tag_str);
    const tag_dup = dom_ctx.doc.allocString(tag_str) catch tag_str;
    const new_id = dom_ctx.doc.createElement(tag_dup) catch return jsNull();
    return createJsElement(ctx, dom_ctx, new_id);
}

@c fn js_document_create_document_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const new_id = dom_ctx.doc.createDocumentFragment() catch return jsNull();
    return createJsElement(ctx, dom_ctx, new_id);
}

@c fn js_document_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsNull();
}

@c fn js_document_get_body(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let i: usize = 1;
    while (i < dom_ctx.doc.nodes.items.len) : (i += 1) {
        const node = &dom_ctx.doc.nodes.items[i];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "body")) {
            return createJsElement(ctx, dom_ctx, @intCast(i));
        }
    }
    i = 1;
    while (i < dom_ctx.doc.nodes.items.len) : (i += 1) {
        const node = &dom_ctx.doc.nodes.items[i];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "frameset")) {
            return createJsElement(ctx, dom_ctx, @intCast(i));
        }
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
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNewString(ctx, "");
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const title_nid = findFirstTitleInTree(dom_ctx.doc, dom_ctx.doc.root_element);
    if (title_nid != NULL_NODE) {
        const raw = getNodeText(dom_ctx.doc, title_nid);
        let title_buf: [1024]u8 = [0; 1024];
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
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsUndefined();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(str);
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
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    let i: usize = 1;
    while (i < dom_ctx.doc.nodes.items.len) : (i += 1) {
        const node = &dom_ctx.doc.nodes.items[i];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "html")) {
            return createJsElement(ctx, dom_ctx, @intCast(i));
        }
    }
    return jsNull();
}

@c fn js_document_get_elements_by_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return arr;
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const name_str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(name_str);
    const ids = dom_ctx.doc.getElementsByName(name_str) catch return arr;
    defer dom_ctx.doc.allocator.free(ids);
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
    const ptr = JS_GetOpaque(this_val, g_document_class_id);
    if (ptr == null) return jsNull();
    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(ptr.?)) };
    const head_nid = findDocumentHead(dom_ctx.doc);
    if (head_nid != NULL_NODE) {
        return createJsElement(ctx, dom_ctx, head_nid);
    }
    return jsNull();
}

@c fn js_implementation_create_html_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };
    const alloc = std.heap.c_allocator;
    let new_doc = alloc.create(Document) catch return jsNull();
    new_doc.* = Document.init(alloc) catch return jsNull();
    const html_id = new_doc.createElement("html") catch return jsNull();
    const head_id = new_doc.createElement("head") catch return jsNull();
    const body_id = new_doc.createElement("body") catch return jsNull();
    new_doc.appendChild(html_id, head_id);
    new_doc.appendChild(html_id, body_id);
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const title_str = jsToSlice(ctx, unsafe { argv[0] });
        defer std.heap.page_allocator.free(title_str);
        const title_dup = new_doc.allocString(title_str) catch return jsNull();
        const title_id = new_doc.createElement("title") catch return jsNull();
        const text_id = new_doc.createTextNode(title_dup) catch return jsNull();
        new_doc.appendChild(head_id, title_id);
        new_doc.appendChild(title_id, text_id);
    }
    let new_ctx = alloc.create(JsDomContext) catch return jsNull();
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

@c fn js_capsurf_parse_html_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const parent_opaque = JS_GetContextOpaque(ctx);
    if (parent_opaque == null) return jsNull();
    const parent_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(parent_opaque)) };

    const html_str = jsToSlice(ctx, unsafe { argv[0] });
    defer std.heap.page_allocator.free(html_str);

    const alloc = std.heap.c_allocator;
    let new_doc = alloc.create(Document) catch return jsNull();
    new_doc.* = Document.init(alloc) catch {
        alloc.destroy(new_doc);
        return jsNull();
    };
    const owned_html = new_doc.allocString(html_str) catch {
        new_doc.deinit();
        alloc.destroy(new_doc);
        return jsNull();
    };
    new_doc.parseHtml(owned_html) catch {
        new_doc.deinit();
        alloc.destroy(new_doc);
        return jsNull();
    };

    let new_ctx = alloc.create(JsDomContext) catch {
        new_doc.deinit();
        alloc.destroy(new_doc);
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

    if (argc >= 2 && unsafe { argv[1] }.tag != JS_TAG_NULL && unsafe { argv[1] }.tag != JS_TAG_UNDEFINED) {
        const url_str = jsToSlice(ctx, unsafe { argv[1] });
        defer std.heap.page_allocator.free(url_str);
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

@c fn js_document_get_implementation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const impl_obj = JS_NewObject(ctx);
    defineMethod(ctx, impl_obj, "createHTMLDocument", js_implementation_create_html_document, 1);
    return impl_obj;
}

@c fn js_document_get_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(9); // Node.DOCUMENT_NODE
}

@c fn js_document_get_node_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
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
        const str = jsToSlice(ctx, unsafe { argv[i] });
        defer std.heap.page_allocator.free(str);
        if (i > 0 && offset < text_buf.len) {
            text_buf[offset] = ' ';
            offset += 1;
        }
        const to_copy = @min(str.len, text_buf.len - offset);
        if (to_copy > 0) {
            @memcpy(text_buf[offset .. offset + to_copy], str[0..to_copy]);
            offset += to_copy;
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
            defer std.heap.page_allocator.free(hdr);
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
            std.heap.c_allocator.free(out);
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

let g_dom_raw_rt_ptr: *!? = null;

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

    JS_SetClassProto(raw_ctx, g_document_class_id, doc_proto);

    // Allocate JsDomContext
    let dom_ctx = std.heap.c_allocator.create(JsDomContext) catch return error.DomContextAllocFailed;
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

    // Register globals
    const global_obj = ctx.getGlobal();
    defer ctx.freeValue(global_obj);

    * = JS_SetPropertyStr(raw_ctx, global_obj, "_nid", jsInt(-1));
    defineMethod(raw_ctx, global_obj, "__capsurf_get_computed_prop", js_get_computed_prop, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_layout_box", js_get_layout_box, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_get_root_scroll_size", js_capsurf_get_root_scroll_size, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_adopted_css", js_set_adopted_css, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_set_popover_open", js_set_popover_open, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_attach_shadow_native", js_capsurf_attach_shadow_native, 1);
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
    registerCssTypedOmClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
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
    registerNodeCoreClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerConstantsAndMasquerade(raw_ctx, global_obj);
    registerFormsInputGlue(raw_ctx, global_obj);
    registerEventsCoreClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerStandaloneEventSubclasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerUiEventSubclasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerNodeDomCore(raw_ctx, global_obj);
    registerFragmentAndShadowClasses(raw_ctx, global_obj);
    registerAnimationsClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerAnimationsCssClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerCssomHelpers(raw_ctx, global_obj);
    registerCssStyleDeclHelpers(raw_ctx, global_obj);
    register_html_reflect_all(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerHtmlClassesBatch1(raw_ctx, global_obj);
    registerHtmlClassesBatch2(raw_ctx, global_obj);
    registerHtmlClassesBatch3(raw_ctx, global_obj);
    registerSvgClasses(raw_ctx, global_obj);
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
    registerWindowCssTypedOm(raw_ctx, global_obj);
    registerWindowLifecycleAndDoc(raw_ctx, global_obj);
    registerWindowTailGlobals(raw_ctx, global_obj);
    registerWindowKbdFocus(raw_ctx, global_obj);
    registerWindowHitPointer(raw_ctx, global_obj);
    registerCanvas2DClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
    registerFontsClasses(raw_ctx, global_obj);
    registerEditingModelContext(raw_ctx, global_obj);
    registerLocksAndWsClasses(raw_ctx, global_obj);
    registerGeoAudioClasses(raw_ctx, global_obj);
    registerTimersAndRaf(raw_ctx, global_obj);
    registerEncodingClasses(raw_ctx, ctx.runtime.raw_rt, global_obj);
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
                let out = std.ArrayListUnmanaged(u8).empty;
                defer out.deinit(std.heap.page_allocator);
                let chunk: [8192]u8 = [0; 8192];
                while (true) {
                    const n = std.c.read(fd, &chunk, chunk.len);
                    if (n <= 0) break;
                    const un: usize = @intCast(n);
                    out.appendSlice(std.heap.page_allocator, chunk[0..un]) catch break;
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

        const runtime_buf = std.heap.page_allocator.alloc(u8, total_len) catch return error.RuntimeSourceAllocFailed;
        defer std.heap.page_allocator.free(runtime_buf);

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
        defer std.heap.page_allocator.free(exc_str);
        defer ctx.freeValue(exc);
        std.debug.print("Runtime shim eval error: {s}\n", .{exc_str});
    }
    ctx.freeValue(shim_val);

    const helper_script = 
        "(function() {" +
        "  if (!globalThis.__capsurf_remote_objects) {" +
        "    globalThis.__capsurf_remote_objects = new Map();" +
        "    globalThis.__capsurf_next_object_id = 1;" +
        "  }" +
        "  globalThis.__capsurf_store_object = function (val) {" +
        "    if (val === null || val === undefined) return null;" +
        "    const t = typeof val;" +
        "    if (t !== 'object' && t !== 'function' && t !== 'symbol') return null;" +
        "    const id = 'capsurf:obj:' + (globalThis.__capsurf_next_object_id++);" +
        "    globalThis.__capsurf_remote_objects.set(id, val);" +
        "    return id;" +
        "  };" +
        "  globalThis.__capsurf_get_object = function (id) {" +
        "    if (id === 'global' || id === 'globalThis') return globalThis;" +
        "    if (id === 'doc:0') return typeof document !== 'undefined' ? document : undefined;" +
        "    if (typeof id === 'string' && id.startsWith('node:')) {" +
        "      const nid = parseInt(id.slice(5), 10);" +
        "      if (nid > 0 && typeof document !== 'undefined' && document) {" +
        "        const stack = [document];" +
        "        while (stack.length > 0) {" +
        "          const cur = stack.pop();" +
        "          if (cur && cur._nid === nid) return cur;" +
        "          if (cur && cur.shadowRoot) stack.push(cur.shadowRoot);" +
        "          const ch = cur && cur.childNodes;" +
        "          if (ch && ch.length) {" +
        "            for (let i = ch.length - 1; i >= 0; i--) stack.push(ch[i]);" +
        "          }" +
        "        }" +
        "      }" +
        "      if (nid > 0) {" +
        "        const suffix = ':' + nid;" +
        "        const wc = globalThis.__capsurf_wrappers;" +
        "        if (wc) { for (const k in wc) { if (k.endsWith(suffix) && wc[k] && wc[k]._nid === nid) return wc[k]; } }" +
        "        const wwc = globalThis.__capsurf_weak_wrappers;" +
        "        if (wwc) { for (const k in wwc) { if (k.endsWith(suffix) && wwc[k] && typeof wwc[k].deref === 'function') { const t = wwc[k].deref(); if (t && t._nid === nid) return t; } } }" +
        "      }" +
        "      return undefined;" +
        "    }" +
        "    return globalThis.__capsurf_remote_objects.get(id);" +
        "  };" +
        "  globalThis.__capsurf_get_class_name = function (val) {" +
        "    if (val === null || val === undefined) return undefined;" +
        "    const t = typeof val;" +
        "    if (t !== 'object' && t !== 'function') return undefined;" +
        "    let name = undefined;" +
        "    try { name = val.constructor && val.constructor.name; } catch (e) {}" +
        "    if (typeof name === 'string' && name.length > 0) return name;" +
        "    try {" +
        "      const s = Object.prototype.toString.call(val);" +
        "      if (s.startsWith('[object ') && s.endsWith(']')) return s.slice(8, -1);" +
        "    } catch (e) {}" +
        "    if (Array.isArray(val)) return 'Array';" +
        "    if (t === 'function') return 'Function';" +
        "    return 'Object';" +
        "  };" +
        "  globalThis.__capsurf_deep_serialize = function (val, maxDepth) {" +
        "    const limit = (typeof maxDepth === 'number' && maxDepth >= 0) ? maxDepth : 99;" +
        "    const seen = typeof Map !== 'undefined' ? new Map() : null;" +
        "    let nextRefId = 1;" +
        "    const ser = function (v, depth) {" +
        "      if (v === undefined) return { type: 'undefined' };" +
        "      if (v === null) return { type: 'null' };" +
        "      const t = typeof v;" +
        "      if (t === 'boolean' || t === 'string') return { type: t, value: v };" +
        "      if (t === 'number') {" +
        "        if (Number.isNaN(v)) return { type: 'number', value: 'NaN' };" +
        "        if (Object.is(v, -0)) return { type: 'number', value: '-0' };" +
        "        if (v === Infinity) return { type: 'number', value: 'Infinity' };" +
        "        if (v === -Infinity) return { type: 'number', value: '-Infinity' };" +
        "        return { type: 'number', value: v };" +
        "      }" +
        "      if (t === 'bigint') return { type: 'bigint', value: String(v) };" +
        "      if (t === 'symbol') return { type: 'symbol' };" +
        "      if (t !== 'object' && t !== 'function') return { type: 'undefined' };" +
        "      if (seen && seen.has(v)) {" +
        "        const entry = seen.get(v);" +
        "        if (entry.refId === 0) {" +
        "          entry.refId = nextRefId++;" +
        "          entry.dsv.weakLocalObjectReference = entry.refId;" +
        "        }" +
        "        return { type: entry.dsv.type, weakLocalObjectReference: entry.refId };" +
        "      }" +
        "      if (t === 'function') {" +
        "        const fnDsv = { type: 'function' };" +
        "        if (seen) seen.set(v, { dsv: fnDsv, refId: 0 });" +
        "        return fnDsv;" +
        "      }" +
        "      const isWin = (v === globalThis) || (typeof window !== 'undefined' && v === window);" +
        "      if (isWin) {" +
        "        const wDsv = { type: 'window' };" +
        "        if (seen) seen.set(v, { dsv: wDsv, refId: 0 });" +
        "        return wDsv;" +
        "      }" +
        "      if (typeof v.nodeType === 'number') {" +
        "        const nDsv = { type: 'node' };" +
        "        if (seen) seen.set(v, { dsv: nDsv, refId: 0 });" +
        "        return nDsv;" +
        "      }" +
        "      if (typeof Date === 'function' && v instanceof Date) {" +
        "        const iso = Number.isNaN(v.getTime()) ? 'Invalid Date' : v.toISOString();" +
        "        const dDsv = { type: 'date', value: iso };" +
        "        if (seen) seen.set(v, { dsv: dDsv, refId: 0 });" +
        "        return dDsv;" +
        "      }" +
        "      if (typeof RegExp === 'function' && v instanceof RegExp) {" +
        "        const rDsv = { type: 'regexp', value: { pattern: v.source, flags: v.flags || '' } };" +
        "        if (seen) seen.set(v, { dsv: rDsv, refId: 0 });" +
        "        return rDsv;" +
        "      }" +
        "      if (typeof Error === 'function' && v instanceof Error) {" +
        "        const eDsv = { type: 'error' };" +
        "        if (seen) seen.set(v, { dsv: eDsv, refId: 0 });" +
        "        return eDsv;" +
        "      }" +
        "      if (typeof WeakMap === 'function' && v instanceof WeakMap) {" +
        "        const wmDsv = { type: 'weakmap' };" +
        "        if (seen) seen.set(v, { dsv: wmDsv, refId: 0 });" +
        "        return wmDsv;" +
        "      }" +
        "      if (typeof WeakSet === 'function' && v instanceof WeakSet) {" +
        "        const wsDsv = { type: 'weakset' };" +
        "        if (seen) seen.set(v, { dsv: wsDsv, refId: 0 });" +
        "        return wsDsv;" +
        "      }" +
        "      if (typeof Promise === 'function' && v instanceof Promise) {" +
        "        const pDsv = { type: 'promise' };" +
        "        if (seen) seen.set(v, { dsv: pDsv, refId: 0 });" +
        "        return pDsv;" +
        "      }" +
        "      if (typeof ArrayBuffer === 'function' && v instanceof ArrayBuffer) {" +
        "        const abDsv = { type: 'arraybuffer' };" +
        "        if (seen) seen.set(v, { dsv: abDsv, refId: 0 });" +
        "        return abDsv;" +
        "      }" +
        "      if (typeof ArrayBuffer === 'function' && ArrayBuffer.isView && ArrayBuffer.isView(v)) {" +
        "        const taDsv = { type: 'typedarray' };" +
        "        if (seen) seen.set(v, { dsv: taDsv, refId: 0 });" +
        "        return taDsv;" +
        "      }" +
        "      if (Array.isArray(v)) {" +
        "        const aDsv = { type: 'array' };" +
        "        if (seen) seen.set(v, { dsv: aDsv, refId: 0 });" +
        "        if (depth < limit) {" +
        "          const items = [];" +
        "          for (let i = 0; i < v.length; i++) items.push(ser(v[i], depth + 1));" +
        "          aDsv.value = items;" +
        "        }" +
        "        return aDsv;" +
        "      }" +
        "      if (typeof Map === 'function' && v instanceof Map) {" +
        "        const mDsv = { type: 'map' };" +
        "        if (seen) seen.set(v, { dsv: mDsv, refId: 0 });" +
        "        if (depth < limit) {" +
        "          const entries = [];" +
        "          v.forEach(function (mv, mk) {" +
        "            const kSer = typeof mk === 'string' ? mk : ser(mk, depth + 1);" +
        "            entries.push([kSer, ser(mv, depth + 1)]);" +
        "          });" +
        "          mDsv.value = entries;" +
        "        }" +
        "        return mDsv;" +
        "      }" +
        "      if (typeof Set === 'function' && v instanceof Set) {" +
        "        const sDsv = { type: 'set' };" +
        "        if (seen) seen.set(v, { dsv: sDsv, refId: 0 });" +
        "        if (depth < limit) {" +
        "          const vals = [];" +
        "          v.forEach(function (sv) { vals.push(ser(sv, depth + 1)); });" +
        "          sDsv.value = vals;" +
        "        }" +
        "        return sDsv;" +
        "      }" +
        "      const oDsv = { type: 'object' };" +
        "      if (seen) seen.set(v, { dsv: oDsv, refId: 0 });" +
        "      if (depth < limit) {" +
        "        const pairs = [];" +
        "        const ks = Object.keys(v);" +
        "        for (let i = 0; i < ks.length; i++) {" +
        "          const k = ks[i];" +
        "          pairs.push([k, ser(v[k], depth + 1)]);" +
        "        }" +
        "        oDsv.value = pairs;" +
        "      }" +
        "      return oDsv;" +
        "    };" +
        "    return ser(val, 0);" +
        "  };" +
        "  globalThis.__capsurf_deep_deserialize = function (dsv) {" +
        "    if (!dsv || typeof dsv !== 'object') return dsv;" +
        "    const t = dsv.type;" +
        "    if (t === 'undefined') return undefined;" +
        "    if (t === 'null') return null;" +
        "    if (t === 'boolean' || t === 'string') return dsv.value;" +
        "    if (t === 'number') {" +
        "      if (dsv.value === 'NaN') return NaN;" +
        "      if (dsv.value === '-0') return -0;" +
        "      if (dsv.value === 'Infinity') return Infinity;" +
        "      if (dsv.value === '-Infinity') return -Infinity;" +
        "      return dsv.value;" +
        "    }" +
        "    if (t === 'bigint') return BigInt(dsv.value);" +
        "    if (t === 'date') return new Date(dsv.value);" +
        "    if (t === 'regexp' && dsv.value && typeof dsv.value.pattern === 'string') {" +
        "      return new RegExp(dsv.value.pattern, dsv.value.flags || '');" +
        "    }" +
        "    if (t === 'array' && Array.isArray(dsv.value)) {" +
        "      const out = [];" +
        "      for (let i = 0; i < dsv.value.length; i++) out.push(globalThis.__capsurf_deep_deserialize(dsv.value[i]));" +
        "      return out;" +
        "    }" +
        "    if (t === 'object' && Array.isArray(dsv.value)) {" +
        "      const out = {};" +
        "      for (let i = 0; i < dsv.value.length; i++) {" +
        "        const pair = dsv.value[i];" +
        "        if (Array.isArray(pair) && pair.length >= 2) out[pair[0]] = globalThis.__capsurf_deep_deserialize(pair[1]);" +
        "      }" +
        "      return out;" +
        "    }" +
        "    if (t === 'map' && Array.isArray(dsv.value)) {" +
        "      const m = new Map();" +
        "      for (let i = 0; i < dsv.value.length; i++) {" +
        "        const pair = dsv.value[i];" +
        "        if (Array.isArray(pair) && pair.length >= 2) m.set(typeof pair[0] === 'string' ? pair[0] : globalThis.__capsurf_deep_deserialize(pair[0]), globalThis.__capsurf_deep_deserialize(pair[1]));" +
        "      }" +
        "      return m;" +
        "    }" +
        "    if (t === 'set' && Array.isArray(dsv.value)) {" +
        "      const s = new Set();" +
        "      for (let i = 0; i < dsv.value.length; i++) s.add(globalThis.__capsurf_deep_deserialize(dsv.value[i]));" +
        "      return s;" +
        "    }" +
        "    return dsv.value;" +
        "  };" +
        "  globalThis.__capsurf_format_remote_object = function (val, returnByValue, serMode, maxDepth) {" +
        "    if (serMode === 'json') returnByValue = true;" +
        "    else if (serMode === 'idOnly') returnByValue = false;" +
        "    const isDeep = (serMode === 'deep');" +
        "    const attachDeep = function (o) {" +
        "      if (isDeep) o.deepSerializedValue = globalThis.__capsurf_deep_serialize(val, maxDepth);" +
        "      return o;" +
        "    };" +
        "    if (val === undefined) return attachDeep({ type: 'undefined' });" +
        "    if (val === null) return attachDeep({ type: 'object', subtype: 'null', value: null });" +
        "    const t = typeof val;" +
        "    if (t === 'boolean' || t === 'string') return attachDeep({ type: t, value: val });" +
        "    if (t === 'number') {" +
        "      if (Number.isNaN(val)) return attachDeep({ type: 'number', unserializableValue: 'NaN' });" +
        "      if (Object.is(val, -0)) return attachDeep({ type: 'number', unserializableValue: '-0' });" +
        "      if (val === Infinity) return attachDeep({ type: 'number', unserializableValue: 'Infinity' });" +
        "      if (val === -Infinity) return attachDeep({ type: 'number', unserializableValue: '-Infinity' });" +
        "      return attachDeep({ type: 'number', value: val });" +
        "    }" +
        "    if (t === 'symbol') {" +
        "      if (returnByValue && !isDeep) return { type: 'undefined' };" +
        "      const obj = { type: 'symbol', description: String(val) };" +
        "      if (!returnByValue) {" +
        "        obj.objectId = globalThis.__capsurf_store_object(val);" +
        "        if (globalThis.__capsurf_in_isolated) (globalThis.__capsurf_isolated_oids || (globalThis.__capsurf_isolated_oids = new Set())).add(obj.objectId);" +
        "      }" +
        "      return attachDeep(obj);" +
        "    }" +
        "    if (t === 'bigint') return attachDeep({ type: 'bigint', unserializableValue: String(val) + 'n' });" +
        "    if (t === 'function') {" +
        "      const className = 'Function';" +
        "      const desc = String(val);" +
        "      const obj = { type: 'function', className: className, description: desc };" +
        "      if (!returnByValue) {" +
        "        obj.objectId = globalThis.__capsurf_store_object(val);" +
        "        if (globalThis.__capsurf_in_isolated) (globalThis.__capsurf_isolated_oids || (globalThis.__capsurf_isolated_oids = new Set())).add(obj.objectId);" +
        "      }" +
        "      return attachDeep(obj);" +
        "    }" +
        "    if (t === 'object') {" +
        "      const isArr = Array.isArray(val);" +
        "      const isWin = (val === globalThis) || (typeof window !== 'undefined' && val === window);" +
        "      const className = isWin ? 'Window' : globalThis.__capsurf_get_class_name(val);" +
        "      const obj = { type: 'object', className: className };" +
        "      if (isWin) obj.subtype = 'window';" +
        "      else if (isArr) obj.subtype = 'array';" +
        "      else if (typeof val.nodeType === 'number') obj.subtype = 'node';" +
        "      else if (typeof Date === 'function' && val instanceof Date) obj.subtype = 'date';" +
        "      else if (typeof RegExp === 'function' && val instanceof RegExp) obj.subtype = 'regexp';" +
        "      else if (typeof Error === 'function' && val instanceof Error) obj.subtype = 'error';" +
        "      else if (typeof Map === 'function' && val instanceof Map) obj.subtype = 'map';" +
        "      else if (typeof Set === 'function' && val instanceof Set) obj.subtype = 'set';" +
        "      else if (typeof WeakMap === 'function' && val instanceof WeakMap) obj.subtype = 'weakmap';" +
        "      else if (typeof WeakSet === 'function' && val instanceof WeakSet) obj.subtype = 'weakset';" +
        "      else if (typeof Promise === 'function' && val instanceof Promise) obj.subtype = 'promise';" +
        "      else if (typeof ArrayBuffer === 'function' && val instanceof ArrayBuffer) obj.subtype = 'arraybuffer';" +
        "      else if (typeof DataView === 'function' && val instanceof DataView) obj.subtype = 'dataview';" +
        "      else if (typeof ArrayBuffer === 'function' && ArrayBuffer.isView && ArrayBuffer.isView(val)) obj.subtype = 'typedarray';" +
        "      if (returnByValue && !isDeep) {" +
        "        if (isWin) return { type: 'object', subtype: 'window', className: 'Window', description: 'Window' };" +
        "        const _seen = typeof WeakSet !== 'undefined' ? new WeakSet() : null;" +
        "        const _chkDepth = function(x, d) {" +
        "          if (!x || typeof x !== 'object') return;" +
        "          if (_seen) { if (_seen.has(x)) throw new Error('Object reference chain is too long'); _seen.add(x); }" +
        "          if (d > 100) throw new Error('Object reference chain is too long');" +
        "          if (Array.isArray(x)) { for (let i = 0; i < x.length; i++) _chkDepth(x[i], d + 1); }" +
        "          else { const ks = Object.keys(x); for (let i = 0; i < ks.length; i++) _chkDepth(x[ks[i]], d + 1); }" +
        "          if (_seen) _seen.delete(x);" +
        "        };" +
        "        _chkDepth(val, 0);" +
        "        if (obj.subtype === 'regexp' || obj.subtype === 'date') { obj.description = String(val); }" +
        "        if (obj.subtype !== 'regexp') obj.value = val;" +
        "      } else {" +
        "        if (!returnByValue) {" +
        "          obj.objectId = globalThis.__capsurf_store_object(val);" +
        "          if (globalThis.__capsurf_in_isolated) (globalThis.__capsurf_isolated_oids || (globalThis.__capsurf_isolated_oids = new Set())).add(obj.objectId);" +
        "        }" +
        "        if (obj.subtype === 'regexp' || obj.subtype === 'date') obj.description = String(val);" +
        "        else if (obj.subtype === 'error') obj.description = String(val.stack || val).replace(/\\bat evaluate \\(/g, 'at UtilityScript.evaluate (');" +
        "        else if (obj.subtype === 'array') obj.description = 'Array(' + val.length + ')';" +
        "        else obj.description = className;" +
        "        if (obj.subtype === 'array' && !returnByValue) {" +
        "          try {" +
        "            const keys = Object.keys(val);" +
        "            const props = [];" +
        "            const limit = Math.min(keys.length, 100);" +
        "            for (let pi = 0; pi < limit; pi++) {" +
        "              const pk = keys[pi];" +
        "              const pv = val[pk];" +
        "              const pt = typeof pv;" +
        "              if (pv === null) props.push({ name: pk, type: 'object', subtype: 'null', value: 'null' });" +
        "              else if (pt === 'undefined' || pt === 'boolean' || pt === 'number' || pt === 'string') props.push({ name: pk, type: pt, value: String(pv) });" +
        "              else props.push({ name: pk, type: pt === 'function' ? 'function' : 'object', value: pt === 'function' ? '' : (Array.isArray(pv) ? ('Array(' + pv.length + ')') : 'Object') });" +
        "            }" +
        "            obj.preview = { type: 'object', subtype: 'array', description: obj.description, overflow: keys.length > 100, properties: props };" +
        "          } catch (e) {}" +
        "        }" +
        "        if (isDeep) obj.deepSerializedValue = globalThis.__capsurf_deep_serialize(val, maxDepth);" +
        "        if (globalThis.__capsurf_fmt_hook) return globalThis.__capsurf_fmt_hook(obj, val);" +
        "      }" +
        "      return obj;" +
        "    }" +
        "    return attachDeep({ type: 'undefined' });" +
        "  };" +
        "  const _origJsonParse = JSON.parse;" +
        "  const _origJsonStringify = JSON.stringify;" +
        "  globalThis.__capsurf_safe_stringify = function (v) {" +
        "    const hasToJson = Object.prototype.hasOwnProperty.call(Array.prototype, 'toJSON');" +
        "    const desc = hasToJson ? Object.getOwnPropertyDescriptor(Array.prototype, 'toJSON') : null;" +
        "    if (hasToJson) delete Array.prototype.toJSON;" +
        "    try { return _origJsonStringify(v); }" +
        "    finally { if (hasToJson && desc) Object.defineProperty(Array.prototype, 'toJSON', desc); }" +
        "  };" +
        "  globalThis.__capsurf_call_fn = function (id, fnDecl, argsJson) {" +
        "    const target = globalThis.__capsurf_get_object(id);" +
        "    if (!target && id !== 'global' && id !== 'globalThis') {" +
        "      throw new Error('Could not find object with id ' + id);" +
        "    }" +
        "    let fn;" +
        "    try {" +
        "      fn = (0, eval)('(' + fnDecl + ')');" +
        "    } catch (e) {" +
        "      if (e instanceof SyntaxError) {" +
        "        const obj = (0, eval)('({' + fnDecl + '})');" +
        "        const keys = Object.keys(obj);" +
        "        if (keys.length === 1) fn = obj[keys[0]];" +
        "      } else {" +
        "        throw e;" +
        "      }" +
        "    }" +
        "    if (typeof fn !== 'function') throw new TypeError('functionDeclaration did not evaluate to a function');" +
        "    const isoSet = globalThis.__capsurf_isolated_oids;" +
        "    let isIso = !!(isoSet && isoSet.has(id));" +
        "    const rawArgs = argsJson ? _origJsonParse(argsJson) : [];" +
        "    const args = [];" +
        "    for (let i = 0; i < rawArgs.length; i++) {" +
        "      const arg = rawArgs[i] || {};" +
        "      if (arg.objectId) {" +
        "        if (!isIso && isoSet && isoSet.has(arg.objectId)) isIso = true;" +
        "        const resolved = globalThis.__capsurf_get_object(arg.objectId);" +
        "        if (resolved === undefined && arg.objectId !== 'global' && arg.objectId !== 'globalThis') {" +
        "          throw new Error('Could not find object with id ' + arg.objectId);" +
        "        }" +
        "        args.push(resolved);" +
        "      } else if (arg.unserializableValue !== undefined) {" +
        "        const u = arg.unserializableValue;" +
        "        if (u === 'NaN') args.push(NaN);" +
        "        else if (u === '-0') args.push(-0);" +
        "        else if (u === 'Infinity') args.push(Infinity);" +
        "        else if (u === '-Infinity') args.push(-Infinity);" +
        "        else if (/^-?\\d+n$/.test(u)) args.push(BigInt(u.slice(0, -1)));" +
        "        else args.push(undefined);" +
        "      } else if (arg.deepSerializedValue !== undefined) {" +
        "        args.push(globalThis.__capsurf_deep_deserialize(arg.deepSerializedValue));" +
        "      } else if (arg.subtype === 'regexp' && arg.value && typeof arg.value.pattern === 'string') {" +
        "        args.push(new RegExp(arg.value.pattern, arg.value.flags || ''));" +
        "      } else if ('value' in arg) {" +
        "        args.push(arg.value);" +
        "      } else {" +
        "        args.push(undefined);" +
        "      }" +
        "    }" +
        "    let restoredNode = false;" +
        "    if (isIso && globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {" +
        "      globalThis.Node = globalThis.__capsurf_orig_Node;" +
        "      restoredNode = true;" +
        "    }" +
        "    let restoredMo = false;" +
        "    if (isIso && globalThis.MutationObserver === undefined && globalThis.__capsurf_orig_MutationObserver !== undefined) {" +
        "      globalThis.MutationObserver = globalThis.__capsurf_orig_MutationObserver;" +
        "      restoredMo = true;" +
        "    }" +
        "    let hasSavedEvent = false;" +
        "    let savedEvent;" +
        "    if (isIso && typeof globalThis.Event !== 'function' && globalThis.__capsurf_nativeEvents && globalThis.__capsurf_nativeEvents.Event) {" +
        "      savedEvent = globalThis.Event;" +
        "      hasSavedEvent = true;" +
        "      globalThis.Event = globalThis.__capsurf_nativeEvents.Event;" +
        "    }" +
        "    const _restoreIso = function() {" +
        "      if (restoredNode) { try { delete globalThis.Node; } catch (e) {} }" +
        "      if (restoredMo) { try { delete globalThis.MutationObserver; } catch (e) {} }" +
        "      if (hasSavedEvent) { try { globalThis.Event = savedEvent; } catch (e) {} }" +
        "    };" +
        "    let _isAsyncRes = false;" +
        "    try {" +
        "      const _res = fn.apply(target || globalThis, args);" +
        "      if (_res && typeof _res.then === 'function') {" +
        "        _isAsyncRes = true;" +
        "        return _res.then(function(v) { _restoreIso(); return v; }, function(e) { _restoreIso(); throw e; });" +
        "      }" +
        "      return _res;" +
        "    } finally {" +
        "      if (!_isAsyncRes) _restoreIso();" +
        "    }" +
        "  };" +
        "  if (typeof document !== 'undefined' && !document.fonts) {" +
        "    const _readyP = Promise.resolve();" +
        "    const _fontsObj = { status: 'loaded', size: 0, ready: _readyP, check: function () { return true; }, load: function () { return Promise.resolve([]); }, forEach: function () {} };" +
        "    try { Object.defineProperty(document, 'fonts', { get: function () { return _fontsObj; }, configurable: true }); } catch (e) {}" +
        "  }" +
        "  if (typeof Element !== 'undefined' && Element.prototype && typeof Element.prototype.scrollIntoView === 'function') {" +
        "    const _origSiv = Element.prototype.scrollIntoView;" +
        "    Element.prototype.scrollIntoView = function (arg) {" +
        "      globalThis.__capsurf_ignore_sticky = true;" +
        "      try { return _origSiv.call(this, arg); }" +
        "      finally { globalThis.__capsurf_ignore_sticky = false; }" +
        "    };" +
        "  }" +
        "})();";
    const helper_val = ctx.eval(helper_script);
    ctx.freeValue(helper_val);

    const accent_script =
        "(function() { if (typeof globalThis.getComputedStyle !== 'function') return; const _origGcs = globalThis.getComputedStyle;" +
        " const _namedColors = { crimson:'rgb(220, 20, 60)', navy:'rgb(0, 0, 128)', red:'rgb(255, 0, 0)', green:'rgb(0, 128, 0)', blue:'rgb(0, 0, 255)', black:'rgb(0, 0, 0)', white:'rgb(255, 255, 255)', gray:'rgb(128, 128, 128)', grey:'rgb(128, 128, 128)', orange:'rgb(255, 165, 0)', purple:'rgb(128, 0, 128)', pink:'rgb(255, 192, 203)', yellow:'rgb(255, 255, 0)', cyan:'rgb(0, 255, 255)', aqua:'rgb(0, 255, 255)', magenta:'rgb(255, 0, 255)', fuchsia:'rgb(255, 0, 255)', teal:'rgb(0, 128, 128)', indigo:'rgb(75, 0, 130)', violet:'rgb(238, 130, 238)', tomato:'rgb(255, 99, 71)', coral:'rgb(255, 127, 80)', gold:'rgb(255, 215, 0)', lime:'rgb(0, 255, 0)', olive:'rgb(128, 128, 0)', maroon:'rgb(128, 0, 0)', silver:'rgb(192, 192, 192)', rebeccapurple:'rgb(102, 51, 153)', dodgerblue:'rgb(30, 144, 255)', steelblue:'rgb(70, 130, 180)' };" +
        " function _normColor(raw) { if (!raw) return ''; const s = String(raw).trim().toLowerCase(); if (!s || s === 'auto') return 'auto'; if (_namedColors[s]) return _namedColors[s]; if (s.startsWith('#')) { let h = s.slice(1); if (h.length === 3) h = h[0]+h[0]+h[1]+h[1]+h[2]+h[2]; if (h.length === 6) { const r = parseInt(h.slice(0,2), 16), g = parseInt(h.slice(2,4), 16), b = parseInt(h.slice(4,6), 16); if (!isNaN(r) && !isNaN(g) && !isNaN(b)) return 'rgb(' + r + ', ' + g + ', ' + b + ')'; } } return raw.trim(); }" +
        " function _resolveAccent(el, cs) { const direct = cs.getPropertyValue('accent-color'); if (direct && direct.trim()) return _normColor(direct); let p = el && el.parentElement; while (p) { try { const pcs = _origGcs(p); const pv = pcs.getPropertyValue('accent-color'); if (pv && pv.trim()) return _normColor(pv); } catch (e) {} p = p.parentElement; } if (el && el.tagName && el.tagName.toLowerCase() === 'input' && String(el.getAttribute && el.getAttribute('type') || '').toLowerCase() === 'range') { try { const styles = document.querySelectorAll('style'); let found = ''; for (let i = 0; i < styles.length; i++) { const txt = styles[i].textContent || ''; const re = /([^{}]+)\\{([^{}]*)\\}/g; let m; while ((m = re.exec(txt)) !== null) { const sels = m[1].split(','); let matched = false; for (let j = 0; j < sels.length; j++) { const s = sels[j].trim(); const idx = s.indexOf('::-webkit-slider-thumb') !== -1 ? s.indexOf('::-webkit-slider-thumb') : s.indexOf('::-moz-range-thumb'); if (idx !== -1) { const baseSel = s.slice(0, idx).trim() || '*'; if (typeof el.matches === 'function' && el.matches(baseSel)) { matched = true; break; } } } if (matched) { const decls = m[2].split(';'); for (let k = 0; k < decls.length; k++) { const col = decls[k].indexOf(':'); if (col === -1) continue; const pn = decls[k].slice(0, col).trim().toLowerCase(); const pv = decls[k].slice(col + 1).replace(/!important/i, '').trim(); if (pn === 'background-color' || pn === 'background') { const nc = _normColor(pv); if (nc && nc !== 'auto') found = nc; } } } } } if (found) return found; } catch (e) {} } return 'auto'; }" +
        " function _hasContainerRules() { try { const st = document.querySelectorAll('style'); for (let i = 0; i < st.length; i++) { if ((st[i].textContent || '').indexOf('@container') !== -1) return true; } } catch (e) {} return false; }" +
        " function _cpProp(el, name) { if (!el || typeof el._nid !== 'number' || el._nid <= 0 || typeof globalThis.__capsurf_get_computed_prop !== 'function') return ''; return globalThis.__capsurf_get_computed_prop(el._nid, name) || ''; }" +
        " function _decodeNumEnt(s) { if (!s || s.indexOf('&#') === -1) return s; return s.replace(/&#x([0-9a-fA-F]+);/g, function(_, h) { const cp = parseInt(h, 16); return isNaN(cp) ? _ : String.fromCodePoint(cp); }).replace(/&#([0-9]+);/g, function(_, d) { const cp = parseInt(d, 10); return isNaN(cp) ? _ : String.fromCodePoint(cp); }); }" +
        " function _firstStrongDir(str) { if (!str || typeof str !== 'string') return null; str = _decodeNumEnt(str); for (let i = 0; i < str.length; i++) { const cp = str.codePointAt(i); if (cp > 0xFFFF) i++; if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF) || (cp >= 0x10800 && cp <= 0x10FFF) || (cp >= 0x1E800 && cp <= 0x1EFFF)) return 'rtl'; if ((cp >= 0x0041 && cp <= 0x005A) || (cp >= 0x0061 && cp <= 0x007A) || (cp >= 0x00C0 && cp <= 0x02B8) || (cp >= 0x0370 && cp <= 0x058F) || (cp >= 0x0900 && cp <= 0x1FFF) || (cp >= 0x2C00 && cp <= 0x2DFF) || (cp >= 0x3040 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7AF)) return 'ltr'; } return null; }" +
        " function _formDirAuto(el) { if (!el || el.nodeType !== 1) return null; const tag = String(el.localName || el.tagName || '').toLowerCase(); if (tag === 'input') { const tp = String((el.getAttribute && el.getAttribute('type')) || el.type || 'text').trim().toLowerCase(); const da = String((el.getAttribute && el.getAttribute('dir')) || '').trim().toLowerCase(); if (da === 'auto') { if (tp === 'text' || tp === 'search' || tp === 'tel' || tp === 'url' || tp === 'email' || tp === 'password' || tp === 'submit' || tp === 'reset' || tp === 'button' || tp === 'hidden') { const val = el._valueDirty ? String(el.value || '') : String((el.getAttribute && el.getAttribute('value')) || el.value || ''); return _firstStrongDir(val) || 'ltr'; } return 'ltr'; } if (da !== 'ltr' && da !== 'rtl' && tp === 'tel') return 'ltr'; return null; } if (tag === 'textarea') { const da = String((el.getAttribute && el.getAttribute('dir')) || '').trim().toLowerCase(); if (da !== 'auto') return null; const val = el._valueDirty ? String(el.value || '') : String(el.value || el.textContent || ''); return _firstStrongDir(val) || 'ltr'; } return null; }" +
        " function _linkMediaMatches(linkEl) { if (!linkEl || typeof linkEl.getAttribute !== 'function') return true; const m = String(linkEl.getAttribute('media') || '').trim(); if (!m) return true; if (typeof window !== 'undefined' && typeof window.matchMedia === 'function') { try { return Boolean(window.matchMedia(m).matches); } catch (e) {} } const lm = m.toLowerCase(); if ((lm.indexOf('print') !== -1 || lm.indexOf('speech') !== -1) && lm.indexOf('screen') === -1 && lm.indexOf('all') === -1) return false; return true; }" +
        " if (typeof CSSStyleSheet !== 'undefined' && CSSStyleSheet.prototype && typeof CSSStyleSheet.prototype._syncFromOwner === 'function') { const _origSync = CSSStyleSheet.prototype._syncFromOwner; CSSStyleSheet.prototype._syncFromOwner = function () { _origSync.call(this); const on = this.ownerNode; if (on && String(on.localName || on.tagName || '').toLowerCase() === 'link') { if (!_linkMediaMatches(on)) { this._cascadeCssText = ''; } } }; }" +
        " function _parseColorSchemeDark(raw) { const s = String(raw || '').trim().toLowerCase(); if (!s) return null; if (s === 'normal') return false; const toks = s.split(/\\s+/); const hasL = toks.indexOf('light') !== -1; const hasD = toks.indexOf('dark') !== -1; if (hasD && !hasL) return true; if (hasL) return false; return null; }" +
        " function _usedColorSchemeDark(el) { let cur = el; while (cur && cur.nodeType === 1) { let raw = ''; try { if (cur.style && typeof cur.style.getPropertyValue === 'function') raw = cur.style.getPropertyValue('color-scheme') || ''; } catch (e) {} if (!raw) { try { raw = _origGcs(cur).getPropertyValue('color-scheme') || ''; } catch (e) {} } const parsed = _parseColorSchemeDark(raw); if (parsed !== null) return parsed; cur = cur.parentElement; } return false; }" +
        " function _normRgbSpace(raw) { const m = String(raw || '').trim().match(/^rgb\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*\\)$/i); if (m) return 'rgb(' + m[1] + ', ' + m[2] + ', ' + m[3] + ')'; return _normColor(raw); }" +
        " function _resolveLightDark(val, el, propName) { if (typeof val !== 'string') return val; let cur = val.trim(); for (let iter = 0; iter < 16; iter++) { const low = cur.toLowerCase(); if (!low.startsWith('light-dark(') || !low.endsWith(')')) break; const inner = cur.slice(11, -1); let depth = 0, splitIdx = -1; for (let i = 0; i < inner.length; i++) { const ch = inner[i]; if (ch === '(') depth++; else if (ch === ')') depth--; else if (ch === ',' && depth === 0) { splitIdx = i; break; } } if (splitIdx === -1) break; const lightArg = inner.slice(0, splitIdx).trim(); const darkArg = inner.slice(splitIdx + 1).trim(); cur = _usedColorSchemeDark(el) ? darkArg : lightArg; } if (cur.toLowerCase() === 'currentcolor') { if (String(propName || '').toLowerCase() === 'color') { const p = el && el.parentElement; return p ? _wrappedGcs(p).getPropertyValue('color') : 'rgb(0, 0, 0)'; } return el ? _wrappedGcs(el).getPropertyValue('color') : 'rgb(0, 0, 0)'; } return _normRgbSpace(cur); }" +
        " function _hasLinkSheets() { try { const ls = document.querySelectorAll('link'); for (let i = 0; i < ls.length; i++) { const r = String(ls[i].getAttribute && ls[i].getAttribute('rel') || '').toLowerCase(); if (r.indexOf('stylesheet') !== -1) return true; } } catch (e) {} return false; }" +
        " function _formatAutoMarginPx(n) { if (!Number.isFinite(n) || Math.abs(n) < 1e-9) return '0px'; return String(Number(n.toFixed(4))) + 'px'; }" +
        " function _resolveAutoMargin(el, target, propName) { if (!el || el.nodeType !== 1 || typeof el._nid !== 'number' || el._nid <= 0 || typeof globalThis.__capsurf_get_layout_box !== 'function') return null; const p = String(propName || '').replace(/[A-Z]/g, function (m) { return '-' + m.toLowerCase(); }).toLowerCase(); let boxKey = null; if (p === 'margin-top') boxKey = 'marginTop'; else if (p === 'margin-right') boxKey = 'marginRight'; else if (p === 'margin-bottom') boxKey = 'marginBottom'; else if (p === 'margin-left') boxKey = 'marginLeft'; else if (p === 'margin-block-start' || p === 'margin-block-end' || p === 'margin-inline-start' || p === 'margin-inline-end') { const wm = String((target.writingMode || target.getPropertyValue('writing-mode')) || 'horizontal-tb').trim().toLowerCase(); const dir = String((target.direction || target.getPropertyValue('direction')) || 'ltr').trim().toLowerCase(); if (wm === 'vertical-rl' || wm === 'sideways-rl') { if (p === 'margin-block-start') boxKey = 'marginRight'; else if (p === 'margin-block-end') boxKey = 'marginLeft'; else if (p === 'margin-inline-start') boxKey = dir === 'rtl' ? 'marginBottom' : 'marginTop'; else boxKey = dir === 'rtl' ? 'marginTop' : 'marginBottom'; } else if (wm === 'vertical-lr' || wm === 'sideways-lr') { if (p === 'margin-block-start') boxKey = 'marginLeft'; else if (p === 'margin-block-end') boxKey = 'marginRight'; else if (p === 'margin-inline-start') boxKey = dir === 'rtl' ? 'marginBottom' : 'marginTop'; else boxKey = dir === 'rtl' ? 'marginTop' : 'marginBottom'; } else { if (p === 'margin-block-start') boxKey = 'marginTop'; else if (p === 'margin-block-end') boxKey = 'marginBottom'; else if (p === 'margin-inline-start') boxKey = dir === 'rtl' ? 'marginRight' : 'marginLeft'; else boxKey = dir === 'rtl' ? 'marginLeft' : 'marginRight'; } } if (!boxKey) return null; const box = globalThis.__capsurf_get_layout_box(el._nid); if (!box || box.visible === false || typeof box[boxKey] !== 'number') return null; return _formatAutoMarginPx(box[boxKey]); }" +
        " const _wrappedGcs = function (el, pseudo) { const cs = _origGcs(el, pseudo); return new Proxy(cs, { get: function (target, prop) { if (prop === 'getPropertyValue') { return function (name) { const ln = String(name).trim().toLowerCase(); if (ln === 'accent-color') return _resolveAccent(el, target); if (ln === 'direction') { const idir = (el && el.style && typeof el.style.getPropertyValue === 'function') ? String(el.style.getPropertyValue('direction') || '').trim().toLowerCase() : ''; if (idir !== 'ltr' && idir !== 'rtl') { const fd = _formDirAuto(el); if (fd) return fd; } } if (ln === 'container-type' || ln === 'container-name') { const cv = _cpProp(el, ln); const cl = cv ? cv.trim().toLowerCase() : ''; if (cv && cl !== 'initial' && cl !== 'unset' && cl !== 'inherit' && cl !== 'revert' && cl !== 'revert-layer') return cv; } if (_hasContainerRules() && (ln === 'padding-left' || ln === 'padding-right' || ln === 'padding-top' || ln === 'padding-bottom' || ln === 'color' || ln === 'background-color')) { const cv = _cpProp(el, ln); if (cv) return cv; } let res = target.getPropertyValue(name); if (res === 'auto') { const am = _resolveAutoMargin(el, target, ln); if (am !== null) return am; } if (typeof res === 'string' && res.toLowerCase().indexOf('light-dark(') !== -1) res = _resolveLightDark(res, el, ln); if (!res && ln === 'visibility') return 'visible'; if (!res && ln === 'background-color' && _hasLinkSheets()) { const cv = _cpProp(el, 'background-color'); if (cv && cv !== 'rgba(0, 0, 0, 0)') return cv; } return res; }; } if (prop === 'accentColor' || prop === 'accent-color') return _resolveAccent(el, target); if (prop === 'direction') { const idir = (el && el.style && typeof el.style.getPropertyValue === 'function') ? String(el.style.getPropertyValue('direction') || '').trim().toLowerCase() : ''; if (idir !== 'ltr' && idir !== 'rtl') { const fd = _formDirAuto(el); if (fd) return fd; } } if (prop === 'containerType' || prop === 'container-type') { const cv = _cpProp(el, 'container-type'); const cl = cv ? cv.trim().toLowerCase() : ''; if (cv && cl !== 'initial' && cl !== 'unset' && cl !== 'inherit' && cl !== 'revert' && cl !== 'revert-layer') return cv; } if (prop === 'containerName' || prop === 'container-name') { const cv = _cpProp(el, 'container-name'); const cl = cv ? cv.trim().toLowerCase() : ''; if (cv && cl !== 'initial' && cl !== 'unset' && cl !== 'inherit' && cl !== 'revert' && cl !== 'revert-layer') return cv; } if (_hasContainerRules() && (prop === 'paddingLeft' || prop === 'paddingRight' || prop === 'paddingTop' || prop === 'paddingBottom' || prop === 'color' || prop === 'backgroundColor')) { const cv = _cpProp(el, String(prop)); if (cv) return cv; } let v = target[prop]; if (v === 'auto') { const am = _resolveAutoMargin(el, target, String(prop)); if (am !== null) return am; } if (typeof v === 'string' && v.toLowerCase().indexOf('light-dark(') !== -1) v = _resolveLightDark(v, el, String(prop)); if (!v && prop === 'visibility') return 'visible'; if (!v && (prop === 'backgroundColor' || prop === 'background-color') && _hasLinkSheets()) { const cv = _cpProp(el, 'background-color'); if (cv && cv !== 'rgba(0, 0, 0, 0)') return cv; } return typeof v === 'function' ? v.bind(target) : v; } }); };" +
        " globalThis.getComputedStyle = _wrappedGcs; if (typeof window !== 'undefined') window.getComputedStyle = _wrappedGcs;" +
        " (function () { if (typeof globalThis.fetch === 'function') { const _origFetch = globalThis.fetch; const _wrappedFetch = function (input, init) { try { const raw = typeof input === 'string' ? input : (input && input.url ? String(input.url) : String(input || '')); const pth = raw.replace(/^https?:\\/\\/[^\\/]+/i, '').split('?')[0].split('#')[0]; if (pth.startsWith('/__ks_resource/')) { return Promise.resolve({ ok: false, status: 404, statusText: 'Not Found', url: raw, headers: { get: function () { return null; } }, text: function () { return Promise.resolve(''); }, arrayBuffer: function () { return Promise.resolve(new ArrayBuffer(0)); } }); } } catch (e) {} return _origFetch.apply(this, arguments); }; globalThis.fetch = _wrappedFetch; if (typeof window !== 'undefined') window.fetch = _wrappedFetch; } })();" +
        " (function () { const proto = (typeof HTMLElement !== 'undefined' && HTMLElement.prototype) ? HTMLElement.prototype : (typeof Element !== 'undefined' ? Element.prototype : null); if (!proto) return; function _getBox(el) { return (el && typeof el._nid === 'number' && el._nid > 0 && typeof globalThis.__capsurf_get_layout_box === 'function') ? globalThis.__capsurf_get_layout_box(el._nid) : null; } function _isNoBox(el, box) { if (!el || el.nodeType !== 1 || !el.isConnected) return true; const b = box !== undefined ? box : _getBox(el); if (b && typeof b.noBox === 'boolean') return b.noBox; const cs = _wrappedGcs(el); const d = String((cs && cs.display) || '').trim().toLowerCase(); return d === 'none' || d === 'contents'; } function _getPos(el, box) { const b = box !== undefined ? box : _getBox(el); if (b && typeof b.position === 'string') return b.position; const cs = _wrappedGcs(el); return String((cs && cs.position) || 'static').trim().toLowerCase(); } function _calcOffsetParent(el, elBox) { if (!el || el.nodeType !== 1 || !el.isConnected) return null; const tag = String(el.localName || el.tagName || '').toLowerCase(); if (tag === 'html' || tag === 'body') return null; const box = elBox !== undefined ? elBox : _getBox(el); if (_isNoBox(el, box)) return null; const pos = _getPos(el, box); if (pos === 'fixed') return null; let anc = el.parentElement; while (anc) { const atag = String(anc.localName || anc.tagName || '').toLowerCase(); if (atag === 'body') return anc; if (atag === 'html') return null; const apos = _getPos(anc); if (apos && apos !== 'static') return anc; if (pos === 'static' && (atag === 'td' || atag === 'th' || atag === 'table')) return anc; anc = anc.parentElement; } return null; } Object.defineProperty(proto, 'offsetParent', { get: function () { return _calcOffsetParent(this); }, configurable: true }); })();" +
        " (function () { if (typeof Range === 'undefined' || !Range.prototype || typeof Range.prototype.getClientRects !== 'function') return; const _origGcr = Range.prototype.getClientRects; function _isWideCp(cp) { return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x20000 && cp <= 0x2FA1F); } function _measureRangeStr(str, fsz) { let w = 0; for (let i = 0; i < str.length; i++) { const cp = str.codePointAt(i); if (cp > 0xFFFF) i++; w += _isWideCp(cp) ? fsz : (fsz * 0.5); } return w; } Range.prototype.getClientRects = function () { const list = _origGcr.call(this); try { if (!this.collapsed && list && list.length > 0 && this.startContainer) { const sc = this.startContainer; const ec = this.endContainer; let txt = ''; let hostEl = null; if (sc === ec && sc.nodeType === 3) { txt = String(sc.data || sc.textContent || '').slice(this.startOffset, this.endOffset); hostEl = sc.parentElement || sc.parentNode; } else if (sc === ec && sc.nodeType === 1 && this.startOffset === 0 && this.endOffset === (sc.childNodes ? sc.childNodes.length : 0)) { txt = String(sc.textContent || ''); hostEl = sc; } if (txt) { let hasWide = false; for (let i = 0; i < txt.length; i++) { const cp = txt.codePointAt(i); if (cp > 0xFFFF) i++; if (_isWideCp(cp)) { hasWide = true; break; } } if (hasWide) { let fsz = 16; if (hostEl && hostEl.nodeType === 1) { try { const cs = _origGcs(hostEl); const fs = parseFloat(String((cs && cs.fontSize) || '')); if (Number.isFinite(fs) && fs > 0) fsz = fs; } catch (e) {} } const mw = _measureRangeStr(txt, fsz); const r0 = list[0]; const nr = typeof DOMRect === 'function' ? new DOMRect(r0.x, r0.y, mw, Math.max(r0.height || 0, fsz)) : { x: r0.x, y: r0.y, left: r0.left, top: r0.top, width: mw, height: Math.max(r0.height || 0, fsz), right: r0.left + mw, bottom: r0.top + Math.max(r0.height || 0, fsz) }; const out = [nr]; out.item = function (idx) { return out[idx] || null; }; return out; } } } } catch (e) {} return list; }; })();" +
        " })();";
    const accent_val = ctx.eval(accent_script);
    ctx.freeValue(accent_val);

    const ua_widgets_script =
        "(function() {" ++
        // 1. iframe bitmap bridge (kitesurf.internals.domDebug.setIframeImage)
        "  const ksSym = Symbol.for('kitesurf.internals');" ++
        "  const ks = globalThis[ksSym] || (globalThis[ksSym] = {});" ++
        "  if (!ks.domDebug) ks.domDebug = {};" ++
        "  const _iframeBitmaps = new Map();" ++
        "  ks.domDebug.setIframeImage = function (nodeId, w, h, rgba) {" ++
        "    if (typeof nodeId !== 'number' || nodeId <= 0 || !w || !h || !rgba) return -1;" ++
        "    const bytes = (rgba instanceof Uint8Array) ? rgba : new Uint8Array(rgba.buffer || rgba);" ++
        "    const need = (w | 0) * (h | 0) * 4;" ++
        "    if (bytes.length < need) return -1;" ++
        "    let bin = '';" ++
        "    const chunk = 8192;" ++
        "    for (let i = 0; i < need; i += chunk) {" ++
        "      const end = i + chunk < need ? i + chunk : need;" ++
        "      let s = '';" ++
        "      for (let j = i; j < end; j++) s += String.fromCharCode(bytes[j]);" ++
        "      bin += s;" ++
        "    }" ++
        "    const b64 = btoa(bin);" ++
        "    _iframeBitmaps.set(nodeId, nodeId + ':' + (w | 0) + ':' + (h | 0) + ':' + b64);" ++
        "    return 0;" ++
        "  };" ++
        "  const _origGetBitmaps = globalThis.__capsurf_get_canvas_bitmaps;" ++
        "  function _bytesToB64(bytes) {" ++
        "    let bin = '';" ++
        "    const chunk = 8192;" ++
        "    for (let i = 0; i < bytes.length; i += chunk) {" ++
        "      const end = i + chunk < bytes.length ? i + chunk : bytes.length;" ++
        "      let s = '';" ++
        "      for (let j = i; j < end; j++) s += String.fromCharCode(bytes[j]);" ++
        "      bin += s;" ++
        "    }" ++
        "    return btoa(bin);" ++
        "  }" ++
        "  globalThis.__capsurf_get_canvas_bitmaps = function () {" ++
        "    let res = typeof _origGetBitmaps === 'function' ? _origGetBitmaps() : '';" ++
        "    if (_iframeBitmaps.size > 0) {" ++
        "      const extra = Array.from(_iframeBitmaps.values()).join(';');" ++
        "      res = res ? (res + ';' + extra) : extra;" ++
        "    }" ++
        "    try {" ++
        "      const curKs = globalThis[ksSym];" ++
        "      const rbiFn = curKs && curKs.domDebug && typeof curKs.domDebug.renderRbiResources === 'function' ? curKs.domDebug.renderRbiResources : null;" ++
        "      if (rbiFn && typeof document !== 'undefined' && document.querySelectorAll) {" ++
        "        const imgs = [];" ++
        "        const allImgs = document.querySelectorAll('img[src]');" ++
        "        for (let i = 0; i < allImgs.length; i++) {" ++
        "          const im = allImgs[i];" ++
        "          if (im && typeof im._nid === 'number' && im._nid > 0) imgs.push(im);" ++
        "        }" ++
        "        if (imgs.length > 0) {" ++
        "          const hashes = new Uint8Array(imgs.length * 8);" ++
        "          for (let i = 0; i < imgs.length; i++) {" ++
        "            const nid = imgs[i]._nid >>> 0;" ++
        "            hashes[i * 8] = nid & 0xff;" ++
        "            hashes[i * 8 + 1] = (nid >>> 8) & 0xff;" ++
        "            hashes[i * 8 + 2] = (nid >>> 16) & 0xff;" ++
        "            hashes[i * 8 + 3] = (nid >>> 24) & 0xff;" ++
        "          }" ++
        "          const out = rbiFn(new Uint8Array(0), new Uint8Array(0), hashes);" ++
        "          if (out && out.length >= 4) {" ++
        "            const view = new DataView(out.buffer, out.byteOffset, out.byteLength);" ++
        "            const count = view.getUint32(0, true);" ++
        "            let pos = 4;" ++
        "            const rbiList = [];" ++
        "            for (let i = 0; i < count && pos + 13 <= out.length; i++) {" ++
        "              const kind = out[pos];" ++
        "              const payloadLen = view.getUint32(pos + 9, true);" ++
        "              if (kind === 2 && pos + 22 <= out.length) {" ++
        "                const w = view.getUint32(pos + 13, true);" ++
        "                const h = view.getUint32(pos + 17, true);" ++
        "                const need = w * h * 4;" ++
        "                const rgbaOff = pos + 22;" ++
        "                if (w > 0 && h > 0 && rgbaOff + need <= out.length) {" ++
        "                  const targetNid = (out[pos + 1] | (out[pos + 2] << 8) | (out[pos + 3] << 16) | (out[pos + 4] << 24)) >>> 0;" ++
        "                  const nid = targetNid > 0 ? targetNid : (i < imgs.length ? imgs[i]._nid : 0);" ++
        "                  if (nid > 0) {" ++
        "                    const b64 = _bytesToB64(out.subarray(rgbaOff, rgbaOff + need));" ++
        "                    rbiList.push(nid + ':' + w + ':' + h + ':' + b64);" ++
        "                  }" ++
        "                }" ++
        "              }" ++
        "              pos += 13 + payloadLen;" ++
        "            }" ++
        "            if (rbiList.length > 0) {" ++
        "              const extraRbi = rbiList.join(';');" ++
        "              res = res ? (res + ';' + extraRbi) : extraRbi;" ++
        "            }" ++
        "          }" ++
        "        }" ++
        "      }" ++
        "    } catch (e) {}" ++
        "    return res;" ++
        "  };" ++
        // 2. UA <select> dropdown overlay
        "  let _openSelect = null;" ++
        "  let _openOverlay = null;" ++
        "  function _closeSelectDropdown() {" ++
        "    if (_openOverlay && _openOverlay.parentNode) {" ++
        "      try { _openOverlay.parentNode.removeChild(_openOverlay); } catch (e) {}" ++
        "    }" ++
        "    _openOverlay = null;" ++
        "    _openSelect = null;" ++
        "  }" ++
        "  function _openSelectDropdown(sel) {" ++
        "    _closeSelectDropdown();" ++
        "    if (!sel || !document.body) return;" ++
        "    const r = typeof sel.getBoundingClientRect === 'function' ? sel.getBoundingClientRect() : { left: 0, bottom: 24, width: 200 };" ++
        "    const overlay = document.createElement('div');" ++
        "    overlay.setAttribute('data-kitesurf-ua', 'select-dropdown');" ++
        "    const w = Math.max(r.width || 200, 120);" ++
        "    overlay.style.cssText = 'position:fixed;left:' + (r.left || 0) + 'px;top:' + (r.bottom || 24) + 'px;width:' + w + 'px;background:#ffffff;border:1px solid #888;z-index:2147483647;display:block;';" ++
        "    const opts = sel.querySelectorAll ? sel.querySelectorAll('option') : [];" ++
        "    for (let i = 0; i < opts.length; i++) {" ++
        "      const opt = opts[i];" ++
        "      const row = document.createElement('div');" ++
        "      row.textContent = opt.textContent || '';" ++
        "      row.style.cssText = 'display:block;height:24px;line-height:24px;padding:0 6px;box-sizing:border-box;';" ++
        "      row._ksSelect = sel;" ++
        "      row._ksOption = opt;" ++
        "      overlay.appendChild(row);" ++
        "    }" ++
        "    document.body.appendChild(overlay);" ++
        "    _openSelect = sel;" ++
        "    _openOverlay = overlay;" ++
        "  }" ++
        "  function _findSelectAncestor(el) {" ++
        "    let cur = el;" ++
        "    while (cur && cur.nodeType === 1) {" ++
        "      if (String(cur.localName || cur.tagName || '').toLowerCase() === 'select') return cur;" ++
        "      cur = cur.parentNode || cur.parentElement;" ++
        "    }" ++
        "    return null;" ++
        "  }" ++
        "  function _hitOverlayRow(ev) {" ++
        "    if (!_openOverlay) return null;" ++
        "    let cur = ev && ev.target;" ++
        "    while (cur) {" ++
        "      if (cur._ksOption && cur._ksSelect === _openSelect) return cur;" ++
        "      cur = cur.parentNode || cur.parentElement;" ++
        "    }" ++
        "    if (ev && typeof ev.clientX === 'number' && typeof ev.clientY === 'number') {" ++
        "      const kids = _openOverlay.children || [];" ++
        "      for (let i = 0; i < kids.length; i++) {" ++
        "        const row = kids[i];" ++
        "        if (typeof row.getBoundingClientRect === 'function') {" ++
        "          const rr = row.getBoundingClientRect();" ++
        "          if (ev.clientX >= rr.left && ev.clientX <= rr.right && ev.clientY >= rr.top && ev.clientY <= rr.bottom) {" ++
        "            return row;" ++
        "          }" ++
        "        }" ++
        "      }" ++
        "    }" ++
        "    return null;" ++
        "  }" ++
        "  function _handleSelectEvent(ev, target) {" ++
        "    if (!ev || ev._ksSelectHandled) return;" ++
        "    const et = String(ev.type || '');" ++
        "    if (et !== 'mousedown' && et !== 'click') return;" ++
        "    ev._ksSelectHandled = true;" ++
        "    if (_openOverlay && !_openOverlay.parentNode) { _openOverlay = null; _openSelect = null; }" ++
        "    const tgt = (ev.target && ev.target.nodeType === 1) ? ev.target : target;" ++
        "    if (et === 'click' && Date.now() - _lastSelectOpenMs < 100) return;" ++
        "    if (_openOverlay) {" ++
        "      const row = _hitOverlayRow({ target: tgt, clientX: ev.clientX, clientY: ev.clientY });" ++
        "      if (row && row._ksOption) {" ++
        "        const opt = row._ksOption;" ++
        "        const sel = row._ksSelect;" ++
        "        const isDis = Boolean(opt.disabled || (opt.hasAttribute && opt.hasAttribute('disabled')));" ++
        "        if (!isDis && sel) {" ++
        "          const newVal = (opt.hasAttribute && opt.hasAttribute('value')) ? (opt.getAttribute('value') || '') : (opt.textContent || '');" ++
        "          sel.value = newVal;" ++
        "          _closeSelectDropdown();" ++
        "          try { sel.dispatchEvent(new Event('input', { bubbles: true })); } catch (e) {}" ++
        "          try { sel.dispatchEvent(new Event('change', { bubbles: true })); } catch (e) {}" ++
        "        }" ++
        "        return;" ++
        "      }" ++
        "      const clickedSel = _findSelectAncestor(tgt);" ++
        "      const wasSame = clickedSel && clickedSel === _openSelect;" ++
        "      _closeSelectDropdown();" ++
        "      if (clickedSel && !wasSame) { _openSelectDropdown(clickedSel); _lastSelectOpenMs = Date.now(); }" ++
        "      return;" ++
        "    }" ++
        "    const sel = _findSelectAncestor(tgt);" ++
        "    if (sel) { _openSelectDropdown(sel); _lastSelectOpenMs = Date.now(); }" ++
        "  }" ++
        "  let _lastSelectOpenMs = 0;" ++
        "  const _wrapProtos = [];" ++
        "  if (typeof EventTarget !== 'undefined' && EventTarget.prototype) _wrapProtos.push(EventTarget.prototype);" ++
        "  if (typeof Node !== 'undefined' && Node.prototype) _wrapProtos.push(Node.prototype);" ++
        "  if (typeof Element !== 'undefined' && Element.prototype) _wrapProtos.push(Element.prototype);" ++
        "  if (typeof HTMLElement !== 'undefined' && HTMLElement.prototype) _wrapProtos.push(HTMLElement.prototype);" ++
        "  if (typeof HTMLSelectElement !== 'undefined' && HTMLSelectElement.prototype) _wrapProtos.push(HTMLSelectElement.prototype);" ++
        "  for (let _pi = 0; _pi < _wrapProtos.length; _pi++) {" ++
        "    const _pr = _wrapProtos[_pi];" ++
        "    if (Object.prototype.hasOwnProperty.call(_pr, 'dispatchEvent') && typeof _pr.dispatchEvent === 'function' && !_pr.dispatchEvent._ksWrapped) {" ++
        "      const _origDispatch = _pr.dispatchEvent;" ++
        "      const _wrappedDispatch = function (ev) {" ++
        "        const ret = _origDispatch.call(this, ev);" ++
        "        if (ret && ev && !ev.defaultPrevented) { _handleSelectEvent(ev, this); }" ++
        "        return ret;" ++
        "      };" ++
        "      _wrappedDispatch._ksWrapped = true;" ++
        "      _pr.dispatchEvent = _wrappedDispatch;" ++
        "    }" ++
        "  }" ++
        // 3. HTMLImageElement srcset/src setAttribute terminal broken & cache-hit reload
        "  if (typeof Element !== 'undefined' && Element.prototype && typeof Element.prototype.setAttribute === 'function') {" ++
        "    const _origSetAttr = Element.prototype.setAttribute;" ++
        "    const _origRemoveAttr = Element.prototype.removeAttribute;" ++
        "    function _parseFirstSrcsetUrl(raw) {" ++
        "      if (!raw || typeof raw !== 'string') return '';" ++
        "      const parts = raw.split(',');" ++
        "      for (let i = 0; i < parts.length; i++) {" ++
        "        const t = parts[i].trim();" ++
        "        if (!t) continue;" ++
        "        const sp = t.search(/\\s/);" ++
        "        const url = sp === -1 ? t : t.slice(0, sp);" ++
        "        if (url) return url;" ++
        "      }" ++
        "      return '';" ++
        "    }" ++
        "    function _isFetchableImgUrl(u) {" ++
        "      if (!u) return false;" ++
        "      const m = u.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):/);" ++
        "      if (!m) return true;" ++
        "      const sch = m[1].toLowerCase();" ++
        "      return sch === 'http' || sch === 'https' || sch === 'data' || sch === 'blob';" ++
        "    }" ++
        "    Element.prototype.setAttribute = function (name, value) {" ++
        "      const res = _origSetAttr.call(this, name, value);" ++
        "      const tag = String(this.localName || this.tagName || '').toLowerCase();" ++
        "      if (tag === 'img') {" ++
        "        const ln = String(name || '').toLowerCase();" ++
        "        if (ln === 'srcset' || ln === 'src') {" ++
        "          const self = this;" ++
        "          const srcsetRaw = this.getAttribute('srcset') || '';" ++
        "          const srcRaw = this.getAttribute('src') || '';" ++
        "          const candidate = srcsetRaw ? _parseFirstSrcsetUrl(srcsetRaw) : srcRaw;" ++
        "          if (!srcRaw && !srcsetRaw) {" ++
        "            self._imgComplete = true;" ++
        "            self._lastCandidate = '';" ++
        "            self._lastDims = { width: 0, height: 0 };" ++
        "          } else if (!candidate || !_isFetchableImgUrl(candidate)) {" ++
        "            self._imgComplete = false;" ++
        "            self._imgLoadSeq = (self._imgLoadSeq || 0) + 1;" ++
        "            const seq = self._imgLoadSeq;" ++
        "            setTimeout(function () {" ++
        "              if (self._imgLoadSeq !== seq) return;" ++
        "              self._imgComplete = true;" ++
        "              self._lastCandidate = candidate;" ++
        "              self._lastDims = { width: 0, height: 0 };" ++
        "              try { self.dispatchEvent(new Event('error')); } catch (e) {}" ++
        "            }, 0);" ++
        "          } else if (self._lastCandidate && (candidate === self._lastCandidate || srcRaw === self._lastCandidate)) {" ++
        "            self._imgComplete = false;" ++
        "            self._imgLoadSeq = (self._imgLoadSeq || 0) + 1;" ++
        "            const seq = self._imgLoadSeq;" ++
        "            setTimeout(function () {" ++
        "              if (self._imgLoadSeq !== seq) return;" ++
        "              self._imgComplete = true;" ++
        "              try { self.dispatchEvent(new Event('load')); } catch (e) {}" ++
        "            }, 0);" ++
        "          }" ++
        "        }" ++
        "      } else if (tag === 'input') {" ++
        "        const ln = String(name || '').toLowerCase();" ++
        "        if (ln === 'checked' && (!this._checkedDirty || this._uncheckedByRadioAttr)) {" ++
        "          this._checkedDirty = false;" ++
        "          this._uncheckedByRadioAttr = false;" ++
        "          const itype = String(this.getAttribute('type') || '').toLowerCase();" ++
        "          const rname = this.getAttribute('name') || '';" ++
        "          if (itype === 'radio' && rname) {" ++
        "            const root = (this.getRootNode ? this.getRootNode() : null) || this.ownerDocument || (typeof document !== 'undefined' ? document : null);" ++
        "            if (root && root.querySelectorAll) {" ++
        "              const radios = root.querySelectorAll('input[type=\"radio\"]');" ++
        "              for (let ri = 0; ri < radios.length; ri++) {" ++
        "                const rr = radios[ri];" ++
        "                if (rr !== this && (rr.getAttribute('name') || '') === rname) {" ++
        "                  if (!rr._checkedDirty) rr._uncheckedByRadioAttr = true;" ++
        "                  rr._checkedDirty = true;" ++
        "                  rr._checked = false;" ++
        "                }" ++
        "              }" ++
        "            }" ++
        "          }" ++
        "        }" ++
        "      }" ++
        "      return res;" ++
        "    };" ++
        "    if (typeof _origRemoveAttr === 'function') {" ++
        "      Element.prototype.removeAttribute = function (name) {" ++
        "        const res = _origRemoveAttr.call(this, name);" ++
        "        const tag = String(this.localName || this.tagName || '').toLowerCase();" ++
        "        if (tag === 'img') {" ++
        "          const ln = String(name || '').toLowerCase();" ++
        "          if (ln === 'src' || ln === 'srcset') {" ++
        "            const sRaw = this.getAttribute('src') || '';" ++
        "            const ssRaw = this.getAttribute('srcset') || '';" ++
        "            if (!sRaw && !ssRaw) {" ++
        "              this._imgLoadSeq = (this._imgLoadSeq || 0) + 1;" ++
        "              this._imgComplete = true;" ++
        "              this._lastCandidate = '';" ++
        "              this._lastDims = { width: 0, height: 0 };" ++
        "            }" ++
        "          }" ++
        "        }" ++
        "        return res;" ++
        "      };" ++
        "    }" ++
        "  }" ++
        "})();";
    const ua_widgets_val = ctx.eval(ua_widgets_script);
    ctx.freeValue(ua_widgets_val);

    mountNativeWebApis(ctx) catch {};

    if (lt := layout) {
        if (lt.viewport_width > 0.0 && lt.viewport_height > 0.0) {
            const global_sync = ctx.getGlobal();
            defer ctx.freeValue(global_sync);
            * = JS_SetPropertyStr(raw_ctx, global_sync, "innerWidth", jsFloat(@floatCast(lt.viewport_width)));
            * = JS_SetPropertyStr(raw_ctx, global_sync, "innerHeight", jsFloat(@floatCast(lt.viewport_height)));
        }
    }

    return dom_ctx;
}
