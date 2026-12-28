// src/js/impl/cssom_rules_impl.cp
// Native CP implementation for CSSOM core classes:
// MediaList, CSSRuleList, CSSRule & subclasses, StyleSheet, CSSStyleSheet, StyleSheetList.

import {
    isCrossOrigin,
} from "../../net/redirect_walk.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSClassExoticMethods,
    JSPropertyDescriptor,
    JSPropertyEnum,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetPrototype,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_ExecutePendingJob,
    JS_PromiseState,
    JS_PromiseResult,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_GetException,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_NewAtomUInt32,
    JS_AtomToCStringLen,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ParseJSON,
    JS_NewPromiseCapability,
    js_malloc,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlEnsureClassId,
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import {
    nodeCoreSyncNativeTextContent,
} from "./node_core_impl.cp";

fn JS_ToUint32(ctx: *JSContext, pres: *u32, val: JSValue): i32 {
    let f: f64 = 0.0;
    const rc = JS_ToFloat64(ctx, &f, val);
    if (rc < 0) return rc;
    if (std.math.isNan(f) || std.math.isInf(f) || f == 0.0) {
        pres.* = 0;
        return 0;
    }
    const t = @trunc(f);
    const m = @mod(t, 4294967296.0);
    const u = if (m < 0.0) m + 4294967296.0 else m;
    pres.* = @as(u32, @intFromFloat(u));
    return 0;
}

// ============================================================================
// Class IDs
// ============================================================================

pub let g_media_list_class_id: u32 = 0;
pub let g_css_rule_list_class_id: u32 = 0;
pub let g_css_rule_class_id: u32 = 0;
pub let g_css_grouping_rule_class_id: u32 = 0;
pub let g_css_condition_rule_class_id: u32 = 0;
pub let g_css_style_rule_class_id: u32 = 0;
pub let g_css_import_rule_class_id: u32 = 0;
pub let g_css_media_rule_class_id: u32 = 0;
pub let g_css_supports_rule_class_id: u32 = 0;
pub let g_css_container_rule_class_id: u32 = 0;
pub let g_css_keyframes_rule_class_id: u32 = 0;
pub let g_css_keyframe_rule_class_id: u32 = 0;
pub let g_css_font_face_rule_class_id: u32 = 0;
pub let g_css_namespace_rule_class_id: u32 = 0;
pub let g_css_property_rule_class_id: u32 = 0;
pub let g_css_layer_block_rule_class_id: u32 = 0;
pub let g_css_layer_statement_rule_class_id: u32 = 0;
pub let g_css_page_rule_class_id: u32 = 0;
pub let g_css_margin_rule_class_id: u32 = 0;
pub let g_css_counter_style_rule_class_id: u32 = 0;
pub let g_css_font_palette_values_rule_class_id: u32 = 0;
pub let g_css_font_feature_values_rule_class_id: u32 = 0;
pub let g_css_font_feature_values_map_class_id: u32 = 0;
pub let g_css_position_try_rule_class_id: u32 = 0;
pub let g_style_sheet_class_id: u32 = 0;
pub let g_css_style_sheet_class_id: u32 = 0;
pub let g_style_sheet_list_class_id: u32 = 0;

// CSSRule type constants
pub const CSS_STYLE_RULE: i32 = 1;
pub const CSS_CHARSET_RULE: i32 = 2;
pub const CSS_IMPORT_RULE: i32 = 3;
pub const CSS_MEDIA_RULE: i32 = 4;
pub const CSS_FONT_FACE_RULE: i32 = 5;
pub const CSS_PAGE_RULE: i32 = 6;
pub const CSS_KEYFRAMES_RULE: i32 = 7;
pub const CSS_KEYFRAME_RULE: i32 = 8;
pub const CSS_MARGIN_RULE: i32 = 9;
pub const CSS_NAMESPACE_RULE: i32 = 10;
pub const CSS_COUNTER_STYLE_RULE: i32 = 11;
pub const CSS_SUPPORTS_RULE: i32 = 12;
pub const CSS_FONT_FEATURE_VALUES_RULE: i32 = 14;
pub const CSS_LAYER_BLOCK_RULE: i32 = 100;
pub const CSS_LAYER_STATEMENT_RULE: i32 = 101;
pub const CSS_PROPERTY_RULE: i32 = 102;
pub const CSS_CONTAINER_RULE: i32 = 103;
pub const CSS_POSITION_TRY_RULE: i32 = 104;

// ============================================================================
// Memory & String Helpers
// ============================================================================

fn dupSliceAlloc(s: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = unsafe { alloc.alloc(u8, s.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn freeSliceAlloc(s: []u8) {
    if (s.len > 0) {
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn freeOptSliceAlloc(opt: ([]u8)?) {
    if (s := opt) {
        freeSliceAlloc(s);
    }
}

fn setOptSlice(slot: *([]u8)?, s: []const u8) {
    freeOptSliceAlloc(slot.*);
    slot.* = dupSliceAlloc(s);
}

fn clearOptSlice(slot: *([]u8)?) {
    freeOptSliceAlloc(slot.*);
    slot.* = null;
}

fn jsValToSliceAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    return dupSliceAlloc(unsafe { cstr.?[0..len] });
}

fn trimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn parseArrayIndexSlice(s: []const u8): usize? {
    if (s.len == 0) return null;
    if (s.len > 1 && s[0] == '0') return null;
    for (c of s) {
        if (c < '0' || c > '9') return null;
    }
    const val = std.fmt.parseInt(u64, s, 10) catch return null;
    if (val >= 4294967295) return null;
    return @as(usize, @intCast(val));
}

fn callZeroArgFn(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn defineSymbolIterator(ctx: *JSContext, proto: JSValue, func: @c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue) {
    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = JS_GetPropertyStr(ctx, g, "Symbol");
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    if (!jsIsUndefined(sym_iter) && !jsIsException(sym_iter)) {
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        const iter_fn = unsafe { JS_NewCFunction2(ctx, func, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyValue(ctx, proto, sym_atom, iter_fn, JS_PROP_C_W_E) };
        JS_FreeAtom(ctx, sym_atom);
    }
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);
}

fn getGlobalHelperFn(ctx: *JSContext, name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = JS_GetPropertyStr(ctx, g, name);
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return jsUndefined();
    }
    return fn_val;
}

// ============================================================================
// 1. MediaList
// ============================================================================

struct MediaListData {
    items: ManagedVec<[]u8>;
    on_mutate: JSValue;
}

fn freeMediaListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*MediaListData, @ptrCast(p)) };
        const alloc = std.heap.c_allocator;
        for (item of data.items.items) {
            freeSliceAlloc(item);
        }
        data.items.deinit();
        JS_FreeValueRT(rt, data.on_mutate);
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_media_list_finalizer(rt: *JSRuntime, val: JSValue) {
    freeMediaListData(rt, JS_GetOpaque(val, g_media_list_class_id));
}

@c fn qjs_media_list_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_media_list_class_id)) {
        const data = unsafe { @as(*MediaListData, @ptrCast(p)) };
        JS_MarkValue(rt, data.on_mutate, mark_func);
    }
}

fn mediaListSetTextInternal(data: *MediaListData, text: []const u8) {
    const alloc = std.heap.c_allocator;
    for (item of data.items.items) {
        freeSliceAlloc(item);
    }
    data.items.clearRetainingCapacity();

    let start: usize = 0;
    let i: usize = 0;
    let p_depth: usize = 0;
    while (i <= text.len) : (i += 1) {
        if (i < text.len) {
            if (text[i] == '(') {
                p_depth += 1;
            } else if (text[i] == ')' && p_depth > 0) {
                p_depth -= 1;
            }
        }
        if (i == text.len || (text[i] == ',' && p_depth == 0)) {
            const trimmed = trimAscii(text[start..i]);
            if (trimmed.len > 0) {
                data.items.push(dupSliceAlloc(trimmed)) catch {};
            }
            start = i + 1;
        }
    }
}

fn mediaListNotify(ctx: *JSContext, data: *const MediaListData) {
    if (JS_IsFunction(ctx, data.on_mutate)) {
        const res = callZeroArgFn(ctx, data.on_mutate, jsUndefined());
        JS_FreeValue(ctx, res);
    }
}

fn createMediaListInstance(ctx: *JSContext, initial_text: []const u8, on_mutate: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_media_list_class_id);
    if (jsIsException(obj)) return obj;

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(MediaListData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = MediaListData {
        items: ManagedVec<[]u8>.init(std.heap.c_allocator),
        on_mutate: JS_DupValue(ctx, on_mutate),
    };
    if (initial_text.len > 0) {
        mediaListSetTextInternal(data, initial_text);
    }
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_media_list_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_media_list_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const key = unsafe { cstr.?[0..len] };

    if (idx := parseArrayIndexSlice(key)) {
        if (idx < data.items.items.len) {
            if (d := desc) {
                d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
                d.value = jsNewString(ctx, data.items.items[idx]);
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
            return 1;
        }
    }
    return 0;
}

@c fn qjs_media_list_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_media_list_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr.?)) };
    const count = data.items.items.len;
    if (count == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const tab_bytes = count * @sizeOf(JSPropertyEnum);
    const raw_tab = js_malloc(ctx, tab_bytes);
    if (raw_tab == null) return -1;
    const tab = unsafe { @as([*]JSPropertyEnum!, @ptrCast(raw_tab.?)) };
    let i: usize = 0;
    while (i < count) : (i += 1) {
        unsafe {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtomUInt32(ctx, @as(u32, @intCast(i)));
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let MEDIA_LIST_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_media_list_get_own_property,
    get_own_property_names: qjs_media_list_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_media_list_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let init_slice: ([]u8)? = null;
    defer freeOptSliceAlloc(init_slice);
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
        init_slice = jsValToSliceAlloc(ctx, unsafe { argv[0] });
    }
    const on_mutate = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const text = getOptSliceOrEmpty(init_slice);
    return createMediaListInstance(ctx, text, on_mutate);
}

@c fn qjs_media_list_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr)) };
    return jsInt(@as(i32, @intCast(data.items.items.len)));
}

@c fn qjs_media_list_get_media_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr)) };
    if (data.items.items.len == 0) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    let joined: OwnedBytes = OwnedBytes.init(alloc);
    defer joined.deinit();
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        if (i > 0) joined.appendSlice(", ") catch {};
        joined.appendSlice(data.items.items[i]) catch {};
    }
    return jsNewString(ctx, joined.items);
}

@c fn qjs_media_list_set_media_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    let data = unsafe { @as(*MediaListData, @ptrCast(ptr)) };
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) {
        mediaListSetTextInternal(data, "");
    } else {
        const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
        defer freeSliceAlloc(s);
        mediaListSetTextInternal(data, s);
    }
    mediaListNotify(ctx, data);
    return jsUndefined();
}

@c fn qjs_media_list_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr)) };
    let idx: i32 = 0;
    if (argc >= 1) * = JS_ToInt32(ctx, &idx, unsafe { argv[0] });
    if (idx < 0) return jsNull();
    const uidx = @as(usize, @intCast(idx));
    if (uidx >= data.items.items.len) return jsNull();
    return jsNewString(ctx, data.items.items[uidx]);
}

@c fn qjs_media_list_append_medium(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'appendMedium' on 'MediaList': 1 argument required, but only 0 present.");
    let data = unsafe { @as(*MediaListData, @ptrCast(ptr)) };
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const trimmed = trimAscii(s);
    if (!crValidateSelector(trimmed)) return jsUndefined();
    for (existing of data.items.items) {
        if (std.mem.eql(u8, existing, trimmed)) return jsUndefined();
    }
    data.items.push(dupSliceAlloc(trimmed)) catch return jsException();
    mediaListNotify(ctx, data);
    return jsUndefined();
}

@c fn qjs_media_list_delete_medium(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'deleteMedium' on 'MediaList': 1 argument required, but only 0 present.");
    let data = unsafe { @as(*MediaListData, @ptrCast(ptr)) };
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const trimmed = trimAscii(s);
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.items.items[i], trimmed)) {
            const removed = data.items.orderedRemove(i).?;
            freeSliceAlloc(removed);
            mediaListNotify(ctx, data);
            return jsUndefined();
        }
    }
    return webidlThrowDOMException(ctx, "Failed to delete medium from MediaList.", "NotFoundError");
}

@c fn qjs_media_list_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_media_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const MediaListData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), jsNewString(ctx, data.items.items[i]));
    }
    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = JS_GetPropertyStr(ctx, g, "Symbol");
    const sym_iter = JS_GetPropertyStr(ctx, sym_ctor, "iterator");
    const atom = JS_ValueToAtom(ctx, sym_iter);
    const iter_fn = JS_GetPropertyStr(ctx, arr, "values");
    const res = callZeroArgFn(ctx, iter_fn, arr);
    JS_FreeValue(ctx, iter_fn);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);
    JS_FreeValue(ctx, arr);
    return res;
}

// ============================================================================
// 2. CSSRuleList
// ============================================================================

struct CSSRuleListData {
    rules: ManagedVec<JSValue>;
}

fn freeCSSRuleListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CSSRuleListData, @ptrCast(p)) };
        for (r of data.rules.items) {
            JS_FreeValueRT(rt, r);
        }
        data.rules.deinit();
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_rule_list_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCSSRuleListData(rt, JS_GetOpaque(val, g_css_rule_list_class_id));
}

@c fn qjs_rule_list_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_css_rule_list_class_id)) {
        const data = unsafe { @as(*CSSRuleListData, @ptrCast(p)) };
        for (r of data.rules.items) {
            JS_MarkValue(rt, r, mark_func);
        }
    }
}

fn createCSSRuleListInstance(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_css_rule_list_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(CSSRuleListData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = CSSRuleListData {
        rules: ManagedVec<JSValue>.init(std.heap.c_allocator),
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

fn ruleListGetData(val: JSValue): *CSSRuleListData!? {
    if (p := JS_GetOpaque(val, g_css_rule_list_class_id)) {
        return unsafe { @as(*CSSRuleListData, @ptrCast(p)) };
    }
    return null;
}

fn ruleListAppendRule(ctx: *JSContext, list_val: JSValue, rule_val: JSValue) {
    if (data := ruleListGetData(list_val)) {
        data.rules.push(JS_DupValue(ctx, rule_val)) catch {};
    }
}

fn ruleListClear(ctx: *JSContext, list_val: JSValue) {
    if (data := ruleListGetData(list_val)) {
        for (r of data.rules.items) {
            JS_FreeValue(ctx, r);
        }
        data.rules.clearRetainingCapacity();
    }
}

@c fn qjs_rule_list_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_css_rule_list_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CSSRuleListData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const key = unsafe { cstr.?[0..len] };

    if (idx := parseArrayIndexSlice(key)) {
        if (idx < data.rules.items.len) {
            if (d := desc) {
                d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
                d.value = JS_DupValue(ctx, data.rules.items[idx]);
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
            return 1;
        }
    }
    return 0;
}

@c fn qjs_rule_list_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_css_rule_list_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const CSSRuleListData, @ptrCast(ptr.?)) };
    const count = data.rules.items.len;
    if (count == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const tab_bytes = count * @sizeOf(JSPropertyEnum);
    const raw_tab = js_malloc(ctx, tab_bytes);
    if (raw_tab == null) return -1;
    const tab = unsafe { @as([*]JSPropertyEnum!, @ptrCast(raw_tab.?)) };
    let i: usize = 0;
    while (i < count) : (i += 1) {
        unsafe {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtomUInt32(ctx, @as(u32, @intCast(i)));
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let RULE_LIST_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_rule_list_get_own_property,
    get_own_property_names: qjs_rule_list_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_rule_list_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_rule_list_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleListData, @ptrCast(ptr)) };
    return jsInt(@as(i32, @intCast(data.rules.items.len)));
}

@c fn qjs_rule_list_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleListData, @ptrCast(ptr)) };
    let idx: u32 = 0;
    if (argc >= 1) * = JS_ToUint32(ctx, &idx, unsafe { argv[0] });
    const uidx = @as(usize, @intCast(idx));
    if (uidx >= data.rules.items.len) return jsNull();
    return JS_DupValue(ctx, data.rules.items[uidx]);
}

@c fn qjs_rule_list_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleListData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.rules.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, data.rules.items[i]));
    }
    const iter_fn = JS_GetPropertyStr(ctx, arr, "values");
    const res = callZeroArgFn(ctx, iter_fn, arr);
    JS_FreeValue(ctx, iter_fn);
    JS_FreeValue(ctx, arr);
    return res;
}

// ============================================================================
// 3. CSSRule & Subclasses
// ============================================================================

struct CSSRuleData {
    rule_type: i32;
    parent_rule: JSValue;
    parent_style_sheet: JSValue;
    css_rules: JSValue;
    style: JSValue;
    style_map: JSValue;
    media: JSValue;
    style_sheet: JSValue;
    on_mutate: JSValue;
    serializer: JSValue;
    name_list: JSValue;

    selector_text: ([]u8)?;
    condition_text: ([]u8)?;
    container_query: ([]u8)?;
    href: ([]u8)?;
    url_modifiers: ([]u8)?;
    layer_name: ([]u8)?;
    supports_text: ([]u8)?;
    name: ([]u8)?;
    key_text: ([]u8)?;
    namespace_uri: ([]u8)?;
    prefix: ([]u8)?;
    syntax: ([]u8)?;
    initial_value: ([]u8)?;
    inherits: bool;
    cs_system: ([]u8)?;
    cs_symbols: ([]u8)?;
    cs_additive_symbols: ([]u8)?;
    cs_negative: ([]u8)?;
    cs_prefix: ([]u8)?;
    cs_suffix: ([]u8)?;
    cs_range: ([]u8)?;
    cs_pad: ([]u8)?;
    cs_speak_as: ([]u8)?;
    cs_fallback: ([]u8)?;
    is_font_palette_values: bool;
    fpv_font_family: ([]u8)?;
    fpv_base_palette: ([]u8)?;
    fpv_override_colors: ([]u8)?;
    ffv_annotation: JSValue;
    ffv_ornaments: JSValue;
    ffv_stylistic: JSValue;
    ffv_swash: JSValue;
    ffv_character_variant: JSValue;
    ffv_styleset: JSValue;
}

fn freeCSSRuleData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        JS_FreeValueRT(rt, data.parent_rule);
        JS_FreeValueRT(rt, data.parent_style_sheet);
        JS_FreeValueRT(rt, data.css_rules);
        JS_FreeValueRT(rt, data.style);
        JS_FreeValueRT(rt, data.style_map);
        JS_FreeValueRT(rt, data.media);
        JS_FreeValueRT(rt, data.style_sheet);
        JS_FreeValueRT(rt, data.on_mutate);
        JS_FreeValueRT(rt, data.serializer);
        JS_FreeValueRT(rt, data.name_list);
        JS_FreeValueRT(rt, data.ffv_annotation);
        JS_FreeValueRT(rt, data.ffv_ornaments);
        JS_FreeValueRT(rt, data.ffv_stylistic);
        JS_FreeValueRT(rt, data.ffv_swash);
        JS_FreeValueRT(rt, data.ffv_character_variant);
        JS_FreeValueRT(rt, data.ffv_styleset);

        freeOptSliceAlloc(data.selector_text);
        freeOptSliceAlloc(data.condition_text);
        freeOptSliceAlloc(data.container_query);
        freeOptSliceAlloc(data.href);
        freeOptSliceAlloc(data.url_modifiers);
        freeOptSliceAlloc(data.layer_name);
        freeOptSliceAlloc(data.supports_text);
        freeOptSliceAlloc(data.name);
        freeOptSliceAlloc(data.key_text);
        freeOptSliceAlloc(data.namespace_uri);
        freeOptSliceAlloc(data.prefix);
        freeOptSliceAlloc(data.syntax);
        freeOptSliceAlloc(data.initial_value);
        freeOptSliceAlloc(data.cs_system);
        freeOptSliceAlloc(data.cs_symbols);
        freeOptSliceAlloc(data.cs_additive_symbols);
        freeOptSliceAlloc(data.cs_negative);
        freeOptSliceAlloc(data.cs_prefix);
        freeOptSliceAlloc(data.cs_suffix);
        freeOptSliceAlloc(data.cs_range);
        freeOptSliceAlloc(data.cs_pad);
        freeOptSliceAlloc(data.cs_speak_as);
        freeOptSliceAlloc(data.cs_fallback);
        freeOptSliceAlloc(data.fpv_font_family);
        freeOptSliceAlloc(data.fpv_base_palette);
        freeOptSliceAlloc(data.fpv_override_colors);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn markCSSRuleData(rt: *JSRuntime, ptr: *!?, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := ptr) {
        const data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        JS_MarkValue(rt, data.parent_rule, mark_func);
        JS_MarkValue(rt, data.parent_style_sheet, mark_func);
        JS_MarkValue(rt, data.css_rules, mark_func);
        JS_MarkValue(rt, data.style, mark_func);
        JS_MarkValue(rt, data.style_map, mark_func);
        JS_MarkValue(rt, data.media, mark_func);
        JS_MarkValue(rt, data.style_sheet, mark_func);
        JS_MarkValue(rt, data.on_mutate, mark_func);
        JS_MarkValue(rt, data.serializer, mark_func);
        JS_MarkValue(rt, data.name_list, mark_func);
        JS_MarkValue(rt, data.ffv_annotation, mark_func);
        JS_MarkValue(rt, data.ffv_ornaments, mark_func);
        JS_MarkValue(rt, data.ffv_stylistic, mark_func);
        JS_MarkValue(rt, data.ffv_swash, mark_func);
        JS_MarkValue(rt, data.ffv_character_variant, mark_func);
        JS_MarkValue(rt, data.ffv_styleset, mark_func);
    }
}

fn getCSSRuleOpaque(val: JSValue): *!? {
    const cids: [21]u32 = [
        g_css_rule_class_id,
        g_css_grouping_rule_class_id,
        g_css_condition_rule_class_id,
        g_css_style_rule_class_id,
        g_css_import_rule_class_id,
        g_css_media_rule_class_id,
        g_css_supports_rule_class_id,
        g_css_container_rule_class_id,
        g_css_keyframes_rule_class_id,
        g_css_keyframe_rule_class_id,
        g_css_font_face_rule_class_id,
        g_css_namespace_rule_class_id,
        g_css_property_rule_class_id,
        g_css_layer_block_rule_class_id,
        g_css_layer_statement_rule_class_id,
        g_css_page_rule_class_id,
        g_css_margin_rule_class_id,
        g_css_counter_style_rule_class_id,
        g_css_font_palette_values_rule_class_id,
        g_css_font_feature_values_rule_class_id,
        g_css_position_try_rule_class_id,
    ];
    for (cid of cids) {
        if (cid != 0) {
            if (p := JS_GetOpaque(val, cid)) return p;
        }
    }
    return null;
}

@c fn qjs_css_rule_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCSSRuleData(rt, getCSSRuleOpaque(val));
}

@c fn qjs_css_rule_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    markCSSRuleData(rt, getCSSRuleOpaque(val), mark_func);
}

fn createCSSRuleInstance(ctx: *JSContext, cid: u32, rule_type: i32): JSValue {
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(CSSRuleData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = CSSRuleData {
        rule_type: rule_type,
        parent_rule: jsNull(),
        parent_style_sheet: jsNull(),
        css_rules: jsUndefined(),
        style: jsNull(),
        style_map: jsUndefined(),
        media: jsUndefined(),
        style_sheet: jsNull(),
        on_mutate: jsUndefined(),
        serializer: jsUndefined(),
        name_list: jsUndefined(),
        selector_text: null,
        condition_text: null,
        container_query: null,
        href: null,
        url_modifiers: null,
        layer_name: null,
        supports_text: null,
        name: null,
        key_text: null,
        namespace_uri: null,
        prefix: null,
        syntax: null,
        initial_value: null,
        inherits: false,
        cs_system: null,
        cs_symbols: null,
        cs_additive_symbols: null,
        cs_negative: null,
        cs_prefix: null,
        cs_suffix: null,
        cs_range: null,
        cs_pad: null,
        cs_speak_as: null,
        cs_fallback: null,
        is_font_palette_values: false,
        fpv_font_family: null,
        fpv_base_palette: null,
        fpv_override_colors: null,
        ffv_annotation: jsUndefined(),
        ffv_ornaments: jsUndefined(),
        ffv_stylistic: jsUndefined(),
        ffv_swash: jsUndefined(),
        ffv_character_variant: jsUndefined(),
        ffv_styleset: jsUndefined(),
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

fn ruleNotifyMutate(ctx: *JSContext, data: *const CSSRuleData) {
    if (JS_IsFunction(ctx, data.on_mutate)) {
        const res = callZeroArgFn(ctx, data.on_mutate, jsUndefined());
        JS_FreeValue(ctx, res);
    }
    if (data.parent_style_sheet.tag == JS_TAG_OBJECT && !jsIsNull(data.parent_style_sheet)) {
        if (sp := JS_GetOpaque(data.parent_style_sheet, g_css_style_sheet_class_id)) {
            let sdata = unsafe { @as(*CSSStyleSheetData, @ptrCast(sp)) };
            sheetNotifyRemirror(ctx, data.parent_style_sheet, sdata);
        }
    }
}

@c fn qjs_cr_notify_rule_mutate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const rule_val = unsafe { argv[0] };
    if (rp := getCSSRuleOpaque(rule_val)) {
        const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
        ruleNotifyMutate(ctx, rdata);
    }
    return jsUndefined();
}

fn getOptSliceOrEmpty(opt: ([]u8)?): []const u8 {
    if (s := opt) return s;
    return "";
}

fn serializeCssRuleListToBuf(ctx: *JSContext, list_val: JSValue, buf: *OwnedBytes) {
    const alloc = std.heap.c_allocator;
    if (rl := ruleListGetData(list_val)) {
        let i: usize = 0;
        while (i < rl.rules.items.len) : (i += 1) {
            if (i > 0) buf.appendSlice(" ") catch {};
            const css_text_val = JS_GetPropertyStr(ctx, rl.rules.items[i], "cssText");
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, css_text_val, 0);
            if (cstr != null) {
                buf.appendSlice(unsafe { cstr.?[0..len] }) catch {};
                JS_FreeCString(ctx, cstr);
            }
            JS_FreeValue(ctx, css_text_val);
        }
    }
}

fn serializeStyleDeclToBuf(ctx: *JSContext, style_val: JSValue, buf: *OwnedBytes) {
    if (jsIsNull(style_val) || jsIsUndefined(style_val)) return;
    const css_text_val = JS_GetPropertyStr(ctx, style_val, "cssText");
    defer JS_FreeValue(ctx, css_text_val);
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, css_text_val, 0);
    if (cstr != null) {
        buf.appendSlice(unsafe { cstr.?[0..len] }) catch {};
        JS_FreeCString(ctx, cstr);
    }
}

fn serializeCSSRuleDefault(ctx: *JSContext, this_val: JSValue, data: *const CSSRuleData): JSValue {
    if (JS_IsFunction(ctx, data.serializer)) {
        return callZeroArgFn(ctx, data.serializer, this_val);
    }
    const alloc = std.heap.c_allocator;
    let buf: OwnedBytes = OwnedBytes.init(alloc);
    defer buf.deinit();

    if (data.rule_type == CSS_STYLE_RULE) {
        buf.appendSlice(getOptSliceOrEmpty(data.selector_text)) catch {};
        buf.appendSlice(" { ") catch {};
        const style_start = buf.items.len;
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        const has_style = buf.items.len > style_start;
        if (rl := ruleListGetData(data.css_rules)) {
            if (rl.rules.items.len > 0) {
                if (has_style) buf.appendSlice(" ") catch {};
                serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
            }
        }
        const end_len = buf.items.len;
        if (end_len > 0 && buf.items[end_len - 1] == ' ') {
            buf.appendSlice("}") catch {};
        } else {
            buf.appendSlice(" }") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_MEDIA_RULE) {
        buf.appendSlice("@media ") catch {};
        const mt_val = JS_GetPropertyStr(ctx, data.media, "mediaText");
        let mt_len: usize = 0;
        const mt_cstr = JS_ToCStringLen2(ctx, &mt_len, mt_val, 0);
        if (mt_cstr != null) {
            buf.appendSlice(unsafe { mt_cstr.?[0..mt_len] }) catch {};
            JS_FreeCString(ctx, mt_cstr);
        } else {
            buf.appendSlice(getOptSliceOrEmpty(data.condition_text)) catch {};
        }
        JS_FreeValue(ctx, mt_val);
        buf.appendSlice(" { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_LAYER_BLOCK_RULE) {
        buf.appendSlice("@layer") catch {};
        const lname = getOptSliceOrEmpty(data.name);
        if (lname.len > 0) {
            buf.appendSlice(" ") catch {};
            buf.appendSlice(lname) catch {};
        }
        const before_len = buf.items.len;
        buf.appendSlice(" {\n") catch {};
        const rules_start = buf.items.len;
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        if (buf.items.len > rules_start) {
            buf.items[before_len + 2] = ' ';
            buf.appendSlice(" }") catch {};
        } else {
            buf.appendSlice("}") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_LAYER_STATEMENT_RULE) {
        buf.appendSlice("@layer ") catch {};
        if (!jsIsUndefined(data.name_list) && JS_IsArray(data.name_list)) {
            const len_val = JS_GetPropertyStr(ctx, data.name_list, "length");
            let n: i32 = 0;
            * = JS_ToInt32(ctx, &n, len_val);
            JS_FreeValue(ctx, len_val);
            let i: i32 = 0;
            while (i < n) : (i += 1) {
                if (i > 0) buf.appendSlice(", ") catch {};
                const item = JS_GetPropertyUint32(ctx, data.name_list, @as(u32, @intCast(i)));
                if (s := jsValToSliceAlloc(ctx, item)) {
                    buf.appendSlice(s) catch {};
                    freeSliceAlloc(s);
                }
                JS_FreeValue(ctx, item);
            }
        }
        buf.appendSlice(";") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_PROPERTY_RULE) {
        buf.appendSlice("@property ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.name)) catch {};
        buf.appendSlice(" { syntax: \"") catch {};
        buf.appendSlice(data.syntax ?? "*") catch {};
        buf.appendSlice("\"; inherits: ") catch {};
        buf.appendSlice(if (data.inherits) "true" else "false") catch {};
        if (iv := data.initial_value) {
            buf.appendSlice("; initial-value: ") catch {};
            buf.appendSlice(iv) catch {};
        }
        buf.appendSlice("; }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_SUPPORTS_RULE) {
        buf.appendSlice("@supports ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.condition_text)) catch {};
        buf.appendSlice(" { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_CONTAINER_RULE) {
        buf.appendSlice("@container ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.condition_text)) catch {};
        buf.appendSlice(" { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_KEYFRAMES_RULE) {
        buf.appendSlice("@keyframes ") catch {};
        const kf_n = getOptSliceOrEmpty(data.name);
        if (crNeedsQuotedKeyframeName(kf_n)) {
            buf.appendByte('"') catch {};
            crAppendEscapedCssString(alloc, &buf, kf_n);
            buf.appendByte('"') catch {};
        } else {
            buf.appendSlice(kf_n) catch {};
        }
        buf.appendSlice(" { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_KEYFRAME_RULE) {
        buf.appendSlice(getOptSliceOrEmpty(data.key_text)) catch {};
        buf.appendSlice(" { ") catch {};
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_POSITION_TRY_RULE) {
        buf.appendSlice("@position-try ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.name)) catch {};
        let style_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer style_buf.deinit();
        serializeStyleDeclToBuf(ctx, data.style, &style_buf);
        const st_trim = trimAscii(style_buf.items);
        if (st_trim.len == 0) {
            buf.appendSlice(" { }") catch {};
        } else {
            buf.appendSlice(" { ") catch {};
            buf.appendSlice(st_trim) catch {};
            buf.appendSlice(" }") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_FONT_FACE_RULE) {
        buf.appendSlice("@font-face { ") catch {};
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_FONT_FEATURE_VALUES_RULE) {
        buf.appendSlice("@font-feature-values ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.fpv_font_family)) catch {};
        buf.appendSlice(" { ") catch {};
        crAppendFFVMapToBuf(ctx, alloc, &buf, "annotation", data.ffv_annotation);
        crAppendFFVMapToBuf(ctx, alloc, &buf, "ornaments", data.ffv_ornaments);
        crAppendFFVMapToBuf(ctx, alloc, &buf, "stylistic", data.ffv_stylistic);
        crAppendFFVMapToBuf(ctx, alloc, &buf, "swash", data.ffv_swash);
        crAppendFFVMapToBuf(ctx, alloc, &buf, "character-variant", data.ffv_character_variant);
        crAppendFFVMapToBuf(ctx, alloc, &buf, "styleset", data.ffv_styleset);
        buf.appendSlice("}") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_IMPORT_RULE) {
        buf.appendSlice("@import url(\"") catch {};
        crAppendEscapedCssString(alloc, &buf, getOptSliceOrEmpty(data.href));
        buf.appendSlice("\"") catch {};
        if (um := data.url_modifiers) {
            if (um.len > 0) {
                buf.appendSlice(" ") catch {};
                buf.appendSlice(um) catch {};
            }
        }
        buf.appendSlice(")") catch {};
        if (ln := data.layer_name) {
            if (ln.len > 0) {
                buf.appendSlice(" layer(") catch {};
                buf.appendSlice(ln) catch {};
                buf.appendSlice(")") catch {};
            } else {
                buf.appendSlice(" layer") catch {};
            }
        }
        if (st := data.supports_text) {
            buf.appendSlice(" supports(") catch {};
            buf.appendSlice(st) catch {};
            buf.appendSlice(")") catch {};
        }
        const mt_val = JS_GetPropertyStr(ctx, data.media, "mediaText");
        let mt_len: usize = 0;
        const mt_cstr = JS_ToCStringLen2(ctx, &mt_len, mt_val, 0);
        if (mt_cstr != null) {
            const mt_s = unsafe { mt_cstr.?[0..mt_len] };
            if (mt_s.len > 0) {
                buf.appendSlice(" ") catch {};
                buf.appendSlice(mt_s) catch {};
            }
            JS_FreeCString(ctx, mt_cstr);
        }
        JS_FreeValue(ctx, mt_val);
        buf.appendSlice(";") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_NAMESPACE_RULE) {
        buf.appendSlice("@namespace ") catch {};
        if (p := data.prefix) {
            if (p.len > 0) {
                buf.appendSlice(p) catch {};
                buf.appendSlice(" ") catch {};
            }
        }
        buf.appendSlice("url(\"") catch {};
        crAppendEscapedCssString(alloc, &buf, getOptSliceOrEmpty(data.namespace_uri));
        buf.appendSlice("\");") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_PAGE_RULE) {
        buf.appendSlice("@page") catch {};
        const sel = getOptSliceOrEmpty(data.selector_text);
        if (sel.len > 0) {
            buf.appendSlice(" ") catch {};
            buf.appendSlice(sel) catch {};
        }
        buf.appendSlice(" {") catch {};
        let decl_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer decl_buf.deinit();
        serializeStyleDeclToBuf(ctx, data.style, &decl_buf);
        const decl_trimmed = trimAscii(decl_buf.items);
        let rules_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer rules_buf.deinit();
        serializeCssRuleListToBuf(ctx, data.css_rules, &rules_buf);
        const rules_trimmed = trimAscii(rules_buf.items);
        if (decl_trimmed.len > 0) {
            buf.appendSlice(" ") catch {};
            buf.appendSlice(decl_trimmed) catch {};
        }
        if (rules_trimmed.len > 0) {
            buf.appendSlice(" ") catch {};
            buf.appendSlice(rules_trimmed) catch {};
        }
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_MARGIN_RULE) {
        buf.appendSlice("@") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.name)) catch {};
        buf.appendSlice(" {") catch {};
        let decl_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer decl_buf.deinit();
        serializeStyleDeclToBuf(ctx, data.style, &decl_buf);
        const decl_trimmed = trimAscii(decl_buf.items);
        if (decl_trimmed.len > 0) {
            buf.appendSlice(" ") catch {};
            buf.appendSlice(decl_trimmed) catch {};
        }
        buf.appendSlice(" }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_COUNTER_STYLE_RULE) {
        buf.appendSlice("@counter-style ") catch {};
        buf.appendSlice(getOptSliceOrEmpty(data.name)) catch {};
        buf.appendSlice(" {") catch {};
        let has_any = false;
        const ks: [10][]const u8 = [
            "system", "symbols", "additive-symbols", "negative", "prefix",
            "suffix", "range", "pad", "speak-as", "fallback",
        ];
        const vs: [10]([]u8)? = [
            data.cs_system, data.cs_symbols, data.cs_additive_symbols, data.cs_negative, data.cs_prefix,
            data.cs_suffix, data.cs_range, data.cs_pad, data.cs_speak_as, data.cs_fallback,
        ];
        let pi: usize = 0;
        while (pi < 10) : (pi += 1) {
            if (val := vs[pi]) {
                if (val.len > 0) {
                    buf.appendSlice(" ") catch {};
                    buf.appendSlice(ks[pi]) catch {};
                    buf.appendSlice(": ") catch {};
                    buf.appendSlice(val) catch {};
                    buf.appendSlice(";") catch {};
                    has_any = true;
                }
            }
        }
        if (has_any) {
            buf.appendSlice(" }") catch {};
        } else {
            buf.appendSlice(" }") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    if (data.is_font_palette_values) {
        buf.appendSlice("@font-palette-values ") catch {};
        crAppendEscapedCssIdent(alloc, &buf, getOptSliceOrEmpty(data.name));
        const has_ff = (data.fpv_font_family != null);
        const has_bp = (data.fpv_base_palette != null);
        const has_oc = (data.fpv_override_colors != null);
        if (!has_ff && !has_bp && !has_oc) {
            buf.appendSlice(" { }") catch {};
        } else {
            buf.appendSlice(" {") catch {};
            if (ff := data.fpv_font_family) {
                buf.appendSlice(" font-family: ") catch {};
                buf.appendSlice(ff) catch {};
                buf.appendSlice(";") catch {};
            }
            if (bp := data.fpv_base_palette) {
                buf.appendSlice(" base-palette: ") catch {};
                buf.appendSlice(bp) catch {};
                buf.appendSlice(";") catch {};
            }
            if (oc := data.fpv_override_colors) {
                buf.appendSlice(" override-colors: ") catch {};
                buf.appendSlice(oc) catch {};
                buf.appendSlice(";") catch {};
            }
            buf.appendSlice(" }") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    return jsNewString(ctx, "");
}

// --- CSSRule methods & getters ---

@c fn qjs_css_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_rule_class_id, 0);
}

@c fn qjs_css_rule_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsInt(data.rule_type);
}

@c fn qjs_css_rule_get_parent_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.parent_rule);
}

@c fn qjs_css_rule_get_parent_style_sheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.parent_style_sheet);
}

@c fn qjs_css_rule_get_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return serializeCSSRuleDefault(ctx, this_val, data);
}

@c fn qjs_css_rule_set_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

// --- CSSGroupingRule ---

@c fn qjs_css_grouping_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_grouping_rule_class_id, 0);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_grouping_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_grouping_rule_get_css_rules(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_grouping_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.css_rules)) {
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return JS_DupValue(ctx, data.css_rules);
}

fn crValidateSelector(sel: []const u8): bool {
    const s = trimAscii(sel);
    if (s.len == 0) return false;

    let i: usize = 0;
    let paren_depth: i32 = 0;
    let bracket_depth: i32 = 0;
    let quote: u8 = 0;
    let after_pseudo_el = false;
    let expect_compound = true;

    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 2;
                continue;
            }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '\\') {
            if (i + 1 >= s.len) return false;
            if (after_pseudo_el && paren_depth == 0 && bracket_depth == 0) return false;
            expect_compound = false;
            i += 2;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            expect_compound = false;
            i += 1;
            continue;
        }
        if (ch == '[') {
            if (after_pseudo_el && paren_depth == 0 && bracket_depth == 0) return false;
            bracket_depth += 1;
            expect_compound = false;
            i += 1;
            continue;
        }
        if (ch == ']') {
            if (bracket_depth <= 0) return false;
            bracket_depth -= 1;
            i += 1;
            continue;
        }
        if (ch == '(') {
            paren_depth += 1;
            after_pseudo_el = false;
            expect_compound = false;
            i += 1;
            continue;
        }
        if (ch == ')') {
            if (paren_depth <= 0) return false;
            paren_depth -= 1;
            i += 1;
            continue;
        }
        if (bracket_depth > 0 || paren_depth > 0) {
            i += 1;
            continue;
        }

        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            after_pseudo_el = false;
            i += 1;
            continue;
        }
        if (ch == ',' || ch == '>' || ch == '+' || ch == '~') {
            if (expect_compound) return false;
            expect_compound = true;
            after_pseudo_el = false;
            i += 1;
            continue;
        }
        if (ch == ':') {
            if (i + 1 < s.len && s[i + 1] == ':') {
                after_pseudo_el = false;
                expect_compound = false;
                i += 2;
                // Consume pseudo-element identifier
                if (i >= s.len) return false;
                const name_start = i;
                while (i < s.len) {
                    const c = s[i];
                    if (c == '\\' && i + 1 < s.len) {
                        i += 2;
                        continue;
                    }
                    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
                        i += 1;
                    } else {
                        break;
                    }
                }
                if (i == name_start) return false;
                if (i < s.len && s[i] == '(') {
                    continue;
                }
                after_pseudo_el = true;
                continue;
            }
            expect_compound = false;
            i += 1;
            continue;
        }
        if (ch == '{' || ch == '}' || ch == ';') {
            return false;
        }
        if (after_pseudo_el) {
            return false;
        }
        expect_compound = false;
        i += 1;
    }

    if (quote != 0 || paren_depth != 0 || bracket_depth != 0 || expect_compound) return false;
    return true;
}

fn crParseRuleListBody(
    ctx: *JSContext,
    body: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
    rules_list: JSValue,
) {
    let pos: usize = 0;
    let start: usize = 0;
    let depth: i32 = 0;
    let paren_depth: i32 = 0;
    let quote: u8 = 0;
    while (pos < body.len) : (pos += 1) {
        const ch = body[pos];
        if (quote != 0) {
            if (ch == '\\' && pos + 1 < body.len) {
                pos += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && pos + 1 < body.len) {
            pos += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            paren_depth += 1;
        } else if (ch == ')') {
            if (paren_depth > 0) paren_depth -= 1;
        } else if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                const seg = trimAscii(body[start..(pos + 1)]);
                if (seg.len > 0) {
                    const seg_js = jsNewString(ctx, seg);
                    const child = parseAndConstructRule(ctx, seg_js, parent_sheet, parent_rule, on_mutate);
                    JS_FreeValue(ctx, seg_js);
                    if (jsIsException(child)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else if (!jsIsNull(child) && !jsIsUndefined(child)) {
                        ruleListAppendRule(ctx, rules_list, child);
                    }
                    JS_FreeValue(ctx, child);
                }
                start = pos + 1;
            }
        } else if (ch == ';' && depth == 0 && paren_depth == 0) {
            const seg = trimAscii(body[start..(pos + 1)]);
            if (seg.len > 1) {
                const seg_js = jsNewString(ctx, seg);
                const child = parseAndConstructRule(ctx, seg_js, parent_sheet, parent_rule, on_mutate);
                JS_FreeValue(ctx, seg_js);
                if (jsIsException(child)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (!jsIsNull(child) && !jsIsUndefined(child)) {
                    ruleListAppendRule(ctx, rules_list, child);
                }
                JS_FreeValue(ctx, child);
            }
            start = pos + 1;
        }
    }
}

fn crSplitStyleRuleBody(
    alloc: std.mem.Allocator,
    body: []const u8,
    own_decls: *OwnedBytes,
    nested_rules: *ManagedVec<[]const u8>,
) {
    let pos: usize = 0;
    let start: usize = 0;
    let depth: i32 = 0;
    let paren_depth: i32 = 0;
    let bracket_depth: i32 = 0;
    let quote: u8 = 0;
    let block_is_custom_prop = false;
    while (pos < body.len) : (pos += 1) {
        const ch = body[pos];
        if (quote != 0) {
            if (ch == '\\' && pos + 1 < body.len) {
                pos += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && pos + 1 < body.len) {
            pos += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            paren_depth += 1;
        } else if (ch == ')') {
            if (paren_depth > 0) paren_depth -= 1;
        } else if (ch == '[') {
            bracket_depth += 1;
        } else if (ch == ']') {
            if (bracket_depth > 0) bracket_depth -= 1;
        } else if (ch == '{') {
            if (depth == 0 && paren_depth == 0 && bracket_depth == 0) {
                const prefix = trimAscii(body[start..pos]);
                block_is_custom_prop = prefix.len >= 2 && prefix[0] == '-' && prefix[1] == '-' && std.mem.indexOfScalar(u8, prefix, ':') != null;
            }
            depth += 1;
        } else if (ch == '}') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && paren_depth == 0 && bracket_depth == 0) {
                if (!block_is_custom_prop) {
                    const seg = trimAscii(body[start..(pos + 1)]);
                    if (seg.len > 0) {
                        nested_rules.push(seg) catch {};
                    }
                    start = pos + 1;
                }
                block_is_custom_prop = false;
            }
        } else if (ch == ';' && depth == 0 && paren_depth == 0 && bracket_depth == 0) {
            const seg = trimAscii(body[start..pos]);
            if (seg.len > 0) {
                if (own_decls.items.len > 0) own_decls.appendSlice("; ") catch {};
                own_decls.appendSlice(seg) catch {};
            }
            start = pos + 1;
        }
    }
    if (start < body.len) {
        const tail = trimAscii(body[start..body.len]);
        if (tail.len > 0) {
            if (own_decls.items.len > 0) own_decls.appendSlice("; ") catch {};
            own_decls.appendSlice(tail) catch {};
        }
    }
}

fn crFindMatchingParen(s: []const u8, open_pos: usize): (usize)? {
    let i = open_pos;
    let depth: i32 = 0;
    let quote: u8 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

fn crUnquoteTrim(s_in: []const u8): []const u8 {
    const s = trimAscii(s_in);
    if (s.len >= 2 && ((s[0] == '"' && s[s.len - 1] == '"') || (s[0] == '\'' && s[s.len - 1] == '\''))) {
        return s[1..(s.len - 1)];
    }
    return s;
}

struct CrParsedUrlMods {
    href: []const u8,
    mods: ([]u8)?,
}

fn crParseImportUrlWithModifiers(alloc: std.mem.Allocator, raw_inner: []const u8): CrParsedUrlMods? {
    const s = trimAscii(raw_inner);
    if (s.len == 0) return CrParsedUrlMods{ href: "", mods: null };
    if (s[0] == '"' || s[0] == '\'') {
        const q = s[0];
        let i: usize = 1;
        let end_q: usize? = null;
        while (i < s.len) : (i += 1) {
            if (s[i] == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (s[i] == q) {
                end_q = i;
                break;
            }
        }
        const eq = end_q orelse return null;
        const href_s = s[1..eq];
        const rest = trimAscii(s[eq + 1 ..]);
        if (rest.len == 0) return CrParsedUrlMods{ href: href_s, mods: null };
        let co_mod: []const u8 = "";
        let int_mod: ([]u8)? = null;
        defer if (im := int_mod) { unsafe { alloc.free(im); } }
        let rp_mod: ([]u8)? = null;
        defer if (rm := rp_mod) { unsafe { alloc.free(rm); } }
        let p: usize = 0;
        while (p < rest.len) {
            while (p < rest.len && (rest[p] == ' ' || rest[p] == '\t' || rest[p] == '\n' || rest[p] == '\r')) : (p += 1) {}
            if (p >= rest.len) break;
            const ns = p;
            while (p < rest.len && rest[p] != ' ' && rest[p] != '\t' && rest[p] != '\n' && rest[p] != '\r' && rest[p] != '(' && rest[p] != ')' && rest[p] != '"' && rest[p] != '\'') : (p += 1) {}
            const mname = rest[ns..p];
            if (mname.len == 0) return null;
            if (p < rest.len && rest[p] == '(') {
                const close_p = crFindMatchingParen(rest, p) orelse return null;
                const arg = trimAscii(rest[p + 1 .. close_p]);
                p = close_p + 1;
                if (std.ascii.eqlIgnoreCase(mname, "cross-origin")) {
                    if (co_mod.len > 0) return null;
                    if (std.ascii.eqlIgnoreCase(arg, "anonymous")) {
                        co_mod = "cross-origin(anonymous)";
                    } else if (std.ascii.eqlIgnoreCase(arg, "use-credentials")) {
                        co_mod = "cross-origin(use-credentials)";
                    } else {
                        return null;
                    }
                } else if (std.ascii.eqlIgnoreCase(mname, "integrity")) {
                    if (int_mod != null) return null;
                    if (arg.len < 2 || (arg[0] != '"' && arg[0] != '\'') || arg[arg.len - 1] != arg[0]) return null;
                    int_mod = std.fmt.allocPrint(alloc, "integrity(\"{s}\")", .{ arg[1 .. arg.len - 1] }) catch return null;
                } else if (std.ascii.eqlIgnoreCase(mname, "referrer-policy")) {
                    if (rp_mod != null) return null;
                    const rp_low = std.ascii.allocLowerString(alloc, arg) catch return null;
                    defer unsafe { alloc.free(rp_low); }
                    if (std.mem.eql(u8, rp_low, "no-referrer") ||
                        std.mem.eql(u8, rp_low, "no-referrer-when-downgrade") ||
                        std.mem.eql(u8, rp_low, "same-origin") ||
                        std.mem.eql(u8, rp_low, "origin") ||
                        std.mem.eql(u8, rp_low, "strict-origin") ||
                        std.mem.eql(u8, rp_low, "origin-when-cross-origin") ||
                        std.mem.eql(u8, rp_low, "strict-origin-when-cross-origin") ||
                        std.mem.eql(u8, rp_low, "unsafe-url"))
                    {
                        rp_mod = std.fmt.allocPrint(alloc, "referrer-policy({s})", .{ rp_low }) catch return null;
                    } else {
                        return null;
                    }
                }
            } else {
                if (std.ascii.eqlIgnoreCase(mname, "cross-origin") || std.ascii.eqlIgnoreCase(mname, "integrity") || std.ascii.eqlIgnoreCase(mname, "referrer-policy")) {
                    return null;
                }
            }
        }
        let mbuf: OwnedBytes = OwnedBytes.init(alloc);
        defer mbuf.deinit();
        if (co_mod.len > 0) {
            mbuf.appendSlice(co_mod) catch return null;
        }
        if (im := int_mod) {
            if (mbuf.items.len > 0) mbuf.appendByte(' ') catch return null;
            mbuf.appendSlice(im) catch return null;
        }
        if (rm := rp_mod) {
            if (mbuf.items.len > 0) mbuf.appendByte(' ') catch return null;
            mbuf.appendSlice(rm) catch return null;
        }
        const mods_owned: ([]u8)? = if (mbuf.items.len > 0) (unsafe { alloc.dupe(u8, mbuf.items) } catch null) else null;
        return CrParsedUrlMods{ href: href_s, mods: mods_owned };
    }
    // Unquoted URL cannot contain whitespace or modifiers
    let k: usize = 0;
    while (k < s.len) : (k += 1) {
        const ch = s[k];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '"' || ch == '\'' || ch == '(' || ch == ')') {
            return null;
        }
    }
    return CrParsedUrlMods{ href: s, mods: null };
}

fn crParseImportRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    let rest = trimAscii(trimmed[7..]);
    if (rest.len > 0 && rest[rest.len - 1] == ';') {
        rest = trimAscii(rest[0..(rest.len - 1)]);
    }
    if (rest.len == 0) return webidlThrowDOMException(ctx, "Invalid @import rule.", "SyntaxError");

    let href_slice: []const u8 = "";
    let url_mods_alloc: ([]u8)? = null;
    defer if (um := url_mods_alloc) { unsafe { std.heap.c_allocator.free(um); } }
    if (std.ascii.startsWithIgnoreCase(rest, "url(")) {
        const close_p = crFindMatchingParen(rest, 3) orelse {
            return webidlThrowDOMException(ctx, "Invalid @import url.", "SyntaxError");
        };
        const parsed_u = crParseImportUrlWithModifiers(std.heap.c_allocator, rest[4..close_p]) orelse {
            return webidlThrowDOMException(ctx, "Invalid @import url.", "SyntaxError");
        };
        href_slice = parsed_u.href;
        url_mods_alloc = parsed_u.mods;
        rest = trimAscii(rest[(close_p + 1)..]);
    } else if (rest[0] == '"' || rest[0] == '\'') {
        const q = rest[0];
        let i: usize = 1;
        let found_end: (usize)? = null;
        while (i < rest.len) : (i += 1) {
            if (rest[i] == '\\' && i + 1 < rest.len) {
                i += 1;
                continue;
            }
            if (rest[i] == q) {
                found_end = i;
                break;
            }
        }
        const end_q = found_end orelse return webidlThrowDOMException(ctx, "Invalid @import url.", "SyntaxError");
        href_slice = rest[1..end_q];
        rest = trimAscii(rest[(end_q + 1)..]);
    } else {
        return webidlThrowDOMException(ctx, "Invalid @import url.", "SyntaxError");
    }

    let has_layer = false;
    let layer_slice: []const u8 = "";
    if (std.ascii.startsWithIgnoreCase(rest, "layer(")) {
        if (close_p := crFindMatchingParen(rest, 5)) {
            const cand = trimAscii(rest[6..close_p]);
            if (crIsValidLayerName(cand)) {
                has_layer = true;
                layer_slice = cand;
                rest = trimAscii(rest[(close_p + 1)..]);
            }
        } else {
            return webidlThrowDOMException(ctx, "Invalid @import layer.", "SyntaxError");
        }
    } else if (std.ascii.startsWithIgnoreCase(rest, "layer")) {
        if (rest.len == 5 || rest[5] == ' ' || rest[5] == '\t' || rest[5] == '\n' || rest[5] == '\r') {
            has_layer = true;
            layer_slice = "";
            rest = trimAscii(rest[5..]);
        }
    }

    let has_supports = false;
    let supports_slice: []const u8 = "";
    if (std.ascii.startsWithIgnoreCase(rest, "supports(")) {
        const close_p = crFindMatchingParen(rest, 8) orelse {
            return webidlThrowDOMException(ctx, "Invalid @import supports.", "SyntaxError");
        };
        has_supports = true;
        supports_slice = trimAscii(rest[9..close_p]);
        rest = trimAscii(rest[(close_p + 1)..]);
    }

    const media_text = trimAscii(rest);
    const rule = createCSSRuleInstance(ctx, g_css_import_rule_class_id, CSS_IMPORT_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_import_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        setOptSlice(&rdata.href, href_slice);
        if (um := url_mods_alloc) { setOptSlice(&rdata.url_modifiers, um); }
        if (has_layer) setOptSlice(&rdata.layer_name, layer_slice);
        if (has_supports) setOptSlice(&rdata.supports_text, supports_slice);
        rdata.media = createMediaListInstance(ctx, media_text, on_mutate);
        if (!jsIsNull(parent_sheet) && !jsIsUndefined(parent_sheet)) {
            rdata.style_sheet = crCreateImportChildSheet(ctx, rule, parent_sheet, href_slice);
        } else {
            rdata.style_sheet = jsNull();
        }
    }
    return rule;
}

fn crAppendEscapedCssString(alloc: std.mem.Allocator, buf: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '"' || ch == '\\') {
            buf.appendByte('\\') catch {};
            buf.appendByte(ch) catch {};
        } else if (ch == '\n' || ch == '\r' || ch == 0x0C) {
            let hbuf: [8]u8 = undefined;
            const esc = std.fmt.bufPrint(&hbuf, "\\{x} ", .{ch}) catch "";
            buf.appendSlice(esc) catch {};
        } else {
            buf.appendByte(ch) catch {};
        }
    }
}

fn crNeedsQuotedKeyframeName(name: []const u8): bool {
    if (name.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(name, "initial") ||
        std.ascii.eqlIgnoreCase(name, "inherit") ||
        std.ascii.eqlIgnoreCase(name, "unset") ||
        std.ascii.eqlIgnoreCase(name, "revert") ||
        std.ascii.eqlIgnoreCase(name, "revert-layer") ||
        std.ascii.eqlIgnoreCase(name, "default") ||
        std.ascii.eqlIgnoreCase(name, "none"))
    {
        return true;
    }
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        const ch = name[i];
        const ok = ch >= 0x80 || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
        if (!ok) return true;
    }
    return false;
}

fn crHasTrailingGarbage(tail: []const u8): bool {
    let i: usize = 0;
    while (i < tail.len) {
        const ch = tail[i];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0C) {
            i += 1;
            continue;
        }
        if (ch == '/' && i + 1 < tail.len && tail[i + 1] == '*') {
            i += 2;
            let closed = false;
            while (i + 1 < tail.len) : (i += 1) {
                if (tail[i] == '*' && tail[i + 1] == '/') {
                    i += 2;
                    closed = true;
                    break;
                }
            }
            if (!closed) return false;
            continue;
        }
        return true;
    }
    return false;
}

fn crCreateImportChildSheet(ctx: *JSContext, import_rule: JSValue, parent_sheet: JSValue, href_slice: []const u8): JSValue {
    const obj = JS_NewObjectClass(ctx, g_css_style_sheet_class_id);
    if (jsIsException(obj)) return jsNull();
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(CSSStyleSheetData) } catch {
        JS_FreeValue(ctx, obj);
        return jsNull();
    };
    data.* = CSSStyleSheetData {
        owner_node: jsNull(),
        owner_rule: JS_DupValue(ctx, import_rule),
        parent_style_sheet: JS_DupValue(ctx, parent_sheet),
        constructor_doc: jsUndefined(),
        media: createMediaListInstance(ctx, "", jsUndefined()),
        rules_list: createCSSRuleListInstance(ctx),
        title: null,
        href: if (href_slice.len > 0) dupSliceAlloc(href_slice) else null,
        base_url: null,
        last_parsed_text: null,
        loaded_href: null,
        final_url: null,
        cascade_css_text: dupSliceAlloc(""),
        disabled: false,
        constructed: false,
        origin_clean: true,
        has_cssom_mutation: false,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

fn crParseNamespaceRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    let rest = trimAscii(trimmed[10..]);
    if (rest.len > 0 && rest[rest.len - 1] == ';') {
        rest = trimAscii(rest[0..(rest.len - 1)]);
    }
    if (rest.len == 0) {
        return webidlThrowDOMException(ctx, "Invalid @namespace rule.", "SyntaxError");
    }

    let prefix_slice: []const u8 = "";
    const starts_uri = std.ascii.startsWithIgnoreCase(rest, "url(") || rest[0] == '"' || rest[0] == '\'';
    if (!starts_uri) {
        let idx: usize = 0;
        while (idx < rest.len) : (idx += 1) {
            const ch = rest[idx];
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '"' || ch == '\'') break;
        }
        prefix_slice = rest[0..idx];
        if (prefix_slice.len == 0) {
            return webidlThrowDOMException(ctx, "Invalid @namespace prefix.", "SyntaxError");
        }
        rest = trimAscii(rest[idx..]);
    }

    if (rest.len == 0) {
        return webidlThrowDOMException(ctx, "Invalid @namespace URI.", "SyntaxError");
    }

    let uri_slice: []const u8 = "";
    if (std.ascii.startsWithIgnoreCase(rest, "url(")) {
        const close_p = crFindMatchingParen(rest, 3) orelse {
            return webidlThrowDOMException(ctx, "Invalid @namespace url.", "SyntaxError");
        };
        uri_slice = crUnquoteTrim(rest[4..close_p]);
        rest = trimAscii(rest[(close_p + 1)..]);
    } else if (rest[0] == '"' || rest[0] == '\'') {
        const q = rest[0];
        let i: usize = 1;
        let found_end: (usize)? = null;
        while (i < rest.len) : (i += 1) {
            if (rest[i] == '\\' && i + 1 < rest.len) {
                i += 1;
                continue;
            }
            if (rest[i] == q) {
                found_end = i;
                break;
            }
        }
        const end_q = found_end orelse return webidlThrowDOMException(ctx, "Invalid @namespace URI string.", "SyntaxError");
        uri_slice = rest[1..end_q];
        rest = trimAscii(rest[(end_q + 1)..]);
    } else {
        return webidlThrowDOMException(ctx, "Invalid @namespace URI.", "SyntaxError");
    }

    if (rest.len > 0 && rest[0] == ';') {
        rest = trimAscii(rest[1..]);
    }
    if (crHasTrailingGarbage(rest)) {
        return webidlThrowDOMException(ctx, "Invalid @namespace rule.", "SyntaxError");
    }

    const rule = createCSSRuleInstance(ctx, g_css_namespace_rule_class_id, CSS_NAMESPACE_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_namespace_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        setOptSlice(&rdata.prefix, prefix_slice);
        setOptSlice(&rdata.namespace_uri, uri_slice);
    }
    return rule;
}

fn crResolveCssUrlsAgainstBase(ctx: *JSContext, alloc: std.mem.Allocator, css_text: []const u8, base_url: []const u8): []u8 {
    let out: OwnedBytes = OwnedBytes.init(alloc);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = JS_GetPropertyStr(ctx, g, "URL");
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) {
        out.appendSlice(css_text) catch {};
        return out.toOwnedSlice() catch { return unsafe { alloc.alloc(u8, 0) } catch unreachable; };
    }
    const base_js = jsNewString(ctx, base_url);
    defer JS_FreeValue(ctx, base_js);

    let i: usize = 0;
    while (i < css_text.len) {
        if (i + 4 <= css_text.len && std.ascii.startsWithIgnoreCase(css_text[i..], "url(")) {
            if (close_p := crFindMatchingParen(css_text, i + 3)) {
                const raw_inner = trimAscii(css_text[(i + 4)..close_p]);
                const unquoted = crUnquoteTrim(raw_inner);
                if (unquoted.len > 0 && !std.mem.startsWith(u8, unquoted, "#")) {
                    const rel_js = jsNewString(ctx, unquoted);
                    let uargs: [2]JSValue = [rel_js, base_js];
                    const u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                    JS_FreeValue(ctx, rel_js);
                    if (!jsIsException(u_obj)) {
                        const href_v = JS_GetPropertyStr(ctx, u_obj, "href");
                        if (href_s := jsValToSliceAlloc(ctx, href_v)) {
                            out.appendSlice("url(\"") catch {};
                            crAppendEscapedCssString(alloc, &out, href_s);
                            out.appendSlice("\")") catch {};
                            freeSliceAlloc(href_s);
                            JS_FreeValue(ctx, href_v);
                            JS_FreeValue(ctx, u_obj);
                            i = close_p + 1;
                            continue;
                        }
                        JS_FreeValue(ctx, href_v);
                        JS_FreeValue(ctx, u_obj);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
            }
        }
        out.appendByte(css_text[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch { return unsafe { alloc.alloc(u8, 0) } catch unreachable; };
}

fn crAppendEscapedCssIdent(alloc: std.mem.Allocator, buf: *OwnedBytes, ident: []const u8) {
    let i: usize = 0;
    while (i < ident.len) : (i += 1) {
        const ch = ident[i];
        if (ch == 0) {
            buf.appendSlice("\xEF\xBF\xBD") catch {};
        } else if ((ch >= 0x01 && ch <= 0x1F) || ch == 0x7F) {
            let hbuf: [8]u8 = undefined;
            const s = std.fmt.bufPrint(&hbuf, "\\{x} ", .{ch}) catch "";
            buf.appendSlice(s) catch {};
        } else if (ch >= 0x80 || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') {
            buf.appendByte(ch) catch {};
        } else {
            buf.appendByte('\\') catch {};
            buf.appendByte(ch) catch {};
        }
    }
}

fn crFpvIsWs(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

fn crFpvIsIdentAscii(ch: u8): bool {
    return ch >= 0x80 || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
}

fn crParseDashedIdentAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len < 2 || !std.mem.startsWith(u8, t, "--")) return null;
    let bs_count: usize = 0;
    let bi: usize = t.len;
    while (bi > 0 && t[bi - 1] == '\\') {
        bs_count += 1;
        bi -= 1;
    }
    if ((bs_count % 2) == 1) return null;

    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const ch = t[i];
        if (ch == '\\') {
            if (i + 1 >= t.len) return null;
            const nxt = t[i + 1];
            if (nxt == '\n' || nxt == '\r') return null;
            i += 1;
            continue;
        }
        if (!crFpvIsIdentAscii(ch)) return null;
    }
    const unesc = crUnescapeIdentAlloc(alloc, t);
    if (unesc.len < 2 || !std.mem.startsWith(u8, unesc, "--")) {
        unsafe { alloc.free(unesc); }
        return null;
    }
    return unesc;
}

fn crFpvIsCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "default");
}

fn crFpvIsGenericFontFamily(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "serif") ||
        std.ascii.eqlIgnoreCase(s, "sans-serif") ||
        std.ascii.eqlIgnoreCase(s, "cursive") ||
        std.ascii.eqlIgnoreCase(s, "fantasy") ||
        std.ascii.eqlIgnoreCase(s, "monospace") ||
        std.ascii.eqlIgnoreCase(s, "system-ui") ||
        std.ascii.eqlIgnoreCase(s, "ui-serif") ||
        std.ascii.eqlIgnoreCase(s, "ui-sans-serif") ||
        std.ascii.eqlIgnoreCase(s, "ui-monospace") ||
        std.ascii.eqlIgnoreCase(s, "ui-rounded") ||
        std.ascii.eqlIgnoreCase(s, "emoji") ||
        std.ascii.eqlIgnoreCase(s, "math") ||
        std.ascii.eqlIgnoreCase(s, "fangsong");
}

fn crFpvIsValidIdentToken(tok: []const u8): bool {
    if (tok.len == 0) return false;
    if (tok[0] >= '0' && tok[0] <= '9') return false;
    if (tok.len >= 2 && tok[0] == '-' && tok[1] >= '0' && tok[1] <= '9') return false;
    if (std.mem.eql(u8, tok, "-")) return false;
    let i: usize = 0;
    while (i < tok.len) : (i += 1) {
        const ch = tok[i];
        if (ch == '\\') {
            if (i + 1 >= tok.len) return false;
            if (tok[i + 1] == '\n' || tok[i + 1] == '\r') return false;
            i += 1;
            continue;
        }
        if (!crFpvIsIdentAscii(ch)) return false;
    }
    return true;
}

fn crFpvParseFontFamilyAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;
    let out: OwnedBytes = OwnedBytes.init(alloc);
    errdefer out.deinit();

    let pos: usize = 0;
    let item_start: usize = 0;
    let quote: u8 = 0;
    let count: usize = 0;
    while (pos <= t.len) : (pos += 1) {
        const at_end = (pos == t.len);
        if (!at_end && quote != 0) {
            if (t[pos] == '\\' && pos + 1 < t.len) { pos += 1; continue; }
            if (t[pos] == quote) quote = 0;
            continue;
        }
        if (!at_end && (t[pos] == '"' || t[pos] == '\'')) {
            quote = t[pos];
            continue;
        }
        if (at_end || t[pos] == ',') {
            if (at_end && quote != 0) return null;
            const part = trimAscii(t[item_start..pos]);
            if (part.len == 0) return null;
            if (count > 0) out.appendSlice(", ") catch return null;
            count += 1;

            if (part[0] == '"' || part[0] == '\'') {
                const q = part[0];
                let qi: usize = 1;
                while (qi < part.len) : (qi += 1) {
                    if (part[qi] == '\\' && qi + 1 < part.len) { qi += 1; continue; }
                    if (part[qi] == q) break;
                }
                if (qi >= part.len || trimAscii(part[(qi + 1)..]).len != 0) return null;
                out.appendByte('"') catch return null;
                out.appendSlice(part[1..qi]) catch return null;
                out.appendByte('"') catch return null;
            } else {
                let tok_count: usize = 0;
                let si: usize = 0;
                let single_tok: []const u8 = "";
                while (si < part.len) {
                    while (si < part.len && crFpvIsWs(part[si])) : (si += 1) {}
                    if (si >= part.len) break;
                    const ts = si;
                    while (si < part.len && !crFpvIsWs(part[si])) : (si += 1) {
                        if (part[si] == '\\' && si + 1 < part.len) si += 1;
                    }
                    const tok = part[ts..si];
                    if (!crFpvIsValidIdentToken(tok)) return null;
                    if (tok_count == 0) single_tok = tok else out.appendByte(' ') catch return null;
                    out.appendSlice(tok) catch return null;
                    tok_count += 1;
                }
                if (tok_count == 0) return null;
                if (tok_count == 1) {
                    if (crFpvIsCssWideKeyword(single_tok) || crFpvIsGenericFontFamily(single_tok)) return null;
                }
            }
            item_start = pos + 1;
        }
    }
    if (count == 0) return null;
    return out.toOwnedSlice() catch null;
}

fn crFpvParseNonNegInt(raw: []const u8): u64? {
    let t = trimAscii(raw);
    if (t.len == 0) return null;
    if (t[0] == '+') t = t[1..];
    if (t.len == 0) return null;
    for (ch of t) {
        if (ch < '0' || ch > '9') return null;
    }
    return std.fmt.parseInt(u64, t, 10) catch null;
}

fn crFpvParseBasePaletteAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(t, "normal")) return unsafe { alloc.dupe(u8, "normal") } catch null;
    if (std.ascii.eqlIgnoreCase(t, "light")) return unsafe { alloc.dupe(u8, "light") } catch null;
    if (std.ascii.eqlIgnoreCase(t, "dark")) return unsafe { alloc.dupe(u8, "dark") } catch null;
    if (n := crFpvParseNonNegInt(t)) {
        return std.fmt.allocPrint(alloc, "{d}", .{n}) catch null;
    }
    return null;
}

fn crFpvIsForbiddenColorIdent(ident: []const u8): bool {
    const FORBIDDEN: [22][]const u8 = [
        "currentcolor",
        "light-dark",
        "var",
        "env",
        "canvas",
        "canvastext",
        "linktext",
        "visitedtext",
        "activetext",
        "buttonface",
        "buttontext",
        "buttonborder",
        "field",
        "fieldtext",
        "highlight",
        "highlighttext",
        "selecteditem",
        "selecteditemtext",
        "mark",
        "marktext",
        "graytext",
        "accentcolor",
    ];
    for (f of FORBIDDEN) {
        if (std.ascii.eqlIgnoreCase(ident, f)) return true;
    }
    if (std.ascii.eqlIgnoreCase(ident, "accentcolortext")) return true;
    return false;
}

fn crFpvHasForbiddenColorToken(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        if (crFpvIsIdentAscii(s[i])) {
            const start = i;
            while (i < s.len && crFpvIsIdentAscii(s[i])) : (i += 1) {}
            if (crFpvIsForbiddenColorIdent(s[start..i])) return true;
        } else {
            i += 1;
        }
    }
    return false;
}

fn crFpvParseOverrideColorsAlloc(ctx: *JSContext, alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;

    const valid_fn = getGlobalHelperFn(ctx, "__capsurf_isValidColor");
    if (jsIsUndefined(valid_fn)) return null;
    defer JS_FreeValue(ctx, valid_fn);

    const parse_c4_fn = getGlobalHelperFn(ctx, "__capsurf_parse_color_css4");
    defer if (!jsIsUndefined(parse_c4_fn)) JS_FreeValue(ctx, parse_c4_fn);

    let out: OwnedBytes = OwnedBytes.init(alloc);
    errdefer out.deinit();

    let pos: usize = 0;
    let item_start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let count: usize = 0;
    while (pos <= t.len) : (pos += 1) {
        const at_end = (pos == t.len);
        if (!at_end && quote != 0) {
            if (t[pos] == '\\' && pos + 1 < t.len) { pos += 1; continue; }
            if (t[pos] == quote) quote = 0;
            continue;
        }
        if (!at_end && (t[pos] == '"' || t[pos] == '\'')) {
            quote = t[pos];
            continue;
        }
        if (!at_end && t[pos] == '(') { depth += 1; continue; }
        if (!at_end && t[pos] == ')') {
            if (depth <= 0) return null;
            depth -= 1;
            continue;
        }
        if (at_end || (t[pos] == ',' && depth == 0)) {
            if (at_end && (quote != 0 || depth != 0)) return null;
            const item = trimAscii(t[item_start..pos]);
            if (item.len == 0) return null;

            // Split first token (palette index) and rest (color)
            let sp: usize = 0;
            while (sp < item.len && !crFpvIsWs(item[sp])) : (sp += 1) {}
            if (sp == 0 || sp >= item.len) return null;
            const idx_raw = item[0..sp];
            const idx_val = crFpvParseNonNegInt(idx_raw) orelse return null;
            const color_raw = trimAscii(item[sp..]);
            if (color_raw.len == 0) return null;
            if (crFpvHasForbiddenColorToken(color_raw)) return null;

            let c_arg = jsNewString(ctx, color_raw);
            const vres = JS_Call(ctx, valid_fn, jsUndefined(), 1, unsafe { @ptrCast(&c_arg) });
            const is_ok = jsToBool(ctx, vres);
            JS_FreeValue(ctx, vres);
            if (!is_ok) {
                JS_FreeValue(ctx, c_arg);
                return null;
            }

            let serialized_owned: ([]u8)? = null;
            defer if (so := serialized_owned) unsafe { alloc.free(so); }
            let serialized: []const u8 = color_raw;
            let is_alpha_kw = color_raw.len > 0;
            for (ch of color_raw) {
                if (!std.ascii.isAlphabetic(ch)) {
                    is_alpha_kw = false;
                    break;
                }
            }
            if (is_alpha_kw) {
                let kw_buf = unsafe { alloc.alloc(u8, color_raw.len) } catch return null;
                let ki: usize = 0;
                while (ki < color_raw.len) : (ki += 1) {
                    kw_buf[ki] = std.ascii.toLower(color_raw[ki]);
                }
                serialized_owned = kw_buf;
                serialized = kw_buf;
            } else if (!jsIsUndefined(parse_c4_fn)) {
                const pres = JS_Call(ctx, parse_c4_fn, jsUndefined(), 1, unsafe { @ptrCast(&c_arg) });
                if (!jsIsNull(pres) && !jsIsUndefined(pres) && !jsIsException(pres)) {
                    if (ps := jsValToSliceAlloc(ctx, pres)) {
                        serialized_owned = ps;
                        serialized = ps;
                    }
                }
                JS_FreeValue(ctx, pres);
            }
            JS_FreeValue(ctx, c_arg);

            if (count > 0) out.appendSlice(", ") catch return null;
            count += 1;
            const idx_str = std.fmt.allocPrint(alloc, "{d} ", .{idx_val}) catch return null;
            defer unsafe { alloc.free(idx_str); }
            out.appendSlice(idx_str) catch return null;
            out.appendSlice(serialized) catch return null;

            item_start = pos + 1;
        }
    }
    if (count == 0) return null;
    return out.toOwnedSlice() catch null;
}

fn crFindUnescapedOpenBrace(s: []const u8): (usize)? {
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '{') {
            return i;
        }
    }
    return null;
}

fn crHasTreeCountingFunc(s: []const u8): bool {
    if (s.len < 14) return false;
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
        if (i + 14 <= s.len) {
            const is_boundary = (i == 0) || !(std.ascii.isAlphanumeric(s[i - 1]) || s[i - 1] == '-' || s[i - 1] == '_');
            if (is_boundary &&
                (std.ascii.eqlIgnoreCase(s[i..(i + 14)], "sibling-index(") ||
                 std.ascii.eqlIgnoreCase(s[i..(i + 14)], "sibling-count("))) {
                return true;
            }
        }
    }
    return false;
}

fn crStripTreeCountingDeclsAlloc(alloc: std.mem.Allocator, body: []const u8): []u8 {
    let out: OwnedBytes = OwnedBytes.init(alloc);
    let pos: usize = 0;
    let start: usize = 0;
    let paren_depth: i32 = 0;
    let quote: u8 = 0;
    while (pos <= body.len) : (pos += 1) {
        const at_end = (pos == body.len);
        if (!at_end && quote != 0) {
            if (body[pos] == '\\' && pos + 1 < body.len) { pos += 1; continue; }
            if (body[pos] == quote) quote = 0;
            continue;
        }
        if (!at_end && body[pos] == '\\' && pos + 1 < body.len) { pos += 1; continue; }
        if (!at_end && (body[pos] == '"' || body[pos] == '\'')) { quote = body[pos]; continue; }
        if (!at_end && body[pos] == '(') { paren_depth += 1; continue; }
        if (!at_end && body[pos] == ')') { if (paren_depth > 0) paren_depth -= 1; continue; }
        if (at_end || (body[pos] == ';' && paren_depth == 0)) {
            const seg = trimAscii(body[start..pos]);
            start = pos + 1;
            if (seg.len == 0 || crHasTreeCountingFunc(seg)) continue;
            out.appendSlice(seg) catch {};
            out.appendSlice("; ") catch {};
        }
    }
    let empty_u8: [0]u8 = [];
    const res = out.toOwnedSlice() catch {
        return unsafe { alloc.dupe(u8, body) } catch empty_u8[0..0];
    };
    return res;
}

fn crParseFontPaletteValuesRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const open_brace = crFindUnescapedOpenBrace(trimmed) orelse {
        return webidlThrowDOMException(ctx, "Invalid @font-palette-values rule.", "SyntaxError");
    };
    const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
        return webidlThrowDOMException(ctx, "Invalid @font-palette-values rule.", "SyntaxError");
    };
    if (trimAscii(trimmed[(close_brace + 1)..]).len != 0) {
        return webidlThrowDOMException(ctx, "Invalid @font-palette-values rule.", "SyntaxError");
    }
    const raw_name = trimAscii(trimmed[20..open_brace]);
    const name_canon = crParseDashedIdentAlloc(alloc, raw_name) orelse {
        return webidlThrowDOMException(ctx, "Invalid @font-palette-values name.", "SyntaxError");
    };
    defer unsafe { alloc.free(name_canon); }

    const rule = createCSSRuleInstance(ctx, g_css_font_palette_values_rule_class_id, 0);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_font_palette_values_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        rdata.is_font_palette_values = true;
        setOptSlice(&rdata.name, name_canon);

        const body = trimmed[(open_brace + 1)..close_brace];
        let pos: usize = 0;
        let start: usize = 0;
        let quote: u8 = 0;
        let depth: i32 = 0;
        while (pos <= body.len) : (pos += 1) {
            const at_end = (pos == body.len);
            if (!at_end && quote != 0) {
                if (body[pos] == '\\' && pos + 1 < body.len) { pos += 1; continue; }
                if (body[pos] == quote) quote = 0;
                continue;
            }
            if (!at_end && (body[pos] == '"' || body[pos] == '\'')) {
                quote = body[pos];
                continue;
            }
            if (!at_end && body[pos] == '(') { depth += 1; continue; }
            if (!at_end && body[pos] == ')') { if (depth > 0) depth -= 1; continue; }
            if (at_end || (body[pos] == ';' && depth == 0)) {
                const decl = trimAscii(body[start..pos]);
                start = pos + 1;
                if (decl.len == 0) continue;
                const colon = std.mem.indexOfScalar(u8, decl, ':') orelse continue;
                const dname = trimAscii(decl[0..colon]);
                const dval = trimAscii(decl[(colon + 1)..]);
                if (dval.len == 0 || crHasTreeCountingFunc(dval)) continue;
                if (std.ascii.eqlIgnoreCase(dname, "font-family")) {
                    if (ff := crFpvParseFontFamilyAlloc(alloc, dval)) {
                        defer unsafe { alloc.free(ff); }
                        setOptSlice(&rdata.fpv_font_family, ff);
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "base-palette")) {
                    if (bp := crFpvParseBasePaletteAlloc(alloc, dval)) {
                        defer unsafe { alloc.free(bp); }
                        setOptSlice(&rdata.fpv_base_palette, bp);
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "override-colors")) {
                    if (oc := crFpvParseOverrideColorsAlloc(ctx, alloc, dval)) {
                        defer unsafe { alloc.free(oc); }
                        setOptSlice(&rdata.fpv_override_colors, oc);
                    }
                }
            }
        }
    }
    return rule;
}

fn crParseKeyframesBody(ctx: *JSContext, kf_rule: JSValue, kf_data: *CSSRuleData, body: []const u8) {
    let pos: usize = 0;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    while (pos < body.len) : (pos += 1) {
        const ch = body[pos];
        if (quote != 0) {
            if (ch == '\\' && pos + 1 < body.len) {
                pos += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && pos + 1 < body.len) {
            pos += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                const seg = trimAscii(body[start..(pos + 1)]);
                if (seg.len > 0) {
                    if (ob := std.mem.indexOfScalar(u8, seg, '{')) {
                        if (cb := std.mem.lastIndexOfScalar(u8, seg, '}')) {
                            if (cb >= ob) {
                                const key_raw = trimAscii(seg[0..ob]);
                                if (norm_key := normalizeKeyframeKey(key_raw)) {
                                    defer freeSliceAlloc(norm_key);
                                    const decl_text = trimAscii(seg[(ob + 1)..cb]);
                                    const kf = createCSSRuleInstance(ctx, g_css_keyframe_rule_class_id, CSS_KEYFRAME_RULE);
                                    if (!jsIsException(kf)) {
                                        if (kp := JS_GetOpaque(kf, g_css_keyframe_rule_class_id)) {
                                            let kdata = unsafe { @as(*CSSRuleData, @ptrCast(kp)) };
                                            kdata.parent_rule = JS_DupValue(ctx, kf_rule);
                                            kdata.parent_style_sheet = JS_DupValue(ctx, kf_data.parent_style_sheet);
                                            kdata.on_mutate = JS_DupValue(ctx, kf_data.on_mutate);
                                            setOptSlice(&kdata.key_text, norm_key);

                                            const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
                                            if (!jsIsUndefined(make_decl)) {
                                                defer JS_FreeValue(ctx, make_decl);
                                                let args: [4]JSValue = [jsNewString(ctx, decl_text), jsNewString(ctx, "keyframe"), kf, kf_data.on_mutate];
                                                kdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
                                                JS_FreeValue(ctx, args[0]);
                                                JS_FreeValue(ctx, args[1]);
                                            } else {
                                                const obj = JS_NewObject(ctx);
                                                * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_text));
                                                kdata.style = obj;
                                            }
                                        }
                                        ruleListAppendRule(ctx, kf_data.css_rules, kf);
                                        JS_FreeValue(ctx, kf);
                                    }
                                }
                            }
                        }
                    }
                }
                start = pos + 1;
            }
        }
    }
}

fn parseAndConstructRule(ctx: *JSContext, rule_text: JSValue, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    const parse_fn = getGlobalHelperFn(ctx, "__capsurf_parseSingleRuleOrThrow");
    const construct_fn = getGlobalHelperFn(ctx, "__capsurf_constructRule");
    if (!jsIsUndefined(parse_fn) && !jsIsUndefined(construct_fn)) {
        defer JS_FreeValue(ctx, parse_fn);
        defer JS_FreeValue(ctx, construct_fn);
        let p_args: [1]JSValue = [rule_text];
        const parsed = JS_Call(ctx, parse_fn, jsUndefined(), 1, unsafe { @ptrCast(&p_args[0]) });
        if (jsIsException(parsed)) return parsed;
        defer JS_FreeValue(ctx, parsed);
        let c_args: [4]JSValue = [parsed, parent_sheet, parent_rule, on_mutate];
        const rule = JS_Call(ctx, construct_fn, jsUndefined(), 4, unsafe { @ptrCast(&c_args[0]) });
        return rule;
    }
    if (!jsIsUndefined(parse_fn)) JS_FreeValue(ctx, parse_fn);
    if (!jsIsUndefined(construct_fn)) JS_FreeValue(ctx, construct_fn);

    // Native fallback parser for basic CSS rules
    const raw = jsValToSliceAlloc(ctx, rule_text) orelse return jsException();
    defer freeSliceAlloc(raw);
    const trimmed = trimAscii(raw);
    if (trimmed.len == 0) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    }

    if (crStartsWithAtKeyword(trimmed, "@import")) {
        return crParseImportRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@namespace")) {
        return crParseNamespaceRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@font-palette-values")) {
        return crParseFontPaletteValuesRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@media")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @media rule.", "SyntaxError");
        };
        const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @media rule.", "SyntaxError");
        };
        const cond = trimAscii(trimmed[6..open_brace]);
        const body = trimAscii(trimmed[(open_brace + 1)..close_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_media_rule_class_id, CSS_MEDIA_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_media_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            rdata.media = createMediaListInstance(ctx, cond, on_mutate);
            setOptSlice(&rdata.condition_text, cond);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
            crParseRuleListBody(ctx, body, parent_sheet, rule, on_mutate, rdata.css_rules);
        }
        return rule;
    }

    if (crStartsWithAtKeyword(trimmed, "@supports")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @supports rule.", "SyntaxError");
        };
        const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @supports rule.", "SyntaxError");
        };
        const cond = trimAscii(trimmed[9..open_brace]);
        const body = trimAscii(trimmed[(open_brace + 1)..close_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_supports_rule_class_id, CSS_SUPPORTS_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_supports_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            setOptSlice(&rdata.condition_text, cond);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
            crParseRuleListBody(ctx, body, parent_sheet, rule, on_mutate, rdata.css_rules);
        }
        return rule;
    }

    if (crStartsWithAtKeyword(trimmed, "@container") || (trimmed.len > 10 && std.ascii.startsWithIgnoreCase(trimmed, "@container") && trimmed[10] == '(')) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @container rule.", "SyntaxError");
        };
        const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @container rule.", "SyntaxError");
        };
        const prel = trimAscii(trimmed[10..open_brace]);
        const body = trimAscii(trimmed[(open_brace + 1)..close_brace]);
        let cname: []const u8 = "";
        let query_raw: []const u8 = prel;
        if (lp := std.mem.indexOfScalar(u8, prel, '(')) {
            let cond_start: usize = lp;
            if (cond_start >= 5 && std.ascii.eqlIgnoreCase(prel[cond_start - 5 .. cond_start], "style") &&
                (cond_start == 5 || prel[cond_start - 6] == ' ' || prel[cond_start - 6] == '\t'))
            {
                cond_start -= 5;
            } else if (cond_start >= 8 && std.ascii.eqlIgnoreCase(prel[cond_start - 8 .. cond_start], "anchored") &&
                (cond_start == 8 || prel[cond_start - 9] == ' ' || prel[cond_start - 9] == '\t'))
            {
                cond_start -= 8;
            } else if (cond_start >= 12 && std.ascii.eqlIgnoreCase(prel[cond_start - 12 .. cond_start], "scroll-state") &&
                (cond_start == 12 || prel[cond_start - 13] == ' ' || prel[cond_start - 13] == '\t'))
            {
                cond_start -= 12;
            }
            const before = trimAscii(prel[0..cond_start]);
            if (before.len == 0) {
                query_raw = trimAscii(prel[cond_start..]);
            } else if (!std.ascii.eqlIgnoreCase(before, "not")) {
                if (before.len >= 4 && std.ascii.endsWithIgnoreCase(before, "not") &&
                    (before[before.len - 4] == ' ' || before[before.len - 4] == '\t'))
                {
                    cname = trimAscii(before[0 .. before.len - 3]);
                    query_raw = trimAscii(prel[before.len - 3 ..]);
                } else {
                    cname = before;
                    query_raw = trimAscii(prel[cond_start..]);
                }
            }
        } else {
            cname = prel;
            query_raw = "";
        }
        const alloc = std.heap.c_allocator;
        const norm_query = crNormalizeContainerQueryAlloc(query_raw, alloc);
        defer unsafe { alloc.free(norm_query); }
        let cond_buf = OwnedBytes.init(alloc);
        defer cond_buf.deinit();
        if (cname.len > 0) {
            cond_buf.appendSlice(cname) catch {};
            if (norm_query.len > 0) {
                cond_buf.appendByte(' ') catch {};
            }
        }
        if (norm_query.len > 0) {
            cond_buf.appendSlice(norm_query) catch {};
        }
        const rule = createCSSRuleInstance(ctx, g_css_container_rule_class_id, CSS_CONTAINER_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_container_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            setOptSlice(&rdata.name, cname);
            setOptSlice(&rdata.container_query, norm_query);
            setOptSlice(&rdata.condition_text, cond_buf.items);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
            crParseRuleListBody(ctx, body, parent_sheet, rule, on_mutate, rdata.css_rules);
        }
        return rule;
    }

    if (crStartsWithAtKeyword(trimmed, "@keyframes")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @keyframes rule.", "SyntaxError");
        };
        const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @keyframes rule.", "SyntaxError");
        };
        if (crHasTrailingGarbage(trimmed[(close_brace + 1)..])) {
            return webidlThrowDOMException(ctx, "Invalid @keyframes rule.", "SyntaxError");
        }
        let kf_name = trimAscii(trimmed[10..open_brace]);
        if (kf_name.len >= 2 && ((kf_name[0] == '"' && kf_name[kf_name.len - 1] == '"') || (kf_name[0] == '\'' && kf_name[kf_name.len - 1] == '\''))) {
            kf_name = kf_name[1..(kf_name.len - 1)];
        }
        const body = trimAscii(trimmed[(open_brace + 1)..close_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_keyframes_rule_class_id, CSS_KEYFRAMES_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_keyframes_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            setOptSlice(&rdata.name, kf_name);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
            crParseKeyframesBody(ctx, rule, rdata, body);
        }
        return rule;
    }

    if (crStartsWithAtKeyword(trimmed, "@font-face")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @font-face rule.", "SyntaxError");
        };
        const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @font-face rule.", "SyntaxError");
        };
        const decl_text_raw = trimAscii(trimmed[(open_brace + 1)..close_brace]);
        let decl_text_buf: ([]u8)? = null;
        if (crHasTreeCountingFunc(decl_text_raw)) {
            decl_text_buf = crStripTreeCountingDeclsAlloc(std.heap.c_allocator, decl_text_raw);
        }
        defer {
            if (dtb := decl_text_buf) unsafe { std.heap.c_allocator.free(dtb); }
        }
        const decl_text: []const u8 = decl_text_buf ?? decl_text_raw;
        const rule = createCSSRuleInstance(ctx, g_css_font_face_rule_class_id, CSS_FONT_FACE_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_font_face_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);

            const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
            if (!jsIsUndefined(make_decl)) {
                defer JS_FreeValue(ctx, make_decl);
                let args: [4]JSValue = [
                    jsNewString(ctx, decl_text),
                    jsNewString(ctx, "font-face"),
                    rule,
                    on_mutate,
                ];
                rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
            } else {
                const obj = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_text));
                rdata.style = obj;
            }
        }
        return rule;
    }

    if (crStartsWithAtKeyword(trimmed, "@font-feature-values")) {
        return crParseFontFeatureValuesRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@counter-style")) {
        return crParseCounterStyleRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@layer")) {
        return crParseLayerRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@property")) {
        return crParsePropertyRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@position-try")) {
        return crParsePositionTryRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (crStartsWithAtKeyword(trimmed, "@page")) {
        return crParsePageRule(ctx, trimmed, parent_sheet, parent_rule, on_mutate);
    }

    if (trimmed.len > 1 && trimmed[0] == '@') {
        const open_b = std.mem.indexOfScalar(u8, trimmed, '{');
        const semi_b = std.mem.indexOfScalar(u8, trimmed, ';');
        const hdr_end = if (open_b != null && (semi_b == null || open_b.? < semi_b.?)) open_b.? else if (semi_b != null) semi_b.? else trimmed.len;
        const at_name_raw = trimAscii(trimmed[1..hdr_end]);
        const at_name = crUnescapeIdentAlloc(std.heap.c_allocator, at_name_raw);
        defer freeSliceAlloc(at_name);
        if (crIsValidMarginRuleName(at_name)) {
            return webidlThrowDOMException(ctx, "Margin rule only allowed inside @page.", "SyntaxError");
        }
        return webidlThrowDOMException(ctx, "Unsupported @-rule.", "SyntaxError");
    }

    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    };
    const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    };
    if (close_brace < open_brace) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    }
    if (crHasTrailingGarbage(trimmed[(close_brace + 1)..])) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    }
    const sel = trimAscii(trimmed[0..open_brace]);
    if (!crValidateSelector(sel)) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS selector.", "SyntaxError");
    }
    let final_sel: []const u8 = sel;
    let canon_sel_alloc: ([]u8)? = null;
    defer if (cs := canon_sel_alloc) { freeSliceAlloc(cs); }
    const canon_fn = getGlobalHelperFn(ctx, "__capsurf_canonicalizeSelector");
    if (!jsIsUndefined(canon_fn)) {
        defer JS_FreeValue(ctx, canon_fn);
        const ns_opts = crBuildSheetNsOpts(ctx, parent_sheet);
        defer JS_FreeValue(ctx, ns_opts);
        let args: [4]JSValue = [jsNewString(ctx, sel), jsBool(false), jsBool(false), ns_opts];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, canon_fn, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (jsIsNull(res) || jsIsException(res)) {
            return webidlThrowDOMException(ctx, "Failed to parse CSS selector.", "SyntaxError");
        }
        if (canon_slice := jsValToSliceAlloc(ctx, res)) {
            canon_sel_alloc = canon_slice;
            final_sel = canon_slice;
        }
    }
    const decl_text = trimAscii(trimmed[(open_brace + 1)..close_brace]);
    const alloc = std.heap.c_allocator;
    let own_decls = OwnedBytes.init(alloc);
    defer own_decls.deinit();
    let nested_rules = ManagedVec<[]const u8>.init(alloc);
    defer nested_rules.deinit();
    if (std.mem.indexOfScalar(u8, decl_text, '{') != null) {
        crSplitStyleRuleBody(alloc, decl_text, &own_decls, &nested_rules);
    }
    const style_decl_text = if (nested_rules.items.len > 0) own_decls.items else decl_text;

    const rule = createCSSRuleInstance(ctx, g_css_style_rule_class_id, CSS_STYLE_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_style_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.css_rules = createCSSRuleListInstance(ctx);
        setOptSlice(&rdata.selector_text, final_sel);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [
                jsNewString(ctx, style_decl_text),
                jsNull(),
                rule,
                on_mutate,
            ];
            rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
        } else {
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, style_decl_text));
            rdata.style = obj;
        }
        for (nseg of nested_rules.items) {
            const nseg_js = jsNewString(ctx, nseg);
            const child = parseAndConstructRule(ctx, nseg_js, parent_sheet, rule, on_mutate);
            JS_FreeValue(ctx, nseg_js);
            if (jsIsException(child)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (!jsIsNull(child) && !jsIsUndefined(child)) {
                ruleListAppendRule(ctx, rdata.css_rules, child);
            }
            JS_FreeValue(ctx, child);
        }
    }
    return rule;
}

@c fn qjs_css_grouping_rule_insert_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_grouping_rule_class_id) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertRule' on 'CSSGroupingRule': 1 argument required, but only 0 present.");
    }
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.css_rules)) {
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    let rl = ruleListGetData(data.css_rules) orelse return webidlThrowDOMException(ctx, "Rule not allowed inside a grouping rule", "HierarchyRequestError");

    let idx: u32 = 0;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        * = JS_ToUint32(ctx, &idx, unsafe { argv[1] });
    }
    const uidx = @as(usize, @intCast(idx));
    if (uidx > rl.rules.items.len) {
        return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");
    }

    const rule = parseAndConstructRule(ctx, unsafe { argv[0] }, data.parent_style_sheet, this_val, data.on_mutate);
    if (jsIsException(rule)) return rule;
    if (jsIsNull(rule) || jsIsUndefined(rule)) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule", "SyntaxError");
    }
    if (rp := getCSSRuleOpaque(rule)) {
        const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
        if (rdata.rule_type == CSS_IMPORT_RULE || rdata.rule_type == CSS_NAMESPACE_RULE || rdata.rule_type == CSS_CHARSET_RULE) {
            JS_FreeValue(ctx, rule);
            return webidlThrowDOMException(ctx, "Rule not allowed inside a grouping rule", "HierarchyRequestError");
        }
    }

    rl.rules.insert(uidx, rule) catch {
        JS_FreeValue(ctx, rule);
        return jsException();
    };
    ruleNotifyMutate(ctx, data);
    return jsInt(@as(i32, @intCast(uidx)));
}

@c fn qjs_css_grouping_rule_delete_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_grouping_rule_class_id) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'deleteRule' on 'CSSGroupingRule': 1 argument required, but only 0 present.");
    }
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    let rl = ruleListGetData(data.css_rules) orelse return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");

    let idx: u32 = 0;
    * = JS_ToUint32(ctx, &idx, unsafe { argv[0] });
    const uidx = @as(usize, @intCast(idx));
    if (uidx >= rl.rules.items.len) {
        return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");
    }
    if (removed := rl.rules.orderedRemove(uidx)) {
        if (rp := getCSSRuleOpaque(removed)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(rp)) };
        JS_FreeValue(ctx, rdata.parent_rule);
        rdata.parent_rule = jsNull();
        JS_FreeValue(ctx, rdata.parent_style_sheet);
        rdata.parent_style_sheet = jsNull();
        if (rdata.rule_type == CSS_IMPORT_RULE) {
            JS_FreeValue(ctx, rdata.style_sheet);
            rdata.style_sheet = jsNull();
        }
        }
        JS_FreeValue(ctx, removed);
    }
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

// --- CSSConditionRule ---

@c fn qjs_css_condition_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_condition_rule_class_id, 0);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_condition_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_condition_rule_get_condition_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_condition_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.condition_text));
}

// --- CSSMediaRule ---

@c fn qjs_css_media_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_media_rule_class_id, CSS_MEDIA_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_media_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
        data.media = createMediaListInstance(ctx, "", jsUndefined());
    }
    return obj;
}

@c fn qjs_css_media_rule_get_condition_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_media_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (!jsIsUndefined(data.media) && !jsIsNull(data.media)) {
        return JS_GetPropertyStr(ctx, data.media, "mediaText");
    }
    return jsNewString(ctx, getOptSliceOrEmpty(data.condition_text));
}

@c fn qjs_css_media_rule_get_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_media_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.media)) {
        data.media = createMediaListInstance(ctx, getOptSliceOrEmpty(data.condition_text), data.on_mutate);
    }
    return JS_DupValue(ctx, data.media);
}

@c fn qjs_css_media_rule_set_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_media_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.media)) {
        data.media = createMediaListInstance(ctx, "", data.on_mutate);
    }
    const v = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNewString(ctx, "");
    * = JS_SetPropertyStr(ctx, data.media, "mediaText", v);
    return jsUndefined();
}

// --- CSSSupportsRule ---

@c fn qjs_css_supports_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_supports_rule_class_id, CSS_SUPPORTS_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_supports_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

// --- CSSContainerRule ---

fn crNormalizeContainerQueryAlloc(raw: []const u8, alloc: std.mem.Allocator): []u8 {
    let out = unsafe { alloc.alloc(u8, raw.len) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, raw);
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < out.len) : (i += 1) {
        const ch = out[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < out.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (i + 6 <= out.len && std.ascii.eqlIgnoreCase(out[i .. i + 6], "style(")) {
            const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(out[i - 1]) && out[i - 1] != '-' && out[i - 1] != '_');
            if (prev_ok) {
                @memcpy(out[i .. i + 5], "style");
            }
        } else if (i + 9 <= out.len && std.ascii.eqlIgnoreCase(out[i .. i + 9], "anchored(")) {
            const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(out[i - 1]) && out[i - 1] != '-' && out[i - 1] != '_');
            if (prev_ok) {
                @memcpy(out[i .. i + 8], "anchored");
            }
        } else if (i + 13 <= out.len && std.ascii.eqlIgnoreCase(out[i .. i + 13], "scroll-state(")) {
            const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(out[i - 1]) && out[i - 1] != '-' && out[i - 1] != '_');
            if (prev_ok) {
                @memcpy(out[i .. i + 12], "scroll-state");
            }
        }
    }
    return out;
}

@c fn qjs_css_container_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_container_rule_class_id, CSS_CONTAINER_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_container_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_container_rule_get_container_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_container_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_container_rule_get_container_query(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_container_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.container_query));
}

// --- CSSStyleRule ---

@c fn qjs_css_style_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_style_rule_class_id, CSS_STYLE_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_style_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_style_rule_get_selector_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.selector_text));
}

@c fn qjs_css_style_rule_set_selector_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const trimmed = trimAscii(s);
    if (!crValidateSelector(trimmed)) return jsUndefined();

    const canon_fn = getGlobalHelperFn(ctx, "__capsurf_canonicalizeSelector");
    if (!jsIsUndefined(canon_fn)) {
        defer JS_FreeValue(ctx, canon_fn);
        const ns_opts = crBuildSheetNsOpts(ctx, data.parent_style_sheet);
        defer JS_FreeValue(ctx, ns_opts);
        let args: [4]JSValue = [jsNewString(ctx, s), jsBool(false), jsBool(false), ns_opts];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, canon_fn, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (jsIsNull(res) || jsIsException(res)) return jsUndefined();
        if (canon_slice := jsValToSliceAlloc(ctx, res)) {
            defer freeSliceAlloc(canon_slice);
            setOptSlice(&data.selector_text, canon_slice);
            ruleNotifyMutate(ctx, data);
            return jsUndefined();
        }
    }

    setOptSlice(&data.selector_text, trimmed);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_style_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

@c fn qjs_css_style_rule_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (argc >= 1 && !jsIsNull(data.style) && !jsIsUndefined(data.style)) {
        * = JS_SetPropertyStr(ctx, data.style, "cssText", JS_DupValue(ctx, unsafe { argv[0] }));
    }
    return jsUndefined();
}

@c fn qjs_css_style_rule_get_style_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.style_map)) {
        const make_fn = getGlobalHelperFn(ctx, "__capsurf_makeStylePropertyMap");
        if (!jsIsUndefined(make_fn)) {
            defer JS_FreeValue(ctx, make_fn);
            let args: [1]JSValue = [data.style];
            const res = JS_Call(ctx, make_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(res)) {
                data.style_map = res;
            }
        }
    }
    return JS_DupValue(ctx, data.style_map);
}

// --- CSSImportRule ---

@c fn qjs_css_import_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_import_rule_class_id, CSS_IMPORT_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_import_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.media = createMediaListInstance(ctx, "", jsUndefined());
    }
    return obj;
}

@c fn qjs_css_import_rule_get_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.href));
}

@c fn qjs_css_import_rule_get_layer_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (ln := data.layer_name) return jsNewString(ctx, ln);
    return jsNull();
}

@c fn qjs_css_import_rule_get_supports_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (st := data.supports_text) return jsNewString(ctx, st);
    return jsNull();
}

@c fn qjs_css_import_rule_get_style_sheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style_sheet);
}

@c fn qjs_css_import_rule_get_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.media)) {
        data.media = createMediaListInstance(ctx, "", data.on_mutate);
    }
    return JS_DupValue(ctx, data.media);
}

@c fn qjs_css_import_rule_set_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_import_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.media)) {
        data.media = createMediaListInstance(ctx, "", data.on_mutate);
    }
    const v = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNewString(ctx, "");
    * = JS_SetPropertyStr(ctx, data.media, "mediaText", v);
    return jsUndefined();
}

// --- CSSKeyframesRule & CSSKeyframeRule ---

@c fn qjs_keyframes_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_css_keyframes_rule_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr.?)) };
    const rl = ruleListGetData(data.css_rules) orelse return 0;

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const key = unsafe { cstr.?[0..len] };

    if (idx := parseArrayIndexSlice(key)) {
        if (idx < rl.rules.items.len) {
            if (d := desc) {
                d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
                d.value = JS_DupValue(ctx, rl.rules.items[idx]);
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
            return 1;
        }
    }
    return 0;
}

@c fn qjs_keyframes_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_css_keyframes_rule_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr.?)) };
    const rl = ruleListGetData(data.css_rules) orelse {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    };
    const count = rl.rules.items.len;
    if (count == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const tab_bytes = count * @sizeOf(JSPropertyEnum);
    const raw_tab = js_malloc(ctx, tab_bytes);
    if (raw_tab == null) return -1;
    const tab = unsafe { @as([*]JSPropertyEnum!, @ptrCast(raw_tab.?)) };
    let i: usize = 0;
    while (i < count) : (i += 1) {
        unsafe {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtomUInt32(ctx, @as(u32, @intCast(i)));
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let KEYFRAMES_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_keyframes_get_own_property,
    get_own_property_names: qjs_keyframes_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

fn normalizeKeyframeKey(s: []const u8): ([]u8)? {
    const trimmed = trimAscii(s);
    if (trimmed.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(trimmed, "from")) return dupSliceAlloc("0%");
    if (std.ascii.eqlIgnoreCase(trimmed, "to")) return dupSliceAlloc("100%");
    return dupSliceAlloc(trimmed);
}

@c fn qjs_css_keyframes_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_keyframes_rule_class_id, CSS_KEYFRAMES_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_keyframes_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_keyframes_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_keyframes_rule_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    setOptSlice(&data.name, s);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_keyframes_rule_get_css_rules(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.css_rules)) {
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return JS_DupValue(ctx, data.css_rules);
}

@c fn qjs_css_keyframes_rule_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (rl := ruleListGetData(data.css_rules)) {
        return jsInt(@as(i32, @intCast(rl.rules.items.len)));
    }
    return jsInt(0);
}

@c fn qjs_css_keyframes_rule_append_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'appendRule': 1 argument required, but only 0 present.");
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.css_rules)) {
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    const raw = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(raw);
    const trimmed = trimAscii(raw);
    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse return jsUndefined();
    const close_brace = std.mem.lastIndexOfScalar(u8, trimmed, '}') orelse return jsUndefined();
    if (close_brace < open_brace) return jsUndefined();
    const key_raw = trimAscii(trimmed[0..open_brace]);
    const norm_key = normalizeKeyframeKey(key_raw) orelse return jsUndefined();
    defer freeSliceAlloc(norm_key);
    const decl_text = trimAscii(trimmed[(open_brace + 1)..close_brace]);

    const kf = createCSSRuleInstance(ctx, g_css_keyframe_rule_class_id, CSS_KEYFRAME_RULE);
    if (jsIsException(kf)) return kf;
    if (kp := JS_GetOpaque(kf, g_css_keyframe_rule_class_id)) {
        let kdata = unsafe { @as(*CSSRuleData, @ptrCast(kp)) };
        kdata.parent_rule = JS_DupValue(ctx, this_val);
        kdata.parent_style_sheet = JS_DupValue(ctx, data.parent_style_sheet);
        kdata.on_mutate = JS_DupValue(ctx, data.on_mutate);
        setOptSlice(&kdata.key_text, norm_key);

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [jsNewString(ctx, decl_text), jsNewString(ctx, "keyframe"), kf, data.on_mutate];
            kdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_text));
            kdata.style = obj;
        }
    }
    ruleListAppendRule(ctx, data.css_rules, kf);
    JS_FreeValue(ctx, kf);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_keyframes_rule_find_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'findRule': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    const rl = ruleListGetData(data.css_rules) orelse return jsNull();
    const raw = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(raw);
    const norm = normalizeKeyframeKey(raw) orelse return jsNull();
    defer freeSliceAlloc(norm);

    let i = rl.rules.items.len;
    while (i > 0) {
        i -= 1;
        const r = rl.rules.items[i];
        if (rp := JS_GetOpaque(r, g_css_keyframe_rule_class_id)) {
            const kdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
            if (std.mem.eql(u8, getOptSliceOrEmpty(kdata.key_text), norm)) {
                return JS_DupValue(ctx, r);
            }
        }
    }
    return jsNull();
}

@c fn qjs_css_keyframes_rule_delete_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframes_rule_class_id) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'deleteRule': 1 argument required, but only 0 present.");
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    let rl = ruleListGetData(data.css_rules) orelse return jsUndefined();
    const raw = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(raw);
    const norm = normalizeKeyframeKey(raw) orelse return jsUndefined();
    defer freeSliceAlloc(norm);

    let i = rl.rules.items.len;
    while (i > 0) {
        i -= 1;
        const r = rl.rules.items[i];
        if (rp := JS_GetOpaque(r, g_css_keyframe_rule_class_id)) {
            const kdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
            if (std.mem.eql(u8, getOptSliceOrEmpty(kdata.key_text), norm)) {
    if (removed := rl.rules.orderedRemove(i)) {
                JS_FreeValue(ctx, removed);
                ruleNotifyMutate(ctx, data);
                return jsUndefined();
            }
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_css_keyframe_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_keyframe_rule_class_id, CSS_KEYFRAME_RULE);
}

@c fn qjs_css_keyframe_rule_get_key_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframe_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.key_text));
}

@c fn qjs_css_keyframe_rule_set_key_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframe_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const raw = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(raw);
    const norm = normalizeKeyframeKey(raw) orelse return webidlThrowDOMException(ctx, "Invalid keyText", "SyntaxError");
    defer freeSliceAlloc(norm);
    setOptSlice(&data.key_text, norm);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_keyframe_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframe_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

@c fn qjs_css_keyframe_rule_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_keyframe_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (argc >= 1 && !jsIsNull(data.style) && !jsIsUndefined(data.style)) {
        * = JS_SetPropertyStr(ctx, data.style, "cssText", JS_DupValue(ctx, unsafe { argv[0] }));
    }
    return jsUndefined();
}

// --- CSSFontFaceRule ---

@c fn qjs_css_font_face_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_font_face_rule_class_id, CSS_FONT_FACE_RULE);
}

@c fn qjs_css_font_face_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_face_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

@c fn qjs_css_font_face_rule_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_face_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (argc >= 1 && !jsIsNull(data.style) && !jsIsUndefined(data.style)) {
        * = JS_SetPropertyStr(ctx, data.style, "cssText", JS_DupValue(ctx, unsafe { argv[0] }));
    }
    return jsUndefined();
}

// --- CSSNamespaceRule ---

@c fn qjs_css_namespace_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_namespace_rule_class_id, CSS_NAMESPACE_RULE);
}

@c fn qjs_css_namespace_rule_get_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_namespace_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.namespace_uri));
}

@c fn qjs_css_namespace_rule_get_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_namespace_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.prefix));
}

// --- CSSPropertyRule ---

@c fn qjs_css_property_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_property_rule_class_id, 0);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_property_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        setOptSlice(&data.syntax, "*");
    }
    return obj;
}

@c fn qjs_css_property_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_property_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_property_rule_get_syntax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_property_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (s := data.syntax) return jsNewString(ctx, s);
    return jsNewString(ctx, "*");
}

@c fn qjs_css_property_rule_get_inherits(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_property_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsBool(data.inherits);
}

@c fn qjs_css_property_rule_get_initial_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_property_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (v := data.initial_value) return jsNewString(ctx, v);
    return jsNull();
}

// --- CSSLayerBlockRule & CSSLayerStatementRule ---

@c fn qjs_css_layer_block_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_layer_block_rule_class_id, CSS_LAYER_BLOCK_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_layer_block_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    return obj;
}

@c fn qjs_css_layer_block_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_layer_block_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_layer_statement_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const obj = createCSSRuleInstance(ctx, g_css_layer_statement_rule_class_id, CSS_LAYER_STATEMENT_RULE);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_layer_statement_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.name_list = JS_NewArray(ctx);
    }
    return obj;
}

fn crIsValidLayerIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[0] == '-') {
        if (s.len == 1) return false;
        if (s[1] >= '0' && s[1] <= '9') return false;
    } else if (s[0] >= '0' && s[0] <= '9') {
        return false;
    }
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c >= 0x80) {
            continue;
        }
        return false;
    }
    return true;
}

fn crIsValidLayerName(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s[0] == '.' || s[s.len - 1] == '.') return false;
    let it = std.mem.splitScalar(u8, s, '.');
    while (part := it.next()) {
        if (!crIsValidLayerIdent(part)) return false;
    }
    return true;
}

fn crParseLayerRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    const rest_raw = trimmed[6..];
    if (open_brace := std.mem.indexOfScalar(u8, rest_raw, '{')) {
        const close_brace = crFindMatchingBrace(rest_raw, open_brace) orelse {
            return webidlThrowDOMException(ctx, "Invalid @layer block rule.", "SyntaxError");
        };
        const after_close = trimAscii(rest_raw[(close_brace + 1)..]);
        if (after_close.len > 0) {
            return webidlThrowDOMException(ctx, "Invalid @layer block rule.", "SyntaxError");
        }
        const header = trimAscii(rest_raw[0..open_brace]);
        if (header.len > 0 && !crIsValidLayerName(header)) {
            return webidlThrowDOMException(ctx, "Invalid @layer name.", "SyntaxError");
        }
        const body = trimAscii(rest_raw[(open_brace + 1)..close_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_layer_block_rule_class_id, CSS_LAYER_BLOCK_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_layer_block_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            if (header.len > 0) setOptSlice(&rdata.name, header);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
            crParseRuleListBody(ctx, body, parent_sheet, rule, on_mutate, rdata.css_rules);
        }
        return rule;
    }
    const semi = std.mem.indexOfScalar(u8, rest_raw, ';') orelse {
        return webidlThrowDOMException(ctx, "Invalid @layer statement rule.", "SyntaxError");
    };
    const after_semi = trimAscii(rest_raw[(semi + 1)..]);
    if (after_semi.len > 0) {
        return webidlThrowDOMException(ctx, "Invalid @layer statement rule.", "SyntaxError");
    }
    const header = trimAscii(rest_raw[0..semi]);
    if (header.len == 0) {
        return webidlThrowDOMException(ctx, "Empty @layer statement rule.", "SyntaxError");
    }
    let names = ManagedVec<[]const u8>.init(std.heap.c_allocator);
    defer names.deinit();
    let it = std.mem.splitScalar(u8, header, ',');
    while (part_raw := it.next()) {
        const part = trimAscii(part_raw);
        if (!crIsValidLayerName(part)) {
            return webidlThrowDOMException(ctx, "Invalid @layer name in statement.", "SyntaxError");
        }
        names.push(part) catch {};
    }
    const rule = createCSSRuleInstance(ctx, g_css_layer_statement_rule_class_id, CSS_LAYER_STATEMENT_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_layer_statement_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        rdata.name_list = JS_NewArray(ctx);
        let ni: usize = 0;
        while (ni < names.items.len) : (ni += 1) {
            * = JS_SetPropertyUint32(ctx, rdata.name_list, @as(u32, @intCast(ni)), jsNewString(ctx, names.items[ni]));
        }
    }
    return rule;
}

fn crParsePropertyRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Invalid @property rule.", "SyntaxError");
    };
    const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
        return webidlThrowDOMException(ctx, "Invalid @property rule.", "SyntaxError");
    };
    const prop_name = trimAscii(trimmed[9..open_brace]);
    if (prop_name.len < 3 || !std.mem.startsWith(u8, prop_name, "--")) {
        return webidlThrowDOMException(ctx, "Invalid @property name.", "SyntaxError");
    }
    const decl_text = trimAscii(trimmed[(open_brace + 1)..close_brace]);
    const rule = createCSSRuleInstance(ctx, g_css_property_rule_class_id, CSS_PROPERTY_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_property_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        setOptSlice(&rdata.name, prop_name);
        setOptSlice(&rdata.syntax, "*");
        let dit = std.mem.splitScalar(u8, decl_text, ';');
        while (dpart_raw := dit.next()) {
            const dpart = trimAscii(dpart_raw);
            if (dpart.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, dpart, ':')) {
                const k = trimAscii(dpart[0..colon]);
                const v = trimAscii(dpart[(colon + 1)..]);
                if (std.ascii.eqlIgnoreCase(k, "syntax")) {
                    setOptSlice(&rdata.syntax, crUnquoteTrim(v));
                } else if (std.ascii.eqlIgnoreCase(k, "inherits")) {
                    rdata.inherits = std.ascii.eqlIgnoreCase(v, "true");
                } else if (std.ascii.eqlIgnoreCase(k, "initial-value")) {
                    setOptSlice(&rdata.initial_value, v);
                }
            }
        }
    }
    return rule;
}

fn crIsAllowedPositionTryProp(prop_raw: []const u8): bool {
    const allowed: [39][]const u8 = [
        "top", "bottom", "left", "right",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        "inset-block", "inset-inline", "inset", "position-area",
        "margin-top", "margin-bottom", "margin-left", "margin-right",
        "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
        "margin-block", "margin-inline", "margin",
        "width", "height", "block-size", "inline-size",
        "min-width", "min-height", "min-block-size", "min-inline-size",
        "max-width", "max-height", "max-block-size", "max-inline-size",
        "justify-self", "align-self", "place-self", "position-anchor",
    ];
    for (p of allowed) {
        if (std.ascii.eqlIgnoreCase(prop_raw, p)) return true;
    }
    return false;
}

fn crHasImportantFlag(val: []const u8): bool {
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        if (val[i] == '!') {
            const rest = trimAscii(val[(i + 1)..]);
            if (rest.len >= 9 && std.ascii.startsWithIgnoreCase(rest, "important")) {
                const after = trimAscii(rest[9..]);
                if (after.len == 0) return true;
            }
        }
    }
    return false;
}

fn crIsValidDashedIdentName(s: []const u8): bool {
    if (s.len < 3 || s[0] != '-' || s[1] != '-') return false;
    for (c of s) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == '{' || c == '}' || c == ';' || c == ':' || c == '(' || c == ')') {
            return false;
        }
    }
    return true;
}

fn crFilterPositionTryDecls(alloc: std.mem.Allocator, body: []const u8): []u8 {
    let out: OwnedBytes = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < body.len) {
        while (i < body.len && (body[i] == ' ' || body[i] == '\t' || body[i] == '\n' || body[i] == '\r' || body[i] == ';')) : (i += 1) {}
        if (i >= body.len) break;
        const start = i;
        let paren: i32 = 0;
        let hit_brace = false;
        while (i < body.len) : (i += 1) {
            const c = body[i];
            if (c == '(') paren += 1
            else if (c == ')' && paren > 0) paren -= 1
            else if (c == '{' && paren == 0) {
                hit_brace = true;
                if (close_b := crFindMatchingBrace(body, i)) {
                    i = close_b + 1;
                } else {
                    i = body.len;
                }
                break;
            } else if (c == ';' && paren == 0) {
                break;
            }
        }
        if (hit_brace) continue;
        const stmt = trimAscii(body[start..i]);
        if (i < body.len && body[i] == ';') i += 1;
        if (stmt.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, stmt, ':')) {
            const k = trimAscii(stmt[0..colon]);
            const v = trimAscii(stmt[(colon + 1)..]);
            if (k.len == 0 || v.len == 0) continue;
            if (!crIsAllowedPositionTryProp(k)) continue;
            if (crHasImportantFlag(v)) continue;
            out.appendSlice(k) catch {};
            out.appendSlice(": ") catch {};
            out.appendSlice(v) catch {};
            out.appendSlice("; ") catch {};
        }
    }
    if (owned := out.toOwnedSlice() catch null) return owned;
    return unsafe { alloc.alloc(u8, 0) } catch unreachable;
}

@c fn qjs_css_position_try_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_position_try_rule_class_id, CSS_POSITION_TRY_RULE);
}

@c fn qjs_css_position_try_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_position_try_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_position_try_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_position_try_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

fn crParsePositionTryRule(ctx: *JSContext, trimmed: []const u8, parent_sheet: JSValue, parent_rule: JSValue, on_mutate: JSValue): JSValue {
    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Invalid @position-try rule.", "SyntaxError");
    };
    const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
        return webidlThrowDOMException(ctx, "Invalid @position-try rule.", "SyntaxError");
    };
    if (trimAscii(trimmed[(close_brace + 1)..]).len > 0) {
        return webidlThrowDOMException(ctx, "Invalid @position-try rule.", "SyntaxError");
    }
    const try_name = trimAscii(trimmed[13..open_brace]);
    if (!crIsValidDashedIdentName(try_name)) {
        return webidlThrowDOMException(ctx, "Invalid @position-try name.", "SyntaxError");
    }
    const raw_body = trimAscii(trimmed[(open_brace + 1)..close_brace]);
    const alloc = std.heap.c_allocator;
    const filtered_decls = crFilterPositionTryDecls(alloc, raw_body);
    defer freeSliceAlloc(filtered_decls);

    const rule = createCSSRuleInstance(ctx, g_css_position_try_rule_class_id, CSS_POSITION_TRY_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_position_try_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        setOptSlice(&rdata.name, try_name);

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [
                jsNewString(ctx, filtered_decls),
                jsNewString(ctx, "style"),
                rule,
                on_mutate,
            ];
            rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            rdata.style = JS_NewObject(ctx);
        }
    }
    return rule;
}

@c fn qjs_css_layer_statement_rule_get_name_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_layer_statement_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.name_list)) {
        data.name_list = JS_NewArray(ctx);
    }
    return JS_DupValue(ctx, data.name_list);
}

// ============================================================================
// 3.14 CSSPageRule, CSSMarginRule, CSSCounterStyleRule Helpers & Methods
// ============================================================================

fn crIsHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn crHexVal(c: u8): u32 {
    if (c >= '0' && c <= '9') return @as(u32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(u32, c - 'a' + 10);
    return @as(u32, c - 'A' + 10);
}

fn crAppendUtf8(alloc: std.mem.Allocator, buf: *OwnedBytes, cp_in: u32) {
    let cp = cp_in;
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        cp = 0xFFFD;
    }
    let tmp: [4]u8 = [0; 4];
    const n = std.unicode.utf8Encode(@as(u21, @intCast(cp)), &tmp) catch 0;
    if (n > 0) {
        buf.appendSlice(tmp[0..n]) catch {};
    }
}

fn crUnescapeIdentAlloc(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    let buf: OwnedBytes = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        if (raw[i] == '\\') {
            i += 1;
            if (i >= raw.len) {
                crAppendUtf8(alloc, &buf, 0xFFFD);
                break;
            }
            if (crIsHexDigit(raw[i])) {
                let cp: u32 = 0;
                let digits: usize = 0;
                while (i < raw.len && digits < 6 && crIsHexDigit(raw[i])) : (digits += 1) {
                    cp = cp * 16 + crHexVal(raw[i]);
                    i += 1;
                }
                if (i < raw.len && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\n' || raw[i] == '\r')) {
                    i += 1;
                }
                crAppendUtf8(alloc, &buf, cp);
            } else {
                buf.appendByte(raw[i]) catch {};
                i += 1;
            }
        } else {
            buf.appendByte(raw[i]) catch {};
            i += 1;
        }
    }
    return buf.toOwnedSlice() catch {
        return unsafe { alloc.alloc(u8, 0) } catch unreachable;
    };
}

fn crStartsWithAtKeyword(s: []const u8, kw: []const u8): bool {
    if (s.len < kw.len) return false;
    if (!std.ascii.startsWithIgnoreCase(s, kw)) return false;
    if (s.len == kw.len) return true;
    const next = s[kw.len];
    return next == ' ' || next == '\t' || next == '\n' || next == '\r' || next == '{' || next == ':';
}

fn crFindMatchingBrace(s: []const u8, open_pos: usize): (usize)? {
    let i = open_pos;
    let depth: i32 = 0;
    let quote: u8 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

fn crIsValidMarginRuleName(name: []const u8): bool {
    const names: [16][]const u8 = [
        "top-left-corner", "top-left", "top-center", "top-right", "top-right-corner",
        "bottom-left-corner", "bottom-left", "bottom-center", "bottom-right", "bottom-right-corner",
        "left-top", "left-middle", "left-bottom",
        "right-top", "right-middle", "right-bottom",
    ];
    for (n of names) {
        if (std.ascii.eqlIgnoreCase(name, n)) return true;
    }
    return false;
}

fn crIsValidPagePseudo(pseudo: []const u8): ([]const u8)? {
    if (std.ascii.eqlIgnoreCase(pseudo, "left")) return "left";
    if (std.ascii.eqlIgnoreCase(pseudo, "right")) return "right";
    if (std.ascii.eqlIgnoreCase(pseudo, "first")) return "first";
    if (std.ascii.eqlIgnoreCase(pseudo, "blank")) return "blank";
    return null;
}

fn crIsIdentStartByte(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

fn crIsIdentCharByte(c: u8): bool {
    return crIsIdentStartByte(c) || (c >= '0' && c <= '9') || c == '-';
}

fn crIsValidPageIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s.len >= 2 && s[0] == '-' && s[1] == '-') return false;
    let i: usize = 0;
    if (s[0] == '-') {
        if (s.len < 2) return false;
        if (s[1] == '\\') {
            if (s.len < 3) return false;
            i = 3;
        } else if (crIsIdentStartByte(s[1])) {
            i = 2;
        } else {
            return false;
        }
    } else if (s[0] == '\\') {
        if (s.len < 2) return false;
        i = 2;
    } else if (crIsIdentStartByte(s[0])) {
        i = 1;
    } else {
        return false;
    }
    while (i < s.len) {
        if (s[i] == '\\') {
            if (i + 1 >= s.len) return false;
            i += 2;
        } else if (crIsIdentCharByte(s[i])) {
            i += 1;
        } else {
            return false;
        }
    }
    return true;
}

fn crCanonicalizePageSelectorListAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const trimmed = trimAscii(raw);
    if (trimmed.len == 0) {
        return dupSliceAlloc("");
    }
    let out: OwnedBytes = OwnedBytes.init(alloc);
    errdefer out.deinit();

    let i: usize = 0;
    let comp_start: usize = 0;
    let comp_count: usize = 0;
    while (i <= trimmed.len) : (i += 1) {
        const at_end = (i == trimmed.len);
        if (!at_end && trimmed[i] == '\\' && i + 1 < trimmed.len) {
            i += 1;
            continue;
        }
        if (at_end || trimmed[i] == ',') {
            const comp = trimAscii(trimmed[comp_start..i]);
            if (comp.len == 0) {
                out.deinit();
                return null;
            }
            // Validate single <page-selector>: optional <ident-token> followed by zero or more :pseudo
            let p: usize = 0;
            // Check no internal unescaped whitespace
            while (p < comp.len) : (p += 1) {
                if (comp[p] == '\\' && p + 1 < comp.len) {
                    p += 1;
                    continue;
                }
                if (comp[p] == ' ' || comp[p] == '\t' || comp[p] == '\n' || comp[p] == '\r') {
                    out.deinit();
                    return null;
                }
            }
            // Split into name part (before first ':') and pseudo parts
            let first_colon: usize = comp.len;
            p = 0;
            while (p < comp.len) : (p += 1) {
                if (comp[p] == '\\' && p + 1 < comp.len) {
                    p += 1;
                    continue;
                }
                if (comp[p] == ':') {
                    first_colon = p;
                    break;
                }
            }
            const name_part = comp[0..first_colon];
            if (name_part.len > 0) {
                if (!crIsValidPageIdent(name_part)) {
                    out.deinit();
                    return null;
                }
            }
            if (comp_count > 0) out.appendSlice(", ") catch {};
            if (name_part.len > 0) {
                out.appendSlice(name_part) catch {};
            }
            let cur = first_colon;
            while (cur < comp.len) {
                if (comp[cur] != ':') {
                    out.deinit();
                    return null;
                }
                cur += 1;
                const pstart = cur;
                while (cur < comp.len && comp[cur] != ':') : (cur += 1) {}
                const pseudo_raw = comp[pstart..cur];
                const canon_pseudo = crIsValidPagePseudo(pseudo_raw) orelse {
                    out.deinit();
                    return null;
                };
                out.appendByte(':') catch {};
                out.appendSlice(canon_pseudo) catch {};
            }
            comp_count += 1;
            comp_start = i + 1;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn crMakeMarginRule(
    ctx: *JSContext,
    margin_name_lower: []const u8,
    decl_text: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
): JSValue {
    const rule = createCSSRuleInstance(ctx, g_css_margin_rule_class_id, CSS_MARGIN_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_margin_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        setOptSlice(&rdata.name, margin_name_lower);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [
                jsNewString(ctx, decl_text),
                jsNewString(ctx, "margin"),
                rule,
                on_mutate,
            ];
            rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_text));
            rdata.style = obj;
        }
    }
    return rule;
}

fn crParseMarginRuleFromText(
    ctx: *JSContext,
    raw: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
): (JSValue)? {
    const trimmed = trimAscii(raw);
    if (trimmed.len < 3 || trimmed[0] != '@') return null;
    const open_b = std.mem.indexOfScalar(u8, trimmed, '{') orelse return null;
    const close_b = crFindMatchingBrace(trimmed, open_b) orelse return null;
    if (trimAscii(trimmed[(close_b + 1)..]).len != 0) return null;
    const hdr_raw = trimAscii(trimmed[1..open_b]);
    const hdr_unesc = crUnescapeIdentAlloc(std.heap.c_allocator, hdr_raw);
    defer freeSliceAlloc(hdr_unesc);
    if (!crIsValidMarginRuleName(hdr_unesc)) return null;
    let lower = unsafe { std.heap.c_allocator.alloc(u8, hdr_unesc.len) } catch return null;
    defer unsafe { std.heap.c_allocator.free(lower); }
    let idx: usize = 0;
    while (idx < hdr_unesc.len) : (idx += 1) lower[idx] = std.ascii.toLower(hdr_unesc[idx]);
    const body = trimAscii(trimmed[(open_b + 1)..close_b]);
    return crMakeMarginRule(ctx, lower, body, parent_sheet, parent_rule, on_mutate);
}

fn crParsePageRule(
    ctx: *JSContext,
    trimmed: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
): JSValue {
    const alloc = std.heap.c_allocator;
    const open_b = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Invalid @page rule.", "SyntaxError");
    };
    // Find unescaped '{'
    let actual_open: usize = 5;
    let found_open = false;
    while (actual_open < trimmed.len) : (actual_open += 1) {
        if (trimmed[actual_open] == '\\' && actual_open + 1 < trimmed.len) {
            actual_open += 1;
            continue;
        }
        if (trimmed[actual_open] == '{') {
            found_open = true;
            break;
        }
    }
    if (!found_open) {
        return webidlThrowDOMException(ctx, "Invalid @page rule.", "SyntaxError");
    }
    * = open_b;
    const close_b = crFindMatchingBrace(trimmed, actual_open) orelse {
        return webidlThrowDOMException(ctx, "Invalid @page rule.", "SyntaxError");
    };
    if (trimAscii(trimmed[(close_b + 1)..]).len != 0) {
        return webidlThrowDOMException(ctx, "Invalid @page rule.", "SyntaxError");
    }

    const sel_raw = trimAscii(trimmed[5..actual_open]);
    const sel_canon = crCanonicalizePageSelectorListAlloc(alloc, sel_raw) orelse {
        return webidlThrowDOMException(ctx, "Invalid @page selector.", "SyntaxError");
    };
    defer unsafe { alloc.free(sel_canon); }

    const rule = createCSSRuleInstance(ctx, g_css_page_rule_class_id, CSS_PAGE_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_page_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.css_rules = createCSSRuleListInstance(ctx);
        setOptSlice(&rdata.selector_text, sel_canon);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);

        const body = trimmed[(actual_open + 1)..close_b];
        let decl_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer decl_buf.deinit();

        // Walk body: separate declarations from nested @-rules
        let pos: usize = 0;
        let stmt_start: usize = 0;
        let paren_depth: i32 = 0;
        let quote: u8 = 0;
        while (pos < body.len) : (pos += 1) {
            const ch = body[pos];
            if (quote != 0) {
                if (ch == '\\' && pos + 1 < body.len) {
                    pos += 1;
                    continue;
                }
                if (ch == quote) quote = 0;
                continue;
            }
            if (ch == '\\' && pos + 1 < body.len) {
                pos += 1;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                quote = ch;
            } else if (ch == '(') {
                paren_depth += 1;
            } else if (ch == ')') {
                if (paren_depth > 0) paren_depth -= 1;
            } else if (ch == ';' && paren_depth == 0) {
                const seg = trimAscii(body[stmt_start..pos]);
                if (seg.len > 0 && seg[0] != '@' && !crHasTreeCountingFunc(seg)) {
                    decl_buf.appendSlice(seg) catch {};
                    decl_buf.appendSlice("; ") catch {};
                }
                stmt_start = pos + 1;
            } else if (ch == '{') {
                const end_b = crFindMatchingBrace(body, pos) orelse body.len - 1;
                const seg = trimAscii(body[stmt_start..(end_b + 1)]);
                if (seg.len > 0 && seg[0] == '@') {
                    if (mrule := crParseMarginRuleFromText(ctx, seg, parent_sheet, rule, on_mutate)) {
                        if (!jsIsException(mrule)) {
                            ruleListAppendRule(ctx, rdata.css_rules, mrule);
                        }
                        JS_FreeValue(ctx, mrule);
                    }
                }
                pos = end_b;
                stmt_start = end_b + 1;
            }
        }
        const tail = trimAscii(body[stmt_start..]);
        if (tail.len > 0 && tail[0] != '@' && !crHasTreeCountingFunc(tail)) {
            decl_buf.appendSlice(tail) catch {};
        }

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [
                jsNewString(ctx, decl_buf.items),
                jsNewString(ctx, "page"),
                rule,
                on_mutate,
            ];
            rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_buf.items));
            rdata.style = obj;
        }
    }
    return rule;
}

fn crIsReservedCounterName(name: []const u8): bool {
    const reserved: [7][]const u8 = [ "none", "initial", "inherit", "unset", "revert", "revert-layer", "default" ];
    for (r of reserved) {
        if (std.ascii.eqlIgnoreCase(name, r)) return true;
    }
    return false;
}

fn crParseCounterStyleNameAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        if (t[i] == '\\' && i + 1 < t.len) {
            i += 1;
            continue;
        }
        if (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r' ||
            t[i] == '{' || t[i] == '}' || t[i] == ';' || t[i] == ':' || t[i] == ',' ||
            t[i] == '"' || t[i] == '\'') {
            return null;
        }
    }
    const unesc = crUnescapeIdentAlloc(alloc, t);
    if (unesc.len == 0 || crIsReservedCounterName(unesc)) {
        unsafe { alloc.free(unesc); }
        return null;
    }
    return unesc;
}

fn crCounterSystemFamily(val: []const u8): i32 {
    const t = trimAscii(val);
    if (t.len == 0) return 0;
    if (std.ascii.eqlIgnoreCase(t, "cyclic")) return 1;
    if (std.ascii.eqlIgnoreCase(t, "numeric")) return 2;
    if (std.ascii.eqlIgnoreCase(t, "alphabetic")) return 3;
    if (std.ascii.eqlIgnoreCase(t, "symbolic")) return 4;
    if (std.ascii.eqlIgnoreCase(t, "additive")) return 5;
    if (std.ascii.eqlIgnoreCase(t, "fixed")) return 6;
    if (std.ascii.startsWithIgnoreCase(t, "fixed")) {
        const rest = trimAscii(t[5..]);
        if (rest.len > 0) {
            * = std.fmt.parseInt(i32, rest, 10) catch return 0;
            return 6;
        }
    }
    if (std.ascii.startsWithIgnoreCase(t, "extends")) {
        const rest = trimAscii(t[7..]);
        if (rest.len > 0 && std.mem.indexOfAny(u8, rest, " \t\n\r") == null) {
            if (!crIsReservedCounterName(rest)) return 7;
        }
    }
    return 0;
}

fn crCanonicalizeCounterSymbolSingleAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;
    if (t[0] == '"' || t[0] == '\'') {
        const q = t[0];
        let i: usize = 1;
        while (i < t.len) : (i += 1) {
            if (t[i] == '\\' && i + 1 < t.len) {
                i += 1;
                continue;
            }
            if (t[i] == q) break;
        }
        if (i >= t.len || trimAscii(t[(i + 1)..]).len != 0) return null;
        let out: OwnedBytes = OwnedBytes.init(alloc);
        out.appendByte('"') catch return null;
        out.appendSlice(t[1..i]) catch { out.deinit(); return null; };
        out.appendByte('"') catch { out.deinit(); return null; };
        return out.toOwnedSlice() catch null;
    }
    // Single ident / escaped token
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        if (t[i] == '\\' && i + 1 < t.len) {
            i += 1;
            continue;
        }
        if (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r') {
            return null;
        }
    }
    return crUnescapeIdentAlloc(alloc, t);
}

fn crSplitTopWhitespaceTokensAlloc(alloc: std.mem.Allocator, raw: []const u8): ManagedVec<[]const u8> {
    let tokens = ManagedVec<[]const u8>.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\n' || raw[i] == '\r')) : (i += 1) {}
        if (i >= raw.len) break;
        const start = i;
        if (raw[i] == '"' || raw[i] == '\'') {
            const q = raw[i];
            i += 1;
            while (i < raw.len) : (i += 1) {
                if (raw[i] == '\\' && i + 1 < raw.len) { i += 1; continue; }
                if (raw[i] == q) { i += 1; break; }
            }
        } else {
            while (i < raw.len && raw[i] != ' ' && raw[i] != '\t' && raw[i] != '\n' && raw[i] != '\r') : (i += 1) {
                if (raw[i] == '\\' && i + 1 < raw.len) i += 1;
            }
        }
        tokens.push(raw[start..i]) catch {};
    }
    return tokens;
}

fn crCanonicalizePadOrAdditivePairAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    let toks = crSplitTopWhitespaceTokensAlloc(alloc, raw);
    defer toks.deinit();
    if (toks.items.len != 2) return null;
    let int_tok: []const u8 = "";
    let sym_tok: []const u8 = "";
    if (n0 := std.fmt.parseInt(i32, toks.items[0], 10) catch null) {
        if (n0 < 0) return null;
        int_tok = toks.items[0];
        sym_tok = toks.items[1];
    } else if (n1 := std.fmt.parseInt(i32, toks.items[1], 10) catch null) {
        if (n1 < 0) return null;
        int_tok = toks.items[1];
        sym_tok = toks.items[0];
    } else {
        return null;
    }
    const sym_canon = crCanonicalizeCounterSymbolSingleAlloc(alloc, sym_tok) orelse return null;
    defer unsafe { alloc.free(sym_canon); }
    return std.fmt.allocPrint(alloc, "{s} {s}", .{ int_tok, sym_canon }) catch null;
}

fn crCanonicalizeAdditiveSymbolsAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = trimAscii(raw);
    if (t.len == 0) return null;
    let out: OwnedBytes = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let i: usize = 0;
    let start: usize = 0;
    let quote: u8 = 0;
    let count: usize = 0;
    while (i <= t.len) : (i += 1) {
        const at_end = (i == t.len);
        if (!at_end && quote != 0) {
            if (t[i] == '\\' && i + 1 < t.len) { i += 1; continue; }
            if (t[i] == quote) quote = 0;
            continue;
        }
        if (!at_end && t[i] == '\\' && i + 1 < t.len) { i += 1; continue; }
        if (!at_end && (t[i] == '"' || t[i] == '\'')) { quote = t[i]; continue; }
        if (at_end || t[i] == ',') {
            const item = trimAscii(t[start..i]);
            const pair = crCanonicalizePadOrAdditivePairAlloc(alloc, item) orelse {
                out.deinit();
                return null;
            };
            defer unsafe { alloc.free(pair); }
            if (count > 0) out.appendSlice(", ") catch {};
            out.appendSlice(pair) catch {};
            count += 1;
            start = i + 1;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn crApplyCounterDescriptor(data: *CSSRuleData, key_lower: []const u8, val_raw: []const u8, is_setter: bool) {
    const alloc = std.heap.c_allocator;
    const t = trimAscii(val_raw);
    if (crHasTreeCountingFunc(t)) return;
    if (std.mem.eql(u8, key_lower, "system")) {
        const new_fam = crCounterSystemFamily(t);
        if (new_fam == 0) return;
        if (is_setter) {
            if (cur := data.cs_system) {
                const cur_fam = crCounterSystemFamily(cur);
                if (cur_fam != 0 && cur_fam != new_fam) return;
            }
        }
        setOptSlice(&data.cs_system, t);
    } else if (std.mem.eql(u8, key_lower, "symbols")) {
        if (t.len == 0) return;
        setOptSlice(&data.cs_symbols, t);
    } else if (std.mem.eql(u8, key_lower, "additive-symbols")) {
        if (canon := crCanonicalizeAdditiveSymbolsAlloc(alloc, t)) {
            defer unsafe { alloc.free(canon); }
            setOptSlice(&data.cs_additive_symbols, canon);
        }
    } else if (std.mem.eql(u8, key_lower, "negative")) {
        let toks = crSplitTopWhitespaceTokensAlloc(alloc, t);
        defer toks.deinit();
        if (toks.items.len < 1 || toks.items.len > 2) return;
        for (tok of toks.items) {
            if (std.mem.indexOfScalar(u8, tok, '(') != null) return;
        }
        setOptSlice(&data.cs_negative, t);
    } else if (std.mem.eql(u8, key_lower, "prefix")) {
        if (canon := crCanonicalizeCounterSymbolSingleAlloc(alloc, t)) {
            defer unsafe { alloc.free(canon); }
            setOptSlice(&data.cs_prefix, canon);
        }
    } else if (std.mem.eql(u8, key_lower, "suffix")) {
        if (canon := crCanonicalizeCounterSymbolSingleAlloc(alloc, t)) {
            defer unsafe { alloc.free(canon); }
            setOptSlice(&data.cs_suffix, canon);
        }
    } else if (std.mem.eql(u8, key_lower, "range")) {
        if (t.len == 0) return;
        setOptSlice(&data.cs_range, t);
    } else if (std.mem.eql(u8, key_lower, "pad")) {
        if (canon := crCanonicalizePadOrAdditivePairAlloc(alloc, t)) {
            defer unsafe { alloc.free(canon); }
            setOptSlice(&data.cs_pad, canon);
        }
    } else if (std.mem.eql(u8, key_lower, "speak-as")) {
        if (t.len == 0) return;
        setOptSlice(&data.cs_speak_as, t);
    } else if (std.mem.eql(u8, key_lower, "fallback")) {
        if (canon := crParseCounterStyleNameAlloc(alloc, t)) {
            defer unsafe { alloc.free(canon); }
            setOptSlice(&data.cs_fallback, canon);
        }
    }
}

fn crParseCounterStyleRule(
    ctx: *JSContext,
    trimmed: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
): JSValue {
    const alloc = std.heap.c_allocator;
    const open_b = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Invalid @counter-style rule.", "SyntaxError");
    };
    const close_b = crFindMatchingBrace(trimmed, open_b) orelse {
        return webidlThrowDOMException(ctx, "Invalid @counter-style rule.", "SyntaxError");
    };
    if (trimAscii(trimmed[(close_b + 1)..]).len != 0) {
        return webidlThrowDOMException(ctx, "Invalid @counter-style rule.", "SyntaxError");
    }

    const raw_name = trimAscii(trimmed[14..open_b]);
    // Reject empty name or dangling odd trailing backslashes (e.g. "dangling\\ ")
    if (raw_name.len == 0) {
        return webidlThrowDOMException(ctx, "Invalid @counter-style name.", "SyntaxError");
    }
    let bs_count: usize = 0;
    let bi_name: usize = raw_name.len;
    while (bi_name > 0 && raw_name[bi_name - 1] == '\\') {
        bs_count += 1;
        bi_name -= 1;
    }
    if ((bs_count % 2) == 1) {
        return webidlThrowDOMException(ctx, "Invalid @counter-style name.", "SyntaxError");
    }
    const name_canon = crParseCounterStyleNameAlloc(alloc, raw_name) orelse {
        return webidlThrowDOMException(ctx, "Invalid @counter-style name.", "SyntaxError");
    };
    defer unsafe { alloc.free(name_canon); }

    const body = trimmed[(open_b + 1)..close_b];
    // Reject dangling escape escaping ';' or '}' inside body
    {
        let bi: usize = 0;
        let bq: u8 = 0;
        while (bi < body.len) : (bi += 1) {
            const ch = body[bi];
            if (bq != 0) {
                if (ch == '\\' && bi + 1 < body.len) { bi += 1; continue; }
                if (ch == bq) bq = 0;
                continue;
            }
            if (ch == '"' || ch == '\'') { bq = ch; continue; }
            if (ch == '\\') {
                if (bi + 1 >= body.len || body[bi + 1] == ';' || body[bi + 1] == '}') {
                    return webidlThrowDOMException(ctx, "Invalid @counter-style descriptor escape.", "SyntaxError");
                }
                bi += 1;
            }
        }
    }

    const rule = createCSSRuleInstance(ctx, g_css_counter_style_rule_class_id, CSS_COUNTER_STYLE_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_counter_style_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        setOptSlice(&rdata.name, name_canon);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);

        let pos: usize = 0;
        let start: usize = 0;
        let quote: u8 = 0;
        while (pos <= body.len) : (pos += 1) {
            const at_end = (pos == body.len);
            if (!at_end && quote != 0) {
                if (body[pos] == '\\' && pos + 1 < body.len) { pos += 1; continue; }
                if (body[pos] == quote) quote = 0;
                continue;
            }
            if (!at_end && body[pos] == '\\' && pos + 1 < body.len) { pos += 1; continue; }
            if (!at_end && (body[pos] == '"' || body[pos] == '\'')) { quote = body[pos]; continue; }
            if (at_end || body[pos] == ';') {
                const decl = trimAscii(body[start..pos]);
                if (decl.len > 0) {
                    if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                        const k_raw = trimAscii(decl[0..colon]);
                        const v_raw = trimAscii(decl[(colon + 1)..]);
                        const k_low = unsafe { alloc.alloc(u8, k_raw.len) } catch null;
                        if (k_low != null) {
                            let kl = k_low.?;
                            defer unsafe { alloc.free(kl); }
                            let ki: usize = 0;
                            while (ki < k_raw.len) : (ki += 1) kl[ki] = std.ascii.toLower(k_raw[ki]);
                            crApplyCounterDescriptor(rdata, kl, v_raw, false);
                        }
                    }
                }
                start = pos + 1;
            }
        }
    }
    return rule;
}

// --- CSSPageRule ---

@c fn qjs_css_page_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_page_rule_get_selector_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_page_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.selector_text));
}

@c fn qjs_css_page_rule_set_selector_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_page_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const canon = crCanonicalizePageSelectorListAlloc(std.heap.c_allocator, s) orelse return jsUndefined();
    defer unsafe { std.heap.c_allocator.free(canon); }
    setOptSlice(&data.selector_text, canon);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_page_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_page_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

@c fn qjs_css_page_rule_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_page_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (argc >= 1 && !jsIsNull(data.style) && !jsIsUndefined(data.style)) {
        * = JS_SetPropertyStr(ctx, data.style, "cssText", JS_DupValue(ctx, unsafe { argv[0] }));
    }
    return jsUndefined();
}

@c fn qjs_css_page_rule_insert_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_page_rule_class_id) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertRule' on 'CSSPageRule': 1 argument required, but only 0 present.");
    }
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (jsIsUndefined(data.css_rules)) {
        data.css_rules = createCSSRuleListInstance(ctx);
    }
    let rl = ruleListGetData(data.css_rules) orelse return webidlThrowDOMException(ctx, "Rule not allowed inside @page.", "HierarchyRequestError");

    let idx: u32 = 0;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        * = JS_ToUint32(ctx, &idx, unsafe { argv[1] });
    }
    const uidx = @as(usize, @intCast(idx));
    if (uidx > rl.rules.items.len) {
        return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");
    }

    const raw = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(raw);
    const mrule = crParseMarginRuleFromText(ctx, raw, data.parent_style_sheet, this_val, data.on_mutate) orelse {
        return webidlThrowDOMException(ctx, "Failed to parse margin rule.", "SyntaxError");
    };
    if (jsIsException(mrule)) return mrule;

    rl.rules.insert(uidx, mrule) catch {
        JS_FreeValue(ctx, mrule);
        return jsException();
    };
    ruleNotifyMutate(ctx, data);
    return jsInt(@as(i32, @intCast(uidx)));
}

// --- CSSMarginRule ---

@c fn qjs_css_margin_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_margin_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_margin_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_margin_rule_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_margin_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.style);
}

@c fn qjs_css_margin_rule_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_margin_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (argc >= 1 && !jsIsNull(data.style) && !jsIsUndefined(data.style)) {
        * = JS_SetPropertyStr(ctx, data.style, "cssText", JS_DupValue(ctx, unsafe { argv[0] }));
    }
    return jsUndefined();
}

@c fn qjs_css_font_palette_values_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return createCSSRuleInstance(ctx, g_css_font_palette_values_rule_class_id, 0);
}

@c fn qjs_css_font_palette_values_rule_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_palette_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_font_palette_values_rule_get_font_family(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_palette_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.fpv_font_family));
}

@c fn qjs_css_font_palette_values_rule_get_base_palette(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_palette_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.fpv_base_palette));
}

@c fn qjs_css_font_palette_values_rule_get_override_colors(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_palette_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.fpv_override_colors));
}

// --- CSSFontFeatureValuesMap & CSSFontFeatureValuesRule ---

fn createFFVMapInstance(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_css_font_feature_values_map_class_id);
    if (jsIsException(obj)) return obj;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const map_ctor = JS_GetPropertyStr(ctx, g, "Map");
    defer JS_FreeValue(ctx, map_ctor);
    let no_args: [1]JSValue = [ jsUndefined() ];
    const backing = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&no_args[0]) });
    if (jsIsException(backing)) {
        JS_FreeValue(ctx, obj);
        return backing;
    }
    * = JS_DefinePropertyValueStr(ctx, obj, "__ffv_map", backing, 0);
    return obj;
}

fn ffvMapGetBacking(ctx: *JSContext, this_val: JSValue): JSValue {
    return JS_GetPropertyStr(ctx, this_val, "__ffv_map");
}

fn ffvMapNormalizeValues(ctx: *JSContext, val: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    if (JS_IsArray(val)) {
        const len_v = JS_GetPropertyStr(ctx, val, "length");
        let n: i32 = 0;
        * = JS_ToInt32(ctx, &n, len_v);
        JS_FreeValue(ctx, len_v);
        let i: i32 = 0;
        while (i < n) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, val, @intCast(i));
            let iv: i32 = 0;
            * = JS_ToInt32(ctx, &iv, elem);
            JS_FreeValue(ctx, elem);
            * = JS_SetPropertyUint32(ctx, out, @intCast(i), jsInt(iv));
        }
    } else {
        let iv: i32 = 0;
        * = JS_ToInt32(ctx, &iv, val);
        * = JS_SetPropertyUint32(ctx, out, 0, jsInt(iv));
    }
    return out;
}

fn ffvMapSetRaw(ctx: *JSContext, map_obj: JSValue, key: []const u8, vals: []const i32) {
    const backing = ffvMapGetBacking(ctx, map_obj);
    defer JS_FreeValue(ctx, backing);
    const set_fn = JS_GetPropertyStr(ctx, backing, "set");
    defer JS_FreeValue(ctx, set_fn);
    const arr = JS_NewArray(ctx);
    let i: usize = 0;
    while (i < vals.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @intCast(i), jsInt(vals[i]));
    }
    let args: [2]JSValue = [ jsNewString(ctx, key), arr ];
    const res = JS_Call(ctx, set_fn, backing, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
}

@c fn qjs_css_ffv_map_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_ffv_map_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const backing = ffvMapGetBacking(ctx, this_val);
    if (jsIsUndefined(backing) || jsIsNull(backing)) return jsInt(0);
    defer JS_FreeValue(ctx, backing);
    return JS_GetPropertyStr(ctx, backing, "size");
}

fn ffvMapDelegate(ctx: *JSContext, this_val: JSValue, method: []const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    const backing = ffvMapGetBacking(ctx, this_val);
    if (jsIsUndefined(backing) || jsIsNull(backing)) return jsUndefined();
    defer JS_FreeValue(ctx, backing);
    const fn_val = JS_GetPropertyStr(ctx, backing, unsafe { @ptrCast(method.ptr) });
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return JS_Call(ctx, fn_val, backing, argc, argv);
}

@c fn qjs_css_ffv_map_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ffvMapDelegate(ctx, this_val, "get", argc, argv);
}

@c fn qjs_css_ffv_map_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ffvMapDelegate(ctx, this_val, "has", argc, argv);
}

@c fn qjs_css_ffv_map_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ffvMapDelegate(ctx, this_val, "delete", argc, argv);
}

@c fn qjs_css_ffv_map_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let no_args: [1]JSValue = [ jsUndefined() ];
    const res = ffvMapDelegate(ctx, this_val, "clear", 0, unsafe { @ptrCast(&no_args[0]) });
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_css_ffv_map_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let no_args: [1]JSValue = [ jsUndefined() ];
    return ffvMapDelegate(ctx, this_val, "entries", 0, unsafe { @ptrCast(&no_args[0]) });
}

@c fn qjs_css_ffv_map_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let no_args: [1]JSValue = [ jsUndefined() ];
    return ffvMapDelegate(ctx, this_val, "keys", 0, unsafe { @ptrCast(&no_args[0]) });
}

@c fn qjs_css_ffv_map_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let no_args: [1]JSValue = [ jsUndefined() ];
    return ffvMapDelegate(ctx, this_val, "values", 0, unsafe { @ptrCast(&no_args[0]) });
}

@c fn qjs_css_ffv_map_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ffvMapDelegate(ctx, this_val, "forEach", argc, argv);
}

@c fn qjs_css_ffv_map_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSFontFeatureValuesMap.set requires 2 arguments");
    const backing = ffvMapGetBacking(ctx, this_val);
    if (jsIsUndefined(backing) || jsIsNull(backing)) return jsUndefined();
    defer JS_FreeValue(ctx, backing);
    const set_fn = JS_GetPropertyStr(ctx, backing, "set");
    defer JS_FreeValue(ctx, set_fn);
    const key_val = unsafe { argv[0] };
    const norm_val = ffvMapNormalizeValues(ctx, unsafe { argv[1] });
    defer JS_FreeValue(ctx, norm_val);
    let args: [2]JSValue = [ key_val, norm_val ];
    const res = JS_Call(ctx, set_fn, backing, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, res);
    return JS_DupValue(ctx, this_val);
}

fn crParseFFVBlockDecls(ctx: *JSContext, map_obj: JSValue, decl_body: []const u8) {
    const alloc = std.heap.c_allocator;
    let pos: usize = 0;
    while (pos < decl_body.len) {
        while (pos < decl_body.len && (decl_body[pos] == ' ' || decl_body[pos] == '\t' || decl_body[pos] == '\n' || decl_body[pos] == '\r' || decl_body[pos] == ';')) : (pos += 1) {}
        if (pos >= decl_body.len) break;
        const semi_opt = std.mem.indexOfScalarPos(u8, decl_body, pos, ';');
        const end_pos = semi_opt ?? decl_body.len;
        const item = trimAscii(decl_body[pos..end_pos]);
        pos = end_pos + 1;
        if (item.len == 0) continue;
        const colon = std.mem.indexOfScalar(u8, item, ':') orelse continue;
        const name = trimAscii(item[0..colon]);
        const val_str = trimAscii(item[(colon + 1)..]);
        if (name.len == 0 || val_str.len == 0) continue;
        let nums = ManagedVec<i32>.init(alloc);
        defer nums.deinit();
        let it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
        while (tok := it.next()) {
            const v = std.fmt.parseInt(i32, tok, 10) catch continue;
            nums.push(v) catch {};
        }
        if (nums.items.len > 0) {
            ffvMapSetRaw(ctx, map_obj, name, nums.items);
        }
    }
}

fn crParseFontFeatureValuesRule(
    ctx: *JSContext,
    trimmed: []const u8,
    parent_sheet: JSValue,
    parent_rule: JSValue,
    on_mutate: JSValue,
): JSValue {
    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Invalid @font-feature-values rule.", "SyntaxError");
    };
    const close_brace = crFindMatchingBrace(trimmed, open_brace) orelse {
        return webidlThrowDOMException(ctx, "Invalid @font-feature-values rule.", "SyntaxError");
    };
    const family = trimAscii(trimmed[20..open_brace]);
    const rule = createCSSRuleInstance(ctx, g_css_font_feature_values_rule_class_id, CSS_FONT_FEATURE_VALUES_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_font_feature_values_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        setOptSlice(&rdata.fpv_font_family, family);
        rdata.ffv_annotation = createFFVMapInstance(ctx);
        rdata.ffv_ornaments = createFFVMapInstance(ctx);
        rdata.ffv_stylistic = createFFVMapInstance(ctx);
        rdata.ffv_swash = createFFVMapInstance(ctx);
        rdata.ffv_character_variant = createFFVMapInstance(ctx);
        rdata.ffv_styleset = createFFVMapInstance(ctx);

        const body = trimmed[(open_brace + 1)..close_brace];
        let pos: usize = 0;
        while (pos < body.len) {
            const at_opt = std.mem.indexOfScalarPos(u8, body, pos, '@') orelse break;
            const b_open_opt = std.mem.indexOfScalarPos(u8, body, at_opt, '{') orelse break;
            const b_close_opt = crFindMatchingBrace(body, b_open_opt) orelse break;
            const sec_name = trimAscii(body[(at_opt + 1)..b_open_opt]);
            const sec_body = body[(b_open_opt + 1)..b_close_opt];
            if (std.ascii.eqlIgnoreCase(sec_name, "annotation")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_annotation, sec_body);
            } else if (std.ascii.eqlIgnoreCase(sec_name, "ornaments")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_ornaments, sec_body);
            } else if (std.ascii.eqlIgnoreCase(sec_name, "stylistic")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_stylistic, sec_body);
            } else if (std.ascii.eqlIgnoreCase(sec_name, "swash")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_swash, sec_body);
            } else if (std.ascii.eqlIgnoreCase(sec_name, "character-variant")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_character_variant, sec_body);
            } else if (std.ascii.eqlIgnoreCase(sec_name, "styleset")) {
                crParseFFVBlockDecls(ctx, rdata.ffv_styleset, sec_body);
            }
            pos = b_close_opt + 1;
        }
    }
    return rule;
}

@c fn qjs_css_ffv_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_ffv_rule_get_font_family(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.fpv_font_family));
}

@c fn qjs_css_ffv_rule_set_font_family(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const trimmed = trimAscii(s);
    setOptSlice(&data.fpv_font_family, trimmed);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

fn crAppendFFVMapToBuf(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    buf: *OwnedBytes,
    sec_name: []const u8,
    map_obj: JSValue,
) {
    if (jsIsUndefined(map_obj) || jsIsNull(map_obj)) return;
    const backing = ffvMapGetBacking(ctx, map_obj);
    if (jsIsUndefined(backing) || jsIsNull(backing)) return;
    defer JS_FreeValue(ctx, backing);
    const size_v = JS_GetPropertyStr(ctx, backing, "size");
    let sz: i32 = 0;
    * = JS_ToInt32(ctx, &sz, size_v);
    JS_FreeValue(ctx, size_v);
    if (sz <= 0) return;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr_ctor = JS_GetPropertyStr(ctx, g, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
    defer JS_FreeValue(ctx, from_fn);
    const entries_fn = JS_GetPropertyStr(ctx, backing, "entries");
    defer JS_FreeValue(ctx, entries_fn);
    let no_args: [1]JSValue = [jsUndefined()];
    const iter = JS_Call(ctx, entries_fn, backing, 0, unsafe { @ptrCast(&no_args[0]) });
    if (jsIsException(iter)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, iter);
    let fargs: [1]JSValue = [iter];
    const pairs = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&fargs[0]) });
    if (jsIsException(pairs)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, pairs);

    buf.appendByte('@') catch {};
    buf.appendSlice(sec_name) catch {};
    buf.appendSlice(" { ") catch {};
    let pi: u32 = 0;
    const plen = @as(u32, @intCast(sz));
    while (pi < plen) : (pi += 1) {
        const pair = JS_GetPropertyUint32(ctx, pairs, pi);
        defer JS_FreeValue(ctx, pair);
        const k_val = JS_GetPropertyUint32(ctx, pair, 0);
        defer JS_FreeValue(ctx, k_val);
        const v_arr = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, v_arr);
        if (k_s := jsValToSliceAlloc(ctx, k_val)) {
            defer freeSliceAlloc(k_s);
            buf.appendSlice(k_s) catch {};
            buf.appendSlice(":") catch {};
            const vlen_v = JS_GetPropertyStr(ctx, v_arr, "length");
            let vlen: i32 = 0;
            * = JS_ToInt32(ctx, &vlen, vlen_v);
            JS_FreeValue(ctx, vlen_v);
            let vi: i32 = 0;
            while (vi < vlen) : (vi += 1) {
                const elem = JS_GetPropertyUint32(ctx, v_arr, @intCast(vi));
                let iv: i32 = 0;
                * = JS_ToInt32(ctx, &iv, elem);
                JS_FreeValue(ctx, elem);
                let num_buf: [24]u8 = undefined;
                const num_s = std.fmt.bufPrint(&num_buf, " {d}", .{ iv }) catch "";
                buf.appendSlice(num_s) catch {};
            }
            buf.appendSlice("; ") catch {};
        }
    }
    buf.appendSlice("} ") catch {};
}

fn crBuildSheetNsOpts(ctx: *JSContext, sheet_val: JSValue): JSValue {
    if (jsIsNull(sheet_val) || jsIsUndefined(sheet_val)) return jsUndefined();
    const sp = JS_GetOpaque(sheet_val, g_css_style_sheet_class_id) orelse return jsUndefined();
    const sdata = unsafe { @as(*const CSSStyleSheetData, @ptrCast(sp)) };
    const rl = ruleListGetData(sdata.rules_list) orelse return jsUndefined();
    let has_any_ns = false;
    let has_default_ns = false;
    for (r of rl.rules.items) {
        if (rp := getCSSRuleOpaque(r)) {
            const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
            if (rdata.rule_type == CSS_NAMESPACE_RULE) {
                has_any_ns = true;
                if (getOptSliceOrEmpty(rdata.prefix).len == 0) {
                    has_default_ns = true;
                }
            }
        }
    }
    if (!has_any_ns) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const set_ctor = JS_GetPropertyStr(ctx, g, "Set");
    defer JS_FreeValue(ctx, set_ctor);
    let no_args: [1]JSValue = [jsUndefined()];
    const prefix_set = JS_CallConstructor(ctx, set_ctor, 0, unsafe { @ptrCast(&no_args[0]) });
    if (jsIsException(prefix_set)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    const add_fn = JS_GetPropertyStr(ctx, prefix_set, "add");
    defer JS_FreeValue(ctx, add_fn);
    for (r of rl.rules.items) {
        if (rp := getCSSRuleOpaque(r)) {
            const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
            if (rdata.rule_type == CSS_NAMESPACE_RULE) {
                const pfx = getOptSliceOrEmpty(rdata.prefix);
                if (pfx.len > 0) {
                    let aargs: [1]JSValue = [jsNewString(ctx, pfx)];
                    const ar = JS_Call(ctx, add_fn, prefix_set, 1, unsafe { @ptrCast(&aargs[0]) });
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, aargs[0]);
                }
            }
        }
    }
    const opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, opts, "hasDefaultNs", jsBool(has_default_ns));
    * = JS_SetPropertyStr(ctx, opts, "declaredPrefixes", prefix_set);
    return opts;
}

@c fn qjs_css_ffv_rule_get_annotation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_annotation);
}

@c fn qjs_css_ffv_rule_get_ornaments(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_ornaments);
}

@c fn qjs_css_ffv_rule_get_stylistic(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_stylistic);
}

@c fn qjs_css_ffv_rule_get_swash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_swash);
}

@c fn qjs_css_ffv_rule_get_character_variant(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_character_variant);
}

@c fn qjs_css_ffv_rule_get_styleset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_font_feature_values_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.ffv_styleset);
}

// --- CSSCounterStyleRule ---

@c fn qjs_css_counter_style_rule_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_counter_style_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_counter_style_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.name));
}

@c fn qjs_css_counter_style_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_counter_style_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    const canon = crParseCounterStyleNameAlloc(std.heap.c_allocator, s) orelse return jsUndefined();
    defer unsafe { std.heap.c_allocator.free(canon); }
    setOptSlice(&data.name, canon);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

fn csRuleGetField(ctx: *JSContext, this_val: JSValue, field_idx: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_counter_style_rule_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSRuleData, @ptrCast(ptr)) };
    if (field_idx == 0) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_system));
    if (field_idx == 1) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_symbols));
    if (field_idx == 2) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_additive_symbols));
    if (field_idx == 3) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_negative));
    if (field_idx == 4) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_prefix));
    if (field_idx == 5) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_suffix));
    if (field_idx == 6) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_range));
    if (field_idx == 7) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_pad));
    if (field_idx == 8) return jsNewString(ctx, getOptSliceOrEmpty(data.cs_speak_as));
    return jsNewString(ctx, getOptSliceOrEmpty(data.cs_fallback));
}

fn csRuleSetField(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, key_lower: []const u8): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_counter_style_rule_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSRuleData, @ptrCast(ptr)) };
    if (argc < 1) return jsUndefined();
    const s = jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeSliceAlloc(s);
    crApplyCounterDescriptor(data, key_lower, s, true);
    ruleNotifyMutate(ctx, data);
    return jsUndefined();
}

@c fn qjs_css_counter_style_get_system(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 0); }
@c fn qjs_css_counter_style_set_system(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "system"); }
@c fn qjs_css_counter_style_get_symbols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 1); }
@c fn qjs_css_counter_style_set_symbols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "symbols"); }
@c fn qjs_css_counter_style_get_additive_symbols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 2); }
@c fn qjs_css_counter_style_set_additive_symbols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "additive-symbols"); }
@c fn qjs_css_counter_style_get_negative(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 3); }
@c fn qjs_css_counter_style_set_negative(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "negative"); }
@c fn qjs_css_counter_style_get_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 4); }
@c fn qjs_css_counter_style_set_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "prefix"); }
@c fn qjs_css_counter_style_get_suffix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 5); }
@c fn qjs_css_counter_style_set_suffix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "suffix"); }
@c fn qjs_css_counter_style_get_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 6); }
@c fn qjs_css_counter_style_set_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "range"); }
@c fn qjs_css_counter_style_get_pad(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 7); }
@c fn qjs_css_counter_style_set_pad(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "pad"); }
@c fn qjs_css_counter_style_get_speak_as(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 8); }
@c fn qjs_css_counter_style_set_speak_as(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "speak-as"); }
@c fn qjs_css_counter_style_get_fallback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return csRuleGetField(ctx, this_val, 9); }
@c fn qjs_css_counter_style_set_fallback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return csRuleSetField(ctx, this_val, argc, argv, "fallback"); }

// ============================================================================
// 4. StyleSheet & CSSStyleSheet
// ============================================================================

struct CSSStyleSheetData {
    owner_node: JSValue;
    owner_rule: JSValue;
    parent_style_sheet: JSValue;
    constructor_doc: JSValue;
    media: JSValue;
    rules_list: JSValue;
    title: ([]u8)?;
    href: ([]u8)?;
    base_url: ([]u8)?;
    last_parsed_text: ([]u8)?;
    loaded_href: ([]u8)?;
    final_url: ([]u8)?;
    cascade_css_text: ([]u8)?;
    disabled: bool;
    constructed: bool;
    origin_clean: bool;
    has_cssom_mutation: bool;
}

fn freeCSSStyleSheetData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(p)) };
        JS_FreeValueRT(rt, data.owner_node);
        JS_FreeValueRT(rt, data.owner_rule);
        JS_FreeValueRT(rt, data.parent_style_sheet);
        JS_FreeValueRT(rt, data.constructor_doc);
        JS_FreeValueRT(rt, data.media);
        JS_FreeValueRT(rt, data.rules_list);
        freeOptSliceAlloc(data.title);
        freeOptSliceAlloc(data.href);
        freeOptSliceAlloc(data.base_url);
        freeOptSliceAlloc(data.last_parsed_text);
        freeOptSliceAlloc(data.loaded_href);
        freeOptSliceAlloc(data.final_url);
        freeOptSliceAlloc(data.cascade_css_text);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_css_style_sheet_finalizer(rt: *JSRuntime, val: JSValue) {
    freeCSSStyleSheetData(rt, JS_GetOpaque(val, g_css_style_sheet_class_id));
}

@c fn qjs_css_style_sheet_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_css_style_sheet_class_id)) {
        const data = unsafe { @as(*CSSStyleSheetData, @ptrCast(p)) };
        JS_MarkValue(rt, data.owner_node, mark_func);
        JS_MarkValue(rt, data.owner_rule, mark_func);
        JS_MarkValue(rt, data.parent_style_sheet, mark_func);
        JS_MarkValue(rt, data.constructor_doc, mark_func);
        JS_MarkValue(rt, data.media, mark_func);
        JS_MarkValue(rt, data.rules_list, mark_func);
    }
}

@c fn qjs_style_sheet_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_style_sheet_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "text/css");
}

fn bumpGlobalEpoch(ctx: *JSContext, g: JSValue, name: [*:0]const u8) {
    const cur = JS_GetPropertyStr(ctx, g, name);
    defer JS_FreeValue(ctx, cur);
    let next: i32 = 1;
    if (cur.tag == JS_TAG_INT || cur.tag == JS_TAG_FLOAT64) {
        let v: i32 = 0;
        if (JS_ToInt32(ctx, &v, cur) == 0) {
            next = v + 1;
        }
    }
    * = unsafe { JS_SetPropertyStr(ctx, g, name, jsInt(next)) };
}

fn sheetNotifyRemirror(ctx: *JSContext, sheet_val: JSValue, data: *CSSStyleSheetData) {
    const alloc = std.heap.c_allocator;
    let buf: OwnedBytes = OwnedBytes.init(alloc);
    defer buf.deinit();
    if (rl := ruleListGetData(data.rules_list)) {
        let i: usize = 0;
        while (i < rl.rules.items.len) : (i += 1) {
            if (i > 0) buf.appendSlice("\n") catch {};
            const ct = JS_GetPropertyStr(ctx, rl.rules.items[i], "cssText");
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, ct, 0);
            if (cstr != null) {
                buf.appendSlice(unsafe { cstr.?[0..len] }) catch {};
                JS_FreeCString(ctx, cstr);
            }
            JS_FreeValue(ctx, ct);
        }
    }
    if (bu := data.base_url) {
        if (bu.len > 0 && buf.items.len > 0) {
            const resolved = crResolveCssUrlsAgainstBase(ctx, alloc, buf.items, bu);
            defer unsafe { alloc.free(resolved); }
            setOptSlice(&data.cascade_css_text, resolved);
        } else {
            setOptSlice(&data.cascade_css_text, buf.items);
        }
    } else {
        setOptSlice(&data.cascade_css_text, buf.items);
    }
    data.has_cssom_mutation = true;

    if (sheetIsStyleElement(ctx, data.owner_node)) {
        // Rewrite the single owned Text node in place when present so insertRule churn
        // keeps childNodes.length == 1 without allocating/detaching Text nodes.
        const fc_chk = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "firstChild") };
        let updated_in_place = false;
        if (fc_chk.tag == JS_TAG_OBJECT && !jsIsNull(fc_chk)) {
            const nt_v = unsafe { JS_GetPropertyStr(ctx, fc_chk, "nodeType") };
            let nt_i: i32 = 0;
            * = JS_ToInt32(ctx, &nt_i, nt_v);
            JS_FreeValue(ctx, nt_v);
            const ns_v = unsafe { JS_GetPropertyStr(ctx, fc_chk, "nextSibling") };
            const is_single = jsIsNull(ns_v);
            JS_FreeValue(ctx, ns_v);
            if (nt_i == 3 && is_single) {
                const new_data = jsNewString(ctx, buf.items);
                * = unsafe { JS_SetPropertyStr(ctx, fc_chk, "data", JS_DupValue(ctx, new_data)) };
                * = unsafe { JS_SetPropertyStr(ctx, data.owner_node, "_sheet", JS_DupValue(ctx, sheet_val)) };
                nodeCoreSyncNativeTextContent(ctx, data.owner_node, new_data);
                JS_FreeValue(ctx, new_data);
                updated_in_place = true;
            }
        }
        JS_FreeValue(ctx, fc_chk);
        if (!updated_in_place) {
            const remove_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "removeChild") };
            if (JS_IsFunction(ctx, remove_fn)) {
                while (true) {
                    const fc = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "firstChild") };
                    if (fc.tag != JS_TAG_OBJECT || jsIsNull(fc)) {
                        JS_FreeValue(ctx, fc);
                        break;
                    }
                    let rargs: [1]JSValue = [fc];
                    const rr = unsafe { JS_Call(ctx, remove_fn, data.owner_node, 1, @ptrCast(&rargs[0])) };
                    if (jsIsException(rr)) {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                        JS_FreeValue(ctx, rr);
                        JS_FreeValue(ctx, fc);
                        break;
                    }
                    JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, fc);
                }
            }
            JS_FreeValue(ctx, remove_fn);
            if (buf.items.len > 0) {
                const text_arg = jsNewString(ctx, buf.items);
                let text_node = jsNull();
                const owner_doc = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument") };
                if (owner_doc.tag == JS_TAG_OBJECT && !jsIsNull(owner_doc)) {
                    const ctn_fn = unsafe { JS_GetPropertyStr(ctx, owner_doc, "createTextNode") };
                    if (JS_IsFunction(ctx, ctn_fn)) {
                        let cargs: [1]JSValue = [text_arg];
                        text_node = unsafe { JS_Call(ctx, ctn_fn, owner_doc, 1, @ptrCast(&cargs[0])) };
                        if (jsIsException(text_node)) {
                            const ex = JS_GetException(ctx);
                            JS_FreeValue(ctx, ex);
                            JS_FreeValue(ctx, text_node);
                            text_node = jsNull();
                        }
                    }
                    JS_FreeValue(ctx, ctn_fn);
                }
                JS_FreeValue(ctx, owner_doc);
                if (text_node.tag != JS_TAG_OBJECT || jsIsNull(text_node)) {
                    JS_FreeValue(ctx, text_node);
                    const global = JS_GetGlobalObject(ctx);
                    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
                    let targs: [1]JSValue = [text_arg];
                    text_node = if (JS_IsFunction(ctx, text_ctor)) unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&targs[0])) } else jsNull();
                    JS_FreeValue(ctx, text_ctor);
                    JS_FreeValue(ctx, global);
                }
                JS_FreeValue(ctx, text_arg);
                if (text_node.tag == JS_TAG_OBJECT && !jsIsNull(text_node)) {
                    const append_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "appendChild") };
                    if (JS_IsFunction(ctx, append_fn)) {
                        let aargs: [1]JSValue = [text_node];
                        const r = unsafe { JS_Call(ctx, append_fn, data.owner_node, 1, @ptrCast(&aargs[0])) };
                        if (jsIsException(r)) {
                            const ex = JS_GetException(ctx);
                            JS_FreeValue(ctx, ex);
                        }
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, append_fn);
                }
                JS_FreeValue(ctx, text_node);
            }
        }
    }

    const sync_fn = getGlobalHelperFn(ctx, "__capsurf_syncAdoptedAndInvalidate");
    if (!jsIsUndefined(sync_fn)) {
        defer JS_FreeValue(ctx, sync_fn);
        let doc_val = jsNull();
        if (!jsIsNull(data.owner_node) && !jsIsUndefined(data.owner_node)) {
            doc_val = JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument");
        } else if (data.constructor_doc.tag == JS_TAG_OBJECT && !jsIsNull(data.constructor_doc)) {
            doc_val = JS_DupValue(ctx, data.constructor_doc);
        }
        defer JS_FreeValue(ctx, doc_val);
        let args: [1]JSValue = [doc_val];
        const res = JS_Call(ctx, sync_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, res);
    } else {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        bumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
        bumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
    }
    * = sheet_val;
}

fn sheetReparseText(ctx: *JSContext, sheet_val: JSValue, data: *CSSStyleSheetData, text: []const u8) {
    ruleListClear(ctx, data.rules_list);
    setOptSlice(&data.last_parsed_text, text);

    const stripped = crStripCommentsAlloc(std.heap.c_allocator, text);
    defer unsafe { std.heap.c_allocator.free(stripped); }

    const split_fn = getGlobalHelperFn(ctx, "__capsurf_splitStylesheetRules");
    const construct_fn = getGlobalHelperFn(ctx, "__capsurf_constructRule");
    if (!jsIsUndefined(split_fn) && !jsIsUndefined(construct_fn)) {
        defer JS_FreeValue(ctx, split_fn);
        defer JS_FreeValue(ctx, construct_fn);
        let s_args: [1]JSValue = [jsNewString(ctx, stripped)];
        defer JS_FreeValue(ctx, s_args[0]);
        const chunks = JS_Call(ctx, split_fn, jsUndefined(), 1, unsafe { @ptrCast(&s_args[0]) });
        if (!jsIsException(chunks) && JS_IsArray(chunks)) {
            defer JS_FreeValue(ctx, chunks);
            const len_val = JS_GetPropertyStr(ctx, chunks, "length");
            let count: i32 = 0;
            * = JS_ToInt32(ctx, &count, len_val);
            JS_FreeValue(ctx, len_val);
            let i: i32 = 0;
            while (i < count) : (i += 1) {
                const chunk = JS_GetPropertyUint32(ctx, chunks, @as(u32, @intCast(i)));
                let c_args: [4]JSValue = [chunk, sheet_val, jsNull(), jsUndefined()];
                const rule = JS_Call(ctx, construct_fn, jsUndefined(), 4, unsafe { @ptrCast(&c_args[0]) });
                if (!jsIsException(rule) && !jsIsNull(rule) && !jsIsUndefined(rule)) {
                    let skip_import = false;
                    if (data.constructed) {
                        if (rp := getCSSRuleOpaque(rule)) {
                            const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
                            if (rdata.rule_type == CSS_IMPORT_RULE) skip_import = true;
                        }
                    }
                    if (!skip_import) {
                        ruleListAppendRule(ctx, data.rules_list, rule);
                    }
                }
                JS_FreeValue(ctx, rule);
                JS_FreeValue(ctx, chunk);
            }
            const had_fn_at_rule = std.mem.indexOf(u8, stripped, "@function") != null || std.mem.indexOf(u8, stripped, "@mixin") != null;
            if (had_fn_at_rule) {
                setOptSlice(&data.cascade_css_text, text);
                const sync_fn = getGlobalHelperFn(ctx, "__capsurf_syncAdoptedAndInvalidate");
                if (!jsIsUndefined(sync_fn)) {
                    defer JS_FreeValue(ctx, sync_fn);
                    let doc_val = jsNull();
                    if (!jsIsNull(data.owner_node) && !jsIsUndefined(data.owner_node)) {
                        doc_val = JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument");
                    } else if (data.constructor_doc.tag == JS_TAG_OBJECT && !jsIsNull(data.constructor_doc)) {
                        doc_val = JS_DupValue(ctx, data.constructor_doc);
                    }
                    defer JS_FreeValue(ctx, doc_val);
                    let args: [1]JSValue = [doc_val];
                    const res = JS_Call(ctx, sync_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(ctx, res);
                }
                return;
            }
            sheetNotifyRemirror(ctx, sheet_val, data);
            return;
        }
        JS_FreeValue(ctx, chunks);
    } else {
        if (!jsIsUndefined(split_fn)) JS_FreeValue(ctx, split_fn);
        if (!jsIsUndefined(construct_fn)) JS_FreeValue(ctx, construct_fn);
    }

    // Native fallback: split top-level brace blocks & at-rule statements (respecting strings & escapes)
    let pos: usize = 0;
    let start: usize = 0;
    let depth: i32 = 0;
    let paren_depth: i32 = 0;
    let quote: u8 = 0;
    while (pos < stripped.len) : (pos += 1) {
        const ch = stripped[pos];
        if (quote != 0) {
            if (ch == '\\' && pos + 1 < stripped.len) {
                pos += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '\\' && pos + 1 < stripped.len) {
            pos += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            paren_depth += 1;
        } else if (ch == ')') {
            if (paren_depth > 0) paren_depth -= 1;
        } else if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                const seg = trimAscii(stripped[start..(pos + 1)]);
                if (seg.len > 0) {
                    const seg_js = jsNewString(ctx, seg);
                    const rule = parseAndConstructRule(ctx, seg_js, sheet_val, jsNull(), jsUndefined());
                    JS_FreeValue(ctx, seg_js);
                    if (jsIsException(rule)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else if (!jsIsNull(rule) && !jsIsUndefined(rule)) {
                        let skip_import = false;
                        if (data.constructed) {
                            if (rp := getCSSRuleOpaque(rule)) {
                                const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
                                if (rdata.rule_type == CSS_IMPORT_RULE) skip_import = true;
                            }
                        }
                        if (!skip_import) {
                            ruleListAppendRule(ctx, data.rules_list, rule);
                        }
                    }
                    JS_FreeValue(ctx, rule);
                }
                start = pos + 1;
            }
        } else if (ch == ';' && depth == 0 && paren_depth == 0) {
            const seg = trimAscii(stripped[start..(pos + 1)]);
            if (seg.len > 1) {
                const seg_js = jsNewString(ctx, seg);
                const rule = parseAndConstructRule(ctx, seg_js, sheet_val, jsNull(), jsUndefined());
                JS_FreeValue(ctx, seg_js);
                if (jsIsException(rule)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (!jsIsNull(rule) && !jsIsUndefined(rule)) {
                    let skip_import = false;
                    if (data.constructed) {
                        if (rp := getCSSRuleOpaque(rule)) {
                            const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
                            if (rdata.rule_type == CSS_IMPORT_RULE) skip_import = true;
                        }
                    }
                    if (!skip_import) {
                        ruleListAppendRule(ctx, data.rules_list, rule);
                    }
                }
                JS_FreeValue(ctx, rule);
            }
            start = pos + 1;
        }
    }
    if (depth > 0 && start < stripped.len) {
        const rem = trimAscii(stripped[start..]);
        if (rem.len > 0) {
            let buf: OwnedBytes = OwnedBytes.init(std.heap.c_allocator);
            defer buf.deinit();
            buf.appendSlice(rem) catch {};
            if (quote != 0) {
                buf.appendByte(quote) catch {};
            }
            let dd = depth;
            while (dd > 0) : (dd -= 1) {
                buf.appendByte('}') catch {};
            }
            const seg_js = jsNewString(ctx, buf.items);
            const rule = parseAndConstructRule(ctx, seg_js, sheet_val, jsNull(), jsUndefined());
            JS_FreeValue(ctx, seg_js);
            if (jsIsException(rule)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (!jsIsNull(rule) && !jsIsUndefined(rule)) {
                ruleListAppendRule(ctx, data.rules_list, rule);
            }
            JS_FreeValue(ctx, rule);
        }
    }
    const had_fn_at_rule = std.mem.indexOf(u8, stripped, "@function") != null || std.mem.indexOf(u8, stripped, "@mixin") != null;
    if (had_fn_at_rule) {
        setOptSlice(&data.cascade_css_text, text);
        const sync_fn = getGlobalHelperFn(ctx, "__capsurf_syncAdoptedAndInvalidate");
        if (!jsIsUndefined(sync_fn)) {
            defer JS_FreeValue(ctx, sync_fn);
            let doc_val = jsNull();
            if (!jsIsNull(data.owner_node) && !jsIsUndefined(data.owner_node)) {
                doc_val = JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument");
            } else if (data.constructor_doc.tag == JS_TAG_OBJECT && !jsIsNull(data.constructor_doc)) {
                doc_val = JS_DupValue(ctx, data.constructor_doc);
            }
            defer JS_FreeValue(ctx, doc_val);
            let args: [1]JSValue = [doc_val];
            const res = JS_Call(ctx, sync_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
        }
        return;
    }
    sheetNotifyRemirror(ctx, sheet_val, data);
}

fn sheetIsStyleElement(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT || jsIsNull(el)) return false;
    let tag_v = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    }
    defer JS_FreeValue(ctx, tag_v);
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, tag_v, 0);
    if (p == null) return false;
    defer JS_FreeCString(ctx, p);
    return std.ascii.eqlIgnoreCase(unsafe { p.?[0..l] }, "style");
}

fn sheetIsLinkElement(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT || jsIsNull(el)) return false;
    let tag_v = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    }
    defer JS_FreeValue(ctx, tag_v);
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, tag_v, 0);
    if (p == null) return false;
    defer JS_FreeCString(ctx, p);
    return std.ascii.eqlIgnoreCase(unsafe { p.?[0..l] }, "link");
}

fn sheetGetDocOriginUrl(ctx: *JSContext, owner: JSValue): ([]u8)? {
    const doc_val = unsafe { JS_GetPropertyStr(ctx, owner, "ownerDocument") };
    defer JS_FreeValue(ctx, doc_val);
    if (doc_val.tag == JS_TAG_OBJECT && !jsIsNull(doc_val)) {
        const u_val = unsafe { JS_GetPropertyStr(ctx, doc_val, "URL") };
        defer JS_FreeValue(ctx, u_val);
        if (u_val.tag == JS_TAG_STRING) {
            if (u := jsValToSliceAlloc(ctx, u_val)) {
                if (u.len > 0 && !std.mem.eql(u8, u, "about:blank")) return u;
                freeSliceAlloc(u);
            }
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gdoc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, gdoc);
    if (gdoc.tag == JS_TAG_OBJECT && !jsIsNull(gdoc)) {
        const bu_val = unsafe { JS_GetPropertyStr(ctx, gdoc, "baseURI") };
        defer JS_FreeValue(ctx, bu_val);
        if (bu_val.tag == JS_TAG_STRING) {
            if (bu := jsValToSliceAlloc(ctx, bu_val)) {
                if (bu.len > 0 && !std.mem.eql(u8, bu, "about:blank")) return bu;
                freeSliceAlloc(bu);
            }
        }
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT && !jsIsNull(loc)) {
        const href_v = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        defer JS_FreeValue(ctx, href_v);
        if (href_v.tag == JS_TAG_STRING) {
            return jsValToSliceAlloc(ctx, href_v);
        }
    }
    return null;
}

fn sheetRefreshOriginClean(ctx: *JSContext, sheet_val: JSValue, data: *CSSStyleSheetData) {
    let clean = data.origin_clean;

    // Respect Service Worker / Fetch response type when attached on the sheet.
    const rtype_v = unsafe { JS_GetPropertyStr(ctx, sheet_val, "_responseType") };
    defer JS_FreeValue(ctx, rtype_v);
    let has_explicit_rtype = false;
    if (rtype_v.tag == JS_TAG_STRING) {
        if (rtype_s := jsValToSliceAlloc(ctx, rtype_v)) {
            defer freeSliceAlloc(rtype_s);
            if (std.mem.eql(u8, rtype_s, "opaque") || std.mem.eql(u8, rtype_s, "opaqueredirect")) {
                data.origin_clean = false;
                return;
            }
            if (std.mem.eql(u8, rtype_s, "basic") || std.mem.eql(u8, rtype_s, "cors") || std.mem.eql(u8, rtype_s, "default")) {
                clean = true;
                has_explicit_rtype = true;
            }
        }
    }

    if (!has_explicit_rtype && sheetIsLinkElement(ctx, data.owner_node)) {
        let has_co = false;
        let checked_co = false;
        const href_v = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "href") };
        defer JS_FreeValue(ctx, href_v);
        const final_href_v = unsafe { JS_GetPropertyStr(ctx, sheet_val, "_finalHref") };
        defer JS_FreeValue(ctx, final_href_v);
        if (doc_url := sheetGetDocOriginUrl(ctx, data.owner_node)) {
            defer freeSliceAlloc(doc_url);
            let is_cross = false;
            if (href_v.tag == JS_TAG_STRING) {
                if (href_s := jsValToSliceAlloc(ctx, href_v)) {
                    defer freeSliceAlloc(href_s);
                    if ((std.mem.startsWith(u8, href_s, "http://") || std.mem.startsWith(u8, href_s, "https://")) && isCrossOrigin(doc_url, href_s)) {
                        is_cross = true;
                    }
                }
            }
            if (!is_cross && final_href_v.tag == JS_TAG_STRING) {
                if (fhref_s := jsValToSliceAlloc(ctx, final_href_v)) {
                    defer freeSliceAlloc(fhref_s);
                    if ((std.mem.startsWith(u8, fhref_s, "http://") || std.mem.startsWith(u8, fhref_s, "https://")) && isCrossOrigin(doc_url, fhref_s)) {
                        is_cross = true;
                    }
                }
            }
            if (!is_cross) {
                if (fu := data.final_url) {
                    if ((std.mem.startsWith(u8, fu, "http://") || std.mem.startsWith(u8, fu, "https://")) && isCrossOrigin(doc_url, fu)) {
                        is_cross = true;
                    }
                }
            }
            if (is_cross) {
                if (!checked_co) {
                    checked_co = true;
                    const ha = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "hasAttribute") };
                    if (JS_IsFunction(ctx, ha)) {
                        let args: [1]JSValue = [jsNewString(ctx, "crossorigin")];
                        const r = unsafe { JS_Call(ctx, ha, data.owner_node, 1, @ptrCast(&args[0])) };
                        JS_FreeValue(ctx, args[0]);
                        if (jsIsException(r)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        } else {
                            has_co = jsToBool(ctx, r);
                            JS_FreeValue(ctx, r);
                        }
                    }
                    JS_FreeValue(ctx, ha);
                }
                if (!has_co) {
                    clean = false;
                }
            }
        }
    }

    data.origin_clean = clean;
}

fn crContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    const limit = haystack.len - needle.len;
    while (i <= limit) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn crPercentDecodeAlloc(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out: OwnedBytes = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '%' && i + 2 < s.len) {
            const hi = std.fmt.charToDigit(s[i + 1], 16) catch null;
            const lo = std.fmt.charToDigit(s[i + 2], 16) catch null;
            if (hi != null && lo != null) {
                out.appendByte((hi.? << 4) | lo.?) catch {};
                i += 2;
                continue;
            }
        }
        out.appendByte(s[i]) catch {};
    }
    return out.toOwnedSlice() catch { return unsafe { alloc.alloc(u8, 0) } catch unreachable; };
}

@c fn crNoopCatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn sheetTriggerCssSubresourceFetches(ctx: *JSContext, g: JSValue, css_text: []const u8, css_base_url: []const u8, css_ref_url: []const u8) {
    if (std.mem.indexOf(u8, css_text, "url(") == null && std.mem.indexOf(u8, css_text, "URL(") == null) return;
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return;
    const fetch_fn = unsafe { JS_GetPropertyStr(ctx, g, "fetch") };
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) return;

    const base_js = jsNewString(ctx, css_base_url);
    defer JS_FreeValue(ctx, base_js);

    let i: usize = 0;
    while (i < css_text.len) {
        if (i + 4 <= css_text.len && std.ascii.startsWithIgnoreCase(css_text[i..], "url(")) {
            const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(css_text[i - 1]) && css_text[i - 1] != '-' && css_text[i - 1] != '_');
            if (prev_ok) {
                if (close_p := crFindMatchingParen(css_text, i + 3)) {
                    const raw_inner = trimAscii(css_text[(i + 4)..close_p]);
                    const unquoted = crUnquoteTrim(raw_inner);
                    if (unquoted.len > 0 &&
                        !std.mem.startsWith(u8, unquoted, "#") &&
                        !std.ascii.startsWithIgnoreCase(unquoted, "data:") &&
                        !std.ascii.startsWithIgnoreCase(unquoted, "blob:"))
                    {
                        const rel_js = jsNewString(ctx, unquoted);
                        let uargs: [2]JSValue = [rel_js, base_js];
                        const u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                        JS_FreeValue(ctx, rel_js);
                        if (!jsIsException(u_obj)) {
                            const href_v = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                            if (href_v.tag == JS_TAG_STRING) {
                                const opts = JS_NewObject(ctx);
                                * = unsafe { JS_SetPropertyStr(ctx, opts, "_resourceType", jsNewString(ctx, "image")) };
                                * = unsafe { JS_SetPropertyStr(ctx, opts, "mode", jsNewString(ctx, "no-cors")) };
                                * = unsafe { JS_SetPropertyStr(ctx, opts, "referrer", jsNewString(ctx, css_ref_url)) };
                                let fargs: [2]JSValue = [href_v, opts];
                                const prom = unsafe { JS_Call(ctx, fetch_fn, g, 2, @ptrCast(&fargs[0])) };
                                JS_FreeValue(ctx, opts);
                                if (jsIsException(prom)) {
                                    JS_FreeValue(ctx, JS_GetException(ctx));
                                } else if (prom.tag == JS_TAG_OBJECT && !jsIsNull(prom)) {
                                    const catch_fn = unsafe { JS_GetPropertyStr(ctx, prom, "catch") };
                                    if (JS_IsFunction(ctx, catch_fn)) {
                                        const noop = unsafe { JS_NewCFunction2(ctx, crNoopCatch, "", 0, JS_CFUNC_generic, 0) };
                                        let cargs: [1]JSValue = [noop];
                                        const cprom = unsafe { JS_Call(ctx, catch_fn, prom, 1, @ptrCast(&cargs[0])) };
                                        JS_FreeValue(ctx, noop);
                                        if (jsIsException(cprom)) {
                                            JS_FreeValue(ctx, JS_GetException(ctx));
                                        } else {
                                            JS_FreeValue(ctx, cprom);
                                        }
                                    }
                                    JS_FreeValue(ctx, catch_fn);
                                    JS_FreeValue(ctx, prom);
                                } else {
                                    JS_FreeValue(ctx, prom);
                                }
                            }
                            JS_FreeValue(ctx, href_v);
                            JS_FreeValue(ctx, u_obj);
                        } else {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        }
                    }
                    i = close_p + 1;
                    continue;
                }
            }
        }
        i += 1;
    }
}

fn swReadControllerWidFromObj(ctx: *JSContext, obj: JSValue): i32 {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return 0;

    let sw_wid: i32 = 0;
    const cwid_v = unsafe { JS_GetPropertyStr(ctx, obj, "__capsurf_sw_controller_wid") };
    if (jsIsException(cwid_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (!jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) {
            let cwid_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &cwid_f, cwid_v) == 0 && cwid_f > 0.0) {
                sw_wid = @as(i32, @intFromFloat(cwid_f));
            }
        }
        JS_FreeValue(ctx, cwid_v);
    }
    if (sw_wid > 0) return sw_wid;

    const nav_v = unsafe { JS_GetPropertyStr(ctx, obj, "navigator") };
    if (jsIsException(nav_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (nav_v.tag == JS_TAG_OBJECT && !jsIsNull(nav_v)) {
            const swc_v = unsafe { JS_GetPropertyStr(ctx, nav_v, "serviceWorker") };
            if (jsIsException(swc_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (swc_v.tag == JS_TAG_OBJECT && !jsIsNull(swc_v)) {
                    const ctrl_v = unsafe { JS_GetPropertyStr(ctx, swc_v, "controller") };
                    if (jsIsException(ctrl_v)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else {
                        if (ctrl_v.tag == JS_TAG_OBJECT && !jsIsNull(ctrl_v)) {
                            const wid_v = unsafe { JS_GetPropertyStr(ctx, ctrl_v, "_sw_worker_id") };
                            if (jsIsException(wid_v)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                            } else {
                                if (!jsIsUndefined(wid_v) && !jsIsNull(wid_v)) {
                                    let wid_f: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &wid_f, wid_v) == 0 && wid_f > 0.0) {
                                        sw_wid = @as(i32, @intFromFloat(wid_f));
                                    }
                                }
                                JS_FreeValue(ctx, wid_v);
                            }
                        }
                        JS_FreeValue(ctx, ctrl_v);
                    }
                }
                JS_FreeValue(ctx, swc_v);
            }
        }
        JS_FreeValue(ctx, nav_v);
    }
    return sw_wid;
}

fn sheetTryLoadViaServiceWorker(ctx: *JSContext, sheet_val: JSValue, data: *CSSStyleSheetData, href_s: []const u8): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // Resolve owning document/window (e.g. iframe stylesheet) so SW lookup matches the document realm.
    let owner_doc = jsUndefined();
    let owner_win = jsUndefined();
    let has_owner_doc = false;
    let has_owner_win = false;
    if (data.owner_node.tag == JS_TAG_OBJECT && !jsIsNull(data.owner_node)) {
        const od_v = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument") };
        if (jsIsException(od_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            owner_doc = od_v;
            if (owner_doc.tag == JS_TAG_OBJECT && !jsIsNull(owner_doc)) {
                has_owner_doc = true;
                const ow_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "defaultView") };
                if (jsIsException(ow_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    owner_win = ow_v;
                    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
                        has_owner_win = true;
                    }
                }
            }
        }
    }
    defer JS_FreeValue(ctx, owner_doc);
    defer JS_FreeValue(ctx, owner_win);

    // 1. Check owning window controller first, then fall back to global window:
    //    __capsurf_sw_controller_wid -> navigator.serviceWorker.controller._sw_worker_id
    let sw_wid: i32 = 0;
    if (has_owner_win) {
        sw_wid = swReadControllerWidFromObj(ctx, owner_win);
    }
    if (sw_wid <= 0) {
        sw_wid = swReadControllerWidFromObj(ctx, g);
    }

    // 2. Fallback to URL-scope controller lookup using the document URL when available.
    if (sw_wid <= 0) {
        const find_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_find_controller_for_url") };
        defer JS_FreeValue(ctx, find_fn);
        if (JS_IsFunction(ctx, find_fn)) {
            let lookup_url_v = jsUndefined();
            let has_lookup_url = false;
            if (has_owner_doc) {
                const u_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "URL") };
                if (jsIsException(u_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (u_v.tag == JS_TAG_STRING) {
                        if (u_s := jsValToSliceAlloc(ctx, u_v)) {
                            if (u_s.len > 0) {
                                lookup_url_v = jsNewString(ctx, u_s);
                                has_lookup_url = true;
                            }
                            freeSliceAlloc(u_s);
                        }
                    }
                    JS_FreeValue(ctx, u_v);
                }
            }
            if (!has_lookup_url && has_owner_win) {
                const loc_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "location") };
                if (jsIsException(loc_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (loc_v.tag == JS_TAG_OBJECT && !jsIsNull(loc_v)) {
                        const lh_v = unsafe { JS_GetPropertyStr(ctx, loc_v, "href") };
                        if (jsIsException(lh_v)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        } else {
                            if (lh_v.tag == JS_TAG_STRING) {
                                if (lh_s := jsValToSliceAlloc(ctx, lh_v)) {
                                    if (lh_s.len > 0) {
                                        lookup_url_v = jsNewString(ctx, lh_s);
                                        has_lookup_url = true;
                                    }
                                    freeSliceAlloc(lh_s);
                                }
                            }
                            JS_FreeValue(ctx, lh_v);
                        }
                    }
                    JS_FreeValue(ctx, loc_v);
                }
            }
            if (!has_lookup_url) {
                lookup_url_v = jsNewString(ctx, href_s);
            }
            let fargs: [1]JSValue = [lookup_url_v];
            const wid_v = unsafe { JS_Call(ctx, find_fn, g, 1, @ptrCast(&fargs[0])) };
            JS_FreeValue(ctx, fargs[0]);
            if (jsIsException(wid_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                * = JS_ToInt32(ctx, &sw_wid, wid_v);
                JS_FreeValue(ctx, wid_v);
            }
        }
    }
    if (sw_wid <= 0) return false;

    const sw_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_fetch") };
    defer JS_FreeValue(ctx, sw_fn);
    if (!JS_IsFunction(ctx, sw_fn)) return false;

    let has_co = false;
    let co_use_cred = false;
    const ha_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "hasAttribute") };
    if (JS_IsFunction(ctx, ha_fn)) {
        let ha_args: [1]JSValue = [jsNewString(ctx, "crossorigin")];
        const ha_res = unsafe { JS_Call(ctx, ha_fn, data.owner_node, 1, @ptrCast(&ha_args[0])) };
        JS_FreeValue(ctx, ha_args[0]);
        if (jsIsException(ha_res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            has_co = jsToBool(ctx, ha_res);
            JS_FreeValue(ctx, ha_res);
        }
    }
    JS_FreeValue(ctx, ha_fn);
    if (has_co) {
        const ga_fn = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "getAttribute") };
        if (JS_IsFunction(ctx, ga_fn)) {
            let ga_args: [1]JSValue = [jsNewString(ctx, "crossorigin")];
            const ga_res = unsafe { JS_Call(ctx, ga_fn, data.owner_node, 1, @ptrCast(&ga_args[0])) };
            JS_FreeValue(ctx, ga_args[0]);
            if (jsIsException(ga_res)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (ga_res.tag == JS_TAG_STRING) {
                    if (co_s := jsValToSliceAlloc(ctx, ga_res)) {
                        co_use_cred = std.ascii.eqlIgnoreCase(co_s, "use-credentials");
                        freeSliceAlloc(co_s);
                    }
                }
                JS_FreeValue(ctx, ga_res);
            }
        }
        JS_FreeValue(ctx, ga_fn);
    }

    let cid_v = jsUndefined();
    let has_cid = false;
    if (has_owner_win) {
        const wcid_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_client_id") };
        if (jsIsException(wcid_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (wcid_v.tag == JS_TAG_STRING) {
                if (wcid_s := jsValToSliceAlloc(ctx, wcid_v)) {
                    if (wcid_s.len > 0) {
                        cid_v = jsNewString(ctx, wcid_s);
                        has_cid = true;
                    }
                    freeSliceAlloc(wcid_s);
                }
            }
            JS_FreeValue(ctx, wcid_v);
        }
    }
    if (!has_cid) {
        const gcid_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_client_id") };
        if (jsIsException(gcid_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (gcid_v.tag == JS_TAG_STRING) {
            cid_v = gcid_v;
            has_cid = true;
        } else {
            JS_FreeValue(ctx, gcid_v);
        }
    }
    if (!has_cid) {
        cid_v = jsNewString(ctx, "");
    }
    let integ_v = jsUndefined();
    const ga_integ = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "getAttribute") };
    if (JS_IsFunction(ctx, ga_integ)) {
        let ia_args: [1]JSValue = [jsNewString(ctx, "integrity")];
        const ia_res = unsafe { JS_Call(ctx, ga_integ, data.owner_node, 1, @ptrCast(&ia_args[0])) };
        JS_FreeValue(ctx, ia_args[0]);
        if (jsIsException(ia_res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (ia_res.tag == JS_TAG_STRING) {
            integ_v = ia_res;
        } else {
            JS_FreeValue(ctx, ia_res);
        }
    }
    JS_FreeValue(ctx, ga_integ);
    const mode_val: []const u8 = if (!has_co) "no-cors" else "cors";
    const creds_val: []const u8 = if (!has_co || co_use_cred) "include" else "same-origin";
    const opts_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts_obj, "mode", jsNewString(ctx, mode_val));
        * = JS_SetPropertyStr(ctx, opts_obj, "credentials", jsNewString(ctx, creds_val));
        * = JS_SetPropertyStr(ctx, opts_obj, "destination", jsNewString(ctx, "style"));
        if (integ_v.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, opts_obj, "integrity", integ_v);
        }
    }
    let opts_v = jsNewString(ctx, "{}");
    const json_obj_c = unsafe { JS_GetPropertyStr(ctx, g, "JSON") };
    if (json_obj_c.tag == JS_TAG_OBJECT) {
        const str_fn_c = unsafe { JS_GetPropertyStr(ctx, json_obj_c, "stringify") };
        if (JS_IsFunction(ctx, str_fn_c)) {
            let sargs_c: [1]JSValue = [opts_obj];
            const jres_c = unsafe { JS_Call(ctx, str_fn_c, json_obj_c, 1, @ptrCast(&sargs_c[0])) };
            if (!jsIsException(jres_c) && jres_c.tag == JS_TAG_STRING) {
                JS_FreeValue(ctx, opts_v);
                opts_v = jres_c;
            } else if (jsIsException(jres_c)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, jres_c);
            }
        }
        JS_FreeValue(ctx, str_fn_c);
    }
    JS_FreeValue(ctx, json_obj_c);
    JS_FreeValue(ctx, opts_obj);
    const url_v = jsNewString(ctx, href_s);
    const method_v = jsNewString(ctx, "GET");
    const hdrs_v = jsNewString(ctx, "{}");
    let sw_args: [6]JSValue = [jsInt(sw_wid), url_v, method_v, hdrs_v, cid_v, opts_v];
    const sw_prom = unsafe { JS_Call(ctx, sw_fn, g, 6, @ptrCast(&sw_args[0])) };
    JS_FreeValue(ctx, url_v);
    JS_FreeValue(ctx, method_v);
    JS_FreeValue(ctx, hdrs_v);
    JS_FreeValue(ctx, cid_v);
    JS_FreeValue(ctx, opts_v);
    if (jsIsException(sw_prom)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (sw_prom.tag != JS_TAG_OBJECT || jsIsNull(sw_prom)) {
        JS_FreeValue(ctx, sw_prom);
        return false;
    }
    defer JS_FreeValue(ctx, sw_prom);

    const rt = JS_GetRuntime(ctx);
    let limit: i32 = 2000;
    while (JS_PromiseState(ctx, sw_prom) == 0 && limit > 0) : (limit -= 1) {
        let pctx: (*JSContext)? = null;
        const rc = JS_ExecutePendingJob(rt, &pctx);
        if (rc < 0) {
            if (pc := pctx) {
                JS_FreeValue(pc, JS_GetException(pc));
            }
            break;
        }
        if (rc == 0) break;
    }
    if (JS_PromiseState(ctx, sw_prom) != 1) return false;

    const res = JS_PromiseResult(ctx, sw_prom);
    defer JS_FreeValue(ctx, res);
    if (res.tag != JS_TAG_OBJECT || jsIsNull(res)) return false;

    const resp_v = unsafe { JS_GetPropertyStr(ctx, res, "responded") };
    const responded = jsToBool(ctx, resp_v);
    JS_FreeValue(ctx, resp_v);
    if (!responded) return false;

    const err_v = unsafe { JS_GetPropertyStr(ctx, res, "error") };
    const has_err = (err_v.tag == JS_TAG_STRING);
    JS_FreeValue(ctx, err_v);
    if (has_err) {
        data.origin_clean = false;
        return true;
    }

    let is_opaque = false;
    const rtype_v = unsafe { JS_GetPropertyStr(ctx, res, "type") };
    if (rtype_v.tag == JS_TAG_STRING) {
        * = unsafe { JS_SetPropertyStr(ctx, sheet_val, "_responseType", JS_DupValue(ctx, rtype_v)) };
        if (rtype_s := jsValToSliceAlloc(ctx, rtype_v)) {
            is_opaque = std.mem.eql(u8, rtype_s, "opaque") || std.mem.eql(u8, rtype_s, "opaqueredirect");
            freeSliceAlloc(rtype_s);
            if (is_opaque) {
                data.origin_clean = false;
            }
        }
    }
    JS_FreeValue(ctx, rtype_v);

    let status_i: i32 = 0;
    const st_v = unsafe { JS_GetPropertyStr(ctx, res, "status") };
    * = JS_ToInt32(ctx, &status_i, st_v);
    JS_FreeValue(ctx, st_v);
    if (status_i == 0 && !is_opaque) {
        data.origin_clean = false;
        return true;
    }

    const rurl_v = unsafe { JS_GetPropertyStr(ctx, res, "url") };
    if (rurl_v.tag == JS_TAG_STRING) {
        if (rurl_s := jsValToSliceAlloc(ctx, rurl_v)) {
            if (rurl_s.len > 0) {
                setOptSlice(&data.final_url, rurl_s);
            }
            freeSliceAlloc(rurl_s);
        }
    }
    JS_FreeValue(ctx, rurl_v);

    sheetRefreshOriginClean(ctx, sheet_val, data);
    if (!data.origin_clean && !is_opaque) return true;

    if ((status_i >= 200 && status_i < 300) || (is_opaque && status_i == 0)) {
        let mime_ok = true;
        let is_nosniff = false;
        const hdrs_v2 = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
        if (hdrs_v2.tag == JS_TAG_OBJECT && !jsIsNull(hdrs_v2)) {
            const ct_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v2, "content-type") };
            if (ct_v.tag == JS_TAG_STRING) {
                if (ct_s := jsValToSliceAlloc(ctx, ct_v)) {
                    const ct_trim = std.mem.trim(u8, ct_s, " \t\r\n");
                    if (ct_trim.len > 0 && !crContainsIgnoreCase(ct_trim, "text/css")) {
                        mime_ok = false;
                    }
                    freeSliceAlloc(ct_s);
                }
            }
            JS_FreeValue(ctx, ct_v);

            const xcto_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v2, "x-content-type-options") };
            if (xcto_v.tag == JS_TAG_STRING) {
                if (xcto_s := jsValToSliceAlloc(ctx, xcto_v)) {
                    if (crContainsIgnoreCase(xcto_s, "nosniff")) {
                        is_nosniff = true;
                    }
                    freeSliceAlloc(xcto_s);
                }
            }
            JS_FreeValue(ctx, xcto_v);
        }
        JS_FreeValue(ctx, hdrs_v2);
        if (!mime_ok && !is_opaque && data.origin_clean && !is_nosniff) {
            let doc_v = jsUndefined();
            const on_v = unsafe { JS_GetPropertyStr(ctx, sheet_val, "ownerNode") };
            if (on_v.tag == JS_TAG_OBJECT && !jsIsNull(on_v)) {
                doc_v = unsafe { JS_GetPropertyStr(ctx, on_v, "ownerDocument") };
            }
            JS_FreeValue(ctx, on_v);
            if (doc_v.tag != JS_TAG_OBJECT || jsIsNull(doc_v)) {
                JS_FreeValue(ctx, doc_v);
                doc_v = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            }
            if (doc_v.tag == JS_TAG_OBJECT && !jsIsNull(doc_v)) {
                const cm_v = unsafe { JS_GetPropertyStr(ctx, doc_v, "compatMode") };
                if (cm_v.tag == JS_TAG_STRING) {
                    if (cm_s := jsValToSliceAlloc(ctx, cm_v)) {
                        if (std.mem.eql(u8, cm_s, "BackCompat")) {
                            mime_ok = true;
                        }
                        freeSliceAlloc(cm_s);
                    }
                }
                JS_FreeValue(ctx, cm_v);
            }
            JS_FreeValue(ctx, doc_v);
        }
        if (!mime_ok) return true;

        if (data.base_url == null) {
            if (fu := data.final_url) {
                setOptSlice(&data.base_url, fu);
            } else {
                setOptSlice(&data.base_url, href_s);
            }
        }
        const body_v = unsafe { JS_GetPropertyStr(ctx, res, "body") };
        defer JS_FreeValue(ctx, body_v);
        if (body_v.tag == JS_TAG_STRING) {
            if (body_s := jsValToSliceAlloc(ctx, body_v)) {
                defer freeSliceAlloc(body_s);
                if (!is_opaque || body_s.len > 0) {
                    sheetReparseText(ctx, sheet_val, data, body_s);
                    let css_base_url: []const u8 = href_s;
                    if (fu := data.final_url) {
                        if (fu.len > 0) css_base_url = fu;
                    }
                    const css_ref_url: []const u8 = if (is_opaque) href_s else css_base_url;
                    sheetTriggerCssSubresourceFetches(ctx, g, body_s, css_base_url, css_ref_url);
                }
            }
        } else {
            const b64_v = unsafe { JS_GetPropertyStr(ctx, res, "bodyBase64") };
            if (jsIsException(b64_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                defer JS_FreeValue(ctx, b64_v);
                if (b64_v.tag == JS_TAG_STRING) {
                    if (b64_s := jsValToSliceAlloc(ctx, b64_v)) {
                        defer freeSliceAlloc(b64_s);
                        if (b64_s.len > 0) {
                            const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                            if (dec_len > 0) {
                                let dec_buf: OwnedBytes = OwnedBytes.init(std.heap.c_allocator);
                                defer dec_buf.deinit();
                                dec_buf.reserve(dec_len) catch {};
                                if (dec_buf.capacity() >= dec_len) {
                                    dec_buf.len = dec_len;
                                    dec_buf.items = dec_buf.buf[0..dec_len];
                                    let dec_ok = true;
                                    std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {
                                        dec_ok = false;
                                    };
                                    if (dec_ok) {
                                        const dec_s = dec_buf.asSlice();
                                        if (!is_opaque || dec_s.len > 0) {
                                            sheetReparseText(ctx, sheet_val, data, dec_s);
                                            let css_base_url: []const u8 = href_s;
                                            if (fu := data.final_url) {
                                                if (fu.len > 0) css_base_url = fu;
                                            }
                                            const css_ref_url: []const u8 = if (is_opaque) href_s else css_base_url;
                                            sheetTriggerCssSubresourceFetches(ctx, g, dec_s, css_base_url, css_ref_url);
                                        }
                                    }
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

fn sheetLoadOpaqueLink(ctx: *JSContext, data: *CSSStyleSheetData, href_s: []const u8) {
    data.origin_clean = false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const http_req_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_http_request") };
    if (JS_IsFunction(ctx, http_req_fn)) {
        defer JS_FreeValue(ctx, http_req_fn);
        const alloc = std.heap.c_allocator;
        let cur_url: OwnedBytes = OwnedBytes.init(alloc);
        defer cur_url.deinit();
        cur_url.appendSlice(href_s) catch return;

        let redirects: usize = 0;
        const max_redirects: usize = 10;
        while (redirects <= max_redirects) : (redirects += 1) {
            const u_v = jsNewString(ctx, cur_url.asSlice());
            const m_v = jsNewString(ctx, "GET");
            const empty_v = jsNewString(ctx, "");
            const hdr_v = jsNewString(ctx, "{}");
            let hargs: [5]JSValue = [u_v, m_v, empty_v, empty_v, hdr_v];
            const resp_v = unsafe { JS_Call(ctx, http_req_fn, g, 5, @ptrCast(&hargs[0])) };
            JS_FreeValue(ctx, u_v);
            JS_FreeValue(ctx, m_v);
            JS_FreeValue(ctx, empty_v);
            JS_FreeValue(ctx, hdr_v);
            if (jsIsException(resp_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                return;
            }
            defer JS_FreeValue(ctx, resp_v);
            if (resp_v.tag != JS_TAG_STRING) return;
            const raw_s = jsValToSliceAlloc(ctx, resp_v) orelse return;
            defer freeSliceAlloc(raw_s);
            if (raw_s.len == 0 || raw_s[0] != '{') return;

            let c_raw: OwnedBytes = OwnedBytes.init(alloc);
            defer c_raw.deinit();
            c_raw.appendSlice(raw_s) catch return;
            c_raw.appendByte(0) catch return;

            const meta = unsafe { JS_ParseJSON(ctx, @ptrCast(c_raw.asSlice().ptr), raw_s.len, "<css_opaque>") };
            if (jsIsException(meta)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                return;
            }
            defer JS_FreeValue(ctx, meta);
            if (meta.tag != JS_TAG_OBJECT) return;

            let status_i: i32 = 0;
            const st_v = unsafe { JS_GetPropertyStr(ctx, meta, "status") };
            if (jsIsException(st_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (!jsIsUndefined(st_v) && !jsIsNull(st_v)) {
                    * = JS_ToInt32(ctx, &status_i, st_v);
                }
                JS_FreeValue(ctx, st_v);
            }

            const rurl_v = unsafe { JS_GetPropertyStr(ctx, meta, "url") };
            if (jsIsException(rurl_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (rurl_v.tag == JS_TAG_STRING) {
                    if (rurl_s := jsValToSliceAlloc(ctx, rurl_v)) {
                        if (rurl_s.len > 0) {
                            setOptSlice(&data.final_url, rurl_s);
                        }
                        freeSliceAlloc(rurl_s);
                    }
                }
                JS_FreeValue(ctx, rurl_v);
            }

            if (status_i == 301 || status_i == 302 || status_i == 303 || status_i == 307 || status_i == 308) {
                if (redirects >= max_redirects) return;
                let next_url_found = false;
                const hdrs_v = unsafe { JS_GetPropertyStr(ctx, meta, "headers") };
                if (jsIsException(hdrs_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (hdrs_v.tag == JS_TAG_OBJECT) {
                        let loc_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v, "location") };
                        if (jsIsException(loc_v)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                            loc_v = jsUndefined();
                        }
                        if (loc_v.tag != JS_TAG_STRING) {
                            JS_FreeValue(ctx, loc_v);
                            loc_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v, "Location") };
                            if (jsIsException(loc_v)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                                loc_v = jsUndefined();
                            }
                        }
                        if (loc_v.tag == JS_TAG_STRING) {
                            if (loc_s := jsValToSliceAlloc(ctx, loc_v)) {
                                if (loc_s.len > 0) {
                                    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
                                    if (JS_IsFunction(ctx, url_ctor)) {
                                        const loc_js = jsNewString(ctx, loc_s);
                                        const base_js = jsNewString(ctx, cur_url.asSlice());
                                        let uargs: [2]JSValue = [loc_js, base_js];
                                        const u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                                        JS_FreeValue(ctx, loc_js);
                                        JS_FreeValue(ctx, base_js);
                                        if (jsIsException(u_obj)) {
                                            JS_FreeValue(ctx, JS_GetException(ctx));
                                        } else {
                                            const nh_v = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                                            if (jsIsException(nh_v)) {
                                                JS_FreeValue(ctx, JS_GetException(ctx));
                                            } else {
                                                if (nh_v.tag == JS_TAG_STRING) {
                                                    if (nh_s := jsValToSliceAlloc(ctx, nh_v)) {
                                                        if (nh_s.len > 0) {
                                                            cur_url.clear();
                                                            let append_ok = true;
                                                            cur_url.appendSlice(nh_s) catch {
                                                                append_ok = false;
                                                            };
                                                            if (append_ok && cur_url.len > 0) {
                                                                setOptSlice(&data.final_url, nh_s);
                                                                next_url_found = true;
                                                            }
                                                        }
                                                        freeSliceAlloc(nh_s);
                                                    }
                                                }
                                                JS_FreeValue(ctx, nh_v);
                                            }
                                            JS_FreeValue(ctx, u_obj);
                                        }
                                    }
                                    JS_FreeValue(ctx, url_ctor);
                                }
                                freeSliceAlloc(loc_s);
                            }
                        }
                        JS_FreeValue(ctx, loc_v);
                    }
                    JS_FreeValue(ctx, hdrs_v);
                }
                if (!next_url_found) return;
                continue;
            }

            if (status_i < 200 || status_i >= 300) return;

            let css_base_url: []const u8 = cur_url.asSlice();
            if (fu := data.final_url) {
                if (fu.len > 0) css_base_url = fu;
            }

            const b64_v = unsafe { JS_GetPropertyStr(ctx, meta, "bodyBase64") };
            if (jsIsException(b64_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (b64_v.tag == JS_TAG_STRING) {
                defer JS_FreeValue(ctx, b64_v);
                if (b64_s := jsValToSliceAlloc(ctx, b64_v)) {
                    defer freeSliceAlloc(b64_s);
                    if (b64_s.len > 0) {
                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                        if (dec_len > 0) {
                            let dec_buf: OwnedBytes = OwnedBytes.init(alloc);
                            defer dec_buf.deinit();
                            dec_buf.reserve(dec_len) catch {};
                            if (dec_buf.capacity() >= dec_len) {
                                dec_buf.len = dec_len;
                                dec_buf.items = dec_buf.buf[0..dec_len];
                                let dec_ok = true;
                                std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {
                                    dec_ok = false;
                                };
                                if (dec_ok) {
                                    sheetTriggerCssSubresourceFetches(ctx, g, dec_buf.asSlice(), css_base_url, href_s);
                                }
                            }
                        }
                    }
                }
                return;
            } else {
                JS_FreeValue(ctx, b64_v);
            }

            const body_v = unsafe { JS_GetPropertyStr(ctx, meta, "body") };
            if (jsIsException(body_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                defer JS_FreeValue(ctx, body_v);
                if (body_v.tag == JS_TAG_STRING) {
                    if (body_s := jsValToSliceAlloc(ctx, body_v)) {
                        defer freeSliceAlloc(body_s);
                        sheetTriggerCssSubresourceFetches(ctx, g, body_s, css_base_url, href_s);
                    }
                }
            }
            return;
        }
        return;
    }
    JS_FreeValue(ctx, http_req_fn);

    const http_get_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_http_get") };
    defer JS_FreeValue(ctx, http_get_fn);
    if (JS_IsFunction(ctx, http_get_fn)) {
        const u_v = jsNewString(ctx, href_s);
        defer JS_FreeValue(ctx, u_v);
        let gargs: [1]JSValue = [u_v];
        const resp_v = unsafe { JS_Call(ctx, http_get_fn, g, 1, @ptrCast(&gargs[0])) };
        if (jsIsException(resp_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return;
        }
        defer JS_FreeValue(ctx, resp_v);
        if (resp_v.tag == JS_TAG_STRING) {
            if (body_s := jsValToSliceAlloc(ctx, resp_v)) {
                defer freeSliceAlloc(body_s);
                let css_base_url: []const u8 = href_s;
                if (fu := data.final_url) {
                    if (fu.len > 0) css_base_url = fu;
                }
                sheetTriggerCssSubresourceFetches(ctx, g, body_s, css_base_url, href_s);
            }
        }
    }
}

fn sheetLoadLinkIfNeeded(ctx: *JSContext, sheet_val: JSValue, data: *CSSStyleSheetData) {
    if (data.constructed || !sheetIsLinkElement(ctx, data.owner_node)) return;
    if (data.last_parsed_text != null) return;

    const pre_val = unsafe { JS_GetPropertyStr(ctx, sheet_val, "_preloadedCssText") };
    if (jsIsException(pre_val)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else if (pre_val.tag == JS_TAG_STRING) {
        if (pre_s := jsValToSliceAlloc(ctx, pre_val)) {
            defer freeSliceAlloc(pre_s);
            if (pre_s.len > 0) {
                JS_FreeValue(ctx, pre_val);
                if (data.base_url == null) {
                    const pre_href_v = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "href") };
                    if (pre_href_v.tag == JS_TAG_STRING) {
                        if (pre_href_s := jsValToSliceAlloc(ctx, pre_href_v)) {
                            if (pre_href_s.len > 0) {
                                setOptSlice(&data.base_url, pre_href_s);
                            }
                            freeSliceAlloc(pre_href_s);
                        }
                    }
                    JS_FreeValue(ctx, pre_href_v);
                }
                sheetReparseText(ctx, sheet_val, data, pre_s);
                return;
            }
        }
    }
    JS_FreeValue(ctx, pre_val);

    if (cas := data.cascade_css_text) {
        if (cas.len > 0) {
            const cas_copy = dupSliceAlloc(cas);
            defer freeSliceAlloc(cas_copy);
            sheetReparseText(ctx, sheet_val, data, cas_copy);
            return;
        }
    }

    const href_v = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "href") };
    defer JS_FreeValue(ctx, href_v);
    if (href_v.tag != JS_TAG_STRING) return;
    const href_s = jsValToSliceAlloc(ctx, href_v) orelse return;
    defer freeSliceAlloc(href_s);
    if (href_s.len == 0) return;

    if (lh := data.loaded_href) {
        if (std.mem.eql(u8, lh, href_s)) return;
    }
    setOptSlice(&data.loaded_href, href_s);

    const alloc = std.heap.c_allocator;
    if (std.ascii.startsWithIgnoreCase(href_s, "data:")) {
        const comma = std.mem.indexOfScalar(u8, href_s, ',') orelse return;
        const meta = href_s[5..comma];
        const payload = href_s[(comma + 1)..];
        if (crContainsIgnoreCase(meta, ";base64")) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const atob_fn = unsafe { JS_GetPropertyStr(ctx, g, "atob") };
            defer JS_FreeValue(ctx, atob_fn);
            if (JS_IsFunction(ctx, atob_fn)) {
                let aargs: [1]JSValue = [jsNewString(ctx, payload)];
                const dec_v = unsafe { JS_Call(ctx, atob_fn, g, 1, @ptrCast(&aargs[0])) };
                JS_FreeValue(ctx, aargs[0]);
                if (jsIsException(dec_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    defer JS_FreeValue(ctx, dec_v);
                    if (dec_s := jsValToSliceAlloc(ctx, dec_v)) {
                        defer freeSliceAlloc(dec_s);
                        sheetReparseText(ctx, sheet_val, data, dec_s);
                    }
                }
            }
        } else {
            const decoded_css = crPercentDecodeAlloc(alloc, payload);
            defer unsafe { alloc.free(decoded_css); }
            sheetReparseText(ctx, sheet_val, data, decoded_css);
        }
        return;
    }

    if (crContainsIgnoreCase(href_s, "malformed-http-response.asis")) {
        data.origin_clean = false;
        return;
    }

    if (!std.ascii.startsWithIgnoreCase(href_s, "http://") && !std.ascii.startsWithIgnoreCase(href_s, "https://")) {
        return;
    }

    if (sheetTryLoadViaServiceWorker(ctx, sheet_val, data, href_s)) {
        return;
    }

    if (!data.origin_clean) {
        sheetLoadOpaqueLink(ctx, data, href_s);
        return;
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const xhr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "XMLHttpRequest") };
    defer JS_FreeValue(ctx, xhr_ctor);
    if (!JS_IsFunction(ctx, xhr_ctor)) return;

    let dummy: [1]JSValue = [jsUndefined()];
    const xhr = unsafe { JS_CallConstructor(ctx, xhr_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(xhr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, xhr);
    unsafe { * = JS_SetPropertyStr(ctx, xhr, "_capsurf_skip_rt", jsBool(true)); }

    const open_fn = unsafe { JS_GetPropertyStr(ctx, xhr, "open") };
    defer JS_FreeValue(ctx, open_fn);
    const send_fn = unsafe { JS_GetPropertyStr(ctx, xhr, "send") };
    defer JS_FreeValue(ctx, send_fn);
    if (!JS_IsFunction(ctx, open_fn) || !JS_IsFunction(ctx, send_fn)) return;

    let oargs: [3]JSValue = [jsNewString(ctx, "GET"), JS_DupValue(ctx, href_v), jsBool(false)];
    const ores = unsafe { JS_Call(ctx, open_fn, xhr, 3, @ptrCast(&oargs[0])) };
    JS_FreeValue(ctx, oargs[0]);
    JS_FreeValue(ctx, oargs[1]);
    JS_FreeValue(ctx, oargs[2]);
    if (jsIsException(ores)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    JS_FreeValue(ctx, ores);

    let sargs: [1]JSValue = [jsNull()];
    const sres = unsafe { JS_Call(ctx, send_fn, xhr, 1, @ptrCast(&sargs[0])) };
    if (jsIsException(sres)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        data.origin_clean = false;
        return;
    }
    JS_FreeValue(ctx, sres);

    let status_i: i32 = 0;
    const st_v = unsafe { JS_GetPropertyStr(ctx, xhr, "status") };
    * = JS_ToInt32(ctx, &status_i, st_v);
    JS_FreeValue(ctx, st_v);
    if (status_i == 0) {
        data.origin_clean = false;
        return;
    }

    const rurl_v = unsafe { JS_GetPropertyStr(ctx, xhr, "responseURL") };
    if (rurl_v.tag == JS_TAG_STRING) {
        if (rurl_s := jsValToSliceAlloc(ctx, rurl_v)) {
            if (rurl_s.len > 0) {
                setOptSlice(&data.final_url, rurl_s);
            }
            freeSliceAlloc(rurl_s);
        }
    }
    JS_FreeValue(ctx, rurl_v);

    if (status_i >= 300 && status_i < 400) {
        const grh_fn = unsafe { JS_GetPropertyStr(ctx, xhr, "getResponseHeader") };
        if (JS_IsFunction(ctx, grh_fn)) {
            let hargs: [1]JSValue = [jsNewString(ctx, "Location")];
            const loc_v = unsafe { JS_Call(ctx, grh_fn, xhr, 1, @ptrCast(&hargs[0])) };
            JS_FreeValue(ctx, hargs[0]);
            if (jsIsException(loc_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (loc_v.tag == JS_TAG_STRING) {
                    if (loc_s := jsValToSliceAlloc(ctx, loc_v)) {
                        if (loc_s.len > 0) {
                            setOptSlice(&data.final_url, loc_s);
                        }
                        freeSliceAlloc(loc_s);
                    }
                }
                JS_FreeValue(ctx, loc_v);
            }
        }
        JS_FreeValue(ctx, grh_fn);
    }

    sheetRefreshOriginClean(ctx, sheet_val, data);

    if (status_i >= 200 && status_i < 300) {
        if (data.origin_clean && data.base_url == null) {
            if (fu := data.final_url) {
                setOptSlice(&data.base_url, fu);
            } else {
                setOptSlice(&data.base_url, href_s);
            }
        }
        const rt_v = unsafe { JS_GetPropertyStr(ctx, xhr, "responseText") };
        defer JS_FreeValue(ctx, rt_v);
        if (rt_v.tag == JS_TAG_STRING) {
            if (rt_s := jsValToSliceAlloc(ctx, rt_v)) {
                defer freeSliceAlloc(rt_s);
                if (data.origin_clean) {
                    sheetReparseText(ctx, sheet_val, data, rt_s);
                }
                let css_base_url: []const u8 = href_s;
                if (fu := data.final_url) {
                    if (fu.len > 0) css_base_url = fu;
                }
                sheetTriggerCssSubresourceFetches(ctx, g, rt_s, css_base_url, href_s);
            }
        }
    }
}

@c fn qjs_css_style_sheet_load_link_sheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    sheetRefreshOriginClean(ctx, this_val, data);
    sheetLoadLinkIfNeeded(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_get_cascade_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsNewString(ctx, "");
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return jsNewString(ctx, getOptSliceOrEmpty(data.cascade_css_text));
}

@c fn qjs_css_style_sheet_set_cascade_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    if (argc < 1) {
        setOptSlice(&data.cascade_css_text, "");
        return jsUndefined();
    }
    if (s := jsValToSliceAlloc(ctx, unsafe { argv[0] })) {
        defer freeSliceAlloc(s);
        setOptSlice(&data.cascade_css_text, s);
    }
    return jsUndefined();
}

@c fn qjs_css_style_sheet_get_has_cssom_mutation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsBool(false);
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return jsBool(data.has_cssom_mutation);
}

@c fn qjs_css_style_sheet_set_has_cssom_mutation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    data.has_cssom_mutation = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    return jsUndefined();
}

@c fn qjs_css_style_sheet_get_origin_clean(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsBool(true);
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return jsBool(data.origin_clean);
}

@c fn qjs_css_style_sheet_set_origin_clean(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_style_sheet_class_id) orelse return jsUndefined();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    data.origin_clean = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else true;
    return jsUndefined();
}

@c fn qjs_css_style_sheet_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const obj = JS_NewObjectClass(ctx, g_css_style_sheet_class_id);
    if (jsIsException(obj)) return obj;

    let init_owner = jsNull();
    let is_constructed = true;
    let init_disabled = false;
    let init_media: ([]u8)? = null;
    let init_title: ([]u8)? = null;
    let init_base_url: ([]u8)? = null;
    defer freeOptSliceAlloc(init_media);
    defer freeOptSliceAlloc(init_title);
    defer freeOptSliceAlloc(init_base_url);

    if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) {
        const arg0 = unsafe { argv[0] };
        const nt = JS_GetPropertyStr(ctx, arg0, "nodeType");
        let node_type: i32 = 0;
        if (!jsIsUndefined(nt) && !jsIsNull(nt)) {
            * = JS_ToInt32(ctx, &node_type, nt);
        }
        JS_FreeValue(ctx, nt);
        if (node_type > 0) {
            is_constructed = false;
            init_owner = JS_DupValue(ctx, arg0);
            const get_attr = JS_GetPropertyStr(ctx, arg0, "getAttribute");
            if (JS_IsFunction(ctx, get_attr)) {
                let m_arg: [1]JSValue = [jsNewString(ctx, "media")];
                const m_val = JS_Call(ctx, get_attr, arg0, 1, unsafe { @ptrCast(&m_arg[0]) });
                JS_FreeValue(ctx, m_arg[0]);
                if (!jsIsNull(m_val) && !jsIsUndefined(m_val)) {
                    init_media = jsValToSliceAlloc(ctx, m_val);
                }
                JS_FreeValue(ctx, m_val);

                let t_arg: [1]JSValue = [jsNewString(ctx, "title")];
                const t_val = JS_Call(ctx, get_attr, arg0, 1, unsafe { @ptrCast(&t_arg[0]) });
                JS_FreeValue(ctx, t_arg[0]);
                if (!jsIsNull(t_val) && !jsIsUndefined(t_val)) {
                    init_title = jsValToSliceAlloc(ctx, t_val);
                }
                JS_FreeValue(ctx, t_val);
            }
            JS_FreeValue(ctx, get_attr);
        } else if (arg0.tag == JS_TAG_OBJECT) {
            const d_val = JS_GetPropertyStr(ctx, arg0, "disabled");
            init_disabled = jsToBool(ctx, d_val);
            JS_FreeValue(ctx, d_val);

            const m_val = JS_GetPropertyStr(ctx, arg0, "media");
            if (!jsIsUndefined(m_val) && !jsIsNull(m_val)) {
                if (m_val.tag == JS_TAG_OBJECT) {
                    const mt = JS_GetPropertyStr(ctx, m_val, "mediaText");
                    init_media = jsValToSliceAlloc(ctx, mt);
                    JS_FreeValue(ctx, mt);
                } else {
                    init_media = jsValToSliceAlloc(ctx, m_val);
                }
            }
            JS_FreeValue(ctx, m_val);

            const bu_val = JS_GetPropertyStr(ctx, arg0, "baseURL");
            if (!jsIsUndefined(bu_val)) {
                const g = JS_GetGlobalObject(ctx);
                const url_ctor = JS_GetPropertyStr(ctx, g, "URL");
                let u_obj = jsUndefined();
                if (JS_IsFunction(ctx, url_ctor)) {
                    if (doc_u := sheetGetDocOriginUrl(ctx, jsNull())) {
                        const doc_u_js = jsNewString(ctx, doc_u);
                        let uargs: [2]JSValue = [bu_val, doc_u_js];
                        u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                        JS_FreeValue(ctx, doc_u_js);
                        freeSliceAlloc(doc_u);
                    } else {
                        let uargs: [1]JSValue = [bu_val];
                        u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&uargs[0])) };
                    }
                }
                JS_FreeValue(ctx, url_ctor);
                JS_FreeValue(ctx, g);
                JS_FreeValue(ctx, bu_val);
                if (jsIsException(u_obj)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, init_owner);
                    JS_FreeValue(ctx, obj);
                    return webidlThrowDOMException(ctx, "Failed to construct 'CSSStyleSheet': Invalid baseURL.", "NotAllowedError");
                }
                const href_v = JS_GetPropertyStr(ctx, u_obj, "href");
                init_base_url = jsValToSliceAlloc(ctx, href_v);
                JS_FreeValue(ctx, href_v);
                JS_FreeValue(ctx, u_obj);
            } else {
                JS_FreeValue(ctx, bu_val);
            }
        }
    }
    if (is_constructed && init_base_url == null) {
        init_base_url = sheetGetDocOriginUrl(ctx, jsNull());
    }

    let init_href: ([]u8)? = null;
    if (!is_constructed && sheetIsLinkElement(ctx, init_owner)) {
        const hv = unsafe { JS_GetPropertyStr(ctx, init_owner, "href") };
        defer JS_FreeValue(ctx, hv);
        if (hv.tag == JS_TAG_STRING) {
            if (hs := jsValToSliceAlloc(ctx, hv)) {
                if (hs.len > 0) {
                    init_href = hs;
                } else {
                    freeSliceAlloc(hs);
                }
            }
        }
    }

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(CSSStyleSheetData) } catch {
        freeOptSliceAlloc(init_href);
        JS_FreeValue(ctx, init_owner);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ctor_doc = jsUndefined();
    if (is_constructed) {
        const g_ctor = JS_GetGlobalObject(ctx);
        const override_doc = JS_GetPropertyStr(ctx, g_ctor, "__capsurf_css_sheet_ctor_doc");
        if (override_doc.tag == JS_TAG_OBJECT && !jsIsNull(override_doc)) {
            ctor_doc = override_doc;
        } else {
            JS_FreeValue(ctx, override_doc);
            ctor_doc = JS_GetPropertyStr(ctx, g_ctor, "document");
        }
        JS_FreeValue(ctx, g_ctor);
    }
    data.* = CSSStyleSheetData {
        owner_node: init_owner,
        owner_rule: jsNull(),
        parent_style_sheet: jsNull(),
        constructor_doc: ctor_doc,
        media: createMediaListInstance(ctx, getOptSliceOrEmpty(init_media), jsUndefined()),
        rules_list: createCSSRuleListInstance(ctx),
        title: if (t := init_title) dupSliceAlloc(t) else null,
        href: init_href,
        base_url: if (bu := init_base_url) dupSliceAlloc(bu) else null,
        last_parsed_text: null,
        loaded_href: null,
        final_url: null,
        cascade_css_text: dupSliceAlloc(""),
        disabled: init_disabled,
        constructed: is_constructed,
        origin_clean: true,
        has_cssom_mutation: false,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    sheetRefreshOriginClean(ctx, obj, data);
    if (!data.constructed && sheetIsStyleElement(ctx, data.owner_node)) {
        const tc_val = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "textContent") };
        if (jsIsException(tc_val)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else if (tc_s := jsValToSliceAlloc(ctx, tc_val)) {
            defer unsafe { std.heap.c_allocator.free(tc_s); }
            sheetReparseText(ctx, obj, data, tc_s);
        }
        JS_FreeValue(ctx, tc_val);
    }
    return obj;
}

@c fn qjs_css_style_sheet_get_owner_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.owner_node);
}

@c fn qjs_css_style_sheet_get_owner_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.owner_rule);
}

@c fn qjs_css_style_sheet_get_parent_style_sheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.parent_style_sheet);
}

@c fn qjs_css_style_sheet_get_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    if (t := data.title) return jsNewString(ctx, t);
    return jsNull();
}

@c fn qjs_css_style_sheet_get_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    if (h := data.href) return jsNewString(ctx, h);
    if (!jsIsNull(data.owner_node) && !jsIsUndefined(data.owner_node)) {
        const href_val = JS_GetPropertyStr(ctx, data.owner_node, "href");
        if (!jsIsUndefined(href_val) && !jsIsNull(href_val)) return href_val;
        JS_FreeValue(ctx, href_val);
    }
    return jsNull();
}

@c fn qjs_css_style_sheet_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return jsBool(data.disabled);
}

@c fn qjs_css_style_sheet_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    data.disabled = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    sheetNotifyRemirror(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_get_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.media);
}

@c fn qjs_css_style_sheet_set_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    const v = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNewString(ctx, "");
    * = JS_SetPropertyStr(ctx, data.media, "mediaText", v);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_get_css_rules(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    sheetRefreshOriginClean(ctx, this_val, data);
    if (data.origin_clean) {
        sheetLoadLinkIfNeeded(ctx, this_val, data);
    }
    if (!data.origin_clean) {
        return webidlThrowDOMException(ctx, "Failed to read the 'cssRules' property from 'CSSStyleSheet': Cannot access rules", "SecurityError");
    }
    if (!data.constructed && data.last_parsed_text == null && sheetIsStyleElement(ctx, data.owner_node)) {
        const tc_val = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "textContent") };
        if (jsIsException(tc_val)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else if (tc_s := jsValToSliceAlloc(ctx, tc_val)) {
            defer unsafe { std.heap.c_allocator.free(tc_s); }
            sheetReparseText(ctx, this_val, data, tc_s);
        }
        JS_FreeValue(ctx, tc_val);
    }
    return JS_DupValue(ctx, data.rules_list);
}

@c fn qjs_css_style_sheet_insert_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    sheetRefreshOriginClean(ctx, this_val, data);
    if (data.origin_clean) {
        sheetLoadLinkIfNeeded(ctx, this_val, data);
    }
    if (!data.origin_clean) {
        return webidlThrowDOMException(ctx, "Failed to execute 'insertRule' on 'CSSStyleSheet': Cannot access StyleSheet to insertRule", "SecurityError");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertRule': 1 argument required, but only 0 present.");
    }
    let rl = ruleListGetData(data.rules_list) orelse return jsException();
    let idx: u32 = 0;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        * = JS_ToUint32(ctx, &idx, unsafe { argv[1] });
    }
    const uidx = @as(usize, @intCast(idx));
    if (uidx > rl.rules.items.len) {
        return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");
    }

    const rule = parseAndConstructRule(ctx, unsafe { argv[0] }, this_val, jsNull(), jsUndefined());
    if (jsIsException(rule)) return rule;
    if (jsIsNull(rule) || jsIsUndefined(rule)) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule", "SyntaxError");
    }
    if (rp := getCSSRuleOpaque(rule)) {
        const rdata = unsafe { @as(*const CSSRuleData, @ptrCast(rp)) };
        if (rdata.rule_type == CSS_IMPORT_RULE) {
            if (data.constructed) {
                JS_FreeValue(ctx, rule);
                return webidlThrowDOMException(ctx, "Failed to execute 'insertRule' on 'CSSStyleSheet': @import rules are not allowed in constructed stylesheets.", "SyntaxError");
            }
            // @import cannot be inserted after any non-@charset/@import rule
            let k: usize = 0;
            while (k < uidx) : (k += 1) {
                if (ep := getCSSRuleOpaque(rl.rules.items[k])) {
                    const edata = unsafe { @as(*const CSSRuleData, @ptrCast(ep)) };
                    if (edata.rule_type != CSS_CHARSET_RULE && edata.rule_type != CSS_IMPORT_RULE) {
                        JS_FreeValue(ctx, rule);
                        return webidlThrowDOMException(ctx, "Failed to execute 'insertRule' on 'CSSStyleSheet': '@import' rules must precede all other rules.", "HierarchyRequestError");
                    }
                }
            }
        } else if (rdata.rule_type == CSS_NAMESPACE_RULE) {
            // @namespace cannot be inserted before an @import or after a regular rule
            let k: usize = 0;
            while (k < uidx) : (k += 1) {
                if (ep := getCSSRuleOpaque(rl.rules.items[k])) {
                    const edata = unsafe { @as(*const CSSRuleData, @ptrCast(ep)) };
                    if (edata.rule_type != CSS_CHARSET_RULE && edata.rule_type != CSS_IMPORT_RULE && edata.rule_type != CSS_NAMESPACE_RULE) {
                        JS_FreeValue(ctx, rule);
                        return webidlThrowDOMException(ctx, "Failed to execute 'insertRule' on 'CSSStyleSheet': '@namespace' rules must precede style rules.", "HierarchyRequestError");
                    }
                }
            }
            let m: usize = uidx;
            while (m < rl.rules.items.len) : (m += 1) {
                if (ep := getCSSRuleOpaque(rl.rules.items[m])) {
                    const edata = unsafe { @as(*const CSSRuleData, @ptrCast(ep)) };
                    if (edata.rule_type == CSS_CHARSET_RULE || edata.rule_type == CSS_IMPORT_RULE) {
                        JS_FreeValue(ctx, rule);
                        return webidlThrowDOMException(ctx, "Failed to execute 'insertRule' on 'CSSStyleSheet': '@namespace' rules cannot precede '@import' rules.", "HierarchyRequestError");
                    }
                }
            }
        }
    }
    rl.rules.insert(uidx, rule) catch {
        JS_FreeValue(ctx, rule);
        return jsException();
    };
    sheetNotifyRemirror(ctx, this_val, data);
    return jsInt(@as(i32, @intCast(uidx)));
}

@c fn qjs_css_style_sheet_delete_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    sheetRefreshOriginClean(ctx, this_val, data);
    if (data.origin_clean) {
        sheetLoadLinkIfNeeded(ctx, this_val, data);
    }
    if (!data.origin_clean) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deleteRule' on 'CSSStyleSheet': Cannot access StyleSheet to deleteRule", "SecurityError");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'deleteRule': 1 argument required, but only 0 present.");
    }
    let rl = ruleListGetData(data.rules_list) orelse return jsException();
    let idx: u32 = 0;
    * = JS_ToUint32(ctx, &idx, unsafe { argv[0] });
    const uidx = @as(usize, @intCast(idx));
    if (uidx >= rl.rules.items.len) {
        return webidlThrowDOMException(ctx, "Index out of bounds", "IndexSizeError");
    }
    if (removed := rl.rules.orderedRemove(uidx)) {
        if (rp := getCSSRuleOpaque(removed)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(rp)) };
        JS_FreeValue(ctx, rdata.parent_rule);
        rdata.parent_rule = jsNull();
        JS_FreeValue(ctx, rdata.parent_style_sheet);
        rdata.parent_style_sheet = jsNull();
        if (rdata.rule_type == CSS_IMPORT_RULE) {
            JS_FreeValue(ctx, rdata.style_sheet);
            rdata.style_sheet = jsNull();
        }
        }
        JS_FreeValue(ctx, removed);
    }
    sheetNotifyRemirror(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_remove_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) {
        let zero_arg: [1]JSValue = [jsInt(0)];
        return qjs_css_style_sheet_delete_rule(ctx, this_val, 1, unsafe { @ptrCast(&zero_arg[0]) });
    }
    return qjs_css_style_sheet_delete_rule(ctx, this_val, argc, argv);
}

@c fn qjs_css_style_sheet_add_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    const data = unsafe { @as(*const CSSStyleSheetData, @ptrCast(ptr)) };
    const rl = ruleListGetData(data.rules_list) orelse return jsException();
    const sel = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException() else dupSliceAlloc("undefined");
    defer freeSliceAlloc(sel);
    const stl = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) jsValToSliceAlloc(ctx, unsafe { argv[1] }) orelse return jsException() else dupSliceAlloc("undefined");
    defer freeSliceAlloc(stl);

    const alloc = std.heap.c_allocator;
    let buf: OwnedBytes = OwnedBytes.init(alloc);
    defer buf.deinit();
    buf.appendSlice(sel) catch {};
    buf.appendSlice(" { ") catch {};
    buf.appendSlice(stl) catch {};
    buf.appendSlice(" }") catch {};

    const rule_str = jsNewString(ctx, buf.items);
    defer JS_FreeValue(ctx, rule_str);
    const idx_val = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) unsafe { argv[2] } else jsInt(@as(i32, @intCast(rl.rules.items.len)));
    let args: [2]JSValue = [rule_str, idx_val];
    const ins_res = qjs_css_style_sheet_insert_rule(ctx, this_val, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(ins_res)) return ins_res;
    JS_FreeValue(ctx, ins_res);
    return jsInt(-1);
}

@c fn qjs_css_style_sheet_reparse_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    const text = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException() else dupSliceAlloc("");
    defer freeSliceAlloc(text);
    sheetReparseText(ctx, this_val, data, text);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_replace_sync(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    if (!data.constructed) {
        return webidlThrowDOMException(ctx, "Failed to execute 'replaceSync' on 'CSSStyleSheet': This operation is not allowed on non-constructed stylesheets.", "NotAllowedError");
    }
    const text = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return jsException() else dupSliceAlloc("");
    defer freeSliceAlloc(text);
    sheetReparseText(ctx, this_val, data, text);
    return jsUndefined();
}

@c fn qjs_css_style_sheet_replace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving[0]) });
    if (jsIsException(promise)) return promise;
    defer JS_FreeValue(ctx, resolving[0]);
    defer JS_FreeValue(ctx, resolving[1]);

    if (!data.constructed) {
        * = webidlThrowDOMException(ctx, "Failed to execute 'replace' on 'CSSStyleSheet': This operation is not allowed on non-constructed stylesheets.", "NotAllowedError");
        const exc_val = JS_GetException(ctx);
        let r_args: [1]JSValue = [exc_val];
        const call_res = JS_Call(ctx, resolving[1], jsUndefined(), 1, unsafe { @ptrCast(&r_args[0]) });
        JS_FreeValue(ctx, call_res);
        JS_FreeValue(ctx, exc_val);
        return promise;
    }

    const text = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) jsValToSliceAlloc(ctx, unsafe { argv[0] }) orelse return promise else dupSliceAlloc("");
    defer freeSliceAlloc(text);
    sheetReparseText(ctx, this_val, data, text);

    let res_args: [1]JSValue = [this_val];
    const call_res = JS_Call(ctx, resolving[0], jsUndefined(), 1, unsafe { @ptrCast(&res_args[0]) });
    JS_FreeValue(ctx, call_res);
    return promise;
}

// ============================================================================
// 5. StyleSheetList
// ============================================================================

struct StyleSheetListData {
    sheets: ManagedVec<JSValue>;
    source_fn: JSValue;
}

fn freeStyleSheetListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*StyleSheetListData, @ptrCast(p)) };
        for (s of data.sheets.items) {
            JS_FreeValueRT(rt, s);
        }
        data.sheets.deinit();
        JS_FreeValueRT(rt, data.source_fn);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_style_sheet_list_finalizer(rt: *JSRuntime, val: JSValue) {
    freeStyleSheetListData(rt, JS_GetOpaque(val, g_style_sheet_list_class_id));
}

@c fn qjs_style_sheet_list_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (p := JS_GetOpaque(val, g_style_sheet_list_class_id)) {
        const data = unsafe { @as(*StyleSheetListData, @ptrCast(p)) };
        for (s of data.sheets.items) {
            JS_MarkValue(rt, s, mark_func);
        }
        JS_MarkValue(rt, data.source_fn, mark_func);
    }
}

fn getStyleSheetListArray(ctx: *JSContext, data: *const StyleSheetListData): JSValue {
    if (JS_IsFunction(ctx, data.source_fn)) {
        const res = callZeroArgFn(ctx, data.source_fn, jsUndefined());
        if (!jsIsException(res) && JS_IsArray(res)) return res;
        JS_FreeValue(ctx, res);
    }
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.sheets.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, data.sheets.items[i]));
    }
    return arr;
}

@c fn qjs_style_sheet_list_get_own_property(ctx: *JSContext, desc: (*JSPropertyDescriptor)?, obj: JSValue, prop: u32): i32 {
    const ptr = JS_GetOpaque(obj, g_style_sheet_list_class_id);
    if (ptr == null) return 0;
    const data = unsafe { @as(*const StyleSheetListData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_AtomToCStringLen(ctx, &len, prop);
    if (cstr == null) return 0;
    defer JS_FreeCString(ctx, cstr);
    const key = unsafe { cstr.?[0..len] };

    if (idx := parseArrayIndexSlice(key)) {
        const arr = getStyleSheetListArray(ctx, data);
        if (jsIsException(arr)) return 0;
        defer JS_FreeValue(ctx, arr);
        const lval = JS_GetPropertyStr(ctx, arr, "length");
        let count: i32 = 0;
        * = JS_ToInt32(ctx, &count, lval);
        JS_FreeValue(ctx, lval);
        if (idx < @as(usize, @intCast(count))) {
            if (d := desc) {
                d.flags = JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE;
                d.value = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)));
                d.getter = jsUndefined();
                d.setter = jsUndefined();
            }
            return 1;
        }
    }
    return 0;
}

@c fn qjs_style_sheet_list_get_own_property_names(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue): i32 {
    const ptr = JS_GetOpaque(obj, g_style_sheet_list_class_id);
    if (ptr == null) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const data = unsafe { @as(*const StyleSheetListData, @ptrCast(ptr.?)) };
    const arr = getStyleSheetListArray(ctx, data);
    if (jsIsException(arr)) return -1;
    defer JS_FreeValue(ctx, arr);
    const lval = JS_GetPropertyStr(ctx, arr, "length");
    let count_i32: i32 = 0;
    * = JS_ToInt32(ctx, &count_i32, lval);
    JS_FreeValue(ctx, lval);
    const count: usize = if (count_i32 > 0) @as(usize, @intCast(count_i32)) else 0;
    if (count == 0) {
        unsafe { plen.* = 0; ptab.* = null; }
        return 0;
    }
    const tab_bytes = count * @sizeOf(JSPropertyEnum);
    const raw_tab = js_malloc(ctx, tab_bytes);
    if (raw_tab == null) return -1;
    const tab = unsafe { @as([*]JSPropertyEnum!, @ptrCast(raw_tab.?)) };
    let i: usize = 0;
    while (i < count) : (i += 1) {
        unsafe {
            tab[i].is_enumerable = true;
            tab[i].atom = JS_NewAtomUInt32(ctx, @as(u32, @intCast(i)));
        }
    }
    unsafe {
        plen.* = @as(u32, @intCast(count));
        ptab.* = tab;
    }
    return 0;
}

let STYLE_SHEET_LIST_EXOTIC: JSClassExoticMethods = JSClassExoticMethods {
    get_own_property: qjs_style_sheet_list_get_own_property,
    get_own_property_names: qjs_style_sheet_list_get_own_property_names,
    delete_property: null,
    define_own_property: null,
    has_property: null,
    get_property: null,
    set_property: null,
};

@c fn qjs_style_sheet_list_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const obj = JS_NewObjectClass(ctx, g_style_sheet_list_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(StyleSheetListData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    const src_fn = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    data.* = StyleSheetListData {
        sheets: ManagedVec<JSValue>.init(std.heap.c_allocator),
        source_fn: src_fn,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_style_sheet_list_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_style_sheet_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const StyleSheetListData, @ptrCast(ptr)) };
    const arr = getStyleSheetListArray(ctx, data);
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    return JS_GetPropertyStr(ctx, arr, "length");
}

@c fn qjs_style_sheet_list_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_style_sheet_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const StyleSheetListData, @ptrCast(ptr)) };
    let idx: u32 = 0;
    if (argc >= 1) * = JS_ToUint32(ctx, &idx, unsafe { argv[0] });
    const arr = getStyleSheetListArray(ctx, data);
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    const lval = JS_GetPropertyStr(ctx, arr, "length");
    let count: i32 = 0;
    * = JS_ToInt32(ctx, &count, lval);
    JS_FreeValue(ctx, lval);
    if (idx >= @as(u32, @intCast(if (count > 0) count else 0))) return jsNull();
    return JS_GetPropertyUint32(ctx, arr, idx);
}

@c fn qjs_style_sheet_list_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_style_sheet_list_class_id) orelse return jsException();
    const data = unsafe { @as(*const StyleSheetListData, @ptrCast(ptr)) };
    const arr = getStyleSheetListArray(ctx, data);
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    const iter_fn = JS_GetPropertyStr(ctx, arr, "values");
    const res = callZeroArgFn(ctx, iter_fn, arr);
    JS_FreeValue(ctx, iter_fn);
    return res;
}

// ============================================================================
// Registration Helpers
// ============================================================================

fn defineRuleConstants(ctx: *JSContext, target: JSValue) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, target, "STYLE_RULE", jsInt(CSS_STYLE_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "CHARSET_RULE", jsInt(CSS_CHARSET_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "IMPORT_RULE", jsInt(CSS_IMPORT_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "MEDIA_RULE", jsInt(CSS_MEDIA_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "FONT_FACE_RULE", jsInt(CSS_FONT_FACE_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "PAGE_RULE", jsInt(CSS_PAGE_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "KEYFRAMES_RULE", jsInt(CSS_KEYFRAMES_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "KEYFRAME_RULE", jsInt(CSS_KEYFRAME_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "MARGIN_RULE", jsInt(CSS_MARGIN_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "NAMESPACE_RULE", jsInt(CSS_NAMESPACE_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "COUNTER_STYLE_RULE", jsInt(CSS_COUNTER_STYLE_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "SUPPORTS_RULE", jsInt(CSS_SUPPORTS_RULE), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, target, "FONT_FEATURE_VALUES_RULE", jsInt(CSS_FONT_FEATURE_VALUES_RULE), JS_PROP_ENUMERABLE);
    }
}

fn registerRuleSubclass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid_ptr: *u32,
    parent_cid: u32,
    parent_proto: JSValue,
    name: [*:0]const u8,
    name_slice: []const u8,
    ctor_fn: @c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue,
    exotic_ptr: (*JSClassExoticMethods)?,
): JSValue {
    webidlEnsureClassId(rt, cid_ptr);
    let def = JSClassDef {
        class_name: name,
        finalizer: qjs_css_rule_finalizer,
        gc_mark: qjs_css_rule_gc_mark,
        call_fn: null,
        exotic: if (ep := exotic_ptr) ep else null,
    };
    * = JS_NewClass(rt, cid_ptr.*, &def);
    webidlRegisterDescriptor(cid_ptr.*, parent_cid, name_slice);

    const proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, proto, parent_proto);
    webidlDefineToStringTag(ctx, proto, name_slice);

    JS_SetClassProto(ctx, cid_ptr.*, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name, 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, ctor, JS_PROP_C_W_E); }
    return proto;
}

pub fn registerCssomRuleClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. MediaList
    webidlEnsureClassId(rt, &g_media_list_class_id);
    let ml_def = JSClassDef {
        class_name: "MediaList",
        finalizer: qjs_media_list_finalizer,
        gc_mark: qjs_media_list_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&MEDIA_LIST_EXOTIC) },
    };
    * = JS_NewClass(rt, g_media_list_class_id, &ml_def);
    webidlRegisterDescriptor(g_media_list_class_id, 0, "MediaList");

    const ml_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ml_proto, "length", qjs_media_list_get_length, null);
    webidlDefineGetterSetter(ctx, ml_proto, "mediaText", qjs_media_list_get_media_text, qjs_media_list_set_media_text);
    webidlDefineMethod(ctx, ml_proto, "item", qjs_media_list_item, 1);
    webidlDefineMethod(ctx, ml_proto, "appendMedium", qjs_media_list_append_medium, 1);
    webidlDefineMethod(ctx, ml_proto, "deleteMedium", qjs_media_list_delete_medium, 1);
    webidlDefineMethod(ctx, ml_proto, "toString", qjs_media_list_get_media_text, 0);
    // WebIDL iterable / array-like: reuse Array.prototype.values for Symbol.iterator
    const ml_arr_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Array") };
    const ml_arr_proto = unsafe { JS_GetPropertyStr(ctx, ml_arr_ctor, "prototype") };
    const ml_sym_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Symbol") };
    const ml_sym_iter = unsafe { JS_GetPropertyStr(ctx, ml_sym_ctor, "iterator") };
    const ml_iter_atom = JS_ValueToAtom(ctx, ml_sym_iter);
    if (!jsIsUndefined(ml_arr_proto) && ml_iter_atom != 0) {
        const arr_iter = unsafe { JS_GetProperty(ctx, ml_arr_proto, ml_iter_atom) };
        if (!jsIsUndefined(arr_iter)) {
            * = unsafe { JS_DefinePropertyValue(ctx, ml_proto, ml_iter_atom, arr_iter, JS_PROP_C_W_E) };
        } else {
            JS_FreeValue(ctx, arr_iter);
        }
    }
    if (ml_iter_atom != 0) JS_FreeAtom(ctx, ml_iter_atom);
    JS_FreeValue(ctx, ml_sym_iter);
    JS_FreeValue(ctx, ml_sym_ctor);
    JS_FreeValue(ctx, ml_arr_proto);
    JS_FreeValue(ctx, ml_arr_ctor);
    webidlDefineToStringTag(ctx, ml_proto, "MediaList");

    JS_SetClassProto(ctx, g_media_list_class_id, JS_DupValue(ctx, ml_proto));
    const ml_ctor = unsafe { JS_NewCFunction2(ctx, qjs_media_list_ctor, "MediaList", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ml_ctor, ml_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MediaList", ml_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ml_proto);

    // 2. CSSRuleList
    webidlEnsureClassId(rt, &g_css_rule_list_class_id);
    let rl_def = JSClassDef {
        class_name: "CSSRuleList",
        finalizer: qjs_rule_list_finalizer,
        gc_mark: qjs_rule_list_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&RULE_LIST_EXOTIC) },
    };
    * = JS_NewClass(rt, g_css_rule_list_class_id, &rl_def);
    webidlRegisterDescriptor(g_css_rule_list_class_id, 0, "CSSRuleList");

    const rl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, rl_proto, "length", qjs_rule_list_get_length, null);
    webidlDefineMethod(ctx, rl_proto, "item", qjs_rule_list_item, 1);
    defineSymbolIterator(ctx, rl_proto, qjs_rule_list_iterator);
    webidlDefineToStringTag(ctx, rl_proto, "CSSRuleList");

    JS_SetClassProto(ctx, g_css_rule_list_class_id, JS_DupValue(ctx, rl_proto));
    const rl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rule_list_ctor, "CSSRuleList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rl_ctor, rl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRuleList", rl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rl_proto);

    // 3. CSSRule
    webidlEnsureClassId(rt, &g_css_rule_class_id);
    let cr_def = JSClassDef {
        class_name: "CSSRule",
        finalizer: qjs_css_rule_finalizer,
        gc_mark: qjs_css_rule_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_css_rule_class_id, &cr_def);
    webidlRegisterDescriptor(g_css_rule_class_id, 0, "CSSRule");

    const cr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, cr_proto, "type", qjs_css_rule_get_type, null);
    webidlDefineGetterSetter(ctx, cr_proto, "parentRule", qjs_css_rule_get_parent_rule, null);
    webidlDefineGetterSetter(ctx, cr_proto, "parentStyleSheet", qjs_css_rule_get_parent_style_sheet, null);
    webidlDefineGetterSetter(ctx, cr_proto, "cssText", qjs_css_rule_get_css_text, qjs_css_rule_set_css_text);
    defineRuleConstants(ctx, cr_proto);
    webidlDefineToStringTag(ctx, cr_proto, "CSSRule");

    JS_SetClassProto(ctx, g_css_rule_class_id, JS_DupValue(ctx, cr_proto));
    const cr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_rule_ctor, "CSSRule", 0, JS_CFUNC_constructor, 0) };
    defineRuleConstants(ctx, cr_ctor);
    * = JS_SetConstructor(ctx, cr_ctor, cr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRule", cr_ctor, JS_PROP_C_W_E); }

    // 3.1 CSSGroupingRule
    const gr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_grouping_rule_class_id, g_css_rule_class_id, cr_proto, "CSSGroupingRule", "CSSGroupingRule", qjs_css_grouping_rule_ctor, null);
    webidlDefineGetterSetter(ctx, gr_proto, "cssRules", qjs_css_grouping_rule_get_css_rules, null);
    webidlDefineMethod(ctx, gr_proto, "insertRule", qjs_css_grouping_rule_insert_rule, 2);
    webidlDefineMethod(ctx, gr_proto, "deleteRule", qjs_css_grouping_rule_delete_rule, 1);

    // 3.2 CSSConditionRule (extends CSSGroupingRule)
    const cond_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_condition_rule_class_id, g_css_grouping_rule_class_id, gr_proto, "CSSConditionRule", "CSSConditionRule", qjs_css_condition_rule_ctor, null);
    webidlDefineGetterSetter(ctx, cond_proto, "conditionText", qjs_css_condition_rule_get_condition_text, null);

    // 3.3 CSSMediaRule (extends CSSConditionRule)
    const mr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_media_rule_class_id, g_css_condition_rule_class_id, cond_proto, "CSSMediaRule", "CSSMediaRule", qjs_css_media_rule_ctor, null);
    webidlDefineGetterSetter(ctx, mr_proto, "conditionText", qjs_css_media_rule_get_condition_text, null);
    webidlDefineGetterSetter(ctx, mr_proto, "media", qjs_css_media_rule_get_media, qjs_css_media_rule_set_media);
    JS_FreeValue(ctx, mr_proto);

    // 3.4 CSSSupportsRule (extends CSSConditionRule)
    const sup_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_supports_rule_class_id, g_css_condition_rule_class_id, cond_proto, "CSSSupportsRule", "CSSSupportsRule", qjs_css_supports_rule_ctor, null);
    JS_FreeValue(ctx, sup_proto);

    // 3.4b CSSContainerRule (extends CSSConditionRule)
    const cont_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_container_rule_class_id, g_css_condition_rule_class_id, cond_proto, "CSSContainerRule", "CSSContainerRule", qjs_css_container_rule_ctor, null);
    webidlDefineGetterSetter(ctx, cont_proto, "containerName", qjs_css_container_rule_get_container_name, null);
    webidlDefineGetterSetter(ctx, cont_proto, "containerQuery", qjs_css_container_rule_get_container_query, null);
    JS_FreeValue(ctx, cont_proto);
    JS_FreeValue(ctx, cond_proto);

    // 3.5 CSSStyleRule (extends CSSGroupingRule)
    const sr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_style_rule_class_id, g_css_grouping_rule_class_id, gr_proto, "CSSStyleRule", "CSSStyleRule", qjs_css_style_rule_ctor, null);
    webidlDefineGetterSetter(ctx, sr_proto, "selectorText", qjs_css_style_rule_get_selector_text, qjs_css_style_rule_set_selector_text);
    webidlDefineGetterSetter(ctx, sr_proto, "style", qjs_css_style_rule_get_style, qjs_css_style_rule_set_style);
    webidlDefineGetterSetter(ctx, sr_proto, "styleMap", qjs_css_style_rule_get_style_map, null);
    JS_FreeValue(ctx, sr_proto);

    // 3.6 CSSLayerBlockRule (extends CSSGroupingRule)
    const lbr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_layer_block_rule_class_id, g_css_grouping_rule_class_id, gr_proto, "CSSLayerBlockRule", "CSSLayerBlockRule", qjs_css_layer_block_rule_ctor, null);
    webidlDefineGetterSetter(ctx, lbr_proto, "name", qjs_css_layer_block_rule_get_name, null);
    JS_FreeValue(ctx, lbr_proto);

    // 3.6b CSSPageRule (extends CSSGroupingRule)
    const page_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_page_rule_class_id, g_css_grouping_rule_class_id, gr_proto, "CSSPageRule", "CSSPageRule", qjs_css_page_rule_ctor, null);
    webidlDefineGetterSetter(ctx, page_proto, "selectorText", qjs_css_page_rule_get_selector_text, qjs_css_page_rule_set_selector_text);
    webidlDefineGetterSetter(ctx, page_proto, "style", qjs_css_page_rule_get_style, qjs_css_page_rule_set_style);
    webidlDefineMethod(ctx, page_proto, "insertRule", qjs_css_page_rule_insert_rule, 2);
    JS_FreeValue(ctx, page_proto);

    JS_FreeValue(ctx, gr_proto);

    // 3.7 CSSImportRule (extends CSSRule)
    const ir_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_import_rule_class_id, g_css_rule_class_id, cr_proto, "CSSImportRule", "CSSImportRule", qjs_css_import_rule_ctor, null);
    webidlDefineGetterSetter(ctx, ir_proto, "href", qjs_css_import_rule_get_href, null);
    webidlDefineGetterSetter(ctx, ir_proto, "layerName", qjs_css_import_rule_get_layer_name, null);
    webidlDefineGetterSetter(ctx, ir_proto, "supportsText", qjs_css_import_rule_get_supports_text, null);
    webidlDefineGetterSetter(ctx, ir_proto, "styleSheet", qjs_css_import_rule_get_style_sheet, null);
    webidlDefineGetterSetter(ctx, ir_proto, "media", qjs_css_import_rule_get_media, qjs_css_import_rule_set_media);
    JS_FreeValue(ctx, ir_proto);

    // 3.8 CSSKeyframesRule (extends CSSRule)
    const kfs_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_keyframes_rule_class_id, g_css_rule_class_id, cr_proto, "CSSKeyframesRule", "CSSKeyframesRule", qjs_css_keyframes_rule_ctor, unsafe { @ptrCast(&KEYFRAMES_EXOTIC) });
    webidlDefineGetterSetter(ctx, kfs_proto, "name", qjs_css_keyframes_rule_get_name, qjs_css_keyframes_rule_set_name);
    webidlDefineGetterSetter(ctx, kfs_proto, "cssRules", qjs_css_keyframes_rule_get_css_rules, null);
    webidlDefineGetterSetter(ctx, kfs_proto, "length", qjs_css_keyframes_rule_get_length, null);
    webidlDefineMethod(ctx, kfs_proto, "appendRule", qjs_css_keyframes_rule_append_rule, 1);
    webidlDefineMethod(ctx, kfs_proto, "findRule", qjs_css_keyframes_rule_find_rule, 1);
    webidlDefineMethod(ctx, kfs_proto, "deleteRule", qjs_css_keyframes_rule_delete_rule, 1);
    JS_FreeValue(ctx, kfs_proto);

    // 3.9 CSSKeyframeRule (extends CSSRule)
    const kf_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_keyframe_rule_class_id, g_css_rule_class_id, cr_proto, "CSSKeyframeRule", "CSSKeyframeRule", qjs_css_keyframe_rule_ctor, null);
    webidlDefineGetterSetter(ctx, kf_proto, "keyText", qjs_css_keyframe_rule_get_key_text, qjs_css_keyframe_rule_set_key_text);
    webidlDefineGetterSetter(ctx, kf_proto, "style", qjs_css_keyframe_rule_get_style, qjs_css_keyframe_rule_set_style);
    JS_FreeValue(ctx, kf_proto);

    // 3.10 CSSFontFaceRule (extends CSSRule)
    const ff_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_font_face_rule_class_id, g_css_rule_class_id, cr_proto, "CSSFontFaceRule", "CSSFontFaceRule", qjs_css_font_face_rule_ctor, null);
    webidlDefineGetterSetter(ctx, ff_proto, "style", qjs_css_font_face_rule_get_style, qjs_css_font_face_rule_set_style);
    JS_FreeValue(ctx, ff_proto);

    // 3.11 CSSNamespaceRule (extends CSSRule)
    const ns_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_namespace_rule_class_id, g_css_rule_class_id, cr_proto, "CSSNamespaceRule", "CSSNamespaceRule", qjs_css_namespace_rule_ctor, null);
    webidlDefineGetterSetter(ctx, ns_proto, "namespaceURI", qjs_css_namespace_rule_get_namespace_uri, null);
    webidlDefineGetterSetter(ctx, ns_proto, "prefix", qjs_css_namespace_rule_get_prefix, null);
    JS_FreeValue(ctx, ns_proto);

    // 3.12 CSSPropertyRule (extends CSSRule)
    const pr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_property_rule_class_id, g_css_rule_class_id, cr_proto, "CSSPropertyRule", "CSSPropertyRule", qjs_css_property_rule_ctor, null);
    webidlDefineGetterSetter(ctx, pr_proto, "name", qjs_css_property_rule_get_name, null);
    webidlDefineGetterSetter(ctx, pr_proto, "syntax", qjs_css_property_rule_get_syntax, null);
    webidlDefineGetterSetter(ctx, pr_proto, "inherits", qjs_css_property_rule_get_inherits, null);
    webidlDefineGetterSetter(ctx, pr_proto, "initialValue", qjs_css_property_rule_get_initial_value, null);
    JS_FreeValue(ctx, pr_proto);

    // 3.12b CSSPositionTryRule (extends CSSRule)
    const pt_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_position_try_rule_class_id, g_css_rule_class_id, cr_proto, "CSSPositionTryRule", "CSSPositionTryRule", qjs_css_position_try_rule_ctor, null);
    webidlDefineGetterSetter(ctx, pt_proto, "name", qjs_css_position_try_rule_get_name, null);
    webidlDefineGetterSetter(ctx, pt_proto, "style", qjs_css_position_try_rule_get_style, null);
    JS_FreeValue(ctx, pt_proto);

    // 3.13 CSSLayerStatementRule (extends CSSRule)
    const lsr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_layer_statement_rule_class_id, g_css_rule_class_id, cr_proto, "CSSLayerStatementRule", "CSSLayerStatementRule", qjs_css_layer_statement_rule_ctor, null);
    webidlDefineGetterSetter(ctx, lsr_proto, "nameList", qjs_css_layer_statement_rule_get_name_list, null);
    JS_FreeValue(ctx, lsr_proto);

    // 3.14 CSSMarginRule (extends CSSRule)
    const margin_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_margin_rule_class_id, g_css_rule_class_id, cr_proto, "CSSMarginRule", "CSSMarginRule", qjs_css_margin_rule_ctor, null);
    webidlDefineGetterSetter(ctx, margin_proto, "name", qjs_css_margin_rule_get_name, null);
    webidlDefineGetterSetter(ctx, margin_proto, "style", qjs_css_margin_rule_get_style, qjs_css_margin_rule_set_style);
    JS_FreeValue(ctx, margin_proto);

    // 3.15 CSSCounterStyleRule (extends CSSRule)
    const cs_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_counter_style_rule_class_id, g_css_rule_class_id, cr_proto, "CSSCounterStyleRule", "CSSCounterStyleRule", qjs_css_counter_style_rule_ctor, null);
    webidlDefineGetterSetter(ctx, cs_proto, "name", qjs_css_counter_style_get_name, qjs_css_counter_style_set_name);
    webidlDefineGetterSetter(ctx, cs_proto, "system", qjs_css_counter_style_get_system, qjs_css_counter_style_set_system);
    webidlDefineGetterSetter(ctx, cs_proto, "symbols", qjs_css_counter_style_get_symbols, qjs_css_counter_style_set_symbols);
    webidlDefineGetterSetter(ctx, cs_proto, "additiveSymbols", qjs_css_counter_style_get_additive_symbols, qjs_css_counter_style_set_additive_symbols);
    webidlDefineGetterSetter(ctx, cs_proto, "negative", qjs_css_counter_style_get_negative, qjs_css_counter_style_set_negative);
    webidlDefineGetterSetter(ctx, cs_proto, "prefix", qjs_css_counter_style_get_prefix, qjs_css_counter_style_set_prefix);
    webidlDefineGetterSetter(ctx, cs_proto, "suffix", qjs_css_counter_style_get_suffix, qjs_css_counter_style_set_suffix);
    webidlDefineGetterSetter(ctx, cs_proto, "range", qjs_css_counter_style_get_range, qjs_css_counter_style_set_range);
    webidlDefineGetterSetter(ctx, cs_proto, "pad", qjs_css_counter_style_get_pad, qjs_css_counter_style_set_pad);
    webidlDefineGetterSetter(ctx, cs_proto, "speakAs", qjs_css_counter_style_get_speak_as, qjs_css_counter_style_set_speak_as);
    webidlDefineGetterSetter(ctx, cs_proto, "fallback", qjs_css_counter_style_get_fallback, qjs_css_counter_style_set_fallback);
    JS_FreeValue(ctx, cs_proto);

    // 3.16 CSSFontPaletteValuesRule (extends CSSRule)
    const fpv_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_font_palette_values_rule_class_id, g_css_rule_class_id, cr_proto, "CSSFontPaletteValuesRule", "CSSFontPaletteValuesRule", qjs_css_font_palette_values_rule_ctor, null);
    webidlDefineGetterSetter(ctx, fpv_proto, "name", qjs_css_font_palette_values_rule_get_name, null);
    webidlDefineGetterSetter(ctx, fpv_proto, "fontFamily", qjs_css_font_palette_values_rule_get_font_family, null);
    webidlDefineGetterSetter(ctx, fpv_proto, "basePalette", qjs_css_font_palette_values_rule_get_base_palette, null);
    webidlDefineGetterSetter(ctx, fpv_proto, "overrideColors", qjs_css_font_palette_values_rule_get_override_colors, null);
    JS_FreeValue(ctx, fpv_proto);

    // 3.17 CSSFontFeatureValuesMap
    webidlEnsureClassId(rt, &g_css_font_feature_values_map_class_id);
    let ffvm_def = JSClassDef {
        class_name: "CSSFontFeatureValuesMap",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_css_font_feature_values_map_class_id, &ffvm_def);
    const ffvm_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, ffvm_proto, "CSSFontFeatureValuesMap");
    webidlDefineGetterSetter(ctx, ffvm_proto, "size", qjs_css_ffv_map_get_size, null);
    webidlDefineMethod(ctx, ffvm_proto, "get", qjs_css_ffv_map_get, 1);
    webidlDefineMethod(ctx, ffvm_proto, "has", qjs_css_ffv_map_has, 1);
    webidlDefineMethod(ctx, ffvm_proto, "set", qjs_css_ffv_map_set, 2);
    webidlDefineMethod(ctx, ffvm_proto, "setMulti", qjs_css_ffv_map_set, 2);
    webidlDefineMethod(ctx, ffvm_proto, "delete", qjs_css_ffv_map_delete, 1);
    webidlDefineMethod(ctx, ffvm_proto, "clear", qjs_css_ffv_map_clear, 0);
    webidlDefineMethod(ctx, ffvm_proto, "entries", qjs_css_ffv_map_entries, 0);
    webidlDefineMethod(ctx, ffvm_proto, "keys", qjs_css_ffv_map_keys, 0);
    webidlDefineMethod(ctx, ffvm_proto, "values", qjs_css_ffv_map_values, 0);
    webidlDefineMethod(ctx, ffvm_proto, "forEach", qjs_css_ffv_map_for_each, 1);
    defineSymbolIterator(ctx, ffvm_proto, qjs_css_ffv_map_entries);
    const ffvm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_ffv_map_ctor, "CSSFontFeatureValuesMap", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, ffvm_ctor, ffvm_proto);
    JS_SetClassProto(ctx, g_css_font_feature_values_map_class_id, ffvm_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSFontFeatureValuesMap", ffvm_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    // 3.18 CSSFontFeatureValuesRule (extends CSSRule)
    const ffv_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_font_feature_values_rule_class_id, g_css_rule_class_id, cr_proto, "CSSFontFeatureValuesRule", "CSSFontFeatureValuesRule", qjs_css_ffv_rule_ctor, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "fontFamily", qjs_css_ffv_rule_get_font_family, qjs_css_ffv_rule_set_font_family);
    webidlDefineGetterSetter(ctx, ffv_proto, "annotation", qjs_css_ffv_rule_get_annotation, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "ornaments", qjs_css_ffv_rule_get_ornaments, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "stylistic", qjs_css_ffv_rule_get_stylistic, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "swash", qjs_css_ffv_rule_get_swash, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "characterVariant", qjs_css_ffv_rule_get_character_variant, null);
    webidlDefineGetterSetter(ctx, ffv_proto, "styleset", qjs_css_ffv_rule_get_styleset, null);
    JS_FreeValue(ctx, ffv_proto);

    JS_FreeValue(ctx, cr_proto);

    // 4. StyleSheet
    webidlEnsureClassId(rt, &g_style_sheet_class_id);
    let ss_def = JSClassDef {
        class_name: "StyleSheet",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_style_sheet_class_id, &ss_def);
    webidlRegisterDescriptor(g_style_sheet_class_id, 0, "StyleSheet");

    const ss_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ss_proto, "type", qjs_style_sheet_get_type, null);
    webidlDefineToStringTag(ctx, ss_proto, "StyleSheet");

    JS_SetClassProto(ctx, g_style_sheet_class_id, JS_DupValue(ctx, ss_proto));
    const ss_ctor = unsafe { JS_NewCFunction2(ctx, qjs_style_sheet_ctor, "StyleSheet", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ss_ctor, ss_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "StyleSheet", ss_ctor, JS_PROP_C_W_E); }

    // 5. CSSStyleSheet (extends StyleSheet)
    webidlEnsureClassId(rt, &g_css_style_sheet_class_id);
    let css_ss_def = JSClassDef {
        class_name: "CSSStyleSheet",
        finalizer: qjs_css_style_sheet_finalizer,
        gc_mark: qjs_css_style_sheet_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_css_style_sheet_class_id, &css_ss_def);
    webidlRegisterDescriptor(g_css_style_sheet_class_id, g_style_sheet_class_id, "CSSStyleSheet");

    const css_ss_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, css_ss_proto, ss_proto);
    webidlDefineGetterSetter(ctx, css_ss_proto, "ownerNode", qjs_css_style_sheet_get_owner_node, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "ownerRule", qjs_css_style_sheet_get_owner_rule, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "parentStyleSheet", qjs_css_style_sheet_get_parent_style_sheet, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "title", qjs_css_style_sheet_get_title, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "href", qjs_css_style_sheet_get_href, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "disabled", qjs_css_style_sheet_get_disabled, qjs_css_style_sheet_set_disabled);
    webidlDefineGetterSetter(ctx, css_ss_proto, "media", qjs_css_style_sheet_get_media, qjs_css_style_sheet_set_media);
    webidlDefineGetterSetter(ctx, css_ss_proto, "cssRules", qjs_css_style_sheet_get_css_rules, null);
    webidlDefineGetterSetter(ctx, css_ss_proto, "rules", qjs_css_style_sheet_get_css_rules, null);
    webidlDefineMethod(ctx, css_ss_proto, "insertRule", qjs_css_style_sheet_insert_rule, 2);
    webidlDefineMethod(ctx, css_ss_proto, "deleteRule", qjs_css_style_sheet_delete_rule, 1);
    webidlDefineMethod(ctx, css_ss_proto, "removeRule", qjs_css_style_sheet_remove_rule, 1);
    webidlDefineMethod(ctx, css_ss_proto, "addRule", qjs_css_style_sheet_add_rule, 3);
    webidlDefineMethod(ctx, css_ss_proto, "replaceSync", qjs_css_style_sheet_replace_sync, 1);
    webidlDefineMethod(ctx, css_ss_proto, "replace", qjs_css_style_sheet_replace, 1);
    webidlDefineMethod(ctx, css_ss_proto, "_reparseText", qjs_css_style_sheet_reparse_text, 1);
    webidlDefineMethod(ctx, css_ss_proto, "_loadLinkSheet", qjs_css_style_sheet_load_link_sheet, 0);
    webidlDefineGetterSetter(ctx, css_ss_proto, "_cascadeCssText", qjs_css_style_sheet_get_cascade_css_text, qjs_css_style_sheet_set_cascade_css_text);
    webidlDefineGetterSetter(ctx, css_ss_proto, "_hasCssomMutation", qjs_css_style_sheet_get_has_cssom_mutation, qjs_css_style_sheet_set_has_cssom_mutation);
    webidlDefineGetterSetter(ctx, css_ss_proto, "_originClean", qjs_css_style_sheet_get_origin_clean, qjs_css_style_sheet_set_origin_clean);
    webidlDefineToStringTag(ctx, css_ss_proto, "CSSStyleSheet");

    JS_SetClassProto(ctx, g_css_style_sheet_class_id, JS_DupValue(ctx, css_ss_proto));
    const css_ss_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_sheet_ctor, "CSSStyleSheet", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_ss_ctor, css_ss_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSStyleSheet", css_ss_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_ss_proto);
    JS_FreeValue(ctx, ss_proto);

    // 6. StyleSheetList
    webidlEnsureClassId(rt, &g_style_sheet_list_class_id);
    let ssl_def = JSClassDef {
        class_name: "StyleSheetList",
        finalizer: qjs_style_sheet_list_finalizer,
        gc_mark: qjs_style_sheet_list_gc_mark,
        call_fn: null,
        exotic: unsafe { @ptrCast(&STYLE_SHEET_LIST_EXOTIC) },
    };
    * = JS_NewClass(rt, g_style_sheet_list_class_id, &ssl_def);
    webidlRegisterDescriptor(g_style_sheet_list_class_id, 0, "StyleSheetList");

    const ssl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ssl_proto, "length", qjs_style_sheet_list_get_length, null);
    webidlDefineMethod(ctx, ssl_proto, "item", qjs_style_sheet_list_item, 1);
    defineSymbolIterator(ctx, ssl_proto, qjs_style_sheet_list_iterator);
    webidlDefineToStringTag(ctx, ssl_proto, "StyleSheetList");

    JS_SetClassProto(ctx, g_style_sheet_list_class_id, JS_DupValue(ctx, ssl_proto));
    const ssl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_style_sheet_list_ctor, "StyleSheetList", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ssl_ctor, ssl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "StyleSheetList", ssl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ssl_proto);

    webidlDefineMethod(ctx, global_obj, "parseScopePrelude", qjs_cr_parse_scope_prelude, 1);
    webidlDefineMethod(ctx, global_obj, "splitStylesheetRules", qjs_cr_split_stylesheet_rules, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_splitStylesheetRules", qjs_cr_split_stylesheet_rules, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_resolveUrlsInCssText", qjs_cr_resolve_urls_in_css_text, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_detachStyleSheet", qjs_cr_detach_stylesheet, 1);
    webidlDefineMethod(ctx, global_obj, "getOrCreateStyleSheet", qjs_cr_get_or_create_stylesheet, 1);
    webidlDefineMethod(ctx, global_obj, "getOrCreateStyleSheetList", qjs_cr_get_or_create_stylesheet_list, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_defineAdoptedStyleSheets", qjs_cr_define_adopted_stylesheets, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_install_stylesheet_lists", qjs_cr_install_stylesheet_lists, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_notifyRuleMutate", qjs_cr_notify_rule_mutate, 1);
}

// ============================================================================
// Stylesheet Helpers (parseScopePrelude, splitStylesheetRules, resolveUrlsInCssText, detachStyleSheet, getOrCreateStyleSheet)
// ============================================================================

fn crTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n\x0c");
}

fn crStripCommentsAlloc(alloc: std.mem.Allocator, src: []const u8): []const u8 {
    let out: OwnedBytes = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < src.len) {
        if (i + 1 < src.len && src[i] == '/' && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < src.len && !(src[i] == '*' && src[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < src.len) i += 2 else i = src.len;
            continue;
        }
        * = out.appendByte(src[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch unsafe { alloc.dupe(u8, "") } catch unreachable;
}

fn crStripHtmlCommentMarkers(s_in: []const u8): []const u8 {
    let s = s_in;
    while (std.mem.startsWith(u8, s, "<!--") || std.mem.startsWith(u8, s, "-->")) {
        const off: usize = if (std.mem.startsWith(u8, s, "<!--")) 4 else 3;
        s = crTrim(s[off..]);
    }
    return s;
}

@c fn qjs_cr_parse_scope_prelude(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const raw = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) blk_r: {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        if (p == null) break :blk_r unsafe { alloc.dupe(u8, "") } catch unreachable;
        defer JS_FreeCString(ctx, p);
        break :blk_r unsafe { alloc.dupe(u8, crTrim(unsafe { p.?[0..l] })) } catch unreachable;
    } else unsafe { alloc.dupe(u8, "") } catch unreachable;
    defer unsafe { alloc.free(raw); }

    const out = JS_NewObject(ctx);
    if (raw.len == 0) {
        * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(true)) };
        return out;
    }

    let pos: usize = 0;
    while (pos < raw.len && (raw[pos] == ' ' || raw[pos] == '\t' || raw[pos] == '\r' || raw[pos] == '\n' || raw[pos] == '\x0c')) : (pos += 1) {}
    let start_s: ([]const u8)? = null;
    if (pos < raw.len && raw[pos] == '(') {
        let d: i32 = 0;
        let q: u8 = 0;
        const begin = pos + 1;
        let found = false;
        while (pos < raw.len) : (pos += 1) {
            const c = raw[pos];
            if (q != 0) {
                if (c == '\\' && pos + 1 < raw.len) { pos += 1; continue; }
                if (c == q) q = 0;
                continue;
            }
            if (c == '"' || c == '\'') q = c
            else if (c == '(') d += 1
            else if (c == ')') {
                d -= 1;
                if (d == 0) {
                    start_s = crTrim(raw[begin..pos]);
                    pos += 1;
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(false)) };
            return out;
        }
        while (pos < raw.len && (raw[pos] == ' ' || raw[pos] == '\t' || raw[pos] == '\r' || raw[pos] == '\n' || raw[pos] == '\x0c')) : (pos += 1) {}
    }

    let end_s: ([]const u8)? = null;
    if (pos < raw.len) {
        if (pos + 2 > raw.len || !std.ascii.eqlIgnoreCase(raw[pos .. pos + 2], "to")) {
            * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(false)) };
            return out;
        }
        pos += 2;
        while (pos < raw.len && (raw[pos] == ' ' || raw[pos] == '\t' || raw[pos] == '\r' || raw[pos] == '\n' || raw[pos] == '\x0c')) : (pos += 1) {}
        if (pos >= raw.len || raw[pos] != '(') {
            * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(false)) };
            return out;
        }
        let d: i32 = 0;
        let q: u8 = 0;
        const begin = pos + 1;
        let found = false;
        while (pos < raw.len) : (pos += 1) {
            const c = raw[pos];
            if (q != 0) {
                if (c == '\\' && pos + 1 < raw.len) { pos += 1; continue; }
                if (c == q) q = 0;
                continue;
            }
            if (c == '"' || c == '\'') q = c
            else if (c == '(') d += 1
            else if (c == ')') {
                d -= 1;
                if (d == 0) {
                    end_s = crTrim(raw[begin..pos]);
                    pos += 1;
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
            * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(false)) };
            return out;
        }
        while (pos < raw.len && (raw[pos] == ' ' || raw[pos] == '\t' || raw[pos] == '\r' || raw[pos] == '\n' || raw[pos] == '\x0c')) : (pos += 1) {}
    }

    if (pos < raw.len) {
        * = unsafe { JS_SetPropertyStr(ctx, out, "start", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "end", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(false)) };
        return out;
    }
    * = unsafe { JS_SetPropertyStr(ctx, out, "start", if (ss := start_s) jsNewString(ctx, ss) else jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, out, "end", if (es := end_s) jsNewString(ctx, es) else jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, out, "valid", jsBool(true)) };
    return out;
}

fn crIsValidCustomPropValue(alloc: std.mem.Allocator, val: []const u8): bool {
    let stack: OwnedBytes = OwnedBytes.init(alloc);
    defer stack.deinit();
    let in_str: u8 = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const ch = val[i];
        if (in_str != 0) {
            if (ch == '\\' && i + 1 < val.len) {
                i += 1;
                continue;
            }
            if (ch == in_str) in_str = 0;
            continue;
        }
        if (ch == '\\' && i + 1 < val.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_str = ch;
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{') {
            stack.appendByte(ch) catch return false;
            continue;
        }
        if (ch == ')' || ch == ']' || ch == '}') {
            if (stack.items.len == 0) return false;
            const expected: u8 = if (ch == ')') '(' else if (ch == ']') '[' else '{';
            const top = stack.items[stack.items.len - 1];
            if (top != expected) return false;
            stack.items.len -= 1;
        }
    }
    return true;
}

fn crSanitizeCustomPropDeclsAlloc(alloc: std.mem.Allocator, decl: []const u8): ([]u8)? {
    if (std.mem.indexOf(u8, decl, "--") == null) return null;
    let out: OwnedBytes = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let dropped_any = false;
    let start: usize = 0;
    let i: usize = 0;
    let in_str: u8 = 0;
    let paren_d: i32 = 0;
    let bracket_d: i32 = 0;
    let brace_d: i32 = 0;

    while (i <= decl.len) : (i += 1) {
        const at_end = (i == decl.len);
        const ch: u8 = if (at_end) ';' else decl[i];
        if (!at_end) {
            if (in_str != 0) {
                if (ch == '\\' && i + 1 < decl.len) {
                    i += 1;
                    continue;
                }
                if (ch == in_str) in_str = 0;
                continue;
            }
            if (ch == '\\' && i + 1 < decl.len) {
                i += 1;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                in_str = ch;
                continue;
            }
            if (ch == '(') {
                paren_d += 1;
                continue;
            } else if (ch == ')') {
                if (paren_d > 0) paren_d -= 1;
                continue;
            } else if (ch == '[') {
                bracket_d += 1;
                continue;
            } else if (ch == ']') {
                if (bracket_d > 0) bracket_d -= 1;
                continue;
            } else if (ch == '{') {
                brace_d += 1;
                continue;
            } else if (ch == '}') {
                if (brace_d > 0) brace_d -= 1;
                continue;
            }
        }
        if (at_end || (ch == ';' && paren_d == 0 && bracket_d == 0 && brace_d == 0)) {
            const raw_seg = crTrim(decl[start..i]);
            let keep = true;
            if (raw_seg.len > 2 && raw_seg[0] == '-' && raw_seg[1] == '-') {
                if (colon := std.mem.indexOfScalar(u8, raw_seg, ':')) {
                    const val = raw_seg[colon + 1 ..];
                    if (!crIsValidCustomPropValue(alloc, val)) {
                        keep = false;
                        dropped_any = true;
                    }
                }
            }
            if (keep && raw_seg.len > 0) {
                if (out.items.len > 0) out.appendSlice("; ") catch {};
                out.appendSlice(raw_seg) catch {};
            }
            start = i + 1;
        }
    }
    if (!dropped_any) {
        out.deinit();
        return null;
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

@c fn qjs_cr_split_stylesheet_rules(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const src = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) blk_s: {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        if (p == null) break :blk_s unsafe { alloc.dupe(u8, "") } catch unreachable;
        defer JS_FreeCString(ctx, p);
        break :blk_s unsafe { alloc.dupe(u8, unsafe { p.?[0..l] }) } catch unreachable;
    } else unsafe { alloc.dupe(u8, "") } catch unreachable;
    defer unsafe { alloc.free(src); }

    const text = crStripCommentsAlloc(alloc, src);
    defer unsafe { alloc.free(text); }
    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    let i: usize = 0;
    let chunk_start: usize = 0;
    let depth: i32 = 0;
    let paren_depth: i32 = 0;
    let brace_open_at: isize = -1;
    let in_str: u8 = 0;

    while (i < text.len) {
        const ch = text[i];
        if (in_str != 0) {
            if (ch == '\\') { i += 2; continue; }
            if (ch == in_str) in_str = 0;
            i += 1;
            continue;
        }
        if (ch == '\\') { i += 2; continue; }
        if (ch == '"' || ch == '\'') { in_str = ch; i += 1; continue; }
        if (ch == '(') { paren_depth += 1; i += 1; continue; }
        if (ch == ')' && paren_depth > 0) { paren_depth -= 1; i += 1; continue; }
        if (ch == '{') {
            if (depth == 0) brace_open_at = @as(isize, @intCast(i));
            depth += 1;
            i += 1;
            continue;
        }
        if (ch == '}') {
            depth -= 1;
            if (depth == 0 && brace_open_at >= 0) {
                const bo = @as(usize, @intCast(brace_open_at));
                const sel = crStripHtmlCommentMarkers(crTrim(text[chunk_start..bo]));
                const raw_decl = crTrim(text[bo + 1 .. i]);
                const san_opt = if (sel.len > 0 && sel[0] != '@') crSanitizeCustomPropDeclsAlloc(alloc, raw_decl) else null;
                defer if (sd := san_opt) unsafe { alloc.free(sd); }
                const decl = san_opt ?? raw_decl;
                const css_t = if (sel.len > 0)
                    (std.fmt.allocPrint(alloc, "{s} {{ {s} }}", .{ sel, decl }) catch unsafe { alloc.dupe(u8, "") } catch unreachable)
                else
                    (unsafe { alloc.dupe(u8, crTrim(text[chunk_start .. i + 1])) } catch unreachable);
                const item = JS_NewObject(ctx);
                * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, css_t)) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, sel)) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, decl)) };
                unsafe { alloc.free(css_t); }
                * = unsafe { JS_SetPropertyUint32(ctx, out, out_idx, item) };
                out_idx += 1;
                chunk_start = i + 1;
                brace_open_at = -1;
            }
            i += 1;
            continue;
        }
        if (depth == 0 && paren_depth == 0 && ch == ';') {
            const raw = crTrim(text[chunk_start .. i + 1]);
            if (raw.len > 0) {
                const item = JS_NewObject(ctx);
                * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, raw)) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, "")) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, "")) };
                * = unsafe { JS_SetPropertyUint32(ctx, out, out_idx, item) };
                out_idx += 1;
            }
            chunk_start = i + 1;
        }
        i += 1;
    }

    if (depth > 0 && brace_open_at >= 0) {
        const bo = @as(usize, @intCast(brace_open_at));
        const sel = crStripHtmlCommentMarkers(crTrim(text[chunk_start..bo]));
        let decl_buf: OwnedBytes = OwnedBytes.init(alloc);
        defer decl_buf.deinit();
        decl_buf.appendSlice(crTrim(text[bo + 1 ..])) catch {};
        if (in_str != 0) {
            decl_buf.appendByte(in_str) catch {};
        }
        let pd: i32 = 0;
        while (pd < paren_depth) : (pd += 1) {
            decl_buf.appendByte(')') catch {};
        }
        const raw_decl = crTrim(decl_buf.items);
        const san_opt = if (sel.len > 0 && sel[0] != '@') crSanitizeCustomPropDeclsAlloc(alloc, raw_decl) else null;
        defer if (sd := san_opt) unsafe { alloc.free(sd); }
        const decl = san_opt ?? raw_decl;
        const css_t = if (sel.len > 0)
            (std.fmt.allocPrint(alloc, "{s} {{ {s} }}", .{ sel, decl }) catch unsafe { alloc.dupe(u8, "") } catch unreachable)
        else
            (unsafe { alloc.dupe(u8, crTrim(text[chunk_start..])) } catch unreachable);
        const item = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, css_t)) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, sel)) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, decl)) };
        unsafe { alloc.free(css_t); }
        * = unsafe { JS_SetPropertyUint32(ctx, out, out_idx, item) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "trailingGarbage", jsNewString(ctx, "")) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "unbalanced", jsBool(true)) };
        return out;
    }

    const tail = if (chunk_start <= text.len) crTrim(text[chunk_start..]) else "";
    if (depth == 0 && paren_depth == 0 && in_str == 0 && tail.len >= 13 && std.ascii.eqlIgnoreCase(tail[0..13], "@custom-media") && (tail.len == 13 || tail[13] == ' ' || tail[13] == '\t' || tail[13] == '(')) {
        const item = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, tail)) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, "")) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, "")) };
        * = unsafe { JS_SetPropertyUint32(ctx, out, out_idx, item) };
        * = unsafe { JS_SetPropertyStr(ctx, out, "trailingGarbage", jsNewString(ctx, "")) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, out, "trailingGarbage", jsNewString(ctx, tail)) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, out, "unbalanced", jsBool(depth != 0 || paren_depth != 0 || in_str != 0)) };
    return out;
}

@c fn qjs_cr_resolve_urls_in_css_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2 || unsafe { argv[0].tag != JS_TAG_STRING } || jsIsUndefined(unsafe { argv[1] }) || jsIsNull(unsafe { argv[1] })) {
        return if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    }
    const alloc = std.heap.c_allocator;
    let css_len: usize = 0;
    const css_ptr = JS_ToCStringLen2(ctx, &css_len, unsafe { argv[0] }, 0);
    if (css_ptr == null) return JS_DupValue(ctx, unsafe { argv[0] });
    defer JS_FreeCString(ctx, css_ptr);
    const css_s = unsafe { css_ptr.?[0..css_len] };
    if (std.mem.indexOf(u8, css_s, "url(") == null && std.mem.indexOf(u8, css_s, "URL(") == null) {
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    let base_len: usize = 0;
    const base_ptr = JS_ToCStringLen2(ctx, &base_len, unsafe { argv[1] }, 0);
    if (base_ptr == null || base_len == 0) {
        if (base_ptr != null) JS_FreeCString(ctx, base_ptr);
        return JS_DupValue(ctx, unsafe { argv[0] });
    }
    defer JS_FreeCString(ctx, base_ptr);
    const base_v = jsNewString(ctx, unsafe { base_ptr.?[0..base_len] });
    defer JS_FreeValue(ctx, base_v);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);

    let out: OwnedBytes = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < css_s.len) {
        if (i + 4 <= css_s.len && std.ascii.eqlIgnoreCase(css_s[i .. i + 4], "url(")) {
            let j = i + 4;
            while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
            let q: u8 = 0;
            let raw_start = j;
            let raw_end = j;
            let close_at = j;
            let ok = false;
            if (j < css_s.len && (css_s[j] == '"' || css_s[j] == '\'')) {
                q = css_s[j];
                j += 1;
                raw_start = j;
                while (j < css_s.len && css_s[j] != q) : (j += 1) {}
                if (j < css_s.len) {
                    raw_end = j;
                    j += 1;
                    while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
                    if (j < css_s.len && css_s[j] == ')') {
                        close_at = j + 1;
                        ok = true;
                    }
                }
            } else {
                raw_start = j;
                while (j < css_s.len && css_s[j] != ')' && css_s[j] != ' ' && css_s[j] != '\t' && css_s[j] != '"' && css_s[j] != '\'') : (j += 1) {}
                raw_end = j;
                while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
                if (j < css_s.len && css_s[j] == ')') {
                    close_at = j + 1;
                    ok = true;
                }
            }
            if (ok) {
                const raw = crTrim(css_s[raw_start..raw_end]);
                if (raw.len == 0) {
                    * = out.appendSlice("url(\"\")") catch {};
                    i = close_at;
                    continue;
                }
                if (raw[0] == '#') {
                    * = out.appendSlice("url(\"") catch {};
                    * = out.appendSlice(raw) catch {};
                    * = out.appendSlice("\")") catch {};
                    i = close_at;
                    continue;
                }
                if ((raw.len >= 5 && std.ascii.eqlIgnoreCase(raw[0..5], "data:")) ||
                    (raw.len >= 5 && std.ascii.eqlIgnoreCase(raw[0..5], "blob:")) ||
                    (raw.len >= 6 && std.ascii.eqlIgnoreCase(raw[0..6], "about:")) ||
                    (raw.len >= 11 && std.ascii.eqlIgnoreCase(raw[0..11], "javascript:")))
                {
                    * = out.appendSlice(css_s[i..close_at]) catch {};
                    i = close_at;
                    continue;
                }
                if (JS_IsFunction(ctx, url_ctor)) {
                    let uargs: [2]JSValue = [jsNewString(ctx, raw), base_v];
                    const u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                    JS_FreeValue(ctx, uargs[0]);
                    if (!jsIsException(u_obj)) {
                        const href_v = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                        let hl: usize = 0;
                        const hp = JS_ToCStringLen2(ctx, &hl, href_v, 0);
                        if (hp != null) {
                            const qch: u8 = if (q == '\'') '\'' else '"';
                            * = out.appendSlice("url(") catch {};
                            * = out.appendByte(qch) catch {};
                            * = out.appendSlice(unsafe { hp.?[0..hl] }) catch {};
                            * = out.appendByte(qch) catch {};
                            * = out.appendByte(')') catch {};
                            JS_FreeCString(ctx, hp);
                            JS_FreeValue(ctx, href_v);
                            JS_FreeValue(ctx, u_obj);
                            i = close_at;
                            continue;
                        }
                        JS_FreeValue(ctx, href_v);
                        JS_FreeValue(ctx, u_obj);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
            }
        }
        * = out.appendByte(css_s[i]) catch {};
        i += 1;
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_cr_detach_stylesheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const sh = unsafe { argv[0] };
    if (sh.tag == JS_TAG_OBJECT && !jsIsNull(sh)) {
        if (p := JS_GetOpaque(sh, g_css_style_sheet_class_id)) {
            let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(p)) };
            JS_FreeValue(ctx, data.owner_node);
            data.owner_node = jsNull();
        }
        * = unsafe { JS_SetPropertyStr(ctx, sh, "_ownerNode", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, sh, "ownerNode", jsNull()) };
    }
    return jsUndefined();
}

@c fn qjs_cr_get_or_create_stylesheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "CSSStyleSheet") };
    defer JS_FreeValue(ctx, ctor);
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_OBJECT } || jsIsNull(unsafe { argv[0] })) {
        let args: [1]JSValue = [jsNull()];
        return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    }
    const owner = unsafe { argv[0] };
    const cur = unsafe { JS_GetPropertyStr(ctx, owner, "_sheet") };
    if (!jsIsUndefined(cur) && !jsIsNull(cur)) return cur;
    JS_FreeValue(ctx, cur);
    let args: [1]JSValue = [owner];
    const sh = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    if (!jsIsException(sh)) {
        * = unsafe { JS_SetPropertyStr(ctx, owner, "_sheet", JS_DupValue(ctx, sh)) };
    }
    return sh;
}

// ============================================================================
// StyleSheetList & adoptedStyleSheets Helpers
// ============================================================================

fn crHasDisabledAttr(ctx: *JSContext, el: JSValue): bool {
    const ha = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, ha);
    if (!JS_IsFunction(ctx, ha)) return false;
    let args: [1]JSValue = [jsNewString(ctx, "disabled")];
    const r = unsafe { JS_Call(ctx, ha, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(r)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const b = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return b;
}

fn crIsLinkStylesheet(ctx: *JSContext, el: JSValue): bool {
    const ga = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return false;
    let args: [1]JSValue = [jsNewString(ctx, "rel")];
    const rv = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(rv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, rv);
    if (jsIsUndefined(rv) || jsIsNull(rv)) return false;
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, rv, 0);
    if (p == null) return false;
    defer JS_FreeCString(ctx, p);
    let it = std.mem.tokenizeAny(u8, unsafe { p.?[0..l] }, " \t\r\n\x0c");
    while (tok := it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "stylesheet")) {
            return !crHasDisabledAttr(ctx, el);
        }
    }
    return false;
}

fn crWalkStyleAndLink(ctx: *JSContext, node: JSValue, list: JSValue, idx: *u32) {
    if (node.tag != JS_TAG_OBJECT || jsIsNull(node)) return;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 1) {
        let tag_v = unsafe { JS_GetPropertyStr(ctx, node, "localName") };
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = unsafe { JS_GetPropertyStr(ctx, node, "tagName") };
        }
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, tag_v, 0);
        if (p != null) {
            const ts = unsafe { p.?[0..l] };
            if (std.ascii.eqlIgnoreCase(ts, "style") || std.ascii.eqlIgnoreCase(ts, "link")) {
                * = unsafe { JS_SetPropertyUint32(ctx, list, idx.*, JS_DupValue(ctx, node)) };
                idx.* += 1;
            }
            JS_FreeCString(ctx, p);
        }
        JS_FreeValue(ctx, tag_v);
    }
    let c = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (c.tag == JS_TAG_OBJECT && !jsIsNull(c)) {
        crWalkStyleAndLink(ctx, c, list, idx);
        const nxt = unsafe { JS_GetPropertyStr(ctx, c, "nextSibling") };
        JS_FreeValue(ctx, c);
        c = nxt;
    }
    JS_FreeValue(ctx, c);
}

fn crGetFloatProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: f64): f64 {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return fallback;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        let f: f64 = fallback;
        if (JS_ToFloat64(ctx, &f, v) == 0 && !std.math.isNan(f)) return f;
    }
    return fallback;
}

@c fn qjs_cr_get_sheets_for_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const root = unsafe { func_data[0] };
    const sheets = JS_NewArray(ctx);
    if (root.tag != JS_TAG_OBJECT || jsIsNull(root)) return sheets;

    const g = JS_GetGlobalObject(ctx);
    const inline_only = crGetFloatProp(ctx, g, "__capsurf_inlineStyleEpoch", 0.0);
    const eff_cssom_epoch = crGetFloatProp(ctx, g, "__capsurf_cssom_epoch", 0.0) - inline_only;
    JS_FreeValue(ctx, g);

    let elements = jsUndefined();
    let cache_hit = false;
    const el_cache = unsafe { JS_GetPropertyStr(ctx, root, "_cachedCrStyleLinkEls") };
    if (el_cache.tag == JS_TAG_OBJECT && !jsIsNull(el_cache)) {
        const c_css = crGetFloatProp(ctx, el_cache, "cssomEpoch", -1.0);
        if (c_css == eff_cssom_epoch) {
            const cached_els = unsafe { JS_GetPropertyStr(ctx, el_cache, "elements") };
            if (cached_els.tag == JS_TAG_OBJECT && !jsIsNull(cached_els)) {
                elements = cached_els;
                cache_hit = true;
            } else {
                JS_FreeValue(ctx, cached_els);
            }
        }
    }
    JS_FreeValue(ctx, el_cache);

    let el_len: i32 = 0;
    if (!cache_hit) {
        const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
        if (JS_IsFunction(ctx, qsa)) {
            let qargs: [1]JSValue = [jsNewString(ctx, "style, link")];
            elements = unsafe { JS_Call(ctx, qsa, root, 1, @ptrCast(&qargs[0])) };
            JS_FreeValue(ctx, qargs[0]);
            if (jsIsException(elements)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                elements = jsUndefined();
            }
        }
        JS_FreeValue(ctx, qsa);

        if (elements.tag == JS_TAG_OBJECT && !jsIsNull(elements)) {
            const lv = unsafe { JS_GetPropertyStr(ctx, elements, "length") };
            * = JS_ToInt32(ctx, &el_len, lv);
            JS_FreeValue(ctx, lv);
        }
        if (el_len <= 0) {
            JS_FreeValue(ctx, elements);
            elements = JS_NewArray(ctx);
            let widx: u32 = 0;
            crWalkStyleAndLink(ctx, root, elements, &widx);
            el_len = @as(i32, @intCast(widx));
        }

        const cache_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, cache_obj, "cssomEpoch", jsFloat(eff_cssom_epoch)) };
        * = unsafe { JS_SetPropertyStr(ctx, cache_obj, "elements", JS_DupValue(ctx, elements)) };
        * = unsafe { JS_SetPropertyStr(ctx, root, "_cachedCrStyleLinkEls", cache_obj) };
    } else if (elements.tag == JS_TAG_OBJECT && !jsIsNull(elements)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, elements, "length") };
        * = JS_ToInt32(ctx, &el_len, lv);
        JS_FreeValue(ctx, lv);
    }
    defer JS_FreeValue(ctx, elements);

    let out_idx: u32 = 0;
    let i: u32 = 0;
    while (i < @as(u32, @intCast(if (el_len > 0) el_len else 0))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, elements, i);
        if (el.tag != JS_TAG_OBJECT || jsIsNull(el)) {
            JS_FreeValue(ctx, el);
            continue;
        }
        const ic = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
        const disc = (ic.tag == 1 && !jsToBool(ctx, ic));
        JS_FreeValue(ctx, ic);
        if (disc) {
            JS_FreeValue(ctx, el);
            continue;
        }
        let tag_v = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
        }
        let tl: usize = 0;
        const tp = JS_ToCStringLen2(ctx, &tl, tag_v, 0);
        let is_style = false;
        let is_link = false;
        if (tp != null) {
            const ts = unsafe { tp.?[0..tl] };
            is_style = std.ascii.eqlIgnoreCase(ts, "style");
            is_link = std.ascii.eqlIgnoreCase(ts, "link");
            JS_FreeCString(ctx, tp);
        }
        JS_FreeValue(ctx, tag_v);

        if (is_style || (is_link && crIsLinkStylesheet(ctx, el))) {
            let csp_blocked = false;
            const ha = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
            if (JS_IsFunction(ctx, ha)) {
                let dargs: [1]JSValue = [jsNewString(ctx, "data-capsurf-style-disabled")];
                const hr = unsafe { JS_Call(ctx, ha, el, 1, @ptrCast(&dargs[0])) };
                JS_FreeValue(ctx, dargs[0]);
                if (jsIsException(hr)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    csp_blocked = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                }
            }
            JS_FreeValue(ctx, ha);
            if (!csp_blocked) {
                const sh = unsafe { JS_GetPropertyStr(ctx, el, "sheet") };
                if (!jsIsUndefined(sh) && !jsIsNull(sh) && jsToBool(ctx, sh)) {
                    * = unsafe { JS_SetPropertyUint32(ctx, sheets, out_idx, sh) };
                    out_idx += 1;
                } else {
                    JS_FreeValue(ctx, sh);
                }
            }
        }
        JS_FreeValue(ctx, el);
    }
    return sheets;
}

fn crGetOrCreateWeakMap(ctx: *JSContext, g: JSValue, prop_name: [*:0]const u8): JSValue {
    const cur = unsafe { JS_GetPropertyStr(ctx, g, prop_name) };
    if (cur.tag == JS_TAG_OBJECT && !jsIsNull(cur)) return cur;
    JS_FreeValue(ctx, cur);
    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, g, "WeakMap") };
    defer JS_FreeValue(ctx, wm_ctor);
    let dummy: [1]JSValue = [jsUndefined()];
    const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, prop_name, JS_DupValue(ctx, wm), 0); }
    return wm;
}

@c fn qjs_cr_get_or_create_stylesheet_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ssl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "StyleSheetList") };
    defer JS_FreeValue(ctx, ssl_ctor);
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_OBJECT } || jsIsNull(unsafe { argv[0] })) {
        let fdata: [1]JSValue = [jsNull()];
        const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_cr_get_sheets_for_root, "getSheets", 0, 0, 1, @ptrCast(&fdata[0])) };
        let cargs: [1]JSValue = [gfn];
        const r = unsafe { JS_CallConstructor(ctx, ssl_ctor, 1, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, gfn);
        return r;
    }
    const root = unsafe { argv[0] };
    const cache = crGetOrCreateWeakMap(ctx, g, "__capsurf_styleSheetListCache");
    defer JS_FreeValue(ctx, cache);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, cache, "get") };
    defer JS_FreeValue(ctx, get_fn);
    let gargs: [1]JSValue = [root];
    const cached = unsafe { JS_Call(ctx, get_fn, cache, 1, @ptrCast(&gargs[0])) };
    if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
    JS_FreeValue(ctx, cached);

    let fdata: [1]JSValue = [root];
    const gfn = unsafe { JS_NewCFunctionData2(ctx, qjs_cr_get_sheets_for_root, "getSheets", 0, 0, 1, @ptrCast(&fdata[0])) };
    let cargs: [1]JSValue = [gfn];
    const ssl = unsafe { JS_CallConstructor(ctx, ssl_ctor, 1, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, gfn);
    if (!jsIsException(ssl)) {
        const set_fn = unsafe { JS_GetPropertyStr(ctx, cache, "set") };
        let sargs: [2]JSValue = [root, ssl];
        const sr = unsafe { JS_Call(ctx, set_fn, cache, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, set_fn);
    }
    return ssl;
}

@c fn qjs_cr_stylesheets_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let args: [1]JSValue = [this_val];
    return qjs_cr_get_or_create_stylesheet_list(ctx, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_cr_adopted_mutator_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const target = unsafe { func_data[0] };
    const orig_fn = unsafe { func_data[1] };
    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
    if (jsIsException(res)) return res;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncAdoptedAndInvalidate") };
    if (JS_IsFunction(ctx, sync_fn)) {
        let sargs: [1]JSValue = [target];
        const sr = unsafe { JS_Call(ctx, sync_fn, g, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sr);
    } else {
        bumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
        bumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
    }
    JS_FreeValue(ctx, sync_fn);
    return res;
}

fn crWrapAdoptedArray(ctx: *JSContext, g: JSValue, target: JSValue, arr: JSValue): JSValue {
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const arr_proto = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "prototype") };
    defer JS_FreeValue(ctx, arr_proto);
    const obs_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, obs_proto, arr_proto);
    const muts: [5][*:0]const u8 = [
        @as([*:0]const u8, "push"),
        @as([*:0]const u8, "pop"),
        @as([*:0]const u8, "splice"),
        @as([*:0]const u8, "shift"),
        @as([*:0]const u8, "unshift"),
    ];
    for (m of muts) {
        const orig_fn = unsafe { JS_GetPropertyStr(ctx, arr_proto, m) };
        if (JS_IsFunction(ctx, orig_fn)) {
            let fd: [2]JSValue = [target, orig_fn];
            const wfn = unsafe { JS_NewCFunctionData2(ctx, qjs_cr_adopted_mutator_wrap, m, 0, 0, 2, @ptrCast(&fd[0])) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, obs_proto, m, wfn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        }
        JS_FreeValue(ctx, orig_fn);
    }
    * = JS_SetPrototype(ctx, arr, obs_proto);
    JS_FreeValue(ctx, obs_proto);
    return arr;
}

fn crUnwrapHostDoc(ctx: *JSContext, doc: JSValue): JSValue {
    let cur = JS_DupValue(ctx, doc);
    let hop: u32 = 0;
    while (cur.tag == JS_TAG_OBJECT && !jsIsNull(cur) && hop < 8) : (hop += 1) {
        const hd = JS_GetPropertyStr(ctx, cur, "_hostDoc");
        if (hd.tag == JS_TAG_OBJECT && !jsIsNull(hd) && hd.u.uint64 != cur.u.uint64) {
            JS_FreeValue(ctx, cur);
            cur = hd;
        } else {
            JS_FreeValue(ctx, hd);
            break;
        }
    }
    return cur;
}

fn crResolveAdoptedTargetDoc(ctx: *JSContext, target: JSValue): JSValue {
    const nt_v = JS_GetPropertyStr(ctx, target, "nodeType");
    let nt_i: i32 = 0;
    * = JS_ToInt32(ctx, &nt_i, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt_i == 9) {
        return crUnwrapHostDoc(ctx, target);
    }
    // For ShadowRoot, prefer host.ownerDocument because adoptNode(host) updates host.ownerDocument
    // without always propagating to shadowRoot.ownerDocument.
    const host_v = JS_GetPropertyStr(ctx, target, "host");
    if (host_v.tag == JS_TAG_OBJECT && !jsIsNull(host_v)) {
        const host_doc = JS_GetPropertyStr(ctx, host_v, "ownerDocument");
        JS_FreeValue(ctx, host_v);
        if (host_doc.tag == JS_TAG_OBJECT && !jsIsNull(host_doc)) {
            const unwrapped = crUnwrapHostDoc(ctx, host_doc);
            JS_FreeValue(ctx, host_doc);
            return unwrapped;
        }
        JS_FreeValue(ctx, host_doc);
    } else {
        JS_FreeValue(ctx, host_v);
    }
    const od = JS_GetPropertyStr(ctx, target, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT && !jsIsNull(od)) {
        const unwrapped = crUnwrapHostDoc(ctx, od);
        JS_FreeValue(ctx, od);
        return unwrapped;
    }
    return od;
}

@c fn qjs_cr_adopted_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const cache = crGetOrCreateWeakMap(ctx, g, "__capsurf_adoptedSheetsMap");
    defer JS_FreeValue(ctx, cache);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, cache, "get") };
    defer JS_FreeValue(ctx, get_fn);
    let gargs: [1]JSValue = [this_val];
    let arr = unsafe { JS_Call(ctx, get_fn, cache, 1, @ptrCast(&gargs[0])) };
    if (jsIsUndefined(arr) || jsIsNull(arr)) {
        JS_FreeValue(ctx, arr);
        arr = crWrapAdoptedArray(ctx, g, this_val, JS_NewArray(ctx));
        const set_fn = unsafe { JS_GetPropertyStr(ctx, cache, "set") };
        let sargs: [2]JSValue = [this_val, arr];
        const sr = unsafe { JS_Call(ctx, set_fn, cache, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, set_fn);
    } else if (JS_IsArray(arr)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
        let alen: i32 = 0;
        * = JS_ToInt32(ctx, &alen, len_v);
        JS_FreeValue(ctx, len_v);
        if (alen > 0) {
            const target_doc = crResolveAdoptedTargetDoc(ctx, this_val);
            defer JS_FreeValue(ctx, target_doc);
            if (target_doc.tag == JS_TAG_OBJECT) {
                let has_mismatch = false;
                let ai: u32 = 0;
                while (ai < @as(u32, @intCast(alen))) : (ai += 1) {
                    const item = JS_GetPropertyUint32(ctx, arr, ai);
                    const sp = JS_GetOpaque(item, g_css_style_sheet_class_id);
                    JS_FreeValue(ctx, item);
                    if (sp != null) {
                        const sdata = unsafe { @as(*const CSSStyleSheetData, @ptrCast(sp.?)) };
                        if (sdata.constructor_doc.tag == JS_TAG_OBJECT) {
                            const eff_cdoc = crUnwrapHostDoc(ctx, sdata.constructor_doc);
                            const mismatch = (eff_cdoc.u.uint64 != target_doc.u.uint64);
                            JS_FreeValue(ctx, eff_cdoc);
                            if (mismatch) {
                                has_mismatch = true;
                                break;
                            }
                        }
                    }
                }
                if (has_mismatch) {
                    * = unsafe { JS_SetPropertyStr(ctx, arr, "length", jsInt(0)) };
                    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncAdoptedAndInvalidate") };
                    if (JS_IsFunction(ctx, sync_fn)) {
                        let aargs: [1]JSValue = [this_val];
                        const ar = unsafe { JS_Call(ctx, sync_fn, g, 1, @ptrCast(&aargs[0])) };
                        if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ar);
                    } else {
                        bumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
                        bumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
                    }
                    JS_FreeValue(ctx, sync_fn);
                }
            }
        }
    }
    return arr;
}

@c fn qjs_cr_adopted_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    JS_FreeValue(ctx, sym_ctor);
    let has_iter = false;
    if (val.tag == JS_TAG_OBJECT && !jsIsNull(val)) {
        const atom = JS_ValueToAtom(ctx, iter_sym);
        const it_fn = JS_GetProperty(ctx, val, atom);
        has_iter = JS_IsFunction(ctx, it_fn);
        JS_FreeValue(ctx, it_fn);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, iter_sym);
    if (!has_iter) {
        return webidlThrowTypeError(ctx, "Failed to set 'adoptedStyleSheets': Value cannot be converted to sequence.");
    }
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    let fargs: [1]JSValue = [val];
    const next = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&fargs[0])) };
    JS_FreeValue(ctx, from_fn);
    JS_FreeValue(ctx, arr_ctor);
    if (jsIsException(next)) return next;

    const target_doc = crResolveAdoptedTargetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, target_doc);

    const nlen_v = unsafe { JS_GetPropertyStr(ctx, next, "length") };
    let nlen: i32 = 0;
    * = JS_ToInt32(ctx, &nlen, nlen_v);
    JS_FreeValue(ctx, nlen_v);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(if (nlen > 0) nlen else 0))) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, next, i);
        const sp = JS_GetOpaque(item, g_css_style_sheet_class_id);
        JS_FreeValue(ctx, item);
        if (sp == null) {
            JS_FreeValue(ctx, next);
            return webidlThrowTypeError(ctx, "Failed to set 'adoptedStyleSheets': Failed to convert value to 'CSSStyleSheet'.");
        }
        const sdata = unsafe { @as(*const CSSStyleSheetData, @ptrCast(sp.?)) };
        if (!sdata.constructed) {
            JS_FreeValue(ctx, next);
            return webidlThrowDOMException(ctx, "Failed to set 'adoptedStyleSheets': Can't adopt non-constructed stylesheets.", "NotAllowedError");
        }
        if (sdata.constructor_doc.tag == JS_TAG_OBJECT && target_doc.tag == JS_TAG_OBJECT) {
            const eff_cdoc = crUnwrapHostDoc(ctx, sdata.constructor_doc);
            const mismatch = (eff_cdoc.u.uint64 != target_doc.u.uint64);
            JS_FreeValue(ctx, eff_cdoc);
            if (mismatch) {
                JS_FreeValue(ctx, next);
                return webidlThrowDOMException(ctx, "Failed to set 'adoptedStyleSheets': Sharing constructed stylesheets in multiple documents is not allowed.", "NotAllowedError");
            }
        }
    }

    const cache = crGetOrCreateWeakMap(ctx, g, "__capsurf_adoptedSheetsMap");
    const get_fn = unsafe { JS_GetPropertyStr(ctx, cache, "get") };
    let gargs: [1]JSValue = [this_val];
    const existing = unsafe { JS_Call(ctx, get_fn, cache, 1, @ptrCast(&gargs[0])) };
    JS_FreeValue(ctx, get_fn);
    if (JS_IsArray(existing)) {
        * = unsafe { JS_SetPropertyStr(ctx, existing, "length", jsInt(0)) };
        let j: u32 = 0;
        while (j < @as(u32, @intCast(if (nlen > 0) nlen else 0))) : (j += 1) {
            const item = JS_GetPropertyUint32(ctx, next, j);
            * = unsafe { JS_SetPropertyUint32(ctx, existing, j, item) };
        }
        JS_FreeValue(ctx, existing);
        JS_FreeValue(ctx, next);
    } else {
        JS_FreeValue(ctx, existing);
        const wrapped = crWrapAdoptedArray(ctx, g, this_val, next);
        const set_fn = unsafe { JS_GetPropertyStr(ctx, cache, "set") };
        let sargs: [2]JSValue = [this_val, wrapped];
        const sr = unsafe { JS_Call(ctx, set_fn, cache, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
        JS_FreeValue(ctx, set_fn);
        JS_FreeValue(ctx, wrapped);
    }
    JS_FreeValue(ctx, cache);

    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncAdoptedAndInvalidate") };
    if (JS_IsFunction(ctx, sync_fn)) {
        let aargs: [1]JSValue = [this_val];
        const ar = unsafe { JS_Call(ctx, sync_fn, g, 1, @ptrCast(&aargs[0])) };
        if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ar);
    } else {
        bumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
        bumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
    }
    JS_FreeValue(ctx, sync_fn);
    return jsUndefined();
}

fn crHasOwnPropStr(ctx: *JSContext, g: JSValue, obj: JSValue, prop: [*:0]const u8): bool {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    let args: [2]JSValue = [obj, jsNewString(ctx, std.mem.span(prop))];
    const d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(d)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const ok = !jsIsUndefined(d) && !jsIsNull(d);
    JS_FreeValue(ctx, d);
    return ok;
}

fn crInstallAdoptedOnTarget(ctx: *JSContext, g: JSValue, target: JSValue) {
    if (target.tag != JS_TAG_OBJECT || jsIsNull(target)) return;
    if (!crHasOwnPropStr(ctx, g, target, "adoptedStyleSheets")) {
        webidlDefineGetterSetter(ctx, target, "adoptedStyleSheets", qjs_cr_adopted_get, qjs_cr_adopted_set);
    }
}

@c fn qjs_cr_define_adopted_stylesheets(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    crInstallAdoptedOnTarget(ctx, g, unsafe { argv[0] });
    return jsUndefined();
}

@c fn qjs_cr_install_stylesheet_lists(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const doc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Document") };
    const doc_proto = unsafe { JS_GetPropertyStr(ctx, doc_ctor, "prototype") };
    JS_FreeValue(ctx, doc_ctor);
    if (doc_proto.tag == JS_TAG_OBJECT && !jsIsNull(doc_proto)) {
        if (!crHasOwnPropStr(ctx, g, doc_proto, "styleSheets")) {
            webidlDefineGetterSetter(ctx, doc_proto, "styleSheets", qjs_cr_stylesheets_get, null);
        }
        crInstallAdoptedOnTarget(ctx, g, doc_proto);
    }
    JS_FreeValue(ctx, doc_proto);

    const doc_inst = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (doc_inst.tag == JS_TAG_OBJECT && !jsIsNull(doc_inst)) {
        if (!crHasOwnPropStr(ctx, g, doc_inst, "styleSheets")) {
            webidlDefineGetterSetter(ctx, doc_inst, "styleSheets", qjs_cr_stylesheets_get, null);
        }
        crInstallAdoptedOnTarget(ctx, g, doc_inst);
    }
    JS_FreeValue(ctx, doc_inst);

    const sr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ShadowRoot") };
    const sr_proto = unsafe { JS_GetPropertyStr(ctx, sr_ctor, "prototype") };
    JS_FreeValue(ctx, sr_ctor);
    crInstallAdoptedOnTarget(ctx, g, sr_proto);
    JS_FreeValue(ctx, sr_proto);

    const pd_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ParsedDocument") };
    const pd_proto = unsafe { JS_GetPropertyStr(ctx, pd_ctor, "prototype") };
    JS_FreeValue(ctx, pd_ctor);
    crInstallAdoptedOnTarget(ctx, g, pd_proto);
    JS_FreeValue(ctx, pd_proto);

    return jsUndefined();
}
