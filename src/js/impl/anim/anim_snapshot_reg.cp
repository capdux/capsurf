// src/js/impl/anim/anim_snapshot_reg.cp
// Transition snapshot initialization, pending style checks, active animation
// sampling, @property sync, and global JS class/hook registration.

import { OwnedBytes, ManagedVec, ManagedAutoMap } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_FreeValue,
    JS_DupValue,
    JS_Call,
    JS_CallConstructor,
    JS_SetOpaque,
    JS_IsFunction,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_TAG_OBJECT,
    jsNull,
    jsUndefined,
    jsBool,
    jsFloat,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    defineMethod,
} from "../../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../../webidl_runtime.cp";
import { getAnimationClassId } from "../animations_impl.cp";
import {
    asciiLowerAlloc,
    callJsOneArg,
    callJsTwoArg,
    callJsZeroArg,
    clearPendingException,
    containsAsciiIgnoreCase,
    dupeZStr,
    emptyMutU8,
    eqlIgnoreCase,
    evaluateAnimationEasing,
    freeSlice,
    jsValToDouble,
    jsValToDupeStr,
    kfHasCallIgnoreCase,
    newJsStr,
    restoreAnimViewport,
    sameJsObj,
    setAnimViewportForEl,
    startsWithIgnoreCase,
    trimAscii,
} from "./anim_core_values.cp";
import {
    interpolateAnimValue,
} from "./anim_interp.cp";
import {
    composeAnimValue,
} from "./anim_compose.cp";
import * as AnimWebApi from "./anim_web_api.cp";
import {
    ANIM_IDX_NONE,
    CssAnimEngineState,
    addPendingElement,
    ensureAnimTargetIndex,
    getCssAnimNow,
    getElAnimStateObj,
    getEngineState,
    getGlobalEpochF64,
    getOrCreateSubState,
    getSubState,
    isAnimationRelevant,
    qjs_animate_element,
    qjs_compute_animated_styles_for_element,
    qjs_css_anim_engine_state_finalizer,
    qjs_css_anim_engine_state_gc_mark,
    qjs_css_animation_ctor,
    qjs_css_animation_get_name,
    qjs_css_transition_ctor,
    qjs_css_transition_get_prop,
    qjs_el_css_anim_state_finalizer,
    qjs_el_css_anim_state_gc_mark,
    readObjPropStr,
    removeActiveElement,
    scheduleMicrotask,
} from "./anim_web_api.cp";
import {
    KfEntry,
    collectAllElements,
    collectAllStyleNodes,
    evalCssAnimationStyles,
    evalTransitionValue,
    extractKeyframesMap,
    findKfFrames,
    freeKfMap,
    getShadowRootIfShadow,
    processFinishedTransitions,
    qjs_sync_css_transitions_and_animations,
} from "./anim_css_engine.cp";

@c fn qjs_animations_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const eng = getEngineState(ctx) ?? return JS_NewArray(ctx);

    if (!eng.snapshots_initialized) {
        initCssTransitionSnapshotsImpl(ctx, eng);
    }
    if (eng.pending_elements.items.len > 0) {
        flushPendingStyleChecksImpl(ctx, eng);
    }

    const res = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    for (anim of eng.registered_animations.items) {
        if (!isAnimationRelevant(ctx, anim)) continue;
        if (jsIsNull(root) || jsIsUndefined(root)) {
            * = JS_SetPropertyUint32(ctx, res, out_idx, JS_DupValue(ctx, anim));
            out_idx += 1;
            continue;
        }
        const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
        if (jsIsException(eff)) {
            clearPendingException(ctx);
            continue;
        }
        const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
        JS_FreeValue(ctx, eff);
        if (jsIsException(target)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, target);

        let matched = sameJsObj(root, target);
        if (!matched && root.tag == JS_TAG_OBJECT) {
            const cont_fn = unsafe { JS_GetPropertyStr(ctx, root, "contains") };
            if (JS_IsFunction(ctx, cont_fn)) {
                const c_res = callJsOneArg(ctx, cont_fn, root, target);
                if (!jsIsException(c_res)) {
                    matched = jsToBool(ctx, c_res);
                    JS_FreeValue(ctx, c_res);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, cont_fn);
        }
        if (matched) {
            * = JS_SetPropertyUint32(ctx, res, out_idx, JS_DupValue(ctx, anim));
            out_idx += 1;
        }
    }
    return res;
}

fn getOwnerDocOrGlobalDoc(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag == JS_TAG_OBJECT) {
        const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (!jsIsException(od) && od.tag == JS_TAG_OBJECT) return od;
        if (jsIsException(od)) clearPendingException(ctx) else JS_FreeValue(ctx, od);
    }
    const global = JS_GetGlobalObject(ctx);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    JS_FreeValue(ctx, global);
    return doc;
}

fn styleNodesHaveAnimOrTrans(ctx: *JSContext, styles: JSValue, len_f: f64): bool {
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    const n_u32: u32 = @intFromFloat(len_f);
    while (i < n_u32) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, styles, i);
        let found = false;
        if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
            const tv = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
            if (!jsIsException(tv) && !jsIsNull(tv) && !jsIsUndefined(tv)) {
                if (txt := jsValToDupeStr(ctx, tv, alloc)) {
                    defer freeSlice(alloc, txt);
                    if (std.mem.indexOf(u8, txt, "transition") != null ||
                        std.mem.indexOf(u8, txt, "animation") != null ||
                        std.mem.indexOf(u8, txt, "keyframes") != null)
                    {
                        found = true;
                    }
                }
            } else if (jsIsException(tv)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, tv);
        } else if (jsIsException(sn)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, sn);
        if (found) return true;
    }
    return false;
}

@tls let g_doc_anim_cache_ctx: usize = 0;

@tls let g_doc_anim_cache_doc: u64 = 0;

@tls let g_doc_anim_cache_epoch: f64 = -1.0;

@tls let g_doc_anim_cache_val: bool = false;

