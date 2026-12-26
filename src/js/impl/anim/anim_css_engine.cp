// src/js/impl/anim/anim_css_engine.cp
// CSS Transition & @keyframes parsing, sampling, sibling-index()/random-item(),
// and element transition/animation synchronization.

import { OwnedBytes, ManagedVec, ManagedStringMap } from "cap:col";
import {
    JSContext,
    JS_GetRuntime,
    JSValue,
    JS_NewObject,
    JS_NewArray,
    JS_IsArray,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_NewCFunctionData2,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_CallConstructor,
    JS_IsFunction,
    JS_TAG_OBJECT,
    jsNull,
    jsUndefined,
    jsBool,
    jsFloat,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../../qjs_engine.cp";
import {
    asciiLowerAlloc,
    callJsOneArg,
    callJsTwoArg,
    callJsZeroArg,
    clampAnimPropValue,
    clearPendingException,
    dupeStr,
    dupeZStr,
    emptyMutU8,
    endsWithIgnoreCase,
    eqlIgnoreCase,
    evaluateAnimationEasing,
    freeRegisteredPropInfo,
    freeSlice,
    getRegisteredAnimProp,
    isAsciiSpace,
    jsValToDouble,
    jsValToDupeStr,
    kebabToCamelCase,
    kfHasCallIgnoreCase,
    kfResolveRandom,
    mapDeleteStr,
    mapGetStr,
    mapSetStr,
    newJsStr,
    parseAnimColor,
    parseF64,
    parseNumberUnitPrefix,
    restoreAnimViewport,
    sameJsObj,
    setAnimViewportForEl,
    splitTopLevelCommas,
    splitTopLevelSpaces,
    startsWithIgnoreCase,
    trimAscii,
} from "./anim_core_values.cp";
import {
    animCanInterpolateSizing,
    animCsParseAtom,
    getAnimAllowSizeKw,
    getSizingUnderlyingFallback,
    interpolateAnimValue,
    isAnimSizingProp,
    restoreAutoMinSizingInSnapshot,
    restoreAutoMinSizingInSnapshotWithRawMap,
    restorePreUsedCalcSizeInSnapshotWithRawMap,
    setAnimAllowSizeKw,
} from "./anim_interp.cp";
import {
    composeAnimValue,
} from "./anim_compose.cp";
import {
    CssAnimRecord,
    SubAnimState,
    TransitionRecord,
    addActiveElement,
    fireAnimationEvent,
    fireTransitionEvent,
    freeCssAnimRecord,
    freeTransitionRecord,
    getCssAnimNow,
    getDefaultDocTimeline,
    getElAnimStateObj,
    getEngineState,
    getOrCreateElAnimState,
    getOrCreateSubState,
    getParentComputedProp,
    readObjPropStr,
    removeActiveElement,
    resolveAllowSizeKeywords,
    resolveUaPropValue,
    unregisterAnimInEngine,
} from "./anim_web_api.cp";

struct TransitionSpec {
    prop: []u8,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    behavior: []u8,
}

struct AnimationSpec {
    name: []u8,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    iterations: f64,
    direction: []u8,
    fill: []u8,
    play_state: []u8,
}

fn freeTransitionSpecs(alloc: std.mem.Allocator, list: *ManagedVec<TransitionSpec>) {
    for (*sp of list.items) {
        freeSlice(alloc, sp.prop);
        freeSlice(alloc, sp.easing);
        freeSlice(alloc, sp.behavior);
    }
    list.deinit();
}

fn freeAnimationSpecs(alloc: std.mem.Allocator, list: *ManagedVec<AnimationSpec>) {
    for (*sp of list.items) {
        freeSlice(alloc, sp.name);
        freeSlice(alloc, sp.easing);
        freeSlice(alloc, sp.direction);
        freeSlice(alloc, sp.fill);
        freeSlice(alloc, sp.play_state);
    }
    list.deinit();
}

fn parseCssTimeMs(s: []const u8): f64? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (parseNumberUnitPrefix(t, &num_val, &unit, &consumed) && consumed == t.len) {
        if (eqlIgnoreCase(unit, "ms")) return num_val;
        if (eqlIgnoreCase(unit, "s")) return num_val * 1000.0;
    }
    return null;
}

fn isTimingFunction(tok: []const u8): bool {
    if (eqlIgnoreCase(tok, "linear") || eqlIgnoreCase(tok, "ease") || eqlIgnoreCase(tok, "ease-in") ||
        eqlIgnoreCase(tok, "ease-out") || eqlIgnoreCase(tok, "ease-in-out") ||
        eqlIgnoreCase(tok, "step-start") || eqlIgnoreCase(tok, "step-end"))
    {
        return true;
    }
    return startsWithIgnoreCase(tok, "cubic-bezier(") || startsWithIgnoreCase(tok, "steps(");
}

