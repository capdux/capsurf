// src/js/impl/cssom_rules_impl.cp
// Native CP implementation for CSSOM core classes:
// MediaList, CSSRuleList, CSSRule & subclasses, StyleSheet, CSSStyleSheet, StyleSheetList.

import {
    isCrossOrigin,
} from "../../net/redirect_walk.cp";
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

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
pub let g_css_keyframes_rule_class_id: u32 = 0;
pub let g_css_keyframe_rule_class_id: u32 = 0;
pub let g_css_font_face_rule_class_id: u32 = 0;
pub let g_css_namespace_rule_class_id: u32 = 0;
pub let g_css_property_rule_class_id: u32 = 0;
pub let g_css_layer_block_rule_class_id: u32 = 0;
pub let g_css_layer_statement_rule_class_id: u32 = 0;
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

// ============================================================================
// Memory & String Helpers
// ============================================================================

fn dupSliceAlloc(s: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = alloc.alloc(u8, s.len) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn freeSliceAlloc(s: []u8) {
    if (s.len > 0) {
        std.heap.c_allocator.free(s);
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
    items: std.ArrayListUnmanaged([]u8);
    on_mutate: JSValue;
}

fn freeMediaListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*MediaListData, @ptrCast(p)) };
        const alloc = std.heap.c_allocator;
        for (item of data.items.items) {
            freeSliceAlloc(item);
        }
        data.items.deinit(alloc);
        JS_FreeValueRT(rt, data.on_mutate);
        alloc.destroy(data);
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

    let it = std.mem.splitScalar(u8, text, ',');
    while (part := it.next()) {
        const trimmed = trimAscii(part);
        if (trimmed.len > 0) {
            data.items.append(alloc, dupSliceAlloc(trimmed)) catch {};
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
    let data = alloc.create(MediaListData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = MediaListData {
        items: .empty,
        on_mutate: JS_DupValue(ctx, on_mutate),
    };
    if (initial_text.len > 0) {
        mediaListSetTextInternal(data, initial_text);
    }
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_cascadeCssText", jsNewString(ctx, "")) };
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
    let joined: std.ArrayListUnmanaged(u8) = .empty;
    defer joined.deinit(alloc);
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        if (i > 0) joined.appendSlice(alloc, ", ") catch {};
        joined.appendSlice(alloc, data.items.items[i]) catch {};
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
    if (trimmed.len == 0) return jsUndefined();
    for (existing of data.items.items) {
        if (std.mem.eql(u8, existing, trimmed)) return jsUndefined();
    }
    data.items.append(std.heap.c_allocator, dupSliceAlloc(trimmed)) catch return jsException();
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
            const removed = data.items.orderedRemove(i);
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
    rules: std.ArrayListUnmanaged(JSValue);
}

fn freeCSSRuleListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CSSRuleListData, @ptrCast(p)) };
        for (r of data.rules.items) {
            JS_FreeValueRT(rt, r);
        }
        data.rules.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(data);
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
    let data = alloc.create(CSSRuleListData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = CSSRuleListData {
        rules: .empty,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_cascadeCssText", jsNewString(ctx, "")) };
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
        data.rules.append(std.heap.c_allocator, JS_DupValue(ctx, rule_val)) catch {};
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
    href: ([]u8)?;
    layer_name: ([]u8)?;
    supports_text: ([]u8)?;
    name: ([]u8)?;
    key_text: ([]u8)?;
    namespace_uri: ([]u8)?;
    prefix: ([]u8)?;
    syntax: ([]u8)?;
    initial_value: ([]u8)?;
    inherits: bool;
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

        freeOptSliceAlloc(data.selector_text);
        freeOptSliceAlloc(data.condition_text);
        freeOptSliceAlloc(data.href);
        freeOptSliceAlloc(data.layer_name);
        freeOptSliceAlloc(data.supports_text);
        freeOptSliceAlloc(data.name);
        freeOptSliceAlloc(data.key_text);
        freeOptSliceAlloc(data.namespace_uri);
        freeOptSliceAlloc(data.prefix);
        freeOptSliceAlloc(data.syntax);
        freeOptSliceAlloc(data.initial_value);
        std.heap.c_allocator.destroy(data);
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
    }
}