fn docHasAnimOrTrans(ctx: *JSContext, doc: JSValue, eng: *CssAnimEngineState, use_count_cache: bool): bool {
    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    const global_chk = JS_GetGlobalObject(ctx);
    const eff_cssom_epoch: f64 = getGlobalEpochF64(ctx, global_chk, "__capsurf_cssom_epoch") -
        getGlobalEpochF64(ctx, global_chk, "__capsurf_inlineStyleEpoch");
    JS_FreeValue(ctx, global_chk);
    if (g_doc_anim_cache_ctx == ctx_ptr && g_doc_anim_cache_doc == doc.u.uint64 &&
        g_doc_anim_cache_epoch == eff_cssom_epoch)
    {
        if (g_doc_anim_cache_val) eng.page_has_anim_or_trans = true;
        return g_doc_anim_cache_val;
    }

    const styles = collectAllStyleNodes(ctx, doc);
    if (jsIsException(styles) || styles.tag != JS_TAG_OBJECT) {
        if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
        return false;
    }
    defer JS_FreeValue(ctx, styles);

    const len_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return false;
    const n_styles: i64 = @intFromFloat(len_f);
    if (use_count_cache) {
        if (n_styles == eng.checked_style_count) {
            g_doc_anim_cache_ctx = ctx_ptr;
            g_doc_anim_cache_doc = doc.u.uint64;
            g_doc_anim_cache_epoch = eff_cssom_epoch;
            g_doc_anim_cache_val = eng.page_has_anim_or_trans;
            return eng.page_has_anim_or_trans;
        }
        eng.checked_style_count = n_styles;
    } else if (n_styles <= 0) {
        g_doc_anim_cache_ctx = ctx_ptr;
        g_doc_anim_cache_doc = doc.u.uint64;
        g_doc_anim_cache_epoch = eff_cssom_epoch;
        g_doc_anim_cache_val = false;
        return false;
    }
    const has_anim = styleNodesHaveAnimOrTrans(ctx, styles, len_f);
    if (has_anim) {
        eng.page_has_anim_or_trans = true;
    }
    g_doc_anim_cache_ctx = ctx_ptr;
    g_doc_anim_cache_doc = doc.u.uint64;
    g_doc_anim_cache_epoch = eff_cssom_epoch;
    g_doc_anim_cache_val = has_anim;
    return has_anim;
}

fn refreshPageHasAnimOrTrans(ctx: *JSContext, eng: *CssAnimEngineState): bool {
    if (eng.page_has_anim_or_trans) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return false;
    }
    defer JS_FreeValue(ctx, doc);
    return docHasAnimOrTrans(ctx, doc, eng, true);
}

fn refreshPageHasAnimOrTransForEl(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): bool {
    if (eng.page_has_anim_or_trans) return true;
    if (refreshPageHasAnimOrTrans(ctx, eng)) return true;
    if (el.tag != JS_TAG_OBJECT) return false;
    const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (jsIsException(od) || od.tag != JS_TAG_OBJECT) {
        if (jsIsException(od)) clearPendingException(ctx) else JS_FreeValue(ctx, od);
        return false;
    }
    defer JS_FreeValue(ctx, od);
    const global = JS_GetGlobalObject(ctx);
    const gdoc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    JS_FreeValue(ctx, global);
    let is_same = false;
    if (!jsIsException(gdoc) && gdoc.tag == JS_TAG_OBJECT) {
        is_same = od.u.uint64 == gdoc.u.uint64;
    }
    if (jsIsException(gdoc)) clearPendingException(ctx) else JS_FreeValue(ctx, gdoc);
    if (is_same) return false;
    return docHasAnimOrTrans(ctx, od, eng, false);
}

fn styleNodesHaveAnimOrTransDecl(ctx: *JSContext, styles: JSValue, len_f: f64): bool {
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    const n_u32: u32 = @intFromFloat(len_f);
    while (i < n_u32) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, styles, i);
        let found = false;
        if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
            const tv = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
            if (!jsIsException(tv) && !jsIsNull(tv) && !jsIsUndefined(tv)) {
                if (txt := jsValToDupeStr(ctx, tv, alloc)) {
                    defer freeSlice(alloc, txt);
                    if (containsAsciiIgnoreCase(txt, "transition") ||
                        containsAsciiIgnoreCase(txt, "animation"))
                    {
                        found = true;
                    }
                }
            } else if (jsIsException(tv)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, tv);
        } else if (jsIsException(sn)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, sn);
        if (found) return true;
    }
    return false;
}

fn docHasAnimOrTransDecl(ctx: *JSContext, doc: JSValue): bool {
    const styles = collectAllStyleNodes(ctx, doc);
    if (jsIsException(styles) || styles.tag != JS_TAG_OBJECT) {
        if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
        return false;
    }
    defer JS_FreeValue(ctx, styles);

    const len_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return false;
    return styleNodesHaveAnimOrTransDecl(ctx, styles, len_f);
}

fn elInlineStyleHasAnimOrTrans(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return false;
    const s_js = newJsStr(ctx, "style");
    const attr_v = callJsOneArg(ctx, get_attr, el, s_js);
    JS_FreeValue(ctx, s_js);
    if (jsIsException(attr_v)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, attr_v);
    if (jsIsNull(attr_v) || jsIsUndefined(attr_v)) return false;
    const alloc = std.heap.c_allocator;
    const s = jsValToDupeStr(ctx, attr_v, alloc) ?? return false;
    defer freeSlice(alloc, s);
    return containsAsciiIgnoreCase(s, "transition") || containsAsciiIgnoreCase(s, "animation");
}

fn touchGetComputedStyleLength(ctx: *JSContext, el: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return;
    const cs = callJsOneArg(ctx, gcs, global, el);
    if (jsIsException(cs)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag == JS_TAG_OBJECT) {
        const lv = unsafe { JS_GetPropertyStr(ctx, cs, "length") };
        if (jsIsException(lv)) clearPendingException(ctx) else JS_FreeValue(ctx, lv);
    }
}

fn flushPendingStyleChecksImpl(ctx: *JSContext, eng: *CssAnimEngineState) {
    eng.pending_scheduled = false;
    if (eng.pending_elements.items.len == 0) return;

    const alloc = std.heap.c_allocator;
    let list = ManagedVec<JSValue>.init(alloc);
    for (el of eng.pending_elements.items) {
        * = list.push(el) catch {};
    }
    eng.pending_elements.clearRetainingCapacity();
    defer {
        for (el of list.items) JS_FreeValue(ctx, el);
        list.deinit();
    }

    * = refreshPageHasAnimOrTrans(ctx, eng);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    for (el of list.items) {
        if (el.tag != JS_TAG_OBJECT) continue;
        const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
        let nt_f: f64 = 0.0;
        const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
        if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
        if (!is_elem) continue;

        if (!eng.page_has_anim_or_trans && eng.active_elements.items.len == 0) {
            if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) continue;
        }
        const st = getElAnimStateObj(ctx, eng, el);
        if (!eng.snapshots_initialized && (st == null || !st.?.base.has_last_style)) continue;
        if (st != null && st.?.base.has_last_style) {
            const prev_flag = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange") };
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", jsBool(true)) };
            touchGetComputedStyleLength(ctx, el);
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", prev_flag) };
        } else {
            touchGetComputedStyleLength(ctx, el);
        }
    }
}