fn parseTransitionSpecs(ctx: *JSContext, alloc: std.mem.Allocator, computed_map: JSValue): ManagedVec<TransitionSpec> {
    let specs = ManagedVec<TransitionSpec>.init(alloc);
    const lh_dur_opt = mapGetStr(ctx, alloc, computed_map, "transition-duration");
    if (lh_dur_opt == null) {
        if (sh := mapGetStr(ctx, alloc, computed_map, "transition")) {
            defer freeSlice(alloc, sh);
            const sh_tr = trimAscii(sh);
            if (!std.mem.eql(u8, sh_tr, "none")) {
                let items = splitTopLevelCommas(alloc, sh_tr);
                defer items.deinit();
                for (item of items.items) {
                    let toks = splitTopLevelSpaces(alloc, item);
                    defer toks.deinit();
                    let prop: []const u8 = "all";
                    let prop_owned: ([]u8)? = null;
                    let duration_ms: f64 = 0.0;
                    let delay_ms: f64 = 0.0;
                    let easing: []u8 = dupeStr(alloc, "ease") ?? emptyMutU8();
                    let behavior: []u8 = dupeStr(alloc, "normal") ?? emptyMutU8();
                    let time_idx: usize = 0;
                    for (tok of toks.items) {
                        if (ms := parseCssTimeMs(tok)) {
                            if (time_idx == 0) duration_ms = ms else if (time_idx == 1) delay_ms = ms;
                            time_idx += 1;
                        } else if (isTimingFunction(tok)) {
                            freeSlice(alloc, easing);
                            easing = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (eqlIgnoreCase(tok, "allow-discrete") || eqlIgnoreCase(tok, "normal")) {
                            freeSlice(alloc, behavior);
                            behavior = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else {
                            if (po := prop_owned) freeSlice(alloc, po);
                            if (std.mem.startsWith(u8, tok, "--")) {
                                prop_owned = dupeStr(alloc, tok);
                            } else {
                                prop_owned = asciiLowerAlloc(alloc, tok);
                            }
                            if (po := prop_owned) prop = po;
                        }
                    }
                    if (!std.mem.eql(u8, prop, "none") && duration_ms > 0.0) {
                        const final_prop = if (prop_owned != null) prop_owned.? else (dupeStr(alloc, prop) ?? emptyMutU8());
                        * = specs.push(TransitionSpec{
                            prop: final_prop,
                            duration_ms: duration_ms,
                            delay_ms: delay_ms,
                            easing: easing,
                            behavior: behavior,
                        }) catch {};
                    } else {
                        if (po := prop_owned) freeSlice(alloc, po);
                        freeSlice(alloc, easing);
                        freeSlice(alloc, behavior);
                    }
                }
                return specs;
            }
        }
        return specs;
    }

    const dur_opt = lh_dur_opt.?;
    defer freeSlice(alloc, dur_opt);
    const prop_opt = mapGetStr(ctx, alloc, computed_map, "transition-property");
    defer if (s := prop_opt) freeSlice(alloc, s);
    const delay_opt = mapGetStr(ctx, alloc, computed_map, "transition-delay");
    defer if (s := delay_opt) freeSlice(alloc, s);
    const ease_opt = mapGetStr(ctx, alloc, computed_map, "transition-timing-function");
    defer if (s := ease_opt) freeSlice(alloc, s);
    const behav_opt = mapGetStr(ctx, alloc, computed_map, "transition-behavior");
    defer if (s := behav_opt) freeSlice(alloc, s);

    let props = if (p_s := prop_opt) splitTopLevelCommas(alloc, p_s) else splitTopLevelCommas(alloc, "all");
    defer props.deinit();
    let durs = splitTopLevelCommas(alloc, dur_opt);
    defer durs.deinit();
    let delays = if (d_s := delay_opt) splitTopLevelCommas(alloc, d_s) else splitTopLevelCommas(alloc, "0s");
    defer delays.deinit();
    let easings = if (e_s := ease_opt) splitTopLevelCommas(alloc, e_s) else splitTopLevelCommas(alloc, "ease");
    defer easings.deinit();
    let behavs = if (b_s := behav_opt) splitTopLevelCommas(alloc, b_s) else splitTopLevelCommas(alloc, "normal");
    defer behavs.deinit();

    if (durs.items.len == 0) return specs;

    let i: usize = 0;
    while (i < props.items.len) : (i += 1) {
        const raw_p = props.items[i];
        const p_owned = if (std.mem.startsWith(u8, raw_p, "--")) (dupeStr(alloc, raw_p) ?? emptyMutU8()) else (asciiLowerAlloc(alloc, raw_p) ?? emptyMutU8());
        const d_ms = parseCssTimeMs(durs.items[i % durs.items.len]) ?? 0.0;
        const dl_ms = if (delays.items.len > 0) (parseCssTimeMs(delays.items[i % delays.items.len]) ?? 0.0) else 0.0;
        const ea = if (easings.items.len > 0) (asciiLowerAlloc(alloc, easings.items[i % easings.items.len]) ?? emptyMutU8()) else (dupeStr(alloc, "ease") ?? emptyMutU8());
        const bh = if (behavs.items.len > 0) (asciiLowerAlloc(alloc, trimAscii(behavs.items[i % behavs.items.len])) ?? emptyMutU8()) else (dupeStr(alloc, "normal") ?? emptyMutU8());
        if (!std.mem.eql(u8, p_owned, "none") && d_ms > 0.0) {
            * = specs.push(TransitionSpec{
                prop: p_owned,
                duration_ms: d_ms,
                delay_ms: dl_ms,
                easing: ea,
                behavior: bh,
            }) catch {};
        } else {
            freeSlice(alloc, p_owned);
            freeSlice(alloc, ea);
            freeSlice(alloc, bh);
        }
    }
    return specs;
}

fn isAnimDirection(s: []const u8): bool {
    return eqlIgnoreCase(s, "normal") || eqlIgnoreCase(s, "reverse") ||
        eqlIgnoreCase(s, "alternate") || eqlIgnoreCase(s, "alternate-reverse");
}

fn isAnimFill(s: []const u8): bool {
    return eqlIgnoreCase(s, "none") || eqlIgnoreCase(s, "forwards") ||
        eqlIgnoreCase(s, "backwards") || eqlIgnoreCase(s, "both");
}

fn isAnimPlayState(s: []const u8): bool {
    return eqlIgnoreCase(s, "running") || eqlIgnoreCase(s, "paused");
}

fn parseAnimationSpecs(ctx: *JSContext, alloc: std.mem.Allocator, computed_map: JSValue): ManagedVec<AnimationSpec> {
    let specs = ManagedVec<AnimationSpec>.init(alloc);
    const lh_name_opt = mapGetStr(ctx, alloc, computed_map, "animation-name");
    const lh_dur_opt = mapGetStr(ctx, alloc, computed_map, "animation-duration");
    if (lh_name_opt == null || lh_dur_opt == null) {
        if (s := lh_name_opt) freeSlice(alloc, s);
        if (s := lh_dur_opt) freeSlice(alloc, s);
        if (sh := mapGetStr(ctx, alloc, computed_map, "animation")) {
            defer freeSlice(alloc, sh);
            const sh_tr = trimAscii(sh);
            if (!std.mem.eql(u8, sh_tr, "none")) {
                const iter_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-iteration-count");
                defer if (s := iter_ov_opt) freeSlice(alloc, s);
                const delay_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-delay");
                defer if (s := delay_ov_opt) freeSlice(alloc, s);
                const ease_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-timing-function");
                defer if (s := ease_ov_opt) freeSlice(alloc, s);
                const dir_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-direction");
                defer if (s := dir_ov_opt) freeSlice(alloc, s);
                const fill_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-fill-mode");
                defer if (s := fill_ov_opt) freeSlice(alloc, s);
                const ps_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-play-state");
                defer if (s := ps_ov_opt) freeSlice(alloc, s);

                let items = splitTopLevelCommas(alloc, sh_tr);
                defer items.deinit();
                let sh_idx: usize = 0;
                for (item of items.items) {
                    let toks = splitTopLevelSpaces(alloc, item);
                    defer toks.deinit();
                    let name = dupeStr(alloc, "none") ?? emptyMutU8();
                    let duration_ms: f64 = 0.0;
                    let delay_ms: f64 = 0.0;
                    let easing = dupeStr(alloc, "ease") ?? emptyMutU8();
                    let iterations: f64 = 1.0;
                    let direction = dupeStr(alloc, "normal") ?? emptyMutU8();
                    let fill = dupeStr(alloc, "none") ?? emptyMutU8();
                    let play_state = dupeStr(alloc, "running") ?? emptyMutU8();
                    let time_idx: usize = 0;

                    for (tok of toks.items) {
                        if (ms := parseCssTimeMs(tok)) {
                            if (time_idx == 0) duration_ms = ms else if (time_idx == 1) delay_ms = ms;
                            time_idx += 1;
                        } else if (isTimingFunction(tok)) {
                            freeSlice(alloc, easing);
                            easing = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (eqlIgnoreCase(tok, "infinite")) {
                            iterations = std.math.inf(f64);
                        } else if (isAnimDirection(tok)) {
                            freeSlice(alloc, direction);
                            direction = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (isAnimFill(tok)) {
                            freeSlice(alloc, fill);
                            fill = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (isAnimPlayState(tok)) {
                            freeSlice(alloc, play_state);
                            play_state = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (parseF64(tok) != null) {
                            iterations = parseF64(tok).?;
                        } else {
                            freeSlice(alloc, name);
                            name = dupeStr(alloc, tok) ?? emptyMutU8();
                        }
                    }

                    if (ov := iter_ov_opt) {
                        const t = trimAscii(ov);
                        if (eqlIgnoreCase(t, "infinite")) {
                            iterations = std.math.inf(f64);
                        } else if (v := parseF64(t)) {
                            iterations = v;
                        }
                    }
                    if (ov := delay_ov_opt) {
                        if (ms := parseCssTimeMs(trimAscii(ov))) delay_ms = ms;
                    }
                    if (ov := ease_ov_opt) {
                        freeSlice(alloc, easing);
                        easing = asciiLowerAlloc(alloc, trimAscii(ov)) ?? emptyMutU8();
                    }
                    if (ov := dir_ov_opt) {
                        freeSlice(alloc, direction);
                        direction = asciiLowerAlloc(alloc, trimAscii(ov)) ?? emptyMutU8();
                    }
                    if (ov := fill_ov_opt) {
                        freeSlice(alloc, fill);
                        fill = asciiLowerAlloc(alloc, trimAscii(ov)) ?? emptyMutU8();
                    }
                    if (ov := ps_ov_opt) {
                        freeSlice(alloc, play_state);
                        play_state = asciiLowerAlloc(alloc, trimAscii(ov)) ?? emptyMutU8();
                    }

                    sh_idx += 1;
                    if (name.len > 0 && !std.mem.eql(u8, name, "none") && duration_ms > 0.0) {
                        * = specs.push(AnimationSpec{
                            name: name,
                            duration_ms: duration_ms,
                            delay_ms: delay_ms,
                            easing: easing,
                            iterations: iterations,
                            direction: direction,
                            fill: fill,
                            play_state: play_state,
                        }) catch {};
                    } else {
                        freeSlice(alloc, name);
                        freeSlice(alloc, easing);
                        freeSlice(alloc, direction);
                        freeSlice(alloc, fill);
                        freeSlice(alloc, play_state);
                    }
                }
                return specs;
            }
        }
        return specs;
    }

    const name_opt = lh_name_opt.?;
    defer freeSlice(alloc, name_opt);
    const dur_opt = lh_dur_opt.?;
    defer freeSlice(alloc, dur_opt);

    const delay_opt = mapGetStr(ctx, alloc, computed_map, "animation-delay");
    defer if (s := delay_opt) freeSlice(alloc, s);
    const ease_opt = mapGetStr(ctx, alloc, computed_map, "animation-timing-function");
    defer if (s := ease_opt) freeSlice(alloc, s);
    const iter_opt = mapGetStr(ctx, alloc, computed_map, "animation-iteration-count");
    defer if (s := iter_opt) freeSlice(alloc, s);
    const dir_opt = mapGetStr(ctx, alloc, computed_map, "animation-direction");
    defer if (s := dir_opt) freeSlice(alloc, s);
    const fill_opt = mapGetStr(ctx, alloc, computed_map, "animation-fill-mode");
    defer if (s := fill_opt) freeSlice(alloc, s);
    const ps_opt = mapGetStr(ctx, alloc, computed_map, "animation-play-state");
    defer if (s := ps_opt) freeSlice(alloc, s);

    let names = splitTopLevelCommas(alloc, name_opt);
    defer names.deinit();
    let durs = splitTopLevelCommas(alloc, dur_opt);
    defer durs.deinit();
    let delays = if (s := delay_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "0s");
    defer delays.deinit();
    let easings = if (s := ease_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "ease");
    defer easings.deinit();
    let iters = if (s := iter_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "1");
    defer iters.deinit();
    let dirs = if (s := dir_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "normal");
    defer dirs.deinit();
    let fills = if (s := fill_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "none");
    defer fills.deinit();
    let pstates = if (s := ps_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "running");
    defer pstates.deinit();

    if (durs.items.len == 0) return specs;

    let i: usize = 0;
    while (i < names.items.len) : (i += 1) {
        let nm = trimAscii(names.items[i]);
        if (nm.len >= 2 && ((nm[0] == '"' && nm[nm.len - 1] == '"') || (nm[0] == '\'' && nm[nm.len - 1] == '\''))) {
            nm = nm[1 .. nm.len - 1];
        }
        const d_ms = parseCssTimeMs(durs.items[i % durs.items.len]) ?? 0.0;
        const dl_ms = if (delays.items.len > 0) (parseCssTimeMs(delays.items[i % delays.items.len]) ?? 0.0) else 0.0;
        const ea = if (easings.items.len > 0) (asciiLowerAlloc(alloc, easings.items[i % easings.items.len]) ?? emptyMutU8()) else (dupeStr(alloc, "ease") ?? emptyMutU8());
        const it_raw = if (iters.items.len > 0) trimAscii(iters.items[i % iters.items.len]) else "1";
        const it_val: f64 = if (eqlIgnoreCase(it_raw, "infinite")) std.math.inf(f64) else (parseF64(it_raw) ?? 1.0);
        const dir = if (dirs.items.len > 0) (asciiLowerAlloc(alloc, dirs.items[i % dirs.items.len]) ?? emptyMutU8()) else (dupeStr(alloc, "normal") ?? emptyMutU8());
        const fl = if (fills.items.len > 0) (asciiLowerAlloc(alloc, fills.items[i % fills.items.len]) ?? emptyMutU8()) else (dupeStr(alloc, "none") ?? emptyMutU8());
        const ps = if (pstates.items.len > 0) (asciiLowerAlloc(alloc, pstates.items[i % pstates.items.len]) ?? emptyMutU8()) else (dupeStr(alloc, "running") ?? emptyMutU8());

        if (nm.len > 0 && !std.mem.eql(u8, nm, "none") && d_ms > 0.0) {
            * = specs.push(AnimationSpec{
                name: dupeStr(alloc, nm) ?? emptyMutU8(),
                duration_ms: d_ms,
                delay_ms: dl_ms,
                easing: ea,
                iterations: it_val,
                direction: dir,
                fill: fl,
                play_state: ps,
            }) catch {};
        } else {
            freeSlice(alloc, ea);
            freeSlice(alloc, dir);
            freeSlice(alloc, fl);
            freeSlice(alloc, ps);
        }
    }
    return specs;
}

pub fn evalTransitionValue(ctx: *JSContext, alloc: std.mem.Allocator, tr: *const TransitionRecord, now: f64): ([]u8)? {
    let active_ms: f64 = 0.0;
    if (tr.anim.tag == JS_TAG_OBJECT) {
        const ct = unsafe { JS_GetPropertyStr(ctx, tr.anim, "currentTime") };
        if (jsIsException(ct)) {
            clearPendingException(ctx);
            return dupeStr(alloc, tr.to_val);
        }
        defer JS_FreeValue(ctx, ct);
        if (jsIsNull(ct) || jsIsUndefined(ct)) return dupeStr(alloc, tr.to_val);
        let cur_time: f64 = 0.0;
        if (!jsValToDouble(ctx, ct, &cur_time)) return dupeStr(alloc, tr.to_val);
        active_ms = cur_time - tr.delay_ms;
    } else {
        active_ms = (now - tr.start_time) - tr.delay_ms;
    }
    if (active_ms < 0.0) return dupeStr(alloc, tr.from_val);
    if (active_ms >= tr.duration_ms) return dupeStr(alloc, tr.to_val);
    const raw_t = @max(0.0, active_ms / tr.duration_ms);
    const eased_t = evaluateAnimationEasing(tr.easing, raw_t);
    const prev_allow_kw = getAnimAllowSizeKw();
    setAnimAllowSizeKw(tr.allow_size_kw);
    defer setAnimAllowSizeKw(prev_allow_kw);
    const interp = interpolateAnimValue(ctx, alloc, tr.prop, tr.from_val, tr.to_val, eased_t, 16.0) ?? return null;
    const clamped = clampAnimPropValue(alloc, tr.prop, interp) ?? interp;
    if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(interp.ptr) }) freeSlice(alloc, interp);
    return clamped;
}

struct KfDecl {
    prop: []u8,
    val: []u8,
}

struct KfFrame {
    offset: f64,
    decls: ManagedVec<KfDecl>,
}

pub struct KfEntry {
    name: []u8,
    layer_order: f64 = 1.0e9,
    frames: ManagedVec<KfFrame>,
}

struct KfLayerState {
    layer_seq: i32 = 0,
    layer_map: ManagedStringMap<f64>,
}

fn kfGetOrAssignLayer(ls: *KfLayerState, alloc: std.mem.Allocator, name: []const u8): f64 {
    if (ord := ls.layer_map.get(name)) {
        return ord;
    }
    ls.layer_seq += 1;
    const ord = @as(f64, @floatFromInt(ls.layer_seq));
    const owned = dupeStr(alloc, name) ?? name;
    ls.layer_map.put(owned, ord) catch {};
    return ord;
}

pub fn freeKfMap(alloc: std.mem.Allocator, map: *ManagedVec<KfEntry>) {
    for (*e of map.items) {
        freeSlice(alloc, e.name);
        for (*fr of e.frames.items) {
            for (*d of fr.decls.items) {
                freeSlice(alloc, d.prop);
                freeSlice(alloc, d.val);
            }
            fr.decls.deinit();
        }
        e.frames.deinit();
    }
    map.deinit();
}

fn kfResolveRandomItem(alloc: std.mem.Allocator, raw: []const u8, depth: i32): ([]u8)? {
    if (depth > 8 || !kfHasCallIgnoreCase(raw, "random-item(")) return null;
    if (kfHasCallIgnoreCase(raw, "var(") || kfHasCallIgnoreCase(raw, "env(")) return null;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && i + 12 <= raw.len && startsWithIgnoreCase(raw[i..], "random-item(")) {
            let j: usize = i + 12;
            let d: i32 = 1;
            let in_q: u8 = 0;
            while (j < raw.len && d > 0) : (j += 1) {
                const ch = raw[j];
                if (in_q != 0) {
                    if (ch == '\\' && j + 1 < raw.len) j += 1
                    else if (ch == in_q) in_q = 0;
                    continue;
                }
                if (ch == '"' || ch == '\'') in_q = ch
                else if (ch == '(') d += 1
                else if (ch == ')') d -= 1;
            }
            if (d != 0) {
                out.deinit();
                return null;
            }
            const inner = raw[i + 12 .. j - 1];
            let parts = ManagedVec<[]const u8>.init(alloc);
            defer parts.deinit();
            let p_depth: i32 = 0;
            let b_depth: i32 = 0;
            let pq: u8 = 0;
            let ps: usize = 0;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                const c = inner[k];
                if (pq != 0) {
                    if (c == '\\' && k + 1 < inner.len) k += 1
                    else if (c == pq) pq = 0;
                    continue;
                }
                if (c == '"' || c == '\'') pq = c
                else if (c == '(') p_depth += 1
                else if (c == ')') { if (p_depth > 0) p_depth -= 1; }
                else if (c == '{') b_depth += 1
                else if (c == '}') { if (b_depth > 0) b_depth -= 1; }
                else if (c == ',' && p_depth == 0 && b_depth == 0) {
                    * = parts.push(inner[ps..k]) catch {
                        out.deinit();
                        return null;
                    };
                    ps = k + 1;
                }
            }
            * = parts.push(inner[ps..]) catch {
                out.deinit();
                return null;
            };
            if (parts.items.len < 2) {
                out.deinit();
                return null;
            }
            const opt_s = trimAscii(parts.items[0]);
            const n_items = parts.items.len - 1;
            let pick_idx: usize = 0;
            if (opt_s.len > 6 && startsWithIgnoreCase(opt_s, "fixed") && isAsciiSpace(opt_s[5])) {
                const num_s = trimAscii(opt_s[5..]);
                if (num_s.len == 0) {
                    out.deinit();
                    return null;
                }
                let f: f64 = 0.0;
                let parsed_ok = false;
                if (pv := std.fmt.parseFloat(f64, num_s) catch null) {
                    f = pv;
                    parsed_ok = true;
                } else if (startsWithIgnoreCase(num_s, "calc(")) {
                    const cv = animCsParseAtom(num_s);
                    if (cv.ok && cv.is_num) {
                        f = cv.num;
                        parsed_ok = true;
                    }
                }
                if (!parsed_ok) {
                    out.deinit();
                    return null;
                }
                if (std.math.isNan(f) || std.math.isInf(f)) {
                    out.deinit();
                    return null;
                }
                if (f <= 0.0) {
                    pick_idx = 0;
                } else if (f >= 1.0) {
                    pick_idx = n_items - 1;
                } else {
                    const raw_idx: usize = @intFromFloat(@floor(f * @as(f64, @floatFromInt(n_items))));
                    pick_idx = if (raw_idx >= n_items) (n_items - 1) else raw_idx;
                }
            }
            let chosen = trimAscii(parts.items[1 + pick_idx]);
            if (chosen.len >= 2 && chosen[0] == '{' && chosen[chosen.len - 1] == '}') {
                chosen = trimAscii(chosen[1 .. chosen.len - 1]);
            }
            if (chosen.len == 0) {
                out.deinit();
                return null;
            }
            if (kfHasCallIgnoreCase(chosen, "random-item(")) {
                const sub_opt = kfResolveRandomItem(alloc, chosen, depth + 1);
                if (sub_opt == null) {
                    out.deinit();
                    return null;
                }
                const sub = sub_opt.?;
                defer freeSlice(alloc, sub);
                * = out.appendSlice(sub) catch {
                    out.deinit();
                    return null;
                };
            } else {
                * = out.appendSlice(chosen) catch {
                    out.deinit();
                    return null;
                };
            }
            i = j;
            continue;
        }
        * = out.appendByte(raw[i]) catch {
            out.deinit();
            return null;
        };
        i += 1;
    }
    const trimmed = trimAscii(out.items);
    const res = dupeStr(alloc, trimmed);
    out.deinit();
    return res;
}

fn addKfDecl(ctx: *JSContext, alloc: std.mem.Allocator, decls: *ManagedVec<KfDecl>, prop: []const u8, val: []const u8) {
    if (prop.len == 0 || val.len == 0) return;
    let val_eff: []const u8 = val;
    let resolved_ri: ([]u8)? = null;
    defer if (rr := resolved_ri) freeSlice(alloc, rr);
    if (kfHasCallIgnoreCase(val, "random-item(") && !kfHasCallIgnoreCase(val, "var(") && !kfHasCallIgnoreCase(val, "env(")) {
        if (ri := kfResolveRandomItem(alloc, val, 0)) {
            resolved_ri = ri;
            val_eff = ri;
        } else {
            return;
        }
    }
    let resolved_r: ([]u8)? = null;
    defer if (rr := resolved_r) freeSlice(alloc, rr);
    if (kfHasCallIgnoreCase(val_eff, "random(") && !kfHasCallIgnoreCase(val_eff, "var(") && !kfHasCallIgnoreCase(val_eff, "env(")) {
        if (rv := kfResolveRandom(alloc, prop, val_eff)) {
            resolved_r = rv;
            val_eff = rv;
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const exp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_expandShorthand") };
    if (JS_IsFunction(ctx, exp_fn)) {
        const k_js = newJsStr(ctx, prop);
        const v_js = newJsStr(ctx, val_eff);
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
                                    * = decls.push(KfDecl{ prop: s0, val: s1 }) catch {};
                                } else {
                                    freeSlice(alloc, s0);
                                }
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

    if (std.mem.eql(u8, prop, "clip-path") || std.mem.eql(u8, prop, "position-area")) {
        const tv = trimAscii(val_eff);
        if (!eqlIgnoreCase(tv, "initial") && !eqlIgnoreCase(tv, "unset") &&
            !eqlIgnoreCase(tv, "inherit") && !eqlIgnoreCase(tv, "revert") &&
            !eqlIgnoreCase(tv, "revert-layer")) {
            const global_n = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_n);
            const norm_fn = unsafe { JS_GetPropertyStr(ctx, global_n, "__capsurf_normalizeCssSpecifiedValue") };
            defer JS_FreeValue(ctx, norm_fn);
            if (JS_IsFunction(ctx, norm_fn)) {
                const k_js = newJsStr(ctx, prop);
                const v_js = newJsStr(ctx, val_eff);
                const res = callJsTwoArg(ctx, norm_fn, global_n, k_js, v_js);
                JS_FreeValue(ctx, k_js);
                JS_FreeValue(ctx, v_js);
                if (!jsIsException(res)) {
                    defer JS_FreeValue(ctx, res);
                    if (nv := jsValToDupeStr(ctx, res, alloc)) {
                        if (p_copy := dupeStr(alloc, prop)) {
                            * = decls.push(KfDecl{ prop: p_copy, val: nv }) catch {};
                            return;
                        }
                        freeSlice(alloc, nv);
                    }
                } else {
                    clearPendingException(ctx);
                }
            }
        }
    }

    const p_copy = dupeStr(alloc, prop) ?? return;
    const v_copy_opt = dupeStr(alloc, val_eff);
    if (v_copy_opt == null) {
        freeSlice(alloc, p_copy);
        return;
    }
    const v_copy = v_copy_opt.?;
    * = decls.push(KfDecl{ prop: p_copy, val: v_copy }) catch {};
}

fn parseKeyframeOffset(sel: []const u8): f64? {
    const t = trimAscii(sel);
    if (eqlIgnoreCase(t, "from")) return 0.0;
    if (eqlIgnoreCase(t, "to")) return 1.0;
    if (t.len > 1 && t[t.len - 1] == '%') {
        if (v := parseF64(t[0 .. t.len - 1])) return v / 100.0;
    }
    return null;
}

fn parseKeyframesFromCssText(ctx: *JSContext, alloc: std.mem.Allocator, css: []const u8, map: *ManagedVec<KfEntry>, ls: *KfLayerState, cur_layer_order: f64) {
    let pos: usize = 0;
    while (pos < css.len) {
        const at_idx = std.mem.indexOfPos(u8, css, pos, "@") ?? break;
        let cur = at_idx + 1;
        if (startsWithIgnoreCase(css[cur..css.len], "layer") &&
            (cur + 5 == css.len || isAsciiSpace(css[cur + 5]) || css[cur + 5] == '{' || css[cur + 5] == ';'))
        {
            cur += 5;
            const hdr_start = cur;
            while (cur < css.len && css[cur] != '{' && css[cur] != ';') : (cur += 1) {}
            const hdr = trimAscii(css[hdr_start..cur]);
            if (cur < css.len && css[cur] == ';') {
                let lit = std.mem.splitScalar(u8, hdr, ',');
                while (lpart_raw := lit.next()) {
                    const lpart = trimAscii(lpart_raw);
                    if (lpart.len > 0) {
                        * = kfGetOrAssignLayer(ls, alloc, lpart);
                    }
                }
                pos = cur + 1;
                continue;
            } else if (cur < css.len && css[cur] == '{') {
                cur += 1;
                const lbody_start = cur;
                let ldepth: usize = 1;
                while (cur < css.len && ldepth > 0) : (cur += 1) {
                    if (css[cur] == '{') ldepth += 1 else if (css[cur] == '}') ldepth -= 1;
                }
                if (ldepth == 0) {
                    const lbody = css[lbody_start .. cur - 1];
                    let sub_ord: f64 = 0.0;
                    if (hdr.len > 0) {
                        sub_ord = kfGetOrAssignLayer(ls, alloc, hdr);
                    } else {
                        ls.layer_seq += 1;
                        sub_ord = @as(f64, @floatFromInt(ls.layer_seq));
                    }
                    parseKeyframesFromCssText(ctx, alloc, lbody, map, ls, sub_ord);
                    pos = cur;
                    continue;
                }
            }
            pos = cur;
            continue;
        }
        if (startsWithIgnoreCase(css[cur..css.len], "-webkit-keyframes")) {
            cur += 17;
        } else if (startsWithIgnoreCase(css[cur..css.len], "-moz-keyframes")) {
            cur += 14;
        } else if (startsWithIgnoreCase(css[cur..css.len], "keyframes")) {
            cur += 9;
        } else {
            pos = cur;
            continue;
        }
        while (cur < css.len && isAsciiSpace(css[cur])) : (cur += 1) {}
        const name_start = cur;
        while (cur < css.len && !isAsciiSpace(css[cur]) && css[cur] != '{') : (cur += 1) {}
        const kf_name = trimAscii(css[name_start..cur]);
        while (cur < css.len && isAsciiSpace(css[cur])) : (cur += 1) {}
        if (cur >= css.len || css[cur] != '{' || kf_name.len == 0) {
            pos = cur + 1;
            continue;
        }
        cur += 1;
        const body_start = cur;
        let depth: usize = 1;
        while (cur < css.len && depth > 0) : (cur += 1) {
            if (css[cur] == '{') depth += 1 else if (css[cur] == '}') depth -= 1;
        }
        if (depth != 0) break;
        const body = css[body_start .. cur - 1];
        pos = cur;

        let frames = ManagedVec<KfFrame>.init(alloc);
        let b_pos: usize = 0;
        while (b_pos < body.len) {
            const lb = std.mem.indexOfPos(u8, body, b_pos, "{") ?? break;
            const rb = std.mem.indexOfPos(u8, body, lb + 1, "}") ?? break;
            const sels_str = body[b_pos..lb];
            const decl_text = body[lb + 1 .. rb];
            b_pos = rb + 1;

            let decls = ManagedVec<KfDecl>.init(alloc);
            let d_pos: usize = 0;
            while (d_pos < decl_text.len) {
                const semi = std.mem.indexOfPos(u8, decl_text, d_pos, ";") ?? decl_text.len;
                const item = decl_text[d_pos..semi];
                d_pos = if (semi < decl_text.len) semi + 1 else decl_text.len;
                const colon = std.mem.indexOfScalar(u8, item, ':') ?? continue;
                const raw_k = trimAscii(item[0..colon]);
                let raw_v = trimAscii(item[colon + 1 .. item.len]);
                if (endsWithIgnoreCase(raw_v, "!important")) {
                    continue;
                }
                const k_owned = if (std.mem.startsWith(u8, raw_k, "--")) (dupeStr(alloc, raw_k) ?? continue) else (asciiLowerAlloc(alloc, raw_k) ?? continue);
                addKfDecl(ctx, alloc, &decls, k_owned, raw_v);
                freeSlice(alloc, k_owned);
            }

            let sels = splitTopLevelCommas(alloc, sels_str);
            defer sels.deinit();
            for (sel of sels.items) {
                if (off := parseKeyframeOffset(sel)) {
                    let f_decls = ManagedVec<KfDecl>.init(alloc);
                    for (d of decls.items) {
                        const pk = dupeStr(alloc, d.prop) ?? emptyMutU8();
                        const pv = dupeStr(alloc, d.val) ?? emptyMutU8();
                        * = f_decls.push(KfDecl{ prop: pk, val: pv }) catch {};
                    }
                    * = frames.push(KfFrame{ offset: off, decls: f_decls }) catch {};
                }
            }
            for (d of decls.items) {
                freeSlice(alloc, d.prop);
                freeSlice(alloc, d.val);
            }
            decls.deinit();
        }

        if (frames.items.len > 0) {
            // Sort by offset
            let si: usize = 1;
            while (si < frames.items.len) : (si += 1) {
                const key = frames.items[si];
                let sj = si;
                while (sj > 0 && frames.items[sj - 1].offset > key.offset) : (sj -= 1) {
                    frames.items[sj] = frames.items[sj - 1];
                }
                frames.items[sj] = key;
            }
            * = map.push(KfEntry{
                name: dupeStr(alloc, kf_name) ?? emptyMutU8(),
                layer_order: cur_layer_order,
                frames: frames,
            }) catch {};
        } else {
            frames.deinit();
        }
    }
}

fn collectStyleNodesRecursive(ctx: *JSContext, root: JSValue, out_arr: JSValue, out_idx: *u32, depth: u32) {
    if (depth > 16 || root.tag != JS_TAG_OBJECT) return;
    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (!JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return;
    }
    defer JS_FreeValue(ctx, qsa);

    const style_sel = newJsStr(ctx, "style");
    const styles = callJsOneArg(ctx, qsa, root, style_sel);
    JS_FreeValue(ctx, style_sel);
    if (!jsIsException(styles) && styles.tag == JS_TAG_OBJECT) {
        const slen_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
        let slen_f: f64 = 0.0;
        const ok_slen = !jsIsException(slen_v) && jsValToDouble(ctx, slen_v, &slen_f);
        if (jsIsException(slen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, slen_v);
        if (ok_slen && slen_f > 0.0) {
            const sn_count: u32 = @intFromFloat(slen_f);
            let si: u32 = 0;
            while (si < sn_count) : (si += 1) {
                const sn = JS_GetPropertyUint32(ctx, styles, si);
                if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, sn);
                    out_idx.* += 1;
                } else if (jsIsException(sn)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, sn);
                }
            }
        }
        JS_FreeValue(ctx, styles);
    } else if (jsIsException(styles)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, styles);
    }

    const all_sel = newJsStr(ctx, "*");
    const els = callJsOneArg(ctx, qsa, root, all_sel);
    JS_FreeValue(ctx, all_sel);
    if (!jsIsException(els) && els.tag == JS_TAG_OBJECT) {
        const elen_v = unsafe { JS_GetPropertyStr(ctx, els, "length") };
        let elen_f: f64 = 0.0;
        const ok_elen = !jsIsException(elen_v) && jsValToDouble(ctx, elen_v, &elen_f);
        if (jsIsException(elen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, elen_v);
        if (ok_elen && elen_f > 0.0) {
            const el_count: u32 = @intFromFloat(elen_f);
            let ei: u32 = 0;
            while (ei < el_count) : (ei += 1) {
                const el = JS_GetPropertyUint32(ctx, els, ei);
                if (!jsIsException(el) && el.tag == JS_TAG_OBJECT) {
                    const sr = unsafe { JS_GetPropertyStr(ctx, el, "_shadowRoot") };
                    if (!jsIsException(sr) && sr.tag == JS_TAG_OBJECT) {
                        collectStyleNodesRecursive(ctx, sr, out_arr, out_idx, depth + 1);
                    }
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (jsIsException(el)) clearPendingException(ctx) else JS_FreeValue(ctx, el);
            }
        }
        JS_FreeValue(ctx, els);
    } else if (jsIsException(els)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, els);
    }
}

