// src/js/impl/html_element_impl.cp
// Native CP implementation for CustomElementRegistry, ElementInternals, CustomStateSet, and HTMLDialogElement

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_DefinePropertyValue,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewPromiseCapability,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetException,
    JS_Throw,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsInt,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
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

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

pub let g_ce_realm_state_class_id: u32 = 0;
pub let g_custom_state_set_class_id: u32 = 0;
pub let g_element_internals_class_id: u32 = 0;
pub let g_custom_element_registry_class_id: u32 = 0;
pub let g_html_dialog_element_class_id: u32 = 0;

let g_empty_u8_arr: [0]u8 = [];
const ARIA_PROP_COUNT: usize = 43;

const ARIA_PROPS: [43]string = [
    "ariaAtomic", "ariaAutoComplete", "ariaBrailleLabel", "ariaBrailleRoleDescription",
    "ariaBusy", "ariaChecked", "ariaColCount", "ariaColIndex", "ariaColIndexText", "ariaColSpan",
    "ariaCurrent", "ariaDescription", "ariaDisabled", "ariaExpanded", "ariaHasPopup",
    "ariaHidden", "ariaInvalid", "ariaKeyShortcuts", "ariaLabel", "ariaLevel",
    "ariaLive", "ariaModal", "ariaMultiLine", "ariaMultiSelectable", "ariaOrientation",
    "ariaPlaceholder", "ariaPosInSet", "ariaPressed", "ariaReadOnly", "ariaRelevant",
    "ariaRequired", "ariaRoleDescription", "ariaRowCount", "ariaRowIndex", "ariaRowIndexText",
    "ariaRowSpan", "ariaSelected", "ariaSetSize", "ariaSort", "ariaValueMax",
    "ariaValueMin", "ariaValueNow", "ariaValueText",
];

struct CeRealmState {
    registry_map: JSValue;
    by_ctor_map: JSValue;
    observed_attrs_map: JSValue;
    callbacks_map: JSValue;
    upgrading_set: JSValue;
    queued_attr_changes: JSValue;
    when_defined_resolvers: JSValue;
    when_defined_promises: JSValue;
    upgraded_node_ids: JSValue;
    internals_map: JSValue;
    current_custom_elements: JSValue;
    dialog_return_values: JSValue;
    dialog_modal_map: JSValue;
}

struct CustomStateSetData {
    element: JSValue;
    set_obj: JSValue;
}

struct ElementInternalsData {
    element: JSValue;
    states: JSValue;
    role: JSValue;
    form_value: JSValue;
    form_state: JSValue;
    validity_flags: JSValue;
    validation_message: JSValue;
    aria_slots: [43]JSValue;
    form_associated: bool;
}

struct CustomElementRegistryData {
    reserved: u8;
}

// ============================================================================
// Small JS Call & String Helpers
// ============================================================================

fn jsCall0(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsCall1(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, fn_val, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsCall2(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, fn_val, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsCall4(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue, a3: JSValue): JSValue {
    let args: [4]JSValue = [a0, a1, a2, a3];
    return JS_Call(ctx, fn_val, this_val, 4, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance(ctx: *JSContext, name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return JS_NewObject(ctx);
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsToStringValue(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return jsNewString(ctx, s);
}

fn jsCollGet(ctx: *JSContext, coll: JSValue, key: JSValue): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, coll, "get") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall1(ctx, f, coll, key);
}

fn jsCollSet(ctx: *JSContext, coll: JSValue, key: JSValue, val: JSValue) {
    const f = unsafe { JS_GetPropertyStr(ctx, coll, "set") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const res = jsCall2(ctx, f, coll, key, val);
    JS_FreeValue(ctx, res);
}

fn jsCollHas(ctx: *JSContext, coll: JSValue, key: JSValue): bool {
    const f = unsafe { JS_GetPropertyStr(ctx, coll, "has") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    const res = jsCall1(ctx, f, coll, key);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn jsCollDelete(ctx: *JSContext, coll: JSValue, key: JSValue): bool {
    const f = unsafe { JS_GetPropertyStr(ctx, coll, "delete") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    const res = jsCall1(ctx, f, coll, key);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn jsSetAdd(ctx: *JSContext, set_obj: JSValue, val: JSValue) {
    const f = unsafe { JS_GetPropertyStr(ctx, set_obj, "add") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const res = jsCall1(ctx, f, set_obj, val);
    JS_FreeValue(ctx, res);
}

fn jsLowerAscii(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = alloc.alloc(u8, s.len) catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= 'A' && c <= 'Z') {
            out[i] = c + 32;
        } else {
            out[i] = c;
        }
    }
    return out;
}

fn getElementLocalLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let name_val = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    if (jsIsUndefined(name_val) || jsIsNull(name_val)) {
        JS_FreeValue(ctx, name_val);
        name_val = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    }
    defer JS_FreeValue(ctx, name_val);
    if (jsIsUndefined(name_val) || jsIsNull(name_val)) {
        return alloc.alloc(u8, 0) catch return null;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, name_val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return jsLowerAscii(alloc, s);
}

fn getElementAttrStr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): JSValue {
    const get_fn = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    const attr_js = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    defer JS_FreeValue(ctx, attr_js);
    return jsCall1(ctx, get_fn, el, attr_js);
}

fn getCustomIsValueJs(ctx: *JSContext, el: JSValue): JSValue {
    const iv = unsafe { JS_GetPropertyStr(ctx, el, "_isValue") };
    if (!jsIsUndefined(iv)) return iv;
    JS_FreeValue(ctx, iv);
    return getElementAttrStr(ctx, el, "is");
}

fn getPropIntOrNeg1(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return -1;
    let n: i32 = -1;
    if (JS_ToInt32(ctx, &n, v) < 0) return -1;
    return n;
}

fn isObjectOrFunction(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn isCtorProtoOfElement(ctx: *JSContext, ctor: JSValue, el: JSValue): bool {
    if (!isObjectOrFunction(ctor) || !isObjectOrFunction(el)) return false;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (!isObjectOrFunction(proto)) return false;
    const is_proto_fn = unsafe { JS_GetPropertyStr(ctx, proto, "isPrototypeOf") };
    defer JS_FreeValue(ctx, is_proto_fn);
    if (!JS_IsFunction(ctx, is_proto_fn)) return false;
    const res = jsCall1(ctx, is_proto_fn, proto, el);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

// ============================================================================
// Custom Element Name & HTML Tag Validation
// ============================================================================

fn isPCENChar(cp: u32): bool {
    if (cp == 0x2d || cp == 0x2e || cp == 0x5f || cp == 0xb7) return true;
    if (cp >= 0x30 && cp <= 0x39) return true;
    if (cp >= 0x61 && cp <= 0x7a) return true;
    if (cp >= 0xc0 && cp <= 0xd6) return true;
    if (cp >= 0xd8 && cp <= 0xf6) return true;
    if (cp >= 0xf8 && cp <= 0x37d) return true;
    if (cp >= 0x37f && cp <= 0x1fff) return true;
    if (cp == 0x200c || cp == 0x200d) return true;
    if (cp == 0x203f || cp == 0x2040) return true;
    if (cp >= 0x2070 && cp <= 0x218f) return true;
    if (cp >= 0x2c00 && cp <= 0x2fef) return true;
    if (cp >= 0x3001 && cp <= 0xd7ff) return true;
    if (cp >= 0xf900 && cp <= 0xfdcf) return true;
    if (cp >= 0xfdf0 && cp <= 0xfffd) return true;
    if (cp >= 0x10000 && cp <= 0xeffff) return true;
    return false;
}

fn isReservedCustomElementName(name: []const u8): bool {
    if (std.mem.eql(u8, name, "annotation-xml")) return true;
    if (std.mem.eql(u8, name, "color-profile")) return true;
    if (std.mem.eql(u8, name, "font-face")) return true;
    if (std.mem.eql(u8, name, "font-face-src")) return true;
    if (std.mem.eql(u8, name, "font-face-uri")) return true;
    if (std.mem.eql(u8, name, "font-face-format")) return true;
    if (std.mem.eql(u8, name, "font-face-name")) return true;
    if (std.mem.eql(u8, name, "missing-glyph")) return true;
    return false;
}

fn isKnownHtmlTag(name: []const u8): bool {
    const tags: [113]string = [
        "a", "abbr", "address", "area", "article", "aside", "audio",
        "b", "base", "bdi", "bdo", "blockquote", "body", "br", "button",
        "canvas", "caption", "cite", "code", "col", "colgroup",
        "data", "datalist", "dd", "del", "details", "dfn", "dialog", "div", "dl", "dt",
        "em", "embed",
        "fieldset", "figcaption", "figure", "footer", "form",
        "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hgroup", "hr", "html",
        "i", "iframe", "img", "input", "ins",
        "kbd",
        "label", "legend", "li", "link",
        "main", "map", "mark", "menu", "meta", "meter",
        "nav", "noscript",
        "object", "ol", "optgroup", "option", "output",
        "p", "param", "picture", "pre", "progress",
        "q",
        "rp", "rt", "ruby",
        "s", "samp", "script", "search", "section", "select", "slot", "small", "source",
        "span", "strong", "style", "sub", "summary", "sup",
        "table", "tbody", "td", "template", "textarea", "tfoot", "th", "thead", "time", "title", "tr", "track",
        "u", "ul",
        "var", "video",
        "wbr",
    ];
    let i: usize = 0;
    while (i < tags.len) : (i += 1) {
        if (std.mem.eql(u8, name, tags[i])) return true;
    }
    return false;
}

fn isValidCustomElementNameSlice(name: []const u8): bool {
    if (name.len == 0) return false;
    const first = name[0];
    if (first < 'a' || first > 'z') return false;
    if (std.mem.indexOfScalar(u8, name, '-') == null) return false;
    if (isReservedCustomElementName(name)) return false;
    let i: usize = 1;
    while (i < name.len) {
        const b0 = name[i];
        let cp: u32 = 0;
        let step: usize = 1;
        if (b0 < 0x80) {
            cp = @as(u32, b0);
            step = 1;
        } else if ((b0 & 0xe0) == 0xc0 && i + 1 < name.len) {
            cp = ((@as(u32, b0 & 0x1f)) << 6) | @as(u32, name[i + 1] & 0x3f);
            step = 2;
        } else if ((b0 & 0xf0) == 0xe0 && i + 2 < name.len) {
            cp = ((@as(u32, b0 & 0x0f)) << 12) | ((@as(u32, name[i + 1] & 0x3f)) << 6) | @as(u32, name[i + 2] & 0x3f);
            step = 3;
        } else if ((b0 & 0xf8) == 0xf0 && i + 3 < name.len) {
            cp = ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, name[i + 1] & 0x3f)) << 12) | ((@as(u32, name[i + 2] & 0x3f)) << 6) | @as(u32, name[i + 3] & 0x3f);
            step = 4;
        } else {
            return false;
        }
        if (!isPCENChar(cp)) return false;
        i += step;
    }
    return true;
}

// ============================================================================
// CeRealmState (Per-Realm Registry & WeakMaps)
// ============================================================================

@c fn qjs_ce_realm_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_ce_realm_state_class_id)) {
        const s = unsafe { @as(*CeRealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.registry_map, mark_func);
        JS_MarkValue(rt, s.by_ctor_map, mark_func);
        JS_MarkValue(rt, s.observed_attrs_map, mark_func);
        JS_MarkValue(rt, s.callbacks_map, mark_func);
        JS_MarkValue(rt, s.upgrading_set, mark_func);
        JS_MarkValue(rt, s.queued_attr_changes, mark_func);
        JS_MarkValue(rt, s.when_defined_resolvers, mark_func);
        JS_MarkValue(rt, s.when_defined_promises, mark_func);
        JS_MarkValue(rt, s.upgraded_node_ids, mark_func);
        JS_MarkValue(rt, s.internals_map, mark_func);
        JS_MarkValue(rt, s.current_custom_elements, mark_func);
        JS_MarkValue(rt, s.dialog_return_values, mark_func);
        JS_MarkValue(rt, s.dialog_modal_map, mark_func);
    }
}

@c fn qjs_ce_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_ce_realm_state_class_id)) {
        const s = unsafe { @as(*CeRealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.registry_map);
        JS_FreeValueRT(rt, s.by_ctor_map);
        JS_FreeValueRT(rt, s.observed_attrs_map);
        JS_FreeValueRT(rt, s.callbacks_map);
        JS_FreeValueRT(rt, s.upgrading_set);
        JS_FreeValueRT(rt, s.queued_attr_changes);
        JS_FreeValueRT(rt, s.when_defined_resolvers);
        JS_FreeValueRT(rt, s.when_defined_promises);
        JS_FreeValueRT(rt, s.upgraded_node_ids);
        JS_FreeValueRT(rt, s.internals_map);
        JS_FreeValueRT(rt, s.current_custom_elements);
        JS_FreeValueRT(rt, s.dialog_return_values);
        JS_FreeValueRT(rt, s.dialog_modal_map);
        std.heap.c_allocator.destroy(s);
    }
}

fn getCeRealmState(ctx: *JSContext): (*CeRealmState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ce_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (jsIsUndefined(holder) || jsIsNull(holder)) return null;
    if (ptr := JS_GetOpaque(holder, g_ce_realm_state_class_id)) {
        return unsafe { @as(*CeRealmState, @ptrCast(ptr)) };
    }
    return null;
}

// ============================================================================
// CustomStateSet
// ============================================================================

@c fn qjs_custom_state_set_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_custom_state_set_class_id)) {
        const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.element, mark_func);
        JS_MarkValue(rt, data.set_obj, mark_func);
    }
}

