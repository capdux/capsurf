// src/js/impl/anim/anim_web_api.cp
// GC-safe animation engine state, clock/events, CSSTransition, CSSAnimation,
// Element.animate(), and computeAnimatedStylesForElement.

import { OwnedBytes, ManagedVec, ManagedAutoMap } from "cap:col";
import { getHostMilliTimestamp } from "../../../eval/host_clock.cp";
import {
    JSRuntime,
    JSContext,
    JSGCObjectHeader,
    JSPropertyEnum,
    JSValue,
    JS_NewObject,
    JS_NewObjectClass,
    JS_IsArray,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_ToCStringLen2,
    JS_AtomToCStringLen,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_CallConstructor,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    jsNull,
    jsUndefined,
    jsBool,
    jsFloat,
    jsException,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../../qjs_engine.cp";
import {
    webidlThrowTypeError,
} from "../../webidl_runtime.cp";
import {
    asciiLowerAlloc,
    callJsOneArg,
    callJsTwoArg,
    callJsZeroArg,
    camelToKebabCase,
    clampAnimPropValue,
    clearPendingException,
    containsAsciiIgnoreCase,
    dupeStr,
    dupeZStr,
    emptyMutU8,
    endsWithIgnoreCase,
    eqlIgnoreCase,
    evaluateAnimationEasing,
    formatAnimNum,
    freeRegisteredPropInfo,
    freeSlice,
    getRegisteredAnimProp,
    jsValToDouble,
    jsValToDupeStr,
    kfHasCallIgnoreCase,
    kfResolveRandom,
    mapGetStr,
    newJsStr,
    parseF64,
    resolveVarString,
    restoreAnimViewport,
    sameJsObj,
    setAnimViewportForEl,
    trimAscii,
} from "./anim_core_values.cp";
import {
    getAnimAllowSizeKw,
    getRawComputedMapReadonly,
    getSizingUnderlyingFallback,
    interpolateAnimValue,
    isAnimSizingProp,
    isMinSizingProp,
    isRawMinSizingAuto,
    restoreAutoMinSizingInSnapshot,
    setAnimAllowSizeKw,
} from "./anim_interp.cp";
import {
    composeAnimValue,
} from "./anim_compose.cp";

@c {
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_GetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): JSValue;
}

const GPN_STRING_MASK: i32 = 1;
const GPN_ENUM_ONLY: i32 = 16;

pub let g_css_transition_class_id: u32 = 0;
pub let g_css_animation_class_id: u32 = 0;
pub let g_css_anim_engine_state_class_id: u32 = 0;
pub let g_el_css_anim_state_class_id: u32 = 0;

pub struct TransitionRecord {
    prop: []u8,
    from_val: []u8,
    to_val: []u8,
    start_time: f64,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    has_start_timer: bool,
    start_timer_id: i64,
    allow_size_kw: bool,
    anim: JSValue,
}

pub struct CssAnimRecord {
    name: []u8,
    start_time: f64,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    iterations: f64,
    direction: []u8,
    fill: []u8,
    play_state: []u8,
    css_play_state: []u8,
    finished: bool,
    anim: JSValue,
}

pub struct SubAnimState {
    has_last_style: bool,
    last_style: JSValue,
    last_initials: JSValue,
    transitions: ManagedVec<TransitionRecord>,
    animations: ManagedVec<CssAnimRecord>,
}

struct PseudoAnimState {
    pseudo: []u8,
    state: SubAnimState,
}

struct ElementCssAnimState {
    base: SubAnimState,
    pseudos: ManagedVec<PseudoAnimState>,
    in_finish_cb: bool = false,
}

pub struct CssAnimEngineState {
    state_weak_map: JSValue,
    native_transition_event_ctor: JSValue,
    native_animation_event_ctor: JSValue,
    registered_animations: ManagedVec<JSValue>,
    active_elements: ManagedVec<JSValue>,
    pending_elements: ManagedVec<JSValue>,
    pending_scheduled: bool,
    snapshots_initialized: bool,
    page_has_anim_or_trans: bool,
    checked_style_count: i64,
    has_turn_now: bool,
    turn_now: f64,
    at_prop_sync_epoch: i64,
    at_prop_sync_doc: u64,
    state_count: usize,
    has_unflagged_state: bool,
    target_anim_head: ManagedAutoMap<u64, u32>,
    target_anim_next: ManagedVec<u32>,
    target_index_dirty: bool,
}

fn subAnimStateInit(): SubAnimState {
    return SubAnimState{
        has_last_style: false,
        last_style: jsNull(),
        last_initials: jsNull(),
        transitions: ManagedVec<TransitionRecord>.init(std.heap.c_allocator),
        animations: ManagedVec<CssAnimRecord>.init(std.heap.c_allocator),
    };
}

pub fn freeTransitionRecord(rt: *JSRuntime, alloc: std.mem.Allocator, tr: *TransitionRecord) {
    JS_FreeValueRT(rt, tr.anim);
    freeSlice(alloc, tr.prop);
    freeSlice(alloc, tr.from_val);
    freeSlice(alloc, tr.to_val);
    freeSlice(alloc, tr.easing);
}

pub fn freeCssAnimRecord(rt: *JSRuntime, alloc: std.mem.Allocator, ar: *CssAnimRecord) {
    JS_FreeValueRT(rt, ar.anim);
    freeSlice(alloc, ar.name);
    freeSlice(alloc, ar.easing);
    freeSlice(alloc, ar.direction);
    freeSlice(alloc, ar.fill);
    freeSlice(alloc, ar.play_state);
    freeSlice(alloc, ar.css_play_state);
}

fn freeSubAnimState(rt: *JSRuntime, alloc: std.mem.Allocator, st: *SubAnimState) {
    JS_FreeValueRT(rt, st.last_style);
    JS_FreeValueRT(rt, st.last_initials);
    let ti: usize = 0;
    while (ti < st.transitions.items.len) : (ti += 1) {
        freeTransitionRecord(rt, alloc, &st.transitions.items[ti]);
    }
    st.transitions.deinit();
    let ai: usize = 0;
    while (ai < st.animations.items.len) : (ai += 1) {
        freeCssAnimRecord(rt, alloc, &st.animations.items[ai]);
    }
    st.animations.deinit();
}

fn markSubAnimState(rt: *JSRuntime, st: *SubAnimState, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    JS_MarkValue(rt, st.last_style, mark_func);
    JS_MarkValue(rt, st.last_initials, mark_func);
    for (tr of st.transitions.items) {
        JS_MarkValue(rt, tr.anim, mark_func);
    }
    for (ar of st.animations.items) {
        JS_MarkValue(rt, ar.anim, mark_func);
    }
}

pub @c fn qjs_el_css_anim_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_el_css_anim_state_class_id)) {
        const data = unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSubAnimState(rt, alloc, &data.base);
        let pi: usize = 0;
        while (pi < data.pseudos.items.len) : (pi += 1) {
            freeSlice(alloc, data.pseudos.items[pi].pseudo);
            freeSubAnimState(rt, alloc, &data.pseudos.items[pi].state);
        }
        data.pseudos.deinit();
        unsafe { alloc.destroy(data); }
    }
}

pub @c fn qjs_el_css_anim_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_el_css_anim_state_class_id)) {
        const data = unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
        markSubAnimState(rt, &data.base, mark_func);
        for (*ps of data.pseudos.items) {
            markSubAnimState(rt, &ps.state, mark_func);
        }
    }
}

pub @c fn qjs_css_anim_engine_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_anim_engine_state_class_id)) {
        const data = unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.state_weak_map);
        JS_FreeValueRT(rt, data.native_transition_event_ctor);
        JS_FreeValueRT(rt, data.native_animation_event_ctor);
        for (a of data.registered_animations.items) JS_FreeValueRT(rt, a);
        data.registered_animations.deinit();
        for (e of data.active_elements.items) JS_FreeValueRT(rt, e);
        data.active_elements.deinit();
        for (p of data.pending_elements.items) JS_FreeValueRT(rt, p);
        data.pending_elements.deinit();
        data.target_anim_head.deinit();
        data.target_anim_next.deinit();
        unsafe { alloc.destroy(data); }
    }
}

pub @c fn qjs_css_anim_engine_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_anim_engine_state_class_id)) {
        const data = unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.state_weak_map, mark_func);
        JS_MarkValue(rt, data.native_transition_event_ctor, mark_func);
        JS_MarkValue(rt, data.native_animation_event_ctor, mark_func);
        for (a of data.registered_animations.items) JS_MarkValue(rt, a, mark_func);
        for (e of data.active_elements.items) JS_MarkValue(rt, e, mark_func);
        for (p of data.pending_elements.items) JS_MarkValue(rt, p, mark_func);
    }
}

pub fn getEngineState(ctx: *JSContext): (*CssAnimEngineState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_css_anim_engine_state") };
    if (jsIsException(holder)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_css_anim_engine_state_class_id)) {
        return unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
    }
    return null;
}

pub const ANIM_IDX_NONE: u32 = 0xFFFF_FFFF;

fn getAnimTargetKey(ctx: *JSContext, anim: JSValue): u64 {
    if (anim.tag != JS_TAG_OBJECT) return 0;
    const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, eff);
    if (eff.tag != JS_TAG_OBJECT) return 0;
    const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
    if (jsIsException(target)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, target);
    if (target.tag != JS_TAG_OBJECT) return 0;
    return target.u.uint64;
}

pub fn ensureAnimTargetIndex(ctx: *JSContext, eng: *CssAnimEngineState) {
    if (!eng.target_index_dirty && eng.target_anim_next.items.len == eng.registered_animations.items.len) return;
    eng.target_anim_head.clearRetainingCapacity();
    eng.target_anim_next.clearRetainingCapacity();
    let i: usize = 0;
    while (i < eng.registered_animations.items.len) : (i += 1) {
        const anim = eng.registered_animations.items[i];
        const key = getAnimTargetKey(ctx, anim);
        if (key != 0) {
            const prev = eng.target_anim_head.get(key) ?? ANIM_IDX_NONE;
            * = eng.target_anim_next.push(prev) catch {};
            * = eng.target_anim_head.put(key, @intCast(i)) catch {};
        } else {
            * = eng.target_anim_next.push(ANIM_IDX_NONE) catch {};
        }
    }
    eng.target_index_dirty = false;
}