fn getCSSRuleOpaque(val: JSValue): *!? {
    const cids: [14]u32 = [
        g_css_rule_class_id,
        g_css_grouping_rule_class_id,
        g_css_condition_rule_class_id,
        g_css_style_rule_class_id,
        g_css_import_rule_class_id,
        g_css_media_rule_class_id,
        g_css_supports_rule_class_id,
        g_css_keyframes_rule_class_id,
        g_css_keyframe_rule_class_id,
        g_css_font_face_rule_class_id,
        g_css_namespace_rule_class_id,
        g_css_property_rule_class_id,
        g_css_layer_block_rule_class_id,
        g_css_layer_statement_rule_class_id,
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
    let data = alloc.create(CSSRuleData) catch {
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
        href: null,
        layer_name: null,
        supports_text: null,
        name: null,
        key_text: null,
        namespace_uri: null,
        prefix: null,
        syntax: null,
        initial_value: null,
        inherits: false,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_cascadeCssText", jsNewString(ctx, "")) };
    return obj;
}

fn ruleNotifyMutate(ctx: *JSContext, data: *const CSSRuleData) {
    if (JS_IsFunction(ctx, data.on_mutate)) {
        const res = callZeroArgFn(ctx, data.on_mutate, jsUndefined());
        JS_FreeValue(ctx, res);
    }
}

fn getOptSliceOrEmpty(opt: ([]u8)?): []const u8 {
    if (s := opt) return s;
    return "";
}

fn serializeCssRuleListToBuf(ctx: *JSContext, list_val: JSValue, buf: *std.ArrayListUnmanaged(u8)) {
    const alloc = std.heap.c_allocator;
    if (rl := ruleListGetData(list_val)) {
        let i: usize = 0;
        while (i < rl.rules.items.len) : (i += 1) {
            if (i > 0) buf.appendSlice(alloc, " ") catch {};
            const css_text_val = JS_GetPropertyStr(ctx, rl.rules.items[i], "cssText");
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, css_text_val, 0);
            if (cstr != null) {
                buf.appendSlice(alloc, unsafe { cstr.?[0..len] }) catch {};
                JS_FreeCString(ctx, cstr);
            }
            JS_FreeValue(ctx, css_text_val);
        }
    }
}

fn serializeStyleDeclToBuf(ctx: *JSContext, style_val: JSValue, buf: *std.ArrayListUnmanaged(u8)) {
    if (jsIsNull(style_val) || jsIsUndefined(style_val)) return;
    const css_text_val = JS_GetPropertyStr(ctx, style_val, "cssText");
    defer JS_FreeValue(ctx, css_text_val);
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, css_text_val, 0);
    if (cstr != null) {
        buf.appendSlice(std.heap.c_allocator, unsafe { cstr.?[0..len] }) catch {};
        JS_FreeCString(ctx, cstr);
    }
}