@c fn qjs_custom_state_set_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_custom_state_set_class_id)) {
        const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.element);
        JS_FreeValueRT(rt, data.set_obj);
        std.heap.c_allocator.destroy(data);
    }
}

fn createCustomStateSetInstance(ctx: *JSContext, element: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let data = alloc.create(CustomStateSetData) catch return jsException();
    data.* = CustomStateSetData{
        element: JS_DupValue(ctx, element),
        set_obj: jsNewGlobalInstance(ctx, "Set"),
    };
    const obj = JS_NewObjectClass(ctx, g_custom_state_set_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.element);
        JS_FreeValue(ctx, data.set_obj);
        alloc.destroy(data);
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_custom_state_set_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CustomStateSet': Please use the 'new' operator.");
    }
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const obj = createCustomStateSetInstance(ctx, el);
    if (jsIsException(obj)) return obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

@c fn qjs_custom_state_set_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    return unsafe { JS_GetPropertyStr(ctx, data.set_obj, "size") };
}

@c fn qjs_custom_state_set_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    return jsBool(jsCollHas(ctx, data.set_obj, s));
}

@c fn qjs_custom_state_set_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    jsSetAdd(ctx, data.set_obj, s);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_custom_state_set_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    return jsBool(jsCollDelete(ctx, data.set_obj, s));
}

@c fn qjs_custom_state_set_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const f = unsafe { JS_GetPropertyStr(ctx, data.set_obj, "clear") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const res = jsCall0(ctx, f, data.set_obj);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_custom_state_set_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const f = unsafe { JS_GetPropertyStr(ctx, data.set_obj, "forEach") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return jsCall2(ctx, f, data.set_obj, cb, this_arg);
}

fn customStateSetCallSetMethod0(ctx: *JSContext, this_val: JSValue, method: [*:0]const u8): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_state_set_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CustomStateSetData, @ptrCast(ptr.?)) };
    const f = unsafe { JS_GetPropertyStr(ctx, data.set_obj, method) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall0(ctx, f, data.set_obj);
}

@c fn qjs_custom_state_set_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return customStateSetCallSetMethod0(ctx, this_val, "keys");
}

@c fn qjs_custom_state_set_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return customStateSetCallSetMethod0(ctx, this_val, "values");
}

@c fn qjs_custom_state_set_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return customStateSetCallSetMethod0(ctx, this_val, "entries");
}

// ============================================================================
// ElementInternals
// ============================================================================

@c fn qjs_element_internals_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_element_internals_class_id)) {
        const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.element, mark_func);
        JS_MarkValue(rt, data.states, mark_func);
        JS_MarkValue(rt, data.role, mark_func);
        JS_MarkValue(rt, data.form_value, mark_func);
        JS_MarkValue(rt, data.form_state, mark_func);
        JS_MarkValue(rt, data.validity_flags, mark_func);
        JS_MarkValue(rt, data.validation_message, mark_func);
        let i: usize = 0;
        while (i < ARIA_PROP_COUNT) : (i += 1) {
            JS_MarkValue(rt, data.aria_slots[i], mark_func);
        }
    }
}

@c fn qjs_element_internals_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_element_internals_class_id)) {
        const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.element);
        JS_FreeValueRT(rt, data.states);
        JS_FreeValueRT(rt, data.role);
        JS_FreeValueRT(rt, data.form_value);
        JS_FreeValueRT(rt, data.form_state);
        JS_FreeValueRT(rt, data.validity_flags);
        JS_FreeValueRT(rt, data.validation_message);
        let i: usize = 0;
        while (i < ARIA_PROP_COUNT) : (i += 1) {
            JS_FreeValueRT(rt, data.aria_slots[i]);
        }
        std.heap.c_allocator.destroy(data);
    }
}

fn createElementInternalsInstance(ctx: *JSContext, element: JSValue, form_associated: bool): JSValue {
    const alloc = std.heap.c_allocator;
    let data = alloc.create(ElementInternalsData) catch return jsException();
    const states_obj = createCustomStateSetInstance(ctx, element);
    if (jsIsException(states_obj)) {
        alloc.destroy(data);
        return states_obj;
    }
    if (isObjectOrFunction(element)) {
        unsafe { * = JS_SetPropertyStr(ctx, element, "_customStates", JS_DupValue(ctx, states_obj)); }
    }
    data.* = ElementInternalsData{
        element: JS_DupValue(ctx, element),
        states: states_obj,
        role: jsNull(),
        form_value: jsNull(),
        form_state: jsNull(),
        validity_flags: jsUndefined(),
        validation_message: jsUndefined(),
        aria_slots: undefined,
        form_associated: form_associated,
    };
    let i: usize = 0;
    while (i < ARIA_PROP_COUNT) : (i += 1) {
        data.aria_slots[i] = jsUndefined();
    }
    const obj = JS_NewObjectClass(ctx, g_element_internals_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.element);
        JS_FreeValue(ctx, data.states);
        alloc.destroy(data);
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_element_internals_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ElementInternals': Please use the 'new' operator.");
    }
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const form_assoc = if (argc >= 2) JS_ToBool(ctx, unsafe { argv[1] }) > 0 else false;
    const obj = createElementInternalsInstance(ctx, el, form_assoc);
    if (jsIsException(obj)) return obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

fn assertFormAssociated(ctx: *JSContext, data: *const ElementInternalsData, method_name: []const u8): bool {
    if (!data.form_associated) {
        let buf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(
            buf[0..],
            "Failed to execute '{s}' on 'ElementInternals': The target element is not a form-associated custom element.",
            .{method_name},
        ) catch "Failed on 'ElementInternals': The target element is not a form-associated custom element.";
        * = webidlThrowDOMException(ctx, msg, "NotSupportedError");
        return false;
    }
    return true;
}

@c fn qjs_element_internals_get_shadow_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!isObjectOrFunction(data.element)) return jsNull();
    const sr = unsafe { JS_GetPropertyStr(ctx, data.element, "_shadowRoot") };
    if (jsIsUndefined(sr) || jsIsNull(sr)) {
        JS_FreeValue(ctx, sr);
        return jsNull();
    }
    const pre_def = unsafe { JS_GetPropertyStr(ctx, sr, "_preDefinition") };
    defer JS_FreeValue(ctx, pre_def);
    if (JS_ToBool(ctx, pre_def) > 0) {
        JS_FreeValue(ctx, sr);
        return jsNull();
    }
    return sr;
}

@c fn qjs_element_internals_get_states(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.states);
}

@c fn qjs_element_internals_get_role(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.role);
}

@c fn qjs_element_internals_set_role(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    JS_FreeValue(ctx, data.role);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        data.role = jsNull();
    } else {
        data.role = jsToStringValue(ctx, v);
    }
    return jsUndefined();
}

@c fn qjs_element_internals_aria_getter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    const idx: usize = @as(usize, @intCast(magic));
    if (idx >= ARIA_PROP_COUNT) return jsNull();
    const v = data.aria_slots[idx];
    if (jsIsUndefined(v)) return jsNull();
    return JS_DupValue(ctx, v);
}

@c fn qjs_element_internals_aria_setter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    const idx: usize = @as(usize, @intCast(magic));
    if (idx >= ARIA_PROP_COUNT) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    JS_FreeValue(ctx, data.aria_slots[idx]);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        data.aria_slots[idx] = jsNull();
    } else {
        data.aria_slots[idx] = jsToStringValue(ctx, v);
    }
    return jsUndefined();
}

@c fn qjs_element_internals_set_form_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "setFormValue")) return jsException();
    const value = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const state = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    JS_FreeValue(ctx, data.form_value);
    JS_FreeValue(ctx, data.form_state);
    if (jsIsUndefined(value)) {
        data.form_value = jsNull();
    } else {
        data.form_value = JS_DupValue(ctx, value);
    }
    if (jsIsUndefined(state)) {
        data.form_state = JS_DupValue(ctx, value);
    } else {
        data.form_state = JS_DupValue(ctx, state);
    }
    return jsUndefined();
}

@c fn qjs_element_internals_set_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "setValidity")) return jsException();
    const flags = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const message = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    JS_FreeValue(ctx, data.validity_flags);
    JS_FreeValue(ctx, data.validation_message);
    if (JS_ToBool(ctx, flags) > 0) {
        data.validity_flags = JS_DupValue(ctx, flags);
    } else {
        data.validity_flags = JS_NewObject(ctx);
    }
    if (JS_ToBool(ctx, message) > 0) {
        data.validation_message = jsToStringValue(ctx, message);
    } else {
        data.validation_message = jsNewString(ctx, "");
    }
    return jsUndefined();
}