fn registerAnimInEngine(ctx: *JSContext, anim: JSValue) {
    if (anim.tag != JS_TAG_OBJECT) return;
    const eng = getEngineState(ctx) ?? return;
    for (existing of eng.registered_animations.items) {
        if (sameJsObj(existing, anim)) return;
    }
    const idx: u32 = @intCast(eng.registered_animations.items.len);
    * = eng.registered_animations.push(JS_DupValue(ctx, anim)) catch return;
    if (!eng.target_index_dirty && eng.target_anim_next.items.len == idx) {
        const key = getAnimTargetKey(ctx, anim);
        if (key != 0) {
            const prev = eng.target_anim_head.get(key) ?? ANIM_IDX_NONE;
            * = eng.target_anim_next.push(prev) catch {
                eng.target_index_dirty = true;
                return;
            };
            * = eng.target_anim_head.put(key, idx) catch {
                eng.target_index_dirty = true;
                return;
            };
        } else {
            * = eng.target_anim_next.push(ANIM_IDX_NONE) catch {
                eng.target_index_dirty = true;
                return;
            };
        }
    } else {
        eng.target_index_dirty = true;
    }
}

pub fn unregisterAnimInEngine(ctx: *JSContext, anim: JSValue) {
    const eng = getEngineState(ctx) ?? return;
    let i: usize = 0;
    while (i < eng.registered_animations.items.len) : (i += 1) {
        if (sameJsObj(eng.registered_animations.items[i], anim)) {
            if (removed := eng.registered_animations.swapRemove(i)) {
                JS_FreeValue(ctx, removed);
            }
            eng.target_index_dirty = true;
            return;
        }
    }
}

pub fn addActiveElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    for (existing of eng.active_elements.items) {
        if (sameJsObj(existing, el)) return;
    }
    * = eng.active_elements.push(JS_DupValue(ctx, el)) catch {};
}

pub fn removeActiveElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    let i: usize = 0;
    while (i < eng.active_elements.items.len) : (i += 1) {
        if (sameJsObj(eng.active_elements.items[i], el)) {
            if (removed := eng.active_elements.swapRemove(i)) {
                JS_FreeValue(ctx, removed);
            }
            return;
        }
    }
}

pub fn addPendingElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    for (existing of eng.pending_elements.items) {
        if (sameJsObj(existing, el)) return;
    }
    * = eng.pending_elements.push(JS_DupValue(ctx, el)) catch {};
}

pub fn getElAnimStateObj(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): (*ElementCssAnimState)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    if (eng.state_count == 0) return null;
    const direct_val = unsafe { JS_GetPropertyStr(ctx, el, "__capsurf_elAnimState") };
    if (!jsIsException(direct_val)) {
        defer JS_FreeValue(ctx, direct_val);
        if (direct_val.tag == JS_TAG_OBJECT) {
            if (ptr := JS_GetOpaque(direct_val, g_el_css_anim_state_class_id)) {
                return unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
            }
        }
    } else {
        clearPendingException(ctx);
    }
    if (!eng.has_unflagged_state) return null;
    if (eng.state_weak_map.tag != JS_TAG_OBJECT) return null;
    const get_fn = unsafe { JS_GetPropertyStr(ctx, eng.state_weak_map, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return null;
    const st_val = callJsOneArg(ctx, get_fn, eng.state_weak_map, el);
    if (jsIsException(st_val)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, st_val);
    if (ptr := JS_GetOpaque(st_val, g_el_css_anim_state_class_id)) {
        return unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
    }
    return null;
}

pub fn getOrCreateElAnimState(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): (*ElementCssAnimState)? {
    if (existing := getElAnimStateObj(ctx, eng, el)) return existing;
    if (el.tag != JS_TAG_OBJECT || eng.state_weak_map.tag != JS_TAG_OBJECT) return null;

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ElementCssAnimState) } catch return null;
    data.* = ElementCssAnimState{
        base: subAnimStateInit(),
        pseudos: ManagedVec<PseudoAnimState>.init(alloc),
    };

    const st_obj = JS_NewObjectClass(ctx, g_el_css_anim_state_class_id);
    if (jsIsException(st_obj)) {
        unsafe { alloc.destroy(data); }
        return null;
    }
    * = JS_SetOpaque(st_obj, data);

    const set_fn = unsafe { JS_GetPropertyStr(ctx, eng.state_weak_map, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        const res = callJsTwoArg(ctx, set_fn, eng.state_weak_map, el, st_obj);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
    eng.state_count += 1;
    const def_res = unsafe { JS_DefinePropertyValueStr(ctx, el, "__capsurf_elAnimState", JS_DupValue(ctx, st_obj), JS_PROP_CONFIGURABLE) };
    if (def_res < 0) {
        clearPendingException(ctx);
        eng.has_unflagged_state = true;
    }
    JS_FreeValue(ctx, st_obj);
    return data;
}

pub fn getSubState(el_st: *ElementCssAnimState, pseudo: []const u8): (*SubAnimState)? {
    if (pseudo.len == 0) return &el_st.base;
    let idx: usize = 0;
    while (idx < el_st.pseudos.items.len) : (idx += 1) {
        if (std.mem.eql(u8, el_st.pseudos.items[idx].pseudo, pseudo)) {
            return &el_st.pseudos.items[idx].state;
        }
    }
    return null;
}

pub fn getOrCreateSubState(el_st: *ElementCssAnimState, pseudo: []const u8): (*SubAnimState)? {
    if (pseudo.len == 0) return &el_st.base;
    if (existing := getSubState(el_st, pseudo)) return existing;
    const alloc = std.heap.c_allocator;
    const ps_copy = dupeStr(alloc, pseudo) ?? return null;
    * = el_st.pseudos.push(PseudoAnimState{
        pseudo: ps_copy,
        state: subAnimStateInit(),
    }) catch {
        freeSlice(alloc, ps_copy);
        return null;
    };
    return &el_st.pseudos.items[el_st.pseudos.items.len - 1].state;
}

fn getPerfNowMs(ctx: *JSContext): f64 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf = unsafe { JS_GetPropertyStr(ctx, global, "performance") };
    if (!jsIsException(perf) && !jsIsNull(perf) && !jsIsUndefined(perf)) {
        defer JS_FreeValue(ctx, perf);
        const now_fn = unsafe { JS_GetPropertyStr(ctx, perf, "now") };
        if (JS_IsFunction(ctx, now_fn)) {
            const res = callJsZeroArg(ctx, now_fn, perf);
            JS_FreeValue(ctx, now_fn);
            if (!jsIsException(res)) {
                defer JS_FreeValue(ctx, res);
                let d: f64 = 0.0;
                if (jsValToDouble(ctx, res, &d)) return d;
            } else {
                clearPendingException(ctx);
            }
        } else {
            JS_FreeValue(ctx, now_fn);
        }
    } else if (jsIsException(perf)) {
        clearPendingException(ctx);
    }
    return @as(f64, @floatFromInt(getHostMilliTimestamp()));
}

@c fn qjs_reset_turn_now(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        eng.has_turn_now = false;
    }
    return jsUndefined();
}

pub fn scheduleMicrotask(ctx: *JSContext, cb: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const qmt = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qmt)) {
        const res = callJsOneArg(ctx, qmt, global, cb);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, qmt);
        return;
    }
    JS_FreeValue(ctx, qmt);
    const prom = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom);
    if (prom.tag == JS_TAG_OBJECT) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, prom, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            const p_obj = callJsZeroArg(ctx, res_fn, prom);
            if (!jsIsException(p_obj)) {
                defer JS_FreeValue(ctx, p_obj);
                const then_fn = unsafe { JS_GetPropertyStr(ctx, p_obj, "then") };
                defer JS_FreeValue(ctx, then_fn);
                if (JS_IsFunction(ctx, then_fn)) {
                    const tres = callJsOneArg(ctx, then_fn, p_obj, cb);
                    if (jsIsException(tres)) clearPendingException(ctx) else JS_FreeValue(ctx, tres);
                }
            } else {
                clearPendingException(ctx);
            }
        }
    }
}

pub fn getCssAnimNow(ctx: *JSContext, eng: *CssAnimEngineState): f64 {
    if (!eng.has_turn_now) {
        eng.turn_now = getPerfNowMs(ctx);
        eng.has_turn_now = true;
        const cb = unsafe { JS_NewCFunction2(ctx, qjs_reset_turn_now, "resetTurnNow", 0, JS_CFUNC_generic, 0) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
    }
    return eng.turn_now;
}

fn bumpDomMutationEpoch(ctx: *JSContext) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_domMutationEpoch") };
    let v: f64 = 0.0;
    if (!jsIsException(cur) && !jsIsNull(cur) && !jsIsUndefined(cur)) {
        * = jsValToDouble(ctx, cur, &v);
    } else if (jsIsException(cur)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, cur);
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_domMutationEpoch", jsFloat(v + 1.0)) };
}

fn dispatchCssTrustedEvent(ctx: *JSContext, el: JSValue, ev: JSValue) {
    if (el.tag != JS_TAG_OBJECT || ev.tag != JS_TAG_OBJECT) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const disp_trusted = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
    if (JS_IsFunction(ctx, disp_trusted)) {
        const res = callJsTwoArg(ctx, disp_trusted, global, el, ev);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, disp_trusted);
        return;
    }
    JS_FreeValue(ctx, disp_trusted);

    const disp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        const res = callJsOneArg(ctx, disp, el, ev);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

pub fn fireTransitionEvent(ctx: *JSContext, el: JSValue, ev_type: []const u8, prop_name: []const u8, elapsed_sec: f64) {
    let ctor = jsUndefined();
    let free_ctor = false;
    if (eng := getEngineState(ctx)) {
        if (JS_IsFunction(ctx, eng.native_transition_event_ctor)) {
            ctor = eng.native_transition_event_ctor;
        }
    }
    if (!JS_IsFunction(ctx, ctor)) {
        const global = JS_GetGlobalObject(ctx);
        ctor = unsafe { JS_GetPropertyStr(ctx, global, "TransitionEvent") };
        JS_FreeValue(ctx, global);
        free_ctor = true;
    }
    defer if (free_ctor) JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return;

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "propertyName", newJsStr(ctx, prop_name)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "elapsedTime", jsFloat(elapsed_sec)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "pseudoElement", newJsStr(ctx, "")) };

    const type_v = newJsStr(ctx, ev_type);
    let args: [2]JSValue = [type_v, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    dispatchCssTrustedEvent(ctx, el, ev);
}

pub fn fireAnimationEvent(ctx: *JSContext, el: JSValue, ev_type: []const u8, anim_name: []const u8, elapsed_sec: f64) {
    let ctor = jsUndefined();
    let free_ctor = false;
    if (eng := getEngineState(ctx)) {
        if (JS_IsFunction(ctx, eng.native_animation_event_ctor)) {
            ctor = eng.native_animation_event_ctor;
        }
    }
    if (!JS_IsFunction(ctx, ctor)) {
        const global = JS_GetGlobalObject(ctx);
        ctor = unsafe { JS_GetPropertyStr(ctx, global, "AnimationEvent") };
        JS_FreeValue(ctx, global);
        free_ctor = true;
    }
    defer if (free_ctor) JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return;

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "animationName", newJsStr(ctx, anim_name)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "elapsedTime", jsFloat(elapsed_sec)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "pseudoElement", newJsStr(ctx, "")) };

    const type_v = newJsStr(ctx, ev_type);
    let args: [2]JSValue = [type_v, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    dispatchCssTrustedEvent(ctx, el, ev);
}