fn serializeCSSRuleDefault(ctx: *JSContext, this_val: JSValue, data: *const CSSRuleData): JSValue {
    if (JS_IsFunction(ctx, data.serializer)) {
        return callZeroArgFn(ctx, data.serializer, this_val);
    }
    const alloc = std.heap.c_allocator;
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    defer buf.deinit(alloc);

    if (data.rule_type == CSS_STYLE_RULE) {
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.selector_text)) catch {};
        buf.appendSlice(alloc, " { ") catch {};
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        const end_len = buf.items.len;
        if (end_len > 0 && buf.items[end_len - 1] == ' ') {
            buf.appendSlice(alloc, "}") catch {};
        } else {
            buf.appendSlice(alloc, " }") catch {};
        }
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_MEDIA_RULE) {
        buf.appendSlice(alloc, "@media ") catch {};
        const mt_val = JS_GetPropertyStr(ctx, data.media, "mediaText");
        let mt_len: usize = 0;
        const mt_cstr = JS_ToCStringLen2(ctx, &mt_len, mt_val, 0);
        if (mt_cstr != null) {
            buf.appendSlice(alloc, unsafe { mt_cstr.?[0..mt_len] }) catch {};
            JS_FreeCString(ctx, mt_cstr);
        } else {
            buf.appendSlice(alloc, getOptSliceOrEmpty(data.condition_text)) catch {};
        }
        JS_FreeValue(ctx, mt_val);
        buf.appendSlice(alloc, " { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(alloc, " }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_SUPPORTS_RULE) {
        buf.appendSlice(alloc, "@supports ") catch {};
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.condition_text)) catch {};
        buf.appendSlice(alloc, " { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(alloc, " }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_KEYFRAMES_RULE) {
        buf.appendSlice(alloc, "@keyframes ") catch {};
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.name)) catch {};
        buf.appendSlice(alloc, " { ") catch {};
        serializeCssRuleListToBuf(ctx, data.css_rules, &buf);
        buf.appendSlice(alloc, " }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_KEYFRAME_RULE) {
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.key_text)) catch {};
        buf.appendSlice(alloc, " { ") catch {};
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        buf.appendSlice(alloc, " }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_FONT_FACE_RULE) {
        buf.appendSlice(alloc, "@font-face { ") catch {};
        serializeStyleDeclToBuf(ctx, data.style, &buf);
        buf.appendSlice(alloc, " }") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_IMPORT_RULE) {
        buf.appendSlice(alloc, "@import url(\"") catch {};
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.href)) catch {};
        buf.appendSlice(alloc, "\")") catch {};
        if (ln := data.layer_name) {
            if (ln.len > 0) {
                buf.appendSlice(alloc, " layer(") catch {};
                buf.appendSlice(alloc, ln) catch {};
                buf.appendSlice(alloc, ")") catch {};
            } else {
                buf.appendSlice(alloc, " layer") catch {};
            }
        }
        if (st := data.supports_text) {
            buf.appendSlice(alloc, " supports(") catch {};
            buf.appendSlice(alloc, st) catch {};
            buf.appendSlice(alloc, ")") catch {};
        }
        const mt_val = JS_GetPropertyStr(ctx, data.media, "mediaText");
        let mt_len: usize = 0;
        const mt_cstr = JS_ToCStringLen2(ctx, &mt_len, mt_val, 0);
        if (mt_cstr != null) {
            const mt_s = unsafe { mt_cstr.?[0..mt_len] };
            if (mt_s.len > 0) {
                buf.appendSlice(alloc, " ") catch {};
                buf.appendSlice(alloc, mt_s) catch {};
            }
            JS_FreeCString(ctx, mt_cstr);
        }
        JS_FreeValue(ctx, mt_val);
        buf.appendSlice(alloc, ";") catch {};
        return jsNewString(ctx, buf.items);
    }
    if (data.rule_type == CSS_NAMESPACE_RULE) {
        buf.appendSlice(alloc, "@namespace ") catch {};
        if (p := data.prefix) {
            if (p.len > 0) {
                buf.appendSlice(alloc, p) catch {};
                buf.appendSlice(alloc, " ") catch {};
            }
        }
        buf.appendSlice(alloc, "url(\"") catch {};
        buf.appendSlice(alloc, getOptSliceOrEmpty(data.namespace_uri)) catch {};
        buf.appendSlice(alloc, "\");") catch {};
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

    if (std.ascii.startsWithIgnoreCase(trimmed, "@media")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @media rule.", "SyntaxError");
        };
        const cond = trimAscii(trimmed[6..open_brace]);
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
        }
        return rule;
    }

    if (std.ascii.startsWithIgnoreCase(trimmed, "@supports")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @supports rule.", "SyntaxError");
        };
        const cond = trimAscii(trimmed[9..open_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_supports_rule_class_id, CSS_SUPPORTS_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_supports_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            setOptSlice(&rdata.condition_text, cond);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        }
        return rule;
    }

    if (std.ascii.startsWithIgnoreCase(trimmed, "@keyframes")) {
        const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
            return webidlThrowDOMException(ctx, "Invalid @keyframes rule.", "SyntaxError");
        };
        const kf_name = trimAscii(trimmed[10..open_brace]);
        const rule = createCSSRuleInstance(ctx, g_css_keyframes_rule_class_id, CSS_KEYFRAMES_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_keyframes_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.css_rules = createCSSRuleListInstance(ctx);
            setOptSlice(&rdata.name, kf_name);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        }
        return rule;
    }

    if (std.ascii.startsWithIgnoreCase(trimmed, "@font-face")) {
        const rule = createCSSRuleInstance(ctx, g_css_font_face_rule_class_id, CSS_FONT_FACE_RULE);
        if (jsIsException(rule)) return rule;
        if (p := JS_GetOpaque(rule, g_css_font_face_rule_class_id)) {
            let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
            rdata.parent_rule = JS_DupValue(ctx, parent_rule);
            rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
            rdata.on_mutate = JS_DupValue(ctx, on_mutate);
        }
        return rule;
    }

    const open_brace = std.mem.indexOfScalar(u8, trimmed, '{') orelse {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    };
    const close_brace = std.mem.lastIndexOfScalar(u8, trimmed, '}') orelse {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    };
    if (close_brace < open_brace) {
        return webidlThrowDOMException(ctx, "Failed to parse CSS rule.", "SyntaxError");
    }
    const sel = trimAscii(trimmed[0..open_brace]);
    if (sel.len == 0) {
        return webidlThrowDOMException(ctx, "Empty selector.", "SyntaxError");
    }
    const decl_text = trimAscii(trimmed[(open_brace + 1)..close_brace]);
    const rule = createCSSRuleInstance(ctx, g_css_style_rule_class_id, CSS_STYLE_RULE);
    if (jsIsException(rule)) return rule;
    if (p := JS_GetOpaque(rule, g_css_style_rule_class_id)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        rdata.parent_rule = JS_DupValue(ctx, parent_rule);
        rdata.parent_style_sheet = JS_DupValue(ctx, parent_sheet);
        rdata.css_rules = createCSSRuleListInstance(ctx);
        setOptSlice(&rdata.selector_text, sel);
        rdata.on_mutate = JS_DupValue(ctx, on_mutate);

        const make_decl = getGlobalHelperFn(ctx, "__capsurf_makeRuleStyleDeclaration");
        if (!jsIsUndefined(make_decl)) {
            defer JS_FreeValue(ctx, make_decl);
            let args: [4]JSValue = [
                jsNewString(ctx, decl_text),
                jsNull(),
                jsNull(),
                on_mutate,
            ];
            rdata.style = JS_Call(ctx, make_decl, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, args[0]);
        } else {
            const obj = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, obj, "cssText", jsNewString(ctx, decl_text));
            rdata.style = obj;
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

    rl.rules.insert(std.heap.c_allocator, uidx, rule) catch {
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
    const removed = rl.rules.orderedRemove(uidx);
    if (rp := getCSSRuleOpaque(removed)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(rp)) };
        JS_FreeValue(ctx, rdata.parent_rule);
        rdata.parent_rule = jsNull();
        JS_FreeValue(ctx, rdata.parent_style_sheet);
        rdata.parent_style_sheet = jsNull();
    }
    JS_FreeValue(ctx, removed);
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
    if (trimmed.len == 0) return jsUndefined();

    const canon_fn = getGlobalHelperFn(ctx, "__capsurf_canonicalizeSelector");
    if (!jsIsUndefined(canon_fn)) {
        defer JS_FreeValue(ctx, canon_fn);
        let args: [3]JSValue = [jsNewString(ctx, s), jsBool(false), jsBool(false)];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, canon_fn, jsUndefined(), 3, unsafe { @ptrCast(&args[0]) });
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
            let args: [4]JSValue = [jsNewString(ctx, decl_text), jsNewString(ctx, "keyframe"), jsNull(), data.on_mutate];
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
                const removed = rl.rules.orderedRemove(i);
                JS_FreeValue(ctx, removed);
                ruleNotifyMutate(ctx, data);
                return jsUndefined();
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
    const obj = createCSSRuleInstance(ctx, g_css_layer_block_rule_class_id, 0);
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
    const obj = createCSSRuleInstance(ctx, g_css_layer_statement_rule_class_id, 0);
    if (jsIsException(obj)) return obj;
    if (p := JS_GetOpaque(obj, g_css_layer_statement_rule_class_id)) {
        let data = unsafe { @as(*CSSRuleData, @ptrCast(p)) };
        data.name_list = JS_NewArray(ctx);
    }
    return obj;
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
// 4. StyleSheet & CSSStyleSheet
// ============================================================================