pub fn collectAllStyleNodes(ctx: *JSContext, doc: JSValue): JSValue {
    const out_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    collectStyleNodesRecursive(ctx, doc, out_arr, &out_idx, 0);
    return out_arr;
}

fn collectAllElementsRecursive(ctx: *JSContext, root: JSValue, out_arr: JSValue, out_idx: *u32, depth: u32) {
    if (depth > 16 || root.tag != JS_TAG_OBJECT) return;
    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (!JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return;
    }
    defer JS_FreeValue(ctx, qsa);

    const all_sel = newJsStr(ctx, "*");
    const els = callJsOneArg(ctx, qsa, root, all_sel);
    JS_FreeValue(ctx, all_sel);
    if (!jsIsException(els) && els.tag == JS_TAG_OBJECT) {
        const elen_v = unsafe { JS_GetPropertyStr(ctx, els, "length") };
        let elen_f: f64 = 0.0;
        const ok_elen = !jsIsException(elen_v) && jsValToDouble(ctx, elen_v, &elen_f);
        if (jsIsException(elen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, elen_v);
        if (ok_elen && elen_f > 0.0) {
            const el_count: u32 = @intFromFloat(elen_f);
            let ei: u32 = 0;
            while (ei < el_count) : (ei += 1) {
                const el = JS_GetPropertyUint32(ctx, els, ei);
                if (!jsIsException(el) && el.tag == JS_TAG_OBJECT) {
                    const sr = unsafe { JS_GetPropertyStr(ctx, el, "_shadowRoot") };
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, el);
                    out_idx.* += 1;
                    if (!jsIsException(sr) && sr.tag == JS_TAG_OBJECT) {
                        collectAllElementsRecursive(ctx, sr, out_arr, out_idx, depth + 1);
                    }
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                } else if (jsIsException(el)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, el);
                }
            }
        }
        JS_FreeValue(ctx, els);
    } else if (jsIsException(els)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, els);
    }
}