pub @c fn qjs_css_transition_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CSSTransition': Please use the 'new' operator.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) {
        return webidlThrowTypeError(ctx, "Animation constructor not available");
    }

    const eff = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const tl = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let ctor_args: [2]JSValue = [eff, tl];
    const obj = unsafe { JS_CallConstructor2(ctx, anim_ctor, new_target, 2, @ptrCast(&ctor_args[0])) };
    if (jsIsException(obj)) return jsException();

    const alloc = std.heap.c_allocator;
    let prop_s: []u8 = "";
    if (argc >= 3) {
        const tp_arg = unsafe { argv[2] };
        if (!jsIsNull(tp_arg) && !jsIsUndefined(tp_arg)) {
            prop_s = jsValToDupeStr(ctx, tp_arg, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, prop_s);

    const tp_val = newJsStr(ctx, prop_s);
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "_transitionProperty", tp_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    registerAnimInEngine(ctx, obj);
    return obj;
}

pub @c fn qjs_css_transition_get_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_transitionProperty") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return newJsStr(ctx, "");
    }
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return newJsStr(ctx, "");
    }
    return v;
}

pub @c fn qjs_css_animation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CSSAnimation': Please use the 'new' operator.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) {
        return webidlThrowTypeError(ctx, "Animation constructor not available");
    }

    const eff = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const tl = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let ctor_args: [2]JSValue = [eff, tl];
    const obj = unsafe { JS_CallConstructor2(ctx, anim_ctor, new_target, 2, @ptrCast(&ctor_args[0])) };
    if (jsIsException(obj)) return jsException();

    const alloc = std.heap.c_allocator;
    let name_s: []u8 = "";
    if (argc >= 3) {
        const an_arg = unsafe { argv[2] };
        if (!jsIsNull(an_arg) && !jsIsUndefined(an_arg)) {
            name_s = jsValToDupeStr(ctx, an_arg, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, name_s);

    const an_val = newJsStr(ctx, name_s);
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "_animationName", an_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "id", newJsStr(ctx, "")) };
    registerAnimInEngine(ctx, obj);
    return obj;
}

pub @c fn qjs_css_animation_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_animationName") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return newJsStr(ctx, "");
    }
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return newJsStr(ctx, "");
    }
    return v;
}

pub fn getDefaultDocTimeline(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
        const tl = unsafe { JS_GetPropertyStr(ctx, doc, "timeline") };
        JS_FreeValue(ctx, doc);
        if (!jsIsException(tl) && !jsIsNull(tl) && !jsIsUndefined(tl)) return tl;
        if (jsIsException(tl)) clearPendingException(ctx) else JS_FreeValue(ctx, tl);
    } else {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
    }
    const dt_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DocumentTimeline") };
    defer JS_FreeValue(ctx, dt_ctor);
    if (JS_IsFunction(ctx, dt_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const tl = unsafe { JS_CallConstructor(ctx, dt_ctor, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(tl)) return tl;
        clearPendingException(ctx);
    }
    return jsUndefined();
}

pub @c fn qjs_animate_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const kf = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const opts = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const kf_ctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyframeEffect") };
    defer JS_FreeValue(ctx, kf_ctor);
    if (!JS_IsFunction(ctx, kf_ctor)) return webidlThrowTypeError(ctx, "KeyframeEffect not available");

    let kf_args: [3]JSValue = [el, kf, opts];
    const effect = unsafe { JS_CallConstructor(ctx, kf_ctor, 3, @ptrCast(&kf_args[0])) };
    if (jsIsException(effect)) return jsException();
    defer JS_FreeValue(ctx, effect);

    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) return webidlThrowTypeError(ctx, "Animation not available");

    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);

    let anim_args: [2]JSValue = [effect, tl];
    const anim = unsafe { JS_CallConstructor(ctx, anim_ctor, 2, @ptrCast(&anim_args[0])) };
    if (jsIsException(anim)) return jsException();

    const play_fn = unsafe { JS_GetPropertyStr(ctx, anim, "play") };
    if (JS_IsFunction(ctx, play_fn)) {
        const p_res = callJsZeroArg(ctx, play_fn, anim);
        if (jsIsException(p_res)) {
            JS_FreeValue(ctx, play_fn);
            JS_FreeValue(ctx, anim);
            return jsException();
        }
        JS_FreeValue(ctx, p_res);
    }
    JS_FreeValue(ctx, play_fn);

    registerAnimInEngine(ctx, anim);
    bumpDomMutationEpoch(ctx);
    return anim;
}

pub fn isAnimationRelevant(ctx: *JSContext, anim: JSValue): bool {
    if (anim.tag != JS_TAG_OBJECT) return false;
    const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, eff);
    if (jsIsNull(eff) || jsIsUndefined(eff) || eff.tag != JS_TAG_OBJECT) return false;

    const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
    if (jsIsException(target)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, target);
    if (jsIsNull(target) || jsIsUndefined(target)) return false;

    const ps = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
    if (jsIsException(ps)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ps);

    const alloc = std.heap.c_allocator;
    const ps_s = jsValToDupeStr(ctx, ps, alloc) ?? return false;
    defer freeSlice(alloc, ps_s);

    if (std.mem.eql(u8, ps_s, "running")) {
        const ct = unsafe { JS_GetPropertyStr(ctx, anim, "currentTime") };
        if (jsIsException(ct)) clearPendingException(ctx) else JS_FreeValue(ctx, ct);
        const ps2 = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
        if (!jsIsException(ps2)) {
            defer JS_FreeValue(ctx, ps2);
            if (ps2_s := jsValToDupeStr(ctx, ps2, alloc)) {
                defer freeSlice(alloc, ps2_s);
                if (std.mem.eql(u8, ps2_s, "idle")) return false;
                if (std.mem.eql(u8, ps2_s, "finished")) {
                    const fill_v = unsafe { JS_GetPropertyStr(ctx, eff, "fill") };
                    if (jsIsException(fill_v)) {
                        clearPendingException(ctx);
                        return false;
                    }
                    defer JS_FreeValue(ctx, fill_v);
                    const fs = jsValToDupeStr(ctx, fill_v, alloc) ?? return false;
                    defer freeSlice(alloc, fs);
                    return std.mem.eql(u8, fs, "forwards") || std.mem.eql(u8, fs, "both");
                }
                return true;
            }
        } else {
            clearPendingException(ctx);
        }
    }
    if (std.mem.eql(u8, ps_s, "idle")) return false;
    if (std.mem.eql(u8, ps_s, "finished")) {
        const fill_v = unsafe { JS_GetPropertyStr(ctx, eff, "fill") };
        if (jsIsException(fill_v)) {
            clearPendingException(ctx);
            return false;
        }
        defer JS_FreeValue(ctx, fill_v);
        const fs = jsValToDupeStr(ctx, fill_v, alloc) ?? return false;
        defer freeSlice(alloc, fs);
        return std.mem.eql(u8, fs, "forwards") || std.mem.eql(u8, fs, "both");
    }
    return true;
}

fn getElFontSizePx(ctx: *JSContext, result_obj: JSValue, underlying_map: JSValue): f64 {
    const alloc = std.heap.c_allocator;
    let fs_str: ([]u8)? = null;
    if (result_obj.tag == JS_TAG_OBJECT) {
        const rv = unsafe { JS_GetPropertyStr(ctx, result_obj, "font-size") };
        if (!jsIsException(rv) && !jsIsUndefined(rv) && !jsIsNull(rv)) {
            fs_str = jsValToDupeStr(ctx, rv, alloc);
        } else if (jsIsException(rv)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, rv);
    }
    if (fs_str == null && underlying_map.tag == JS_TAG_OBJECT) {
        fs_str = mapGetStr(ctx, alloc, underlying_map, "font-size");
    }
    if (fs := fs_str) {
        defer freeSlice(alloc, fs);
        const t = trimAscii(fs);
        if (endsWithIgnoreCase(t, "px") && t.len > 2) {
            if (v := parseF64(t[0 .. t.len - 2])) return v;
        }
    }
    return 16.0;
}

@tls let g_in_parent_computed_prop: bool = false;

@tls let g_in_allow_size_kw: bool = false;

struct AllowSizeKwElCacheEntry {
    ctx_ptr: usize = 0,
    el_u64: u64 = 0,
    el_nid: i32 = 0,
    dom_epoch: f64 = -1.0,
    cssom_epoch: f64 = -1.0,
    result: bool = false,
    valid: bool = false,
}

struct AllowSizeKwSheetCacheEntry {
    ctx_ptr: usize = 0,
    doc_u64: u64 = 0,
    cssom_epoch: f64 = -1.0,
    has_isz: bool = false,
    valid: bool = false,
}

const ALLOW_SIZE_KW_EL_CACHE_CAP: usize = 64;

const ALLOW_SIZE_KW_SHEET_CACHE_CAP: usize = 8;

@tls let g_allow_size_kw_cache_inited: bool = false;

@tls let g_allow_size_kw_el_cache: [64]AllowSizeKwElCacheEntry = undefined;

@tls let g_allow_size_kw_sheet_cache: [8]AllowSizeKwSheetCacheEntry = undefined;

@tls let g_allow_size_kw_sheet_next: usize = 0;

fn ensureAllowSizeKwCaches() {
    if (g_allow_size_kw_cache_inited) return;
    let i: usize = 0;
    while (i < ALLOW_SIZE_KW_EL_CACHE_CAP) : (i += 1) {
        g_allow_size_kw_el_cache[i] = AllowSizeKwElCacheEntry{};
    }
    let j: usize = 0;
    while (j < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (j += 1) {
        g_allow_size_kw_sheet_cache[j] = AllowSizeKwSheetCacheEntry{};
    }
    g_allow_size_kw_sheet_next = 0;
    g_allow_size_kw_cache_inited = true;
}

fn jsValContainsInterpolateSize(ctx: *JSContext, v: JSValue): bool {
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len < 16) return false;
    const s = unsafe { ptr.?[0..len] };
    return containsAsciiIgnoreCase(s, "interpolate-size");
}

pub fn getGlobalEpochF64(ctx: *JSContext, global: JSValue, prop_name: [*:0]const u8): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, global, prop_name) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (jsValToDouble(ctx, v, &d)) return d;
    return 0.0;
}

fn getElementNidI32(ctx: *JSContext, el: JSValue): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, el, "_nid") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (v.tag == JS_TAG_INT && jsValToDouble(ctx, v, &d)) {
        return @as(i32, @intFromFloat(d));
    }
    return 0;
}