@c fn qjs_flush_pending_style_checks(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        if (!eng.snapshots_initialized) initCssTransitionSnapshotsImpl(ctx, eng);
        if (eng.pending_elements.items.len > 0) flushPendingStyleChecksImpl(ctx, eng);
    }
    return jsUndefined();
}

@c fn qjs_notify_css_style_change(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    let nt_f: f64 = 0.0;
    const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
    if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
    if (!is_elem) return jsUndefined();

    const conn_v = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    let is_conn = true;
    if (!jsIsException(conn_v) && !jsIsUndefined(conn_v)) is_conn = jsToBool(ctx, conn_v) else if (jsIsException(conn_v)) clearPendingException(ctx);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsUndefined();

    if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) {
        if (getElAnimStateObj(ctx, eng, el) == null) return jsUndefined();
    }
    addPendingElement(ctx, eng, el);
    if (!eng.pending_scheduled) {
        eng.pending_scheduled = true;
        const cb = unsafe { JS_NewCFunction2(ctx, qjs_flush_pending_style_checks, "flushPendingStyleChecks", 0, JS_CFUNC_generic, 0) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
    }
    return jsUndefined();
}

@c fn qjs_ensure_before_change_snapshot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    if (!eng.snapshots_initialized && !elInlineStyleHasAnimOrTrans(ctx, el)) return jsUndefined();
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    let nt_f: f64 = 0.0;
    const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
    if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
    if (!is_elem) return jsUndefined();

    const conn_v = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    let is_conn = true;
    if (!jsIsException(conn_v) && !jsIsUndefined(conn_v)) is_conn = jsToBool(ctx, conn_v) else if (jsIsException(conn_v)) clearPendingException(ctx);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsUndefined();

    if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) {
        if (getElAnimStateObj(ctx, eng, el) == null) return jsUndefined();
    }
    if (st := getElAnimStateObj(ctx, eng, el)) {
        if (st.base.has_last_style) return jsUndefined();
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const prev_flag = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange") };
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", jsBool(true)) };
    touchGetComputedStyleLength(ctx, el);
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", prev_flag) };
    return jsUndefined();
}

fn initCssTransitionSnapshotsImpl(ctx: *JSContext, eng: *CssAnimEngineState) {
    eng.snapshots_initialized = true;
    if (!refreshPageHasAnimOrTrans(ctx, eng)) return;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return;
    }
    defer JS_FreeValue(ctx, doc);
    const has_sheet_decl = docHasAnimOrTransDecl(ctx, doc);
    const all_els = collectAllElements(ctx, doc);
    if (jsIsException(all_els) || all_els.tag != JS_TAG_OBJECT) {
        if (jsIsException(all_els)) clearPendingException(ctx) else JS_FreeValue(ctx, all_els);
        return;
    }
    defer JS_FreeValue(ctx, all_els);

    const len_v = unsafe { JS_GetPropertyStr(ctx, all_els, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return;

    const alloc = std.heap.c_allocator;
    const n_u32: u32 = @intFromFloat(len_f);
    let i: u32 = 0;
    while (i < n_u32) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, all_els, i);
        if (jsIsException(el) || el.tag != JS_TAG_OBJECT) {
            if (jsIsException(el)) clearPendingException(ctx) else JS_FreeValue(ctx, el);
            continue;
        }
        defer JS_FreeValue(ctx, el);
        const tag_v = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
        if (!jsIsException(tag_v) && !jsIsNull(tag_v) && !jsIsUndefined(tag_v)) {
            if (tag_s := jsValToDupeStr(ctx, tag_v, alloc)) {
                defer freeSlice(alloc, tag_s);
                if (eqlIgnoreCase(tag_s, "html") || eqlIgnoreCase(tag_s, "head") || eqlIgnoreCase(tag_s, "style") ||
                    eqlIgnoreCase(tag_s, "script") || eqlIgnoreCase(tag_s, "meta") || eqlIgnoreCase(tag_s, "title") ||
                    eqlIgnoreCase(tag_s, "link"))
                {
                    JS_FreeValue(ctx, tag_v);
                    continue;
                }
            }
        } else if (jsIsException(tag_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, tag_v);
        if (!has_sheet_decl && getElAnimStateObj(ctx, eng, el) == null && !elInlineStyleHasAnimOrTrans(ctx, el)) {
            continue;
        }
        touchGetComputedStyleLength(ctx, el);
    }
}

@c fn qjs_init_css_transition_snapshots(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        initCssTransitionSnapshotsImpl(ctx, eng);
    }
    return jsUndefined();
}