struct CSSStyleSheetData {
    owner_node: JSValue;
    owner_rule: JSValue;
    parent_style_sheet: JSValue;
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
}

fn freeCSSStyleSheetData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(p)) };
        JS_FreeValueRT(rt, data.owner_node);
        JS_FreeValueRT(rt, data.owner_rule);
        JS_FreeValueRT(rt, data.parent_style_sheet);
        JS_FreeValueRT(rt, data.media);
        JS_FreeValueRT(rt, data.rules_list);
        freeOptSliceAlloc(data.title);
        freeOptSliceAlloc(data.href);
        freeOptSliceAlloc(data.base_url);
        freeOptSliceAlloc(data.last_parsed_text);
        freeOptSliceAlloc(data.loaded_href);
        freeOptSliceAlloc(data.final_url);
        freeOptSliceAlloc(data.cascade_css_text);
        std.heap.c_allocator.destroy(data);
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
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    defer buf.deinit(alloc);
    if (rl := ruleListGetData(data.rules_list)) {
        let i: usize = 0;
        while (i < rl.rules.items.len) : (i += 1) {
            if (i > 0) buf.appendSlice(alloc, "\n") catch {};
            const ct = JS_GetPropertyStr(ctx, rl.rules.items[i], "cssText");
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, ct, 0);
            if (cstr != null) {
                buf.appendSlice(alloc, unsafe { cstr.?[0..len] }) catch {};
                JS_FreeCString(ctx, cstr);
            }
            JS_FreeValue(ctx, ct);
        }
    }
    setOptSlice(&data.cascade_css_text, buf.items);
    * = unsafe { JS_SetPropertyStr(ctx, sheet_val, "_cascadeCssText", jsNewString(ctx, buf.items)) };
    * = unsafe { JS_SetPropertyStr(ctx, sheet_val, "_hasCssomMutation", jsBool(true)) };

    if (sheetIsStyleElement(ctx, data.owner_node)) {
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
            const global = JS_GetGlobalObject(ctx);
            const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
            let targs: [1]JSValue = [jsNewString(ctx, buf.items)];
            const text_node = if (JS_IsFunction(ctx, text_ctor)) unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&targs[0])) } else jsNull();
            JS_FreeValue(ctx, targs[0]);
            JS_FreeValue(ctx, text_ctor);
            JS_FreeValue(ctx, global);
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

    const sync_fn = getGlobalHelperFn(ctx, "__capsurf_syncAdoptedAndInvalidate");
    if (!jsIsUndefined(sync_fn)) {
        defer JS_FreeValue(ctx, sync_fn);
        let doc_val = jsNull();
        if (!jsIsNull(data.owner_node) && !jsIsUndefined(data.owner_node)) {
            doc_val = JS_GetPropertyStr(ctx, data.owner_node, "ownerDocument");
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
    defer std.heap.c_allocator.free(stripped);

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
                    ruleListAppendRule(ctx, data.rules_list, rule);
                }
                JS_FreeValue(ctx, rule);
                JS_FreeValue(ctx, chunk);
            }
            sheetNotifyRemirror(ctx, sheet_val, data);
            return;
        }
        JS_FreeValue(ctx, chunks);
    } else {
        if (!jsIsUndefined(split_fn)) JS_FreeValue(ctx, split_fn);
        if (!jsIsUndefined(construct_fn)) JS_FreeValue(ctx, construct_fn);
    }

    // Native fallback: split top-level brace blocks
    let pos: usize = 0;
    let start: usize = 0;
    let depth: i32 = 0;
    while (pos < stripped.len) : (pos += 1) {
        const ch = stripped[pos];
        if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                const seg = trimAscii(stripped[start..(pos + 1)]);
                if (seg.len > 0) {
                    const seg_js = jsNewString(ctx, seg);
                    const rule = parseAndConstructRule(ctx, seg_js, sheet_val, jsNull(), jsUndefined());
                    JS_FreeValue(ctx, seg_js);
                    if (!jsIsException(rule) && !jsIsNull(rule) && !jsIsUndefined(rule)) {
                        ruleListAppendRule(ctx, data.rules_list, rule);
                    }
                    JS_FreeValue(ctx, rule);
                }
                start = pos + 1;
            }
        }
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
    const oc_prop = unsafe { JS_GetPropertyStr(ctx, sheet_val, "_originClean") };
    const has_oc_prop = !jsIsUndefined(oc_prop) && !jsIsNull(oc_prop);
    const oc_prop_val = if (has_oc_prop) jsToBool(ctx, oc_prop) else true;
    JS_FreeValue(ctx, oc_prop);
    if (has_oc_prop && !oc_prop_val) {
        clean = false;
    }

    if (sheetIsLinkElement(ctx, data.owner_node)) {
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
                if (!has_co || (has_oc_prop && !oc_prop_val)) {
                    clean = false;
                }
            }
        }
    }

    if (!clean) {
        data.origin_clean = false;
        * = unsafe { JS_SetPropertyStr(ctx, sheet_val, "_originClean", jsBool(false)) };
    } else if (!has_oc_prop) {
        * = unsafe { JS_SetPropertyStr(ctx, sheet_val, "_originClean", jsBool(true)) };
    }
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
    defer freeOptSliceAlloc(init_media);
    defer freeOptSliceAlloc(init_title);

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
        }
    }

    const alloc = std.heap.c_allocator;
    let data = alloc.create(CSSStyleSheetData) catch {
        JS_FreeValue(ctx, init_owner);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = CSSStyleSheetData {
        owner_node: init_owner,
        owner_rule: jsNull(),
        parent_style_sheet: jsNull(),
        media: createMediaListInstance(ctx, getOptSliceOrEmpty(init_media), jsUndefined()),
        rules_list: createCSSRuleListInstance(ctx),
        title: if (t := init_title) dupSliceAlloc(t) else null,
        href: null,
        base_url: null,
        last_parsed_text: null,
        loaded_href: null,
        final_url: null,
        cascade_css_text: dupSliceAlloc(""),
        disabled: init_disabled,
        constructed: is_constructed,
        origin_clean: true,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_cascadeCssText", jsNewString(ctx, "")) };
    sheetRefreshOriginClean(ctx, obj, data);
    if (!data.constructed && sheetIsStyleElement(ctx, data.owner_node)) {
        const tc_val = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "textContent") };
        if (jsIsException(tc_val)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else if (tc_s := jsValToSliceAlloc(ctx, tc_val)) {
            defer std.heap.c_allocator.free(tc_s);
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
    if (!data.origin_clean) {
        return createCSSRuleListInstance(ctx);
    }
    if (!data.constructed && data.last_parsed_text == null && sheetIsStyleElement(ctx, data.owner_node)) {
        const tc_val = unsafe { JS_GetPropertyStr(ctx, data.owner_node, "textContent") };
        if (jsIsException(tc_val)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else if (tc_s := jsValToSliceAlloc(ctx, tc_val)) {
            defer std.heap.c_allocator.free(tc_s);
            sheetReparseText(ctx, this_val, data, tc_s);
        }
        JS_FreeValue(ctx, tc_val);
    } else if (!data.constructed && data.last_parsed_text == null && sheetIsLinkElement(ctx, data.owner_node)) {
        const pre_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_preloadedCssText") };
        let parsed_link = false;
        if (jsIsException(pre_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (pre_val.tag == JS_TAG_STRING) {
            if (pre_s := jsValToSliceAlloc(ctx, pre_val)) {
                defer freeSliceAlloc(pre_s);
                if (pre_s.len > 0) {
                    sheetReparseText(ctx, this_val, data, pre_s);
                    parsed_link = true;
                }
            }
        }
        JS_FreeValue(ctx, pre_val);
        if (!parsed_link) {
            const cas_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_cascadeCssText") };
            if (jsIsException(cas_val)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (cas_val.tag == JS_TAG_STRING) {
                if (cas_s := jsValToSliceAlloc(ctx, cas_val)) {
                    defer freeSliceAlloc(cas_s);
                    if (cas_s.len > 0) {
                        sheetReparseText(ctx, this_val, data, cas_s);
                    }
                }
            }
            JS_FreeValue(ctx, cas_val);
        }
    }
    return JS_DupValue(ctx, data.rules_list);
}

@c fn qjs_css_style_sheet_insert_rule(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_css_style_sheet_class_id) orelse return jsException();
    let data = unsafe { @as(*CSSStyleSheetData, @ptrCast(ptr)) };
    sheetRefreshOriginClean(ctx, this_val, data);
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
    rl.rules.insert(std.heap.c_allocator, uidx, rule) catch {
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
    const removed = rl.rules.orderedRemove(uidx);
    if (rp := getCSSRuleOpaque(removed)) {
        let rdata = unsafe { @as(*CSSRuleData, @ptrCast(rp)) };
        JS_FreeValue(ctx, rdata.parent_rule);
        rdata.parent_rule = jsNull();
        JS_FreeValue(ctx, rdata.parent_style_sheet);
        rdata.parent_style_sheet = jsNull();
    }
    JS_FreeValue(ctx, removed);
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
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    defer buf.deinit(alloc);
    buf.appendSlice(alloc, sel) catch {};
    buf.appendSlice(alloc, " { ") catch {};
    buf.appendSlice(alloc, stl) catch {};
    buf.appendSlice(alloc, " }") catch {};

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
        const err_obj = webidlThrowDOMException(ctx, "Failed to execute 'replace' on 'CSSStyleSheet': This operation is not allowed on non-constructed stylesheets.", "NotAllowedError");
        * = err_obj;
        const g = JS_GetGlobalObject(ctx);
        const dom_exc = JS_GetPropertyStr(ctx, g, "DOMException");
        let e_args: [2]JSValue = [
            jsNewString(ctx, "Failed to execute 'replace' on 'CSSStyleSheet': This operation is not allowed on non-constructed stylesheets."),
            jsNewString(ctx, "NotAllowedError"),
        ];
        const exc_val = JS_Call(ctx, dom_exc, jsUndefined(), 2, unsafe { @ptrCast(&e_args[0]) });
        JS_FreeValue(ctx, e_args[0]);
        JS_FreeValue(ctx, e_args[1]);
        JS_FreeValue(ctx, dom_exc);
        JS_FreeValue(ctx, g);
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
    sheets: std.ArrayListUnmanaged(JSValue);
    source_fn: JSValue;
}

fn freeStyleSheetListData(rt: *JSRuntime, ptr: *!?) {
    if (p := ptr) {
        let data = unsafe { @as(*StyleSheetListData, @ptrCast(p)) };
        for (s of data.sheets.items) {
            JS_FreeValueRT(rt, s);
        }
        data.sheets.deinit(std.heap.c_allocator);
        JS_FreeValueRT(rt, data.source_fn);
        std.heap.c_allocator.destroy(data);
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
    let data = alloc.create(StyleSheetListData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    const src_fn = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    data.* = StyleSheetListData {
        sheets: .empty,
        source_fn: src_fn,
    };
    JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_cascadeCssText", jsNewString(ctx, "")) };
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
    if (cid_ptr.* == 0) * = JS_NewClassID(rt, cid_ptr);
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
    if (g_media_list_class_id == 0) * = JS_NewClassID(rt, &g_media_list_class_id);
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
    defineSymbolIterator(ctx, ml_proto, qjs_media_list_iterator);
    webidlDefineToStringTag(ctx, ml_proto, "MediaList");

    JS_SetClassProto(ctx, g_media_list_class_id, JS_DupValue(ctx, ml_proto));
    const ml_ctor = unsafe { JS_NewCFunction2(ctx, qjs_media_list_ctor, "MediaList", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ml_ctor, ml_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MediaList", ml_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ml_proto);

    // 2. CSSRuleList
    if (g_css_rule_list_class_id == 0) * = JS_NewClassID(rt, &g_css_rule_list_class_id);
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
    if (g_css_rule_class_id == 0) * = JS_NewClassID(rt, &g_css_rule_class_id);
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

    // 3.13 CSSLayerStatementRule (extends CSSRule)
    const lsr_proto = registerRuleSubclass(ctx, rt, global_obj, &g_css_layer_statement_rule_class_id, g_css_rule_class_id, cr_proto, "CSSLayerStatementRule", "CSSLayerStatementRule", qjs_css_layer_statement_rule_ctor, null);
    webidlDefineGetterSetter(ctx, lsr_proto, "nameList", qjs_css_layer_statement_rule_get_name_list, null);
    JS_FreeValue(ctx, lsr_proto);

    JS_FreeValue(ctx, cr_proto);

    // 4. StyleSheet
    if (g_style_sheet_class_id == 0) * = JS_NewClassID(rt, &g_style_sheet_class_id);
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
    if (g_css_style_sheet_class_id == 0) * = JS_NewClassID(rt, &g_css_style_sheet_class_id);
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
    webidlDefineToStringTag(ctx, css_ss_proto, "CSSStyleSheet");

    JS_SetClassProto(ctx, g_css_style_sheet_class_id, JS_DupValue(ctx, css_ss_proto));
    const css_ss_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_sheet_ctor, "CSSStyleSheet", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_ss_ctor, css_ss_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSStyleSheet", css_ss_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_ss_proto);
    JS_FreeValue(ctx, ss_proto);

    // 6. StyleSheetList
    if (g_style_sheet_list_class_id == 0) * = JS_NewClassID(rt, &g_style_sheet_list_class_id);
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
}

// ============================================================================
// Stylesheet Helpers (parseScopePrelude, splitStylesheetRules, resolveUrlsInCssText, detachStyleSheet, getOrCreateStyleSheet)
// ============================================================================

fn crTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n\x0c");
}

fn crStripCommentsAlloc(alloc: std.mem.Allocator, src: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < src.len) {
        if (i + 1 < src.len && src[i] == '/' && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < src.len && !(src[i] == '*' && src[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < src.len) i += 2 else i = src.len;
            continue;
        }
        * = out.append(alloc, src[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice(alloc) catch alloc.dupe(u8, "") catch unreachable;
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
        if (p == null) break :blk_r alloc.dupe(u8, "") catch unreachable;
        defer JS_FreeCString(ctx, p);
        break :blk_r alloc.dupe(u8, crTrim(unsafe { p.?[0..l] })) catch unreachable;
    } else alloc.dupe(u8, "") catch unreachable;
    defer alloc.free(raw);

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

@c fn qjs_cr_split_stylesheet_rules(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const src = if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) blk_s: {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        if (p == null) break :blk_s alloc.dupe(u8, "") catch unreachable;
        defer JS_FreeCString(ctx, p);
        break :blk_s alloc.dupe(u8, unsafe { p.?[0..l] }) catch unreachable;
    } else alloc.dupe(u8, "") catch unreachable;
    defer alloc.free(src);

    const text = crStripCommentsAlloc(alloc, src);
    defer alloc.free(text);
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
                const decl = crTrim(text[bo + 1 .. i]);
                const css_t = if (sel.len > 0)
                    (std.fmt.allocPrint(alloc, "{s} {{ {s} }}", .{ sel, decl }) catch alloc.dupe(u8, "") catch unreachable)
                else
                    (alloc.dupe(u8, crTrim(text[chunk_start .. i + 1])) catch unreachable);
                const item = JS_NewObject(ctx);
                * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, css_t)) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, sel)) };
                * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, decl)) };
                alloc.free(css_t);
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
        const decl = crTrim(text[bo + 1 ..]);
        const css_t = if (sel.len > 0)
            (std.fmt.allocPrint(alloc, "{s} {{ {s} }}", .{ sel, decl }) catch alloc.dupe(u8, "") catch unreachable)
        else
            (alloc.dupe(u8, crTrim(text[chunk_start..])) catch unreachable);
        const item = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, item, "cssText", jsNewString(ctx, css_t)) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "selectorText", jsNewString(ctx, sel)) };
        * = unsafe { JS_SetPropertyStr(ctx, item, "declText", jsNewString(ctx, decl)) };
        alloc.free(css_t);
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

    let out: std.ArrayListUnmanaged(u8) = .empty;
    defer out.deinit(alloc);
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
                    * = out.appendSlice(alloc, "url(\"\")") catch {};
                    i = close_at;
                    continue;
                }
                if (raw[0] == '#') {
                    * = out.appendSlice(alloc, "url(\"") catch {};
                    * = out.appendSlice(alloc, raw) catch {};
                    * = out.appendSlice(alloc, "\")") catch {};
                    i = close_at;
                    continue;
                }
                if ((raw.len >= 5 && std.ascii.eqlIgnoreCase(raw[0..5], "data:")) ||
                    (raw.len >= 5 && std.ascii.eqlIgnoreCase(raw[0..5], "blob:")) ||
                    (raw.len >= 6 && std.ascii.eqlIgnoreCase(raw[0..6], "about:")) ||
                    (raw.len >= 11 && std.ascii.eqlIgnoreCase(raw[0..11], "javascript:")))
                {
                    * = out.appendSlice(alloc, css_s[i..close_at]) catch {};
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
                            * = out.appendSlice(alloc, "url(") catch {};
                            * = out.append(alloc, qch) catch {};
                            * = out.appendSlice(alloc, unsafe { hp.?[0..hl] }) catch {};
                            * = out.append(alloc, qch) catch {};
                            * = out.append(alloc, ')') catch {};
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
        * = out.append(alloc, css_s[i]) catch {};
        i += 1;
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_cr_detach_stylesheet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const sh = unsafe { argv[0] };
    if (sh.tag == JS_TAG_OBJECT && !jsIsNull(sh)) {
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

@c fn qjs_cr_get_sheets_for_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const root = unsafe { func_data[0] };
    const sheets = JS_NewArray(ctx);
    if (root.tag != JS_TAG_OBJECT || jsIsNull(root)) return sheets;

    let elements = jsUndefined();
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

    let el_len: i32 = 0;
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
            const sh = unsafe { JS_GetPropertyStr(ctx, el, "sheet") };
            if (!jsIsUndefined(sh) && !jsIsNull(sh) && jsToBool(ctx, sh)) {
                * = unsafe { JS_SetPropertyUint32(ctx, sheets, out_idx, sh) };
                out_idx += 1;
            } else {
                JS_FreeValue(ctx, sh);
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
    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "syncAdoptedAndInvalidate") };
    if (JS_IsFunction(ctx, sync_fn)) {
        let sargs: [1]JSValue = [target];
        const sr = unsafe { JS_Call(ctx, sync_fn, g, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, sync_fn);
    return res;
}

fn crWrapAdoptedArray(ctx: *JSContext, g: JSValue, target: JSValue, arr: JSValue): JSValue {
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const arr_proto = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "prototype") };
    defer JS_FreeValue(ctx, arr_proto);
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
            unsafe { * = JS_DefinePropertyValueStr(ctx, arr, m, wfn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        }
        JS_FreeValue(ctx, orig_fn);
    }
    return arr;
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

    const nlen_v = unsafe { JS_GetPropertyStr(ctx, next, "length") };
    let nlen: i32 = 0;
    * = JS_ToInt32(ctx, &nlen, nlen_v);
    JS_FreeValue(ctx, nlen_v);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(if (nlen > 0) nlen else 0))) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, next, i);
        const is_inst = JS_GetOpaque(item, g_css_style_sheet_class_id) != null;
        JS_FreeValue(ctx, item);
        if (!is_inst) {
            JS_FreeValue(ctx, next);
            return webidlThrowTypeError(ctx, "Failed to set 'adoptedStyleSheets': Failed to convert value to 'CSSStyleSheet'.");
        }
    }

    const wrapped = crWrapAdoptedArray(ctx, g, this_val, next);
    const cache = crGetOrCreateWeakMap(ctx, g, "__capsurf_adoptedSheetsMap");
    const set_fn = unsafe { JS_GetPropertyStr(ctx, cache, "set") };
    let sargs: [2]JSValue = [this_val, wrapped];
    const sr = unsafe { JS_Call(ctx, set_fn, cache, 2, @ptrCast(&sargs[0])) };
    JS_FreeValue(ctx, sr);
    JS_FreeValue(ctx, set_fn);
    JS_FreeValue(ctx, cache);
    JS_FreeValue(ctx, wrapped);

    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "syncAdoptedAndInvalidate") };
    if (JS_IsFunction(ctx, sync_fn)) {
        let aargs: [1]JSValue = [this_val];
        const ar = unsafe { JS_Call(ctx, sync_fn, g, 1, @ptrCast(&aargs[0])) };
        if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ar);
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