pub fn collectAllElements(ctx: *JSContext, doc: JSValue): JSValue {
    const out_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    collectAllElementsRecursive(ctx, doc, out_arr, &out_idx, 0);
    return out_arr;
}

pub fn getShadowRootIfShadow(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const grn = unsafe { JS_GetPropertyStr(ctx, el, "getRootNode") };
    if (!JS_IsFunction(ctx, grn)) {
        if (jsIsException(grn)) clearPendingException(ctx) else JS_FreeValue(ctx, grn);
        return jsNull();
    }
    const root = callJsZeroArg(ctx, grn, el);
    JS_FreeValue(ctx, grn);
    if (jsIsException(root) || root.tag != JS_TAG_OBJECT) {
        if (jsIsException(root)) clearPendingException(ctx) else JS_FreeValue(ctx, root);
        return jsNull();
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, root, "nodeType") };
    let nt_f: f64 = 0.0;
    const ok_nt = !jsIsException(nt_v) && jsValToDouble(ctx, nt_v, &nt_f);
    if (jsIsException(nt_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nt_v);
    if (ok_nt && nt_f == 11.0) return root;
    JS_FreeValue(ctx, root);
    return jsNull();
}

const KF_CACHE_CAP: usize = 16;

struct KfCacheSlot {
    ctx_ptr: usize,
    style_count: u32,
    total_len: usize,
    combined_hash: u64,
    last_use: u64,
    map: ManagedVec<KfEntry>,
}

@tls let g_kf_cache: ManagedVec<KfCacheSlot> = ManagedVec<KfCacheSlot>.init(std.heap.c_allocator);

@tls let g_kf_cache_tick: u64 = 0;

fn cloneKfMap(alloc: std.mem.Allocator, src: *const ManagedVec<KfEntry>): ManagedVec<KfEntry> {
    let dst = ManagedVec<KfEntry>.init(alloc);
    for (entry of src.items) {
        let frames = ManagedVec<KfFrame>.init(alloc);
        for (fr of entry.frames.items) {
            let decls = ManagedVec<KfDecl>.init(alloc);
            for (d of fr.decls.items) {
                const pk = dupeStr(alloc, d.prop) ?? emptyMutU8();
                const pv = dupeStr(alloc, d.val) ?? emptyMutU8();
                * = decls.push(KfDecl{ prop: pk, val: pv }) catch {};
            }
            * = frames.push(KfFrame{ offset: fr.offset, decls: decls }) catch {};
        }
        const name_copy = dupeStr(alloc, entry.name) ?? emptyMutU8();
        * = dst.push(KfEntry{
            name: name_copy,
            layer_order: entry.layer_order,
            frames: frames,
        }) catch {};
    }
    return dst;
}

fn computeStyleNodesHash(ctx: *JSContext, style_nodes: JSValue, count: u32, out_total_len: *usize, out_hash: *u64) {
    let total_len: usize = 0;
    let h: u64 = 0x9e3779b97f4a7c15;
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, txt_v, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                const seed: u64 = h ^ (@as(u64, i) << 32) ^ @as(u64, len);
                if (len > 0) {
                    const css = unsafe { ptr.?[0..len] };
                    h = std.hash.Wyhash.hash(seed, css);
                } else {
                    h = std.hash.Wyhash.hash(seed, "");
                }
                total_len += len;
            } else {
                clearPendingException(ctx);
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }
    out_total_len.* = total_len;
    out_hash.* = h;
}

pub fn extractKeyframesMap(ctx: *JSContext, alloc: std.mem.Allocator, style_nodes: JSValue): ManagedVec<KfEntry> {
    let map = ManagedVec<KfEntry>.init(alloc);
    if (style_nodes.tag != JS_TAG_OBJECT) return map;
    const len_v = unsafe { JS_GetPropertyStr(ctx, style_nodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) return map;

    const count: u32 = @intFromFloat(len_f);
    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    let total_len: usize = 0;
    let combined_hash: u64 = 0;
    computeStyleNodesHash(ctx, style_nodes, count, &total_len, &combined_hash);

    g_kf_cache_tick += 1;
    for (*slot of g_kf_cache.items) {
        if (slot.ctx_ptr == ctx_ptr && slot.style_count == count && slot.total_len == total_len && slot.combined_hash == combined_hash) {
            slot.last_use = g_kf_cache_tick;
            map.deinit();
            return cloneKfMap(alloc, &slot.map);
        }
    }

    let ls = KfLayerState{ layer_map: ManagedStringMap<f64>.init(alloc) };
    defer ls.layer_map.deinit();
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            if (css := jsValToDupeStr(ctx, txt_v, alloc)) {
                defer freeSlice(alloc, css);
                if (std.mem.indexOf(u8, css, "keyframes") != null || std.mem.indexOf(u8, css, "@layer") != null) {
                    parseKeyframesFromCssText(ctx, alloc, css, &map, &ls, 1.0e9);
                }
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }

    const cache_alloc = std.heap.c_allocator;
    const cached_map = cloneKfMap(cache_alloc, &map);
    const new_slot = KfCacheSlot{
        ctx_ptr: ctx_ptr,
        style_count: count,
        total_len: total_len,
        combined_hash: combined_hash,
        last_use: g_kf_cache_tick,
        map: cached_map,
    };
    if (g_kf_cache.items.len < KF_CACHE_CAP) {
        * = g_kf_cache.push(new_slot) catch {
            let tmp = new_slot.map;
            freeKfMap(cache_alloc, &tmp);
        };
    } else {
        let evict_idx: usize = 0;
        let min_use: u64 = g_kf_cache.items[0].last_use;
        let si: usize = 1;
        while (si < g_kf_cache.items.len) : (si += 1) {
            if (g_kf_cache.items[si].last_use < min_use) {
                min_use = g_kf_cache.items[si].last_use;
                evict_idx = si;
            }
        }
        freeKfMap(cache_alloc, &g_kf_cache.items[evict_idx].map);
        g_kf_cache.items[evict_idx] = new_slot;
    }
    return map;
}

fn extractShadowKeyframesMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): ManagedVec<KfEntry> {
    const shadow_root = getShadowRootIfShadow(ctx, el);
    defer JS_FreeValue(ctx, shadow_root);
    let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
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
    return shadow_kf_map;
}

pub fn findKfFrames(map: *const ManagedVec<KfEntry>, name: []const u8): ([]const KfFrame)? {
    let best: ([]const KfFrame)? = null;
    let best_ord: f64 = -1.0;
    for (entry of map.items) {
        if (std.mem.eql(u8, entry.name, name)) {
            if (best == null || entry.layer_order >= best_ord) {
                best = entry.frames.items;
                best_ord = entry.layer_order;
            }
        }
    }
    return best;
}

struct PropFrame {
    offset: f64,
    val: []const u8,
    composite: []u8,
}

struct PropValPair {
    prop: []u8,
    val: []u8,
}

fn animGetIntProp(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, def: i32): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return def;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (jsValToDouble(ctx, v, &d)) {
        return @as(i32, @intFromFloat(@trunc(d)));
    }
    return def;
}

fn animHasSiblingCall(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (startsWithIgnoreCase(s[i..], "sibling-index") || startsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && isAsciiSpace(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && isAsciiSpace(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') return true;
            }
        }
    }
    return false;
}

fn animResolveSiblingCalls(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    val: []const u8,
    cached_si: *i32,
    cached_sc: *i32,
): []const u8 {
    if (!animHasSiblingCall(val)) return dupeStr(alloc, val) ?? emptyMutU8();

    if (cached_si.* <= 0 || cached_sc.* <= 0) {
        let si: i32 = 1;
        let sc: i32 = 1;
        if (el.tag == JS_TAG_OBJECT) {
            let sib_list = jsNull();
            let has_sib_list = false;
            const slot = unsafe { JS_GetPropertyStr(ctx, el, "assignedSlot") };
            if (jsIsException(slot)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, slot);
                if (slot.tag == JS_TAG_OBJECT) {
                    const an_fn = unsafe { JS_GetPropertyStr(ctx, slot, "assignedNodes") };
                    if (jsIsException(an_fn)) {
                        clearPendingException(ctx);
                    } else {
                        defer JS_FreeValue(ctx, an_fn);
                        if (JS_IsFunction(ctx, an_fn)) {
                            const opts = JS_NewObject(ctx);
                            defer JS_FreeValue(ctx, opts);
                            * = unsafe { JS_SetPropertyStr(ctx, opts, "flatten", jsBool(true)) };
                            const nodes = callJsOneArg(ctx, an_fn, slot, opts);
                            if (!jsIsException(nodes)) {
                                defer JS_FreeValue(ctx, nodes);
                                const arr = JS_NewArray(ctx);
                                let out_idx: u32 = 0;
                                const n_len = animGetIntProp(ctx, nodes, "length", 0);
                                let k: i32 = 0;
                                while (k < n_len) : (k += 1) {
                                    const nd = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(k)));
                                    if (jsIsException(nd)) {
                                        clearPendingException(ctx);
                                        continue;
                                    }
                                    if (nd.tag == JS_TAG_OBJECT && animGetIntProp(ctx, nd, "nodeType", 0) == 1) {
                                        * = JS_SetPropertyUint32(ctx, arr, out_idx, nd);
                                        out_idx += 1;
                                    } else {
                                        JS_FreeValue(ctx, nd);
                                    }
                                }
                                sib_list = arr;
                                has_sib_list = true;
                            } else {
                                clearPendingException(ctx);
                            }
                        }
                    }
                }
            }
            if (!has_sib_list) {
                let pn = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
                if (jsIsException(pn)) {
                    clearPendingException(ctx);
                    pn = jsNull();
                } else if (jsIsNull(pn) || jsIsUndefined(pn)) {
                    JS_FreeValue(ctx, pn);
                    pn = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
                    if (jsIsException(pn)) {
                        clearPendingException(ctx);
                        pn = jsNull();
                    }
                }
                defer JS_FreeValue(ctx, pn);
                if (pn.tag == JS_TAG_OBJECT) {
                    const ch = unsafe { JS_GetPropertyStr(ctx, pn, "children") };
                    if (jsIsException(ch)) {
                        clearPendingException(ctx);
                    } else {
                        sib_list = ch;
                        has_sib_list = (sib_list.tag == JS_TAG_OBJECT);
                    }
                }
            }
            defer JS_FreeValue(ctx, sib_list);
            if (has_sib_list) {
                const s_len = animGetIntProp(ctx, sib_list, "length", 0);
                if (s_len > 0) {
                    sc = s_len;
                    let k: i32 = 0;
                    while (k < s_len) : (k += 1) {
                        const item = JS_GetPropertyUint32(ctx, sib_list, @as(u32, @intCast(k)));
                        if (jsIsException(item)) {
                            clearPendingException(ctx);
                            continue;
                        }
                        defer JS_FreeValue(ctx, item);
                        if (sameJsObj(item, el)) {
                            si = k + 1;
                            break;
                        }
                    }
                }
            }
        }
        cached_si.* = si;
        cached_sc.* = sc;
    }

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < val.len) {
        if (startsWithIgnoreCase(val[i..], "sibling-index")) {
            let j = i + 13;
            while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
            if (j < val.len && val[j] == '(') {
                j += 1;
                while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
                if (j < val.len && val[j] == ')') {
                    let num_buf: [24]u8 = undefined;
                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{cached_si.*}) catch "1";
                    out.appendSlice(num_s) catch {
                        out.deinit();
                        return dupeStr(alloc, val) ?? emptyMutU8();
                    };
                    i = j + 1;
                    continue;
                }
            }
        } else if (startsWithIgnoreCase(val[i..], "sibling-count")) {
            let j = i + 13;
            while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
            if (j < val.len && val[j] == '(') {
                j += 1;
                while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
                if (j < val.len && val[j] == ')') {
                    let num_buf: [24]u8 = undefined;
                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{cached_sc.*}) catch "1";
                    out.appendSlice(num_s) catch {
                        out.deinit();
                        return dupeStr(alloc, val) ?? emptyMutU8();
                    };
                    i = j + 1;
                    continue;
                }
            }
        }
        out.appendByte(val[i]) catch {
            out.deinit();
            return dupeStr(alloc, val) ?? emptyMutU8();
        };
        i += 1;
    }
    return out.toOwnedSlice() catch dupeStr(alloc, val) ?? emptyMutU8();
}