@c fn qjs_sample_active_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const eng = getEngineState(ctx) ?? return newJsStr(ctx, "");
    if (!eng.snapshots_initialized) initCssTransitionSnapshotsImpl(ctx, eng);
    if (eng.active_elements.items.len == 0) return newJsStr(ctx, "");

    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);
    let kf_map = ManagedVec<KfEntry>.init(alloc);
    let kf_doc_id: u64 = 0;
    let kf_loaded = false;
    defer freeKfMap(alloc, &kf_map);

    let lines = OwnedBytes.init(alloc);
    defer lines.deinit();

    let ei: usize = 0;
    while (ei < eng.active_elements.items.len) {
        const el = eng.active_elements.items[ei];
        const nid_v = unsafe { JS_GetPropertyStr(ctx, el, "_nid") };
        let nid_f: f64 = 0.0;
        const ok_nid = !jsIsException(nid_v) && jsValToDouble(ctx, nid_v, &nid_f) && nid_f > 0.0;
        if (jsIsException(nid_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nid_v);
        if (!ok_nid) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }

        let el_st = getElAnimStateObj(ctx, eng, el);
        if (el_st == null || (el_st.?.base.transitions.items.len == 0 && el_st.?.base.animations.items.len == 0) ) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }
        const st_opt = getOrCreateSubState(el_st.?, "");
        if (st_opt == null) {
            ei += 1;
            continue;
        }
        let st = st_opt.?;

        let decls = OwnedBytes.init(alloc);
        defer decls.deinit();

        const prev_vp = setAnimViewportForEl(ctx, el);
        defer restoreAnimViewport(prev_vp);

        for (tr of st.transitions.items) {
            if (decls.items.len > 0) * = decls.appendByte(';') catch {};
            * = decls.appendSlice(tr.prop) catch {};
            * = decls.appendByte(':') catch {};
            if (tv := evalTransitionValue(ctx, alloc, &tr, now)) {
                defer freeSlice(alloc, tv);
                * = decls.appendSlice(tv) catch {};
            } else {
                * = decls.appendSlice(tr.to_val) catch {};
            }
        }
        processFinishedTransitions(ctx, alloc, el, st, now);

        if (st.animations.items.len > 0) {
            const doc = getOwnerDocOrGlobalDoc(ctx, el);
            const cur_doc_id: u64 = if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) doc.u.uint64 else 0;
            if (!kf_loaded || cur_doc_id != kf_doc_id) {
                if (kf_loaded) freeKfMap(alloc, &kf_map);
                kf_map = ManagedVec<KfEntry>.init(alloc);
                kf_loaded = true;
                kf_doc_id = cur_doc_id;
                if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
                    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
                    if (JS_IsFunction(ctx, qsa)) {
                        const sel_js = newJsStr(ctx, "style");
                        const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
                        JS_FreeValue(ctx, sel_js);
                        if (!jsIsException(snodes)) {
                            kf_map = extractKeyframesMap(ctx, alloc, snodes);
                            JS_FreeValue(ctx, snodes);
                        } else {
                            clearPendingException(ctx);
                        }
                    }
                    JS_FreeValue(ctx, qsa);
                } else if (jsIsException(doc)) {
                    clearPendingException(ctx);
                }
            } else if (jsIsException(doc)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, doc);
            const shadow_root = getShadowRootIfShadow(ctx, el);
            defer JS_FreeValue(ctx, shadow_root);
            let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
            defer freeKfMap(alloc, &shadow_kf_map);
            if (shadow_root.tag == JS_TAG_OBJECT) {
                const sqsa = unsafe { JS_GetPropertyStr(ctx, shadow_root, "querySelectorAll") };
                if (JS_IsFunction(ctx, sqsa)) {
                    const ssel_js = newJsStr(ctx, "style");
                    const ssnodes = callJsOneArg(ctx, sqsa, shadow_root, ssel_js);
                    JS_FreeValue(ctx, ssel_js);
                    if (!jsIsException(ssnodes)) {
                        shadow_kf_map = extractKeyframesMap(ctx, alloc, ssnodes);
                        JS_FreeValue(ctx, ssnodes);
                    } else {
                        clearPendingException(ctx);
                    }
                }
                if (jsIsException(sqsa)) clearPendingException(ctx) else JS_FreeValue(ctx, sqsa);
            }
            for (ar of st.animations.items) {
                const frames_opt = findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name);
                const frames = frames_opt ?? continue;
                let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
                defer {
                    for (pv of vals.items) {
                        freeSlice(alloc, pv.prop);
                        freeSlice(alloc, pv.val);
                    }
                    vals.deinit();
                }
                for (pv of vals.items) {
                    const pvt = trimAscii(pv.val);
                    if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                    if (decls.items.len > 0) * = decls.appendByte(';') catch {};
                    * = decls.appendSlice(pv.prop) catch {};
                    * = decls.appendByte(':') catch {};
                    * = decls.appendSlice(pv.val) catch {};
                }
            }
        }

        if (decls.items.len > 0) {
            if (lines.items.len > 0) * = lines.appendByte('\n') catch {};
            const nid_i: i64 = @intFromFloat(nid_f);
            let nbuf: [32]u8 = [0; 32];
            if (ns := std.fmt.bufPrint(&nbuf, "{d}|", .{nid_i}) catch null) {
                * = lines.appendSlice(ns) catch {};
            }
            * = lines.appendSlice(decls.items) catch {};
        }
        if (ei < eng.active_elements.items.len && sameJsObj(eng.active_elements.items[ei], el) && st.transitions.items.len == 0 && st.animations.items.len == 0) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }
        ei += 1;
    }

    return newJsStr(ctx, lines.items);
}

@c fn qjs_get_css_anim_and_trans_styles(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const eng = getEngineState(ctx) ?? return jsNull();
    if (eng.state_count == 0) return jsNull();
    let el_st = getElAnimStateObj(ctx, eng, el) ?? return jsNull();
    let st = getSubState(el_st, "") ?? return jsNull();
    if (st.transitions.items.len == 0 && st.animations.items.len == 0) return jsNull();
    const out = JS_NewObject(ctx);
    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);

    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);

    for (tr of st.transitions.items) {
        if (tv := evalTransitionValue(ctx, alloc, &tr, now)) {
            defer freeSlice(alloc, tv);
            if (p_z := dupeZStr(alloc, tr.prop)) {
                defer unsafe { alloc.free(p_z); }
                * = unsafe { JS_SetPropertyStr(ctx, out, p_z.ptr, newJsStr(ctx, tv)) };
            }
        }
    }
    processFinishedTransitions(ctx, alloc, el, st, now);
    if (st.transitions.items.len == 0 && st.animations.items.len == 0) {
        removeActiveElement(ctx, eng, el);
    }

    if (st.animations.items.len > 0) {
        const doc = getOwnerDocOrGlobalDoc(ctx, el);
        let kf_map = ManagedVec<KfEntry>.init(alloc);
        if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
            const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
            if (JS_IsFunction(ctx, qsa)) {
                const sel_js = newJsStr(ctx, "style");
                const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
                JS_FreeValue(ctx, sel_js);
                if (!jsIsException(snodes)) {
                    kf_map = extractKeyframesMap(ctx, alloc, snodes);
                    JS_FreeValue(ctx, snodes);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, qsa);
        } else if (jsIsException(doc)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, doc);
        defer freeKfMap(alloc, &kf_map);

        const shadow_root = getShadowRootIfShadow(ctx, el);
        defer JS_FreeValue(ctx, shadow_root);
        let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
        defer freeKfMap(alloc, &shadow_kf_map);
        if (shadow_root.tag == JS_TAG_OBJECT) {
            const sqsa = unsafe { JS_GetPropertyStr(ctx, shadow_root, "querySelectorAll") };
            if (JS_IsFunction(ctx, sqsa)) {
                const ssel_js = newJsStr(ctx, "style");
                const ssnodes = callJsOneArg(ctx, sqsa, shadow_root, ssel_js);
                JS_FreeValue(ctx, ssel_js);
                if (!jsIsException(ssnodes)) {
                    shadow_kf_map = extractKeyframesMap(ctx, alloc, ssnodes);
                    JS_FreeValue(ctx, ssnodes);
                } else {
                    clearPendingException(ctx);
                }
            }
            if (jsIsException(sqsa)) clearPendingException(ctx) else JS_FreeValue(ctx, sqsa);
        }

        for (ar of st.animations.items) {
            const frames_opt = findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name);
            const frames = frames_opt ?? continue;
            let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
            defer {
                for (pv of vals.items) {
                    freeSlice(alloc, pv.prop);
                    freeSlice(alloc, pv.val);
                }
                vals.deinit();
            }
            for (pv of vals.items) {
                const pvt = trimAscii(pv.val);
                if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                if (k_z := dupeZStr(alloc, pv.prop)) {
                    defer unsafe { alloc.free(k_z); }
                    * = unsafe { JS_SetPropertyStr(ctx, out, k_z.ptr, newJsStr(ctx, pv.val)) };
                }
            }
        }
    }
    return out;
}