fn sheetObjContainsInterpolateSize(ctx: *JSContext, sheet: JSValue, allow_load: bool): bool {
    if (sheet.tag != JS_TAG_OBJECT) return false;
    const dis_v = unsafe { JS_GetPropertyStr(ctx, sheet, "disabled") };
    if (jsIsException(dis_v)) {
        clearPendingException(ctx);
    } else {
        const is_dis = jsToBool(ctx, dis_v);
        JS_FreeValue(ctx, dis_v);
        if (is_dis) return false;
    }

    const ct = unsafe { JS_GetPropertyStr(ctx, sheet, "_cascadeCssText") };
    if (jsIsException(ct)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ct);
        if (ct.tag == JS_TAG_STRING) {
            if (jsValContainsInterpolateSize(ctx, ct)) return true;
            let ct_len: usize = 0;
            const ct_ptr = JS_ToCStringLen2(ctx, &ct_len, ct, 0);
            if (ct_ptr != null) {
                JS_FreeCString(ctx, ct_ptr);
                if (ct_len > 0) return false;
            } else {
                clearPendingException(ctx);
            }
        }
    }

    if (allow_load) {
        const load_fn = unsafe { JS_GetPropertyStr(ctx, sheet, "_loadLinkSheet") };
        if (jsIsException(load_fn)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, load_fn);
            if (JS_IsFunction(ctx, load_fn)) {
                const lr = callJsZeroArg(ctx, load_fn, sheet);
                if (jsIsException(lr)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, lr);
                }
                const ct2 = unsafe { JS_GetPropertyStr(ctx, sheet, "_cascadeCssText") };
                if (jsIsException(ct2)) {
                    clearPendingException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ct2);
                    if (jsValContainsInterpolateSize(ctx, ct2)) return true;
                }
            }
        }
    }
    return false;
}

fn styleNodesMayHaveInterpolateSize(ctx: *JSContext, global: JSValue, style_nodes: JSValue): bool {
    const ua_css = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_tty_ua_css_text") };
    if (jsIsException(ua_css)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ua_css);
        if (jsValContainsInterpolateSize(ctx, ua_css)) return true;
    }

    const ext_css = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_external_css_text") };
    if (jsIsException(ext_css)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ext_css);
        if (jsValContainsInterpolateSize(ctx, ext_css)) return true;
    }

    if (style_nodes.tag != JS_TAG_OBJECT) return false;
    const len_v = unsafe { JS_GetPropertyStr(ctx, style_nodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) return false;

    const count: u32 = @as(u32, @intFromFloat(len_f));
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);

        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        } else {
            const hit_txt = jsValContainsInterpolateSize(ctx, txt_v);
            JS_FreeValue(ctx, txt_v);
            if (hit_txt) return true;
        }

        const sh1 = unsafe { JS_GetPropertyStr(ctx, sn, "_sheet") };
        if (jsIsException(sh1)) {
            clearPendingException(ctx);
        } else {
            const hit_sh1 = sheetObjContainsInterpolateSize(ctx, sh1, false);
            JS_FreeValue(ctx, sh1);
            if (hit_sh1) return true;
        }

        const sh2 = unsafe { JS_GetPropertyStr(ctx, sn, "sheet") };
        if (jsIsException(sh2)) {
            clearPendingException(ctx);
        } else {
            const hit_sh2 = sheetObjContainsInterpolateSize(ctx, sh2, true);
            JS_FreeValue(ctx, sh2);
            if (hit_sh2) return true;
        }
    }
    return false;
}

pub fn getParentComputedProp(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, prop: []const u8): ([]u8)? {
    if (g_in_parent_computed_prop) return null;
    g_in_parent_computed_prop = true;
    defer g_in_parent_computed_prop = false;

    if (el.tag != JS_TAG_OBJECT) return null;
    const p_el = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    if (jsIsException(p_el)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, p_el);
    if (p_el.tag != JS_TAG_OBJECT) return null;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;

    const cs = callJsOneArg(ctx, gcs, global, p_el);
    if (jsIsException(cs)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return null;

    const gpv = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return null;

    const p_js = newJsStr(ctx, prop);
    const pv = callJsOneArg(ctx, gpv, cs, p_js);
    JS_FreeValue(ctx, p_js);
    if (jsIsException(pv)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, pv);
    if (jsIsNull(pv) || jsIsUndefined(pv)) return null;
    const s = jsValToDupeStr(ctx, pv, alloc) ?? return null;
    const t = trimAscii(s);
    if (t.len == 0) {
        freeSlice(alloc, s);
        return null;
    }
    const out = dupeStr(alloc, t);
    freeSlice(alloc, s);
    return out;
}

fn getOwnDeclaredInterpolateSize(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global: JSValue,
    map_ctor: JSValue,
    style_nodes: JSValue,
    use_sheets: bool,
    collect_fn: JSValue,
    parse_decl_fn: JSValue,
    style_attr_key: JSValue,
    el: JSValue,
): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, map_ctor)) return null;

    let inline_attr = jsUndefined();
    let has_inline_style = false;
    if (JS_IsFunction(ctx, parse_decl_fn)) {
        const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
        if (jsIsException(get_attr)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, get_attr);
            if (JS_IsFunction(ctx, get_attr)) {
                const attr_v = callJsOneArg(ctx, get_attr, el, style_attr_key);
                if (jsIsException(attr_v)) {
                    clearPendingException(ctx);
                } else if (attr_v.tag == JS_TAG_STRING) {
                    inline_attr = attr_v;
                    has_inline_style = true;
                } else {
                    JS_FreeValue(ctx, attr_v);
                }
            }
        }
    }
    defer JS_FreeValue(ctx, inline_attr);

    if (!use_sheets) {
        if (!has_inline_style || !jsValContainsInterpolateSize(ctx, inline_attr)) return null;
    }

    let dummy: [1]JSValue = [jsUndefined()];
    const own_map = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(own_map)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, own_map);
    if (own_map.tag != JS_TAG_OBJECT) return null;

    if (use_sheets && style_nodes.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, collect_fn)) {
        const j_empty = newJsStr(ctx, "");
        defer JS_FreeValue(ctx, j_empty);
        let ce_args: [4]JSValue = [el, style_nodes, j_empty, own_map];
        const r = unsafe { JS_Call(ctx, collect_fn, global, 4, @ptrCast(&ce_args[0])) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }

    if (has_inline_style && JS_IsFunction(ctx, parse_decl_fn)) {
        let pd_args: [3]JSValue = [el, inline_attr, own_map];
        const pr = unsafe { JS_Call(ctx, parse_decl_fn, global, 3, @ptrCast(&pd_args[0])) };
        if (jsIsException(pr)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, pr);
        }
    }

    return mapGetStr(ctx, alloc, own_map, "interpolate-size");
}