fn internalsHasValidationMessage(ctx: *JSContext, data: *const ElementInternalsData): bool {
    if (jsIsUndefined(data.validation_message) || jsIsNull(data.validation_message)) return false;
    return JS_ToBool(ctx, data.validation_message) > 0;
}

@c fn qjs_element_internals_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "checkValidity")) return jsException();
    return jsBool(!internalsHasValidationMessage(ctx, data));
}

@c fn qjs_element_internals_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "reportValidity")) return jsException();
    return jsBool(!internalsHasValidationMessage(ctx, data));
}

@c fn qjs_element_internals_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "form")) return jsException();
    if (!isObjectOrFunction(data.element)) return jsNull();
    let cur = unsafe { JS_GetPropertyStr(ctx, data.element, "parentNode") };
    const alloc = std.heap.c_allocator;
    while (isObjectOrFunction(cur)) {
        const nt = getPropIntOrNeg1(ctx, cur, "nodeType");
        if (nt == 1) {
            if (local_s := getElementLocalLower(ctx, cur, alloc)) {
                const is_form = std.mem.eql(u8, local_s, "form");
                alloc.free(local_s);
                if (is_form) return cur;
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

@c fn qjs_element_internals_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "willValidate")) return jsException();
    return jsBool(true);
}

@c fn qjs_element_internals_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "validity")) return jsException();
    if (!jsIsUndefined(data.validity_flags) && !jsIsNull(data.validity_flags)) {
        return JS_DupValue(ctx, data.validity_flags);
    }
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "valid", jsBool(true), JS_PROP_C_W_E); }
    return obj;
}

@c fn qjs_element_internals_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "validationMessage")) return jsException();
    if (!jsIsUndefined(data.validation_message) && !jsIsNull(data.validation_message)) {
        return JS_DupValue(ctx, data.validation_message);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_element_internals_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "labels")) return jsException();
    return JS_NewArray(ctx);
}

// ============================================================================
// Custom Element Upgrade & Lifecycle Helpers
// ============================================================================

fn reportUpgradeError(ctx: *JSContext, err_val: JSValue, tag_name: []const u8) {
    * = tag_name;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const report_fn = unsafe { JS_GetPropertyStr(ctx, g, "reportError") };
    defer JS_FreeValue(ctx, report_fn);
    if (JS_IsFunction(ctx, report_fn)) {
        const res = jsCall1(ctx, report_fn, g, err_val);
        JS_FreeValue(ctx, res);
        return;
    }
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, win);
    if (isObjectOrFunction(win)) {
        const onerror = unsafe { JS_GetPropertyStr(ctx, win, "onerror") };
        defer JS_FreeValue(ctx, onerror);
        if (JS_IsFunction(ctx, onerror)) {
            const msg_v = unsafe { JS_GetPropertyStr(ctx, err_val, "message") };
            defer JS_FreeValue(ctx, msg_v);
            const msg_str = if (!jsIsUndefined(msg_v) && !jsIsNull(msg_v)) JS_DupValue(ctx, msg_v) else jsToStringValue(ctx, err_val);
            defer JS_FreeValue(ctx, msg_str);
            const empty_str = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_str);
            let args: [5]JSValue = [msg_str, empty_str, jsInt(0), jsInt(0), err_val];
            const res = JS_Call(ctx, onerror, win, 5, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, res);
            return;
        }
    }
}

fn removeFromJsArray(ctx: *JSContext, arr: JSValue, target: JSValue) {
    if (!isObjectOrFunction(arr)) return;
    const idx_fn = unsafe { JS_GetPropertyStr(ctx, arr, "indexOf") };
    defer JS_FreeValue(ctx, idx_fn);
    if (!JS_IsFunction(ctx, idx_fn)) return;
    const idx_val = jsCall1(ctx, idx_fn, arr, target);
    defer JS_FreeValue(ctx, idx_val);
    let idx: i32 = -1;
    if (JS_ToInt32(ctx, &idx, idx_val) < 0 || idx < 0) return;
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, arr, "splice") };
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, splice_fn)) {
        const res = jsCall2(ctx, splice_fn, arr, jsInt(idx), jsInt(1));
        JS_FreeValue(ctx, res);
    }
}

fn upgradeCustomElementInternal(ctx: *JSContext, element: JSValue, ctor: JSValue, options: JSValue) {
    if (!isObjectOrFunction(element) || !JS_IsFunction(ctx, ctor)) return;
    if (isCtorProtoOfElement(ctx, ctor, element)) return;

    const state = getCeRealmState(ctx) orelse return;
    const alloc = std.heap.c_allocator;

    // Determine tagName
    let tag_name_buf: []u8 = g_empty_u8_arr[0..0];
    let has_tag_buf = false;
    if (isObjectOrFunction(options)) {
        const tn_val = unsafe { JS_GetPropertyStr(ctx, options, "tagName") };
        if (!jsIsUndefined(tn_val) && !jsIsNull(tn_val)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, tn_val, 0);
            if (ptr != null) {
                const s = unsafe { ptr.?[0..len] };
                if (cp := alloc.alloc(u8, s.len) catch null) {
                    @memcpy(cp, s);
                    tag_name_buf = cp;
                    has_tag_buf = true;
                }
                JS_FreeCString(ctx, ptr);
            }
        }
        JS_FreeValue(ctx, tn_val);
    }
    if (!has_tag_buf) {
        if (local_s := getElementLocalLower(ctx, element, alloc)) {
            tag_name_buf = local_s;
            has_tag_buf = true;
        }
    }
    defer if (has_tag_buf) alloc.free(tag_name_buf);

    // 1. Snapshot initial attributes
    const initial_attrs = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, initial_attrs);
    const attrs = unsafe { JS_GetPropertyStr(ctx, element, "attributes") };
    if (isObjectOrFunction(attrs)) {
        const attr_len = getPropIntOrNeg1(ctx, attrs, "length");
        let out_idx: u32 = 0;
        let ai: i32 = 0;
        while (ai < attr_len) : (ai += 1) {
            const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
            if (isObjectOrFunction(a)) {
                const snap = JS_NewObject(ctx);
                let aname = unsafe { JS_GetPropertyStr(ctx, a, "name") };
                if (jsIsUndefined(aname) || jsIsNull(aname)) {
                    JS_FreeValue(ctx, aname);
                    aname = unsafe { JS_GetPropertyStr(ctx, a, "localName") };
                }
                if (jsIsUndefined(aname) || jsIsNull(aname)) {
                    JS_FreeValue(ctx, aname);
                    aname = jsNewString(ctx, "");
                }
                let aval = unsafe { JS_GetPropertyStr(ctx, a, "value") };
                if (jsIsUndefined(aval) || jsIsNull(aval)) {
                    JS_FreeValue(ctx, aval);
                    aval = jsNewString(ctx, "");
                }
                let ans = unsafe { JS_GetPropertyStr(ctx, a, "namespaceURI") };
                if (jsIsUndefined(ans)) {
                    JS_FreeValue(ctx, ans);
                    ans = jsNull();
                }
                unsafe {
                    * = JS_SetPropertyStr(ctx, snap, "name", aname);
                    * = JS_SetPropertyStr(ctx, snap, "value", aval);
                    * = JS_SetPropertyStr(ctx, snap, "namespace", ans);
                }
                * = JS_SetPropertyUint32(ctx, initial_attrs, out_idx, snap);
                out_idx += 1;
            }
            JS_FreeValue(ctx, a);
        }
    }
    JS_FreeValue(ctx, attrs);

    // 2. Set prototype to custom element class
    const ctor_proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (isObjectOrFunction(ctor_proto)) {
        * = JS_SetPrototype(ctx, element, ctor_proto);
    }
    JS_FreeValue(ctx, ctor_proto);
    unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "precustomized")); }

    let nid = getPropIntOrNeg1(ctx, element, "_nid");
    if (nid <= 0) nid = getPropIntOrNeg1(ctx, element, "_id");
    if (nid > 0) {
        jsCollSet(ctx, state.upgraded_node_ids, jsInt(nid), ctor);
    }

    // 3. Instantiate via constructor
    jsSetAdd(ctx, state.upgrading_set, element);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const construction_stacks = unsafe { JS_GetPropertyStr(ctx, g, "_constructionStacks") };
    defer JS_FreeValue(ctx, construction_stacks);
    const upgrade_targets = unsafe { JS_GetPropertyStr(ctx, g, "_upgradeTargets") };
    defer JS_FreeValue(ctx, upgrade_targets);

    let stack = jsUndefined();
    if (isObjectOrFunction(construction_stacks)) {
        stack = jsCollGet(ctx, construction_stacks, ctor);
        if (!isObjectOrFunction(stack)) {
            JS_FreeValue(ctx, stack);
            stack = JS_NewArray(ctx);
            jsCollSet(ctx, construction_stacks, ctor, stack);
        }
        const push_fn = unsafe { JS_GetPropertyStr(ctx, stack, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            const pr = jsCall1(ctx, push_fn, stack, element);
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
    }

    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    if (isObjectOrFunction(html_el_ctor)) {
        unsafe { * = JS_SetPropertyStr(ctx, html_el_ctor, "_upgradeTarget", JS_DupValue(ctx, element)); }
    }
    JS_FreeValue(ctx, html_el_ctor);

    const prev_depth = getPropIntOrNeg1(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth");
    const cur_depth: i32 = if (prev_depth < 0) 0 else prev_depth;
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth", jsInt(cur_depth + 1)); }

    let dummy: [1]JSValue = [jsUndefined()];
    const ctor_res = JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    let constructed = true;
    if (jsIsException(ctor_res)) {
        constructed = false;
        const exc = JS_GetException(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "failed")); }
        reportUpgradeError(ctx, exc, tag_name_buf);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, ctor_res);
    }

    // Restore depth & cleanup construction stack
    const after_depth = getPropIntOrNeg1(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth");
    const restored_depth: i32 = if (after_depth > 1) after_depth - 1 else 0;
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth", jsInt(restored_depth)); }

    if (isObjectOrFunction(stack)) {
        removeFromJsArray(ctx, stack, element);
    }
    JS_FreeValue(ctx, stack);
    if (isObjectOrFunction(upgrade_targets)) {
        removeFromJsArray(ctx, upgrade_targets, element);
    }
    * = jsCollDelete(ctx, state.upgrading_set, element);

    if (!constructed) {
        * = jsCollDelete(ctx, state.queued_attr_changes, element);
        return;
    }

    unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "custom")); }
    const prev_epoch = getPropIntOrNeg1(ctx, g, "__capsurf_domMutationEpoch");
    const cur_epoch: i32 = if (prev_epoch < 0) 0 else prev_epoch;
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_domMutationEpoch", jsInt(cur_epoch + 1)); }

    // 4. Fire attributeChangedCallback for observed attributes
    const observed = jsCollGet(ctx, state.observed_attrs_map, ctor);
    defer JS_FreeValue(ctx, observed);
    let cb = unsafe { JS_GetPropertyStr(ctx, element, "attributeChangedCallback") };
    if (!JS_IsFunction(ctx, cb)) {
        JS_FreeValue(ctx, cb);
        cb = jsCollGet(ctx, state.callbacks_map, ctor);
    }
    defer JS_FreeValue(ctx, cb);

    if (isObjectOrFunction(observed) && JS_IsFunction(ctx, cb)) {
        const init_len = getPropIntOrNeg1(ctx, initial_attrs, "length");
        let ii: i32 = 0;
        while (ii < init_len) : (ii += 1) {
            const attr = JS_GetPropertyUint32(ctx, initial_attrs, @as(u32, @intCast(ii)));
            if (isObjectOrFunction(attr)) {
                const aname = unsafe { JS_GetPropertyStr(ctx, attr, "name") };
                if (jsCollHas(ctx, observed, aname)) {
                    const aval = unsafe { JS_GetPropertyStr(ctx, attr, "value") };
                    const ans = unsafe { JS_GetPropertyStr(ctx, attr, "namespace") };
                    const r = jsCall4(ctx, cb, element, aname, jsNull(), aval, ans);
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, aval);
                    JS_FreeValue(ctx, ans);
                }
                JS_FreeValue(ctx, aname);
            }
            JS_FreeValue(ctx, attr);
        }

        const queued = jsCollGet(ctx, state.queued_attr_changes, element);
        if (isObjectOrFunction(queued)) {
            const q_len = getPropIntOrNeg1(ctx, queued, "length");
            let qi: i32 = 0;
            while (qi < q_len) : (qi += 1) {
                const q_args = JS_GetPropertyUint32(ctx, queued, @as(u32, @intCast(qi)));
                if (isObjectOrFunction(q_args)) {
                    const a0 = JS_GetPropertyUint32(ctx, q_args, 0);
                    const a1 = JS_GetPropertyUint32(ctx, q_args, 1);
                    const a2 = JS_GetPropertyUint32(ctx, q_args, 2);
                    const a3 = JS_GetPropertyUint32(ctx, q_args, 3);
                    const r = jsCall4(ctx, cb, element, a0, a1, a2, a3);
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, a0);
                    JS_FreeValue(ctx, a1);
                    JS_FreeValue(ctx, a2);
                    JS_FreeValue(ctx, a3);
                }
                JS_FreeValue(ctx, q_args);
            }
        }
        JS_FreeValue(ctx, queued);
    }
    * = jsCollDelete(ctx, state.queued_attr_changes, element);

    // 5. Fire connectedCallback if requested and connected
    if (isObjectOrFunction(options)) {
        const fire_conn = unsafe { JS_GetPropertyStr(ctx, options, "fireConnectedCallback") };
        const should_fire = JS_ToBool(ctx, fire_conn) > 0;
        JS_FreeValue(ctx, fire_conn);
        if (should_fire) {
            const is_conn = unsafe { JS_GetPropertyStr(ctx, element, "isConnected") };
            const conn_bool = JS_ToBool(ctx, is_conn) > 0;
            JS_FreeValue(ctx, is_conn);
            if (conn_bool) {
                const conn_cb = unsafe { JS_GetPropertyStr(ctx, element, "connectedCallback") };
                if (JS_IsFunction(ctx, conn_cb)) {
                    const r = jsCall0(ctx, conn_cb, element);
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, conn_cb);
            }
        }
    }
}