pub fn evalCssAnimationStyles(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    anim_rec: *const CssAnimRecord,
    frames: []const KfFrame,
    now: f64,
    base_styles: JSValue,
    el: JSValue,
): ManagedVec<PropValPair> {
    let out = ManagedVec<PropValPair>.init(alloc);
    if (frames.len == 0) return out;

    let local_time: f64 = 0.0;
    let eff_delay = anim_rec.delay_ms;
    let eff_duration = anim_rec.duration_ms;
    let eff_iterations = anim_rec.iterations;
    let eff_fill = dupeStr(alloc, anim_rec.fill) ?? emptyMutU8();
    defer freeSlice(alloc, eff_fill);
    let eff_direction = dupeStr(alloc, anim_rec.direction) ?? emptyMutU8();
    defer freeSlice(alloc, eff_direction);
    let eff_easing = dupeStr(alloc, anim_rec.easing) ?? emptyMutU8();
    defer freeSlice(alloc, eff_easing);

    if (anim_rec.anim.tag == JS_TAG_OBJECT) {
        const ps = readObjPropStr(ctx, alloc, anim_rec.anim, "playState") ?? dupeStr(alloc, "") ?? emptyMutU8();
        const is_idle = std.mem.eql(u8, ps, "idle");
        freeSlice(alloc, ps);
        if (is_idle) return out;

        const ct_v = unsafe { JS_GetPropertyStr(ctx, anim_rec.anim, "currentTime") };
        if (jsIsException(ct_v) || jsIsNull(ct_v) || jsIsUndefined(ct_v)) {
            if (jsIsException(ct_v)) clearPendingException(ctx) else JS_FreeValue(ctx, ct_v);
            return out;
        }
        const ok_ct = jsValToDouble(ctx, ct_v, &local_time);
        JS_FreeValue(ctx, ct_v);
        if (!ok_ct) return out;

        const eff = unsafe { JS_GetPropertyStr(ctx, anim_rec.anim, "effect") };
        if (!jsIsException(eff) && eff.tag == JS_TAG_OBJECT) {
            const gt_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getTiming") };
            if (JS_IsFunction(ctx, gt_fn)) {
                const eff_t = callJsZeroArg(ctx, gt_fn, eff);
                if (!jsIsException(eff_t) && eff_t.tag == JS_TAG_OBJECT) {
                    const dl_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "delay") };
                    if (!jsIsException(dl_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, dl_v, &d)) eff_delay = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, dl_v);

                    const dr_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "duration") };
                    if (!jsIsException(dr_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, dr_v, &d)) eff_duration = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, dr_v);

                    const it_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "iterations") };
                    if (!jsIsException(it_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, it_v, &d)) eff_iterations = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, it_v);

                    if (fl := readObjPropStr(ctx, alloc, eff_t, "fill")) {
                        freeSlice(alloc, eff_fill);
                        eff_fill = fl;
                    }
                    if (dr := readObjPropStr(ctx, alloc, eff_t, "direction")) {
                        freeSlice(alloc, eff_direction);
                        eff_direction = dr;
                    }
                    if (ea := readObjPropStr(ctx, alloc, eff_t, "easing")) {
                        freeSlice(alloc, eff_easing);
                        eff_easing = ea;
                    }
                } else if (jsIsException(eff_t)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, eff_t);
            }
            JS_FreeValue(ctx, gt_fn);
        } else if (jsIsException(eff)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, eff);
    } else {
        local_time = if (std.mem.eql(u8, anim_rec.play_state, "paused")) 0.0 else (now - anim_rec.start_time);
    }

    const active_ms = local_time - eff_delay;
    const total_ms = if (std.math.isInf(eff_iterations)) std.math.inf(f64) else eff_duration * eff_iterations;
    if (active_ms < 0.0 && !std.mem.eql(u8, eff_fill, "backwards") && !std.mem.eql(u8, eff_fill, "both")) return out;
    if (active_ms >= total_ms && !std.mem.eql(u8, eff_fill, "forwards") && !std.mem.eql(u8, eff_fill, "both")) return out;

    let progress: f64 = 0.0;
    if (active_ms <= 0.0) {
        progress = if (std.mem.eql(u8, eff_direction, "reverse") || std.mem.eql(u8, eff_direction, "alternate-reverse")) 1.0 else 0.0;
    } else if (active_ms >= total_ms) {
        if (eff_iterations == 0.0) {
            progress = if (std.mem.eql(u8, eff_direction, "reverse") || std.mem.eql(u8, eff_direction, "alternate-reverse")) 1.0 else 0.0;
        } else {
            const frac = @rem(eff_iterations, 1.0);
            const base_p = if (frac == 0.0) 1.0 else frac;
            const last_iter: usize = @intFromFloat(@max(0.0, @ceil(eff_iterations) - 1.0));
            const rev = std.mem.eql(u8, eff_direction, "reverse") ||
                (std.mem.eql(u8, eff_direction, "alternate") && (last_iter % 2) == 1) ||
                (std.mem.eql(u8, eff_direction, "alternate-reverse") && (last_iter % 2) == 0);
            progress = if (rev) (1.0 - base_p) else base_p;
        }
    } else {
        const iter_idx: usize = @intFromFloat(@floor(active_ms / eff_duration));
        progress = @rem(active_ms, eff_duration) / eff_duration;
        const rev = std.mem.eql(u8, eff_direction, "reverse") ||
            (std.mem.eql(u8, eff_direction, "alternate") && (iter_idx % 2) == 1) ||
            (std.mem.eql(u8, eff_direction, "alternate-reverse") && (iter_idx % 2) == 0);
        if (rev) progress = 1.0 - progress;
    }
    const eased_p = evaluateAnimationEasing(eff_easing, progress);

    let all_props = ManagedVec<[]const u8>.init(alloc);
    defer all_props.deinit();
    for (fr of frames) {
        for (d of fr.decls.items) {
            let found = false;
            for (ap of all_props.items) {
                if (std.mem.eql(u8, ap, d.prop)) {
                    found = true;
                    break;
                }
            }
            if (!found) * = all_props.push(d.prop) catch {};
        }
    }

    // Move font-size to front
    let fs_i: usize = 0;
    while (fs_i < all_props.items.len) : (fs_i += 1) {
        if (std.mem.eql(u8, all_props.items[fs_i], "font-size") && fs_i > 0) {
            const tmp = all_props.items[fs_i];
            let k = fs_i;
            while (k > 0) : (k -= 1) {
                all_props.items[k] = all_props.items[k - 1];
            }
            all_props.items[0] = tmp;
            break;
        }
    }

    let cur_fs_px: f64 = 16.0;
    if (bs_fs := mapGetStr(ctx, alloc, base_styles, "font-size")) {
        defer freeSlice(alloc, bs_fs);
        const t = trimAscii(bs_fs);
        if (endsWithIgnoreCase(t, "px") && t.len > 2) {
            if (v := parseF64(t[0 .. t.len - 2])) cur_fs_px = v;
        }
    }

    let cached_si: i32 = 0;
    let cached_sc: i32 = 0;

    const prev_allow_kw = getAnimAllowSizeKw();
    defer setAnimAllowSizeKw(prev_allow_kw);
    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);
    let has_sizing_prop = false;
    for (p of all_props.items) {
        if (isAnimSizingProp(p)) {
            has_sizing_prop = true;
            break;
        }
    }
    if (has_sizing_prop) {
        if (base_styles.tag == JS_TAG_OBJECT) {
            restoreAutoMinSizingInSnapshot(ctx, alloc, el, "", base_styles);
        }
        setAnimAllowSizeKw(resolveAllowSizeKeywords(ctx, alloc, el, base_styles));
    }

    for (prop of all_props.items) {
        if (std.mem.eql(u8, prop, "text-combine-upright") || std.mem.eql(u8, prop, "unicode-bidi") ||
            std.mem.eql(u8, prop, "direction") || std.mem.eql(u8, prop, "animation-composition") ||
            std.mem.eql(u8, prop, "interpolate-size"))
        {
            continue;
        }
        let prop_frames = ManagedVec<PropFrame>.init(alloc);
        defer {
            for (pf of prop_frames.items) {
                freeSlice(alloc, pf.val);
                freeSlice(alloc, pf.composite);
            }
            prop_frames.deinit();
        }

        for (fr of frames) {
            let val_s: ([]const u8)? = null;
            let comp_s: []const u8 = "replace";
            for (d of fr.decls.items) {
                if (std.mem.eql(u8, d.prop, prop)) val_s = d.val;
                if (std.mem.eql(u8, d.prop, "animation-composition")) comp_s = d.val;
            }
            if (v := val_s) {
                const tv = trimAscii(v);
                let resolved_v: []const u8 = "";
                if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "clip-path")) {
                    resolved_v = dupeStr(alloc, "none") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && std.mem.eql(u8, prop, "clip-path")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "none") ?? emptyMutU8());
                } else if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "mask-border-outset")) {
                    resolved_v = dupeStr(alloc, "0") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && std.mem.eql(u8, prop, "mask-border-outset")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "0") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "clip-rule")) {
                    resolved_v = dupeStr(alloc, "nonzero") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "clip-rule")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "nonzero") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "color-scheme")) {
                    resolved_v = dupeStr(alloc, "normal") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "color-scheme")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "normal") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "forced-color-adjust")) {
                    resolved_v = dupeStr(alloc, "auto") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "forced-color-adjust")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "auto") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "revert")) {
                    resolved_v = resolveUaPropValue(ctx, alloc, el, prop, base_styles) ?? (dupeStr(alloc, v) ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "revert-layer")) {
                    resolved_v = mapGetStr(ctx, alloc, base_styles, prop) ?? (dupeStr(alloc, v) ?? emptyMutU8());
                } else if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && isAnimSizingProp(prop)) {
                    resolved_v = dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && isAnimSizingProp(prop)) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto") ?? emptyMutU8());
                } else {
                    resolved_v = animResolveSiblingCalls(ctx, alloc, el, v, &cached_si, &cached_sc);
                }
                * = prop_frames.push(PropFrame{
                    offset: fr.offset,
                    val: resolved_v,
                    composite: dupeStr(alloc, comp_s) ?? emptyMutU8(),
                }) catch {};
            }
        }
        if (prop_frames.items.len == 0) continue;

        let base_val = mapGetStr(ctx, alloc, base_styles, prop);
        if (base_val == null && std.mem.startsWith(u8, prop, "--")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                if (info.has_initial) base_val = dupeStr(alloc, info.initial_value);
            }
        } else if (base_val == null) {
            base_val = getSizingUnderlyingFallback(ctx, alloc, base_styles, prop);
        }
        if (base_val == null && std.mem.eql(u8, prop, "background-color")) {
            if (bg := mapGetStr(ctx, alloc, base_styles, "background")) {
                let rgba: [4]f64 = [0.0; 4];
                if (parseAnimColor(bg, &rgba)) {
                    base_val = bg;
                } else {
                    freeSlice(alloc, bg);
                }
            }
        }
        defer if (bv := base_val) freeSlice(alloc, bv);

        if (prop_frames.items[0].offset > 0.0 && base_val != null) {
            * = prop_frames.insert(0, PropFrame{
                offset: 0.0,
                val: dupeStr(alloc, base_val.?) ?? emptyMutU8(),
                composite: dupeStr(alloc, "replace") ?? emptyMutU8(),
            }) catch {};
        }
        if (prop_frames.items[prop_frames.items.len - 1].offset < 1.0 && base_val != null) {
            * = prop_frames.push(PropFrame{
                offset: 1.0,
                val: dupeStr(alloc, base_val.?) ?? emptyMutU8(),
                composite: dupeStr(alloc, "replace") ?? emptyMutU8(),
            }) catch {};
        }

        if (prop_frames.items.len == 1) {
            const comped = composeAnimValue(ctx, alloc, prop, base_val, prop_frames.items[0].val, prop_frames.items[0].composite) ?? continue;
            const clamped = clampAnimPropValue(alloc, prop, comped) ?? comped;
            if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(comped.ptr) }) freeSlice(alloc, comped);
            if (std.mem.eql(u8, prop, "font-size") && endsWithIgnoreCase(clamped, "px") && clamped.len > 2) {
                if (v := parseF64(clamped[0 .. clamped.len - 2])) cur_fs_px = v;
            }
            * = out.push(PropValPair{ prop: dupeStr(alloc, prop) ?? emptyMutU8(), val: clamped }) catch {};
            continue;
        }

        let seg_idx: usize = 0;
        let i: usize = 0;
        while (i < prop_frames.items.len - 1) : (i += 1) {
            if (eased_p >= prop_frames.items[i].offset && eased_p <= prop_frames.items[i + 1].offset) {
                seg_idx = i;
                break;
            }
            if (eased_p > prop_frames.items[i + 1].offset) seg_idx = i;
        }
        const pf0 = prop_frames.items[seg_idx];
        const pf1 = prop_frames.items[seg_idx + 1];
        const span = pf1.offset - pf0.offset;
        const seg_t = if (span > 0.0) (eased_p - pf0.offset) / span else (if (eased_p >= pf1.offset) @as(f64, 1.0) else @as(f64, 0.0));

        const v0 = composeAnimValue(ctx, alloc, prop, base_val, pf0.val, pf0.composite) ?? continue;
        defer freeSlice(alloc, v0);
        const v1 = composeAnimValue(ctx, alloc, prop, base_val, pf1.val, pf1.composite) ?? continue;
        defer freeSlice(alloc, v1);

        const interp = interpolateAnimValue(ctx, alloc, prop, v0, v1, seg_t, cur_fs_px) ?? continue;
        const clamped = clampAnimPropValue(alloc, prop, interp) ?? interp;
        if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(interp.ptr) }) freeSlice(alloc, interp);
        if (std.mem.eql(u8, prop, "font-size") && endsWithIgnoreCase(clamped, "px") && clamped.len > 2) {
            if (v := parseF64(clamped[0 .. clamped.len - 2])) cur_fs_px = v;
        }
        * = out.push(PropValPair{ prop: dupeStr(alloc, prop) ?? emptyMutU8(), val: clamped }) catch {};
    }
    return out;
}