pub fn resolveAllowSizeKeywords(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, style_map: JSValue): bool {
    if (g_in_allow_size_kw) return false;
    g_in_allow_size_kw = true;
    defer g_in_allow_size_kw = false;

    // Fast path: only trust "allow-keywords" from style_map.
    // A "numeric-only" value in style_map / raw computed cache may be a
    // default-filled initial value rather than an explicit declaration, so we
    // must check each element's own declarations before stopping inheritance.
    if (isz := mapGetStr(ctx, alloc, style_map, "interpolate-size")) {
        defer freeSlice(alloc, isz);
        const t = trimAscii(isz);
        if (eqlIgnoreCase(t, "allow-keywords")) return true;
    }
    if (el.tag != JS_TAG_OBJECT) return false;

    ensureAllowSizeKwCaches();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    const el_u64: u64 = el.u.uint64;
    const el_nid: i32 = getElementNidI32(ctx, el);
    const cur_dom_epoch: f64 = getGlobalEpochF64(ctx, global, "__capsurf_domMutationEpoch");
    const cur_cssom_epoch: f64 = getGlobalEpochF64(ctx, global, "__capsurf_cssom_epoch");

    // Layer 1: O(1) direct-mapped per-element cache keyed by (ctx, el, nid, domEpoch, cssomEpoch)
    const el_slot_idx: usize = @as(usize, @truncate((el_u64 >> 4) ^ @as(u64, @intCast(if (el_nid >= 0) el_nid else 0)))) & (ALLOW_SIZE_KW_EL_CACHE_CAP - 1);
    const cached_el = g_allow_size_kw_el_cache[el_slot_idx];
    if (cached_el.valid &&
        cached_el.ctx_ptr == ctx_ptr &&
        cached_el.el_u64 == el_u64 &&
        cached_el.el_nid == el_nid &&
        cached_el.dom_epoch == cur_dom_epoch &&
        cached_el.cssom_epoch == cur_cssom_epoch)
    {
        return cached_el.result;
    }

    // Layer 2: Lightweight ancestor scan for inline `interpolate-size` + main-document check
    const style_attr_key = newJsStr(ctx, "style");
    defer JS_FreeValue(ctx, style_attr_key);

    let any_inline_isz = false;
    let top_u64: u64 = el_u64;
    {
        let scan_cur = JS_DupValue(ctx, el);
        let scan_depth: usize = 0;
        while (scan_cur.tag == JS_TAG_OBJECT && scan_depth < 64) : (scan_depth += 1) {
            top_u64 = scan_cur.u.uint64;
            if (!any_inline_isz) {
                const ga = unsafe { JS_GetPropertyStr(ctx, scan_cur, "getAttribute") };
                if (jsIsException(ga)) {
                    clearPendingException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ga);
                    if (JS_IsFunction(ctx, ga)) {
                        const av = callJsOneArg(ctx, ga, scan_cur, style_attr_key);
                        if (jsIsException(av)) {
                            clearPendingException(ctx);
                        } else {
                            if (jsValContainsInterpolateSize(ctx, av)) any_inline_isz = true;
                            JS_FreeValue(ctx, av);
                        }
                    }
                }
            }
            const next = unsafe { JS_GetPropertyStr(ctx, scan_cur, "parentElement") };
            JS_FreeValue(ctx, scan_cur);
            if (jsIsException(next)) {
                clearPendingException(ctx);
                scan_cur = jsNull();
                break;
            }
            scan_cur = next;
        }
        JS_FreeValue(ctx, scan_cur);
    }

    let in_main_doc = false;
    let doc_u64: u64 = 0;
    {
        let doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (jsIsException(doc)) {
            clearPendingException(ctx);
            doc = jsNull();
        }
        if (doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, doc);
            doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
            if (jsIsException(doc)) {
                clearPendingException(ctx);
                doc = jsNull();
            }
        }
        defer JS_FreeValue(ctx, doc);
        if (doc.tag == JS_TAG_OBJECT) {
            doc_u64 = doc.u.uint64;
            const doc_el = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
            if (jsIsException(doc_el)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, doc_el);
                if (doc_el.tag == JS_TAG_OBJECT && doc_el.u.uint64 == top_u64) {
                    in_main_doc = true;
                }
            }
        }
    }

    let sheets_have_isz = false;
    let sheet_cache_hit = false;
    if (in_main_doc) {
        let si: usize = 0;
        while (si < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (si += 1) {
            const sc = g_allow_size_kw_sheet_cache[si];
            if (sc.valid && sc.ctx_ptr == ctx_ptr && sc.doc_u64 == doc_u64 && sc.cssom_epoch == cur_cssom_epoch) {
                sheets_have_isz = sc.has_isz;
                sheet_cache_hit = true;
                break;
            }
        }
    }

    let style_nodes = jsNull();
    defer JS_FreeValue(ctx, style_nodes);

    if (!sheet_cache_hit) {
        const get_sn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_getStyleNodesForElement") };
        defer JS_FreeValue(ctx, get_sn_fn);
        if (JS_IsFunction(ctx, get_sn_fn)) {
            const sn_res = callJsOneArg(ctx, get_sn_fn, global, el);
            if (jsIsException(sn_res)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, style_nodes);
                style_nodes = sn_res;
            }
        }
        sheets_have_isz = styleNodesMayHaveInterpolateSize(ctx, global, style_nodes);
        if (in_main_doc) {
            let updated = false;
            let si: usize = 0;
            while (si < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (si += 1) {
                if (g_allow_size_kw_sheet_cache[si].valid &&
                    g_allow_size_kw_sheet_cache[si].ctx_ptr == ctx_ptr &&
                    g_allow_size_kw_sheet_cache[si].doc_u64 == doc_u64)
                {
                    g_allow_size_kw_sheet_cache[si].cssom_epoch = cur_cssom_epoch;
                    g_allow_size_kw_sheet_cache[si].has_isz = sheets_have_isz;
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                const idx = g_allow_size_kw_sheet_next & (ALLOW_SIZE_KW_SHEET_CACHE_CAP - 1);
                g_allow_size_kw_sheet_next +%= 1;
                g_allow_size_kw_sheet_cache[idx] = AllowSizeKwSheetCacheEntry{
                    ctx_ptr: ctx_ptr,
                    doc_u64: doc_u64,
                    cssom_epoch: cur_cssom_epoch,
                    has_isz: sheets_have_isz,
                    valid: true,
                };
            }
        }
    }

    if (!sheets_have_isz && !any_inline_isz) {
        g_allow_size_kw_el_cache[el_slot_idx] = AllowSizeKwElCacheEntry{
            ctx_ptr: ctx_ptr,
            el_u64: el_u64,
            el_nid: el_nid,
            dom_epoch: cur_dom_epoch,
            cssom_epoch: cur_cssom_epoch,
            result: false,
            valid: true,
        };
        return false;
    }

    // Layer 3: Exact resolution (only when sheets or inline styles actually contain `interpolate-size`)
    if (sheets_have_isz && style_nodes.tag != JS_TAG_OBJECT) {
        const get_sn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_getStyleNodesForElement") };
        defer JS_FreeValue(ctx, get_sn_fn);
        if (JS_IsFunction(ctx, get_sn_fn)) {
            const sn_res = callJsOneArg(ctx, get_sn_fn, global, el);
            if (jsIsException(sn_res)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, style_nodes);
                style_nodes = sn_res;
            }
        }
    }

    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    defer JS_FreeValue(ctx, map_ctor);
    const collect_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_collectElementOwnDeclarations") };
    defer JS_FreeValue(ctx, collect_fn);
    const parse_decl_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_parseDeclarationsBlockInto") };
    defer JS_FreeValue(ctx, parse_decl_fn);

    let resolved = false;
    let cur = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        if (own_isz := getOwnDeclaredInterpolateSize(ctx, alloc, global, map_ctor, style_nodes, sheets_have_isz, collect_fn, parse_decl_fn, style_attr_key, cur)) {
            defer freeSlice(alloc, own_isz);
            const t = trimAscii(own_isz);
            if (eqlIgnoreCase(t, "allow-keywords")) {
                resolved = true;
                break;
            }
            if (eqlIgnoreCase(t, "numeric-only") || eqlIgnoreCase(t, "initial")) {
                resolved = false;
                break;
            }
            if (!eqlIgnoreCase(t, "inherit") && !eqlIgnoreCase(t, "unset") && t.len > 0) {
                const raw_map = getRawComputedMapReadonly(ctx, cur, "");
                defer JS_FreeValue(ctx, raw_map);
                if (raw_map.tag == JS_TAG_OBJECT) {
                    if (r_isz := mapGetStr(ctx, alloc, raw_map, "interpolate-size")) {
                        defer freeSlice(alloc, r_isz);
                        const rt = trimAscii(r_isz);
                        if (eqlIgnoreCase(rt, "allow-keywords")) {
                            resolved = true;
                            break;
                        }
                        if (eqlIgnoreCase(rt, "numeric-only") || eqlIgnoreCase(rt, "initial")) {
                            resolved = false;
                            break;
                        }
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            clearPendingException(ctx);
            cur = jsNull();
            break;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    g_allow_size_kw_el_cache[el_slot_idx] = AllowSizeKwElCacheEntry{
        ctx_ptr: ctx_ptr,
        el_u64: el_u64,
        el_nid: el_nid,
        dom_epoch: cur_dom_epoch,
        cssom_epoch: cur_cssom_epoch,
        result: resolved,
        valid: true,
    };
    return resolved;
}

fn formatPxStr(alloc: std.mem.Allocator, v: f64): ([]u8)? {
    const num_s = formatAnimNum(alloc, v) ?? return null;
    defer freeSlice(alloc, num_s);
    let buf = OwnedBytes.init(alloc);
    buf.appendSlice(num_s) catch {
        buf.deinit();
        return null;
    };
    buf.appendSlice("px") catch {
        buf.deinit();
        return null;
    };
    return buf.toOwnedSlice() catch null;
}

fn getElTagLower(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    const tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    if (jsIsException(tv)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, tv);
    let s = jsValToDupeStr(ctx, tv, alloc) ?? return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 32;
    }
    return s;
}

fn resolveElFontSizePxForTag(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, style_map: JSValue, tag: []const u8): f64 {
    if (style_map.tag == JS_TAG_OBJECT) {
        if (fs := mapGetStr(ctx, alloc, style_map, "font-size")) {
            defer freeSlice(alloc, fs);
            const t = trimAscii(fs);
            if (endsWithIgnoreCase(t, "px") && t.len > 2) {
                if (v := parseF64(t[0 .. t.len - 2])) return v;
            }
        }
    }
    if (el.tag == JS_TAG_OBJECT) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            const cs = callJsOneArg(ctx, gcs, global, el);
            if (jsIsException(cs)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, cs);
                if (cs.tag == JS_TAG_OBJECT) {
                    const fv = unsafe { JS_GetPropertyStr(ctx, cs, "fontSize") };
                    if (jsIsException(fv)) {
                        clearPendingException(ctx);
                    } else {
                        defer JS_FreeValue(ctx, fv);
                        if (fs := jsValToDupeStr(ctx, fv, alloc)) {
                            defer freeSlice(alloc, fs);
                            const t = trimAscii(fs);
                            if (endsWithIgnoreCase(t, "px") && t.len > 2) {
                                if (v := parseF64(t[0 .. t.len - 2])) return v;
                            }
                        }
                    }
                }
            }
        }
    }
    if (std.mem.eql(u8, tag, "h1")) return 32.0;
    if (std.mem.eql(u8, tag, "h2")) return 24.0;
    if (std.mem.eql(u8, tag, "h3")) return 18.72;
    if (std.mem.eql(u8, tag, "h4")) return 16.0;
    if (std.mem.eql(u8, tag, "h5")) return 13.28;
    if (std.mem.eql(u8, tag, "h6")) return 10.72;
    return 16.0;
}

fn resolveHtml5UaDefaultProp(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    prop: []const u8,
    style_map: JSValue,
): ([]u8)? {
    const tag = getElTagLower(ctx, alloc, el) ?? return null;
    defer freeSlice(alloc, tag);

    if (eqlIgnoreCase(prop, "font-size")) {
        if (std.mem.eql(u8, tag, "h1")) return dupeStr(alloc, "32px");
        if (std.mem.eql(u8, tag, "h2")) return dupeStr(alloc, "24px");
        if (std.mem.eql(u8, tag, "h3")) return dupeStr(alloc, "18.72px");
        if (std.mem.eql(u8, tag, "h4")) return dupeStr(alloc, "16px");
        if (std.mem.eql(u8, tag, "h5")) return dupeStr(alloc, "13.28px");
        if (std.mem.eql(u8, tag, "h6")) return dupeStr(alloc, "10.72px");
        return null;
    }

    if (eqlIgnoreCase(prop, "margin-top") || eqlIgnoreCase(prop, "margin-bottom")) {
        if (std.mem.eql(u8, tag, "body") || std.mem.eql(u8, tag, "hr")) {
            return dupeStr(alloc, "8px");
        }
        const fs_px = resolveElFontSizePxForTag(ctx, alloc, el, style_map, tag);
        if (std.mem.eql(u8, tag, "h1")) return formatPxStr(alloc, 0.67 * fs_px);
        if (std.mem.eql(u8, tag, "h2")) return formatPxStr(alloc, 0.83 * fs_px);
        if (std.mem.eql(u8, tag, "h3")) return formatPxStr(alloc, 1.0 * fs_px);
        if (std.mem.eql(u8, tag, "h4")) return formatPxStr(alloc, 1.33 * fs_px);
        if (std.mem.eql(u8, tag, "h5")) return formatPxStr(alloc, 1.67 * fs_px);
        if (std.mem.eql(u8, tag, "h6")) return formatPxStr(alloc, 2.33 * fs_px);
        if (std.mem.eql(u8, tag, "p") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") ||
            std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "figure") ||
            std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "pre"))
        {
            return formatPxStr(alloc, 1.0 * fs_px);
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "margin-left") || eqlIgnoreCase(prop, "margin-right")) {
        if (std.mem.eql(u8, tag, "body")) return dupeStr(alloc, "8px");
        if (std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "figure")) return dupeStr(alloc, "40px");
        return null;
    }

    if (eqlIgnoreCase(prop, "padding-left")) {
        if (std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "menu") || std.mem.eql(u8, tag, "dir")) {
            return dupeStr(alloc, "40px");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "border-top-width")) {
        if (std.mem.eql(u8, tag, "hr")) return dupeStr(alloc, "1px");
        return null;
    }

    if (eqlIgnoreCase(prop, "font-weight")) {
        if (std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
            std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
            std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "th"))
        {
            return dupeStr(alloc, "700");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "font-style")) {
        if (std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "var") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "address"))
        {
            return dupeStr(alloc, "italic");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "display")) {
        if (std.mem.eql(u8, tag, "head") || std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "script") ||
            std.mem.eql(u8, tag, "meta") || std.mem.eql(u8, tag, "link") || std.mem.eql(u8, tag, "title") ||
            std.mem.eql(u8, tag, "template") || std.mem.eql(u8, tag, "param") || std.mem.eql(u8, tag, "track") ||
            std.mem.eql(u8, tag, "source") || std.mem.eql(u8, tag, "noscript") || std.mem.eql(u8, tag, "datalist"))
        {
            return dupeStr(alloc, "none");
        }
        if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "b") ||
            std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "data") || std.mem.eql(u8, tag, "dfn") ||
            std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
            std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "s") ||
            std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
            std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
            std.mem.eql(u8, tag, "time") || std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "var") ||
            std.mem.eql(u8, tag, "wbr") || std.mem.eql(u8, tag, "label"))
        {
            return dupeStr(alloc, "inline");
        }
        if (std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "video") ||
            std.mem.eql(u8, tag, "audio") || std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "iframe") ||
            std.mem.eql(u8, tag, "embed") || std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "progress") ||
            std.mem.eql(u8, tag, "meter"))
        {
            return dupeStr(alloc, "inline-block");
        }
        if (std.mem.eql(u8, tag, "table")) return dupeStr(alloc, "table");
        if (std.mem.eql(u8, tag, "thead")) return dupeStr(alloc, "table-header-group");
        if (std.mem.eql(u8, tag, "tbody")) return dupeStr(alloc, "table-row-group");
        if (std.mem.eql(u8, tag, "tfoot")) return dupeStr(alloc, "table-footer-group");
        if (std.mem.eql(u8, tag, "tr")) return dupeStr(alloc, "table-row");
        if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) return dupeStr(alloc, "table-cell");
        if (std.mem.eql(u8, tag, "caption")) return dupeStr(alloc, "table-caption");
        if (std.mem.eql(u8, tag, "col")) return dupeStr(alloc, "table-column");
        if (std.mem.eql(u8, tag, "colgroup")) return dupeStr(alloc, "table-column-group");
        return dupeStr(alloc, "block");
    }

    return null;
}