// ============================================================================
// CustomElementRegistry
// ============================================================================

@c fn qjs_custom_element_registry_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    * = rt;
    * = val;
    * = mark_func;
}

@c fn qjs_custom_element_registry_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_custom_element_registry_class_id)) {
        const data = unsafe { @as(*CustomElementRegistryData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

fn createCustomElementRegistryInstance(ctx: *JSContext): JSValue {
    const alloc = std.heap.c_allocator;
    let data = alloc.create(CustomElementRegistryData) catch return jsException();
    data.* = CustomElementRegistryData{ reserved: 0 };
    const obj = JS_NewObjectClass(ctx, g_custom_element_registry_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_custom_element_registry_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CustomElementRegistry': Please use the 'new' operator.");
    }
    const obj = createCustomElementRegistryInstance(ctx);
    if (jsIsException(obj)) return obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

@c fn qjs_cer_define(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': 2 arguments required.");
    }
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;

    const name_arg = unsafe { argv[0] };
    let name_len: usize = 0;
    const name_ptr = JS_ToCStringLen2(ctx, &name_len, name_arg, 0);
    if (name_ptr == null) return jsException();
    defer JS_FreeCString(ctx, name_ptr);
    const tag_name = unsafe { name_ptr.?[0..name_len] };

    if (!isValidCustomElementNameSlice(tag_name)) {
        let buf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(
            buf[0..],
            "Failed to execute 'define' on 'CustomElementRegistry': '{s}' is not a valid custom element name.",
            .{tag_name},
        ) catch "Invalid custom element name.";
        return webidlThrowDOMException(ctx, msg, "SyntaxError");
    }

    const ctor = unsafe { argv[1] };
    if (!JS_IsFunction(ctx, ctor)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': parameter 2 is not of type 'Function'.");
    }

    const tag_name_js = jsNewString(ctx, tag_name);
    defer JS_FreeValue(ctx, tag_name_js);

    if (jsCollHas(ctx, state.registry_map, tag_name_js)) {
        let buf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(
            buf[0..],
            "Failed to execute 'define' on 'CustomElementRegistry': the name \"{s}\" has already been used with this registry",
            .{tag_name},
        ) catch "Custom element name already used.";
        return webidlThrowDOMException(ctx, msg, "NotSupportedError");
    }
    if (jsCollHas(ctx, state.by_ctor_map, ctor)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'define' on 'CustomElementRegistry': this constructor has already been used with this registry", "NotSupportedError");
    }

    let extends_tag_js = jsNull();
    let extends_tag_buf: []u8 = g_empty_u8_arr[0..0];
    let has_extends = false;
    defer if (has_extends) alloc.free(extends_tag_buf);

    if (argc >= 3) {
        const options = unsafe { argv[2] };
        if (!jsIsUndefined(options) && !jsIsNull(options)) {
            if (!isObjectOrFunction(options)) {
                JS_FreeValue(ctx, extends_tag_js);
                return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': parameter 3 ('options') is not an object.");
            }
            const ext_val = unsafe { JS_GetPropertyStr(ctx, options, "extends") };
            if (!jsIsUndefined(ext_val) && !jsIsNull(ext_val)) {
                let ext_len: usize = 0;
                const ext_ptr = JS_ToCStringLen2(ctx, &ext_len, ext_val, 0);
                if (ext_ptr == null) {
                    JS_FreeValue(ctx, ext_val);
                    JS_FreeValue(ctx, extends_tag_js);
                    return jsException();
                }
                const ext_slice = unsafe { ext_ptr.?[0..ext_len] };
                const ext_lower = jsLowerAscii(alloc, ext_slice) orelse {
                    JS_FreeCString(ctx, ext_ptr);
                    JS_FreeValue(ctx, ext_val);
                    JS_FreeValue(ctx, extends_tag_js);
                    return jsException();
                };
                if (std.mem.indexOfScalar(u8, ext_slice, '-') != null || !isKnownHtmlTag(ext_lower)) {
                    let buf: [256]u8 = undefined;
                    const msg = std.fmt.bufPrint(
                        buf[0..],
                        "Failed to execute 'define' on 'CustomElementRegistry': '{s}' is not a valid HTML element name for 'extends'.",
                        .{ext_slice},
                    ) catch "Invalid 'extends' tag.";
                    alloc.free(ext_lower);
                    JS_FreeCString(ctx, ext_ptr);
                    JS_FreeValue(ctx, ext_val);
                    JS_FreeValue(ctx, extends_tag_js);
                    return webidlThrowDOMException(ctx, msg, "NotSupportedError");
                }
                JS_FreeCString(ctx, ext_ptr);
                JS_FreeValue(ctx, extends_tag_js);
                extends_tag_js = jsNewString(ctx, ext_lower);
                extends_tag_buf = ext_lower;
                has_extends = true;
            }
            JS_FreeValue(ctx, ext_val);
        }
    }

    // disabledFeatures
    const disabled_features = jsNewGlobalInstance(ctx, "Set");
    const df_prop = unsafe { JS_GetPropertyStr(ctx, ctor, "disabledFeatures") };
    if (JS_IsArray(df_prop)) {
        const df_len = getPropIntOrNeg1(ctx, df_prop, "length");
        let di: i32 = 0;
        while (di < df_len) : (di += 1) {
            const item = JS_GetPropertyUint32(ctx, df_prop, @as(u32, @intCast(di)));
            const item_s = jsToStringValue(ctx, item);
            if (!jsIsException(item_s)) {
                jsSetAdd(ctx, disabled_features, item_s);
            }
            JS_FreeValue(ctx, item_s);
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, df_prop);

    const form_assoc_prop = unsafe { JS_GetPropertyStr(ctx, ctor, "formAssociated") };
    const form_associated = JS_ToBool(ctx, form_assoc_prop) > 0;
    JS_FreeValue(ctx, form_assoc_prop);

    // observedAttributes
    const observed_set = jsNewGlobalInstance(ctx, "Set");
    const attrs_key = jsNewString(ctx, "attributes");
    if (!jsCollHas(ctx, disabled_features, attrs_key)) {
        const obs_arr = unsafe { JS_GetPropertyStr(ctx, ctor, "observedAttributes") };
        if (isObjectOrFunction(obs_arr)) {
            if (JS_IsArray(obs_arr)) {
                const oa_len = getPropIntOrNeg1(ctx, obs_arr, "length");
                let oi: i32 = 0;
                while (oi < oa_len) : (oi += 1) {
                    const item = JS_GetPropertyUint32(ctx, obs_arr, @as(u32, @intCast(oi)));
                    const item_s = jsToStringValue(ctx, item);
                    if (!jsIsException(item_s)) {
                        jsSetAdd(ctx, observed_set, item_s);
                    }
                    JS_FreeValue(ctx, item_s);
                    JS_FreeValue(ctx, item);
                }
            } else {
                const g = JS_GetGlobalObject(ctx);
                const sym = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
                const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym, "iterator") };
                const iter_atom = JS_ValueToAtom(ctx, sym_iter);
                const iter_fn = JS_GetProperty(ctx, obs_arr, iter_atom);
                if (JS_IsFunction(ctx, iter_fn)) {
                    const iter = jsCall0(ctx, iter_fn, obs_arr);
                    if (isObjectOrFunction(iter)) {
                        const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
                        while (JS_IsFunction(ctx, next_fn)) {
                            const step = jsCall0(ctx, next_fn, iter);
                            if (!isObjectOrFunction(step)) {
                                JS_FreeValue(ctx, step);
                                break;
                            }
                            const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                            const is_done = JS_ToBool(ctx, done_v) > 0;
                            JS_FreeValue(ctx, done_v);
                            if (is_done) {
                                JS_FreeValue(ctx, step);
                                break;
                            }
                            const val_v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                            const val_s = jsToStringValue(ctx, val_v);
                            if (!jsIsException(val_s)) jsSetAdd(ctx, observed_set, val_s);
                            JS_FreeValue(ctx, val_s);
                            JS_FreeValue(ctx, val_v);
                            JS_FreeValue(ctx, step);
                        }
                        JS_FreeValue(ctx, next_fn);
                    }
                    JS_FreeValue(ctx, iter);
                }
                JS_FreeValue(ctx, iter_fn);
                JS_FreeAtom(ctx, iter_atom);
                JS_FreeValue(ctx, sym_iter);
                JS_FreeValue(ctx, sym);
                JS_FreeValue(ctx, g);
            }
        }
        JS_FreeValue(ctx, obs_arr);
    }
    JS_FreeValue(ctx, attrs_key);
    jsCollSet(ctx, state.observed_attrs_map, ctor, observed_set);
    JS_FreeValue(ctx, observed_set);

    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (!isObjectOrFunction(proto)) {
        JS_FreeValue(ctx, proto);
        JS_FreeValue(ctx, disabled_features);
        JS_FreeValue(ctx, extends_tag_js);
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': constructor prototype is not an object.");
    }
    const attr_cb = unsafe { JS_GetPropertyStr(ctx, proto, "attributeChangedCallback") };
    if (JS_IsFunction(ctx, attr_cb)) {
        jsCollSet(ctx, state.callbacks_map, ctor, attr_cb);
    }
    JS_FreeValue(ctx, attr_cb);
    JS_FreeValue(ctx, proto);

    const def_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, def_obj, "name", JS_DupValue(ctx, tag_name_js));
        * = JS_SetPropertyStr(ctx, def_obj, "constructor", JS_DupValue(ctx, ctor));
        * = JS_SetPropertyStr(ctx, def_obj, "extendsTag", extends_tag_js);
        * = JS_SetPropertyStr(ctx, def_obj, "formAssociated", jsBool(form_associated));
        * = JS_SetPropertyStr(ctx, def_obj, "disabledFeatures", disabled_features);
    }
    jsCollSet(ctx, state.registry_map, tag_name_js, def_obj);
    jsCollSet(ctx, state.by_ctor_map, ctor, def_obj);
    JS_FreeValue(ctx, def_obj);

    // Upgrade existing matching elements in document
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (isObjectOrFunction(doc)) {
        const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
        if (JS_IsFunction(ctx, qsa)) {
            let sel_js = jsUndefined();
            if (has_extends) {
                let sel_buf: [512]u8 = undefined;
                const sel = std.fmt.bufPrint(sel_buf[0..], "{s}[is=\"{s}\"]", .{ extends_tag_buf, tag_name }) catch tag_name;
                sel_js = jsNewString(ctx, sel);
            } else {
                sel_js = JS_DupValue(ctx, tag_name_js);
            }
            const existing = jsCall1(ctx, qsa, doc, sel_js);
            JS_FreeValue(ctx, sel_js);
            if (isObjectOrFunction(existing)) {
                const up_opts = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, up_opts, "tagName", JS_DupValue(ctx, tag_name_js));
                    * = JS_SetPropertyStr(ctx, up_opts, "fireConnectedCallback", jsBool(true));
                }
                const ex_len = getPropIntOrNeg1(ctx, existing, "length");
                let ei: i32 = 0;
                while (ei < ex_len) : (ei += 1) {
                    const el = JS_GetPropertyUint32(ctx, existing, @as(u32, @intCast(ei)));
                    upgradeCustomElementInternal(ctx, el, ctor, up_opts);
                    JS_FreeValue(ctx, el);
                }
                JS_FreeValue(ctx, up_opts);
            }
            JS_FreeValue(ctx, existing);
        }
        JS_FreeValue(ctx, qsa);
    }
    JS_FreeValue(ctx, doc);

    // Resolve whenDefined promises
    const resolvers = jsCollGet(ctx, state.when_defined_resolvers, tag_name_js);
    if (isObjectOrFunction(resolvers)) {
        const r_len = getPropIntOrNeg1(ctx, resolvers, "length");
        let ri: i32 = 0;
        while (ri < r_len) : (ri += 1) {
            const r_fn = JS_GetPropertyUint32(ctx, resolvers, @as(u32, @intCast(ri)));
            if (JS_IsFunction(ctx, r_fn)) {
                const res = jsCall1(ctx, r_fn, jsUndefined(), ctor);
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, r_fn);
        }
        * = jsCollDelete(ctx, state.when_defined_resolvers, tag_name_js);
    }
    JS_FreeValue(ctx, resolvers);
    * = jsCollDelete(ctx, state.when_defined_promises, tag_name_js);

    return jsUndefined();
}