fn isNonAnimatableMetaProp(prop: []const u8): bool {
    return std.mem.startsWith(u8, prop, "transition") || std.mem.startsWith(u8, prop, "animation");
}

fn isMarkerUnsupportedProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "display") || std.mem.eql(u8, prop, "position") ||
        std.mem.eql(u8, prop, "float") || std.mem.eql(u8, prop, "list-style") ||
        std.mem.eql(u8, prop, "list-style-image") || std.mem.eql(u8, prop, "list-style-position") ||
        std.mem.eql(u8, prop, "list-style-type");
}

fn cloneJsMap(ctx: *JSContext, src_map: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    defer JS_FreeValue(ctx, map_ctor);
    if (!JS_IsFunction(ctx, map_ctor)) return jsNull();
    let args: [1]JSValue = [src_map];
    const cloned = unsafe { JS_CallConstructor(ctx, map_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(cloned)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return cloned;
}

fn collectMapKeys(ctx: *JSContext, alloc: std.mem.Allocator, map_val: JSValue, keys_out: *ManagedVec<[]u8>) {
    if (map_val.tag != JS_TAG_OBJECT) return;
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "keys") };
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, keys_fn)) return;
    const it = callJsZeroArg(ctx, keys_fn, map_val);
    if (jsIsException(it)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, it);
    const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
    defer JS_FreeValue(ctx, next_fn);
    if (!JS_IsFunction(ctx, next_fn)) return;

    while (true) {
        const step = callJsZeroArg(ctx, next_fn, it);
        if (jsIsException(step)) {
            clearPendingException(ctx);
            break;
        }
        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        const is_done = !jsIsException(done_v) && jsToBool(ctx, done_v);
        if (jsIsException(done_v)) clearPendingException(ctx) else JS_FreeValue(ctx, done_v);
        if (is_done) {
            JS_FreeValue(ctx, step);
            break;
        }
        const val_v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (!jsIsException(val_v)) {
            if (ks := jsValToDupeStr(ctx, val_v, alloc)) {
                let dup = false;
                for (ex of keys_out.items) {
                    if (std.mem.eql(u8, ex, ks)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    * = keys_out.push(ks) catch freeSlice(alloc, ks);
                } else {
                    freeSlice(alloc, ks);
                }
            }
            JS_FreeValue(ctx, val_v);
        } else {
            clearPendingException(ctx);
        }
    }
}

fn clearLazyFlagForProp(ctx: *JSContext, cmap: JSValue, prop_name: []const u8) {
    if (std.mem.eql(u8, prop_name, "width")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyWidth", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "height")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyHeight", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "block-size")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyBlockSize", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "inline-size")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyInlineSize", jsBool(false)) };
    }
}

fn createJsKeyframeEffect(
    ctx: *JSContext,
    el: JSValue,
    kf_input: JSValue,
    duration_ms: f64,
    delay_ms: f64,
    easing: []const u8,
    iterations: f64,
    direction: []const u8,
    fill: []const u8,
): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const kf_ctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyframeEffect") };
    defer JS_FreeValue(ctx, kf_ctor);
    if (!JS_IsFunction(ctx, kf_ctor)) return jsUndefined();

    const opts = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, opts, "duration", jsFloat(duration_ms)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "delay", jsFloat(delay_ms)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "easing", newJsStr(ctx, easing)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "iterations", jsFloat(iterations)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "direction", newJsStr(ctx, direction)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "fill", newJsStr(ctx, fill)) };

    let args: [3]JSValue = [el, kf_input, opts];
    const eff = unsafe { JS_CallConstructor(ctx, kf_ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, opts);
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return eff;
}

fn createCssTransitionObj(ctx: *JSContext, eff: JSValue, prop: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "CSSTransition") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);
    const p_js = newJsStr(ctx, prop);
    let args: [3]JSValue = [eff, tl, p_js];
    const tr_anim = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, p_js);
    if (jsIsException(tr_anim)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return tr_anim;
}

fn createCssAnimationObj(ctx: *JSContext, eff: JSValue, name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "CSSAnimation") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);
    const n_js = newJsStr(ctx, name);
    let args: [3]JSValue = [eff, tl, n_js];
    const css_anim = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, n_js);
    if (jsIsException(css_anim)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return css_anim;
}

fn callAnimMethodZero(ctx: *JSContext, anim: JSValue, method: [*c]const u8) {
    if (anim.tag != JS_TAG_OBJECT) return;
    const f = unsafe { JS_GetPropertyStr(ctx, anim, method) };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const res = callJsZeroArg(ctx, f, anim);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

fn checkTransitionStatus(ctx: *JSContext, tr: *const TransitionRecord, now: f64): i32 {
    if (tr.anim.tag == JS_TAG_OBJECT) {
        const ct = unsafe { JS_GetPropertyStr(ctx, tr.anim, "currentTime") };
        if (jsIsException(ct)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, ct);
        }
        const ps = unsafe { JS_GetPropertyStr(ctx, tr.anim, "playState") };
        if (jsIsException(ps)) {
            clearPendingException(ctx);
            return 0;
        }
        defer JS_FreeValue(ctx, ps);
        const alloc = std.heap.c_allocator;
        if (ps_s := jsValToDupeStr(ctx, ps, alloc)) {
            defer freeSlice(alloc, ps_s);
            if (std.mem.eql(u8, ps_s, "finished")) return 1;
            if (std.mem.eql(u8, ps_s, "idle")) return 2;
        }
        return 0;
    }
    if ((now - tr.start_time) - tr.delay_ms >= tr.duration_ms) return 1;
    return 0;
}

pub fn processFinishedTransitions(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, st: *SubAnimState, now: f64) {
    if (st.transitions.items.len == 0) return;
    let done = ManagedVec<TransitionRecord>.init(alloc);
    let done_status = ManagedVec<i32>.init(alloc);
    defer done.deinit();
    defer done_status.deinit();

    let ti: usize = 0;
    while (ti < st.transitions.items.len) {
        const status = checkTransitionStatus(ctx, &st.transitions.items[ti], now);
        if (ti >= st.transitions.items.len) break;
        if (status != 0) {
            if (mut_rem := st.transitions.swapRemove(ti)) {
                let rem = mut_rem;
                * = done.push(rem) catch {
                    freeTransitionRecord(JS_GetRuntime(ctx), alloc, &rem);
                    continue;
                };
                * = done_status.push(status) catch {};
            }
        } else {
            ti += 1;
        }
    }

    let di: usize = 0;
    while (di < done.items.len) : (di += 1) {
        let rec = &done.items[di];
        const status = if (di < done_status.items.len) done_status.items[di] else 1;
        if (rec.anim.tag == JS_TAG_OBJECT) {
            unregisterAnimInEngine(ctx, rec.anim);
        }
        if (status == 1) {
            const end_elapsed = @max(0.0, rec.duration_ms) / 1000.0;
            fireTransitionEvent(ctx, el, "transitionend", rec.prop, end_elapsed);
        }
        freeTransitionRecord(JS_GetRuntime(ctx), alloc, rec);
    }
}

fn processFinishedAnimations(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, st: *SubAnimState) {
    if (st.animations.items.len == 0) return;
    let ai: usize = 0;
    while (ai < st.animations.items.len) : (ai += 1) {
        let ar = &st.animations.items[ai];
        if (ar.finished) continue;
        if (ar.anim.tag == JS_TAG_OBJECT) {
            const ps = unsafe { JS_GetPropertyStr(ctx, ar.anim, "playState") };
            if (jsIsException(ps)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, ps);
            if (ps_s := jsValToDupeStr(ctx, ps, alloc)) {
                defer freeSlice(alloc, ps_s);
                if (std.mem.eql(u8, ps_s, "finished")) {
                    ar.finished = true;
                    const end_elapsed = if (std.math.isFinite(ar.iterations) && ar.iterations >= 0.0)
                        @max(0.0, ar.duration_ms * ar.iterations) / 1000.0
                    else
                        0.0;
                    fireAnimationEvent(ctx, el, "animationend", ar.name, end_elapsed);
                }
            }
        }
    }
}

@c fn qjs_css_anim_onfinish_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    const el_st = getElAnimStateObj(ctx, eng, el) ?? return jsUndefined();
    if (el_st.in_finish_cb) return jsUndefined();
    el_st.in_finish_cb = true;
    defer el_st.in_finish_cb = false;
    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);
    processFinishedTransitions(ctx, alloc, el, &el_st.base, now);
    processFinishedAnimations(ctx, alloc, el, &el_st.base);
    for (*ps of el_st.pseudos.items) {
        processFinishedTransitions(ctx, alloc, el, &ps.state, now);
        processFinishedAnimations(ctx, alloc, el, &ps.state);
    }
    if (el_st.base.transitions.items.len == 0 && el_st.base.animations.items.len == 0 && el_st.pseudos.items.len == 0) {
        removeActiveElement(ctx, eng, el);
    }
    return jsUndefined();
}

fn attachCssAnimFinishHook(ctx: *JSContext, anim_obj: JSValue, el: JSValue) {
    if (anim_obj.tag != JS_TAG_OBJECT || el.tag != JS_TAG_OBJECT) return;
    let fdata: [1]JSValue = [el];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_css_anim_onfinish_cb, "onCssAnimFinish", 0, 0, 1, @ptrCast(&fdata[0])) };
    * = unsafe { JS_SetPropertyStr(ctx, anim_obj, "onfinish", cb) };
}

fn appendUniqueCandidate(alloc: std.mem.Allocator, list: *ManagedVec<[]u8>, prop: []const u8) {
    for (existing of list.items) {
        if (std.mem.eql(u8, existing, prop)) return;
    }
    if (pc := dupeStr(alloc, prop)) {
        * = list.push(pc) catch freeSlice(alloc, pc);
    }
}

fn appendExpandedTransitionProp(alloc: std.mem.Allocator, list: *ManagedVec<[]u8>, prop: []const u8) {
    if (std.mem.eql(u8, prop, "margin")) {
        appendUniqueCandidate(alloc, list, "margin-top");
        appendUniqueCandidate(alloc, list, "margin-right");
        appendUniqueCandidate(alloc, list, "margin-bottom");
        appendUniqueCandidate(alloc, list, "margin-left");
    } else if (std.mem.eql(u8, prop, "padding")) {
        appendUniqueCandidate(alloc, list, "padding-top");
        appendUniqueCandidate(alloc, list, "padding-right");
        appendUniqueCandidate(alloc, list, "padding-bottom");
        appendUniqueCandidate(alloc, list, "padding-left");
    } else if (std.mem.eql(u8, prop, "border-color")) {
        appendUniqueCandidate(alloc, list, "border-top-color");
        appendUniqueCandidate(alloc, list, "border-right-color");
        appendUniqueCandidate(alloc, list, "border-bottom-color");
        appendUniqueCandidate(alloc, list, "border-left-color");
    } else if (std.mem.eql(u8, prop, "border-width")) {
        appendUniqueCandidate(alloc, list, "border-top-width");
        appendUniqueCandidate(alloc, list, "border-right-width");
        appendUniqueCandidate(alloc, list, "border-bottom-width");
        appendUniqueCandidate(alloc, list, "border-left-width");
    } else if (std.mem.eql(u8, prop, "inset")) {
        appendUniqueCandidate(alloc, list, "top");
        appendUniqueCandidate(alloc, list, "right");
        appendUniqueCandidate(alloc, list, "bottom");
        appendUniqueCandidate(alloc, list, "left");
    } else if (std.mem.eql(u8, prop, "mask")) {
        appendUniqueCandidate(alloc, list, "mask-image");
        appendUniqueCandidate(alloc, list, "mask-position");
        appendUniqueCandidate(alloc, list, "mask-size");
        appendUniqueCandidate(alloc, list, "mask-repeat");
        appendUniqueCandidate(alloc, list, "mask-origin");
        appendUniqueCandidate(alloc, list, "mask-clip");
        appendUniqueCandidate(alloc, list, "mask-composite");
        appendUniqueCandidate(alloc, list, "mask-mode");
        appendUniqueCandidate(alloc, list, "mask-border-source");
        appendUniqueCandidate(alloc, list, "mask-border-slice");
        appendUniqueCandidate(alloc, list, "mask-border-width");
        appendUniqueCandidate(alloc, list, "mask-border-outset");
        appendUniqueCandidate(alloc, list, "mask-border-repeat");
    } else {
        appendUniqueCandidate(alloc, list, prop);
    }
}