pub fn resolveUaPropValue(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, prop: []const u8, style_map: JSValue): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ua_css_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_tty_ua_css_text") };
    defer JS_FreeValue(ctx, ua_css_val);
    if (ua_css_val.tag == JS_TAG_STRING) {
        const parse_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_parseCssRulesInto") };
        defer JS_FreeValue(ctx, parse_fn);
        const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
        defer JS_FreeValue(ctx, map_ctor);
        if (JS_IsFunction(ctx, parse_fn) && JS_IsFunction(ctx, map_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const ua_map = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(ua_map)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, ua_map);
                const j_pseudo = newJsStr(ctx, "");
                defer JS_FreeValue(ctx, j_pseudo);
                let args: [4]JSValue = [el, ua_css_val, ua_map, j_pseudo];
                const r = unsafe { JS_Call(ctx, parse_fn, global, 4, @ptrCast(&args[0])) };
                if (jsIsException(r)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, r);

                if (val := mapGetStr(ctx, alloc, ua_map, prop)) {
                    const t = trimAscii(val);
                    if (t.len > 0 && !eqlIgnoreCase(t, "unset") && !eqlIgnoreCase(t, "revert")) {
                        if (eqlIgnoreCase(t, "inherit")) {
                            freeSlice(alloc, val);
                            return getParentComputedProp(ctx, alloc, el, prop);
                        }
                        return val;
                    }
                    freeSlice(alloc, val);
                }
            }
        }
    }

    return resolveHtml5UaDefaultProp(ctx, alloc, el, prop, style_map);
}

fn resolveWideAndVars(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    kebab: []const u8,
    raw_val: []const u8,
    u_opt: ([]const u8)?,
    result_obj: JSValue,
    underlying_map: JSValue,
): ([]u8)? {
    let r = resolveVarString(ctx, alloc, raw_val, result_obj, underlying_map, 0) ?? return null;
    if (kfHasCallIgnoreCase(r, "random(") && !kfHasCallIgnoreCase(r, "var(") && !kfHasCallIgnoreCase(r, "env(")) {
        if (rr := kfResolveRandom(alloc, kebab, r)) {
            freeSlice(alloc, r);
            r = rr;
        }
    }
    if (!std.mem.startsWith(u8, kebab, "--")) {
        const tr = trimAscii(r);
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "clip-path")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "none");
        }
        if (eqlIgnoreCase(tr, "inherit") && std.mem.eql(u8, kebab, "clip-path")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "none");
        }
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "mask-border-outset")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "0");
        }
        if (eqlIgnoreCase(tr, "inherit") && std.mem.eql(u8, kebab, "mask-border-outset")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "0");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "clip-rule")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "nonzero");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "clip-rule")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "nonzero");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "color-scheme")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "normal");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "color-scheme")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "normal");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "forced-color-adjust")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "auto");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "forced-color-adjust")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "auto");
        }
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && isAnimSizingProp(kebab)) {
            freeSlice(alloc, r);
            return dupeStr(alloc, if (std.mem.startsWith(u8, kebab, "max-")) "none" else "auto");
        }
        if (eqlIgnoreCase(tr, "inherit") && isAnimSizingProp(kebab)) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, if (std.mem.startsWith(u8, kebab, "max-")) "none" else "auto");
        }
        if (eqlIgnoreCase(tr, "revert")) {
            if (ua_v := resolveUaPropValue(ctx, alloc, el, kebab, underlying_map)) {
                freeSlice(alloc, r);
                return ua_v;
            }
        }
        return r;
    }
    const t = trimAscii(r);
    if (eqlIgnoreCase(t, "initial")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            if (info.has_initial) {
                freeSlice(alloc, r);
                return dupeStr(alloc, info.initial_value);
            }
        }
    } else if (eqlIgnoreCase(t, "inherit") || eqlIgnoreCase(t, "unset")) {
        if (eqlIgnoreCase(t, "unset")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                if (!info.inherits && info.has_initial) {
                    freeSlice(alloc, r);
                    return dupeStr(alloc, info.initial_value);
                }
            }
        }
        if (pv := getParentComputedProp(ctx, alloc, el, kebab)) {
            freeSlice(alloc, r);
            return pv;
        }
        if (u := u_opt) {
            freeSlice(alloc, r);
            return dupeStr(alloc, u);
        }
    } else if (eqlIgnoreCase(t, "currentcolor")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            if (std.mem.indexOf(u8, info.syntax, "<color>") != null) {
                let c_opt: ([]u8)? = null;
                if (result_obj.tag == JS_TAG_OBJECT) {
                    const rv = unsafe { JS_GetPropertyStr(ctx, result_obj, "color") };
                    if (!jsIsException(rv) && !jsIsUndefined(rv) && !jsIsNull(rv)) {
                        c_opt = jsValToDupeStr(ctx, rv, alloc);
                    } else if (jsIsException(rv)) {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, rv);
                }
                if (c_opt == null && underlying_map.tag == JS_TAG_OBJECT) {
                    c_opt = mapGetStr(ctx, alloc, underlying_map, "color");
                }
                if (cv := c_opt) {
                    if (!eqlIgnoreCase(trimAscii(cv), "currentcolor")) {
                        freeSlice(alloc, r);
                        return cv;
                    }
                    freeSlice(alloc, cv);
                }
                if (pc := getParentComputedProp(ctx, alloc, el, "color")) {
                    freeSlice(alloc, r);
                    return pc;
                }
                freeSlice(alloc, r);
                return dupeStr(alloc, "rgb(0, 0, 0)");
            }
        }
    }
    return r;
}

pub fn readObjPropStr(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, prop: []const u8): ([]u8)? {
    if (obj.tag != JS_TAG_OBJECT) return null;
    const prop_z = dupeZStr(alloc, prop) ?? return null;
    defer unsafe { alloc.free(prop_z); }
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop_z.ptr) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    return jsValToDupeStr(ctx, v, alloc);
}

fn isMetaKeyframeProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "offset") || std.mem.eql(u8, k, "easing") || std.mem.eql(u8, k, "composite");
}

fn setAnimatedStyleProp(ctx: *JSContext, alloc: std.mem.Allocator, result: JSValue, kebab: []const u8, val: []const u8) {
    if (std.mem.eql(u8, kebab, "mask")) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const exp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_expandShorthand") };
        if (JS_IsFunction(ctx, exp_fn)) {
            const k_js = newJsStr(ctx, kebab);
            const v_js = newJsStr(ctx, val);
            const exp = callJsTwoArg(ctx, exp_fn, global, k_js, v_js);
            JS_FreeValue(ctx, k_js);
            JS_FreeValue(ctx, v_js);
            if (!jsIsException(exp)) {
                defer JS_FreeValue(ctx, exp);
                if (JS_IsArray(exp)) {
                    const len_v = unsafe { JS_GetPropertyStr(ctx, exp, "length") };
                    let len_f: f64 = 0.0;
                    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
                    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
                    if (ok_len && len_f > 0.0) {
                        const n: u32 = @intFromFloat(len_f);
                        let i: u32 = 0;
                        while (i < n) : (i += 1) {
                            const pair = JS_GetPropertyUint32(ctx, exp, i);
                            if (!jsIsException(pair) && JS_IsArray(pair)) {
                                const p0 = JS_GetPropertyUint32(ctx, pair, 0);
                                const p1 = JS_GetPropertyUint32(ctx, pair, 1);
                                if (s0 := jsValToDupeStr(ctx, p0, alloc)) {
                                    if (s1 := jsValToDupeStr(ctx, p1, alloc)) {
                                        if (kz := dupeZStr(alloc, s0)) {
                                            defer unsafe { alloc.free(kz); }
                                            * = unsafe { JS_SetPropertyStr(ctx, result, kz.ptr, newJsStr(ctx, s1)) };
                                        }
                                        freeSlice(alloc, s1);
                                    }
                                    freeSlice(alloc, s0);
                                }
                                JS_FreeValue(ctx, p0);
                                JS_FreeValue(ctx, p1);
                            } else if (jsIsException(pair)) {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, pair);
                        }
                        JS_FreeValue(ctx, exp_fn);
                        return;
                    }
                }
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, exp_fn);
    }
    if (k_z := dupeZStr(alloc, kebab)) {
        defer unsafe { alloc.free(k_z); }
        * = unsafe { JS_SetPropertyStr(ctx, result, k_z.ptr, newJsStr(ctx, val)) };
    }
}