@c fn qjs_has_active_css_anim_or_trans(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const eng = getEngineState(ctx) ?? return jsBool(false);
    if (eng.active_elements.items.len > 0 || eng.pending_elements.items.len > 0) return jsBool(true);
    for (anim of eng.registered_animations.items) {
        if (isAnimationRelevant(ctx, anim)) return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_has_css_anim_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsBool(false);
    const eng = getEngineState(ctx) ?? return jsBool(false);
    const alloc = std.heap.c_allocator;

    let pseudo_s: []u8 = "";
    if (argc >= 2) {
        const pa = unsafe { argv[1] };
        if (!jsIsNull(pa) && !jsIsUndefined(pa)) {
            pseudo_s = jsValToDupeStr(ctx, pa, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, pseudo_s);

    if (el_st := getElAnimStateObj(ctx, eng, el)) {
        if (sub := getSubState(el_st, pseudo_s)) {
            if (sub.transitions.items.len > 0 || sub.animations.items.len > 0) return jsBool(true);
        }
    }
    if (eng.registered_animations.items.len == 0) return jsBool(false);
    ensureAnimTargetIndex(ctx, eng);
    const head_opt = eng.target_anim_head.get(el.u.uint64);
    if (head_opt == null || head_opt.? == ANIM_IDX_NONE) return jsBool(false);

    const want_pseudo: []u8 = if (pseudo_s.len > 0) (asciiLowerAlloc(alloc, pseudo_s) ?? emptyMutU8()) else emptyMutU8();
    defer if (pseudo_s.len > 0) freeSlice(alloc, want_pseudo);

    let cur_idx = head_opt.?;
    while (cur_idx != ANIM_IDX_NONE && cur_idx < eng.registered_animations.items.len) {
        const next_idx = eng.target_anim_next.items[cur_idx];
        const anim = eng.registered_animations.items[cur_idx];
        cur_idx = next_idx;
        if (anim.tag != JS_TAG_OBJECT) continue;
        const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
        if (jsIsException(eff)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, eff);
        if (eff.tag != JS_TAG_OBJECT) continue;
        const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
        const same_t = !jsIsException(target) && sameJsObj(target, el);
        if (jsIsException(target)) clearPendingException(ctx) else JS_FreeValue(ctx, target);
        if (!same_t) continue;
        const ps = readObjPropStr(ctx, alloc, anim, "playState") ?? emptyMutU8();
        const is_idle = std.mem.eql(u8, ps, "idle");
        freeSlice(alloc, ps);
        if (is_idle) continue;
        const ap_raw = readObjPropStr(ctx, alloc, eff, "pseudoElement") ?? emptyMutU8();
        const ap_low = asciiLowerAlloc(alloc, ap_raw) ?? emptyMutU8();
        freeSlice(alloc, ap_raw);
        const match_p = std.mem.eql(u8, ap_low, want_pseudo);
        freeSlice(alloc, ap_low);
        if (match_p) return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_eval_animation_easing_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFloat(0.0);
    const alloc = std.heap.c_allocator;
    const ea = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? emptyMutU8();
    defer freeSlice(alloc, ea);
    let t: f64 = 0.0;
    * = jsValToDouble(ctx, unsafe { argv[1] }, &t);
    return jsFloat(evaluateAnimationEasing(ea, t));
}

@c fn qjs_interpolate_anim_value_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const prop = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, prop);
    const f_val = jsValToDupeStr(ctx, unsafe { argv[1] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, f_val);
    const t_val = jsValToDupeStr(ctx, unsafe { argv[2] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, t_val);
    let p: f64 = 0.0;
    * = jsValToDouble(ctx, unsafe { argv[3] }, &p);
    let fs_px: f64 = 16.0;
    if (argc >= 5) * = jsValToDouble(ctx, unsafe { argv[4] }, &fs_px);
    const out = interpolateAnimValue(ctx, alloc, prop, f_val, t_val, p, fs_px) ?? return jsUndefined();
    defer freeSlice(alloc, out);
    return newJsStr(ctx, out);
}

@c fn qjs_compose_anim_value_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const prop = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, prop);
    const u_arg = unsafe { argv[1] };
    const k_arg = unsafe { argv[2] };
    const u_opt: ([]u8)? = if (jsIsUndefined(u_arg)) null else jsValToDupeStr(ctx, u_arg, alloc);
    defer if (s := u_opt) freeSlice(alloc, s);
    const k_opt: ([]u8)? = if (jsIsUndefined(k_arg)) null else jsValToDupeStr(ctx, k_arg, alloc);
    defer if (s := k_opt) freeSlice(alloc, s);
    const comp = jsValToDupeStr(ctx, unsafe { argv[3] }, alloc) ?? emptyMutU8();
    defer freeSlice(alloc, comp);
    const out = composeAnimValue(ctx, alloc, prop, u_opt, k_opt, comp) ?? return jsUndefined();
    defer freeSlice(alloc, out);
    return newJsStr(ctx, out);
}

fn registerCssAnimSubclass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    base_proto: JSValue,
    parent_id: u32,
    class_id: *u32,
    name_c: [*c]const u8,
    name_s: []const u8,
    ctor_fn: (@c fn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    ctor_len: i32,
): JSValue {
    if (class_id.* == 0) {
        * = JS_NewClassID(rt, class_id);
    }
    let class_def = JSClassDef{
        class_name: name_c,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &class_def);
    webidlRegisterDescriptor(class_id.*, parent_id, name_s);

    const proto = JS_NewObject(ctx);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto) && base_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, proto, base_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_s);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name_c, ctor_len, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_c, ctor, JS_PROP_C_W_E); }
    return proto;
}