fn transitionPropMatches(spec_prop: []const u8, longhand: []const u8): bool {
    if (std.mem.eql(u8, spec_prop, longhand)) return true;
    if (std.mem.eql(u8, spec_prop, "margin")) {
        return std.mem.eql(u8, longhand, "margin-top") ||
            std.mem.eql(u8, longhand, "margin-right") ||
            std.mem.eql(u8, longhand, "margin-bottom") ||
            std.mem.eql(u8, longhand, "margin-left");
    }
    if (std.mem.eql(u8, spec_prop, "padding")) {
        return std.mem.eql(u8, longhand, "padding-top") ||
            std.mem.eql(u8, longhand, "padding-right") ||
            std.mem.eql(u8, longhand, "padding-bottom") ||
            std.mem.eql(u8, longhand, "padding-left");
    }
    if (std.mem.eql(u8, spec_prop, "border-color")) {
        return std.mem.eql(u8, longhand, "border-top-color") ||
            std.mem.eql(u8, longhand, "border-right-color") ||
            std.mem.eql(u8, longhand, "border-bottom-color") ||
            std.mem.eql(u8, longhand, "border-left-color");
    }
    if (std.mem.eql(u8, spec_prop, "border-width")) {
        return std.mem.eql(u8, longhand, "border-top-width") ||
            std.mem.eql(u8, longhand, "border-right-width") ||
            std.mem.eql(u8, longhand, "border-bottom-width") ||
            std.mem.eql(u8, longhand, "border-left-width");
    }
    if (std.mem.eql(u8, spec_prop, "inset")) {
        return std.mem.eql(u8, longhand, "top") ||
            std.mem.eql(u8, longhand, "right") ||
            std.mem.eql(u8, longhand, "bottom") ||
            std.mem.eql(u8, longhand, "left");
    }
    if (std.mem.eql(u8, spec_prop, "mask")) {
        return std.mem.eql(u8, longhand, "mask-image") ||
            std.mem.eql(u8, longhand, "mask-position") ||
            std.mem.eql(u8, longhand, "mask-size") ||
            std.mem.eql(u8, longhand, "mask-repeat") ||
            std.mem.eql(u8, longhand, "mask-origin") ||
            std.mem.eql(u8, longhand, "mask-clip") ||
            std.mem.eql(u8, longhand, "mask-composite") ||
            std.mem.eql(u8, longhand, "mask-mode") ||
            std.mem.eql(u8, longhand, "mask-border-source") ||
            std.mem.eql(u8, longhand, "mask-border-slice") ||
            std.mem.eql(u8, longhand, "mask-border-width") ||
            std.mem.eql(u8, longhand, "mask-border-outset") ||
            std.mem.eql(u8, longhand, "mask-border-repeat");
    }
    return false;
}