@c fn qjs_cer_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    const def = jsCollGet(ctx, state.registry_map, s);
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsUndefined();
    return unsafe { JS_GetPropertyStr(ctx, def, "constructor") };
}

@c fn qjs_cer_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    const ctor = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, ctor)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getName' on 'CustomElementRegistry': parameter 1 is not of type 'CustomElementConstructor'.");
    }
    const state = getCeRealmState(ctx) orelse return jsNull();
    const def = jsCollGet(ctx, state.by_ctor_map, ctor);
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsNull();
    return unsafe { JS_GetPropertyStr(ctx, def, "name") };
}

@c fn qjs_cer_when_defined(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();

    let name_len: usize = 0;
    const name_ptr = JS_ToCStringLen2(ctx, &name_len, arg0, 0);
    if (name_ptr == null) return jsException();
    defer JS_FreeCString(ctx, name_ptr);
    const tag_name = unsafe { name_ptr.?[0..name_len] };
    const tag_name_js = jsNewString(ctx, tag_name);
    defer JS_FreeValue(ctx, tag_name_js);

    if (!isValidCustomElementNameSlice(tag_name)) {
        let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
        const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving[0]) });
        let buf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(
            buf[0..],
            "Failed to execute 'whenDefined' on 'CustomElementRegistry': '{s}' is not a valid custom element name.",
            .{tag_name},
        ) catch "Invalid custom element name.";
        const err_val = webidlThrowDOMException(ctx, msg, "SyntaxError");
        * = err_val;
        const g = JS_GetGlobalObject(ctx);
        const dom_exc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
        let exc_obj = jsUndefined();
        if (JS_IsFunction(ctx, dom_exc_ctor)) {
            const msg_js = jsNewString(ctx, msg);
            const syn_js = jsNewString(ctx, "SyntaxError");
            let cargs: [2]JSValue = [msg_js, syn_js];
            exc_obj = JS_CallConstructor(ctx, dom_exc_ctor, 2, unsafe { @ptrCast(&cargs[0]) });
            JS_FreeValue(ctx, msg_js);
            JS_FreeValue(ctx, syn_js);
        }
        JS_FreeValue(ctx, dom_exc_ctor);
        JS_FreeValue(ctx, g);
        const r = jsCall1(ctx, resolving[1], jsUndefined(), exc_obj);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, exc_obj);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        return promise;
    }

    if (jsCollHas(ctx, state.registry_map, tag_name_js)) {
        let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
        const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving[0]) });
        const def = jsCollGet(ctx, state.registry_map, tag_name_js);
        const ctor = if (isObjectOrFunction(def)) unsafe { JS_GetPropertyStr(ctx, def, "constructor") } else jsUndefined();
        const r = jsCall1(ctx, resolving[0], jsUndefined(), ctor);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, def);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        return promise;
    }

    if (jsCollHas(ctx, state.when_defined_promises, tag_name_js)) {
        return jsCollGet(ctx, state.when_defined_promises, tag_name_js);
    }

    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving[0]) });
    let list = jsCollGet(ctx, state.when_defined_resolvers, tag_name_js);
    if (!isObjectOrFunction(list)) {
        JS_FreeValue(ctx, list);
        list = JS_NewArray(ctx);
        jsCollSet(ctx, state.when_defined_resolvers, tag_name_js, list);
    }
    const push_fn = unsafe { JS_GetPropertyStr(ctx, list, "push") };
    if (JS_IsFunction(ctx, push_fn)) {
        const pr = jsCall1(ctx, push_fn, list, resolving[0]);
        JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    JS_FreeValue(ctx, list);
    JS_FreeValue(ctx, resolving[0]);
    jsCollSet(ctx, state.when_defined_promises, tag_name_js, promise);
    return promise;
}

fn upgradeVisitSubtree(ctx: *JSContext, state: *CeRealmState, node: JSValue) {
    if (!isObjectOrFunction(node)) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropIntOrNeg1(ctx, node, "nodeType");
    if (nt == 1) {
        let ns_val = unsafe { JS_GetPropertyStr(ctx, node, "_namespaceURI") };
        if (jsIsUndefined(ns_val)) {
            JS_FreeValue(ctx, ns_val);
            ns_val = unsafe { JS_GetPropertyStr(ctx, node, "namespaceURI") };
        }
        let is_xhtml = true;
        if (!jsIsUndefined(ns_val) && !jsIsNull(ns_val)) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, ns_val, 0);
            if (nptr != null) {
                is_xhtml = std.mem.eql(u8, unsafe { nptr.?[0..nlen] }, "http://www.w3.org/1999/xhtml");
                JS_FreeCString(ctx, nptr);
            }
        }
        JS_FreeValue(ctx, ns_val);

        if (is_xhtml) {
            if (local_s := getElementLocalLower(ctx, node, alloc)) {
                defer alloc.free(local_s);
                const local_js = jsNewString(ctx, local_s);
                defer JS_FreeValue(ctx, local_js);
                let def = jsCollGet(ctx, state.registry_map, local_js);
                if (isObjectOrFunction(def)) {
                    const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
                    const has_ext = !jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && JS_ToBool(ctx, ext_tag) > 0;
                    JS_FreeValue(ctx, ext_tag);
                    if (has_ext) {
                        JS_FreeValue(ctx, def);
                        def = jsNull();
                    }
                }
                if (!isObjectOrFunction(def)) {
                    const is_attr = getCustomIsValueJs(ctx, node);
                    if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr) && JS_ToBool(ctx, is_attr) > 0) {
                        const is_s = jsToStringValue(ctx, is_attr);
                        const ext_def = jsCollGet(ctx, state.registry_map, is_s);
                        if (isObjectOrFunction(ext_def)) {
                            const ext_tag = unsafe { JS_GetPropertyStr(ctx, ext_def, "extendsTag") };
                            let elen: usize = 0;
                            const eptr = JS_ToCStringLen2(ctx, &elen, ext_tag, 0);
                            if (eptr != null) {
                                if (std.mem.eql(u8, unsafe { eptr.?[0..elen] }, local_s)) {
                                    JS_FreeValue(ctx, def);
                                    def = JS_DupValue(ctx, ext_def);
                                }
                                JS_FreeCString(ctx, eptr);
                            }
                            JS_FreeValue(ctx, ext_tag);
                        }
                        JS_FreeValue(ctx, ext_def);
                        JS_FreeValue(ctx, is_s);
                    }
                    JS_FreeValue(ctx, is_attr);
                }
                if (isObjectOrFunction(def)) {
                    const ctor = unsafe { JS_GetPropertyStr(ctx, def, "constructor") };
                    const def_name = unsafe { JS_GetPropertyStr(ctx, def, "name") };
                    const is_conn = unsafe { JS_GetPropertyStr(ctx, node, "isConnected") };
                    const up_opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, up_opts, "tagName", def_name);
                        * = JS_SetPropertyStr(ctx, up_opts, "fireConnectedCallback", jsBool(JS_ToBool(ctx, is_conn) > 0));
                    }
                    upgradeCustomElementInternal(ctx, node, ctor, up_opts);
                    JS_FreeValue(ctx, up_opts);
                    JS_FreeValue(ctx, is_conn);
                    JS_FreeValue(ctx, ctor);
                }
                JS_FreeValue(ctx, def);
            }
        }
    }

    let kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (!isObjectOrFunction(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    }
    if (isObjectOrFunction(kids)) {
        const k_len = getPropIntOrNeg1(ctx, kids, "length");
        let ki: i32 = 0;
        while (ki < k_len) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            upgradeVisitSubtree(ctx, state, child);
            JS_FreeValue(ctx, child);
        }
    }
    JS_FreeValue(ctx, kids);
}