fn stripAtPropQuotes(raw: []const u8): []const u8 {
    const t = trimAscii(raw);
    if (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''))) {
        return t[1 .. t.len - 1];
    }
    return t;
}

fn parseAtPropertiesFromCssText(
    ctx: *JSContext,
    css: []const u8,
    at_map: JSValue,
    set_fn: JSValue,
) {
    let i: usize = 0;
    while (i < css.len) {
        if (css[i] == '/' && i + 1 < css.len && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css.len) i += 2 else i = css.len;
            continue;
        }
        if (css[i] == '@' && startsWithIgnoreCase(css[i..], "@property")) {
            const p = i + 9;
            if (p < css.len && (css[p] == ' ' || css[p] == '\t' || css[p] == '\r' || css[p] == '\n')) {
                const open_opt = std.mem.indexOfScalarPos(u8, css, p, '{');
                if (open_opt == null) break;
                const open_idx = open_opt.?;
                const prop_name = trimAscii(css[p..open_idx]);
                let depth: usize = 1;
                let j = open_idx + 1;
                let in_sq = false;
                let in_dq = false;
                while (j < css.len && depth > 0) : (j += 1) {
                    const ch = css[j];
                    if (ch == '\\' && j + 1 < css.len) {
                        j += 1;
                        continue;
                    }
                    if (ch == '\'' && !in_dq) {
                        in_sq = !in_sq;
                    } else if (ch == '"' && !in_sq) {
                        in_dq = !in_dq;
                    } else if (!in_sq && !in_dq) {
                        if (ch == '/' && j + 1 < css.len && css[j + 1] == '*') {
                            j += 2;
                            while (j + 1 < css.len && !(css[j] == '*' && css[j + 1] == '/')) : (j += 1) {}
                            if (j + 1 < css.len) j += 1;
                            continue;
                        }
                        if (ch == '{') {
                            depth += 1;
                        } else if (ch == '}') {
                            depth -= 1;
                            if (depth == 0) break;
                        }
                    }
                }
                if (depth == 0 && std.mem.startsWith(u8, prop_name, "--") && prop_name.len > 2) {
                    const body = css[open_idx + 1 .. j];
                    let has_syntax = false;
                    let syntax_val: []const u8 = "";
                    let has_inherits = false;
                    let inherits_val = false;
                    let has_initial = false;
                    let initial_val: []const u8 = "";

                    let di: usize = 0;
                    while (di < body.len) {
                        let semi = di;
                        let d_sq = false;
                        let d_dq = false;
                        while (semi < body.len) : (semi += 1) {
                            const c = body[semi];
                            if (c == '\\' && semi + 1 < body.len) {
                                semi += 1;
                                continue;
                            }
                            if (c == '\'' && !d_dq) {
                                d_sq = !d_sq;
                            } else if (c == '"' && !d_sq) {
                                d_dq = !d_dq;
                            } else if (c == ';' && !d_sq && !d_dq) {
                                break;
                            }
                        }
                        const decl = trimAscii(body[di..semi]);
                        di = if (semi < body.len) semi + 1 else body.len;
                        if (decl.len == 0) continue;
                        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                            const dname = trimAscii(decl[0..colon]);
                            if (eqlIgnoreCase(dname, "syntax")) {
                                const unq = stripAtPropQuotes(trimAscii(decl[colon + 1 ..]));
                                if (unq.len > 0) {
                                    syntax_val = unq;
                                    has_syntax = true;
                                }
                            } else if (eqlIgnoreCase(dname, "inherits")) {
                                const dval = trimAscii(decl[colon + 1 ..]);
                                if (eqlIgnoreCase(dval, "true")) {
                                    inherits_val = true;
                                    has_inherits = true;
                                } else if (eqlIgnoreCase(dval, "false")) {
                                    inherits_val = false;
                                    has_inherits = true;
                                }
                            } else if (eqlIgnoreCase(dname, "initial-value")) {
                                initial_val = trimAscii(decl[colon + 1 ..]);
                                has_initial = true;
                            }
                        }
                    }

                    const is_univ = std.mem.eql(u8, trimAscii(syntax_val), "*");
                    const bad_random_init = has_initial &&
                        (kfHasCallIgnoreCase(initial_val, "random(") || kfHasCallIgnoreCase(initial_val, "random-item("));
                    if (has_syntax && has_inherits && (is_univ || has_initial) && !bad_random_init) {
                        const entry = JS_NewObject(ctx);
                        * = unsafe { JS_SetPropertyStr(ctx, entry, "syntax", newJsStr(ctx, syntax_val)) };
                        * = unsafe { JS_SetPropertyStr(ctx, entry, "inherits", jsBool(inherits_val)) };
                        if (has_initial) {
                            * = unsafe { JS_SetPropertyStr(ctx, entry, "initialValue", newJsStr(ctx, initial_val)) };
                        }
                        const key_js = newJsStr(ctx, prop_name);
                        const sr = callJsTwoArg(ctx, set_fn, at_map, key_js, entry);
                        if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, key_js);
                        JS_FreeValue(ctx, entry);
                    }
                }
                i = if (j < css.len) j + 1 else css.len;
                continue;
            }
        }
        i += 1;
    }
}