pub @c fn qjs_sync_css_transitions_and_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const computed_map = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const style_nodes = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const pseudo_arg = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const raw_map_arg = if (argc >= 5) unsafe { argv[4] } else jsNull();

    if (el.tag != JS_TAG_OBJECT || computed_map.tag != JS_TAG_OBJECT) return jsUndefined();
    let eng = getEngineState(ctx) ?? return jsUndefined();
    let el_st = getOrCreateElAnimState(ctx, eng, el) ?? return jsUndefined();
    const alloc = std.heap.c_allocator;

    let pseudo_s: []u8 = "";
    if (!jsIsNull(pseudo_arg) && !jsIsUndefined(pseudo_arg)) {
        pseudo_s = jsValToDupeStr(ctx, pseudo_arg, alloc) ?? emptyMutU8();
    }
    defer freeSlice(alloc, pseudo_s);
    const is_marker = std.mem.eql(u8, pseudo_s, "::marker");

    let st = getOrCreateSubState(el_st, pseudo_s) ?? return jsUndefined();
    const now = getCssAnimNow(ctx, eng);
    const static_snapshot = cloneJsMap(ctx, computed_map);
    if (jsIsNull(static_snapshot)) return jsUndefined();
    restoreAutoMinSizingInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, static_snapshot, raw_map_arg);
    restorePreUsedCalcSizeInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, static_snapshot, raw_map_arg);

    // 1. Handle CSS Transitions
    let tr_specs = parseTransitionSpecs(ctx, alloc, static_snapshot);
    defer freeTransitionSpecs(alloc, &tr_specs);

    let all_spec: (*const TransitionSpec)? = null;
    let si_all: usize = 0;
    while (si_all < tr_specs.items.len) : (si_all += 1) {
        if (std.mem.eql(u8, tr_specs.items[si_all].prop, "all")) {
            all_spec = &tr_specs.items[si_all];
            break;
        }
    }

    // Finish completed transitions before checking removals/retargeting
    processFinishedTransitions(ctx, alloc, el, st, now);
    processFinishedAnimations(ctx, alloc, el, st);

    // Check if element is display:none
    let is_display_none = false;
    if (disp_opt := mapGetStr(ctx, alloc, static_snapshot, "display")) {
        defer freeSlice(alloc, disp_opt);
        is_display_none = eqlIgnoreCase(trimAscii(disp_opt), "none");
    }

    // Cancel removed transitions
    if (st.transitions.items.len > 0) {
        let ti: usize = 0;
        while (ti < st.transitions.items.len) {
            const prop = st.transitions.items[ti].prop;
            let matched_spec: (*const TransitionSpec)? = all_spec;
            let si_m: usize = 0;
            while (si_m < tr_specs.items.len) : (si_m += 1) {
                if (transitionPropMatches(tr_specs.items[si_m].prop, prop)) {
                    matched_spec = &tr_specs.items[si_m];
                    if (std.mem.eql(u8, tr_specs.items[si_m].prop, prop)) break;
                }
            }
            if (is_display_none || matched_spec == null || matched_spec.?.duration_ms <= 0.0) {
                if (removed_opt := st.transitions.swapRemove(ti)) {
                    let removed = removed_opt;
                    const cancel_elapsed = @max(0.0, @min(removed.duration_ms, (now - removed.start_time) - removed.delay_ms)) / 1000.0;
                    if (removed.anim.tag == JS_TAG_OBJECT) {
                        callAnimMethodZero(ctx, removed.anim, "cancel");
                        unregisterAnimInEngine(ctx, removed.anim);
                    }
                    fireTransitionEvent(ctx, el, "transitioncancel", removed.prop, cancel_elapsed);
                    freeTransitionRecord(JS_GetRuntime(ctx), alloc, &removed);
                }
            } else {
                ti += 1;
            }
        }
        if (st.transitions.items.len == 0 && st.animations.items.len == 0) {
            removeActiveElement(ctx, eng, el);
        }
    }

    // Start / retarget transitions
    if (st.has_last_style && tr_specs.items.len > 0) {
        let candidates = ManagedVec<[]u8>.init(alloc);
        defer {
            for (c of candidates.items) freeSlice(alloc, c);
            candidates.deinit();
        }
        if (all_spec != null) {
            collectMapKeys(ctx, alloc, static_snapshot, &candidates);
            collectMapKeys(ctx, alloc, st.last_style, &candidates);
        } else {
            for (sp of tr_specs.items) {
                if (!std.mem.eql(u8, sp.prop, "all")) {
                    appendExpandedTransitionProp(alloc, &candidates, sp.prop);
                }
            }
        }

        for (prop of candidates.items) {
            if (isNonAnimatableMetaProp(prop)) continue;
            if (is_marker && isMarkerUnsupportedProp(prop)) continue;

            let spec_opt: (*const TransitionSpec)? = all_spec;
            let si_c: usize = 0;
            while (si_c < tr_specs.items.len) : (si_c += 1) {
                if (transitionPropMatches(tr_specs.items[si_c].prop, prop)) {
                    spec_opt = &tr_specs.items[si_c];
                    if (std.mem.eql(u8, tr_specs.items[si_c].prop, prop)) break;
                }
            }
            const spec = spec_opt ?? continue;
            if (spec.duration_ms <= 0.0) continue;

            let prev_opt = mapGetStr(ctx, alloc, st.last_style, prop);
            if (prev_opt == null && std.mem.eql(u8, prop, "font-stretch")) {
                prev_opt = mapGetStr(ctx, alloc, st.last_style, "font-width");
            } else if (prev_opt == null && std.mem.eql(u8, prop, "font-width")) {
                prev_opt = mapGetStr(ctx, alloc, st.last_style, "font-stretch");
            } else if (prev_opt == null && isAnimSizingProp(prop)) {
                prev_opt = getSizingUnderlyingFallback(ctx, alloc, st.last_style, prop);
            }
            defer if (s := prev_opt) freeSlice(alloc, s);
            let next_opt = mapGetStr(ctx, alloc, static_snapshot, prop);
            if (next_opt == null && std.mem.eql(u8, prop, "font-stretch")) {
                next_opt = mapGetStr(ctx, alloc, static_snapshot, "font-width");
            } else if (next_opt == null && std.mem.eql(u8, prop, "font-width")) {
                next_opt = mapGetStr(ctx, alloc, static_snapshot, "font-stretch");
            } else if (next_opt == null && isAnimSizingProp(prop)) {
                next_opt = getSizingUnderlyingFallback(ctx, alloc, static_snapshot, prop);
            }
            defer if (s := next_opt) freeSlice(alloc, s);
            if (prev_opt == null || next_opt == null) continue;
            if (std.mem.eql(u8, prev_opt.?, next_opt.?)) continue;
            if (std.mem.eql(u8, prop, "interpolate-size")) continue;
            if (std.mem.eql(u8, prop, "display") || std.mem.eql(u8, prop, "interactivity") ||
                std.mem.eql(u8, prop, "color-scheme") || std.mem.eql(u8, prop, "forced-color-adjust") ||
                std.mem.eql(u8, prop, "clip-rule") || std.mem.eql(u8, prop, "mask-image") ||
                std.mem.eql(u8, prop, "anchor-name") || std.mem.eql(u8, prop, "anchor-scope") ||
                std.mem.eql(u8, prop, "position-anchor") || std.mem.eql(u8, prop, "position-area") ||
                std.mem.eql(u8, prop, "position-try-fallbacks") || std.mem.eql(u8, prop, "position-try-order") ||
                std.mem.eql(u8, prop, "position-visibility")) {
                if (!std.mem.eql(u8, spec.behavior, "allow-discrete")) continue;
                if (std.mem.eql(u8, prop, "display") && eqlIgnoreCase(trimAscii(prev_opt.?), "none")) continue;
            }
            const tr_allow_size_kw = if (isAnimSizingProp(prop)) resolveAllowSizeKeywords(ctx, alloc, el, static_snapshot) else false;
            if (isAnimSizingProp(prop) && !std.mem.eql(u8, spec.behavior, "allow-discrete")) {
                if (!animCanInterpolateSizing(prev_opt.?, next_opt.?, tr_allow_size_kw)) continue;
            }

            let start_from = dupeStr(alloc, prev_opt.?) ?? continue;
            let ex_i: usize = 0;
            while (ex_i < st.transitions.items.len) : (ex_i += 1) {
                if (std.mem.eql(u8, st.transitions.items[ex_i].prop, prop)) {
                    if (std.mem.eql(u8, st.transitions.items[ex_i].to_val, next_opt.?)) {
                        freeSlice(alloc, start_from);
                        start_from = "";
                        break;
                    }
                    const prev_vp_rt = setAnimViewportForEl(ctx, el);
                    const retargeted_opt = evalTransitionValue(ctx, alloc, &st.transitions.items[ex_i], now);
                    restoreAnimViewport(prev_vp_rt);
                    if (retargeted := retargeted_opt) {
                        freeSlice(alloc, start_from);
                        start_from = retargeted;
                    }
                    if (old_tr_val := st.transitions.swapRemove(ex_i)) {
                        let old_tr = old_tr_val;
                        const ce = @max(0.0, @min(old_tr.duration_ms, (now - old_tr.start_time) - old_tr.delay_ms)) / 1000.0;
                        if (old_tr.anim.tag == JS_TAG_OBJECT) {
                            callAnimMethodZero(ctx, old_tr.anim, "cancel");
                            unregisterAnimInEngine(ctx, old_tr.anim);
                        }
                        fireTransitionEvent(ctx, el, "transitioncancel", prop, ce);
                        freeTransitionRecord(JS_GetRuntime(ctx), alloc, &old_tr);
                    }
                    break;
                }
            }
            if (start_from.len == 0) continue;

            const kf_prop_opt = kebabToCamelCase(alloc, prop);
            if (kf_prop_opt == null) {
                freeSlice(alloc, start_from);
                continue;
            }
            const kf_prop = kf_prop_opt.?;
            defer freeSlice(alloc, kf_prop);

            const f0_obj = JS_NewObject(ctx);
            const f1_obj = JS_NewObject(ctx);
            if (kf_z := dupeZStr(alloc, kf_prop)) {
                defer unsafe { alloc.free(kf_z); }
                * = unsafe { JS_SetPropertyStr(ctx, f0_obj, kf_z.ptr, newJsStr(ctx, start_from)) };
                * = unsafe { JS_SetPropertyStr(ctx, f1_obj, kf_z.ptr, newJsStr(ctx, next_opt.?)) };
            }
            const kf_arr = JS_NewArray(ctx);
            * = JS_SetPropertyUint32(ctx, kf_arr, 0, f0_obj);
            * = JS_SetPropertyUint32(ctx, kf_arr, 1, f1_obj);

            const tr_eff = createJsKeyframeEffect(ctx, el, kf_arr, spec.duration_ms, spec.delay_ms, spec.easing, 1.0, "normal", "backwards");
            JS_FreeValue(ctx, kf_arr);
            const tr_anim = createCssTransitionObj(ctx, tr_eff, prop);
            JS_FreeValue(ctx, tr_eff);
            attachCssAnimFinishHook(ctx, tr_anim, el);
            callAnimMethodZero(ctx, tr_anim, "play");

            * = st.transitions.push(TransitionRecord{
                prop: dupeStr(alloc, prop) ?? emptyMutU8(),
                from_val: start_from,
                to_val: dupeStr(alloc, next_opt.?) ?? emptyMutU8(),
                start_time: now,
                duration_ms: spec.duration_ms,
                delay_ms: spec.delay_ms,
                easing: dupeStr(alloc, spec.easing) ?? emptyMutU8(),
                has_start_timer: false,
                start_timer_id: 0,
                allow_size_kw: tr_allow_size_kw,
                anim: tr_anim,
            }) catch {
                JS_FreeValue(ctx, tr_anim);
                freeSlice(alloc, start_from);
            };

            const init_elapsed = @max(0.0, -spec.delay_ms) / 1000.0;
            fireTransitionEvent(ctx, el, "transitionrun", prop, init_elapsed);
            if (spec.delay_ms <= 0.0) {
                fireTransitionEvent(ctx, el, "transitionstart", prop, init_elapsed);
            }
        }
    }

    // Update last_style snapshot
    JS_FreeValue(ctx, st.last_style);
    st.last_style = static_snapshot;
    st.has_last_style = true;

    // 2. Handle CSS @keyframes Animations
    let anim_specs = parseAnimationSpecs(ctx, alloc, st.last_style);
    defer freeAnimationSpecs(alloc, &anim_specs);

    let kf_map = if (anim_specs.items.len > 0 || st.animations.items.len > 0) extractKeyframesMap(ctx, alloc, style_nodes) else ManagedVec<KfEntry>.init(alloc);
    defer freeKfMap(alloc, &kf_map);
    let shadow_kf_map = if (anim_specs.items.len > 0 || st.animations.items.len > 0) extractShadowKeyframesMap(ctx, alloc, el) else ManagedVec<KfEntry>.init(alloc);
    defer freeKfMap(alloc, &shadow_kf_map);

    for (sp of anim_specs.items) {
        let found_idx: usize? = null;
        let ai: usize = 0;
        while (ai < st.animations.items.len) : (ai += 1) {
            if (std.mem.eql(u8, st.animations.items[ai].name, sp.name)) {
                found_idx = ai;
                break;
            }
        }
        if (found_idx == null) {
            const kf_arr = JS_NewArray(ctx);
            if (frames := (findKfFrames(&shadow_kf_map, sp.name) ?? findKfFrames(&kf_map, sp.name))) {
                let fi: u32 = 0;
                for (fr of frames) {
                    const o = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, o, "offset", jsFloat(fr.offset)) };
                    for (d of fr.decls.items) {
                        if (ck := kebabToCamelCase(alloc, d.prop)) {
                            defer freeSlice(alloc, ck);
                            if (ck_z := dupeZStr(alloc, ck)) {
                                defer unsafe { alloc.free(ck_z); }
                                let val_to_set: []const u8 = d.val;
                                let resolved_ua: ([]u8)? = null;
                                defer if (ru := resolved_ua) freeSlice(alloc, ru);
                                if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "clip-path")) {
                                    val_to_set = "none";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && std.mem.eql(u8, d.prop, "clip-path")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "none";
                                    }
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "mask-border-outset")) {
                                    val_to_set = "0";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && std.mem.eql(u8, d.prop, "mask-border-outset")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "0";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "clip-rule")) {
                                    val_to_set = "nonzero";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "clip-rule")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "nonzero";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "color-scheme")) {
                                    val_to_set = "normal";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "color-scheme")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "normal";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "forced-color-adjust")) {
                                    val_to_set = "auto";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "forced-color-adjust")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "auto";
                                    }
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && isAnimSizingProp(d.prop)) {
                                    val_to_set = if (std.mem.startsWith(u8, d.prop, "max-")) "none" else "auto";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && isAnimSizingProp(d.prop)) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = if (std.mem.startsWith(u8, d.prop, "max-")) "none" else "auto";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "revert")) {
                                    resolved_ua = resolveUaPropValue(ctx, alloc, el, d.prop, computed_map);
                                    if (ru := resolved_ua) val_to_set = ru;
                                }
                                * = unsafe { JS_SetPropertyStr(ctx, o, ck_z.ptr, newJsStr(ctx, val_to_set)) };
                            }
                        }
                    }
                    * = JS_SetPropertyUint32(ctx, kf_arr, fi, o);
                    fi += 1;
                }
            }
            const css_eff = createJsKeyframeEffect(ctx, el, kf_arr, sp.duration_ms, sp.delay_ms, sp.easing, sp.iterations, sp.direction, sp.fill);
            JS_FreeValue(ctx, kf_arr);
            const css_anim = createCssAnimationObj(ctx, css_eff, sp.name);
            JS_FreeValue(ctx, css_eff);
            attachCssAnimFinishHook(ctx, css_anim, el);

            if (std.mem.eql(u8, sp.play_state, "paused")) {
                callAnimMethodZero(ctx, css_anim, "pause");
            } else {
                callAnimMethodZero(ctx, css_anim, "play");
                // Align initial CSSAnimation startTime with document.timeline.currentTime
                const doc_tl = getDefaultDocTimeline(ctx);
                defer JS_FreeValue(ctx, doc_tl);
                if (doc_tl.tag == JS_TAG_OBJECT && css_anim.tag == JS_TAG_OBJECT) {
                    const tl_ct = unsafe { JS_GetPropertyStr(ctx, doc_tl, "currentTime") };
                    if (!jsIsException(tl_ct) && !jsIsNull(tl_ct) && !jsIsUndefined(tl_ct)) {
                        * = unsafe { JS_SetPropertyStr(ctx, css_anim, "startTime", tl_ct) };
                    } else if (jsIsException(tl_ct)) {
                        clearPendingException(ctx);
                    } else {
                        JS_FreeValue(ctx, tl_ct);
                    }
                }
            }

            * = st.animations.push(CssAnimRecord{
                name: dupeStr(alloc, sp.name) ?? emptyMutU8(),
                start_time: now,
                duration_ms: sp.duration_ms,
                delay_ms: sp.delay_ms,
                easing: dupeStr(alloc, sp.easing) ?? emptyMutU8(),
                iterations: sp.iterations,
                direction: dupeStr(alloc, sp.direction) ?? emptyMutU8(),
                fill: dupeStr(alloc, sp.fill) ?? emptyMutU8(),
                play_state: dupeStr(alloc, sp.play_state) ?? emptyMutU8(),
                css_play_state: dupeStr(alloc, sp.play_state) ?? emptyMutU8(),
                finished: false,
                anim: css_anim,
            }) catch {
                JS_FreeValue(ctx, css_anim);
            };

            const init_elapsed = @max(0.0, -sp.delay_ms) / 1000.0;
            fireAnimationEvent(ctx, el, "animationstart", sp.name, init_elapsed);
        } else {
            let rec = &st.animations.items[found_idx.?];
            const prev_delay_ms = rec.delay_ms;
            const prev_dur_ms = rec.duration_ms;
            const old_active_ms = (now - rec.start_time) - prev_delay_ms;
            const old_iter = if (prev_dur_ms > 0.0 && old_active_ms >= 0.0) @floor(old_active_ms / prev_dur_ms) else 0.0;
            rec.delay_ms = sp.delay_ms;
            rec.duration_ms = sp.duration_ms;
            freeSlice(alloc, rec.easing);
            rec.easing = dupeStr(alloc, sp.easing) ?? emptyMutU8();
            rec.iterations = sp.iterations;
            freeSlice(alloc, rec.direction);
            rec.direction = dupeStr(alloc, sp.direction) ?? emptyMutU8();
            freeSlice(alloc, rec.fill);
            rec.fill = dupeStr(alloc, sp.fill) ?? emptyMutU8();
            if (!std.mem.eql(u8, sp.play_state, rec.css_play_state)) {
                freeSlice(alloc, rec.css_play_state);
                rec.css_play_state = dupeStr(alloc, sp.play_state) ?? emptyMutU8();
                if (std.mem.eql(u8, sp.play_state, "paused")) {
                    callAnimMethodZero(ctx, rec.anim, "pause");
                } else {
                    callAnimMethodZero(ctx, rec.anim, "play");
                }
            }
            if (!is_display_none && !rec.finished && sp.delay_ms != prev_delay_ms && sp.duration_ms > 0.0) {
                const new_active_ms = (now - rec.start_time) - sp.delay_ms;
                if (new_active_ms > old_active_ms) {
                    const total_ms = if (std.math.isFinite(sp.iterations) && sp.iterations >= 0.0)
                        sp.duration_ms * sp.iterations
                    else
                        std.math.inf(f64);
                    if (std.math.isFinite(total_ms) && new_active_ms >= total_ms) {
                        rec.finished = true;
                        fireAnimationEvent(ctx, el, "animationend", rec.name, @max(0.0, total_ms) / 1000.0);
                    } else if (new_active_ms >= 0.0) {
                        const new_iter = @floor(new_active_ms / sp.duration_ms);
                        if (new_iter > old_iter) {
                            fireAnimationEvent(ctx, el, "animationiteration", rec.name, (new_iter * sp.duration_ms) / 1000.0);
                        }
                    }
                }
            }
        }
    }

    // Cancel removed CSS animations
    let ai: usize = 0;
    while (ai < st.animations.items.len) {
        let active = false;
        for (sp of anim_specs.items) {
            if (std.mem.eql(u8, sp.name, st.animations.items[ai].name)) {
                active = true;
                break;
            }
        }
        if (is_display_none || !active) {
            if (rem_opt := st.animations.swapRemove(ai)) {
                let rem = rem_opt;
                const ce = @max(0.0, (now - rem.start_time) - rem.delay_ms) / 1000.0;
                if (rem.anim.tag == JS_TAG_OBJECT) {
                    callAnimMethodZero(ctx, rem.anim, "cancel");
                    unregisterAnimInEngine(ctx, rem.anim);
                }
                if (!rem.finished) {
                    fireAnimationEvent(ctx, el, "animationcancel", rem.name, ce);
                }
                freeCssAnimRecord(JS_GetRuntime(ctx), alloc, &rem);
            }
        } else {
            ai += 1;
        }
    }

    // 3. Overlay active CSS transitions onto computed_map
    for (tr of st.transitions.items) {
        if (t_val := evalTransitionValue(ctx, alloc, &tr, now)) {
            defer freeSlice(alloc, t_val);
            mapSetStr(ctx, computed_map, tr.prop, t_val);
            if (std.mem.eql(u8, tr.prop, "font-stretch")) {
                mapSetStr(ctx, computed_map, "font-width", t_val);
            } else if (std.mem.eql(u8, tr.prop, "font-width")) {
                mapSetStr(ctx, computed_map, "font-stretch", t_val);
            }
            if (std.mem.startsWith(u8, tr.prop, "font-") || std.mem.eql(u8, tr.prop, "line-height")) {
                mapDeleteStr(ctx, computed_map, "font");
            }
            clearLazyFlagForProp(ctx, computed_map, tr.prop);
        }
    }

    // 4. Overlay active CSS animations onto computed_map
    if (kf_map.items.len > 0 && st.animations.items.len > 0) {
        for (ar of st.animations.items) {
            const frames = (findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name)) ?? continue;
            let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
            defer {
                for (pv of vals.items) {
                    freeSlice(alloc, pv.prop);
                    freeSlice(alloc, pv.val);
                }
                vals.deinit();
            }
            for (pv of vals.items) {
                if (is_marker && isMarkerUnsupportedProp(pv.prop)) continue;
                const pvt = trimAscii(pv.val);
                if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                mapSetStr(ctx, computed_map, pv.prop, pv.val);
                if (std.mem.eql(u8, pv.prop, "font-stretch")) {
                    mapSetStr(ctx, computed_map, "font-width", pv.val);
                } else if (std.mem.eql(u8, pv.prop, "font-width")) {
                    mapSetStr(ctx, computed_map, "font-stretch", pv.val);
                }
                if (std.mem.startsWith(u8, pv.prop, "font-") || std.mem.eql(u8, pv.prop, "line-height")) {
                    mapDeleteStr(ctx, computed_map, "font");
                }
                clearLazyFlagForProp(ctx, computed_map, pv.prop);
            }
        }
    }

    if (st.transitions.items.len > 0 || st.animations.items.len > 0) {
        addActiveElement(ctx, eng, el);
    } else {
        removeActiveElement(ctx, eng, el);
    }
    return jsUndefined();
}