@c fn qjs_cer_upgrade(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFunction(root)) return jsUndefined();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    upgradeVisitSubtree(ctx, state, root);
    return jsUndefined();
}

// ============================================================================
// Global Helpers & attachInternals
// ============================================================================

@c fn qjs_helper_is_valid_ce_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return jsBool(false);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, arg0, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    return jsBool(isValidCustomElementNameSlice(unsafe { ptr.?[0..len] }));
}

@c fn qjs_helper_is_element_defined(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const el = unsafe { argv[0] };
    if (!isObjectOrFunction(el) || getPropIntOrNeg1(ctx, el, "nodeType") != 1) return jsBool(false);

    let ns_val = unsafe { JS_GetPropertyStr(ctx, el, "_namespaceURI") };
    if (jsIsUndefined(ns_val)) {
        JS_FreeValue(ctx, ns_val);
        ns_val = unsafe { JS_GetPropertyStr(ctx, el, "namespaceURI") };
    }
    if (!jsIsUndefined(ns_val) && !jsIsNull(ns_val) && JS_ToBool(ctx, ns_val) > 0) {
        let nlen: usize = 0;
        const nptr = JS_ToCStringLen2(ctx, &nlen, ns_val, 0);
        if (nptr != null) {
            const is_html = std.mem.eql(u8, unsafe { nptr.?[0..nlen] }, "http://www.w3.org/1999/xhtml");
            JS_FreeCString(ctx, nptr);
            if (!is_html) {
                JS_FreeValue(ctx, ns_val);
                return jsBool(true);
            }
        }
    }
    JS_FreeValue(ctx, ns_val);

    const ce_state = unsafe { JS_GetPropertyStr(ctx, el, "_customElementState") };
    if (!jsIsUndefined(ce_state) && !jsIsNull(ce_state)) {
        let slen: usize = 0;
        const sptr = JS_ToCStringLen2(ctx, &slen, ce_state, 0);
        if (sptr != null) {
            const s = unsafe { sptr.?[0..slen] };
            const is_custom = std.mem.eql(u8, s, "custom");
            const is_other = std.mem.eql(u8, s, "failed") || std.mem.eql(u8, s, "uncustomized") || std.mem.eql(u8, s, "precustomized");
            JS_FreeCString(ctx, sptr);
            if (is_custom) {
                JS_FreeValue(ctx, ce_state);
                return jsBool(true);
            }
            if (is_other) {
                JS_FreeValue(ctx, ce_state);
                return jsBool(false);
            }
        }
    }
    JS_FreeValue(ctx, ce_state);

    const state = getCeRealmState(ctx) orelse return jsBool(true);
    const alloc = std.heap.c_allocator;
    const local_s = getElementLocalLower(ctx, el, alloc) orelse return jsBool(false);
    defer alloc.free(local_s);

    const is_attr = getCustomIsValueJs(ctx, el);
    defer JS_FreeValue(ctx, is_attr);
    if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr)) {
        const is_s = jsToStringValue(ctx, is_attr);
        const def = jsCollGet(ctx, state.registry_map, is_s);
        JS_FreeValue(ctx, is_s);
        defer JS_FreeValue(ctx, def);
        if (!isObjectOrFunction(def)) return jsBool(false);
        const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
        defer JS_FreeValue(ctx, ext_tag);
        let elen: usize = 0;
        const eptr = JS_ToCStringLen2(ctx, &elen, ext_tag, 0);
        if (eptr == null) return jsBool(false);
        const eq = std.mem.eql(u8, unsafe { eptr.?[0..elen] }, local_s);
        JS_FreeCString(ctx, eptr);
        if (!eq) return jsBool(false);
        const ctor = unsafe { JS_GetPropertyStr(ctx, def, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        return jsBool(isCtorProtoOfElement(ctx, ctor, el));
    }

    if (isValidCustomElementNameSlice(local_s)) {
        const local_js = jsNewString(ctx, local_s);
        const def = jsCollGet(ctx, state.registry_map, local_js);
        JS_FreeValue(ctx, local_js);
        defer JS_FreeValue(ctx, def);
        if (!isObjectOrFunction(def)) return jsBool(false);
        const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
        const has_ext = !jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && JS_ToBool(ctx, ext_tag) > 0;
        JS_FreeValue(ctx, ext_tag);
        if (has_ext) return jsBool(false);
        const ctor = unsafe { JS_GetPropertyStr(ctx, def, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        return jsBool(isCtorProtoOfElement(ctx, ctor, el));
    }
    return jsBool(true);
}

@c fn qjs_helper_upgrade_custom_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const el = unsafe { argv[0] };
    const ctor = unsafe { argv[1] };
    const opts = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    upgradeCustomElementInternal(ctx, el, ctor, opts);
    return jsUndefined();
}

@c fn qjs_helper_notify_attr_changed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const el = unsafe { argv[0] };
    if (!isObjectOrFunction(el)) return jsUndefined();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;
    const local_s = getElementLocalLower(ctx, el, alloc) orelse return jsUndefined();
    defer alloc.free(local_s);

    const local_js = jsNewString(ctx, local_s);
    defer JS_FreeValue(ctx, local_js);
    let def = jsCollGet(ctx, state.registry_map, local_js);
    let need_ext = !isObjectOrFunction(def);
    if (!need_ext) {
        const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
        need_ext = !jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && JS_ToBool(ctx, ext_tag) > 0;
        JS_FreeValue(ctx, ext_tag);
    }
    if (need_ext) {
        const is_attr = getElementAttrStr(ctx, el, "is");
        if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr) && JS_ToBool(ctx, is_attr) > 0) {
            const is_s = jsToStringValue(ctx, is_attr);
            const ext_def = jsCollGet(ctx, state.registry_map, is_s);
            if (isObjectOrFunction(ext_def)) {
                const ext_tag = unsafe { JS_GetPropertyStr(ctx, ext_def, "extendsTag") };
                let elen: usize = 0;
                const eptr = JS_ToCStringLen2(ctx, &elen, ext_tag, 0);
                if (eptr != null) {
                    if (std.mem.eql(u8, unsafe { eptr.?[0..elen] }, local_s)) {
                        JS_FreeValue(ctx, def);
                        def = JS_DupValue(ctx, ext_def);
                    }
                    JS_FreeCString(ctx, eptr);
                }
                JS_FreeValue(ctx, ext_tag);
            }
            JS_FreeValue(ctx, ext_def);
            JS_FreeValue(ctx, is_s);
        }
        JS_FreeValue(ctx, is_attr);
    }
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsUndefined();

    const ctor = unsafe { JS_GetPropertyStr(ctx, def, "constructor") };
    defer JS_FreeValue(ctx, ctor);
    if (!isCtorProtoOfElement(ctx, ctor, el)) return jsUndefined();

    const observed = jsCollGet(ctx, state.observed_attrs_map, ctor);
    defer JS_FreeValue(ctx, observed);
    const name_arg = unsafe { argv[1] };
    if (!isObjectOrFunction(observed) || !jsCollHas(ctx, observed, name_arg)) return jsUndefined();

    let cb = unsafe { JS_GetPropertyStr(ctx, el, "attributeChangedCallback") };
    if (!JS_IsFunction(ctx, cb)) {
        JS_FreeValue(ctx, cb);
        cb = jsCollGet(ctx, state.callbacks_map, ctor);
    }
    defer JS_FreeValue(ctx, cb);
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();

    const old_v = unsafe { argv[2] };
    const new_v = unsafe { argv[3] };
    const ns_v = if (argc >= 5) unsafe { argv[4] } else jsNull();

    if (jsCollHas(ctx, state.upgrading_set, el)) {
        let queued = jsCollGet(ctx, state.queued_attr_changes, el);
        if (!isObjectOrFunction(queued)) {
            JS_FreeValue(ctx, queued);
            queued = JS_NewArray(ctx);
            jsCollSet(ctx, state.queued_attr_changes, el, queued);
        }
        const entry = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, entry, 0, JS_DupValue(ctx, name_arg));
        * = JS_SetPropertyUint32(ctx, entry, 1, JS_DupValue(ctx, old_v));
        * = JS_SetPropertyUint32(ctx, entry, 2, JS_DupValue(ctx, new_v));
        * = JS_SetPropertyUint32(ctx, entry, 3, JS_DupValue(ctx, ns_v));
        const push_fn = unsafe { JS_GetPropertyStr(ctx, queued, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            const pr = jsCall1(ctx, push_fn, queued, entry);
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
        JS_FreeValue(ctx, entry);
        JS_FreeValue(ctx, queued);
        return jsUndefined();
    }

    const r = jsCall4(ctx, cb, el, name_arg, old_v, new_v, ns_v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_helper_attach_internals(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val) || getPropIntOrNeg1(ctx, this_val, "nodeType") != 1) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const ctor = unsafe { JS_GetPropertyStr(ctx, this_val, "constructor") };
    defer JS_FreeValue(ctx, ctor);
    const def = jsCollGet(ctx, state.by_ctor_map, ctor);
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': The target element is not a custom element.", "NotSupportedError");
    }
    const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
    const has_ext = !jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && JS_ToBool(ctx, ext_tag) > 0;
    JS_FreeValue(ctx, ext_tag);
    if (has_ext) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': Cannot attach internals to customized built-in elements.", "NotSupportedError");
    }
    const df = unsafe { JS_GetPropertyStr(ctx, def, "disabledFeatures") };
    const internals_key = jsNewString(ctx, "internals");
    const is_disabled = isObjectOrFunction(df) && jsCollHas(ctx, df, internals_key);
    JS_FreeValue(ctx, internals_key);
    JS_FreeValue(ctx, df);
    if (is_disabled) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': ElementInternals are disabled for this custom element.", "NotSupportedError");
    }
    if (jsCollHas(ctx, state.internals_map, this_val)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': ElementInternals for the specified element was already attached.", "NotSupportedError");
    }
    const form_assoc_v = unsafe { JS_GetPropertyStr(ctx, def, "formAssociated") };
    const form_assoc = JS_ToBool(ctx, form_assoc_v) > 0;
    JS_FreeValue(ctx, form_assoc_v);
    const internals = createElementInternalsInstance(ctx, this_val, form_assoc);
    if (jsIsException(internals)) return internals;
    jsCollSet(ctx, state.internals_map, this_val, internals);
    return internals;
}