@c fn qjs_sync_at_properties(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let doc = if (argc >= 1) unsafe { JS_DupValue(ctx, argv[0]) } else unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, doc);

    let cur_cssom_epoch: i64 = 0;
    const ep_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_cssom_epoch") };
    if (!jsIsException(ep_v)) {
        let ep_f: f64 = 0.0;
        if (jsValToDouble(ctx, ep_v, &ep_f) && std.math.isFinite(ep_f)) {
            cur_cssom_epoch = @intFromFloat(ep_f);
        }
        JS_FreeValue(ctx, ep_v);
    } else {
        clearPendingException(ctx);
    }
    const eng_opt = getEngineState(ctx);
    if (eng := eng_opt) {
        if (eng.at_prop_sync_epoch == cur_cssom_epoch && eng.at_prop_sync_doc == doc.u.uint64) {
            return jsUndefined();
        }
    }

    const at_map = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_atProperties") };
    if (jsIsException(at_map) || at_map.tag != JS_TAG_OBJECT) {
        if (jsIsException(at_map)) clearPendingException(ctx) else JS_FreeValue(ctx, at_map);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, at_map);

    const clear_fn = unsafe { JS_GetPropertyStr(ctx, at_map, "clear") };
    if (!jsIsException(clear_fn) && JS_IsFunction(ctx, clear_fn)) {
        const cr = callJsZeroArg(ctx, clear_fn, at_map);
        if (jsIsException(cr)) clearPendingException(ctx) else JS_FreeValue(ctx, cr);
    } else if (jsIsException(clear_fn)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, clear_fn);

    const set_fn = unsafe { JS_GetPropertyStr(ctx, at_map, "set") };
    if (jsIsException(set_fn) || !JS_IsFunction(ctx, set_fn)) {
        if (jsIsException(set_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, set_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, set_fn);

    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    if (jsIsException(qsa) || !JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, qsa);

    const sel_js = newJsStr(ctx, "style");
    const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
    JS_FreeValue(ctx, sel_js);
    if (jsIsException(snodes) || snodes.tag != JS_TAG_OBJECT) {
        if (jsIsException(snodes)) clearPendingException(ctx) else JS_FreeValue(ctx, snodes);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, snodes);

    const len_v = unsafe { JS_GetPropertyStr(ctx, snodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) {
        if (ok_len) {
            if (eng := eng_opt) {
                eng.at_prop_sync_epoch = cur_cssom_epoch;
                eng.at_prop_sync_doc = doc.u.uint64;
            }
        }
        return jsUndefined();
    }

    const alloc = std.heap.c_allocator;
    const count: u32 = @intFromFloat(len_f);
    let idx: u32 = 0;
    while (idx < count) : (idx += 1) {
        const sn = JS_GetPropertyUint32(ctx, snodes, idx);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            if (css := jsValToDupeStr(ctx, txt_v, alloc)) {
                defer freeSlice(alloc, css);
                if (std.mem.indexOfScalar(u8, css, '@') != null) {
                    parseAtPropertiesFromCssText(ctx, css, at_map, set_fn);
                }
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }
    if (eng := eng_opt) {
        eng.at_prop_sync_epoch = cur_cssom_epoch;
        eng.at_prop_sync_doc = doc.u.uint64;
    }
    return jsUndefined();
}

@c fn qjs_anim_dirty_setter_wrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_set = unsafe { func_data[0] };
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const res = if (argc >= 1) callJsOneArg(ctx, orig_set, this_val, arg0) else callJsZeroArg(ctx, orig_set, this_val);
    if (jsIsException(res)) return res;
    if (eng := getEngineState(ctx)) {
        eng.target_index_dirty = true;
    }
    return res;
}

fn wrapSetterMarkAnimIndexDirty(ctx: *JSContext, global_obj: JSValue, proto: JSValue, prop_name: []const u8) {
    if (proto.tag != JS_TAG_OBJECT) return;
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
    if (jsIsException(obj_ctor)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    const def_prop = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, gopd);
    defer JS_FreeValue(ctx, def_prop);
    if (!JS_IsFunction(ctx, gopd) || !JS_IsFunction(ctx, def_prop)) return;

    const pn_js = newJsStr(ctx, prop_name);
    defer JS_FreeValue(ctx, pn_js);
    const desc = callJsTwoArg(ctx, gopd, obj_ctor, proto, pn_js);
    if (jsIsException(desc)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, desc);
    if (desc.tag != JS_TAG_OBJECT) return;

    const orig_get = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
    const orig_set = unsafe { JS_GetPropertyStr(ctx, desc, "set") };
    defer JS_FreeValue(ctx, orig_get);
    defer JS_FreeValue(ctx, orig_set);
    if (!JS_IsFunction(ctx, orig_set)) return;

    let fdata: [1]JSValue = [orig_set];
    const wrapped_set = unsafe { JS_NewCFunctionData2(ctx, qjs_anim_dirty_setter_wrapper, "set", 1, 0, 1, @ptrCast(&fdata[0])) };
    if (jsIsException(wrapped_set)) {
        clearPendingException(ctx);
        return;
    }

    const new_desc = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "get", JS_DupValue(ctx, orig_get)) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "set", wrapped_set) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "enumerable", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "configurable", jsBool(true)) };
    defer JS_FreeValue(ctx, new_desc);

    let dp_args: [3]JSValue = [proto, pn_js, new_desc];
    const dp_res = JS_Call(ctx, def_prop, obj_ctor, 3, unsafe { @ptrCast(&dp_args[0]) });
    if (jsIsException(dp_res)) clearPendingException(ctx) else JS_FreeValue(ctx, dp_res);
}