pub @c fn qjs_compute_animated_styles_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const eng = getEngineState(ctx) ?? return jsNull();
    if (eng.registered_animations.items.len == 0) return jsNull();
    ensureAnimTargetIndex(ctx, eng);
    const head_opt = eng.target_anim_head.get(el.u.uint64);
    if (head_opt == null || head_opt.? == ANIM_IDX_NONE) return jsNull();

    const pseudo_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const underlying_map = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const alloc = std.heap.c_allocator;

    let want_pseudo: []u8 = "";
    if (!jsIsNull(pseudo_arg) && !jsIsUndefined(pseudo_arg)) {
        const ps_raw = jsValToDupeStr(ctx, pseudo_arg, alloc) ?? emptyMutU8();
        want_pseudo = asciiLowerAlloc(alloc, ps_raw) ?? emptyMutU8();
        freeSlice(alloc, ps_raw);
    }
    defer freeSlice(alloc, want_pseudo);

    let matching = ManagedVec<JSValue>.init(alloc);
    defer matching.deinit();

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
        if (jsIsException(target)) {
            clearPendingException(ctx);
            continue;
        }
        const same_t = sameJsObj(target, el);
        JS_FreeValue(ctx, target);
        if (!same_t) continue;

        // Skip CSS transitions & CSS animations (handled by syncCssTransitionsAndAnimations)
        const tp = unsafe { JS_GetPropertyStr(ctx, anim, "_transitionProperty") };
        const has_tp = !jsIsException(tp) && jsToBool(ctx, tp);
        if (jsIsException(tp)) clearPendingException(ctx) else JS_FreeValue(ctx, tp);
        if (has_tp) continue;

        const an = unsafe { JS_GetPropertyStr(ctx, anim, "_animationName") };
        const has_an = !jsIsException(an) && jsToBool(ctx, an);
        if (jsIsException(an)) clearPendingException(ctx) else JS_FreeValue(ctx, an);
        if (has_an) continue;

        const ap_v = unsafe { JS_GetPropertyStr(ctx, eff, "pseudoElement") };
        let anim_pseudo: []u8 = "";
        if (!jsIsException(ap_v) && !jsIsNull(ap_v) && !jsIsUndefined(ap_v)) {
            const ap_raw = jsValToDupeStr(ctx, ap_v, alloc) ?? emptyMutU8();
            anim_pseudo = asciiLowerAlloc(alloc, ap_raw) ?? emptyMutU8();
            freeSlice(alloc, ap_raw);
        } else if (jsIsException(ap_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, ap_v);
        const pseudo_ok = std.mem.eql(u8, anim_pseudo, want_pseudo);
        freeSlice(alloc, anim_pseudo);
        if (!pseudo_ok) continue;

        const ps_v = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
        let is_idle = true;
        if (!jsIsException(ps_v)) {
            if (ps_s := jsValToDupeStr(ctx, ps_v, alloc)) {
                is_idle = std.mem.eql(u8, ps_s, "idle");
                freeSlice(alloc, ps_s);
            }
        } else {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, ps_v);
        if (is_idle) continue;

        * = matching.push(anim) catch {};
    }

    if (matching.items.len == 0) return jsNull();
    if (matching.items.len > 1) {
        let li: usize = 0;
        let ri: usize = matching.items.len - 1;
        while (li < ri) {
            const tmp = matching.items[li];
            matching.items[li] = matching.items[ri];
            matching.items[ri] = tmp;
            li += 1;
            ri -= 1;
        }
    }

    const result = JS_NewObject(ctx);
    const prev_allow_kw = getAnimAllowSizeKw();
    defer setAnimAllowSizeKw(prev_allow_kw);
    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);
    if (underlying_map.tag == JS_TAG_OBJECT) {
        restoreAutoMinSizingInSnapshot(ctx, alloc, el, want_pseudo, underlying_map);
    }
    setAnimAllowSizeKw(resolveAllowSizeKeywords(ctx, alloc, el, underlying_map));

    let cached_raw_map = jsNull();
    let tried_raw_map = false;
    defer if (cached_raw_map.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, cached_raw_map);

    const pass_count: usize = if (matching.items.len > 1) 2 else 1;
    let pass_idx: usize = 0;
    while (pass_idx < pass_count) : (pass_idx += 1) {
        for (anim of matching.items) {
            const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
            if (jsIsException(eff)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, eff);

            let frames = unsafe { JS_GetPropertyStr(ctx, eff, "keyframes") };
            if (jsIsException(frames) || jsIsUndefined(frames) || jsIsNull(frames)) {
                if (jsIsException(frames)) clearPendingException(ctx) else JS_FreeValue(ctx, frames);
                const gk_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getKeyframes") };
                if (JS_IsFunction(ctx, gk_fn)) {
                    frames = callJsZeroArg(ctx, gk_fn, eff);
                } else {
                    frames = jsUndefined();
                }
                JS_FreeValue(ctx, gk_fn);
            }
            if (jsIsException(frames)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, frames);
            if (!JS_IsArray(frames)) continue;

            const len_v = unsafe { JS_GetPropertyStr(ctx, frames, "length") };
            let f_len_f: f64 = 0.0;
            const has_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &f_len_f);
            if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
            if (!has_len || f_len_f <= 0.0) continue;
            const f_len: usize = @intFromFloat(f_len_f);

            const gct_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getComputedTiming") };
            if (!JS_IsFunction(ctx, gct_fn)) {
                JS_FreeValue(ctx, gct_fn);
                continue;
            }
            const timing = callJsZeroArg(ctx, gct_fn, eff);
            JS_FreeValue(ctx, gct_fn);
            if (jsIsException(timing)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, timing);

            const prog_v = unsafe { JS_GetPropertyStr(ctx, timing, "progress") };
            let effect_progress: f64 = 0.0;
            let has_prog = false;
            if (!jsIsException(prog_v) && !jsIsNull(prog_v) && !jsIsUndefined(prog_v)) {
                has_prog = jsValToDouble(ctx, prog_v, &effect_progress);
            } else if (jsIsException(prog_v)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, prog_v);
            if (!has_prog) continue;

            const eff_comp = readObjPropStr(ctx, alloc, eff, "composite") ?? dupeStr(alloc, "replace") ?? emptyMutU8();
            defer freeSlice(alloc, eff_comp);
            const eff_iter_comp = readObjPropStr(ctx, alloc, eff, "iterationComposite") ?? dupeStr(alloc, "replace") ?? emptyMutU8();
            defer freeSlice(alloc, eff_iter_comp);

            let iter_accum_count: usize = 0;
            if (std.mem.eql(u8, eff_iter_comp, "accumulate")) {
                const ci_v = unsafe { JS_GetPropertyStr(ctx, timing, "currentIteration") };
                let ci_f: f64 = 0.0;
                if (!jsIsException(ci_v) && jsValToDouble(ctx, ci_v, &ci_f) && ci_f > 0.0) {
                    iter_accum_count = @intFromFloat(@floor(ci_f));
                } else if (jsIsException(ci_v)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, ci_v);
            }

            if (f_len == 1) {
                const f0 = JS_GetPropertyUint32(ctx, frames, 0);
                if (jsIsException(f0) || f0.tag != JS_TAG_OBJECT) {
                    if (jsIsException(f0)) clearPendingException(ctx) else JS_FreeValue(ctx, f0);
                    continue;
                }
                defer JS_FreeValue(ctx, f0);
                const f0_easing = readObjPropStr(ctx, alloc, f0, "easing") ?? dupeStr(alloc, "linear") ?? emptyMutU8();
                defer freeSlice(alloc, f0_easing);
                const eased_single = evaluateAnimationEasing(f0_easing, effect_progress);
                const f0_comp = readObjPropStr(ctx, alloc, f0, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
                defer freeSlice(alloc, f0_comp);

                const off_v = unsafe { JS_GetPropertyStr(ctx, f0, "offset") };
                let off_opt: f64? = null;
                if (!jsIsException(off_v) && !jsIsNull(off_v) && !jsIsUndefined(off_v)) {
                    let od: f64 = 0.0;
                    if (jsValToDouble(ctx, off_v, &od)) off_opt = od;
                } else if (jsIsException(off_v)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, off_v);

                let ptab: [*]JSPropertyEnum!? = null;
                let plen: u32 = 0;
                if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, f0, GPN_STRING_MASK | GPN_ENUM_ONLY) == 0) {
                    defer JS_FreePropertyEnum(ctx, ptab, plen);
                    let pi: u32 = 0;
                    while (pi < plen) : (pi += 1) {
                        const atom = unsafe { ptab.?[pi].atom };
                        let pn_len: usize = 0;
                        const c_name = JS_AtomToCStringLen(ctx, &pn_len, atom);
                        if (c_name == null) continue;
                        defer JS_FreeCString(ctx, c_name);
                        const prop_name = unsafe { c_name.?[0..pn_len] };
                        if (isMetaKeyframeProp(prop_name)) continue;

                        const kebab = camelToKebabCase(alloc, prop_name) ?? continue;
                        defer freeSlice(alloc, kebab);
                        if (std.mem.eql(u8, kebab, "interpolate-size")) continue;

                        let u_opt: ([]u8)? = mapGetStr(ctx, alloc, underlying_map, kebab);
                        if (u_opt == null && std.mem.startsWith(u8, kebab, "--")) {
                            if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                                let info = reg_info;
                                defer freeRegisteredPropInfo(alloc, &info);
                                if (info.has_initial) u_opt = dupeStr(alloc, info.initial_value);
                            }
                        } else if (u_opt == null) {
                            u_opt = getSizingUnderlyingFallback(ctx, alloc, underlying_map, kebab);
                        } else if (isMinSizingProp(kebab) && eqlIgnoreCase(trimAscii(u_opt.?), "0px")) {
                            if (!tried_raw_map) {
                                tried_raw_map = true;
                                cached_raw_map = getRawComputedMapReadonly(ctx, el, want_pseudo);
                            }
                            if (cached_raw_map.tag == JS_TAG_OBJECT && isRawMinSizingAuto(ctx, alloc, cached_raw_map, underlying_map, kebab)) {
                                freeSlice(alloc, u_opt.?);
                                u_opt = dupeStr(alloc, "auto");
                            }
                        }
                        defer if (u_s := u_opt) freeSlice(alloc, u_s);

                        const fv = JS_GetProperty(ctx, f0, atom);
                        if (jsIsException(fv)) {
                            clearPendingException(ctx);
                            continue;
                        }
                        const fv_s = jsValToDupeStr(ctx, fv, alloc);
                        JS_FreeValue(ctx, fv);
                        if (fv_s == null) continue;
                        defer freeSlice(alloc, fv_s.?);

                        const res_fv = resolveWideAndVars(ctx, alloc, el, kebab, fv_s.?, u_opt, result, underlying_map) ?? continue;
                        defer freeSlice(alloc, res_fv);

                        const target_val = composeAnimValue(ctx, alloc, kebab, u_opt, res_fv, f0_comp) ?? continue;
                        defer freeSlice(alloc, target_val);

                        let out_val: []u8 = "";
                        if (u_opt != null) {
                            const fs_px = getElFontSizePx(ctx, result, underlying_map);
                            if (off_opt == null || off_opt.? >= 1.0) {
                                out_val = interpolateAnimValue(ctx, alloc, kebab, u_opt.?, target_val, eased_single, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                            } else if (off_opt.? <= 0.0) {
                                out_val = interpolateAnimValue(ctx, alloc, kebab, target_val, u_opt.?, eased_single, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                            } else {
                                const mid = off_opt.?;
                                if (eased_single <= mid) {
                                    out_val = interpolateAnimValue(ctx, alloc, kebab, u_opt.?, target_val, eased_single / mid, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                                } else {
                                    out_val = interpolateAnimValue(ctx, alloc, kebab, target_val, u_opt.?, (eased_single - mid) / (1.0 - mid), fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                                }
                            }
                        } else {
                            out_val = dupeStr(alloc, target_val) ?? emptyMutU8();
                        }
                        let ai: usize = 0;
                        while (ai < iter_accum_count) : (ai += 1) {
                            const next_out = composeAnimValue(ctx, alloc, kebab, out_val, target_val, "accumulate") ?? break;
                            freeSlice(alloc, out_val);
                            out_val = next_out;
                        }
                        const clamped = clampAnimPropValue(alloc, kebab, out_val) ?? out_val;
                        if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(out_val.ptr) }) freeSlice(alloc, out_val);
                        setAnimatedStyleProp(ctx, alloc, result, kebab, clamped);
                        freeSlice(alloc, clamped);
                    }
                }
                continue;
            }

            // Multi-keyframe
            let offsets = unsafe { alloc.alloc(f64?, f_len) } catch continue;
            defer unsafe { alloc.free(offsets); }
            let fi: usize = 0;
            while (fi < f_len) : (fi += 1) {
                offsets[fi] = null;
                const fr = JS_GetPropertyUint32(ctx, frames, @intCast(fi));
                if (!jsIsException(fr) && fr.tag == JS_TAG_OBJECT) {
                    const ov = unsafe { JS_GetPropertyStr(ctx, fr, "offset") };
                    if (!jsIsException(ov) && !jsIsNull(ov) && !jsIsUndefined(ov)) {
                        let od: f64 = 0.0;
                        if (jsValToDouble(ctx, ov, &od)) offsets[fi] = od;
                    } else if (jsIsException(ov)) {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, ov);
                } else if (jsIsException(fr)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, fr);
            }
            if (offsets[0] == null) offsets[0] = 0.0;
            if (offsets[f_len - 1] == null) offsets[f_len - 1] = 1.0;
            let last_known: usize = 0;
            fi = 1;
            while (fi < f_len) : (fi += 1) {
                if (offsets[fi] != null) {
                    const gap = fi - last_known;
                    if (gap > 1) {
                        const start_off = offsets[last_known].?;
                        const end_off = offsets[fi].?;
                        let gj: usize = 1;
                        while (gj < gap) : (gj += 1) {
                            offsets[last_known + gj] = start_off + (end_off - start_off) * (@as(f64, @floatFromInt(gj)) / @as(f64, @floatFromInt(gap)));
                        }
                    }
                    last_known = fi;
                }
            }

            let seg_idx: usize = 0;
            fi = 0;
            while (fi < f_len - 1) : (fi += 1) {
                if (effect_progress >= offsets[fi].? && effect_progress <= offsets[fi + 1].?) {
                    seg_idx = fi;
                    break;
                }
                if (effect_progress > offsets[fi + 1].?) seg_idx = fi;
            }
            const f0 = JS_GetPropertyUint32(ctx, frames, @intCast(seg_idx));
            const f1 = if (seg_idx + 1 < f_len) JS_GetPropertyUint32(ctx, frames, @intCast(seg_idx + 1)) else JS_DupValue(ctx, f0);
            defer JS_FreeValue(ctx, f0);
            defer JS_FreeValue(ctx, f1);

            const span = offsets[seg_idx + 1].? - offsets[seg_idx].?;
            const seg_t = if (span > 0.0) (effect_progress - offsets[seg_idx].?) / span else 1.0;
            const f0_easing = readObjPropStr(ctx, alloc, f0, "easing") ?? dupeStr(alloc, "linear") ?? emptyMutU8();
            defer freeSlice(alloc, f0_easing);
            const eased_p = evaluateAnimationEasing(f0_easing, seg_t);

            const f0_comp = readObjPropStr(ctx, alloc, f0, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, f0_comp);
            const f1_comp = readObjPropStr(ctx, alloc, f1, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, f1_comp);

            // Collect unique property names from f0 and f1
            let prop_names = ManagedVec<[]u8>.init(alloc);
            defer {
                for (pn of prop_names.items) freeSlice(alloc, pn);
                prop_names.deinit();
            }
            let pair_idx: usize = 0;
            while (pair_idx < 2) : (pair_idx += 1) {
                const fr = if (pair_idx == 0) f0 else f1;
                if (fr.tag != JS_TAG_OBJECT) continue;
                let ptab: [*]JSPropertyEnum!? = null;
                let plen: u32 = 0;
                if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, fr, GPN_STRING_MASK | GPN_ENUM_ONLY) == 0) {
                    defer JS_FreePropertyEnum(ctx, ptab, plen);
                    let pi: u32 = 0;
                    while (pi < plen) : (pi += 1) {
                        const atom = unsafe { ptab.?[pi].atom };
                        let pn_len: usize = 0;
                        const c_name = JS_AtomToCStringLen(ctx, &pn_len, atom);
                        if (c_name == null) continue;
                        defer JS_FreeCString(ctx, c_name);
                        const pn = unsafe { c_name.?[0..pn_len] };
                        if (isMetaKeyframeProp(pn)) continue;
                        let dup = false;
                        for (ex of prop_names.items) {
                            if (std.mem.eql(u8, ex, pn)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup) {
                            if (pcopy := dupeStr(alloc, pn)) {
                                * = prop_names.push(pcopy) catch freeSlice(alloc, pcopy);
                            }
                        }
                    }
                }
            }

            const last_f = JS_GetPropertyUint32(ctx, frames, @intCast(f_len - 1));
            defer JS_FreeValue(ctx, last_f);
            const last_comp = readObjPropStr(ctx, alloc, last_f, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, last_comp);

            for (prop of prop_names.items) {
                const kebab = camelToKebabCase(alloc, prop) ?? continue;
                defer freeSlice(alloc, kebab);
                if (std.mem.eql(u8, kebab, "interpolate-size")) continue;

                let u_opt: ([]u8)? = mapGetStr(ctx, alloc, underlying_map, kebab);
                if (u_opt == null && std.mem.startsWith(u8, kebab, "--")) {
                    if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                        let info = reg_info;
                        defer freeRegisteredPropInfo(alloc, &info);
                        if (info.has_initial) u_opt = dupeStr(alloc, info.initial_value);
                    }
                } else if (u_opt == null) {
                    u_opt = getSizingUnderlyingFallback(ctx, alloc, underlying_map, kebab);
                } else if (isMinSizingProp(kebab) && eqlIgnoreCase(trimAscii(u_opt.?), "0px")) {
                    if (!tried_raw_map) {
                        tried_raw_map = true;
                        cached_raw_map = getRawComputedMapReadonly(ctx, el, want_pseudo);
                    }
                    if (cached_raw_map.tag == JS_TAG_OBJECT && isRawMinSizingAuto(ctx, alloc, cached_raw_map, underlying_map, kebab)) {
                        freeSlice(alloc, u_opt.?);
                        u_opt = dupeStr(alloc, "auto");
                    }
                }
                defer if (u_s := u_opt) freeSlice(alloc, u_s);

                const raw_f0_opt = readObjPropStr(ctx, alloc, f0, prop);
                defer if (s := raw_f0_opt) freeSlice(alloc, s);
                const raw_f1_opt = readObjPropStr(ctx, alloc, f1, prop);
                defer if (s := raw_f1_opt) freeSlice(alloc, s);

                let res_f0: ([]u8)? = null;
                if (rf0 := raw_f0_opt) res_f0 = resolveWideAndVars(ctx, alloc, el, kebab, rf0, u_opt, result, underlying_map);
                defer if (s := res_f0) freeSlice(alloc, s);

                let res_f1: ([]u8)? = null;
                if (rf1 := raw_f1_opt) res_f1 = resolveWideAndVars(ctx, alloc, el, kebab, rf1, u_opt, result, underlying_map);
                defer if (s := res_f1) freeSlice(alloc, s);

                const v0 = composeAnimValue(ctx, alloc, kebab, u_opt, res_f0, f0_comp);
                defer if (s := v0) freeSlice(alloc, s);
                const v1 = composeAnimValue(ctx, alloc, kebab, u_opt, res_f1, f1_comp);
                defer if (s := v1) freeSlice(alloc, s);

                let out_opt: ([]u8)? = null;
                if (v0 != null && v1 != null) {
                    const fs_px = getElFontSizePx(ctx, result, underlying_map);
                    out_opt = interpolateAnimValue(ctx, alloc, kebab, v0.?, v1.?, eased_p, fs_px);
                } else if (v1 != null) {
                    out_opt = dupeStr(alloc, v1.?);
                } else if (v0 != null) {
                    out_opt = dupeStr(alloc, v0.?);
                }

                if (out_s := out_opt) {
                    let cur_out = out_s;
                    if (iter_accum_count > 0) {
                        const last_raw = readObjPropStr(ctx, alloc, last_f, prop);
                        defer if (s := last_raw) freeSlice(alloc, s);
                        let end_raw: ([]u8)? = null;
                        if (lr := last_raw) {
                            end_raw = composeAnimValue(ctx, alloc, kebab, u_opt, lr, last_comp);
                        } else if (v1 != null) {
                            end_raw = dupeStr(alloc, v1.?);
                        }
                        if (er := end_raw) {
                            defer freeSlice(alloc, er);
                            let ai: usize = 0;
                            while (ai < iter_accum_count) : (ai += 1) {
                                const next_out = composeAnimValue(ctx, alloc, kebab, cur_out, er, "accumulate") ?? break;
                                freeSlice(alloc, cur_out);
                                cur_out = next_out;
                            }
                        }
                    }
                    const clamped = clampAnimPropValue(alloc, kebab, cur_out) ?? cur_out;
                    if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(cur_out.ptr) }) freeSlice(alloc, cur_out);
                    setAnimatedStyleProp(ctx, alloc, result, kebab, clamped);
                    freeSlice(alloc, clamped);
                }
            }
        }
    }
    return result;
}