@c fn qjs_helper_has_disabled_feature(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const el = unsafe { argv[0] };
    const feature = unsafe { argv[1] };
    if (!isObjectOrFunction(el)) return jsBool(false);
    const state = getCeRealmState(ctx) orelse return jsBool(false);
    const ctor = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    let def = jsCollGet(ctx, state.by_ctor_map, ctor);
    JS_FreeValue(ctx, ctor);
    if (!isObjectOrFunction(def)) {
        const tag_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
        if (!jsIsUndefined(tag_v) && !jsIsNull(tag_v) && JS_ToBool(ctx, tag_v) > 0) {
            const alloc = std.heap.c_allocator;
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
            if (tptr != null) {
                if (lower := jsLowerAscii(alloc, unsafe { tptr.?[0..tlen] })) {
                    const lower_js = jsNewString(ctx, lower);
                    JS_FreeValue(ctx, def);
                    def = jsCollGet(ctx, state.registry_map, lower_js);
                    JS_FreeValue(ctx, lower_js);
                    alloc.free(lower);
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tag_v);
    }
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsBool(false);
    const df = unsafe { JS_GetPropertyStr(ctx, def, "disabledFeatures") };
    defer JS_FreeValue(ctx, df);
    return jsBool(isObjectOrFunction(df) && jsCollHas(ctx, df, feature));
}

@c fn qjs_helper_get_ce_def(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const state = getCeRealmState(ctx) orelse return jsNull();
    const def = jsCollGet(ctx, state.registry_map, unsafe { argv[0] });
    if (jsIsUndefined(def)) {
        JS_FreeValue(ctx, def);
        return jsNull();
    }
    return def;
}

@c fn qjs_helper_get_ce_by_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const state = getCeRealmState(ctx) orelse return jsNull();
    const def = jsCollGet(ctx, state.by_ctor_map, unsafe { argv[0] });
    if (jsIsUndefined(def)) {
        JS_FreeValue(ctx, def);
        return jsNull();
    }
    return def;
}

@c fn qjs_get_custom_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    return JS_DupValue(ctx, state.current_custom_elements);
}

@c fn qjs_set_custom_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const val = unsafe { argv[0] };
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "CustomElementRegistry") };
    defer JS_FreeValue(ctx, ctor);
    if (isObjectOrFunction(val) && JS_IsFunction(ctx, ctor) && JS_IsInstanceOf(ctx, val, ctor) > 0) {
        JS_FreeValue(ctx, state.current_custom_elements);
        state.current_custom_elements = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

// ============================================================================
// HTMLDialogElement & Dialog Helpers
// ============================================================================

@c fn qjs_html_dialog_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        const res = jsCall0(ctx, html_el, jsUndefined());
        if (!jsIsException(res) && !jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

fn callElSetAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8, val: [*:0]const u8) {
    const f = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const a_js = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    const v_js = unsafe { JS_NewStringLen(ctx, val, std.mem.len(val)) };
    const res = jsCall2(ctx, f, el, a_js, v_js);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, a_js);
    JS_FreeValue(ctx, v_js);
}

fn callElRemoveAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8) {
    const f = unsafe { JS_GetPropertyStr(ctx, el, "removeAttribute") };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const a_js = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    const res = jsCall1(ctx, f, el, a_js);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, a_js);
}

fn isDialogOpen(ctx: *JSContext, el: JSValue): bool {
    const open_v = unsafe { JS_GetPropertyStr(ctx, el, "open") };
    defer JS_FreeValue(ctx, open_v);
    if (jsIsException(open_v)) return false;
    return JS_ToBool(ctx, open_v) > 0;
}

@c fn qjs_dialog_close_microtask(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const dialog = unsafe { argv[0] };
    if (!isObjectOrFunction(dialog)) return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return jsUndefined();
    const type_js = jsNewString(ctx, "close");
    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    }
    let cargs: [2]JSValue = [type_js, init_obj];
    const ev = JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&cargs[0]) });
    JS_FreeValue(ctx, type_js);
    JS_FreeValue(ctx, init_obj);
    if (!jsIsException(ev)) {
        const disp = unsafe { JS_GetPropertyStr(ctx, dialog, "dispatchEvent") };
        if (JS_IsFunction(ctx, disp)) {
            const r = jsCall1(ctx, disp, dialog, ev);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, disp);
    }
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

@c fn qjs_dialog_show(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    if (isDialogOpen(ctx, this_val)) {
        const is_modal = jsCollGet(ctx, state.dialog_modal_map, this_val);
        const modal_true = JS_ToBool(ctx, is_modal) > 0;
        JS_FreeValue(ctx, is_modal);
        if (modal_true) {
            return webidlThrowDOMException(ctx, "The dialog is already open.", "InvalidStateError");
        }
        return jsUndefined();
    }
    jsCollSet(ctx, state.dialog_modal_map, this_val, jsBool(false));
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_isModalDialog", jsBool(false)); }
    callElSetAttr(ctx, this_val, "open", "");
    return jsUndefined();
}

@c fn qjs_dialog_show_modal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    if (isDialogOpen(ctx, this_val)) {
        const is_modal = jsCollGet(ctx, state.dialog_modal_map, this_val);
        const modal_true = JS_ToBool(ctx, is_modal) > 0;
        JS_FreeValue(ctx, is_modal);
        if (modal_true) return jsUndefined();
        return webidlThrowDOMException(ctx, "The dialog is already open.", "InvalidStateError");
    }
    const conn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn_v) > 0;
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) {
        return webidlThrowDOMException(ctx, "The element is not connected.", "InvalidStateError");
    }
    const pop_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverOpen") };
    const is_pop = JS_ToBool(ctx, pop_v) > 0;
    JS_FreeValue(ctx, pop_v);
    if (is_pop) {
        return webidlThrowDOMException(ctx, "The dialog is already open as a popover.", "InvalidStateError");
    }
    jsCollSet(ctx, state.dialog_modal_map, this_val, jsBool(true));
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_isModalDialog", jsBool(true)); }
    callElSetAttr(ctx, this_val, "open", "");
    return jsUndefined();
}

@c fn qjs_dialog_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!isDialogOpen(ctx, this_val)) return jsUndefined();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    if (argc >= 1) {
        const rv = unsafe { argv[0] };
        if (!jsIsUndefined(rv)) {
            const rv_s = jsToStringValue(ctx, rv);
            if (!jsIsException(rv_s)) {
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "returnValue", rv_s); }
            }
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_isModalDialog", jsBool(false)); }
    callElRemoveAttr(ctx, this_val, "open");
    * = jsCollDelete(ctx, state.dialog_modal_map, this_val);
    let job_args: [1]JSValue = [this_val];
    * = unsafe { JS_EnqueueJob(ctx, qjs_dialog_close_microtask, 1, @ptrCast(&job_args[0])) };
    return jsUndefined();
}

@c fn qjs_dialog_request_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!isDialogOpen(ctx, this_val)) return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    let dispatched = true;
    if (JS_IsFunction(ctx, ev_ctor)) {
        const type_js = jsNewString(ctx, "cancel");
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
        }
        let cargs: [2]JSValue = [type_js, init_obj];
        const cancel_ev = JS_CallConstructor(ctx, ev_ctor, 2, unsafe { @ptrCast(&cargs[0]) });
        JS_FreeValue(ctx, type_js);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(cancel_ev)) {
            const disp = unsafe { JS_GetPropertyStr(ctx, this_val, "dispatchEvent") };
            if (JS_IsFunction(ctx, disp)) {
                const res = jsCall1(ctx, disp, this_val, cancel_ev);
                dispatched = JS_ToBool(ctx, res) > 0;
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, disp);
        }
        JS_FreeValue(ctx, cancel_ev);
    }
    if (!dispatched) return jsUndefined();
    return qjs_dialog_close(ctx, this_val, argc, argv);
}

@c fn qjs_dialog_get_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return jsBool(false);
    const has_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "hasAttribute") };
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return jsBool(false);
    const open_s = jsNewString(ctx, "open");
    defer JS_FreeValue(ctx, open_s);
    const res = jsCall1(ctx, has_fn, this_val, open_s);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return jsBool(false);
    return jsBool(JS_ToBool(ctx, res) > 0);
}

@c fn qjs_dialog_set_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return jsUndefined();
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_ToBool(ctx, val) > 0) {
        callElSetAttr(ctx, this_val, "open", "");
    } else {
        callElRemoveAttr(ctx, this_val, "open");
        if (state := getCeRealmState(ctx)) {
            * = jsCollDelete(ctx, state.dialog_modal_map, this_val);
        }
    }
    return jsUndefined();
}

@c fn qjs_dialog_get_return_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return jsNewString(ctx, "");
    const state = getCeRealmState(ctx) orelse return jsNewString(ctx, "");
    const v = jsCollGet(ctx, state.dialog_return_values, this_val);
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_dialog_set_return_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return jsUndefined();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (!jsIsException(s)) {
        jsCollSet(ctx, state.dialog_return_values, this_val, s);
    }
    JS_FreeValue(ctx, s);
    return jsUndefined();
}

// ============================================================================
// Registration Entry Point
// ============================================================================

pub fn registerCustomElementAndDialogClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. CeRealmState hidden holder
    if (g_ce_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_ce_realm_state_class_id);
    }
    let state_class_def = JSClassDef {
        class_name: "__CapsurfCeRealmState",
        finalizer: qjs_ce_realm_state_finalizer,
        gc_mark: qjs_ce_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_ce_realm_state_class_id, &state_class_def);

    // 2. CustomStateSet
    if (g_custom_state_set_class_id == 0) {
        * = JS_NewClassID(rt, &g_custom_state_set_class_id);
    }
    let css_class_def = JSClassDef {
        class_name: "CustomStateSet",
        finalizer: qjs_custom_state_set_finalizer,
        gc_mark: qjs_custom_state_set_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_custom_state_set_class_id, &css_class_def);
    webidlRegisterDescriptor(g_custom_state_set_class_id, 0, "CustomStateSet");

    const css_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, css_proto, "size", qjs_custom_state_set_get_size, null);
    webidlDefineMethod(ctx, css_proto, "has", qjs_custom_state_set_has, 1);
    webidlDefineMethod(ctx, css_proto, "add", qjs_custom_state_set_add, 1);
    webidlDefineMethod(ctx, css_proto, "delete", qjs_custom_state_set_delete, 1);
    webidlDefineMethod(ctx, css_proto, "clear", qjs_custom_state_set_clear, 0);
    webidlDefineMethod(ctx, css_proto, "forEach", qjs_custom_state_set_for_each, 1);
    webidlDefineMethod(ctx, css_proto, "keys", qjs_custom_state_set_keys, 0);
    webidlDefineMethod(ctx, css_proto, "values", qjs_custom_state_set_values, 0);
    webidlDefineMethod(ctx, css_proto, "entries", qjs_custom_state_set_entries, 0);
    webidlDefineToStringTag(ctx, css_proto, "CustomStateSet");

    // [Symbol.iterator] = values
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Symbol") };
    if (!jsIsUndefined(sym_ctor)) {
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        if (!jsIsUndefined(sym_iter) && !jsIsException(sym_iter)) {
            const sym_atom = JS_ValueToAtom(ctx, sym_iter);
            const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_custom_state_set_values, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
            * = unsafe { JS_DefinePropertyValue(ctx, css_proto, sym_atom, iter_fn, JS_PROP_C_W_E) };
            JS_FreeAtom(ctx, sym_atom);
        }
        JS_FreeValue(ctx, sym_iter);
    }
    JS_FreeValue(ctx, sym_ctor);

    JS_SetClassProto(ctx, g_custom_state_set_class_id, JS_DupValue(ctx, css_proto));
    const css_ctor = unsafe { JS_NewCFunction2(ctx, qjs_custom_state_set_ctor, "CustomStateSet", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_ctor, css_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CustomStateSet", css_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_proto);

    // 3. ElementInternals
    if (g_element_internals_class_id == 0) {
        * = JS_NewClassID(rt, &g_element_internals_class_id);
    }
    let ei_class_def = JSClassDef {
        class_name: "ElementInternals",
        finalizer: qjs_element_internals_finalizer,
        gc_mark: qjs_element_internals_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_element_internals_class_id, &ei_class_def);
    webidlRegisterDescriptor(g_element_internals_class_id, 0, "ElementInternals");

    const ei_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ei_proto, "shadowRoot", qjs_element_internals_get_shadow_root, null);
    webidlDefineGetterSetter(ctx, ei_proto, "states", qjs_element_internals_get_states, null);
    webidlDefineGetterSetter(ctx, ei_proto, "role", qjs_element_internals_get_role, qjs_element_internals_set_role);
    webidlDefineGetterSetter(ctx, ei_proto, "form", qjs_element_internals_get_form, null);
    webidlDefineGetterSetter(ctx, ei_proto, "willValidate", qjs_element_internals_get_will_validate, null);
    webidlDefineGetterSetter(ctx, ei_proto, "validity", qjs_element_internals_get_validity, null);
    webidlDefineGetterSetter(ctx, ei_proto, "validationMessage", qjs_element_internals_get_validation_message, null);
    webidlDefineGetterSetter(ctx, ei_proto, "labels", qjs_element_internals_get_labels, null);
    webidlDefineMethod(ctx, ei_proto, "setFormValue", qjs_element_internals_set_form_value, 1);
    webidlDefineMethod(ctx, ei_proto, "setValidity", qjs_element_internals_set_validity, 1);
    webidlDefineMethod(ctx, ei_proto, "checkValidity", qjs_element_internals_check_validity, 0);
    webidlDefineMethod(ctx, ei_proto, "reportValidity", qjs_element_internals_report_validity, 0);
    webidlDefineToStringTag(ctx, ei_proto, "ElementInternals");

    let dummy_fdata: [1]JSValue = [jsUndefined()];
    let ai: usize = 0;
    while (ai < ARIA_PROP_COUNT) : (ai += 1) {
        const prop_name = ARIA_PROPS[ai];
        const atom = unsafe { JS_NewAtom(ctx, @ptrCast(prop_name.ptr)) };
        const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_element_internals_aria_getter, @ptrCast(prop_name.ptr), 0, @as(i32, @intCast(ai)), 0, @ptrCast(&dummy_fdata[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_element_internals_aria_setter, @ptrCast(prop_name.ptr), 1, @as(i32, @intCast(ai)), 0, @ptrCast(&dummy_fdata[0])) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, ei_proto, atom, getter, setter, JS_PROP_CONFIGURABLE) };
        JS_FreeAtom(ctx, atom);
    }

    JS_SetClassProto(ctx, g_element_internals_class_id, JS_DupValue(ctx, ei_proto));
    const ei_ctor = unsafe { JS_NewCFunction2(ctx, qjs_element_internals_ctor, "ElementInternals", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ei_ctor, ei_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ElementInternals", ei_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ei_proto);

    // 4. CustomElementRegistry
    if (g_custom_element_registry_class_id == 0) {
        * = JS_NewClassID(rt, &g_custom_element_registry_class_id);
    }
    let cer_class_def = JSClassDef {
        class_name: "CustomElementRegistry",
        finalizer: qjs_custom_element_registry_finalizer,
        gc_mark: qjs_custom_element_registry_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_custom_element_registry_class_id, &cer_class_def);
    webidlRegisterDescriptor(g_custom_element_registry_class_id, 0, "CustomElementRegistry");

    const cer_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, cer_proto, "define", qjs_cer_define, 2);
    webidlDefineMethod(ctx, cer_proto, "get", qjs_cer_get, 1);
    webidlDefineMethod(ctx, cer_proto, "getName", qjs_cer_get_name, 1);
    webidlDefineMethod(ctx, cer_proto, "whenDefined", qjs_cer_when_defined, 1);
    webidlDefineMethod(ctx, cer_proto, "upgrade", qjs_cer_upgrade, 1);

    JS_SetClassProto(ctx, g_custom_element_registry_class_id, JS_DupValue(ctx, cer_proto));
    const cer_ctor = unsafe { JS_NewCFunction2(ctx, qjs_custom_element_registry_ctor, "CustomElementRegistry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cer_ctor, cer_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CustomElementRegistry", cer_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cer_proto);

    // 5. Initialize CeRealmState and attach to global_obj
    const alloc = std.heap.c_allocator;
    let realm_state = alloc.create(CeRealmState) catch return;
    const upgraded_nids = jsNewGlobalInstance(ctx, "Map");
    const cer_inst = createCustomElementRegistryInstance(ctx);
    realm_state.* = CeRealmState{
        registry_map: jsNewGlobalInstance(ctx, "Map"),
        by_ctor_map: jsNewGlobalInstance(ctx, "WeakMap"),
        observed_attrs_map: jsNewGlobalInstance(ctx, "WeakMap"),
        callbacks_map: jsNewGlobalInstance(ctx, "WeakMap"),
        upgrading_set: jsNewGlobalInstance(ctx, "WeakSet"),
        queued_attr_changes: jsNewGlobalInstance(ctx, "WeakMap"),
        when_defined_resolvers: jsNewGlobalInstance(ctx, "Map"),
        when_defined_promises: jsNewGlobalInstance(ctx, "Map"),
        upgraded_node_ids: upgraded_nids,
        internals_map: jsNewGlobalInstance(ctx, "WeakMap"),
        current_custom_elements: cer_inst,
        dialog_return_values: jsNewGlobalInstance(ctx, "WeakMap"),
        dialog_modal_map: jsNewGlobalInstance(ctx, "WeakMap"),
    };
    const state_holder = JS_NewObjectClass(ctx, g_ce_realm_state_class_id);
    if (!jsIsUndefined(state_holder) && !jsIsException(state_holder)) {
        * = unsafe { JS_SetOpaque(state_holder, @ptrCast(realm_state)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_ce_realm_state", state_holder, 0); }
    }

    // 6. Define globalThis.customElements and __capsurf_* helpers
    webidlDefineGetterSetter(ctx, global_obj, "customElements", qjs_get_custom_elements, qjs_set_custom_elements);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_upgradedCustomNodeIds", JS_DupValue(ctx, upgraded_nids), JS_PROP_C_W_E);
    }
    webidlDefineMethod(ctx, global_obj, "__capsurf_isElementDefined", qjs_helper_is_element_defined, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_isValidCustomElementName", qjs_helper_is_valid_ce_name, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_hasDisabledFeature", qjs_helper_has_disabled_feature, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_getCustomElementDefinition", qjs_helper_get_ce_def, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_getCustomElementByCtor", qjs_helper_get_ce_by_ctor, 1);
    webidlDefineMethod(ctx, global_obj, "notifyCustomElementAttributeChanged", qjs_helper_notify_attr_changed, 5);
    webidlDefineMethod(ctx, global_obj, "upgradeCustomElement", qjs_helper_upgrade_custom_element, 3);

    const attach_fn = unsafe { JS_NewCFunction2(ctx, qjs_helper_attach_internals, "attachInternals", 0, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_attachInternalsFn", JS_DupValue(ctx, attach_fn), JS_PROP_C_W_E); }

    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    if (!jsIsUndefined(html_el_ctor)) {
        const html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
        if (isObjectOrFunction(html_el_proto)) {
            const existing_ai = unsafe { JS_GetPropertyStr(ctx, html_el_proto, "attachInternals") };
            if (jsIsUndefined(existing_ai)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, html_el_proto, "attachInternals", JS_DupValue(ctx, attach_fn), JS_PROP_C_W_E); }
            }
            JS_FreeValue(ctx, existing_ai);
        }
        JS_FreeValue(ctx, html_el_proto);
    }
    JS_FreeValue(ctx, attach_fn);

    // 7. HTMLDialogElement & window.__capsurf_dialog* helpers
    if (g_html_dialog_element_class_id == 0) {
        * = JS_NewClassID(rt, &g_html_dialog_element_class_id);
    }
    let dlg_class_def = JSClassDef {
        class_name: "HTMLDialogElement",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_html_dialog_element_class_id, &dlg_class_def);

    const dlg_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(html_el_ctor)) {
        const html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
        if (isObjectOrFunction(html_el_proto)) {
            * = JS_SetPrototype(ctx, dlg_proto, html_el_proto);
        }
        JS_FreeValue(ctx, html_el_proto);
    } else {
        const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
        if (!jsIsUndefined(el_ctor)) {
            const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
            if (isObjectOrFunction(el_proto)) {
                * = JS_SetPrototype(ctx, dlg_proto, el_proto);
            }
            JS_FreeValue(ctx, el_proto);
        }
        JS_FreeValue(ctx, el_ctor);
    }
    JS_FreeValue(ctx, html_el_ctor);

    webidlDefineGetterSetter(ctx, dlg_proto, "open", qjs_dialog_get_open, qjs_dialog_set_open);
    webidlDefineGetterSetter(ctx, dlg_proto, "returnValue", qjs_dialog_get_return_value, qjs_dialog_set_return_value);
    webidlDefineMethod(ctx, dlg_proto, "show", qjs_dialog_show, 0);
    webidlDefineMethod(ctx, dlg_proto, "showModal", qjs_dialog_show_modal, 0);
    webidlDefineMethod(ctx, dlg_proto, "close", qjs_dialog_close, 1);
    webidlDefineMethod(ctx, dlg_proto, "requestClose", qjs_dialog_request_close, 1);

    JS_SetClassProto(ctx, g_html_dialog_element_class_id, JS_DupValue(ctx, dlg_proto));
    const dlg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_dialog_element_ctor, "HTMLDialogElement", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dlg_ctor, dlg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLDialogElement", dlg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dlg_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_dialogShow", qjs_dialog_show, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_dialogShowModal", qjs_dialog_show_modal, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_dialogClose", qjs_dialog_close, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_dialogRequestClose", qjs_dialog_request_close, 1);
}