pub fn registerAnimationsCssClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Internal GC-tracked state classes
    if (AnimWebApi.g_el_css_anim_state_class_id == 0) {
        * = JS_NewClassID(rt, &AnimWebApi.g_el_css_anim_state_class_id);
    }
    let el_st_def = JSClassDef{
        class_name: "__CapsurfElCssAnimState",
        finalizer: qjs_el_css_anim_state_finalizer,
        gc_mark: qjs_el_css_anim_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, AnimWebApi.g_el_css_anim_state_class_id, &el_st_def);

    if (AnimWebApi.g_css_anim_engine_state_class_id == 0) {
        * = JS_NewClassID(rt, &AnimWebApi.g_css_anim_engine_state_class_id);
    }
    let eng_def = JSClassDef{
        class_name: "__CapsurfCssAnimEngineState",
        finalizer: qjs_css_anim_engine_state_finalizer,
        gc_mark: qjs_css_anim_engine_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, AnimWebApi.g_css_anim_engine_state_class_id, &eng_def);

    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "WeakMap") };
    let wm_val = jsNull();
    if (JS_IsFunction(ctx, wm_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(wm)) wm_val = wm else clearPendingException(ctx);
    }
    JS_FreeValue(ctx, wm_ctor);

    const alloc = std.heap.c_allocator;
    const nat_tr_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "TransitionEvent") };
    const nat_an_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "AnimationEvent") };
    if (eng_ptr := unsafe { alloc.create(CssAnimEngineState) } catch null) {
        eng_ptr.* = CssAnimEngineState{
            state_weak_map: wm_val,
            native_transition_event_ctor: nat_tr_ctor,
            native_animation_event_ctor: nat_an_ctor,
            registered_animations: ManagedVec<JSValue>.init(alloc),
            active_elements: ManagedVec<JSValue>.init(alloc),
            pending_elements: ManagedVec<JSValue>.init(alloc),
            pending_scheduled: false,
            snapshots_initialized: false,
            page_has_anim_or_trans: false,
            checked_style_count: -1,
            has_turn_now: false,
            turn_now: 0.0,
            at_prop_sync_epoch: -1,
            at_prop_sync_doc: 0,
            state_count: 0,
            has_unflagged_state: false,
            target_anim_head: ManagedAutoMap<u64, u32>.init(alloc),
            target_anim_next: ManagedVec<u32>.init(alloc),
            target_index_dirty: false,
        };
        const holder = JS_NewObjectClass(ctx, AnimWebApi.g_css_anim_engine_state_class_id);
        * = JS_SetOpaque(holder, eng_ptr);
        * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_css_anim_engine_state", holder, JS_PROP_CONFIGURABLE) };
    } else {
        JS_FreeValue(ctx, nat_tr_ctor);
        JS_FreeValue(ctx, nat_an_ctor);
        JS_FreeValue(ctx, wm_val);
    }

    // 2. Resolve Animation.prototype
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Animation") };
    let anim_proto = jsUndefined();
    if (!jsIsUndefined(anim_ctor) && !jsIsException(anim_ctor)) {
        anim_proto = unsafe { JS_GetPropertyStr(ctx, anim_ctor, "prototype") };
    } else if (jsIsException(anim_ctor)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, anim_ctor);
    defer JS_FreeValue(ctx, anim_proto);

    // 3. Register CSSTransition & CSSAnimation
    const anim_cid = getAnimationClassId();
    const tr_proto = registerCssAnimSubclass(ctx, rt, global_obj, anim_proto, anim_cid, &AnimWebApi.g_css_transition_class_id, "CSSTransition", "CSSTransition", qjs_css_transition_ctor, 3);
    webidlDefineGetterSetter(ctx, tr_proto, "transitionProperty", qjs_css_transition_get_prop, null);
    JS_FreeValue(ctx, tr_proto);

    const ca_proto = registerCssAnimSubclass(ctx, rt, global_obj, anim_proto, anim_cid, &AnimWebApi.g_css_animation_class_id, "CSSAnimation", "CSSAnimation", qjs_css_animation_ctor, 3);
    webidlDefineGetterSetter(ctx, ca_proto, "animationName", qjs_css_animation_get_name, null);
    JS_FreeValue(ctx, ca_proto);

    // Wrap Animation.prototype.effect and KeyframeEffect.prototype.target setters
    // so dynamic retargeting marks eng.target_index_dirty = true.
    wrapSetterMarkAnimIndexDirty(ctx, global_obj, anim_proto, "effect");
    const kf_ctor_w = unsafe { JS_GetPropertyStr(ctx, global_obj, "KeyframeEffect") };
    if (!jsIsUndefined(kf_ctor_w) && !jsIsException(kf_ctor_w)) {
        const kf_proto_w = unsafe { JS_GetPropertyStr(ctx, kf_ctor_w, "prototype") };
        if (!jsIsUndefined(kf_proto_w) && !jsIsException(kf_proto_w)) {
            wrapSetterMarkAnimIndexDirty(ctx, global_obj, kf_proto_w, "target");
            JS_FreeValue(ctx, kf_proto_w);
        } else if (jsIsException(kf_proto_w)) {
            clearPendingException(ctx);
        }
    } else if (jsIsException(kf_ctor_w)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, kf_ctor_w);

    // 4. Register global_obj hooks
    defineMethod(ctx, global_obj, "__capsurf_animateElement", qjs_animate_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_animationsFor", qjs_animations_for, 1);
    defineMethod(ctx, global_obj, "__capsurf_computeAnimatedStylesForElement", qjs_compute_animated_styles_for_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_getAnimatedStyles", qjs_compute_animated_styles_for_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_getCssAnimAndTransStyles", qjs_get_css_anim_and_trans_styles, 1);
    defineMethod(ctx, global_obj, "__capsurf_initCssTransitionSnapshots", qjs_init_css_transition_snapshots, 0);
    defineMethod(ctx, global_obj, "__capsurf_sample_active_animations", qjs_sample_active_animations, 0);
    defineMethod(ctx, global_obj, "__capsurf_hasActiveCssAnimOrTrans", qjs_has_active_css_anim_or_trans, 0);
    defineMethod(ctx, global_obj, "__capsurf_syncCssTransitionsAndAnimations", qjs_sync_css_transitions_and_animations, 4);
    defineMethod(ctx, global_obj, "__capsurf_syncAtProperties", qjs_sync_at_properties, 1);
    defineMethod(ctx, global_obj, "__capsurf_notifyCssStyleChange", qjs_notify_css_style_change, 1);
    defineMethod(ctx, global_obj, "__capsurf_ensureBeforeChangeSnapshot", qjs_ensure_before_change_snapshot, 1);
    defineMethod(ctx, global_obj, "__capsurf_flushPendingStyleChecks", qjs_flush_pending_style_checks, 0);
    defineMethod(ctx, global_obj, "__capsurf_hasCssAnimState", qjs_has_css_anim_state, 2);
    defineMethod(ctx, global_obj, "__capsurf_eval_animation_easing", qjs_eval_animation_easing_js, 2);
    defineMethod(ctx, global_obj, "__capsurf_interpolate_anim_value", qjs_interpolate_anim_value_js, 5);
    defineMethod(ctx, global_obj, "__capsurf_compose_anim_value", qjs_compose_anim_value_js, 4);
}
