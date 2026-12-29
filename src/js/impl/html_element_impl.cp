// src/js/impl/html_element_impl.cp
// Native CP implementation for CustomElementRegistry, ElementInternals, CustomStateSet, and HTMLDialogElement

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSPropertyDescriptor,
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
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_FLOAT64,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    JS_ToFloat64,
    JS_ParseJSON,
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
    fn JS_IsConstructor(ctx: *JSContext, val: JSValue): i32;
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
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
pub let g_user_activation_class_id: u32 = 0;

pub fn getUserActivationClassId(): u32 {
    return g_user_activation_class_id;
}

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

const ARIA_ELEMENT_PROP_COUNT: usize = 8;

const ARIA_ELEMENT_PROPS: [8]string = [
    "ariaActiveDescendantElement",
    "ariaControlsElements",
    "ariaDescribedByElements",
    "ariaDetailsElements",
    "ariaErrorMessageElements",
    "ariaFlowToElements",
    "ariaLabelledByElements",
    "ariaOwnsElements",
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
    scoped_documents: JSValue;
    element_definition_is_running: bool;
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
    aria_element_slots: [8]JSValue;
    form_associated: bool;
}

struct CustomElementRegistryData {
    state_holder: JSValue;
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

// Heap helpers for QuickJS C-string copies and opaque GC-finalized element state objects.
fn heAlloc(alloc: std.mem.Allocator, n: usize): ([]u8)? {
    return unsafe { alloc.alloc(u8, n) } catch null;
}

fn heFree(alloc: std.mem.Allocator, s: []const u8) {
    unsafe { alloc.free(s); }
}

fn jsLowerAscii(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = heAlloc(alloc, s.len) orelse return null;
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
        return heAlloc(alloc, 0) orelse return null;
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
    if (jsIsException(v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return -1;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return -1;
    let n: i32 = -1;
    if (JS_ToInt32(ctx, &n, v) < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return -1;
    }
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
    // WHATWG HTML PR #7991:
    // - non-empty, starts with ASCII lowercase [a-z], contains '-', not reserved
    // - subsequent chars must be valid UTF-8 and must not be [A-Z] or [\0\t\n\f\r />]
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
        if (cp >= 'A' && cp <= 'Z') return false;
        if (cp == 0x00 || cp == 0x09 || cp == 0x0a || cp == 0x0c || cp == 0x0d || cp == 0x20 || cp == '/' || cp == '>') {
            return false;
        }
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
        JS_MarkValue(rt, s.scoped_documents, mark_func);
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
        JS_FreeValueRT(rt, s.scoped_documents);
        unsafe { std.heap.c_allocator.destroy(s); }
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

fn createCeRealmStateHolder(ctx: *JSContext, current_cer: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let realm_state = unsafe { alloc.create(CeRealmState) } catch return jsException();
    const upgraded_nids = jsNewGlobalInstance(ctx, "Map");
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
        current_custom_elements: current_cer,
        dialog_return_values: jsNewGlobalInstance(ctx, "WeakMap"),
        dialog_modal_map: jsNewGlobalInstance(ctx, "WeakMap"),
        scoped_documents: jsNewGlobalInstance(ctx, "Set"),
        element_definition_is_running: false,
    };
    const state_holder = JS_NewObjectClass(ctx, g_ce_realm_state_class_id);
    if (jsIsUndefined(state_holder) || jsIsException(state_holder)) {
        unsafe { alloc.destroy(realm_state); }
        return state_holder;
    }
    * = unsafe { JS_SetOpaque(state_holder, @ptrCast(realm_state)) };
    return state_holder;
}

fn getCerState(ctx: *JSContext, this_val: JSValue): (*CeRealmState)? {
    if (ptr := JS_GetOpaque(this_val, g_custom_element_registry_class_id)) {
        const data = unsafe { @as(*CustomElementRegistryData, @ptrCast(ptr)) };
        if (isObjectOrFunction(data.state_holder)) {
            if (sp := JS_GetOpaque(data.state_holder, g_ce_realm_state_class_id)) {
                return unsafe { @as(*CeRealmState, @ptrCast(sp)) };
            }
        }
    }
    return getCeRealmState(ctx);
}

fn getCerStateExact(ctx: *JSContext, reg: JSValue): (*CeRealmState)? {
    * = ctx;
    if (!isObjectOrFunction(reg)) return null;
    if (ptr := JS_GetOpaque(reg, g_custom_element_registry_class_id)) {
        const data = unsafe { @as(*CustomElementRegistryData, @ptrCast(ptr)) };
        if (isObjectOrFunction(data.state_holder)) {
            if (sp := JS_GetOpaque(data.state_holder, g_ce_realm_state_class_id)) {
                return unsafe { @as(*CeRealmState, @ptrCast(sp)) };
            }
        }
    }
    return null;
}

fn getOrCreateCtorToRegMap(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let map = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ce_ctor_to_state") };
    if (!isObjectOrFunction(map)) {
        JS_FreeValue(ctx, map);
        map = jsNewGlobalInstance(ctx, "WeakMap");
        if (isObjectOrFunction(map)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_ce_ctor_to_state", JS_DupValue(ctx, map)); }
        }
    }
    return map;
}

fn getCeStateByCtor(ctx: *JSContext, ctor: JSValue): (*CeRealmState)? {
    if (!isObjectOrFunction(ctor)) return null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const map = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ce_ctor_to_state") };
    defer JS_FreeValue(ctx, map);
    if (!isObjectOrFunction(map)) return null;
    const reg = jsCollGet(ctx, map, ctor);
    defer JS_FreeValue(ctx, reg);
    if (!isObjectOrFunction(reg)) return null;
    return getCerStateExact(ctx, reg);
}

fn getCeStateFromOwnerDoc(ctx: *JSContext, element: JSValue): (*CeRealmState)? {
    if (!isObjectOrFunction(element)) return null;
    const od = unsafe { JS_GetPropertyStr(ctx, element, "ownerDocument") };
    if (jsIsException(od)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return null;
    }
    defer JS_FreeValue(ctx, od);
    if (!isObjectOrFunction(od)) return null;
    const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
    if (jsIsException(dv)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return null;
    }
    defer JS_FreeValue(ctx, dv);
    if (!isObjectOrFunction(dv)) return null;
    const ce = unsafe { JS_GetPropertyStr(ctx, dv, "customElements") };
    if (jsIsException(ce)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return null;
    }
    defer JS_FreeValue(ctx, ce);
    return getCerStateExact(ctx, ce);
}

fn restoreDynamicMarkupInsertionDepth(ctx: *JSContext, g: JSValue, owner_doc: JSValue, has_owner_doc: bool) {
    if (has_owner_doc) {
        const d_after = getPropIntOrNeg1(ctx, owner_doc, "_throwOnDynamicMarkupInsertionDepth");
        const d_restored: i32 = if (d_after > 1) d_after - 1 else 0;
        unsafe { * = JS_SetPropertyStr(ctx, owner_doc, "_throwOnDynamicMarkupInsertionDepth", jsInt(d_restored)); }
    } else {
        const after_depth = getPropIntOrNeg1(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth");
        const restored_depth: i32 = if (after_depth > 1) after_depth - 1 else 0;
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth", jsInt(restored_depth)); }
    }
}

// Records a document associated with a scoped CustomElementRegistry in first-association order.
pub fn registerScopedRegistryDoc(ctx: *JSContext, registry_val: JSValue, doc: JSValue) {
    if (!isObjectOrFunction(registry_val) || !isObjectOrFunction(doc)) return;
    let is_scoped = false;
    const sc_flag = unsafe { JS_GetPropertyStr(ctx, registry_val, "_scoped") };
    if (jsIsException(sc_flag)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        is_scoped = JS_ToBool(ctx, sc_flag) > 0;
        JS_FreeValue(ctx, sc_flag);
    }
    if (!is_scoped) return;
    const state = getCerState(ctx, registry_val) orelse return;
    if (!isObjectOrFunction(state.scoped_documents)) return;
    jsSetAdd(ctx, state.scoped_documents, doc);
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
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn createCustomStateSetInstance(ctx: *JSContext, element: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(CustomStateSetData) } catch return jsException();
    data.* = CustomStateSetData{
        element: JS_DupValue(ctx, element),
        set_obj: jsNewGlobalInstance(ctx, "Set"),
    };
    const obj = JS_NewObjectClass(ctx, g_custom_state_set_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.element);
        JS_FreeValue(ctx, data.set_obj);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_custom_state_set_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_user_activation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_user_activation_get_has_been_active(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_user_activation_class_id) == null) return jsException();
    return jsBool(false);
}

@c fn qjs_user_activation_get_is_active(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_user_activation_class_id) == null) return jsException();
    return jsBool(false);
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
    const g = JS_GetGlobalObject(ctx);
    heBumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
    heBumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
    JS_FreeValue(ctx, g);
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
    const deleted = jsCollDelete(ctx, data.set_obj, s);
    if (deleted) {
        const g = JS_GetGlobalObject(ctx);
        heBumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
        heBumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
        JS_FreeValue(ctx, g);
    }
    return jsBool(deleted);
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
        const g = JS_GetGlobalObject(ctx);
        heBumpGlobalEpoch(ctx, g, "__capsurf_cssom_epoch");
        heBumpGlobalEpoch(ctx, g, "__capsurf_domMutationEpoch");
        JS_FreeValue(ctx, g);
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
        let j: usize = 0;
        while (j < ARIA_ELEMENT_PROP_COUNT) : (j += 1) {
            JS_MarkValue(rt, data.aria_element_slots[j], mark_func);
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
        let j: usize = 0;
        while (j < ARIA_ELEMENT_PROP_COUNT) : (j += 1) {
            JS_FreeValueRT(rt, data.aria_element_slots[j]);
        }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn createElementInternalsInstance(ctx: *JSContext, element: JSValue, form_associated: bool): JSValue {
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ElementInternalsData) } catch return jsException();
    const states_obj = createCustomStateSetInstance(ctx, element);
    if (jsIsException(states_obj)) {
        unsafe { alloc.destroy(data); }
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
        aria_element_slots: undefined,
        form_associated: form_associated,
    };
    let i: usize = 0;
    while (i < ARIA_PROP_COUNT) : (i += 1) {
        data.aria_slots[i] = jsUndefined();
    }
    let j: usize = 0;
    while (j < ARIA_ELEMENT_PROP_COUNT) : (j += 1) {
        data.aria_element_slots[j] = jsUndefined();
    }
    const obj = JS_NewObjectClass(ctx, g_element_internals_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, data.element);
        JS_FreeValue(ctx, data.states);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_element_internals_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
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

@c fn qjs_element_internals_aria_element_getter(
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
    if (idx >= ARIA_ELEMENT_PROP_COUNT) return jsNull();
    const v = data.aria_element_slots[idx];
    if (jsIsUndefined(v) || jsIsNull(v)) return jsNull();
    return JS_DupValue(ctx, v);
}

@c fn qjs_element_internals_aria_element_setter(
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
    if (idx >= ARIA_ELEMENT_PROP_COUNT) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    JS_FreeValue(ctx, data.aria_element_slots[idx]);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        data.aria_element_slots[idx] = jsNull();
    } else if (JS_IsArray(v)) {
        const copy = JS_NewArray(ctx);
        const len_val = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        let len: i32 = 0;
        if (!jsIsException(len_val)) {
            * = JS_ToInt32(ctx, &len, len_val);
        }
        JS_FreeValue(ctx, len_val);
        if (len < 0) len = 0;
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, v, @as(u32, @intCast(i)));
            * = JS_SetPropertyUint32(ctx, copy, @as(u32, @intCast(i)), elem);
        }
        data.aria_element_slots[idx] = copy;
    } else if (isObjectOrFunction(v)) {
        data.aria_element_slots[idx] = JS_DupValue(ctx, v);
    } else {
        data.aria_element_slots[idx] = jsNull();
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
    if (isObjectOrFunction(data.element)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, data.element, "_capsurf_form_value", JS_DupValue(ctx, data.form_value), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

const INTERNAL_VALIDITY_FLAGS: [10][]const u8 = [
    "valueMissing",
    "typeMismatch",
    "patternMismatch",
    "tooLong",
    "tooShort",
    "rangeUnderflow",
    "rangeOverflow",
    "stepMismatch",
    "badInput",
    "customError",
];

fn internalsHasAttr(ctx: *JSContext, el: JSValue, attr_name: [*:0]const u8): bool {
    if (!isObjectOrFunction(el)) return false;
    const ha = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, ha);
    if (!JS_IsFunction(ctx, ha)) return false;
    const k = jsNewString(ctx, std.mem.span(attr_name));
    defer JS_FreeValue(ctx, k);
    const rv = jsCall1(ctx, ha, el, k);
    if (jsIsException(rv)) {
        heClearExc(ctx);
        return false;
    }
    const ok = JS_ToBool(ctx, rv) > 0;
    JS_FreeValue(ctx, rv);
    return ok;
}

fn internalsIsFirstLegendChild(ctx: *JSContext, fieldset: JSValue, node: JSValue): bool {
    const alloc = std.heap.c_allocator;
    let ch = unsafe { JS_GetPropertyStr(ctx, fieldset, "firstElementChild") };
    while (isObjectOrFunction(ch)) {
        if (local_s := getElementLocalLower(ctx, ch, alloc)) {
            const is_leg = std.mem.eql(u8, local_s, "legend");
            heFree(alloc, local_s);
            if (is_leg) {
                const matched = heIsSameObj(ch, node);
                JS_FreeValue(ctx, ch);
                return matched;
            }
        }
        const nx = unsafe { JS_GetPropertyStr(ctx, ch, "nextElementSibling") };
        JS_FreeValue(ctx, ch);
        ch = nx;
    }
    JS_FreeValue(ctx, ch);
    return false;
}

fn internalsComputeWillValidate(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    if (internalsHasAttr(ctx, el, "disabled") || internalsHasAttr(ctx, el, "readonly")) return false;
    const alloc = std.heap.c_allocator;
    let prev = JS_DupValue(ctx, el);
    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    let depth: u32 = 0;
    while (isObjectOrFunction(cur) && depth < 256) : (depth += 1) {
        const nt = getPropIntOrNeg1(ctx, cur, "nodeType");
        if (nt == 1) {
            if (local_s := getElementLocalLower(ctx, cur, alloc)) {
                const is_dl = std.mem.eql(u8, local_s, "datalist");
                const is_fs = std.mem.eql(u8, local_s, "fieldset");
                heFree(alloc, local_s);
                if (is_dl) {
                    JS_FreeValue(ctx, cur);
                    JS_FreeValue(ctx, prev);
                    return false;
                }
                if (is_fs && internalsHasAttr(ctx, cur, "disabled")) {
                    if (!internalsIsFirstLegendChild(ctx, cur, prev)) {
                        JS_FreeValue(ctx, cur);
                        JS_FreeValue(ctx, prev);
                        return false;
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, prev);
        prev = cur;
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    JS_FreeValue(ctx, prev);
    return true;
}

fn internalsIsShadowIncludingDescendant(ctx: *JSContext, root: JSValue, candidate: JSValue): bool {
    if (!isObjectOrFunction(root) || !isObjectOrFunction(candidate)) return false;
    let cur = JS_DupValue(ctx, candidate);
    let depth: u32 = 0;
    while (isObjectOrFunction(cur) && depth < 256) : (depth += 1) {
        if (heIsSameObj(cur, root)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, cur, "host") };
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn internalsBuildNormalizedValidity(ctx: *JSContext, flags_obj: JSValue): JSValue {
    const obj = JS_NewObject(ctx);
    let any_invalid = false;
    let fi: usize = 0;
    while (fi < INTERNAL_VALIDITY_FLAGS.len) : (fi += 1) {
        const key = INTERNAL_VALIDITY_FLAGS[fi];
        let b = false;
        if (isObjectOrFunction(flags_obj)) {
            const fv = unsafe { JS_GetPropertyStr(ctx, flags_obj, @ptrCast(key.ptr)) };
            if (jsIsException(fv)) {
                heClearExc(ctx);
            } else {
                b = JS_ToBool(ctx, fv) > 0;
                JS_FreeValue(ctx, fv);
            }
        }
        if (b) any_invalid = true;
        unsafe { * = JS_DefinePropertyValueStr(ctx, obj, @ptrCast(key.ptr), jsBool(b), JS_PROP_C_W_E); }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "valid", jsBool(!any_invalid), JS_PROP_C_W_E); }
    return obj;
}

fn internalsIsValid(ctx: *JSContext, data: *const ElementInternalsData): bool {
    if (jsIsUndefined(data.validity_flags) || jsIsNull(data.validity_flags)) return true;
    const vv = unsafe { JS_GetPropertyStr(ctx, data.validity_flags, "valid") };
    if (jsIsException(vv)) {
        heClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, vv);
    if (jsIsUndefined(vv)) return true;
    return JS_ToBool(ctx, vv) > 0;
}

fn internalsDispatchInvalidEvent(ctx: *JSContext, el: JSValue) {
    if (!isObjectOrFunction(el)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const de_fn = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, de_fn);
    if (!JS_IsFunction(ctx, ev_ctor) || !JS_IsFunction(ctx, de_fn)) return;
    const ev_type = jsNewString(ctx, "invalid");
    const ev_init = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, ev_init, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, ev_init, "cancelable", jsBool(true));
    }
    let eargs: [2]JSValue = [ev_type, ev_init];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&eargs[0])) };
    JS_FreeValue(ctx, ev_type);
    JS_FreeValue(ctx, ev_init);
    if (jsIsException(ev)) {
        heClearExc(ctx);
        return;
    }
    const dr = jsCall1(ctx, de_fn, el, ev);
    if (jsIsException(dr)) heClearExc(ctx) else JS_FreeValue(ctx, dr);
    JS_FreeValue(ctx, ev);
}

@c fn qjs_element_internals_set_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "setValidity")) return jsException();
    const flags = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const message = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const anchor = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const norm_flags = internalsBuildNormalizedValidity(ctx, flags);
    const valid_v = unsafe { JS_GetPropertyStr(ctx, norm_flags, "valid") };
    const is_valid = JS_ToBool(ctx, valid_v) > 0;
    JS_FreeValue(ctx, valid_v);
    let has_msg = false;
    let msg_val = jsNewString(ctx, "");
    if (!jsIsUndefined(message) && !jsIsNull(message)) {
        JS_FreeValue(ctx, msg_val);
        msg_val = jsToStringValue(ctx, message);
        let mlen: usize = 0;
        const mptr = JS_ToCStringLen2(ctx, &mlen, msg_val, 0);
        if (mptr != null) {
            has_msg = mlen > 0;
            JS_FreeCString(ctx, mptr);
        }
    }
    if (!is_valid && !has_msg) {
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, norm_flags);
        return webidlThrowTypeError(ctx, "Failed to execute 'setValidity' on 'ElementInternals': The second argument should not be empty if one or more flags in the first argument are true.");
    }
    if (!jsIsUndefined(anchor) && !jsIsNull(anchor)) {
        let is_html_el = isObjectOrFunction(anchor) && getPropIntOrNeg1(ctx, anchor, "nodeType") == 1;
        if (is_html_el) {
            const ns_v = unsafe { JS_GetPropertyStr(ctx, anchor, "namespaceURI") };
            defer JS_FreeValue(ctx, ns_v);
            if (!jsIsUndefined(ns_v) && !jsIsNull(ns_v)) {
                let nslen: usize = 0;
                const nsptr = JS_ToCStringLen2(ctx, &nslen, ns_v, 0);
                if (nsptr != null) {
                    const nss = unsafe { nsptr.?[0..nslen] };
                    is_html_el = std.mem.eql(u8, nss, "http://www.w3.org/1999/xhtml");
                    JS_FreeCString(ctx, nsptr);
                }
            }
        }
        if (!is_html_el) {
            JS_FreeValue(ctx, msg_val);
            JS_FreeValue(ctx, norm_flags);
            return webidlThrowTypeError(ctx, "Failed to execute 'setValidity' on 'ElementInternals': Failed to read the 'anchor' argument: parameter 3 is not of type 'HTMLElement'.");
        }
        if (!internalsIsShadowIncludingDescendant(ctx, data.element, anchor)) {
            JS_FreeValue(ctx, msg_val);
            JS_FreeValue(ctx, norm_flags);
            return webidlThrowDOMException(ctx, "Failed to execute 'setValidity' on 'ElementInternals': The anchor element must be a shadow-including inclusive descendant of the target element.", "NotFoundError");
        }
    }
    if (isObjectOrFunction(data.validity_flags)) {
        // Update cached ValidityState object in-place so saved `const v = internals.validity` stays live.
        let ui: usize = 0;
        while (ui < INTERNAL_VALIDITY_FLAGS.len) : (ui += 1) {
            const key = INTERNAL_VALIDITY_FLAGS[ui];
            const nv = unsafe { JS_GetPropertyStr(ctx, norm_flags, @ptrCast(key.ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, data.validity_flags, @ptrCast(key.ptr), nv, JS_PROP_C_W_E); }
        }
        const nvv = unsafe { JS_GetPropertyStr(ctx, norm_flags, "valid") };
        unsafe { * = JS_DefinePropertyValueStr(ctx, data.validity_flags, "valid", nvv, JS_PROP_C_W_E); }
        JS_FreeValue(ctx, norm_flags);
    } else {
        JS_FreeValue(ctx, data.validity_flags);
        data.validity_flags = norm_flags;
    }
    JS_FreeValue(ctx, data.validation_message);
    if (is_valid) {
        JS_FreeValue(ctx, msg_val);
        data.validation_message = jsNewString(ctx, "");
    } else {
        data.validation_message = msg_val;
    }
    return jsUndefined();
}

@c fn qjs_element_internals_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "checkValidity")) return jsException();
    if (!internalsComputeWillValidate(ctx, data.element) || internalsIsValid(ctx, data)) {
        return jsBool(true);
    }
    internalsDispatchInvalidEvent(ctx, data.element);
    return jsBool(false);
}

@c fn qjs_element_internals_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "reportValidity")) return jsException();
    if (!internalsComputeWillValidate(ctx, data.element) || internalsIsValid(ctx, data)) {
        return jsBool(true);
    }
    internalsDispatchInvalidEvent(ctx, data.element);
    return jsBool(false);
}

fn heResolveFormOwner(ctx: *JSContext, el: JSValue): JSValue {
    if (!isObjectOrFunction(el)) return jsNull();
    const alloc = std.heap.c_allocator;
    const form_attr = heElGetAttr(ctx, el, "form");
    if (!jsIsNull(form_attr) && !jsIsUndefined(form_attr)) {
        defer JS_FreeValue(ctx, form_attr);
        let flen: usize = 0;
        const fptr = JS_ToCStringLen2(ctx, &flen, form_attr, 0);
        if (fptr != null) {
            const has_id = flen > 0;
            JS_FreeCString(ctx, fptr);
            if (has_id) {
                let root = jsNull();
                const grn = unsafe { JS_GetPropertyStr(ctx, el, "getRootNode") };
                if (JS_IsFunction(ctx, grn)) {
                    const rn = jsCall0(ctx, grn, el);
                    if (!jsIsException(rn) && isObjectOrFunction(rn)) {
                        root = rn;
                    } else {
                        if (jsIsException(rn)) heClearExc(ctx);
                        JS_FreeValue(ctx, rn);
                    }
                }
                JS_FreeValue(ctx, grn);
                if (!isObjectOrFunction(root)) {
                    JS_FreeValue(ctx, root);
                    root = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
                }
                defer JS_FreeValue(ctx, root);
                if (isObjectOrFunction(root)) {
                    const get_by_id = unsafe { JS_GetPropertyStr(ctx, root, "getElementById") };
                    defer JS_FreeValue(ctx, get_by_id);
                    if (JS_IsFunction(ctx, get_by_id)) {
                        const target = jsCall1(ctx, get_by_id, root, form_attr);
                        if (jsIsException(target)) {
                            heClearExc(ctx);
                            return jsNull();
                        }
                        if (isObjectOrFunction(target) && getPropIntOrNeg1(ctx, target, "nodeType") == 1) {
                            if (local_s := getElementLocalLower(ctx, target, alloc)) {
                                const is_form = std.mem.eql(u8, local_s, "form");
                                heFree(alloc, local_s);
                                if (is_form) return target;
                            }
                        }
                        JS_FreeValue(ctx, target);
                    }
                }
                return jsNull();
            }
        }
    } else {
        JS_FreeValue(ctx, form_attr);
    }
    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    while (isObjectOrFunction(cur)) {
        if (getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
            if (local_s := getElementLocalLower(ctx, cur, alloc)) {
                const is_form = std.mem.eql(u8, local_s, "form");
                heFree(alloc, local_s);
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

fn heIsActuallyDisabledFace(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    if (internalsHasAttr(ctx, el, "disabled")) return true;
    const alloc = std.heap.c_allocator;
    let prev = JS_DupValue(ctx, el);
    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    let depth: u32 = 0;
    while (isObjectOrFunction(cur) && depth < 256) : (depth += 1) {
        if (getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
            if (local_s := getElementLocalLower(ctx, cur, alloc)) {
                const is_fs = std.mem.eql(u8, local_s, "fieldset");
                heFree(alloc, local_s);
                if (is_fs && internalsHasAttr(ctx, cur, "disabled")) {
                    if (!internalsIsFirstLegendChild(ctx, cur, prev)) {
                        JS_FreeValue(ctx, cur);
                        JS_FreeValue(ctx, prev);
                        return true;
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, prev);
        prev = cur;
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    JS_FreeValue(ctx, prev);
    return false;
}

fn ceSyncFormAssociated(ctx: *JSContext, state: *CeRealmState, ctor: JSValue, el: JSValue) {
    const new_form = heResolveFormOwner(ctx, el);
    defer JS_FreeValue(ctx, new_form);
    const prev_form = unsafe { JS_GetPropertyStr(ctx, el, "_capsurf_lastFormOwner") };
    const had_prev = !jsIsUndefined(prev_form);
    const changed = if (!had_prev) !jsIsNull(new_form) else !heIsSameObj(prev_form, new_form);
    JS_FreeValue(ctx, prev_form);
    if (!changed) return;
    unsafe { * = JS_DefinePropertyValueStr(ctx, el, "_capsurf_lastFormOwner", JS_DupValue(ctx, new_form), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    let cb = unsafe { JS_GetPropertyStr(ctx, el, "formAssociatedCallback") };
    if (!JS_IsFunction(ctx, cb)) {
        JS_FreeValue(ctx, cb);
        cb = getStoredLifecycleCallback(ctx, state, ctor, "formAssociatedCallback");
    }
    if (JS_IsFunction(ctx, cb)) {
        const r = jsCall1(ctx, cb, el, new_form);
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, cb);
}

fn ceSyncFormDisabled(ctx: *JSContext, state: *CeRealmState, ctor: JSValue, el: JSValue) {
    const is_dis = heIsActuallyDisabledFace(ctx, el);
    const prev_v = unsafe { JS_GetPropertyStr(ctx, el, "_capsurf_lastFormDisabled") };
    const had_prev = !jsIsUndefined(prev_v);
    const prev_dis = if (had_prev) (JS_ToBool(ctx, prev_v) > 0) else false;
    JS_FreeValue(ctx, prev_v);
    const changed = if (!had_prev) is_dis else (prev_dis != is_dis);
    if (!changed) return;
    unsafe { * = JS_DefinePropertyValueStr(ctx, el, "_capsurf_lastFormDisabled", jsBool(is_dis), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    let cb = unsafe { JS_GetPropertyStr(ctx, el, "formDisabledCallback") };
    if (!JS_IsFunction(ctx, cb)) {
        JS_FreeValue(ctx, cb);
        cb = getStoredLifecycleCallback(ctx, state, ctor, "formDisabledCallback");
    }
    if (JS_IsFunction(ctx, cb)) {
        const r = jsCall1(ctx, cb, el, jsBool(is_dis));
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, cb);
}

@c fn qjs_helper_sync_face_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (!isObjectOrFunction(el) || !heIsFormAssociatedCustomElement(ctx, el)) return jsUndefined();
    const ctor = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const state = getCeStateByCtor(ctx, ctor) orelse getCeRealmState(ctx) orelse return jsUndefined();
    ceSyncFormAssociated(ctx, state, ctor, el);
    ceSyncFormDisabled(ctx, state, ctor, el);
    return jsUndefined();
}

@c fn qjs_element_internals_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "form")) return jsException();
    return heResolveFormOwner(ctx, data.element);
}

@c fn qjs_element_internals_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "willValidate")) return jsException();
    return jsBool(internalsComputeWillValidate(ctx, data.element));
}

@c fn qjs_element_internals_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "validity")) return jsException();
    if (!isObjectOrFunction(data.validity_flags)) {
        JS_FreeValue(ctx, data.validity_flags);
        data.validity_flags = internalsBuildNormalizedValidity(ctx, jsUndefined());
    }
    return JS_DupValue(ctx, data.validity_flags);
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

fn heIsAncestorOf(ctx: *JSContext, ancestor: JSValue, node: JSValue): bool {
    let cur = unsafe { JS_GetPropertyStr(ctx, node, "parentNode") };
    let depth: i32 = 0;
    while (isObjectOrFunction(cur) && depth < 512) : (depth += 1) {
        if (cur.tag == ancestor.tag && cur.u.uint64 == ancestor.u.uint64) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn heWalkCollectLabels(ctx: *JSContext, node: JSValue, target: JSValue, target_id: []const u8, out_arr: JSValue, out_idx: *u32) {
    if (!isObjectOrFunction(node)) return;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 1) {
        const alloc = std.heap.c_allocator;
        const tag_v = unsafe { JS_GetPropertyStr(ctx, node, "tagName") };
        const tag_low = heJsValToLowerSlice(ctx, tag_v, alloc);
        JS_FreeValue(ctx, tag_v);
        if (tl := tag_low) {
            if (std.mem.eql(u8, tl, "label")) {
                const for_attr = heElGetAttr(ctx, node, "for");
                let has_for = false;
                let matched = false;
                if (!jsIsNull(for_attr) && !jsIsUndefined(for_attr)) {
                    has_for = true;
                    if (target_id.len > 0) {
                        let flen: usize = 0;
                        const fptr = JS_ToCStringLen2(ctx, &flen, for_attr, 0);
                        if (fptr != null) {
                            if (std.mem.eql(u8, unsafe { fptr.?[0..flen] }, target_id)) {
                                matched = true;
                            }
                            JS_FreeCString(ctx, fptr);
                        }
                    }
                }
                JS_FreeValue(ctx, for_attr);
                if (!has_for) {
                    matched = heIsAncestorOf(ctx, node, target);
                }
                if (matched) {
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, JS_DupValue(ctx, node));
                    out_idx.* += 1;
                }
            }
        }
    }
    let ch = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (isObjectOrFunction(ch)) {
        heWalkCollectLabels(ctx, ch, target, target_id, out_arr, out_idx);
        const nx = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
        JS_FreeValue(ctx, ch);
        ch = nx;
    }
    JS_FreeValue(ctx, ch);
}

fn heWrapNodeList(ctx: *JSContext, arr: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_nl = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeLiveNodeList") };
    defer JS_FreeValue(ctx, make_nl);
    if (JS_IsFunction(ctx, make_nl)) {
        let cargs: [1]JSValue = [arr];
        const nl = unsafe { JS_Call(ctx, make_nl, g, 1, @ptrCast(&cargs[0])) };
        if (!jsIsException(nl)) {
            JS_FreeValue(ctx, arr);
            return nl;
        }
        heClearExc(ctx);
        JS_FreeValue(ctx, nl);
    }
    return arr;
}

@c fn qjs_element_internals_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_element_internals_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ElementInternalsData, @ptrCast(ptr.?)) };
    if (!assertFormAssociated(ctx, data, "labels")) return jsException();
    const arr = JS_NewArray(ctx);
    if (!isObjectOrFunction(data.element)) return heWrapNodeList(ctx, arr);

    const grn = unsafe { JS_GetPropertyStr(ctx, data.element, "getRootNode") };
    let root = jsNull();
    if (JS_IsFunction(ctx, grn)) {
        root = jsCall0(ctx, grn, data.element);
        if (jsIsException(root)) {
            heClearExc(ctx);
            root = jsNull();
        }
    }
    JS_FreeValue(ctx, grn);
    if (!isObjectOrFunction(root)) {
        JS_FreeValue(ctx, root);
        return heWrapNodeList(ctx, arr);
    }
    defer JS_FreeValue(ctx, root);

    const id_attr = heElGetAttr(ctx, data.element, "id");
    defer JS_FreeValue(ctx, id_attr);
    let id_len: usize = 0;
    const id_ptr = if (!jsIsNull(id_attr) && !jsIsUndefined(id_attr)) JS_ToCStringLen2(ctx, &id_len, id_attr, 0) else null;
    defer {
        if (id_ptr != null) JS_FreeCString(ctx, id_ptr);
    }
    const target_id: []const u8 = if (id_ptr != null) unsafe { id_ptr.?[0..id_len] } else "";

    let out_idx: u32 = 0;
    heWalkCollectLabels(ctx, root, data.element, target_id, arr, &out_idx);
    return heWrapNodeList(ctx, arr);
}

// ============================================================================
// Custom Element Upgrade & Lifecycle Helpers
// ============================================================================

fn reportUpgradeError(ctx: *JSContext, ctor: JSValue, err_val: JSValue, tag_name: []const u8) {
    * = tag_name;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let target_win = jsNull();
    if (isObjectOrFunction(ctor)) {
        const direct_realm = unsafe { JS_GetPropertyStr(ctx, ctor, "__capsurf_realm") };
        if (!jsIsException(direct_realm) && isObjectOrFunction(direct_realm)) {
            target_win = direct_realm;
        } else {
            if (jsIsException(direct_realm)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, direct_realm);
            const wpt_realm = unsafe { JS_GetPropertyStr(ctx, ctor, "__capsurfWptRealmWin") };
            if (!jsIsException(wpt_realm) && isObjectOrFunction(wpt_realm)) {
                target_win = wpt_realm;
            } else {
                if (jsIsException(wpt_realm)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, wpt_realm);
                const getter = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCallbackRealm") };
                if (!jsIsException(getter) && JS_IsFunction(ctx, getter)) {
                    let gargs: [1]JSValue = [ctor];
                    const rwin = unsafe { JS_Call(ctx, getter, g, 1, @ptrCast(&gargs[0])) };
                    if (!jsIsException(rwin) && isObjectOrFunction(rwin)) {
                        target_win = rwin;
                    } else {
                        if (jsIsException(rwin)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, rwin);
                    }
                }
                if (jsIsException(getter)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, getter);
                if (!isObjectOrFunction(target_win)) {
                    let cur_p = JS_GetPrototype(ctx, ctor);
                    let depth: usize = 0;
                    while (depth < 8 && isObjectOrFunction(cur_p)) : (depth += 1) {
                        const pr = unsafe { JS_GetPropertyStr(ctx, cur_p, "__capsurf_realm") };
                        if (!jsIsException(pr) && isObjectOrFunction(pr)) {
                            target_win = pr;
                            JS_FreeValue(ctx, cur_p);
                            break;
                        }
                        if (jsIsException(pr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, pr);
                        const pw = unsafe { JS_GetPropertyStr(ctx, cur_p, "__capsurfWptRealmWin") };
                        if (!jsIsException(pw) && isObjectOrFunction(pw)) {
                            target_win = pw;
                            JS_FreeValue(ctx, cur_p);
                            break;
                        }
                        if (jsIsException(pw)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, pw);
                        const next_p = JS_GetPrototype(ctx, cur_p);
                        JS_FreeValue(ctx, cur_p);
                        cur_p = next_p;
                    }
                    if (!isObjectOrFunction(target_win)) JS_FreeValue(ctx, cur_p);
                }
            }
        }
    }
    defer JS_FreeValue(ctx, target_win);
    const rep_target = if (isObjectOrFunction(target_win)) target_win else g;
    const report_fn = unsafe { JS_GetPropertyStr(ctx, rep_target, "reportError") };
    defer JS_FreeValue(ctx, report_fn);
    if (JS_IsFunction(ctx, report_fn)) {
        const res = jsCall1(ctx, report_fn, rep_target, err_val);
        if (jsIsException(res)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, res);
        return;
    }
    const win = if (isObjectOrFunction(target_win)) JS_DupValue(ctx, target_win) else unsafe { JS_GetPropertyStr(ctx, g, "window") };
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
            if (jsIsException(res)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, res);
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

    let state_opt: (*CeRealmState)? = null;
    if (isObjectOrFunction(options)) {
        const opt_reg = unsafe { JS_GetPropertyStr(ctx, options, "registry") };
        if (jsIsException(opt_reg)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            state_opt = getCerStateExact(ctx, opt_reg);
            JS_FreeValue(ctx, opt_reg);
        }
    }
    if (state_opt == null) {
        state_opt = getCeStateByCtor(ctx, ctor);
    }
    if (state_opt == null) {
        state_opt = getCeStateFromOwnerDoc(ctx, element);
    }
    if (state_opt == null) {
        state_opt = getCeRealmState(ctx);
    }
    const state = state_opt orelse return;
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
                if (cp := heAlloc(alloc, s.len)) {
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
    defer if (has_tag_buf) heFree(alloc, tag_name_buf);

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

    {
        const def_chk = jsCollGet(ctx, state.by_ctor_map, ctor);
        defer JS_FreeValue(ctx, def_chk);
        if (isObjectOrFunction(def_chk)) {
            const df_chk = unsafe { JS_GetPropertyStr(ctx, def_chk, "disabledFeatures") };
            const sk_chk = jsNewString(ctx, "shadow");
            const shadow_disabled = isObjectOrFunction(df_chk) && jsCollHas(ctx, df_chk, sk_chk);
            JS_FreeValue(ctx, sk_chk);
            JS_FreeValue(ctx, df_chk);
            if (shadow_disabled) {
                const sr_chk = unsafe { JS_GetPropertyStr(ctx, element, "_shadowRoot") };
                const has_sr = isObjectOrFunction(sr_chk) && !jsIsNull(sr_chk);
                JS_FreeValue(ctx, sr_chk);
                if (has_sr) {
                    unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "failed")); }
                    * = webidlThrowDOMException(ctx, "Cannot upgrade element with an existing shadow root when shadow is disabled.", "NotSupportedError");
                    const exc_sr = JS_GetException(ctx);
                    reportUpgradeError(ctx, ctor, exc_sr, tag_name_buf);
                    JS_FreeValue(ctx, exc_sr);
                    return;
                }
            }
        }
    }

    // 2. Set prototype to custom element class
    const ctor_proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (isObjectOrFunction(ctor_proto)) {
        * = JS_SetPrototype(ctx, element, ctor_proto);
    }
    JS_FreeValue(ctx, ctor_proto);
    unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "precustomized")); }

    let is_scoped_el = false;
    if (isObjectOrFunction(options)) {
        const sc_v = unsafe { JS_GetPropertyStr(ctx, options, "isScoped") };
        if (jsIsException(sc_v)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            is_scoped_el = JS_ToBool(ctx, sc_v) > 0;
            JS_FreeValue(ctx, sc_v);
        }
    }
    if (!is_scoped_el) {
        const el_has_cer = unsafe { JS_GetPropertyStr(ctx, element, "_hasCustomElementRegistry") };
        if (jsIsException(el_has_cer)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            if (JS_ToBool(ctx, el_has_cer) > 0) {
                const el_reg = unsafe { JS_GetPropertyStr(ctx, element, "_customElementRegistry") };
                if (jsIsException(el_reg)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    is_scoped_el = true;
                } else {
                    is_scoped_el = !jsSameObj(el_reg, state.current_custom_elements);
                    JS_FreeValue(ctx, el_reg);
                }
            }
            JS_FreeValue(ctx, el_has_cer);
        }
    }
    if (!is_scoped_el) {
        let nid = getPropIntOrNeg1(ctx, element, "_nid");
        if (nid <= 0) nid = getPropIntOrNeg1(ctx, element, "_id");
        if (nid > 0) {
            jsCollSet(ctx, state.upgraded_node_ids, jsInt(nid), ctor);
        }
    }

    // 3. Instantiate via constructor
    let was_connected = false;
    if (isObjectOrFunction(options)) {
        const fire_conn = unsafe { JS_GetPropertyStr(ctx, options, "fireConnectedCallback") };
        const should_fire = JS_ToBool(ctx, fire_conn) > 0;
        JS_FreeValue(ctx, fire_conn);
        if (should_fire) {
            const is_conn = unsafe { JS_GetPropertyStr(ctx, element, "isConnected") };
            was_connected = JS_ToBool(ctx, is_conn) > 0;
            JS_FreeValue(ctx, is_conn);
        }
    }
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

    const owner_doc = unsafe { JS_GetPropertyStr(ctx, element, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    const has_owner_doc = isObjectOrFunction(owner_doc);
    if (has_owner_doc) {
        const d_prev = getPropIntOrNeg1(ctx, owner_doc, "_throwOnDynamicMarkupInsertionDepth");
        const d_cur: i32 = if (d_prev < 0) 0 else d_prev;
        unsafe { * = JS_SetPropertyStr(ctx, owner_doc, "_throwOnDynamicMarkupInsertionDepth", jsInt(d_cur + 1)); }
    } else {
        const prev_depth = getPropIntOrNeg1(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth");
        const cur_depth: i32 = if (prev_depth < 0) 0 else prev_depth;
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_throwOnDynamicMarkupInsertionDepth", jsInt(cur_depth + 1)); }
    }
    let depth_active = true;
    defer if (depth_active) restoreDynamicMarkupInsertionDepth(ctx, g, owner_doc, has_owner_doc);

    let hide_attrs_in_ctor = false;
    let check_create_invariants = false;
    let expected_owner_doc = jsUndefined();
    defer JS_FreeValue(ctx, expected_owner_doc);
    if (isObjectOrFunction(options)) {
        const hide_v = unsafe { JS_GetPropertyStr(ctx, options, "hideAttributesInConstructor") };
        if (!jsIsException(hide_v)) {
            hide_attrs_in_ctor = JS_ToBool(ctx, hide_v) > 0;
            JS_FreeValue(ctx, hide_v);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        const chk_v = unsafe { JS_GetPropertyStr(ctx, options, "checkCreateElementInvariants") };
        if (!jsIsException(chk_v)) {
            check_create_invariants = JS_ToBool(ctx, chk_v) > 0;
            JS_FreeValue(ctx, chk_v);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        if (check_create_invariants) {
            const od_v = unsafe { JS_GetPropertyStr(ctx, options, "ownerDocument") };
            if (!jsIsException(od_v)) {
                expected_owner_doc = od_v;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
    }

    let did_shadow_attrs = false;
    if (hide_attrs_in_ctor) {
        const empty_attrs = JS_NewArray(ctx);
        const def_rc = unsafe { JS_DefinePropertyValueStr(ctx, element, "attributes", empty_attrs, JS_PROP_C_W_E) };
        if (def_rc >= 0) {
            did_shadow_attrs = true;
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    }

    let dummy: [1]JSValue = [jsUndefined()];
    const ctor_res = JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    if (did_shadow_attrs) {
        const attrs_atom = unsafe { JS_NewAtom(ctx, "attributes") };
        * = JS_DeleteProperty(ctx, element, attrs_atom, 0);
        JS_FreeAtom(ctx, attrs_atom);
    }
    let constructed = true;
    if (jsIsException(ctor_res)) {
        constructed = false;
        const exc = JS_GetException(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "failed")); }
        // Upgrading an existing element preserves its current prototype on failure
        // (matching HTML spec / moli FailedExistingConstructionPrototype::PreserveCurrent).
        reportUpgradeError(ctx, ctor, exc, tag_name_buf);
        JS_FreeValue(ctx, exc);
    } else if (!jsIsUndefined(ctor_res) && !jsSameObj(ctor_res, element)) {
        let local_mismatch = false;
        if (isObjectOrFunction(ctor_res) && getPropIntOrNeg1(ctx, ctor_res, "nodeType") == 1) {
            if (ctor_local := getElementLocalLower(ctx, ctor_res, alloc)) {
                if (!std.mem.eql(u8, ctor_local, tag_name_buf)) {
                    local_mismatch = true;
                }
                heFree(alloc, ctor_local);
            }
        }
        JS_FreeValue(ctx, ctor_res);
        constructed = false;
        unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "failed")); }
        if (local_mismatch) {
            * = webidlThrowDOMException(ctx, "Custom element constructor returned an element with a different local name", "NotSupportedError");
        } else {
            * = webidlThrowTypeError(ctx, "Custom element constructor returned a different object");
        }
        const ret_err = JS_GetException(ctx);
        reportUpgradeError(ctx, ctor, ret_err, tag_name_buf);
        JS_FreeValue(ctx, ret_err);
    } else {
        JS_FreeValue(ctx, ctor_res);
    }

    if (constructed && check_create_invariants) {
        let inv_err_msg: []const u8 = "";
        const post_attrs = unsafe { JS_GetPropertyStr(ctx, element, "attributes") };
        if (jsIsException(post_attrs)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            if (isObjectOrFunction(post_attrs)) {
                const post_attr_len = getPropIntOrNeg1(ctx, post_attrs, "length");
                if (post_attr_len > 0) {
                    inv_err_msg = "The result must not have attributes";
                }
            }
            JS_FreeValue(ctx, post_attrs);
        }
        if (inv_err_msg.len == 0) {
            const fc = unsafe { JS_GetPropertyStr(ctx, element, "firstChild") };
            if (jsIsException(fc)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            } else {
                if (!jsIsNull(fc) && !jsIsUndefined(fc)) {
                    inv_err_msg = "The result must not have children";
                }
                JS_FreeValue(ctx, fc);
            }
        }
        if (inv_err_msg.len == 0) {
            const pn = unsafe { JS_GetPropertyStr(ctx, element, "parentNode") };
            if (jsIsException(pn)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            } else {
                if (!jsIsNull(pn) && !jsIsUndefined(pn)) {
                    inv_err_msg = "The result must not have a parent";
                }
                JS_FreeValue(ctx, pn);
            }
        }
        if (inv_err_msg.len == 0 && isObjectOrFunction(expected_owner_doc)) {
            const post_doc = unsafe { JS_GetPropertyStr(ctx, element, "ownerDocument") };
            if (jsIsException(post_doc)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            } else {
                if (!jsSameObj(post_doc, expected_owner_doc)) {
                    inv_err_msg = "The result must be owned by the same document";
                }
                JS_FreeValue(ctx, post_doc);
            }
        }
        if (inv_err_msg.len > 0) {
            constructed = false;
            unsafe { * = JS_SetPropertyStr(ctx, element, "_customElementState", jsNewString(ctx, "failed")); }
            * = webidlThrowDOMException(ctx, inv_err_msg, "NotSupportedError");
            const dom_exc = JS_GetException(ctx);
            reportUpgradeError(ctx, ctor, dom_exc, tag_name_buf);
            JS_FreeValue(ctx, dom_exc);
        }
    }

    // Keep depth active through initial attributeChangedCallback (HTML spec).

    if (isObjectOrFunction(stack)) {
        const pop_fn = unsafe { JS_GetPropertyStr(ctx, stack, "pop") };
        if (JS_IsFunction(ctx, pop_fn)) {
            const popped = jsCall0(ctx, pop_fn, stack);
            if (jsIsException(popped)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, popped);
        }
        JS_FreeValue(ctx, pop_fn);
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
    const cb = jsCollGet(ctx, state.callbacks_map, ctor);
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
    }
    * = jsCollDelete(ctx, state.queued_attr_changes, element);
    if (depth_active) {
        restoreDynamicMarkupInsertionDepth(ctx, g, owner_doc, has_owner_doc);
        depth_active = false;
    }

    // 4b. Sync formAssociatedCallback / formDisabledCallback on upgrade
    if (heIsFormAssociatedCustomElement(ctx, element)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, element, "_capsurf_is_face", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        ceSyncFormAssociated(ctx, state, ctor, element);
        ceSyncFormDisabled(ctx, state, ctor, element);
    }

    // 5. Fire connectedCallback if requested and connected before constructor ran
    if (was_connected) {
        let conn_cb = unsafe { JS_GetPropertyStr(ctx, element, "connectedCallback") };
        if (!JS_IsFunction(ctx, conn_cb)) {
            JS_FreeValue(ctx, conn_cb);
            conn_cb = getStoredLifecycleCallback(ctx, state, ctor, "connectedCallback");
        }
        if (JS_IsFunction(ctx, conn_cb)) {
            const r = jsCall0(ctx, conn_cb, element);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, conn_cb);
    }
}

// ============================================================================
// CustomElementRegistry
// ============================================================================

@c fn qjs_custom_element_registry_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_custom_element_registry_class_id)) {
        const data = unsafe { @as(*CustomElementRegistryData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.state_holder, mark_func);
    }
}

@c fn qjs_custom_element_registry_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_custom_element_registry_class_id)) {
        const data = unsafe { @as(*CustomElementRegistryData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.state_holder);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn createCustomElementRegistryInstance(ctx: *JSContext, existing_state_holder: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let holder = jsUndefined();
    if (isObjectOrFunction(existing_state_holder)) {
        holder = JS_DupValue(ctx, existing_state_holder);
    } else {
        holder = createCeRealmStateHolder(ctx, jsUndefined());
        if (jsIsException(holder)) return holder;
    }
    let data = unsafe { alloc.create(CustomElementRegistryData) } catch {
        JS_FreeValue(ctx, holder);
        return jsException();
    };
    data.* = CustomElementRegistryData{ state_holder: holder };
    const obj = JS_NewObjectClass(ctx, g_custom_element_registry_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        JS_FreeValue(ctx, holder);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    const is_scoped = !isObjectOrFunction(existing_state_holder);
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "_scoped", jsBool(is_scoped), 0); }
    return obj;
}

@c fn qjs_custom_element_registry_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CustomElementRegistry': Please use the 'new' operator.");
    }
    const obj = createCustomElementRegistryInstance(ctx, jsUndefined());
    if (jsIsException(obj)) return obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

@c fn qjs_builtin_html_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target) || !isObjectOrFunction(new_target)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // Match qjs_html_batch2_ctor: pop directly from _constructionStacks / _upgradeTarget
    // instead of bouncing through JS_CallConstructor2(HTMLElement, new_target).
    const stacks = unsafe { JS_GetPropertyStr(ctx, g, "_constructionStacks") };
    defer JS_FreeValue(ctx, stacks);
    if (isObjectOrFunction(stacks)) {
        const get_fn = unsafe { JS_GetPropertyStr(ctx, stacks, "get") };
        defer JS_FreeValue(ctx, get_fn);
        if (JS_IsFunction(ctx, get_fn)) {
            let gargs: [1]JSValue = [new_target];
            const stack = unsafe { JS_Call(ctx, get_fn, stacks, 1, @ptrCast(&gargs[0])) };
            defer JS_FreeValue(ctx, stack);
            if (jsIsException(stack)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (isObjectOrFunction(stack)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, stack, "length") };
                let slen: i32 = 0;
                * = JS_ToInt32(ctx, &slen, len_v);
                JS_FreeValue(ctx, len_v);
                if (slen > 0) {
                    const top_idx = @as(u32, @intCast(slen - 1));
                    const el = JS_GetPropertyUint32(ctx, stack, top_idx);
                    if (jsIsException(el)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                        JS_FreeValue(ctx, el);
                    } else if (isAlreadyConstructedSentinel(ctx, el)) {
                        JS_FreeValue(ctx, el);
                        return webidlThrowTypeError(ctx, "The result must not have attributes or already be constructed");
                    } else {
                        * = JS_SetPropertyUint32(ctx, stack, top_idx, jsNewString(ctx, ALREADY_CONSTRUCTED_SENTINEL));
                        const up_targets = unsafe { JS_GetPropertyStr(ctx, g, "_upgradeTargets") };
                        defer JS_FreeValue(ctx, up_targets);
                        if (isObjectOrFunction(up_targets)) {
                            const idx_fn = unsafe { JS_GetPropertyStr(ctx, up_targets, "indexOf") };
                            defer JS_FreeValue(ctx, idx_fn);
                            if (JS_IsFunction(ctx, idx_fn)) {
                                let iargs: [1]JSValue = [el];
                                const idx_v = unsafe { JS_Call(ctx, idx_fn, up_targets, 1, @ptrCast(&iargs[0])) };
                                let uidx: i32 = -1;
                                if (!jsIsException(idx_v) && JS_ToInt32(ctx, &uidx, idx_v) == 0 && uidx >= 0) {
                                    const sp_fn = unsafe { JS_GetPropertyStr(ctx, up_targets, "splice") };
                                    if (JS_IsFunction(ctx, sp_fn)) {
                                        let sargs: [2]JSValue = [jsInt(uidx), jsInt(1)];
                                        const sr = unsafe { JS_Call(ctx, sp_fn, up_targets, 2, @ptrCast(&sargs[0])) };
                                        if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx));
                                        JS_FreeValue(ctx, sr);
                                    }
                                    JS_FreeValue(ctx, sp_fn);
                                } else if (jsIsException(idx_v)) {
                                    JS_FreeValue(ctx, JS_GetException(ctx));
                                }
                                JS_FreeValue(ctx, idx_v);
                            }
                        }
                        return el;
                    }
                }
            }
        }
    }

    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    if (isObjectOrFunction(html_el_ctor)) {
        const target = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "_upgradeTarget") };
        if (isObjectOrFunction(target)) {
            unsafe { * = JS_SetPropertyStr(ctx, html_el_ctor, "_upgradeTarget", jsNull()); }
            return target;
        }
        JS_FreeValue(ctx, target);
    }

    // Customized built-in direct construction: `new MyParagraph()` when not upgrading
    let found_state = getCeRealmState(ctx);
    let def = jsUndefined();
    if (st := found_state) {
        def = jsCollGet(ctx, st.by_ctor_map, new_target);
    }
    if (!isObjectOrFunction(def)) {
        JS_FreeValue(ctx, def);
        def = jsUndefined();
        if (st2 := getCeStateByCtor(ctx, new_target)) {
            def = jsCollGet(ctx, st2.by_ctor_map, new_target);
        }
    }
    defer JS_FreeValue(ctx, def);
    if (isObjectOrFunction(def)) {
        const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
        defer JS_FreeValue(ctx, ext_tag);
        const has_ext = !jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && ext_tag.tag == JS_TAG_STRING && JS_ToBool(ctx, ext_tag) > 0;
        if (has_ext) {
            const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            defer JS_FreeValue(ctx, doc);
            if (isObjectOrFunction(doc)) {
                const create_el = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
                defer JS_FreeValue(ctx, create_el);
                if (JS_IsFunction(ctx, create_el)) {
                    const el = jsCall1(ctx, create_el, doc, ext_tag);
                    if (jsIsException(el)) return el;
                    if (isObjectOrFunction(el)) {
                        const reg_name = unsafe { JS_GetPropertyStr(ctx, def, "name") };
                        if (!jsIsUndefined(reg_name) && !jsIsNull(reg_name)) {
                            unsafe { * = JS_DefinePropertyValueStr(ctx, el, "_isValue", reg_name, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                        } else {
                            JS_FreeValue(ctx, reg_name);
                        }
                        unsafe { * = JS_SetPropertyStr(ctx, el, "_customElementState", jsNewString(ctx, "custom")); }
                        const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
                        if (jsIsException(nt_proto)) {
                            JS_FreeValue(ctx, el);
                            return nt_proto;
                        }
                        if (isObjectOrFunction(nt_proto)) {
                            * = JS_SetPrototype(ctx, el, nt_proto);
                            JS_FreeValue(ctx, nt_proto);
                        } else {
                            JS_FreeValue(ctx, nt_proto);
                            let realm_win = jsUndefined();
                            let cur_nt = JS_DupValue(ctx, new_target);
                            let ptm = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_proxy_target_map") };
                            if (isObjectOrFunction(ptm)) {
                                const get_fn = unsafe { JS_GetPropertyStr(ctx, ptm, "get") };
                                if (JS_IsFunction(ctx, get_fn)) {
                                    let depth: i32 = 0;
                                    while (depth < 16) : (depth += 1) {
                                        let g_args: [1]JSValue = [ cur_nt ];
                                        const next_t = unsafe { JS_Call(ctx, get_fn, ptm, 1, @ptrCast(&g_args[0])) };
                                        if (jsIsException(next_t)) {
                                            const e = JS_GetException(ctx);
                                            JS_FreeValue(ctx, e);
                                            break;
                                        }
                                        if (!isObjectOrFunction(next_t)) {
                                            JS_FreeValue(ctx, next_t);
                                            break;
                                        }
                                        JS_FreeValue(ctx, cur_nt);
                                        cur_nt = next_t;
                                    }
                                }
                                JS_FreeValue(ctx, get_fn);
                            }
                            JS_FreeValue(ctx, ptm);
                            const gcr = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCallbackRealm") };
                            if (JS_IsFunction(ctx, gcr)) {
                                let r_args: [1]JSValue = [ cur_nt ];
                                const rv = unsafe { JS_Call(ctx, gcr, g, 1, @ptrCast(&r_args[0])) };
                                if (jsIsException(rv)) {
                                    const e = JS_GetException(ctx);
                                    JS_FreeValue(ctx, e);
                                } else if (isObjectOrFunction(rv)) {
                                    realm_win = rv;
                                } else {
                                    JS_FreeValue(ctx, rv);
                                }
                            }
                            JS_FreeValue(ctx, gcr);
                            JS_FreeValue(ctx, cur_nt);
                            let ctor_name = jsUndefined();
                            const el_proto = JS_GetPrototype(ctx, el);
                            if (isObjectOrFunction(el_proto)) {
                                const el_ctor = unsafe { JS_GetPropertyStr(ctx, el_proto, "constructor") };
                                if (isObjectOrFunction(el_ctor)) {
                                    ctor_name = unsafe { JS_GetPropertyStr(ctx, el_ctor, "name") };
                                }
                                JS_FreeValue(ctx, el_ctor);
                            }
                            JS_FreeValue(ctx, el_proto);
                            let realm_ctor = jsUndefined();
                            if (ctor_name.tag == JS_TAG_STRING) {
                                const cn_atom = JS_ValueToAtom(ctx, ctor_name);
                                if (isObjectOrFunction(realm_win)) {
                                    realm_ctor = JS_GetProperty(ctx, realm_win, cn_atom);
                                }
                                if (!isObjectOrFunction(realm_ctor)) {
                                    JS_FreeValue(ctx, realm_ctor);
                                    realm_ctor = JS_GetProperty(ctx, g, cn_atom);
                                }
                                JS_FreeAtom(ctx, cn_atom);
                            }
                            JS_FreeValue(ctx, ctor_name);
                            JS_FreeValue(ctx, realm_win);
                            if (isObjectOrFunction(realm_ctor)) {
                                const fallback_proto = unsafe { JS_GetPropertyStr(ctx, realm_ctor, "prototype") };
                                if (isObjectOrFunction(fallback_proto)) {
                                    * = JS_SetPrototype(ctx, el, fallback_proto);
                                }
                                JS_FreeValue(ctx, fallback_proto);
                            }
                            JS_FreeValue(ctx, realm_ctor);
                        }
                        return el;
                    }
                    JS_FreeValue(ctx, el);
                }
            }
        }
    }

    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_helper_wrap_builtin_html_ctors(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    wrapBuiltinHtmlCtors(ctx, g);
    return jsUndefined();
}

fn wrapBuiltinHtmlCtors(ctx: *JSContext, global_obj: JSValue) {
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLParagraphElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLDivElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLDetailsElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLLIElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLAudioElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLVideoElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLMetaElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLMeterElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLModElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLOListElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLParamElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLProgressElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLQuoteElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLSlotElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLTableCellElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLTableColElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLTimeElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLHeadingElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLBodyElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLBRElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLButtonElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLDListElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLHRElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLHtmlElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLIFrameElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLMenuElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLOptionElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLOutputElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLPreElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLSpanElement");
    wrapBuiltinHtmlCtor(ctx, global_obj, "HTMLTitleElement");
}

fn wrapBuiltinHtmlCtor(ctx: *JSContext, global_obj: JSValue, name: [*:0]const u8) {
    const orig_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, name) };
    if (!JS_IsFunction(ctx, orig_ctor)) {
        JS_FreeValue(ctx, orig_ctor);
        return;
    }
    defer JS_FreeValue(ctx, orig_ctor);
    const proto = unsafe { JS_GetPropertyStr(ctx, orig_ctor, "prototype") };
    if (!isObjectOrFunction(proto)) {
        JS_FreeValue(ctx, proto);
        return;
    }
    defer JS_FreeValue(ctx, proto);
    const new_ctor = unsafe { JS_NewCFunction2(ctx, qjs_builtin_html_element_ctor, name, 0, JS_CFUNC_constructor, 0) };
    const orig_ctor_proto = JS_GetPrototype(ctx, orig_ctor);
    if (isObjectOrFunction(orig_ctor_proto)) {
        * = JS_SetPrototype(ctx, new_ctor, orig_ctor_proto);
    }
    JS_FreeValue(ctx, orig_ctor_proto);
    * = JS_SetConstructor(ctx, new_ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, new_ctor, JS_PROP_C_W_E); }
}

fn getStoredLifecycleCallback(ctx: *JSContext, state: *CeRealmState, ctor: JSValue, cb_name: [*:0]const u8): JSValue {
    const def = jsCollGet(ctx, state.by_ctor_map, ctor);
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsUndefined();
    const lc = unsafe { JS_GetPropertyStr(ctx, def, "lifecycleCallbacks") };
    defer JS_FreeValue(ctx, lc);
    if (!isObjectOrFunction(lc)) return jsUndefined();
    return unsafe { JS_GetPropertyStr(ctx, lc, cb_name) };
}

fn readWebIDLStringSequenceToSet(ctx: *JSContext, val: JSValue, target_set: JSValue): bool {
    if (!isObjectOrFunction(val)) {
        * = webidlThrowTypeError(ctx, "The value is not iterable.");
        return false;
    }
    const g = JS_GetGlobalObject(ctx);
    const sym = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym, "iterator") };
    const iter_atom = JS_ValueToAtom(ctx, sym_iter);
    const iter_fn = JS_GetProperty(ctx, val, iter_atom);
    JS_FreeAtom(ctx, iter_atom);
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym);
    JS_FreeValue(ctx, g);
    if (jsIsException(iter_fn)) return false;
    if (!JS_IsFunction(ctx, iter_fn)) {
        JS_FreeValue(ctx, iter_fn);
        * = webidlThrowTypeError(ctx, "The object is not iterable.");
        return false;
    }
    const iter = jsCall0(ctx, iter_fn, val);
    JS_FreeValue(ctx, iter_fn);
    if (jsIsException(iter)) return false;
    if (!isObjectOrFunction(iter)) {
        JS_FreeValue(ctx, iter);
        * = webidlThrowTypeError(ctx, "Iterator result is not an object.");
        return false;
    }
    defer JS_FreeValue(ctx, iter);
    const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
    if (jsIsException(next_fn)) return false;
    if (!JS_IsFunction(ctx, next_fn)) {
        JS_FreeValue(ctx, next_fn);
        * = webidlThrowTypeError(ctx, "Iterator 'next' is not callable.");
        return false;
    }
    defer JS_FreeValue(ctx, next_fn);
    while (true) {
        const step = jsCall0(ctx, next_fn, iter);
        if (jsIsException(step)) return false;
        if (!isObjectOrFunction(step)) {
            JS_FreeValue(ctx, step);
            * = webidlThrowTypeError(ctx, "Iterator step is not an object.");
            return false;
        }
        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        if (jsIsException(done_v)) {
            JS_FreeValue(ctx, step);
            return false;
        }
        const done_i = JS_ToBool(ctx, done_v);
        JS_FreeValue(ctx, done_v);
        if (done_i < 0) {
            JS_FreeValue(ctx, step);
            return false;
        }
        if (done_i > 0) {
            JS_FreeValue(ctx, step);
            break;
        }
        const item_v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (jsIsException(item_v)) return false;
        const item_s = jsToStringValue(ctx, item_v);
        JS_FreeValue(ctx, item_v);
        if (jsIsException(item_s)) return false;
        jsSetAdd(ctx, target_set, item_s);
        JS_FreeValue(ctx, item_s);
    }
    return true;
}

fn readLifecycleCallback(ctx: *JSContext, proto: JSValue, cb_name: [*:0]const u8, callbacks_obj: JSValue): bool {
    const cb = unsafe { JS_GetPropertyStr(ctx, proto, cb_name) };
    if (jsIsException(cb)) return false;
    if (!jsIsUndefined(cb)) {
        if (!JS_IsFunction(ctx, cb)) {
            JS_FreeValue(ctx, cb);
            * = webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': lifecycle callback is not a function.");
            return false;
        }
        unsafe { * = JS_SetPropertyStr(ctx, callbacks_obj, cb_name, cb); }
    } else {
        JS_FreeValue(ctx, cb);
    }
    return true;
}

fn upgradeMatchingInShadowTreeDepth(
    ctx: *JSContext,
    registry_val: JSValue,
    node: JSValue,
    tag_name: []const u8,
    has_extends: bool,
    extends_tag: []const u8,
    ctor: JSValue,
    up_opts: JSValue,
    depth: i32,
    recurse_iframes: bool,
) {
    if (!isObjectOrFunction(node) || depth > 16) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropIntOrNeg1(ctx, node, "nodeType");
    if (nt == 1) {
        const node_reg = getNodeCustomElementRegistry(ctx, node);
        const reg_matches = jsSameObj(node_reg, registry_val);
        JS_FreeValue(ctx, node_reg);
        if (reg_matches) {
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
                    defer heFree(alloc, local_s);
                    let matched = false;
                    if (has_extends) {
                        if (std.mem.eql(u8, local_s, extends_tag)) {
                            const is_attr = getCustomIsValueJs(ctx, node);
                            if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr)) {
                                let ilen: usize = 0;
                                const iptr = JS_ToCStringLen2(ctx, &ilen, is_attr, 0);
                                if (iptr != null) {
                                    matched = std.mem.eql(u8, unsafe { iptr.?[0..ilen] }, tag_name);
                                    JS_FreeCString(ctx, iptr);
                                }
                            }
                            JS_FreeValue(ctx, is_attr);
                        }
                    } else {
                        matched = std.mem.eql(u8, local_s, tag_name);
                    }
                    if (matched) {
                        upgradeCustomElementInternal(ctx, node, ctor, up_opts);
                    }
                }
            }
        }

        if (recurse_iframes) {
            if (iframe_local := getElementLocalLower(ctx, node, alloc)) {
                defer heFree(alloc, iframe_local);
                if (std.mem.eql(u8, iframe_local, "iframe")) {
                    let is_closed = false;
                    const cw = unsafe { JS_GetPropertyStr(ctx, node, "contentWindow") };
                    if (jsIsException(cw)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                    } else {
                        if (isObjectOrFunction(cw)) {
                            const cl = unsafe { JS_GetPropertyStr(ctx, cw, "closed") };
                            if (jsIsException(cl)) {
                                const exc = JS_GetException(ctx);
                                JS_FreeValue(ctx, exc);
                            } else {
                                is_closed = JS_ToBool(ctx, cl) > 0;
                                JS_FreeValue(ctx, cl);
                            }
                        }
                        JS_FreeValue(ctx, cw);
                    }
                    if (!is_closed) {
                        let cdoc = unsafe { JS_GetPropertyStr(ctx, node, "contentDocument") };
                        if (jsIsException(cdoc)) {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                            cdoc = jsNull();
                        }
                        if (!isObjectOrFunction(cdoc)) {
                            JS_FreeValue(ctx, cdoc);
                            cdoc = unsafe { JS_GetPropertyStr(ctx, node, "_contentDocument") };
                            if (jsIsException(cdoc)) {
                                const exc = JS_GetException(ctx);
                                JS_FreeValue(ctx, exc);
                                cdoc = jsNull();
                            }
                        }
                        if (isObjectOrFunction(cdoc) && !jsSameObj(cdoc, node)) {
                            upgradeMatchingInShadowTreeDepth(ctx, registry_val, cdoc, tag_name, has_extends, extends_tag, ctor, up_opts, depth + 1, recurse_iframes);
                        }
                        JS_FreeValue(ctx, cdoc);
                    }
                }
            }
        }
    }

    const sr = unsafe { JS_GetPropertyStr(ctx, node, "_shadowRoot") };
    if (isObjectOrFunction(sr)) {
        upgradeMatchingInShadowTreeDepth(ctx, registry_val, sr, tag_name, has_extends, extends_tag, ctor, up_opts, depth, recurse_iframes);
    }
    JS_FreeValue(ctx, sr);

    let kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (!isObjectOrFunction(kids) || getPropIntOrNeg1(ctx, kids, "length") == 0) {
        const alt_kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
        if (isObjectOrFunction(alt_kids) && getPropIntOrNeg1(ctx, alt_kids, "length") > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    if (isObjectOrFunction(kids)) {
        const k_len = getPropIntOrNeg1(ctx, kids, "length");
        let ki: i32 = 0;
        while (ki < k_len) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            upgradeMatchingInShadowTreeDepth(ctx, registry_val, child, tag_name, has_extends, extends_tag, ctor, up_opts, depth, recurse_iframes);
            JS_FreeValue(ctx, child);
        }
        if (k_len == 0 && nt == 9) {
            const doc_el = unsafe { JS_GetPropertyStr(ctx, node, "documentElement") };
            if (isObjectOrFunction(doc_el)) {
                upgradeMatchingInShadowTreeDepth(ctx, registry_val, doc_el, tag_name, has_extends, extends_tag, ctor, up_opts, depth, recurse_iframes);
            }
            JS_FreeValue(ctx, doc_el);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn upgradeMatchingInShadowTree(
    ctx: *JSContext,
    registry_val: JSValue,
    node: JSValue,
    tag_name: []const u8,
    has_extends: bool,
    extends_tag: []const u8,
    ctor: JSValue,
    up_opts: JSValue,
) {
    upgradeMatchingInShadowTreeDepth(ctx, registry_val, node, tag_name, has_extends, extends_tag, ctor, up_opts, 0, true);
}

@c fn qjs_cer_define(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': 2 arguments required.");
    }
    const state = getCerState(ctx, this_val) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;

    // 1. IsConstructor(constructor)
    const ctor = unsafe { argv[1] };
    if (JS_IsConstructor(ctx, ctor) == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': parameter 2 is not of type 'Function'.");
    }

    // 2. Validate custom element name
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

    const tag_name_js = jsNewString(ctx, tag_name);
    defer JS_FreeValue(ctx, tag_name_js);

    // 3. Check duplicate name / constructor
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

    // 4. Parse options.extends
    let extends_tag_js = jsNull();
    let extends_tag_buf: []u8 = g_empty_u8_arr[0..0];
    let has_extends = false;
    defer if (has_extends) heFree(alloc, extends_tag_buf);

    if (argc >= 3) {
        const options = unsafe { argv[2] };
        if (!jsIsUndefined(options) && !jsIsNull(options)) {
            if (!isObjectOrFunction(options)) {
                JS_FreeValue(ctx, extends_tag_js);
                return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': parameter 3 ('options') is not an object.");
            }
            const ext_val = unsafe { JS_GetPropertyStr(ctx, options, "extends") };
            if (jsIsException(ext_val)) {
                JS_FreeValue(ctx, extends_tag_js);
                return jsException();
            }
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
                    heFree(alloc, ext_lower);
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

    // 5. Check element definition is running flag (per-realm)
    if (state.element_definition_is_running) {
        JS_FreeValue(ctx, extends_tag_js);
        return webidlThrowDOMException(ctx, "Failed to execute 'define' on 'CustomElementRegistry': element definition is running.", "NotSupportedError");
    }
    state.element_definition_is_running = true;
    let def_running_guard = true;
    defer {
        if (def_running_guard) {
            state.element_definition_is_running = false;
        }
    }

    // 6. Get(constructor, "prototype") FIRST
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (jsIsException(proto)) {
        JS_FreeValue(ctx, extends_tag_js);
        return jsException();
    }
    if (!isObjectOrFunction(proto)) {
        JS_FreeValue(ctx, proto);
        JS_FreeValue(ctx, extends_tag_js);
        return webidlThrowTypeError(ctx, "Failed to execute 'define' on 'CustomElementRegistry': constructor prototype is not an object.");
    }
    defer JS_FreeValue(ctx, proto);

    // 7. Get lifecycle callbacks from prototype in exact spec order
    const callbacks_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, callbacks_obj);
    if (!readLifecycleCallback(ctx, proto, "connectedCallback", callbacks_obj) ||
        !readLifecycleCallback(ctx, proto, "disconnectedCallback", callbacks_obj) ||
        !readLifecycleCallback(ctx, proto, "connectedMoveCallback", callbacks_obj) ||
        !readLifecycleCallback(ctx, proto, "adoptedCallback", callbacks_obj) ||
        !readLifecycleCallback(ctx, proto, "attributeChangedCallback", callbacks_obj))
    {
        JS_FreeValue(ctx, extends_tag_js);
        return jsException();
    }

    const attr_cb = unsafe { JS_GetPropertyStr(ctx, callbacks_obj, "attributeChangedCallback") };
    const has_attr_cb = JS_IsFunction(ctx, attr_cb);

    // 8. If attributeChangedCallback is defined, get(constructor, "observedAttributes")
    const observed_set = jsNewGlobalInstance(ctx, "Set");
    defer JS_FreeValue(ctx, observed_set);
    if (has_attr_cb) {
        const obs_val = unsafe { JS_GetPropertyStr(ctx, ctor, "observedAttributes") };
        if (jsIsException(obs_val)) {
            JS_FreeValue(ctx, attr_cb);
            JS_FreeValue(ctx, extends_tag_js);
            return jsException();
        }
        if (!jsIsUndefined(obs_val)) {
            const ok = readWebIDLStringSequenceToSet(ctx, obs_val, observed_set);
            JS_FreeValue(ctx, obs_val);
            if (!ok) {
                JS_FreeValue(ctx, attr_cb);
                JS_FreeValue(ctx, extends_tag_js);
                return jsException();
            }
        } else {
            JS_FreeValue(ctx, obs_val);
        }
    }

    // 9. Get(constructor, "disabledFeatures")
    const disabled_features = jsNewGlobalInstance(ctx, "Set");
    const df_prop = unsafe { JS_GetPropertyStr(ctx, ctor, "disabledFeatures") };
    if (jsIsException(df_prop)) {
        JS_FreeValue(ctx, disabled_features);
        JS_FreeValue(ctx, attr_cb);
        JS_FreeValue(ctx, extends_tag_js);
        return jsException();
    }
    if (!jsIsUndefined(df_prop)) {
        const ok = readWebIDLStringSequenceToSet(ctx, df_prop, disabled_features);
        JS_FreeValue(ctx, df_prop);
        if (!ok) {
            JS_FreeValue(ctx, disabled_features);
            JS_FreeValue(ctx, attr_cb);
            JS_FreeValue(ctx, extends_tag_js);
            return jsException();
        }
    } else {
        JS_FreeValue(ctx, df_prop);
    }

    // 10. Get(constructor, "formAssociated")
    const form_assoc_prop = unsafe { JS_GetPropertyStr(ctx, ctor, "formAssociated") };
    if (jsIsException(form_assoc_prop)) {
        JS_FreeValue(ctx, disabled_features);
        JS_FreeValue(ctx, attr_cb);
        JS_FreeValue(ctx, extends_tag_js);
        return jsException();
    }
    const fa_bool_i = JS_ToBool(ctx, form_assoc_prop);
    JS_FreeValue(ctx, form_assoc_prop);
    if (fa_bool_i < 0) {
        JS_FreeValue(ctx, disabled_features);
        JS_FreeValue(ctx, attr_cb);
        JS_FreeValue(ctx, extends_tag_js);
        return jsException();
    }
    const form_associated = fa_bool_i > 0;

    // 11. If formAssociated is true, get four additional callbacks on prototype
    if (form_associated) {
        if (!readLifecycleCallback(ctx, proto, "formAssociatedCallback", callbacks_obj) ||
            !readLifecycleCallback(ctx, proto, "formResetCallback", callbacks_obj) ||
            !readLifecycleCallback(ctx, proto, "formDisabledCallback", callbacks_obj) ||
            !readLifecycleCallback(ctx, proto, "formStateRestoreCallback", callbacks_obj))
        {
            JS_FreeValue(ctx, disabled_features);
            JS_FreeValue(ctx, attr_cb);
            JS_FreeValue(ctx, extends_tag_js);
            return jsException();
        }
    }

    jsCollSet(ctx, state.observed_attrs_map, ctor, observed_set);
    if (has_attr_cb) {
        jsCollSet(ctx, state.callbacks_map, ctor, attr_cb);
    }
    JS_FreeValue(ctx, attr_cb);

    const def_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, def_obj, "name", JS_DupValue(ctx, tag_name_js));
        * = JS_SetPropertyStr(ctx, def_obj, "constructor", JS_DupValue(ctx, ctor));
        * = JS_SetPropertyStr(ctx, def_obj, "extendsTag", extends_tag_js);
        * = JS_SetPropertyStr(ctx, def_obj, "formAssociated", jsBool(form_associated));
        * = JS_SetPropertyStr(ctx, def_obj, "disabledFeatures", disabled_features);
        * = JS_SetPropertyStr(ctx, def_obj, "lifecycleCallbacks", JS_DupValue(ctx, callbacks_obj));
    }
    jsCollSet(ctx, state.registry_map, tag_name_js, def_obj);
    jsCollSet(ctx, state.by_ctor_map, ctor, def_obj);
    const ctor_to_reg = getOrCreateCtorToRegMap(ctx);
    if (isObjectOrFunction(ctor_to_reg)) {
        jsCollSet(ctx, ctor_to_reg, ctor, this_val);
    }
    JS_FreeValue(ctx, ctor_to_reg);
    JS_FreeValue(ctx, def_obj);

    // 12. Unset element definition is running flag BEFORE upgrading custom elements
    state.element_definition_is_running = false;
    def_running_guard = false;

    // 13. Upgrade existing matching elements in shadow-including tree order
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    if (isObjectOrFunction(doc)) {
        let is_scoped_reg = false;
        const sc_flag = unsafe { JS_GetPropertyStr(ctx, this_val, "_scoped") };
        if (jsIsException(sc_flag)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            is_scoped_reg = JS_ToBool(ctx, sc_flag) > 0;
            JS_FreeValue(ctx, sc_flag);
        }
        if (!is_scoped_reg) {
            const dv_cer = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
            if (jsIsException(dv_cer)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (isObjectOrFunction(dv_cer)) {
                    const live_doc = unsafe { JS_GetPropertyStr(ctx, dv_cer, "document") };
                    if (jsIsException(live_doc)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else if (isObjectOrFunction(live_doc) && unsafe { live_doc.u.uint64 != doc.u.uint64 }) {
                        JS_FreeValue(ctx, doc);
                        doc = live_doc;
                    } else {
                        JS_FreeValue(ctx, live_doc);
                    }
                }
                JS_FreeValue(ctx, dv_cer);
            }
        }
        const up_opts = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, up_opts, "tagName", JS_DupValue(ctx, tag_name_js));
            * = JS_SetPropertyStr(ctx, up_opts, "fireConnectedCallback", jsBool(true));
            if (is_scoped_reg) {
                * = JS_SetPropertyStr(ctx, up_opts, "isScoped", jsBool(true));
            }
        }
        let upgraded_scoped = false;
        if (is_scoped_reg && isObjectOrFunction(state.scoped_documents)) {
            const set_size = getPropIntOrNeg1(ctx, state.scoped_documents, "size");
            if (set_size > 0) {
                const values_fn = unsafe { JS_GetPropertyStr(ctx, state.scoped_documents, "values") };
                if (JS_IsFunction(ctx, values_fn)) {
                    const iter = jsCall0(ctx, values_fn, state.scoped_documents);
                    if (isObjectOrFunction(iter)) {
                        const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
                        if (JS_IsFunction(ctx, next_fn)) {
                            while (true) {
                                const step = jsCall0(ctx, next_fn, iter);
                                if (!isObjectOrFunction(step)) {
                                    JS_FreeValue(ctx, step);
                                    break;
                                }
                                const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                                const is_done = !jsIsException(done_v) && JS_ToBool(ctx, done_v) > 0;
                                if (jsIsException(done_v)) {
                                    const exc = JS_GetException(ctx);
                                    JS_FreeValue(ctx, exc);
                                } else {
                                    JS_FreeValue(ctx, done_v);
                                }
                                if (is_done) {
                                    JS_FreeValue(ctx, step);
                                    break;
                                }
                                const sdoc = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                                JS_FreeValue(ctx, step);
                                if (isObjectOrFunction(sdoc)) {
                                    upgradeMatchingInShadowTreeDepth(ctx, this_val, sdoc, tag_name, has_extends, extends_tag_buf, ctor, up_opts, 0, false);
                                }
                                JS_FreeValue(ctx, sdoc);
                            }
                            upgraded_scoped = true;
                        }
                        JS_FreeValue(ctx, next_fn);
                    }
                    JS_FreeValue(ctx, iter);
                }
                JS_FreeValue(ctx, values_fn);
            }
        }
        if (!upgraded_scoped) {
            upgradeMatchingInShadowTree(ctx, this_val, doc, tag_name, has_extends, extends_tag_buf, ctor, up_opts);
        }
        JS_FreeValue(ctx, up_opts);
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
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'get' on 'CustomElementRegistry': 1 argument required.");
    }
    const state = getCerState(ctx, this_val) orelse return jsUndefined();
    const arg0 = unsafe { argv[0] };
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
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getName' on 'CustomElementRegistry': 1 argument required.");
    }
    const ctor = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, ctor)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getName' on 'CustomElementRegistry': parameter 1 is not of type 'CustomElementConstructor'.");
    }
    const state = getCerState(ctx, this_val) orelse return jsNull();
    const def = jsCollGet(ctx, state.by_ctor_map, ctor);
    defer JS_FreeValue(ctx, def);
    if (!isObjectOrFunction(def)) return jsNull();
    return unsafe { JS_GetPropertyStr(ctx, def, "name") };
}

fn cerRejectPendingException(ctx: *JSContext): JSValue {
    const exc = JS_GetException(ctx);
    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving[0]) });
    const r = jsCall1(ctx, resolving[1], jsUndefined(), exc);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, exc);
    JS_FreeValue(ctx, resolving[0]);
    JS_FreeValue(ctx, resolving[1]);
    return promise;
}

@c fn qjs_cer_when_defined(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return cerRejectPendingException(ctx);
    if (argc < 1) {
        * = webidlThrowTypeError(ctx, "Failed to execute 'whenDefined' on 'CustomElementRegistry': 1 argument required.");
        return cerRejectPendingException(ctx);
    }
    const state = getCerState(ctx, this_val) orelse return jsUndefined();
    const arg0 = unsafe { argv[0] };

    let name_len: usize = 0;
    const name_ptr = JS_ToCStringLen2(ctx, &name_len, arg0, 0);
    if (name_ptr == null) return cerRejectPendingException(ctx);
    defer JS_FreeCString(ctx, name_ptr);
    const tag_name = unsafe { name_ptr.?[0..name_len] };
    const tag_name_js = jsNewString(ctx, tag_name);
    defer JS_FreeValue(ctx, tag_name_js);

    if (!isValidCustomElementNameSlice(tag_name)) {
        let buf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(
            buf[0..],
            "Failed to execute 'whenDefined' on 'CustomElementRegistry': '{s}' is not a valid custom element name.",
            .{tag_name},
        ) catch "Invalid custom element name.";
        * = webidlThrowDOMException(ctx, msg, "SyntaxError");
        return cerRejectPendingException(ctx);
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

const ALREADY_CONSTRUCTED_SENTINEL = "__CAPSURF_ALREADY_CONSTRUCTED__";

fn isAlreadyConstructedSentinel(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = unsafe { JS_ToCStringLen2(ctx, &len, val, 0) };
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    const p = ptr.?;
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p[0..len] };
    return std.mem.eql(u8, s, ALREADY_CONSTRUCTED_SENTINEL);
}

fn jsSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) {
        return unsafe { a.u.uint64 == b.u.uint64 };
    }
    if (a.tag == JS_TAG_NULL || a.tag == JS_TAG_UNDEFINED) return true;
    return false;
}

fn getNodeCustomElementRegistry(ctx: *JSContext, node: JSValue): JSValue {
    const has_cer = unsafe { JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry") };
    let has_explicit = false;
    if (jsIsException(has_cer)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        has_explicit = JS_ToBool(ctx, has_cer) > 0;
        JS_FreeValue(ctx, has_cer);
    }
    if (has_explicit) {
        const reg = unsafe { JS_GetPropertyStr(ctx, node, "_customElementRegistry") };
        if (jsIsException(reg)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return jsNull();
        }
        return if (jsIsUndefined(reg)) jsNull() else reg;
    }
    const reg = unsafe { JS_GetPropertyStr(ctx, node, "customElementRegistry") };
    if (jsIsException(reg)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsNull();
    }
    return if (jsIsUndefined(reg)) jsNull() else reg;
}

fn initRegistryVisitSubtree(ctx: *JSContext, registry_val: JSValue, node: JSValue) {
    if (!isObjectOrFunction(node)) return;
    const nt = getPropIntOrNeg1(ctx, node, "nodeType");
    if (nt == 1 || nt == 9 || nt == 11) {
        const existing_reg = getNodeCustomElementRegistry(ctx, node);
        const is_null_reg = jsIsNull(existing_reg);
        JS_FreeValue(ctx, existing_reg);
        if (is_null_reg) {
            unsafe {
                * = JS_SetPropertyStr(ctx, node, "_hasCustomElementRegistry", jsBool(true));
                * = JS_SetPropertyStr(ctx, node, "_customElementRegistry", JS_DupValue(ctx, registry_val));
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
            initRegistryVisitSubtree(ctx, registry_val, child);
            JS_FreeValue(ctx, child);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn upgradeVisitSubtree(ctx: *JSContext, state: *CeRealmState, registry_val: JSValue, node: JSValue, include_shadow: bool) {
    if (!isObjectOrFunction(node)) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropIntOrNeg1(ctx, node, "nodeType");
    if (nt == 1) {
        const node_reg = getNodeCustomElementRegistry(ctx, node);
        const reg_matches = jsSameObj(node_reg, registry_val);
        JS_FreeValue(ctx, node_reg);
        if (reg_matches) {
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
                    defer heFree(alloc, local_s);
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
                        let is_scoped_reg = false;
                        const sc_flag = unsafe { JS_GetPropertyStr(ctx, registry_val, "_scoped") };
                        if (jsIsException(sc_flag)) {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                        } else {
                            is_scoped_reg = JS_ToBool(ctx, sc_flag) > 0;
                            JS_FreeValue(ctx, sc_flag);
                        }
                        const up_opts = JS_NewObject(ctx);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, up_opts, "tagName", def_name);
                            * = JS_SetPropertyStr(ctx, up_opts, "fireConnectedCallback", jsBool(JS_ToBool(ctx, is_conn) > 0));
                            if (is_scoped_reg) {
                                * = JS_SetPropertyStr(ctx, up_opts, "isScoped", jsBool(true));
                            }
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

        if (include_shadow) {
            const sr = unsafe { JS_GetPropertyStr(ctx, node, "_shadowRoot") };
            if (isObjectOrFunction(sr)) {
                upgradeVisitSubtree(ctx, state, registry_val, sr, true);
            }
            JS_FreeValue(ctx, sr);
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
            upgradeVisitSubtree(ctx, state, registry_val, child, include_shadow);
            JS_FreeValue(ctx, child);
        }
    }
    JS_FreeValue(ctx, kids);
}

@c fn qjs_cer_upgrade(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'upgrade' on 'CustomElementRegistry': 1 argument required.");
    }
    const root = unsafe { argv[0] };
    if (!isObjectOrFunction(root) || getPropIntOrNeg1(ctx, root, "nodeType") < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'upgrade' on 'CustomElementRegistry': parameter 1 is not of type 'Node'.");
    }
    const state = getCerState(ctx, this_val) orelse return jsUndefined();
    upgradeVisitSubtree(ctx, state, this_val, root, true);
    return jsUndefined();
}

@c fn qjs_cer_initialize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_custom_element_registry_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'initialize' on 'CustomElementRegistry': 1 argument required.");
    }
    const root = unsafe { argv[0] };
    if (!isObjectOrFunction(root) || getPropIntOrNeg1(ctx, root, "nodeType") < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'initialize' on 'CustomElementRegistry': parameter 1 is not of type 'Node'.");
    }
    const is_document = getPropIntOrNeg1(ctx, root, "nodeType") == 9;
    let is_scoped = false;
    const scoped_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_scoped") };
    if (jsIsException(scoped_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        is_scoped = JS_ToBool(ctx, scoped_val) > 0;
        JS_FreeValue(ctx, scoped_val);
    }
    if (!is_scoped && is_document) {
        return webidlThrowDOMException(ctx, "Failed to execute 'initialize' on 'CustomElementRegistry': Not a scoped CustomElementRegistry.", "NotSupportedError");
    }
    if (is_document) {
        if (global_state := getCeRealmState(ctx)) {
            if (jsSameObj(this_val, global_state.current_custom_elements)) {
                return webidlThrowDOMException(ctx, "Failed to execute 'initialize' on 'CustomElementRegistry': Global CustomElementRegistry cannot be used with initialize().", "NotSupportedError");
            }
        }
    }
    const state = getCerState(ctx, this_val) orelse return jsUndefined();
    initRegistryVisitSubtree(ctx, this_val, root);
    upgradeVisitSubtree(ctx, state, this_val, root, true);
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
    defer heFree(alloc, local_s);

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

@c fn qjs_helper_get_ce_callback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const el = unsafe { argv[0] };
    if (!isObjectOrFunction(el)) return jsUndefined();
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    const ctor = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    defer JS_FreeValue(ctx, ctor);
    if (!isObjectOrFunction(ctor)) return jsUndefined();
    const cb_name_arg = unsafe { argv[1] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, cb_name_arg, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    return getStoredLifecycleCallback(ctx, state, ctor, unsafe { @ptrCast(ptr.?) });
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
    let state_opt: (*CeRealmState)? = null;
    const el_ctor_for_state = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    if (jsIsException(el_ctor_for_state)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else {
        state_opt = getCeStateByCtor(ctx, el_ctor_for_state);
        JS_FreeValue(ctx, el_ctor_for_state);
    }
    if (state_opt == null) {
        state_opt = getCeStateFromOwnerDoc(ctx, el);
    }
    if (state_opt == null) {
        state_opt = getCeRealmState(ctx);
    }
    const state = state_opt orelse return jsUndefined();
    const alloc = std.heap.c_allocator;
    const local_s = getElementLocalLower(ctx, el, alloc) orelse return jsUndefined();
    defer heFree(alloc, local_s);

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

    const cb = jsCollGet(ctx, state.callbacks_map, ctor);
    defer JS_FreeValue(ctx, cb);
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();

    const old_v = unsafe { argv[2] };
    const new_v = unsafe { argv[3] };
    const ns_v = if (argc >= 5) unsafe { argv[4] } else jsNull();

    if (jsCollHas(ctx, state.upgrading_set, el)) {
        // HTML spec: attribute mutations while upgrading ("precustomized")
        // must not enqueue or invoke attributeChangedCallback.
        return jsUndefined();
    }

    const g_rq = JS_GetGlobalObject(ctx);
    const rq = unsafe { JS_GetPropertyStr(ctx, g_rq, "__capsurf_ce_rq") };
    if (rq.tag == JS_TAG_OBJECT) {
        const ef = unsafe { JS_GetPropertyStr(ctx, rq, "enqueueAndFlushEl") };
        if (JS_IsFunction(ctx, ef)) {
            const kstr = jsNewString(ctx, "attr");
            let eargs: [7]JSValue = [el, kstr, cb, name_arg, old_v, new_v, ns_v];
            const er = unsafe { JS_Call(ctx, ef, rq, 7, @ptrCast(&eargs[0])) };
            JS_FreeValue(ctx, kstr);
            if (jsIsException(er)) heClearExc(ctx) else JS_FreeValue(ctx, er);
            JS_FreeValue(ctx, ef);
            JS_FreeValue(ctx, rq);
            JS_FreeValue(ctx, g_rq);
            return jsUndefined();
        }
        JS_FreeValue(ctx, ef);
    }
    JS_FreeValue(ctx, rq);
    JS_FreeValue(ctx, g_rq);
    const r = jsCall4(ctx, cb, el, name_arg, old_v, new_v, ns_v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_helper_attach_internals(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const global_state = getCeRealmState(ctx) orelse return jsUndefined();
    const ctor = unsafe { JS_GetPropertyStr(ctx, this_val, "constructor") };
    defer JS_FreeValue(ctx, ctor);
    let state: *CeRealmState = global_state;
    const node_reg = getNodeCustomElementRegistry(ctx, this_val);
    if (isObjectOrFunction(node_reg)) {
        if (scoped_state := getCerState(ctx, node_reg)) {
            state = scoped_state;
        }
    }
    JS_FreeValue(ctx, node_reg);
    let def = jsCollGet(ctx, state.by_ctor_map, ctor);
    if (!isObjectOrFunction(def) && state != global_state) {
        JS_FreeValue(ctx, def);
        def = jsCollGet(ctx, global_state.by_ctor_map, ctor);
    }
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
    if (jsCollHas(ctx, global_state.internals_map, this_val)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachInternals' on 'HTMLElement': ElementInternals for the specified element was already attached.", "NotSupportedError");
    }
    const form_assoc_v = unsafe { JS_GetPropertyStr(ctx, def, "formAssociated") };
    const form_assoc = JS_ToBool(ctx, form_assoc_v) > 0;
    JS_FreeValue(ctx, form_assoc_v);
    const internals = createElementInternalsInstance(ctx, this_val, form_assoc);
    if (jsIsException(internals)) return internals;
    jsCollSet(ctx, global_state.internals_map, this_val, internals);
    if (form_assoc) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_capsurf_form_internals", JS_DupValue(ctx, internals), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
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
                    heFree(alloc, lower);
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tag_v);
    }
    if (!isObjectOrFunction(def)) {
        let is_v = unsafe { JS_GetPropertyStr(ctx, el, "_isValue") };
        if (jsIsUndefined(is_v) || jsIsNull(is_v)) {
            JS_FreeValue(ctx, is_v);
            const ga = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
            if (JS_IsFunction(ctx, ga)) {
                const k = jsNewString(ctx, "is");
                let a: [1]JSValue = [k];
                is_v = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&a[0])) };
                JS_FreeValue(ctx, k);
                if (jsIsException(is_v)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    is_v = jsNull();
                }
            } else {
                is_v = jsNull();
            }
            JS_FreeValue(ctx, ga);
        }
        if (is_v.tag == JS_TAG_STRING && JS_ToBool(ctx, is_v) > 0) {
            JS_FreeValue(ctx, def);
            def = jsCollGet(ctx, state.registry_map, is_v);
        }
        JS_FreeValue(ctx, is_v);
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
    if (argc >= 2) {
        const reg = unsafe { argv[1] };
        if (isObjectOrFunction(reg)) {
            if (st := getCerState(ctx, reg)) {
                const sdef = jsCollGet(ctx, st.registry_map, unsafe { argv[0] });
                if (!jsIsUndefined(sdef)) {
                    return sdef;
                }
                JS_FreeValue(ctx, sdef);
                return jsNull();
            }
        }
    }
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
    const ctor = unsafe { argv[0] };
    if (state := getCeRealmState(ctx)) {
        const def = jsCollGet(ctx, state.by_ctor_map, ctor);
        if (!jsIsUndefined(def)) {
            return def;
        }
        JS_FreeValue(ctx, def);
    }
    if (mapped_state := getCeStateByCtor(ctx, ctor)) {
        const def = jsCollGet(ctx, mapped_state.by_ctor_map, ctor);
        if (!jsIsUndefined(def)) {
            return def;
        }
        JS_FreeValue(ctx, def);
    }
    return jsNull();
}

@c fn qjs_get_custom_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = getCeRealmState(ctx) orelse return jsUndefined();
    return JS_DupValue(ctx, state.current_custom_elements);
}

// ============================================================================
// HTMLDialogElement & Dialog Helpers
// ============================================================================

@c fn qjs_html_dialog_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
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
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    // HTML dialog focusing steps: focus the modal dialog in its ownerDocument.
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, doc);
    if (isObjectOrFunction(doc)) {
        const prev_active = unsafe { JS_GetPropertyStr(ctx, doc, "_activeElement") };
        const already_active = heIsSameObj(prev_active, this_val);
        if (!already_active) {
            unsafe { * = JS_SetPropertyStr(ctx, doc, "_activeElement", JS_DupValue(ctx, this_val)); }
            const seq_v = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
            let seq: i32 = 0;
            if (seq_v.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &seq, seq_v) };
            JS_FreeValue(ctx, seq_v);
            unsafe { * = JS_SetPropertyStr(ctx, doc, "_focusChangeSeq", jsInt(seq +% 1)); }
            heSyncFocusedNode(ctx, global, this_val);
            if (isObjectOrFunction(prev_active)) {
                heDispatchFocusEvent(ctx, prev_active, "blur", false, this_val);
            }
            heDispatchFocusEvent(ctx, this_val, "focus", false, prev_active);
        }
        JS_FreeValue(ctx, prev_active);
    }
    return jsUndefined();
}

@c fn qjs_dialog_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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

@c fn qjs_dialog_get_closed_by(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const get_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "getAttribute") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNewString(ctx, "auto");
    const attr_s = jsNewString(ctx, "closedby");
    defer JS_FreeValue(ctx, attr_s);
    const res = jsCall1(ctx, get_fn, this_val, attr_s);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res) || jsIsNull(res) || jsIsUndefined(res)) return jsNewString(ctx, "auto");
    let raw_len: usize = 0;
    const raw_ptr = unsafe { JS_ToCStringLen2(ctx, &raw_len, res, 0) };
    if (raw_ptr == null) return jsNewString(ctx, "auto");
    defer unsafe { JS_FreeCString(ctx, raw_ptr); }
    const raw = unsafe { raw_ptr.?[0..raw_len] };
    if (std.ascii.eqlIgnoreCase(raw, "any")) return jsNewString(ctx, "any");
    if (std.ascii.eqlIgnoreCase(raw, "closerequest")) return jsNewString(ctx, "closerequest");
    if (std.ascii.eqlIgnoreCase(raw, "none")) return jsNewString(ctx, "none");
    return jsNewString(ctx, "auto");
}

@c fn qjs_dialog_set_closed_by(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, arg0);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    const set_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "setAttribute") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return jsUndefined();
    const attr_s = jsNewString(ctx, "closedby");
    defer JS_FreeValue(ctx, attr_s);
    const res = jsCall2(ctx, set_fn, this_val, attr_s, s);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_dialog_get_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const state = getCeRealmState(ctx) orelse return jsNewString(ctx, "");
    const v = jsCollGet(ctx, state.dialog_return_values, this_val);
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_dialog_set_return_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireLocalBrand(ctx, this_val, "dialog")) return webidlThrowTypeError(ctx, "Illegal invocation");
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
            const values_fn = unsafe { JS_GetPropertyStr(ctx, css_proto, "values") };
            * = unsafe { JS_DefinePropertyValue(ctx, css_proto, sym_atom, values_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
            JS_FreeAtom(ctx, sym_atom);
        }
        JS_FreeValue(ctx, sym_iter);
    }
    JS_FreeValue(ctx, sym_ctor);

    JS_SetClassProto(ctx, g_custom_state_set_class_id, JS_DupValue(ctx, css_proto));
    const css_ctor = unsafe { JS_NewCFunction2(ctx, qjs_custom_state_set_ctor, "CustomStateSet", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_ctor, css_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CustomStateSet", css_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_proto);

    // 2b. UserActivation
    if (g_user_activation_class_id == 0) {
        * = JS_NewClassID(rt, &g_user_activation_class_id);
    }
    let ua_class_def = JSClassDef {
        class_name: "UserActivation",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_user_activation_class_id, &ua_class_def);
    webidlRegisterDescriptor(g_user_activation_class_id, 0, "UserActivation");

    const ua_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ua_proto, "hasBeenActive", qjs_user_activation_get_has_been_active, null);
    webidlDefineGetterSetter(ctx, ua_proto, "isActive", qjs_user_activation_get_is_active, null);
    webidlDefineToStringTag(ctx, ua_proto, "UserActivation");

    JS_SetClassProto(ctx, g_user_activation_class_id, JS_DupValue(ctx, ua_proto));
    const ua_ctor = unsafe { JS_NewCFunction2(ctx, qjs_user_activation_ctor, "UserActivation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ua_ctor, ua_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "UserActivation", ua_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ua_proto);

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
    webidlDefineMethod(ctx, ei_proto, "setValidity", qjs_element_internals_set_validity, 0);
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
        * = unsafe { JS_DefinePropertyGetSet(ctx, ei_proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        JS_FreeAtom(ctx, atom);
    }

    let aei: usize = 0;
    while (aei < ARIA_ELEMENT_PROP_COUNT) : (aei += 1) {
        const prop_name = ARIA_ELEMENT_PROPS[aei];
        const atom = unsafe { JS_NewAtom(ctx, @ptrCast(prop_name.ptr)) };
        const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_element_internals_aria_element_getter, @ptrCast(prop_name.ptr), 0, @as(i32, @intCast(aei)), 0, @ptrCast(&dummy_fdata[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_element_internals_aria_element_setter, @ptrCast(prop_name.ptr), 1, @as(i32, @intCast(aei)), 0, @ptrCast(&dummy_fdata[0])) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, ei_proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        JS_FreeAtom(ctx, atom);
    }

    JS_SetClassProto(ctx, g_element_internals_class_id, JS_DupValue(ctx, ei_proto));
    const ei_ctor = unsafe { JS_NewCFunction2(ctx, qjs_element_internals_ctor, "ElementInternals", 0, JS_CFUNC_constructor, 0) };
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
    webidlDefineMethod(ctx, cer_proto, "initialize", qjs_cer_initialize, 1);

    JS_SetClassProto(ctx, g_custom_element_registry_class_id, JS_DupValue(ctx, cer_proto));
    const cer_ctor = unsafe { JS_NewCFunction2(ctx, qjs_custom_element_registry_ctor, "CustomElementRegistry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cer_ctor, cer_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CustomElementRegistry", cer_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cer_proto);

    // 5. Initialize CeRealmState and attach to global_obj
    const state_holder = createCeRealmStateHolder(ctx, jsUndefined());
    if (jsIsUndefined(state_holder) || jsIsException(state_holder)) return;
    const cer_inst = createCustomElementRegistryInstance(ctx, state_holder);
    let upgraded_nids = jsUndefined();
    if (sp := JS_GetOpaque(state_holder, g_ce_realm_state_class_id)) {
        const rs = unsafe { @as(*CeRealmState, @ptrCast(sp)) };
        rs.current_custom_elements = cer_inst;
        upgraded_nids = rs.upgraded_node_ids;
    } else {
        JS_FreeValue(ctx, cer_inst);
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_ce_realm_state", state_holder, 0); }

    // 5b. Allow customized built-in HTML element constructors to be subclassed via super()
    wrapBuiltinHtmlCtors(ctx, global_obj);

    // 6. Define globalThis.customElements and __capsurf_* helpers
    webidlDefineGetterSetter(ctx, global_obj, "customElements", qjs_get_custom_elements, null);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_upgradedCustomNodeIds", JS_DupValue(ctx, upgraded_nids), JS_PROP_C_W_E);
    }
    webidlDefineMethod(ctx, global_obj, "__capsurf_wrap_builtin_html_ctors", qjs_helper_wrap_builtin_html_ctors, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_isElementDefined", qjs_helper_is_element_defined, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_isValidCustomElementName", qjs_helper_is_valid_ce_name, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_hasDisabledFeature", qjs_helper_has_disabled_feature, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_getCustomElementDefinition", qjs_helper_get_ce_def, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_getCustomElementByCtor", qjs_helper_get_ce_by_ctor, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_getCustomElementCallback", qjs_helper_get_ce_callback, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_syncFaceState", qjs_helper_sync_face_state, 1);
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
    webidlDefineGetterSetter(ctx, dlg_proto, "closedBy", qjs_dialog_get_closed_by, qjs_dialog_set_closed_by);
    webidlDefineMethod(ctx, dlg_proto, "show", qjs_dialog_show, 0);
    webidlDefineMethod(ctx, dlg_proto, "showModal", qjs_dialog_show_modal, 0);
    webidlDefineMethod(ctx, dlg_proto, "close", qjs_dialog_close, 0);
    webidlDefineMethod(ctx, dlg_proto, "requestClose", qjs_dialog_request_close, 0);

    webidlDefineToStringTag(ctx, dlg_proto, "HTMLDialogElement");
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

// ============================================================================
// HTMLElement Core Extensions (Migrated from src/js/shim/element/html-element.js)
// ============================================================================

const XHTML_NS: string = "http://www.w3.org/1999/xhtml";
const SVG_NS: string = "http://www.w3.org/2000/svg";
const MATHML_NS: string = "http://www.w3.org/1998/Math/MathML";

fn heClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn heIsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn heJsValToSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        heClearExc(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const buf = heAlloc(alloc, len) orelse return null;
    if (len > 0) {
        @memcpy(buf, unsafe { ptr.?[0..len] });
    }
    return buf;
}

fn heJsValToLowerSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        heClearExc(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    let buf = heAlloc(alloc, len) orelse return null;
    const src = unsafe { ptr.?[0..len] };
    let i: usize = 0;
    while (i < len) : (i += 1) {
        buf[i] = std.ascii.toLower(src[i]);
    }
    return buf;
}

fn heIsWs(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0b || ch == 0x0c;
}

fn heTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && heIsWs(s[start])) : (start += 1) {}
    while (end > start && heIsWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn heDefineGetterSetterFlags(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
    flags: i32,
) {
    const atom = unsafe { JS_NewAtom(ctx, name) };
    defer JS_FreeAtom(ctx, atom);
    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, name, 0, JS_CFUNC_generic, 0) };
    let s_fn = jsUndefined();
    if (s := setter) {
        s_fn = unsafe { JS_NewCFunction2(ctx, s, name, 1, JS_CFUNC_generic, 0) };
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, flags | JS_PROP_ENUMERABLE);
}

fn heDefineMethodIfMissing(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    length: i32,
) {
    const existing = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    const missing = JS_ToBool(ctx, existing) <= 0 && !JS_IsFunction(ctx, existing);
    JS_FreeValue(ctx, existing);
    if (missing) {
        const f = unsafe { JS_NewCFunction2(ctx, func, name, length, JS_CFUNC_generic, 0) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, obj, name, f, JS_PROP_C_W_E); }
    }
}

fn heHasOwnPropDesc(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return false;
    const name_s = unsafe { JS_NewStringLen(ctx, name, std.mem.len(name)) };
    defer JS_FreeValue(ctx, name_s);
    const desc = jsCall2(ctx, gopd, obj_ctor, obj, name_s);
    defer JS_FreeValue(ctx, desc);
    if (jsIsException(desc)) {
        heClearExc(ctx);
        return false;
    }
    return !jsIsUndefined(desc) && !jsIsNull(desc);
}

fn heElHasAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): bool {
    if (!isObjectOrFunction(el)) return false;
    const has_fn = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const attr_s = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    defer JS_FreeValue(ctx, attr_s);
    const res = jsCall1(ctx, has_fn, el, attr_s);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn heElGetAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): JSValue {
    if (!isObjectOrFunction(el)) return jsNull();
    const get_fn = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    const attr_s = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    defer JS_FreeValue(ctx, attr_s);
    const res = jsCall1(ctx, get_fn, el, attr_s);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn heElSetAttrVal(ctx: *JSContext, el: JSValue, attr: [*:0]const u8, val: JSValue) {
    if (!isObjectOrFunction(el)) return;
    const set_fn = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const attr_s = unsafe { JS_NewStringLen(ctx, attr, std.mem.len(attr)) };
    defer JS_FreeValue(ctx, attr_s);
    const res = jsCall2(ctx, set_fn, el, attr_s, val);
    if (jsIsException(res)) heClearExc(ctx);
    JS_FreeValue(ctx, res);
}

fn heElSetAttrStr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8, val: string) {
    const val_s = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, val_s);
    heElSetAttrVal(ctx, el, attr, val_s);
}

fn heElGetTagLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!isObjectOrFunction(el)) return null;
    const ln = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    if (JS_ToBool(ctx, ln) > 0) {
        const res = heJsValToLowerSlice(ctx, ln, alloc);
        JS_FreeValue(ctx, ln);
        return res;
    }
    JS_FreeValue(ctx, ln);
    const tn = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    defer JS_FreeValue(ctx, tn);
    if (JS_ToBool(ctx, tn) > 0) {
        return heJsValToLowerSlice(ctx, tn, alloc);
    }
    return null;
}

fn heElGetTagNameFirstLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!isObjectOrFunction(el)) return null;
    const tn = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    if (JS_ToBool(ctx, tn) > 0) {
        const res = heJsValToLowerSlice(ctx, tn, alloc);
        JS_FreeValue(ctx, tn);
        return res;
    }
    JS_FreeValue(ctx, tn);
    const ln = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    defer JS_FreeValue(ctx, ln);
    if (JS_ToBool(ctx, ln) > 0) {
        return heJsValToLowerSlice(ctx, ln, alloc);
    }
    return null;
}

fn heIsXhtmlOrNoNs(ctx: *JSContext, el: JSValue): bool {
    const ns = unsafe { JS_GetPropertyStr(ctx, el, "namespaceURI") };
    defer JS_FreeValue(ctx, ns);
    if (jsIsUndefined(ns) || jsIsNull(ns)) return true;
    const alloc = std.heap.c_allocator;
    const ns_s = heJsValToSlice(ctx, ns, alloc) orelse return true;
    defer heFree(alloc, ns_s);
    if (ns_s.len == 0) return true;
    return std.mem.eql(u8, ns_s, XHTML_NS);
}

fn heIsElementDisabled(ctx: *JSContext, el: JSValue): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_isElementDisabled") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const res = jsCall1(ctx, fn_val, global, el);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

// ============================================================================
// __capsurf_notifyFileChooser
// ============================================================================

@c fn qjs_he_notify_file_chooser(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const ctrl = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!isObjectOrFunction(ctrl)) return jsUndefined();
    if (getPropIntOrNeg1(ctx, ctrl, "nodeType") != 1) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const tag = heElGetTagLower(ctx, ctrl, alloc) orelse return jsUndefined();
    defer heFree(alloc, tag);
    if (!std.mem.eql(u8, tag, "input")) return jsUndefined();

    let is_file = false;
    const get_attr_fn = unsafe { JS_GetPropertyStr(ctx, ctrl, "getAttribute") };
    if (JS_IsFunction(ctx, get_attr_fn)) {
        const type_s = jsNewString(ctx, "type");
        const attr_res = jsCall1(ctx, get_attr_fn, ctrl, type_s);
        JS_FreeValue(ctx, type_s);
        if (!jsIsException(attr_res) && JS_ToBool(ctx, attr_res) > 0) {
            if (low := heJsValToLowerSlice(ctx, attr_res, alloc)) {
                is_file = std.mem.eql(u8, low, "file");
                heFree(alloc, low);
            }
        }
        if (jsIsException(attr_res)) heClearExc(ctx);
        JS_FreeValue(ctx, attr_res);
    } else {
        const type_prop = unsafe { JS_GetPropertyStr(ctx, ctrl, "type") };
        if (JS_ToBool(ctx, type_prop) > 0) {
            if (low := heJsValToLowerSlice(ctx, type_prop, alloc)) {
                is_file = std.mem.eql(u8, low, "file");
                heFree(alloc, low);
            }
        }
        JS_FreeValue(ctx, type_prop);
    }
    JS_FreeValue(ctx, get_attr_fn);
    if (!is_file) return jsUndefined();

    const disabled_prop = unsafe { JS_GetPropertyStr(ctx, ctrl, "disabled") };
    const is_dis = JS_ToBool(ctx, disabled_prop) > 0;
    JS_FreeValue(ctx, disabled_prop);
    if (is_dis || heElHasAttr(ctx, ctrl, "disabled")) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let pending = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_pending_file_choosers") };
    if (!JS_IsArray(pending)) {
        JS_FreeValue(ctx, pending);
        pending = JS_NewArray(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_pending_file_choosers", JS_DupValue(ctx, pending)); }
    }
    defer JS_FreeValue(ctx, pending);

    const nid_val = unsafe { JS_GetPropertyStr(ctx, ctrl, "_nid") };
    let nid_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &nid_f, nid_val) < 0 || std.math.isNan(nid_f)) {
        heClearExc(ctx);
        nid_f = 0.0;
    }
    JS_FreeValue(ctx, nid_val);

    let nid: u32 = if (nid_f > 0.0 && nid_f < 4294967295.0) @as(u32, @intFromFloat(nid_f)) else 0;
    if (nid == 0) {
        const next_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_child_dom_next_id") };
        let next_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &next_f, next_val) < 0 || std.math.isNan(next_f) || next_f < 1500000.0) {
            heClearExc(ctx);
            next_f = 1500000.0;
        }
        JS_FreeValue(ctx, next_val);

        nid = @as(u32, @intFromFloat(next_f));
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_child_dom_next_id", jsFloat(next_f + 1.0)); }
        unsafe {
            if (JS_SetPropertyStr(ctx, ctrl, "_nid", jsInt(@as(i32, @intCast(nid)))) < 0) {
                heClearExc(ctx);
            }
        }

        let nodes_map = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_child_dom_nodes") };
        if (!isObjectOrFunction(nodes_map)) {
            JS_FreeValue(ctx, nodes_map);
            nodes_map = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_child_dom_nodes", JS_DupValue(ctx, nodes_map)); }
        }
        * = JS_SetPropertyUint32(ctx, nodes_map, nid, JS_DupValue(ctx, ctrl));
        JS_FreeValue(ctx, nodes_map);
    }

    const entry = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, entry, "backendNodeId", jsInt(@as(i32, @intCast(nid)))); }
    const is_multi = heElHasAttr(ctx, ctrl, "multiple") || heElHasAttr(ctx, ctrl, "webkitdirectory");
    const mode_s = jsNewString(ctx, if (is_multi) "selectMultiple" else "selectSingle");
    unsafe { * = JS_SetPropertyStr(ctx, entry, "mode", mode_s); }

    let frame_id = jsUndefined();
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, ctrl, "ownerDocument") };
    if (isObjectOrFunction(owner_doc)) {
        const def_view = unsafe { JS_GetPropertyStr(ctx, owner_doc, "defaultView") };
        if (isObjectOrFunction(def_view)) {
            const fid = unsafe { JS_GetPropertyStr(ctx, def_view, "__capsurf_frame_id") };
            if (JS_ToBool(ctx, fid) > 0) {
                frame_id = fid;
            } else {
                JS_FreeValue(ctx, fid);
            }
        }
        JS_FreeValue(ctx, def_view);
    }
    JS_FreeValue(ctx, owner_doc);
    if (jsIsUndefined(frame_id)) {
        const g_fid = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_frame_id") };
        if (JS_ToBool(ctx, g_fid) > 0) {
            frame_id = g_fid;
        } else {
            JS_FreeValue(ctx, g_fid);
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, entry, "frameId", frame_id); }

    const len_val = unsafe { JS_GetPropertyStr(ctx, pending, "length") };
    let arr_len: i32 = 0;
    * = JS_ToInt32(ctx, &arr_len, len_val);
    JS_FreeValue(ctx, len_val);
    if (arr_len < 0) arr_len = 0;
    * = JS_SetPropertyUint32(ctx, pending, @as(u32, @intCast(arr_len)), entry);

    return jsUndefined();
}

// ============================================================================
// DOMStringMap & dataset
// ============================================================================

@c fn qjs_dom_string_map_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn heHasDashLower(s: []const u8): bool {
    if (s.len < 2) return false;
    let i: usize = 0;
    while (i + 1 < s.len) : (i += 1) {
        if (s[i] == '-' && s[i + 1] >= 'a' && s[i + 1] <= 'z') return true;
    }
    return false;
}

fn heHasInvalidAttrChar(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (heIsWs(ch) || ch == 0 || ch == '/' || ch == '>' || ch == '=') return true;
    }
    return false;
}

fn hePropToDataAttr(alloc: std.mem.Allocator, prop: []const u8): ([]u8)? {
    let extra: usize = 0;
    let i: usize = 0;
    while (i < prop.len) : (i += 1) {
        if (prop[i] >= 'A' && prop[i] <= 'Z') extra += 1;
    }
    let out = heAlloc(alloc, 5 + prop.len + extra) orelse return null;
    @memcpy(out[0..5], "data-");
    let pos: usize = 5;
    i = 0;
    while (i < prop.len) : (i += 1) {
        const ch = prop[i];
        if (ch >= 'A' && ch <= 'Z') {
            out[pos] = '-';
            out[pos + 1] = ch + 32;
            pos += 2;
        } else {
            out[pos] = ch;
            pos += 1;
        }
    }
    return out;
}

fn heAttrNameToDatasetProp(alloc: std.mem.Allocator, attr: []const u8): ([]u8)? {
    if (attr.len < 5) return null;
    if (!std.mem.eql(u8, attr[0..5], "data-")) return null;
    let i: usize = 0;
    while (i < attr.len) : (i += 1) {
        if (attr[i] >= 'A' && attr[i] <= 'Z') return null;
    }
    const raw = attr[5..attr.len];
    let out = heAlloc(alloc, raw.len) orelse return null;
    let pos: usize = 0;
    i = 0;
    while (i < raw.len) : (i += 1) {
        if (raw[i] == '-' && i + 1 < raw.len && raw[i + 1] >= 'a' && raw[i + 1] <= 'z') {
            out[pos] = raw[i + 1] - 32;
            pos += 1;
            i += 1;
        } else {
            out[pos] = raw[i];
            pos += 1;
        }
    }
    const trimmed = unsafe { alloc.realloc(out, pos) } catch return out[0..pos];
    return trimmed;
}

fn heDatasetNsCall(ctx: *JSContext, el: JSValue, ns_method: [*:0]const u8, fallback_method: [*:0]const u8, attr: JSValue, val: JSValue?): JSValue {
    const ns_fn = unsafe { JS_GetPropertyStr(ctx, el, ns_method) };
    if (JS_IsFunction(ctx, ns_fn)) {
        defer JS_FreeValue(ctx, ns_fn);
        if (v := val) {
            let args: [3]JSValue = [jsNull(), attr, v];
            return unsafe { JS_Call(ctx, ns_fn, el, 3, @ptrCast(&args)) };
        }
        let args: [2]JSValue = [jsNull(), attr];
        return unsafe { JS_Call(ctx, ns_fn, el, 2, @ptrCast(&args)) };
    }
    JS_FreeValue(ctx, ns_fn);
    const fb_fn = unsafe { JS_GetPropertyStr(ctx, el, fallback_method) };
    defer JS_FreeValue(ctx, fb_fn);
    if (!JS_IsFunction(ctx, fb_fn)) return jsNull();
    if (v := val) {
        return jsCall2(ctx, fb_fn, el, attr, v);
    }
    return jsCall1(ctx, fb_fn, el, attr);
}

fn heDatasetHasNS(ctx: *JSContext, el: JSValue, kebab_s: []const u8): bool {
    const attr = jsNewString(ctx, kebab_s);
    defer JS_FreeValue(ctx, attr);
    const res = heDatasetNsCall(ctx, el, "hasAttributeNS", "hasAttribute", attr, null);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn heDatasetGetNS(ctx: *JSContext, el: JSValue, kebab_s: []const u8): JSValue {
    const attr = jsNewString(ctx, kebab_s);
    defer JS_FreeValue(ctx, attr);
    const res = heDatasetNsCall(ctx, el, "getAttributeNS", "getAttribute", attr, null);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn heDatasetSetNS(ctx: *JSContext, el: JSValue, kebab_s: []const u8, val: JSValue): bool {
    const attr = jsNewString(ctx, kebab_s);
    defer JS_FreeValue(ctx, attr);
    const res = heDatasetNsCall(ctx, el, "setAttributeNS", "setAttribute", attr, val);
    if (jsIsException(res)) {
        return false;
    }
    JS_FreeValue(ctx, res);
    return true;
}

fn heDatasetRemNS(ctx: *JSContext, el: JSValue, kebab_s: []const u8) {
    const attr = jsNewString(ctx, kebab_s);
    defer JS_FreeValue(ctx, attr);
    const res = heDatasetNsCall(ctx, el, "removeAttributeNS", "removeAttribute", attr, null);
    if (jsIsException(res)) heClearExc(ctx);
    JS_FreeValue(ctx, res);
}

fn heReflectGet(ctx: *JSContext, target: JSValue, prop: JSValue, receiver: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const refl = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, refl, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [3]JSValue = [target, prop, receiver];
    return unsafe { JS_Call(ctx, get_fn, refl, 3, @ptrCast(&args)) };
}

fn heInDOMStringMapProto(ctx: *JSContext, prop: JSValue): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const dsm = unsafe { JS_GetPropertyStr(ctx, global, "DOMStringMap") };
    defer JS_FreeValue(ctx, dsm);
    const proto = unsafe { JS_GetPropertyStr(ctx, dsm, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (!isObjectOrFunction(proto)) return false;
    const atom = JS_ValueToAtom(ctx, prop);
    defer JS_FreeAtom(ctx, atom);
    const r = JS_HasProperty(ctx, proto, atom);
    return r > 0;
}

@c fn qjs_he_dataset_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 3) return jsUndefined();
    const el = unsafe { func_data[0] };
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const receiver = unsafe { argv[2] };
    if (prop.tag != JS_TAG_STRING) {
        return heReflectGet(ctx, target, prop, receiver);
    }
    const alloc = std.heap.c_allocator;
    const prop_s = heJsValToSlice(ctx, prop, alloc) orelse return jsUndefined();
    defer heFree(alloc, prop_s);
    const kebab = hePropToDataAttr(alloc, prop_s) orelse return jsUndefined();
    defer heFree(alloc, kebab);

    if (heInDOMStringMapProto(ctx, prop) && !heDatasetHasNS(ctx, el, kebab)) {
        return heReflectGet(ctx, target, prop, receiver);
    }
    if (heHasDashLower(prop_s)) return jsUndefined();
    const v = heDatasetGetNS(ctx, el, kebab);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsUndefined();
    }
    return v;
}

@c fn qjs_he_dataset_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 3) return jsBool(true);
    const el = unsafe { func_data[0] };
    const prop = unsafe { argv[1] };
    const value = unsafe { argv[2] };
    if (prop.tag != JS_TAG_STRING) return jsBool(true);

    const alloc = std.heap.c_allocator;
    const prop_s = heJsValToSlice(ctx, prop, alloc) orelse return jsBool(true);
    defer heFree(alloc, prop_s);

    if (heHasDashLower(prop_s)) {
        const msg = std.fmt.allocPrint(alloc, "Failed to set the '{s}' property on 'DOMStringMap': '{s}' is not a valid property name.", .{ prop_s, prop_s }) catch "Invalid property name";
        defer if (msg.len > 21) heFree(alloc, msg);
        return webidlThrowDOMException(ctx, msg, "SyntaxError");
    }
    const kebab = hePropToDataAttr(alloc, prop_s) orelse return jsBool(true);
    defer heFree(alloc, kebab);
    if (heHasInvalidAttrChar(kebab)) {
        const msg = std.fmt.allocPrint(alloc, "Failed to set the '{s}' property on 'DOMStringMap': '{s}' is not a valid attribute name.", .{ prop_s, kebab }) catch "Invalid attribute name";
        defer if (msg.len > 22) heFree(alloc, msg);
        return webidlThrowDOMException(ctx, msg, "InvalidCharacterError");
    }
    const str_val = jsToStringValue(ctx, value);
    if (jsIsException(str_val)) return str_val;
    defer JS_FreeValue(ctx, str_val);
    if (!heDatasetSetNS(ctx, el, kebab, str_val)) {
        return jsException();
    }
    return jsBool(true);
}

@c fn qjs_he_dataset_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsBool(true);
    const el = unsafe { func_data[0] };
    const prop = unsafe { argv[1] };
    if (prop.tag != JS_TAG_STRING) return jsBool(true);

    const alloc = std.heap.c_allocator;
    const prop_s = heJsValToSlice(ctx, prop, alloc) orelse return jsBool(true);
    defer heFree(alloc, prop_s);
    if (heHasDashLower(prop_s)) return jsBool(true);
    const kebab = hePropToDataAttr(alloc, prop_s) orelse return jsBool(true);
    defer heFree(alloc, kebab);
    if (heDatasetHasNS(ctx, el, kebab)) {
        heDatasetRemNS(ctx, el, kebab);
    }
    return jsBool(true);
}

@c fn qjs_he_dataset_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsBool(false);
    const el = unsafe { func_data[0] };
    const prop = unsafe { argv[1] };
    if (prop.tag != JS_TAG_STRING) return jsBool(false);

    const alloc = std.heap.c_allocator;
    const prop_s = heJsValToSlice(ctx, prop, alloc) orelse return jsBool(false);
    defer heFree(alloc, prop_s);
    if (heHasDashLower(prop_s)) return jsBool(false);
    const kebab = hePropToDataAttr(alloc, prop_s) orelse return jsBool(false);
    defer heFree(alloc, kebab);
    if (heDatasetHasNS(ctx, el, kebab)) return jsBool(true);
    return jsBool(heInDOMStringMapProto(ctx, prop));
}

@c fn qjs_he_dataset_own_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const keys = JS_NewArray(ctx);
    if (!isObjectOrFunction(el)) return keys;

    const attrs = unsafe { JS_GetPropertyStr(ctx, el, "attributes") };
    defer JS_FreeValue(ctx, attrs);
    if (!isObjectOrFunction(attrs)) return keys;

    const len_val = unsafe { JS_GetPropertyStr(ctx, attrs, "length") };
    let attr_len: i32 = 0;
    * = JS_ToInt32(ctx, &attr_len, len_val);
    JS_FreeValue(ctx, len_val);

    const alloc = std.heap.c_allocator;
    let out_idx: u32 = 0;
    let i: i32 = 0;
    while (i < attr_len) : (i += 1) {
        const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
        if (isObjectOrFunction(a)) {
            const ns = unsafe { JS_GetPropertyStr(ctx, a, "namespaceURI") };
            const has_ns = !jsIsNull(ns) && !jsIsUndefined(ns);
            JS_FreeValue(ctx, ns);
            if (!has_ns) {
                const name_val = unsafe { JS_GetPropertyStr(ctx, a, "name") };
                if (name_val.tag == JS_TAG_STRING) {
                    if (name_s := heJsValToSlice(ctx, name_val, alloc)) {
                        if (prop_s := heAttrNameToDatasetProp(alloc, name_s)) {
                            * = JS_SetPropertyUint32(ctx, keys, out_idx, jsNewString(ctx, prop_s));
                            out_idx += 1;
                            heFree(alloc, prop_s);
                        }
                        heFree(alloc, name_s);
                    }
                }
                JS_FreeValue(ctx, name_val);
            }
        }
        JS_FreeValue(ctx, a);
    }
    return keys;
}

@c fn qjs_he_dataset_get_own_desc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const el = unsafe { func_data[0] };
    const prop = unsafe { argv[1] };
    if (prop.tag != JS_TAG_STRING) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const prop_s = heJsValToSlice(ctx, prop, alloc) orelse return jsUndefined();
    defer heFree(alloc, prop_s);
    if (heHasDashLower(prop_s)) return jsUndefined();
    const kebab = hePropToDataAttr(alloc, prop_s) orelse return jsUndefined();
    defer heFree(alloc, kebab);
    if (!heDatasetHasNS(ctx, el, kebab)) return jsUndefined();

    const desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, desc, "value", heDatasetGetNS(ctx, el, kebab));
        * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
    }
    return desc;
}

fn heCreateDatasetProxy(ctx: *JSContext, el: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const target = JS_NewObject(ctx);
    const dsm = unsafe { JS_GetPropertyStr(ctx, global, "DOMStringMap") };
    if (isObjectOrFunction(dsm)) {
        const dsm_proto = unsafe { JS_GetPropertyStr(ctx, dsm, "prototype") };
        if (isObjectOrFunction(dsm_proto)) {
            * = JS_SetPrototype(ctx, target, dsm_proto);
        }
        JS_FreeValue(ctx, dsm_proto);
    }
    JS_FreeValue(ctx, dsm);

    const handler = JS_NewObject(ctx);
    let fdata: [1]JSValue = [el];
    unsafe {
        * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunctionData2(ctx, qjs_he_dataset_get, "get", 3, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunctionData2(ctx, qjs_he_dataset_set, "set", 3, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, handler, "deleteProperty", JS_NewCFunctionData2(ctx, qjs_he_dataset_delete, "deleteProperty", 2, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunctionData2(ctx, qjs_he_dataset_has, "has", 2, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, handler, "ownKeys", JS_NewCFunctionData2(ctx, qjs_he_dataset_own_keys, "ownKeys", 0, 0, 1, @ptrCast(&fdata[0])));
        * = JS_SetPropertyStr(ctx, handler, "getOwnPropertyDescriptor", JS_NewCFunctionData2(ctx, qjs_he_dataset_get_own_desc, "getOwnPropertyDescriptor", 2, 0, 1, @ptrCast(&fdata[0])));
    }

    const proxy_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Proxy") };
    defer JS_FreeValue(ctx, proxy_ctor);
    let args: [2]JSValue = [target, handler];
    const proxy = unsafe { JS_CallConstructor(ctx, proxy_ctor, 2, @ptrCast(&args)) };
    JS_FreeValue(ctx, target);
    JS_FreeValue(ctx, handler);
    return proxy;
}

fn heRequireElementBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const has_own_ctor = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (has_own_ctor < 0) {
        heClearExc(ctx);
        return false;
    }
    if (has_own_ctor > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return false;
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        heClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        heClearExc(ctx);
        return false;
    }
    return nt == 1;
}

fn heRequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (!heRequireElementBrand(ctx, this_val)) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        heClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        heClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

@c fn qjs_he_get_dataset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ns = unsafe { JS_GetPropertyStr(ctx, this_val, "namespaceURI") };
    if (!jsIsUndefined(ns) && !jsIsNull(ns)) {
        const alloc = std.heap.c_allocator;
        let ok_ns = false;
        if (ns_s := heJsValToSlice(ctx, ns, alloc)) {
            ok_ns = ns_s.len == 0 || std.mem.eql(u8, ns_s, XHTML_NS) || std.mem.eql(u8, ns_s, SVG_NS) || std.mem.eql(u8, ns_s, MATHML_NS);
            heFree(alloc, ns_s);
        }
        JS_FreeValue(ctx, ns);
        if (!ok_ns) return jsUndefined();
    } else {
        JS_FreeValue(ctx, ns);
    }

    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_datasetProxy") };
    if (JS_ToBool(ctx, cached) > 0) {
        return cached;
    }
    JS_FreeValue(ctx, cached);

    const proxy = heCreateDatasetProxy(ctx, this_val);
    if (!jsIsException(proxy)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_datasetProxy", JS_DupValue(ctx, proxy)); }
    }
    return proxy;
}

// ============================================================================
// HTMLElement Properties: inert, translate, hidden, tabIndex, spellcheck,
// title, lang, dir, contentEditable, isContentEditable, writingSuggestions
// ============================================================================

@c fn qjs_he_get_inert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(heElHasAttr(ctx, this_val, "inert"));
}

@c fn qjs_he_set_inert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_ToBool(ctx, v) > 0) {
        heElSetAttrStr(ctx, this_val, "inert", "");
    } else {
        callElRemoveAttr(ctx, this_val, "inert");
    }
    return jsUndefined();
}

@c fn qjs_he_get_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, this_val);
    while (isObjectOrFunction(cur) && getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
        if (heIsXhtmlOrNoNs(ctx, cur)) {
            if (heElHasAttr(ctx, cur, "translate")) {
                const raw = heElGetAttr(ctx, cur, "translate");
                if (jsIsNull(raw) || jsIsUndefined(raw)) {
                    JS_FreeValue(ctx, raw);
                    JS_FreeValue(ctx, cur);
                    return jsBool(true);
                }
                const low = heJsValToLowerSlice(ctx, raw, alloc);
                JS_FreeValue(ctx, raw);
                if (ls := low) {
                    const is_empty_or_yes = ls.len == 0 || std.mem.eql(u8, ls, "yes");
                    const is_no = std.mem.eql(u8, ls, "no");
                    heFree(alloc, ls);
                    if (is_empty_or_yes) {
                        JS_FreeValue(ctx, cur);
                        return jsBool(true);
                    }
                    if (is_no) {
                        JS_FreeValue(ctx, cur);
                        return jsBool(false);
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(true);
}

@c fn qjs_he_set_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    heElSetAttrStr(ctx, this_val, "translate", if (JS_ToBool(ctx, v) > 0) "yes" else "no");
    return jsUndefined();
}

@c fn qjs_he_get_hidden(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(heElHasAttr(ctx, this_val, "hidden"));
}

@c fn qjs_he_set_hidden(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_ToBool(ctx, v) > 0) {
        heElSetAttrStr(ctx, this_val, "hidden", "");
    } else {
        callElRemoveAttr(ctx, this_val, "hidden");
    }
    return jsUndefined();
}

@c fn qjs_he_get_heading_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const v = heElGetAttr(ctx, this_val, "headingoffset");
    if (!jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := heJsValToSlice(ctx, v, alloc)) {
            const parsed = heParseLeadingInt(s);
            heFree(alloc, s);
            if (n := parsed) {
                JS_FreeValue(ctx, v);
                if (n <= 0.0) return jsInt(0);
                if (n >= 9.0) return jsInt(9);
                return jsInt(@as(i32, @intFromFloat(n)));
            }
        }
    }
    JS_FreeValue(ctx, v);
    return jsInt(0);
}

@c fn qjs_he_set_heading_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let iv: i32 = 0;
    if (JS_ToInt32(ctx, &iv, v) < 0) return jsException();
    const uv = @as(u32, @bitCast(iv));
    const clamped: u32 = if (uv > 9) 9 else uv;
    let ds: string = "0";
    if (clamped == 1) {
        ds = "1";
    } else if (clamped == 2) {
        ds = "2";
    } else if (clamped == 3) {
        ds = "3";
    } else if (clamped == 4) {
        ds = "4";
    } else if (clamped == 5) {
        ds = "5";
    } else if (clamped == 6) {
        ds = "6";
    } else if (clamped == 7) {
        ds = "7";
    } else if (clamped == 8) {
        ds = "8";
    } else if (clamped == 9) {
        ds = "9";
    }
    heElSetAttrStr(ctx, this_val, "headingoffset", ds);
    return jsUndefined();
}

@c fn qjs_he_get_heading_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(heElHasAttr(ctx, this_val, "headingreset"));
}

@c fn qjs_he_set_heading_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_ToBool(ctx, v) > 0) {
        heElSetAttrStr(ctx, this_val, "headingreset", "");
    } else {
        callElRemoveAttr(ctx, this_val, "headingreset");
    }
    return jsUndefined();
}

fn heParseLeadingInt(s: []const u8): f64? {
    let i: usize = 0;
    while (i < s.len && heIsWs(s[i])) : (i += 1) {}
    if (i >= s.len) return null;
    let neg = false;
    if (s[i] == '-') {
        neg = true;
        i += 1;
    } else if (s[i] == '+') {
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') return null;
    let acc: f64 = 0.0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        acc = acc * 10.0 + @as(f64, @floatFromInt(s[i] - '0'));
    }
    if (acc == 0.0) return 0.0;
    return if (neg) -acc else acc;
}

@c fn qjs_he_get_tab_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const v = heElGetAttr(ctx, this_val, "tabindex");
    if (!jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := heJsValToSlice(ctx, v, alloc)) {
            const parsed = heParseLeadingInt(s);
            heFree(alloc, s);
            if (n := parsed) {
                JS_FreeValue(ctx, v);
                if (n == 0.0) return jsInt(0);
                if (n >= -2147483648.0 && n <= 2147483647.0) {
                    return jsInt(@as(i32, @intFromFloat(n)));
                }
                return jsFloat(n);
            }
        }
    }
    JS_FreeValue(ctx, v);

    if (tag := heElGetTagLower(ctx, this_val, alloc)) {
        defer heFree(alloc, tag);
        if (std.mem.eql(u8, tag, "input") ||
            std.mem.eql(u8, tag, "button") ||
            std.mem.eql(u8, tag, "a") ||
            std.mem.eql(u8, tag, "area") ||
            std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "textarea") ||
            std.mem.eql(u8, tag, "iframe")) {
            return jsInt(0);
        }
    }
    return jsInt(-1);
}

@c fn qjs_he_set_tab_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, v) < 0) {
        heClearExc(ctx);
        n = 0;
    }
    let buf: [32]u8 = [0; 32];
    const s = std.fmt.bufPrint(&buf, "{d}", .{ n }) catch "0";
    heElSetAttrStr(ctx, this_val, "tabindex", s);
    return jsUndefined();
}

@c fn qjs_he_get_spellcheck(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, this_val);
    while (isObjectOrFunction(cur) && getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
        const v = heElGetAttr(ctx, cur, "spellcheck");
        if (!jsIsNull(v) && !jsIsUndefined(v)) {
            const low = heJsValToLowerSlice(ctx, v, alloc);
            JS_FreeValue(ctx, v);
            if (ls := low) {
                const is_false = std.mem.eql(u8, ls, "false");
                const is_true = ls.len == 0 || std.mem.eql(u8, ls, "true");
                heFree(alloc, ls);
                if (is_false) {
                    JS_FreeValue(ctx, cur);
                    return jsBool(false);
                }
                if (is_true) {
                    JS_FreeValue(ctx, cur);
                    return jsBool(true);
                }
            }
            break;
        }
        JS_FreeValue(ctx, v);
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(true);
}

@c fn qjs_he_set_spellcheck(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    heElSetAttrStr(ctx, this_val, "spellcheck", if (JS_ToBool(ctx, v) > 0) "true" else "false");
    return jsUndefined();
}

fn heGetAttrOrEmpty(ctx: *JSContext, this_val: JSValue, attr: [*:0]const u8): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = heElGetAttr(ctx, this_val, attr);
    if (JS_ToBool(ctx, v) > 0) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

fn heSetAttrStringified(ctx: *JSContext, this_val: JSValue, attr: [*:0]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, v);
    if (jsIsException(s)) return s;
    defer JS_FreeValue(ctx, s);
    heElSetAttrVal(ctx, this_val, attr, s);
    return jsUndefined();
}

@c fn qjs_he_get_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return heGetAttrOrEmpty(ctx, this_val, "title");
}

@c fn qjs_he_set_title(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "title", argc, argv);
}

@c fn qjs_he_get_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return heGetAttrOrEmpty(ctx, this_val, "lang");
}

@c fn qjs_he_set_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "lang", argc, argv);
}

@c fn qjs_he_get_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "dir");
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, raw, alloc);
    JS_FreeValue(ctx, raw);
    if (ls := low) {
        defer heFree(alloc, ls);
        if (std.mem.eql(u8, ls, "ltr")) return jsNewString(ctx, "ltr");
        if (std.mem.eql(u8, ls, "rtl")) return jsNewString(ctx, "rtl");
        if (std.mem.eql(u8, ls, "auto")) return jsNewString(ctx, "auto");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_he_set_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "dir", argc, argv);
}

@c fn qjs_he_get_autofocus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(heElHasAttr(ctx, this_val, "autofocus"));
}

@c fn qjs_he_set_autofocus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_ToBool(ctx, v) > 0) {
        heElSetAttrStr(ctx, this_val, "autofocus", "");
    } else {
        callElRemoveAttr(ctx, this_val, "autofocus");
    }
    return jsUndefined();
}

@c fn qjs_he_get_access_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return heGetAttrOrEmpty(ctx, this_val, "accesskey");
}

@c fn qjs_he_set_access_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "accesskey", argc, argv);
}

@c fn qjs_he_get_access_key_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "accesskey");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, raw, 0);
    if (rptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, rptr);
    const s = unsafe { rptr.?[0..rlen] };
    if (s.len == 0) return jsNewString(ctx, "");
    // Valid single-key accesskey: exactly one non-ASCII-whitespace Unicode code point (no spaces).
    const first = s[0];
    if (first == ' ' || first == '\t' || first == '\n' || first == '\r' || first == 0x0C) {
        return jsNewString(ctx, "");
    }
    const seq_len = std.unicode.utf8ByteSequenceLength(first) catch return jsNewString(ctx, "");
    if (seq_len != s.len) return jsNewString(ctx, "");
    let buf: [16]u8 = [0; 16];
    const prefix = "Alt+";
    if (prefix.len + s.len > buf.len) return jsNewString(ctx, "");
    std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
    std.mem.copyForwards(u8, buf[prefix.len .. prefix.len + s.len], s);
    return jsNewString(ctx, buf[0 .. prefix.len + s.len]);
}

@c fn qjs_he_get_nonce(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (this_val.tag == JS_TAG_OBJECT) {
        const stored = JS_GetPropertyStr(ctx, this_val, "_cryptographicNonce");
        if (stored.tag == JS_TAG_STRING) return stored;
        JS_FreeValue(ctx, stored);
    }
    return heGetAttrOrEmpty(ctx, this_val, "nonce");
}

@c fn qjs_he_set_nonce(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = jsToStringValue(ctx, v);
    if (jsIsException(s)) return s;
    if (this_val.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, this_val, "_cryptographicNonce", s, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    } else {
        JS_FreeValue(ctx, s);
    }
    return jsUndefined();
}

@c fn qjs_he_get_input_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "inputmode");
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, raw, alloc);
    JS_FreeValue(ctx, raw);
    if (ls := low) {
        defer heFree(alloc, ls);
        if (std.mem.eql(u8, ls, "none")) return jsNewString(ctx, "none");
        if (std.mem.eql(u8, ls, "text")) return jsNewString(ctx, "text");
        if (std.mem.eql(u8, ls, "tel")) return jsNewString(ctx, "tel");
        if (std.mem.eql(u8, ls, "url")) return jsNewString(ctx, "url");
        if (std.mem.eql(u8, ls, "email")) return jsNewString(ctx, "email");
        if (std.mem.eql(u8, ls, "numeric")) return jsNewString(ctx, "numeric");
        if (std.mem.eql(u8, ls, "decimal")) return jsNewString(ctx, "decimal");
        if (std.mem.eql(u8, ls, "search")) return jsNewString(ctx, "search");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_he_set_input_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "inputmode", argc, argv);
}

@c fn qjs_he_get_autocapitalize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "autocapitalize");
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, raw, alloc);
    JS_FreeValue(ctx, raw);
    if (ls := low) {
        defer heFree(alloc, ls);
        if (std.mem.eql(u8, ls, "none") || std.mem.eql(u8, ls, "off")) return jsNewString(ctx, "none");
        if (std.mem.eql(u8, ls, "sentences") || std.mem.eql(u8, ls, "on")) return jsNewString(ctx, "sentences");
        if (std.mem.eql(u8, ls, "words")) return jsNewString(ctx, "words");
        if (std.mem.eql(u8, ls, "characters")) return jsNewString(ctx, "characters");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_he_set_autocapitalize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "autocapitalize", argc, argv);
}

@c fn qjs_he_get_autocorrect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "autocorrect");
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsBool(true);
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, raw, alloc);
    JS_FreeValue(ctx, raw);
    if (ls := low) {
        const is_off = std.mem.eql(u8, ls, "off");
        heFree(alloc, ls);
        if (is_off) return jsBool(false);
    }
    return jsBool(true);
}

@c fn qjs_he_set_autocorrect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    heElSetAttrStr(ctx, this_val, "autocorrect", if (JS_ToBool(ctx, v) > 0) "on" else "off");
    return jsUndefined();
}

@c fn qjs_he_get_enter_key_hint(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = heElGetAttr(ctx, this_val, "enterkeyhint");
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, raw, alloc);
    JS_FreeValue(ctx, raw);
    if (ls := low) {
        defer heFree(alloc, ls);
        if (std.mem.eql(u8, ls, "enter")) return jsNewString(ctx, "enter");
        if (std.mem.eql(u8, ls, "done")) return jsNewString(ctx, "done");
        if (std.mem.eql(u8, ls, "go")) return jsNewString(ctx, "go");
        if (std.mem.eql(u8, ls, "next")) return jsNewString(ctx, "next");
        if (std.mem.eql(u8, ls, "previous")) return jsNewString(ctx, "previous");
        if (std.mem.eql(u8, ls, "search")) return jsNewString(ctx, "search");
        if (std.mem.eql(u8, ls, "send")) return jsNewString(ctx, "send");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_he_set_enter_key_hint(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "enterkeyhint", argc, argv);
}

@c fn qjs_he_get_content_editable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (heElHasAttr(ctx, this_val, "contenteditable")) {
        const raw = heElGetAttr(ctx, this_val, "contenteditable");
        if (jsIsNull(raw) || jsIsUndefined(raw)) {
            JS_FreeValue(ctx, raw);
            return jsNewString(ctx, "true");
        }
        const alloc = std.heap.c_allocator;
        const low = heJsValToLowerSlice(ctx, raw, alloc);
        JS_FreeValue(ctx, raw);
        if (ls := low) {
            defer heFree(alloc, ls);
            if (ls.len == 0 || std.mem.eql(u8, ls, "true")) return jsNewString(ctx, "true");
            if (std.mem.eql(u8, ls, "false")) return jsNewString(ctx, "false");
            if (std.mem.eql(u8, ls, "plaintext-only")) return jsNewString(ctx, "plaintext-only");
        }
    }
    return jsNewString(ctx, "inherit");
}

@c fn qjs_he_set_content_editable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    const raw_s = heJsValToSlice(ctx, v, alloc) orelse return jsUndefined();
    defer heFree(alloc, raw_s);
    const low = heJsValToLowerSlice(ctx, v, alloc) orelse return jsUndefined();
    defer heFree(alloc, low);

    if (std.mem.eql(u8, low, "inherit")) {
        callElRemoveAttr(ctx, this_val, "contenteditable");
        return jsUndefined();
    }
    if (std.mem.eql(u8, low, "true") || std.mem.eql(u8, low, "false") || std.mem.eql(u8, low, "plaintext-only")) {
        heElSetAttrStr(ctx, this_val, "contenteditable", low);
        return jsUndefined();
    }
    const msg = std.fmt.allocPrint(alloc, "Failed to set the 'contentEditable' property on 'HTMLElement': The value provided ('{s}') is not one of 'true', 'false', 'plaintext-only', or 'inherit'.", .{ raw_s }) catch "Invalid contentEditable value";
    defer if (msg.len > 30) heFree(alloc, msg);
    return webidlThrowDOMException(ctx, msg, "SyntaxError");
}

fn heIsDesignModeOn(ctx: *JSContext, doc: JSValue): bool {
    const dm = unsafe { JS_GetPropertyStr(ctx, doc, "designMode") };
    defer JS_FreeValue(ctx, dm);
    if (jsIsUndefined(dm) || jsIsNull(dm)) return false;
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, dm, alloc) orelse return false;
    defer heFree(alloc, low);
    return std.mem.eql(u8, low, "on");
}

fn heCheckIsContentEditable(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    if (!heIsXhtmlOrNoNs(ctx, el)) return false;
    const alloc = std.heap.c_allocator;

    let cur = JS_DupValue(ctx, el);
    while (isObjectOrFunction(cur)) {
        const nt = getPropIntOrNeg1(ctx, cur, "nodeType");
        if (nt == 1 && heIsXhtmlOrNoNs(ctx, cur) && heElHasAttr(ctx, cur, "contenteditable")) {
            const raw = heElGetAttr(ctx, cur, "contenteditable");
            if (jsIsNull(raw) || jsIsUndefined(raw)) {
                JS_FreeValue(ctx, raw);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const low = heJsValToLowerSlice(ctx, raw, alloc);
            JS_FreeValue(ctx, raw);
            if (ls := low) {
                const is_false = std.mem.eql(u8, ls, "false");
                const is_true = ls.len == 0 || std.mem.eql(u8, ls, "true") || std.mem.eql(u8, ls, "plaintext-only");
                heFree(alloc, ls);
                if (is_false) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                if (is_true) {
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
        }
        if (nt == 9) {
            const dm_on = heIsDesignModeOn(ctx, cur);
            JS_FreeValue(ctx, cur);
            return dm_on;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    let doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        const global = JS_GetGlobalObject(ctx);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
        JS_FreeValue(ctx, global);
    }
    defer JS_FreeValue(ctx, doc);
    if (isObjectOrFunction(doc) && heIsDesignModeOn(ctx, doc)) return true;
    return false;
}

@c fn qjs_he_get_is_content_editable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(heCheckIsContentEditable(ctx, this_val));
}

@c fn qjs_he_get_writing_suggestions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, this_val);
    while (isObjectOrFunction(cur) && getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
        if (heElHasAttr(ctx, cur, "writingsuggestions")) {
            const raw = heElGetAttr(ctx, cur, "writingsuggestions");
            let is_false = false;
            if (!jsIsNull(raw) && !jsIsUndefined(raw)) {
                if (ls := heJsValToLowerSlice(ctx, raw, alloc)) {
                    is_false = std.mem.eql(u8, ls, "false");
                    heFree(alloc, ls);
                }
            }
            JS_FreeValue(ctx, raw);
            JS_FreeValue(ctx, cur);
            return jsNewString(ctx, if (is_false) "false" else "true");
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNewString(ctx, "true");
}

@c fn qjs_he_set_writing_suggestions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return heSetAttrStringified(ctx, this_val, "writingsuggestions", argc, argv);
}

// ============================================================================
// HTMLElement Methods: click, focus, blur
// ============================================================================

@c fn qjs_he_click(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    if (tag := heElGetTagNameFirstLower(ctx, this_val, alloc)) {
        const is_ctrl = std.mem.eql(u8, tag, "button") ||
            std.mem.eql(u8, tag, "input") ||
            std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "textarea");
        heFree(alloc, tag);
        if (is_ctrl && heIsElementDisabled(ctx, this_val)) {
            return jsUndefined();
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let click_ctor = jsUndefined();
    const ne = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_nativeEvents") };
    if (isObjectOrFunction(ne)) {
        click_ctor = unsafe { JS_GetPropertyStr(ctx, ne, "PointerEvent") };
        if (!JS_IsFunction(ctx, click_ctor)) {
            JS_FreeValue(ctx, click_ctor);
            click_ctor = unsafe { JS_GetPropertyStr(ctx, ne, "MouseEvent") };
        }
    }
    JS_FreeValue(ctx, ne);
    if (!JS_IsFunction(ctx, click_ctor)) {
        JS_FreeValue(ctx, click_ctor);
        click_ctor = unsafe { JS_GetPropertyStr(ctx, global, "PointerEvent") };
    }
    if (!JS_IsFunction(ctx, click_ctor)) {
        JS_FreeValue(ctx, click_ctor);
        click_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MouseEvent") };
    }
    defer JS_FreeValue(ctx, click_ctor);

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "pointerId", jsInt(-1));
        * = JS_SetPropertyStr(ctx, init_obj, "pointerType", jsNewString(ctx, ""));
    }
    const type_s = jsNewString(ctx, "click");
    let ctor_args: [2]JSValue = [type_s, init_obj];
    const evt = unsafe { JS_CallConstructor(ctx, click_ctor, 2, @ptrCast(&ctor_args)) };
    JS_FreeValue(ctx, type_s);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(evt)) return evt;
    defer JS_FreeValue(ctx, evt);

    const disp_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        const disp_res = jsCall1(ctx, disp_fn, this_val, evt);
        if (jsIsException(disp_res)) return disp_res;
        JS_FreeValue(ctx, disp_res);
    }

    const def_prev = unsafe { JS_GetPropertyStr(ctx, evt, "defaultPrevented") };
    const is_prev = JS_ToBool(ctx, def_prev) > 0;
    JS_FreeValue(ctx, def_prev);

    const act_handled = unsafe { JS_GetPropertyStr(ctx, evt, "_activationHandled") };
    const is_act = JS_ToBool(ctx, act_handled) > 0;
    JS_FreeValue(ctx, act_handled);

    if (!is_prev && !is_act) {
        let handled_iframe_anchor = false;
        if (anchor_tag := heElGetTagNameFirstLower(ctx, this_val, alloc)) {
            const is_anchor = std.mem.eql(u8, anchor_tag, "a") || std.mem.eql(u8, anchor_tag, "area");
            heFree(alloc, anchor_tag);
            if (is_anchor && !heElHasAttr(ctx, this_val, "download")) {
                const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
                if (isObjectOrFunction(od)) {
                    const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
                    if (isObjectOrFunction(dv) && !heIsSameObj(dv, global)) {
                        const tgt_v = heElGetAttr(ctx, this_val, "target");
                        let is_blank = false;
                        if (!jsIsNull(tgt_v) && !jsIsUndefined(tgt_v)) {
                            let tlen: usize = 0;
                            const tptr = JS_ToCStringLen2(ctx, &tlen, tgt_v, 0);
                            if (tptr != null) {
                                is_blank = std.ascii.eqlIgnoreCase(unsafe { tptr.?[0..tlen] }, "_blank");
                                JS_FreeCString(ctx, tptr);
                            }
                        }
                        JS_FreeValue(ctx, tgt_v);
                        if (!is_blank) {
                            const href_attr = heElGetAttr(ctx, this_val, "href");
                            let has_non_hash = false;
                            if (!jsIsNull(href_attr) && !jsIsUndefined(href_attr)) {
                                let alen: usize = 0;
                                const aptr = JS_ToCStringLen2(ctx, &alen, href_attr, 0);
                                if (aptr != null) {
                                    const aslice = unsafe { aptr.?[0..alen] };
                                    has_non_hash = aslice.len > 0 && aslice[0] != '#';
                                    JS_FreeCString(ctx, aptr);
                                }
                            }
                            if (has_non_hash) {
                                const loc = unsafe { JS_GetPropertyStr(ctx, dv, "location") };
                                if (isObjectOrFunction(loc)) {
                                    let nav_href = unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
                                    if (jsIsException(nav_href)) {
                                        heClearExc(ctx);
                                        nav_href = JS_DupValue(ctx, href_attr);
                                    } else if (nav_href.tag != JS_TAG_STRING) {
                                        JS_FreeValue(ctx, nav_href);
                                        nav_href = JS_DupValue(ctx, href_attr);
                                    }
                                    unsafe {
                                        * = JS_SetPropertyStr(ctx, loc, "href", nav_href);
                                    }
                                    handled_iframe_anchor = true;
                                }
                                JS_FreeValue(ctx, loc);
                            }
                            JS_FreeValue(ctx, href_attr);
                        }
                    }
                    JS_FreeValue(ctx, dv);
                }
                JS_FreeValue(ctx, od);
            }
        }
        if (!handled_iframe_anchor) {
            const act_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_activate_clicked_element") };
            defer JS_FreeValue(ctx, act_fn);
            if (JS_IsFunction(ctx, act_fn)) {
                let act_args: [5]JSValue = [this_val, jsBool(false), jsInt(0), jsInt(0), jsInt(1)];
                const act_res = unsafe { JS_Call(ctx, act_fn, global, 5, @ptrCast(&act_args)) };
                if (jsIsException(act_res)) return act_res;
                JS_FreeValue(ctx, act_res);
            }
        }
    }
    return jsUndefined();
}

fn heIsSignedIntStr(s: []const u8): bool {
    const t = heTrimAscii(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    if (i >= t.len) return false;
    while (i < t.len) : (i += 1) {
        if (t[i] < '0' || t[i] > '9') return false;
    }
    return true;
}

fn heIsFormAssociatedCustomElement(ctx: *JSContext, el: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const tag = heElGetTagNameFirstLower(ctx, el, alloc) orelse return false;
    defer heFree(alloc, tag);
    if (std.mem.indexOfScalar(u8, tag, '-') == null) return false;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    if (isObjectOrFunction(ctor)) {
        const get_by_ctor = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_getCustomElementByCtor") };
        if (JS_IsFunction(ctx, get_by_ctor)) {
            const def_by_ctor = jsCall1(ctx, get_by_ctor, global, ctor);
            JS_FreeValue(ctx, get_by_ctor);
            JS_FreeValue(ctx, ctor);
            if (isObjectOrFunction(def_by_ctor)) {
                const fa_v = unsafe { JS_GetPropertyStr(ctx, def_by_ctor, "formAssociated") };
                const is_fa = JS_ToBool(ctx, fa_v) > 0;
                JS_FreeValue(ctx, fa_v);
                JS_FreeValue(ctx, def_by_ctor);
                return is_fa;
            }
            if (jsIsException(def_by_ctor)) heClearExc(ctx);
            JS_FreeValue(ctx, def_by_ctor);
        } else {
            JS_FreeValue(ctx, get_by_ctor);
            JS_FreeValue(ctx, ctor);
        }
    } else {
        JS_FreeValue(ctx, ctor);
    }

    const get_by_tag = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_getCustomElementDefinition") };
    if (JS_IsFunction(ctx, get_by_tag)) {
        const tag_js = unsafe { JS_NewStringLen(ctx, tag.ptr, tag.len) };
        const def_by_tag = jsCall1(ctx, get_by_tag, global, tag_js);
        JS_FreeValue(ctx, tag_js);
        JS_FreeValue(ctx, get_by_tag);
        if (isObjectOrFunction(def_by_tag)) {
            const fa_v = unsafe { JS_GetPropertyStr(ctx, def_by_tag, "formAssociated") };
            const is_fa = JS_ToBool(ctx, fa_v) > 0;
            JS_FreeValue(ctx, fa_v);
            JS_FreeValue(ctx, def_by_tag);
            return is_fa;
        }
        if (jsIsException(def_by_tag)) heClearExc(ctx);
        JS_FreeValue(ctx, def_by_tag);
    } else {
        JS_FreeValue(ctx, get_by_tag);
    }
    return false;
}

fn heIsFocusableElement(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el) || getPropIntOrNeg1(ctx, el, "nodeType") != 1) return false;
    const dis_prop = unsafe { JS_GetPropertyStr(ctx, el, "disabled") };
    const is_dis = JS_ToBool(ctx, dis_prop) > 0;
    JS_FreeValue(ctx, dis_prop);
    if (is_dis || heIsElementDisabled(ctx, el)) return false;
    if (heIsFormAssociatedCustomElement(ctx, el) && heElHasAttr(ctx, el, "disabled")) return false;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs_fn = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs_fn);
    const alloc = std.heap.c_allocator;

    let cur = JS_DupValue(ctx, el);
    while (isObjectOrFunction(cur) && getPropIntOrNeg1(ctx, cur, "nodeType") == 1) {
        let disp_none = false;
        let cv_hidden = false;
        let has_disp = false;
        let has_cv = false;

        if (JS_IsFunction(ctx, gcs_fn)) {
            const cs = jsCall1(ctx, gcs_fn, global, cur);
            if (!jsIsException(cs) && isObjectOrFunction(cs)) {
                const d_val = unsafe { JS_GetPropertyStr(ctx, cs, "display") };
                if (ds := heJsValToLowerSlice(ctx, d_val, alloc)) {
                    const dt = heTrimAscii(ds);
                    if (dt.len > 0) {
                        has_disp = true;
                        disp_none = std.mem.eql(u8, dt, "none");
                    }
                    heFree(alloc, ds);
                }
                JS_FreeValue(ctx, d_val);

                let cv_val = unsafe { JS_GetPropertyStr(ctx, cs, "contentVisibility") };
                if (JS_ToBool(ctx, cv_val) <= 0) {
                    JS_FreeValue(ctx, cv_val);
                    cv_val = unsafe { JS_GetPropertyStr(ctx, cs, "content-visibility") };
                }
                if (cvs := heJsValToLowerSlice(ctx, cv_val, alloc)) {
                    const cvt = heTrimAscii(cvs);
                    if (cvt.len > 0) {
                        has_cv = true;
                        cv_hidden = std.mem.eql(u8, cvt, "hidden");
                    }
                    heFree(alloc, cvs);
                }
                JS_FreeValue(ctx, cv_val);
            } else {
                heClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }

        if (!has_disp || !has_cv) {
            const st = unsafe { JS_GetPropertyStr(ctx, cur, "style") };
            if (isObjectOrFunction(st)) {
                if (!has_disp) {
                    const sd = unsafe { JS_GetPropertyStr(ctx, st, "display") };
                    if (ds := heJsValToLowerSlice(ctx, sd, alloc)) {
                        const dt = heTrimAscii(ds);
                        if (dt.len > 0) disp_none = std.mem.eql(u8, dt, "none");
                        heFree(alloc, ds);
                    }
                    JS_FreeValue(ctx, sd);
                }
                if (!has_cv) {
                    const scv = unsafe { JS_GetPropertyStr(ctx, st, "contentVisibility") };
                    if (cvs := heJsValToLowerSlice(ctx, scv, alloc)) {
                        const cvt = heTrimAscii(cvs);
                        if (cvt.len > 0) cv_hidden = std.mem.eql(u8, cvt, "hidden");
                        heFree(alloc, cvs);
                    }
                    JS_FreeValue(ctx, scv);
                }
            }
            JS_FreeValue(ctx, st);
        }

        if (disp_none) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (!heIsSameObj(cur, el) && cv_hidden) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (heIsXhtmlOrNoNs(ctx, cur) && heElHasAttr(ctx, cur, "inert")) {
            JS_FreeValue(ctx, cur);
            return false;
        }

        let next = unsafe { JS_GetPropertyStr(ctx, cur, "assignedSlot") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        }
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            const pn = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
            if (isObjectOrFunction(pn) && getPropIntOrNeg1(ctx, pn, "nodeType") == 11) {
                next = unsafe { JS_GetPropertyStr(ctx, pn, "host") };
            } else {
                next = jsNull();
            }
            JS_FreeValue(ctx, pn);
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    if (tag := heElGetTagNameFirstLower(ctx, el, alloc)) {
        defer heFree(alloc, tag);
        if (std.mem.eql(u8, tag, "button") ||
            std.mem.eql(u8, tag, "input") ||
            std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "textarea") ||
            std.mem.eql(u8, tag, "summary") ||
            std.mem.eql(u8, tag, "iframe") ||
            std.mem.eql(u8, tag, "body")) {
            return true;
        }
        if ((std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "area")) && heElHasAttr(ctx, el, "href")) {
            return true;
        }
    }

    if (heElHasAttr(ctx, el, "tabindex")) {
        const ti_val = heElGetAttr(ctx, el, "tabindex");
        let ti_ok = false;
        if (ti_s := heJsValToSlice(ctx, ti_val, alloc)) {
            ti_ok = heIsSignedIntStr(ti_s);
            heFree(alloc, ti_s);
        }
        JS_FreeValue(ctx, ti_val);
        if (ti_ok) return true;
    }

    const ice = unsafe { JS_GetPropertyStr(ctx, el, "isContentEditable") };
    const is_ce = JS_ToBool(ctx, ice) > 0;
    JS_FreeValue(ctx, ice);
    if (is_ce) {
        const pe = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
        if (!isObjectOrFunction(pe)) {
            JS_FreeValue(ctx, pe);
            return true;
        }
        const p_ice = unsafe { JS_GetPropertyStr(ctx, pe, "isContentEditable") };
        const parent_is_ce = JS_ToBool(ctx, p_ice) > 0;
        JS_FreeValue(ctx, p_ice);
        JS_FreeValue(ctx, pe);
        if (!parent_is_ce) return true;
    }

    const ce_attr = heElGetAttr(ctx, el, "contenteditable");
    if (!jsIsNull(ce_attr) && !jsIsUndefined(ce_attr)) {
        let ce_ok = true;
        if (ce_s := heJsValToLowerSlice(ctx, ce_attr, alloc)) {
            ce_ok = !std.mem.eql(u8, ce_s, "false");
            heFree(alloc, ce_s);
        }
        JS_FreeValue(ctx, ce_attr);
        if (ce_ok) return true;
    } else {
        JS_FreeValue(ctx, ce_attr);
    }

    return false;
}

@c fn heIframeBodyFocusTaskFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const body = unsafe { func_data[0] };
    const ev_val = unsafe { func_data[1] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, ev_val, 0);
    if (ptr != null) {
        defer JS_FreeCString(ctx, ptr);
        const ev_name = unsafe { ptr.?[0..len] };
        heDispatchFocusEvent(ctx, body, ev_name, false, jsNull());
    }
    return jsUndefined();
}

fn heIsOwnerDocLoading(ctx: *JSContext, target: JSValue): bool {
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, target, "ownerDocument") };
    if (jsIsException(owner_doc)) {
        heClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, owner_doc);
    if (isObjectOrFunction(owner_doc)) {
        let rs = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_readyState") };
        if (jsIsException(rs)) {
            heClearExc(ctx);
            rs = jsUndefined();
        }
        if (rs.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, rs);
            rs = unsafe { JS_GetPropertyStr(ctx, owner_doc, "readyState") };
            if (jsIsException(rs)) {
                heClearExc(ctx);
                rs = jsUndefined();
            }
        }
        if (rs.tag == JS_TAG_STRING) {
            let rs_len: usize = 0;
            const rs_ptr = JS_ToCStringLen2(ctx, &rs_len, rs, 0);
            if (rs_ptr != null) {
                const is_loading = std.mem.eql(u8, unsafe { rs_ptr.?[0..rs_len] }, "loading");
                JS_FreeCString(ctx, rs_ptr);
                if (is_loading) {
                    JS_FreeValue(ctx, rs);
                    return true;
                }
            }
        }
        JS_FreeValue(ctx, rs);
    }
    return false;
}

fn heScheduleIframeBodyFocusEvent(ctx: *JSContext, global: JSValue, target: JSValue, ev_name: string) {
    const tag_val = unsafe { JS_GetPropertyStr(ctx, target, "tagName") };
    if (jsIsException(tag_val)) {
        heClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, tag_val);
    if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) return;

    let tag_len: usize = 0;
    const tag_ptr = JS_ToCStringLen2(ctx, &tag_len, tag_val, 0);
    if (tag_ptr == null) return;
    const tag_is_iframe = std.mem.eql(u8, unsafe { tag_ptr.?[0..tag_len] }, "IFRAME");
    JS_FreeCString(ctx, tag_ptr);
    if (!tag_is_iframe) return;

    // Do not schedule a synthetic focus/blur task onto an inner iframe body
    // while the outer document is still loading.
    if (heIsOwnerDocLoading(ctx, target)) return;

    let cdoc = unsafe { JS_GetPropertyStr(ctx, target, "contentDocument") };
    if (jsIsException(cdoc)) {
        heClearExc(ctx);
        cdoc = jsNull();
    }
    if (!isObjectOrFunction(cdoc)) {
        JS_FreeValue(ctx, cdoc);
        cdoc = unsafe { JS_GetPropertyStr(ctx, target, "_contentDocument") };
        if (jsIsException(cdoc)) {
            heClearExc(ctx);
            cdoc = jsNull();
        }
    }
    if (!isObjectOrFunction(cdoc)) {
        JS_FreeValue(ctx, cdoc);
        const cw = unsafe { JS_GetPropertyStr(ctx, target, "_contentWindow") };
        if (jsIsException(cw)) {
            heClearExc(ctx);
            cdoc = jsNull();
        } else if (isObjectOrFunction(cw)) {
            cdoc = unsafe { JS_GetPropertyStr(ctx, cw, "document") };
            if (jsIsException(cdoc)) {
                heClearExc(ctx);
                cdoc = jsNull();
            }
        } else {
            cdoc = jsNull();
        }
        JS_FreeValue(ctx, cw);
    }
    defer JS_FreeValue(ctx, cdoc);
    if (!isObjectOrFunction(cdoc)) return;

    const body = unsafe { JS_GetPropertyStr(ctx, cdoc, "body") };
    if (jsIsException(body)) {
        heClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, body);
    if (!isObjectOrFunction(body)) return;

    // Do not defer a synthetic focus/blur task onto an inner iframe body that has no
    // handler registered yet at the moment focus()/blur() runs.
    if (std.mem.eql(u8, ev_name, "focus")) {
        const on_fn = unsafe { JS_GetPropertyStr(ctx, body, "onfocus") };
        if (jsIsException(on_fn)) {
            heClearExc(ctx);
            return;
        }
        const has_on_fn = JS_IsFunction(ctx, on_fn);
        JS_FreeValue(ctx, on_fn);
        if (!has_on_fn) return;
    } else if (std.mem.eql(u8, ev_name, "blur")) {
        const on_fn = unsafe { JS_GetPropertyStr(ctx, body, "onblur") };
        if (jsIsException(on_fn)) {
            heClearExc(ctx);
            return;
        }
        const has_on_fn = JS_IsFunction(ctx, on_fn);
        JS_FreeValue(ctx, on_fn);
        if (!has_on_fn) return;
    }

    const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, set_timeout);
    if (!JS_IsFunction(ctx, set_timeout)) return;

    const ev_js = jsNewString(ctx, ev_name);
    defer JS_FreeValue(ctx, ev_js);
    let fdata: [2]JSValue = [body, ev_js];
    const cb = unsafe { JS_NewCFunctionData2(ctx, heIframeBodyFocusTaskFn, "iframeBodyFocusTask", 0, 0, 2, @ptrCast(&fdata[0])) };
    if (jsIsException(cb)) {
        heClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, cb);

    const res = jsCall2(ctx, set_timeout, global, cb, jsInt(0));
    if (jsIsException(res)) heClearExc(ctx);
    JS_FreeValue(ctx, res);
}

fn heDispatchFocusEvent(ctx: *JSContext, target: JSValue, ev_name: string, bubbles: bool, related: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const focus_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FocusEvent") };
    defer JS_FreeValue(ctx, focus_ctor);
    if (!JS_IsFunction(ctx, focus_ctor)) return;

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(bubbles));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "relatedTarget", JS_DupValue(ctx, related));
    }
    const type_s = jsNewString(ctx, ev_name);
    let ctor_args: [2]JSValue = [type_s, init_obj];
    const evt = unsafe { JS_CallConstructor(ctx, focus_ctor, 2, @ptrCast(&ctor_args)) };
    JS_FreeValue(ctx, type_s);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(evt)) {
        heClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, evt);

    const disp_fn = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        const res = jsCall1(ctx, disp_fn, target, evt);
        if (jsIsException(res)) heClearExc(ctx);
        JS_FreeValue(ctx, res);
    }
}

struct HeCaretPos {
    node: JSValue,
    offset: i32,
    stop: bool,
}

fn heIsWsByte(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

fn heFindFirstNonWsOffset(s: []const u8): i32 {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (!heIsWsByte(s[i])) return @as(i32, @intCast(i));
    }
    return -1;
}

fn heIsBlockCaretTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "li") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section") ||
        std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "main") ||
        std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "figure") ||
        std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "form");
}

fn heIsAtomicCaretStopTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "video") ||
        std.mem.eql(u8, tag, "audio") ||
        std.mem.eql(u8, tag, "canvas") ||
        std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "object") ||
        std.mem.eql(u8, tag, "embed");
}

fn heParsePreserveWsVal(ctx: *JSContext, ws_v: JSValue): i32 {
    if (jsIsNull(ws_v) || jsIsUndefined(ws_v)) return -1;
    let wlen: usize = 0;
    const wptr = JS_ToCStringLen2(ctx, &wlen, ws_v, 0);
    if (wptr == null) return -1;
    defer JS_FreeCString(ctx, wptr);
    const ws = unsafe { wptr.?[0..wlen] };
    const wt = heTrimAscii(ws);
    if (wt.len == 0) return -1;
    if (std.ascii.eqlIgnoreCase(wt, "pre") ||
        std.ascii.eqlIgnoreCase(wt, "pre-wrap") ||
        std.ascii.eqlIgnoreCase(wt, "break-spaces")) {
        return 1;
    }
    if (std.ascii.eqlIgnoreCase(wt, "normal") ||
        std.ascii.eqlIgnoreCase(wt, "nowrap") ||
        std.ascii.eqlIgnoreCase(wt, "pre-line")) {
        return 0;
    }
    return -1;
}

fn heGetPreserveWs(ctx: *JSContext, el: JSValue, inherited: bool): bool {
    if (!isObjectOrFunction(el)) return inherited;
    const st = unsafe { JS_GetPropertyStr(ctx, el, "style") };
    if (isObjectOrFunction(st)) {
        const ws_v = unsafe { JS_GetPropertyStr(ctx, st, "whiteSpace") };
        const parsed = heParsePreserveWsVal(ctx, ws_v);
        JS_FreeValue(ctx, ws_v);
        JS_FreeValue(ctx, st);
        if (parsed == 1) return true;
        if (parsed == 0) return false;
    } else {
        JS_FreeValue(ctx, st);
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (JS_IsFunction(ctx, gcs)) {
        const cs = jsCall1(ctx, gcs, global, el);
        if (!jsIsException(cs) && isObjectOrFunction(cs)) {
            const cws_v = unsafe { JS_GetPropertyStr(ctx, cs, "whiteSpace") };
            const cparsed = heParsePreserveWsVal(ctx, cws_v);
            JS_FreeValue(ctx, cws_v);
            JS_FreeValue(ctx, cs);
            if (cparsed == 1) return true;
            if (cparsed == 0) return false;
        } else {
            if (jsIsException(cs)) heClearExc(ctx);
            JS_FreeValue(ctx, cs);
        }
    }
    return inherited;
}

fn heIsNonEditableEl(ctx: *JSContext, el: JSValue): bool {
    if (!heElHasAttr(ctx, el, "contenteditable")) return false;
    const ce_v = heElGetAttr(ctx, el, "contenteditable");
    defer JS_FreeValue(ctx, ce_v);
    if (jsIsNull(ce_v) || jsIsUndefined(ce_v)) return false;
    let celen: usize = 0;
    const ceptr = JS_ToCStringLen2(ctx, &celen, ce_v, 0);
    if (ceptr == null) return false;
    const ces = unsafe { ceptr.?[0..celen] };
    const is_false = std.ascii.eqlIgnoreCase(ces, "false");
    JS_FreeCString(ctx, ceptr);
    return is_false;
}

fn heFindFirstCaretNode(ctx: *JSContext, node: JSValue, block_root: JSValue, preserve_ws: bool, depth: u32): HeCaretPos {
    if (depth > 32 || !isObjectOrFunction(node)) return HeCaretPos{ node: jsNull(), offset: 0, stop: false };
    const clist = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (!isObjectOrFunction(clist)) {
        JS_FreeValue(ctx, clist);
        return HeCaretPos{ node: jsNull(), offset: 0, stop: false };
    }
    defer JS_FreeValue(ctx, clist);
    const clen_v = unsafe { JS_GetPropertyStr(ctx, clist, "length") };
    let clen: i32 = 0;
    * = JS_ToInt32(ctx, &clen, clen_v);
    JS_FreeValue(ctx, clen_v);
    let ci: i32 = 0;
    while (ci < clen) : (ci += 1) {
        const child = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(ci)));
        if (!isObjectOrFunction(child)) {
            JS_FreeValue(ctx, child);
            continue;
        }
        const nt_v = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 3) {
            const data_v = unsafe { JS_GetPropertyStr(ctx, child, "data") };
            let dlen: usize = 0;
            const dptr = JS_ToCStringLen2(ctx, &dlen, data_v, 0);
            let found_off: i32 = -1;
            if (dptr != null) {
                const ds = unsafe { dptr.?[0..dlen] };
                if (preserve_ws) {
                    if (ds.len > 0) found_off = 0;
                } else {
                    found_off = heFindFirstNonWsOffset(ds);
                }
                JS_FreeCString(ctx, dptr);
            }
            JS_FreeValue(ctx, data_v);
            if (found_off >= 0) {
                return HeCaretPos{ node: child, offset: found_off, stop: true };
            }
        } else if (nt == 1) {
            if (heIsNonEditableEl(ctx, child)) {
                JS_FreeValue(ctx, child);
                return HeCaretPos{ node: JS_DupValue(ctx, block_root), offset: 0, stop: true };
            }
            const alloc = std.heap.c_allocator;
            let is_br = false;
            let is_atomic = false;
            let is_block = false;
            if (ctag := heElGetTagNameFirstLower(ctx, child, alloc)) {
                is_br = std.mem.eql(u8, ctag, "br");
                is_atomic = heIsAtomicCaretStopTag(ctag);
                is_block = heIsBlockCaretTag(ctag);
                heFree(alloc, ctag);
            }
            if (is_br) {
                JS_FreeValue(ctx, child);
                return HeCaretPos{ node: JS_DupValue(ctx, node), offset: ci, stop: true };
            }
            if (is_atomic) {
                JS_FreeValue(ctx, child);
                return HeCaretPos{ node: JS_DupValue(ctx, block_root), offset: 0, stop: true };
            }
            const next_block = if (is_block) child else block_root;
            const child_pre = heGetPreserveWs(ctx, child, preserve_ws);
            const sub = heFindFirstCaretNode(ctx, child, next_block, child_pre, depth + 1);
            if (sub.stop) {
                JS_FreeValue(ctx, child);
                return sub;
            }
            JS_FreeValue(ctx, sub.node);
        }
        JS_FreeValue(ctx, child);
    }
    return HeCaretPos{ node: jsNull(), offset: 0, stop: false };
}

fn heSameOwnerDoc(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!isObjectOrFunction(a) || !isObjectOrFunction(b)) return false;
    const oa = unsafe { JS_GetPropertyStr(ctx, a, "ownerDocument") };
    defer JS_FreeValue(ctx, oa);
    const ob = unsafe { JS_GetPropertyStr(ctx, b, "ownerDocument") };
    defer JS_FreeValue(ctx, ob);
    return isObjectOrFunction(oa) && isObjectOrFunction(ob) && heIsSameObj(oa, ob);
}

fn hePropEqIgnoreCase(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, expected: []const u8): bool {
    if (!isObjectOrFunction(obj)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected);
}

fn hePropIsOverflowScroll(ctx: *JSContext, cs: JSValue, prop: [*:0]const u8): bool {
    if (!isObjectOrFunction(cs)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, cs, prop) };
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, "auto") || std.ascii.eqlIgnoreCase(s, "scroll") || std.ascii.eqlIgnoreCase(s, "hidden");
}

fn hePropFloat(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): f64 {
    if (!isObjectOrFunction(obj)) return 0.0;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, v) != 0) {
        heClearExc(ctx);
        return 0.0;
    }
    return if (std.math.isFinite(out)) out else 0.0;
}

fn heResetStickyScrollIfNeeded(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return false;

    const cs = jsCall1(ctx, gcs, global, el);
    if (jsIsException(cs)) {
        heClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (!hePropEqIgnoreCase(ctx, cs, "position", "sticky")) return false;

    const has_top = !hePropEqIgnoreCase(ctx, cs, "top", "auto");
    const has_left = !hePropEqIgnoreCase(ctx, cs, "left", "auto");
    if (!has_top && !has_left) return false;

    let edoc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (!isObjectOrFunction(edoc)) {
        JS_FreeValue(ctx, edoc);
        edoc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, edoc);

    const doc_el = if (isObjectOrFunction(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "documentElement") } else jsNull();
    defer JS_FreeValue(ctx, doc_el);
    const body = if (isObjectOrFunction(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "body") } else jsNull();
    defer JS_FreeValue(ctx, body);

    let win = if (isObjectOrFunction(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "defaultView") } else jsNull();
    if (!isObjectOrFunction(win)) {
        JS_FreeValue(ctx, win);
        win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    }
    defer JS_FreeValue(ctx, win);

    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    let depth: usize = 0;
    while (isObjectOrFunction(cur) && depth < 128) : (depth += 1) {
        const is_root = (isObjectOrFunction(doc_el) && heIsSameObj(cur, doc_el)) || (isObjectOrFunction(body) && heIsSameObj(cur, body));
        if (is_root) {
            const sy = hePropFloat(ctx, win, "scrollY");
            const sx = hePropFloat(ctx, win, "scrollX");
            const target_y: f64 = if (has_top && sy > 0.0) 0.0 else sy;
            const target_x: f64 = if (has_left && sx > 0.0) 0.0 else sx;
            if (target_y != sy || target_x != sx) {
                const sto = unsafe { JS_GetPropertyStr(ctx, win, "scrollTo") };
                if (JS_IsFunction(ctx, sto)) {
                    const sres = jsCall2(ctx, sto, win, jsFloat(target_x), jsFloat(target_y));
                    if (jsIsException(sres)) heClearExc(ctx);
                    JS_FreeValue(ctx, sres);
                }
                JS_FreeValue(ctx, sto);
                JS_FreeValue(ctx, cur);
                return true;
            }
            JS_FreeValue(ctx, cur);
            return false;
        }
        const pcs = jsCall1(ctx, gcs, global, cur);
        if (!jsIsException(pcs)) {
            const scrolls_y = has_top && hePropIsOverflowScroll(ctx, pcs, "overflowY");
            const scrolls_x = has_left && hePropIsOverflowScroll(ctx, pcs, "overflowX");
            JS_FreeValue(ctx, pcs);
            if (scrolls_y || scrolls_x) {
                let did_reset = false;
                if (scrolls_y && hePropFloat(ctx, cur, "scrollTop") > 0.0) {
                    unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollTop", jsInt(0)); }
                    did_reset = true;
                }
                if (scrolls_x && hePropFloat(ctx, cur, "scrollLeft") > 0.0) {
                    unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollLeft", jsInt(0)); }
                    did_reset = true;
                }
                JS_FreeValue(ctx, cur);
                return did_reset;
            }
        } else {
            heClearExc(ctx);
            JS_FreeValue(ctx, pcs);
        }
        const next_p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn heAreAncestorFramesActive(ctx: *JSContext, start_doc: JSValue): bool {
    let cur_doc = JS_DupValue(ctx, start_doc);
    let depth: usize = 0;
    while (isObjectOrFunction(cur_doc) && depth < 16) : (depth += 1) {
        let fe = unsafe { JS_GetPropertyStr(ctx, cur_doc, "_iframeElement") };
        if (jsIsException(fe)) {
            heClearExc(ctx);
            fe = jsNull();
        }
        if (!isObjectOrFunction(fe)) {
            JS_FreeValue(ctx, fe);
            fe = jsNull();
            const dv = unsafe { JS_GetPropertyStr(ctx, cur_doc, "defaultView") };
            if (jsIsException(dv)) {
                heClearExc(ctx);
            } else if (isObjectOrFunction(dv)) {
                let wfe = unsafe { JS_GetPropertyStr(ctx, dv, "_frameElement") };
                if (jsIsException(wfe)) {
                    heClearExc(ctx);
                    wfe = jsNull();
                }
                if (!isObjectOrFunction(wfe)) {
                    JS_FreeValue(ctx, wfe);
                    wfe = unsafe { JS_GetPropertyStr(ctx, dv, "frameElement") };
                    if (jsIsException(wfe)) {
                        heClearExc(ctx);
                        wfe = jsNull();
                    }
                }
                fe = wfe;
            }
            JS_FreeValue(ctx, dv);
        }
        if (!isObjectOrFunction(fe)) {
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur_doc);
            return true;
        }
        const parent_doc = unsafe { JS_GetPropertyStr(ctx, fe, "ownerDocument") };
        if (jsIsException(parent_doc)) {
            heClearExc(ctx);
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur_doc);
            return true;
        }
        if (!isObjectOrFunction(parent_doc) || heIsSameObj(parent_doc, cur_doc)) {
            JS_FreeValue(ctx, parent_doc);
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur_doc);
            return true;
        }
        const p_active = unsafe { JS_GetPropertyStr(ctx, parent_doc, "_activeElement") };
        const fe_is_active = heIsSameObj(p_active, fe);
        JS_FreeValue(ctx, p_active);
        JS_FreeValue(ctx, fe);
        JS_FreeValue(ctx, cur_doc);
        if (!fe_is_active) {
            JS_FreeValue(ctx, parent_doc);
            return false;
        }
        cur_doc = parent_doc;
    }
    JS_FreeValue(ctx, cur_doc);
    return true;
}

fn heFindFirstFocusableInShadowTree(ctx: *JSContext, root: JSValue, depth: usize): JSValue {
    if (!isObjectOrFunction(root) || depth > 64) return jsNull();
    let child = unsafe { JS_GetPropertyStr(ctx, root, "firstChild") };
    while (isObjectOrFunction(child)) {
        if (getPropIntOrNeg1(ctx, child, "nodeType") == 1) {
            if (heIsFocusableElement(ctx, child)) return child;
            const nested_sr = unsafe { JS_GetPropertyStr(ctx, child, "_shadowRoot") };
            if (isObjectOrFunction(nested_sr)) {
                const df_v = unsafe { JS_GetPropertyStr(ctx, nested_sr, "delegatesFocus") };
                const nested_df = JS_ToBool(ctx, df_v) > 0;
                JS_FreeValue(ctx, df_v);
                if (nested_df) {
                    const sr_found = heFindFirstFocusableInShadowTree(ctx, nested_sr, depth + 1);
                    if (isObjectOrFunction(sr_found)) {
                        JS_FreeValue(ctx, nested_sr);
                        JS_FreeValue(ctx, child);
                        return sr_found;
                    }
                    JS_FreeValue(ctx, sr_found);
                }
            }
            JS_FreeValue(ctx, nested_sr);
            const found = heFindFirstFocusableInShadowTree(ctx, child, depth + 1);
            if (isObjectOrFunction(found)) {
                JS_FreeValue(ctx, child);
                return found;
            }
            JS_FreeValue(ctx, found);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

@c fn qjs_he_focus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!heIsFocusableElement(ctx, this_val)) {
        const sr = unsafe { JS_GetPropertyStr(ctx, this_val, "_shadowRoot") };
        if (isObjectOrFunction(sr)) {
            const df_v = unsafe { JS_GetPropertyStr(ctx, sr, "delegatesFocus") };
            const delegates = JS_ToBool(ctx, df_v) > 0;
            JS_FreeValue(ctx, df_v);
            if (delegates) {
                const target = heFindFirstFocusableInShadowTree(ctx, sr, 0);
                JS_FreeValue(ctx, sr);
                if (isObjectOrFunction(target)) {
                    const focus_fn = unsafe { JS_GetPropertyStr(ctx, target, "focus") };
                    if (JS_IsFunction(ctx, focus_fn)) {
                        const global_df = JS_GetGlobalObject(ctx);
                        let tdoc = unsafe { JS_GetPropertyStr(ctx, target, "ownerDocument") };
                        if (!isObjectOrFunction(tdoc)) {
                            JS_FreeValue(ctx, tdoc);
                            tdoc = unsafe { JS_GetPropertyStr(ctx, global_df, "document") };
                        }
                        let prev_target_active = false;
                        if (isObjectOrFunction(tdoc)) {
                            const cur_ae = unsafe { JS_GetPropertyStr(ctx, tdoc, "_activeElement") };
                            prev_target_active = heIsSameObj(cur_ae, target);
                            JS_FreeValue(ctx, cur_ae);
                        }
                        JS_FreeValue(ctx, tdoc);
                        JS_FreeValue(ctx, global_df);

                        const options = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
                        const fres = jsCall1(ctx, focus_fn, target, options);
                        if (jsIsException(fres)) {
                            JS_FreeValue(ctx, focus_fn);
                            JS_FreeValue(ctx, target);
                            return fres;
                        }
                        JS_FreeValue(ctx, fres);
                        if (!prev_target_active) {
                            heDispatchFocusEvent(ctx, this_val, "focus", false, jsNull());
                            heDispatchFocusEvent(ctx, this_val, "focusin", true, jsNull());
                        }
                    }
                    JS_FreeValue(ctx, focus_fn);
                    JS_FreeValue(ctx, target);
                }
                return jsUndefined();
            }
        }
        JS_FreeValue(ctx, sr);
        return jsUndefined();
    }
    const options = if (argc >= 1) unsafe { argv[0] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    let prev_active = jsNull();
    let same_owner_doc = false;
    if (isObjectOrFunction(doc)) {
        const cur_active = unsafe { JS_GetPropertyStr(ctx, doc, "_activeElement") };
        if (heIsSameObj(cur_active, this_val)) {
            if (heAreAncestorFramesActive(ctx, doc)) {
                JS_FreeValue(ctx, cur_active);
                return jsUndefined();
            }
            // Inner document still remembers this_val as _activeElement, but an ancestor
            // frame lost focus (e.g., focus moved to outer document). Fall through to
            // re-activate ancestor frames and scroll this_val + frame into view.
            JS_FreeValue(ctx, cur_active);
        } else if (isObjectOrFunction(cur_active)) {
            prev_active = cur_active;
            same_owner_doc = heSameOwnerDoc(ctx, prev_active, this_val);
        } else {
            JS_FreeValue(ctx, cur_active);
        }

        if (isObjectOrFunction(prev_active) && !heIsSameObj(prev_active, this_val)) {
            let seq_before: i32 = 0;
            {
                const sv = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
                if (sv.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &seq_before, sv) };
                JS_FreeValue(ctx, sv);
            }
            const blur_fn = unsafe { JS_GetPropertyStr(ctx, prev_active, "blur") };
            if (JS_IsFunction(ctx, blur_fn)) {
                if (same_owner_doc) {
                    unsafe { * = JS_SetPropertyStr(ctx, prev_active, "_focusNextTarget", JS_DupValue(ctx, this_val)); }
                }
                const bres = jsCall0(ctx, blur_fn, prev_active);
                if (jsIsException(bres)) heClearExc(ctx);
                JS_FreeValue(ctx, bres);
                if (same_owner_doc) {
                    const atom = unsafe { JS_NewAtom(ctx, "_focusNextTarget") };
                    * = JS_DeleteProperty(ctx, prev_active, atom, 0);
                    JS_FreeAtom(ctx, atom);
                }
            }
            JS_FreeValue(ctx, blur_fn);
            let post_seq: i32 = 0;
            {
                const sv2 = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
                if (sv2.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &post_seq, sv2) };
                JS_FreeValue(ctx, sv2);
            }
            const post_blur_active = unsafe { JS_GetPropertyStr(ctx, doc, "_activeElement") };
            const changed_in_blur = (post_seq != seq_before && isObjectOrFunction(post_blur_active)) ||
                (isObjectOrFunction(post_blur_active) && !heIsSameObj(post_blur_active, prev_active));
            JS_FreeValue(ctx, post_blur_active);
            if (changed_in_blur) {
                if (isObjectOrFunction(prev_active)) JS_FreeValue(ctx, prev_active);
                return jsUndefined();
            }
        }

        unsafe { * = JS_SetPropertyStr(ctx, doc, "_activeElement", JS_DupValue(ctx, this_val)); }
        {
            const seq_v = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
            let seq: i32 = 0;
            if (seq_v.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &seq, seq_v) };
            JS_FreeValue(ctx, seq_v);
            unsafe { * = JS_SetPropertyStr(ctx, doc, "_focusChangeSeq", jsInt(seq +% 1)); }
        }
        {
            let cur_doc = JS_DupValue(ctx, doc);
            let fdepth: usize = 0;
            while (isObjectOrFunction(cur_doc) && fdepth < 16) : (fdepth += 1) {
                let fe = unsafe { JS_GetPropertyStr(ctx, cur_doc, "_iframeElement") };
                if (jsIsException(fe)) {
                    heClearExc(ctx);
                    fe = jsNull();
                }
                if (!isObjectOrFunction(fe)) {
                    JS_FreeValue(ctx, fe);
                    fe = jsNull();
                    const dv = unsafe { JS_GetPropertyStr(ctx, cur_doc, "defaultView") };
                    if (jsIsException(dv)) {
                        heClearExc(ctx);
                    } else if (isObjectOrFunction(dv)) {
                        let wfe = unsafe { JS_GetPropertyStr(ctx, dv, "_frameElement") };
                        if (jsIsException(wfe)) {
                            heClearExc(ctx);
                            wfe = jsNull();
                        }
                        if (!isObjectOrFunction(wfe)) {
                            JS_FreeValue(ctx, wfe);
                            wfe = unsafe { JS_GetPropertyStr(ctx, dv, "frameElement") };
                            if (jsIsException(wfe)) {
                                heClearExc(ctx);
                                wfe = jsNull();
                            }
                        }
                        fe = wfe;
                    }
                    JS_FreeValue(ctx, dv);
                }
                if (!isObjectOrFunction(fe)) {
                    JS_FreeValue(ctx, fe);
                    break;
                }
                const parent_doc = unsafe { JS_GetPropertyStr(ctx, fe, "ownerDocument") };
                if (jsIsException(parent_doc)) {
                    heClearExc(ctx);
                    JS_FreeValue(ctx, fe);
                    break;
                }
                if (!isObjectOrFunction(parent_doc) || heIsSameObj(parent_doc, cur_doc)) {
                    JS_FreeValue(ctx, parent_doc);
                    JS_FreeValue(ctx, fe);
                    break;
                }
                unsafe { * = JS_SetPropertyStr(ctx, parent_doc, "_activeElement", JS_DupValue(ctx, fe)); }
                {
                    const pseq_v = unsafe { JS_GetPropertyStr(ctx, parent_doc, "_focusChangeSeq") };
                    let pseq: i32 = 0;
                    if (pseq_v.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &pseq, pseq_v) };
                    JS_FreeValue(ctx, pseq_v);
                    unsafe { * = JS_SetPropertyStr(ctx, parent_doc, "_focusChangeSeq", jsInt(pseq +% 1)); }
                }
                JS_FreeValue(ctx, fe);
                JS_FreeValue(ctx, cur_doc);
                cur_doc = parent_doc;
            }
            JS_FreeValue(ctx, cur_doc);
        }
        heSyncFocusedNode(ctx, global, this_val);

        const alloc = std.heap.c_allocator;
        if (tag := heElGetTagNameFirstLower(ctx, this_val, alloc)) {
            const is_text_input = std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea");
            heFree(alloc, tag);
            if (is_text_input) {
                const p_ss = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionStart") };
                const ss_undef = jsIsUndefined(p_ss);
                JS_FreeValue(ctx, p_ss);
                if (ss_undef) {
                    const sel_start = unsafe { JS_GetPropertyStr(ctx, this_val, "selectionStart") };
                    const is_num = sel_start.tag == JS_TAG_INT || sel_start.tag == JS_TAG_FLOAT64;
                    JS_FreeValue(ctx, sel_start);
                    if (is_num) {
                        unsafe {
                            * = JS_SetPropertyStr(ctx, this_val, "_selectionStart", jsInt(0));
                            * = JS_SetPropertyStr(ctx, this_val, "_selectionEnd", jsInt(0));
                            * = JS_SetPropertyStr(ctx, this_val, "_selectionDirection", jsNewString(ctx, "none"));
                        }
                    }
                }

                const pn = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
                const get_sel = unsafe { JS_GetPropertyStr(ctx, doc, "getSelection") };
                if (isObjectOrFunction(pn) && JS_IsFunction(ctx, get_sel)) {
                    let is_root_doc = true;
                    const grn = unsafe { JS_GetPropertyStr(ctx, this_val, "getRootNode") };
                    if (JS_IsFunction(ctx, grn)) {
                        const rn = jsCall0(ctx, grn, this_val);
                        if (!jsIsException(rn)) {
                            is_root_doc = heIsSameObj(rn, doc);
                        } else {
                            heClearExc(ctx);
                        }
                        JS_FreeValue(ctx, rn);
                    }
                    JS_FreeValue(ctx, grn);

                    if (is_root_doc) {
                        const clist = unsafe { JS_GetPropertyStr(ctx, pn, "childNodes") };
                        let found_idx: i32 = -1;
                        if (isObjectOrFunction(clist)) {
                            const clen_v = unsafe { JS_GetPropertyStr(ctx, clist, "length") };
                            let clen: i32 = 0;
                            * = JS_ToInt32(ctx, &clen, clen_v);
                            JS_FreeValue(ctx, clen_v);
                            let ci: i32 = 0;
                            while (ci < clen) : (ci += 1) {
                                const child = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(ci)));
                                const eq = heIsSameObj(child, this_val);
                                JS_FreeValue(ctx, child);
                                if (eq) {
                                    found_idx = ci;
                                    break;
                                }
                            }
                        }
                        JS_FreeValue(ctx, clist);

                        if (found_idx >= 0) {
                            const doc_sel = jsCall0(ctx, get_sel, doc);
                            if (isObjectOrFunction(doc_sel)) {
                                const col_fn = unsafe { JS_GetPropertyStr(ctx, doc_sel, "collapse") };
                                if (JS_IsFunction(ctx, col_fn)) {
                                    const cres = jsCall2(ctx, col_fn, doc_sel, pn, jsInt(found_idx));
                                    if (jsIsException(cres)) heClearExc(ctx);
                                    JS_FreeValue(ctx, cres);
                                }
                                JS_FreeValue(ctx, col_fn);
                            } else if (jsIsException(doc_sel)) {
                                heClearExc(ctx);
                            }
                            JS_FreeValue(ctx, doc_sel);
                        }
                    }
                }
                JS_FreeValue(ctx, get_sel);
                JS_FreeValue(ctx, pn);
            } else if (heElHasAttr(ctx, this_val, "contenteditable")) {
                const ce_v = heElGetAttr(ctx, this_val, "contenteditable");
                let is_ce_host = false;
                if (!jsIsNull(ce_v) && !jsIsUndefined(ce_v)) {
                    let celen: usize = 0;
                    const ceptr = JS_ToCStringLen2(ctx, &celen, ce_v, 0);
                    if (ceptr != null) {
                        const ces = unsafe { ceptr.?[0..celen] };
                        is_ce_host = (ces.len == 0 || std.ascii.eqlIgnoreCase(ces, "true") || std.ascii.eqlIgnoreCase(ces, "plaintext-only"));
                        JS_FreeCString(ctx, ceptr);
                    }
                }
                JS_FreeValue(ctx, ce_v);
                if (is_ce_host) {
                    const get_sel = unsafe { JS_GetPropertyStr(ctx, doc, "getSelection") };
                    if (JS_IsFunction(ctx, get_sel)) {
                        const doc_sel = jsCall0(ctx, get_sel, doc);
                        if (isObjectOrFunction(doc_sel)) {
                            let need_collapse = true;
                            const rc_v = unsafe { JS_GetPropertyStr(ctx, doc_sel, "rangeCount") };
                            let rc: i32 = 0;
                            * = JS_ToInt32(ctx, &rc, rc_v);
                            JS_FreeValue(ctx, rc_v);
                            if (rc > 0) {
                                const fn_v = unsafe { JS_GetPropertyStr(ctx, doc_sel, "focusNode") };
                                if (isObjectOrFunction(fn_v)) {
                                    const contains_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "contains") };
                                    if (JS_IsFunction(ctx, contains_fn)) {
                                        const c_res = jsCall1(ctx, contains_fn, this_val, fn_v);
                                        if (!jsIsException(c_res) && JS_ToBool(ctx, c_res) > 0) {
                                            need_collapse = false;
                                        } else if (jsIsException(c_res)) {
                                            heClearExc(ctx);
                                        }
                                        JS_FreeValue(ctx, c_res);
                                    }
                                    JS_FreeValue(ctx, contains_fn);
                                }
                                JS_FreeValue(ctx, fn_v);
                            }
                            if (need_collapse) {
                                const host_pre = heGetPreserveWs(ctx, this_val, false);
                                const cp = heFindFirstCaretNode(ctx, this_val, this_val, host_pre, 0);
                                let caret_node = cp.node;
                                let caret_off: i32 = cp.offset;
                                if (!cp.stop || !isObjectOrFunction(caret_node)) {
                                    JS_FreeValue(ctx, caret_node);
                                    caret_node = JS_DupValue(ctx, this_val);
                                    caret_off = 0;
                                }
                                const col_fn = unsafe { JS_GetPropertyStr(ctx, doc_sel, "collapse") };
                                if (JS_IsFunction(ctx, col_fn)) {
                                    const cres = jsCall2(ctx, col_fn, doc_sel, caret_node, jsInt(caret_off));
                                    if (jsIsException(cres)) heClearExc(ctx);
                                    JS_FreeValue(ctx, cres);
                                }
                                JS_FreeValue(ctx, col_fn);
                                JS_FreeValue(ctx, caret_node);
                            }
                        } else if (jsIsException(doc_sel)) {
                            heClearExc(ctx);
                        }
                        JS_FreeValue(ctx, doc_sel);
                    }
                    JS_FreeValue(ctx, get_sel);
                }
            }
        }
    }
    defer JS_FreeValue(ctx, prev_active);

    let prevent_scroll = false;
    if (isObjectOrFunction(options)) {
        const ps = unsafe { JS_GetPropertyStr(ctx, options, "preventScroll") };
        prevent_scroll = JS_ToBool(ctx, ps) > 0;
        JS_FreeValue(ctx, ps);
    }
    if (!prevent_scroll) {
        if (!heResetStickyScrollIfNeeded(ctx, global, this_val)) {
            const siv_if = unsafe { JS_GetPropertyStr(ctx, this_val, "scrollIntoViewIfNeeded") };
            if (JS_IsFunction(ctx, siv_if)) {
                const sres = jsCall1(ctx, siv_if, this_val, jsBool(true));
                if (jsIsException(sres)) heClearExc(ctx);
                JS_FreeValue(ctx, sres);
                JS_FreeValue(ctx, siv_if);
            } else {
                JS_FreeValue(ctx, siv_if);
                const siv = unsafe { JS_GetPropertyStr(ctx, this_val, "scrollIntoView") };
                if (JS_IsFunction(ctx, siv)) {
                    const opt = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, opt, "block", jsNewString(ctx, "center"));
                        * = JS_SetPropertyStr(ctx, opt, "inline", jsNewString(ctx, "center"));
                    }
                    const sres = jsCall1(ctx, siv, this_val, opt);
                    if (jsIsException(sres)) heClearExc(ctx);
                    JS_FreeValue(ctx, sres);
                    JS_FreeValue(ctx, opt);
                }
                JS_FreeValue(ctx, siv);
            }
            // If this element lives inside a frame/iframe, scroll ancestor frame elements into view too.
            if (isObjectOrFunction(doc)) {
                let cur_doc = JS_DupValue(ctx, doc);
                let sdepth: usize = 0;
                while (isObjectOrFunction(cur_doc) && sdepth < 16) : (sdepth += 1) {
                    const dv = unsafe { JS_GetPropertyStr(ctx, cur_doc, "defaultView") };
                    if (jsIsException(dv)) {
                        heClearExc(ctx);
                        break;
                    }
                    if (!isObjectOrFunction(dv)) {
                        JS_FreeValue(ctx, dv);
                        break;
                    }
                    let fe = unsafe { JS_GetPropertyStr(ctx, dv, "frameElement") };
                    JS_FreeValue(ctx, dv);
                    if (jsIsException(fe)) {
                        heClearExc(ctx);
                        break;
                    }
                    if (!isObjectOrFunction(fe)) {
                        JS_FreeValue(ctx, fe);
                        break;
                    }
                    const fe_siv = unsafe { JS_GetPropertyStr(ctx, fe, "scrollIntoView") };
                    if (JS_IsFunction(ctx, fe_siv)) {
                        const fe_opt = JS_NewObject(ctx);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, fe_opt, "block", jsNewString(ctx, "center"));
                            * = JS_SetPropertyStr(ctx, fe_opt, "inline", jsNewString(ctx, "center"));
                        }
                        const fe_sres = jsCall1(ctx, fe_siv, fe, fe_opt);
                        if (jsIsException(fe_sres)) heClearExc(ctx);
                        JS_FreeValue(ctx, fe_sres);
                        JS_FreeValue(ctx, fe_opt);
                    }
                    JS_FreeValue(ctx, fe_siv);
                    const next_doc = unsafe { JS_GetPropertyStr(ctx, fe, "ownerDocument") };
                    JS_FreeValue(ctx, fe);
                    JS_FreeValue(ctx, cur_doc);
                    if (jsIsException(next_doc)) {
                        heClearExc(ctx);
                        cur_doc = jsNull();
                        break;
                    }
                    cur_doc = next_doc;
                }
                JS_FreeValue(ctx, cur_doc);
            }
        }
    }

    let is_iframe_focus = false;
    {
        const tn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
        if (tn_v.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tp = JS_ToCStringLen2(ctx, &tlen, tn_v, 0);
            if (tp != null) {
                is_iframe_focus = std.ascii.eqlIgnoreCase(unsafe { tp.?[0..tlen] }, "IFRAME");
                JS_FreeCString(ctx, tp);
            }
        }
        JS_FreeValue(ctx, tn_v);
    }
    if (!is_iframe_focus && isObjectOrFunction(doc)) {
        const dv = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
        if (jsIsException(dv)) {
            heClearExc(ctx);
        } else if (dv.tag == JS_TAG_OBJECT && !jsIsNull(dv)) {
            const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_switchFocusedWindow") };
            if (JS_IsFunction(ctx, sw_fn)) {
                let sargs: [1]JSValue = [dv];
                const sr = unsafe { JS_Call(ctx, sw_fn, global, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) heClearExc(ctx) else JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, sw_fn);
            JS_FreeValue(ctx, dv);
        } else {
            JS_FreeValue(ctx, dv);
        }
    }

    const related = if (same_owner_doc) prev_active else jsNull();
    heDispatchFocusEvent(ctx, this_val, "focus", false, related);
    heDispatchFocusEvent(ctx, this_val, "focusin", true, related);
    heMaybeOpenInputDatalistPopover(ctx, global, this_val);
    if (is_iframe_focus) {
        let switched_iframe_win = false;
        if (heIsOwnerDocLoading(ctx, this_val)) {
            switched_iframe_win = true;
        } else {
            const cw = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentWindow") };
            if (cw.tag == JS_TAG_OBJECT && !jsIsNull(cw)) {
                const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_switchFocusedWindow") };
                if (JS_IsFunction(ctx, sw_fn)) {
                    let sargs: [1]JSValue = [cw];
                    const sr = unsafe { JS_Call(ctx, sw_fn, global, 1, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) heClearExc(ctx) else JS_FreeValue(ctx, sr);
                    switched_iframe_win = true;
                }
                JS_FreeValue(ctx, sw_fn);
            }
            JS_FreeValue(ctx, cw);
        }
        if (!switched_iframe_win) {
            heScheduleIframeBodyFocusEvent(ctx, global, this_val, "focus");
        }
    }
    return jsUndefined();
}

@c fn qjs_he_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");

    let next_target = unsafe { JS_GetPropertyStr(ctx, this_val, "_focusNextTarget") };
    if (JS_ToBool(ctx, next_target) <= 0) {
        JS_FreeValue(ctx, next_target);
        next_target = jsNull();
    }
    defer JS_FreeValue(ctx, next_target);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, doc);
    if (isObjectOrFunction(doc)) {
        const ae = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
        const is_ae = heIsSameObj(ae, this_val);
        JS_FreeValue(ctx, ae);
        if (is_ae) {
            unsafe { * = JS_SetPropertyStr(ctx, doc, "_activeElement", jsNull()); }
            {
                const seq_v = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
                let seq: i32 = 0;
                if (seq_v.tag == JS_TAG_INT) * = unsafe { JS_ToInt32(ctx, &seq, seq_v) };
                JS_FreeValue(ctx, seq_v);
                unsafe { * = JS_SetPropertyStr(ctx, doc, "_focusChangeSeq", jsInt(seq +% 1)); }
            }
            heSyncFocusedNode(ctx, global, jsNull());
        }
    }

    heDispatchFocusEvent(ctx, this_val, "blur", false, next_target);
    heDispatchFocusEvent(ctx, this_val, "focusout", true, next_target);
    if (jsIsNull(next_target)) {
        heScheduleIframeBodyFocusEvent(ctx, global, this_val, "blur");
    }
    return jsUndefined();
}

// ============================================================================
// Popover API: popover, showPopover, hidePopover, togglePopover
// ============================================================================

fn heSetPopoverOpenFlag(ctx: *JSContext, global: JSValue, el: JSValue, open: bool) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_set_popover_open") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const res = jsCall2(ctx, fn_val, global, el, jsBool(open));
        if (jsIsException(res)) heClearExc(ctx);
        JS_FreeValue(ctx, res);
    }
}

fn heSetOverlayTransitionFlags(ctx: *JSContext, global: JSValue, el: JSValue, trans_in: bool, trans_out: bool) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_set_overlay_transition") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [3]JSValue = [ el, jsBool(trans_in), jsBool(trans_out) ];
        const res = unsafe { JS_Call(ctx, fn_val, global, 3, args[0..].ptr) };
        if (jsIsException(res)) heClearExc(ctx);
        JS_FreeValue(ctx, res);
    }
}

fn heGetCssPropLower(ctx: *JSContext, cs: JSValue, prop: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const gpv = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return null;
    const pname = unsafe { JS_NewStringLen(ctx, prop.ptr, prop.len) };
    const res = jsCall1(ctx, gpv, cs, pname);
    JS_FreeValue(ctx, pname);
    if (jsIsException(res)) {
        heClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, res);
    return heJsValToLowerSlice(ctx, res, alloc);
}

fn heParseTransitionDurationSec(raw: []const u8): f64 {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return 0.0;
    if (std.mem.endsWith(u8, s, "ms")) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
        const v = std.fmt.parseFloat(f64, num_s) catch return 0.0;
        return v * 0.001;
    }
    if (std.mem.endsWith(u8, s, "s")) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 1], " \t\r\n");
        return std.fmt.parseFloat(f64, num_s) catch return 0.0;
    }
    return 0.0;
}

fn heHasOverlayTransition(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    const gcs_fn = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs_fn);
    if (!JS_IsFunction(ctx, gcs_fn)) return false;

    const cs = jsCall1(ctx, gcs_fn, global, el);
    if (jsIsException(cs)) {
        heClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (!isObjectOrFunction(cs)) return false;

    const alloc = std.heap.c_allocator;

    let prop_ok = false;
    if (ps := heGetCssPropLower(ctx, cs, "transition-property", alloc)) {
        let it = std.mem.splitScalar(u8, ps, ',');
        while (tok_raw := it.next()) {
            const tok = std.mem.trim(u8, tok_raw, " \t\r\n");
            if (std.mem.eql(u8, tok, "overlay") || std.mem.eql(u8, tok, "all")) {
                prop_ok = true;
                break;
            }
        }
        heFree(alloc, ps);
    }
    if (!prop_ok) return false;

    let beh_ok = false;
    if (bs := heGetCssPropLower(ctx, cs, "transition-behavior", alloc)) {
        if (std.mem.indexOf(u8, bs, "allow-discrete") != null) {
            beh_ok = true;
        }
        heFree(alloc, bs);
    }
    if (!beh_ok) return false;

    let dur_ok = false;
    if (ds := heGetCssPropLower(ctx, cs, "transition-duration", alloc)) {
        let it = std.mem.splitScalar(u8, ds, ',');
        while (tok_raw := it.next()) {
            if (heParseTransitionDurationSec(tok_raw) > 0.0) {
                dur_ok = true;
                break;
            }
        }
        heFree(alloc, ds);
    }
    return dur_ok;
}

fn heMaybeOpenInputDatalistPopover(ctx: *JSContext, global: JSValue, el: JSValue) {
    const alloc = std.heap.c_allocator;
    const tag = heElGetTagLower(ctx, el, alloc) ?? return;
    defer heFree(alloc, tag);
    if (!std.mem.eql(u8, tag, "input")) return;
    const list_el = unsafe { JS_GetPropertyStr(ctx, el, "list") };
    if (jsIsException(list_el)) {
        heClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, list_el);
    if (!isObjectOrFunction(list_el)) return;
    const list_tag = heElGetTagLower(ctx, list_el, alloc) ?? return;
    defer heFree(alloc, list_tag);
    if (!std.mem.eql(u8, list_tag, "datalist")) return;
    unsafe { * = JS_SetPropertyStr(ctx, list_el, "_popoverOpen", jsBool(true)); }
    heSetPopoverOpenFlag(ctx, global, list_el, true);
    heBumpDomMutationEpoch(ctx, global);
}

fn heBumpGlobalEpoch(ctx: *JSContext, global: JSValue, prop: [*:0]const u8) {
    const ep = unsafe { JS_GetPropertyStr(ctx, global, prop) };
    let v: f64 = 0.0;
    if (JS_ToFloat64(ctx, &v, ep) < 0 || std.math.isNan(v)) {
        heClearExc(ctx);
        v = 0.0;
    }
    JS_FreeValue(ctx, ep);
    unsafe { * = JS_SetPropertyStr(ctx, global, prop, jsFloat(v + 1.0)); }
}

fn heBumpDomMutationEpoch(ctx: *JSContext, global: JSValue) {
    heBumpGlobalEpoch(ctx, global, "__capsurf_domMutationEpoch");
}

fn heSyncFocusedNode(ctx: *JSContext, global: JSValue, el_or_null: JSValue) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setFocusedNode") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const res = jsCall1(ctx, fn_val, global, el_or_null);
        if (jsIsException(res)) heClearExc(ctx);
        JS_FreeValue(ctx, res);
    }
    heBumpGlobalEpoch(ctx, global, "__capsurf_cssom_epoch");
    heBumpGlobalEpoch(ctx, global, "__capsurf_domMutationEpoch");
}

@c fn qjs_he_get_popover(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = heElGetAttr(ctx, this_val, "popover");
    if (jsIsNull(attr) || jsIsUndefined(attr)) {
        JS_FreeValue(ctx, attr);
        return jsNull();
    }
    const alloc = std.heap.c_allocator;
    const low = heJsValToLowerSlice(ctx, attr, alloc);
    JS_FreeValue(ctx, attr);
    if (ls := low) {
        const is_auto = ls.len == 0 || std.mem.eql(u8, ls, "auto");
        heFree(alloc, ls);
        if (is_auto) return jsNewString(ctx, "auto");
    }
    return jsNewString(ctx, "manual");
}

@c fn qjs_he_set_popover(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        callElRemoveAttr(ctx, this_val, "popover");
    } else {
        const s = jsToStringValue(ctx, v);
        if (jsIsException(s)) return s;
        defer JS_FreeValue(ctx, s);
        heElSetAttrVal(ctx, this_val, "popover", s);
    }
    return jsUndefined();
}

@c fn qjs_he_show_popover(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = heElGetAttr(ctx, this_val, "popover");
    if (jsIsNull(attr) || jsIsUndefined(attr)) {
        JS_FreeValue(ctx, attr);
        return webidlThrowDOMException(ctx, "Not supported on elements without a popover attribute", "NotSupportedError");
    }
    const alloc = std.heap.c_allocator;
    let is_manual = false;
    if (ls := heJsValToLowerSlice(ctx, attr, alloc)) {
        is_manual = std.mem.eql(u8, ls, "manual");
        heFree(alloc, ls);
    }
    JS_FreeValue(ctx, attr);

    const is_open_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverOpen") };
    const is_open = JS_ToBool(ctx, is_open_val) > 0;
    JS_FreeValue(ctx, is_open_val);
    if (is_open) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (!is_manual) {
        let doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
        if (!isObjectOrFunction(doc)) {
            JS_FreeValue(ctx, doc);
            doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
        }
        if (isObjectOrFunction(doc)) {
            const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
            if (JS_IsFunction(ctx, qsa)) {
                const sel = jsNewString(ctx, "[popover]");
                const others = jsCall1(ctx, qsa, doc, sel);
                JS_FreeValue(ctx, sel);
                if (isObjectOrFunction(others)) {
                    const len_v = unsafe { JS_GetPropertyStr(ctx, others, "length") };
                    let olen: i32 = 0;
                    * = JS_ToInt32(ctx, &olen, len_v);
                    JS_FreeValue(ctx, len_v);
                    let i: i32 = 0;
                    while (i < olen) : (i += 1) {
                        const o = JS_GetPropertyUint32(ctx, others, @as(u32, @intCast(i)));
                        if (isObjectOrFunction(o) && !heIsSameObj(o, this_val)) {
                            const o_open_v = unsafe { JS_GetPropertyStr(ctx, o, "_popoverOpen") };
                            const o_open = JS_ToBool(ctx, o_open_v) > 0;
                            JS_FreeValue(ctx, o_open_v);
                            if (o_open) {
                                const o_attr = heElGetAttr(ctx, o, "popover");
                                let o_manual = false;
                                if (!jsIsNull(o_attr) && !jsIsUndefined(o_attr)) {
                                    if (ols := heJsValToLowerSlice(ctx, o_attr, alloc)) {
                                        o_manual = std.mem.eql(u8, ols, "manual");
                                        heFree(alloc, ols);
                                    }
                                }
                                JS_FreeValue(ctx, o_attr);
                                if (!o_manual) {
                                    unsafe { * = JS_SetPropertyStr(ctx, o, "_popoverOpen", jsBool(false)); }
                                    heSetPopoverOpenFlag(ctx, global, o, false);
                                }
                            }
                        }
                        JS_FreeValue(ctx, o);
                    }
                } else if (jsIsException(others)) {
                    heClearExc(ctx);
                }
                JS_FreeValue(ctx, others);
            }
            JS_FreeValue(ctx, qsa);
        }
        JS_FreeValue(ctx, doc);
    }

    const has_ov = heHasOverlayTransition(ctx, global, this_val);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_popoverOpen", jsBool(true)); }
    heSetPopoverOpenFlag(ctx, global, this_val, true);
    heSetOverlayTransitionFlags(ctx, global, this_val, has_ov, false);
    heBumpDomMutationEpoch(ctx, global);
    return jsUndefined();
}

@c fn qjs_he_hide_popover(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const was_open_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverOpen") };
    const was_open = JS_ToBool(ctx, was_open_val) > 0;
    JS_FreeValue(ctx, was_open_val);
    const has_ov = was_open && heHasOverlayTransition(ctx, global, this_val);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_popoverOpen", jsBool(false)); }
    heSetPopoverOpenFlag(ctx, global, this_val, false);
    heSetOverlayTransitionFlags(ctx, global, this_val, false, has_ov);
    heBumpDomMutationEpoch(ctx, global);
    return jsUndefined();
}

@c fn qjs_he_toggle_popover(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!heRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let want = false;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        want = JS_ToBool(ctx, unsafe { argv[0] }) > 0;
    } else {
        const cur_open = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverOpen") };
        want = !(JS_ToBool(ctx, cur_open) > 0);
        JS_FreeValue(ctx, cur_open);
    }
    if (want) {
        const fn_val = unsafe { JS_GetPropertyStr(ctx, this_val, "showPopover") };
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            const res = jsCall0(ctx, fn_val, this_val);
            if (jsIsException(res)) return res;
            JS_FreeValue(ctx, res);
        }
    } else {
        const fn_val = unsafe { JS_GetPropertyStr(ctx, this_val, "hidePopover") };
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            const res = jsCall0(ctx, fn_val, this_val);
            if (jsIsException(res)) return res;
            JS_FreeValue(ctx, res);
        }
    }
    const now_open = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverOpen") };
    const ret = JS_ToBool(ctx, now_open) > 0;
    JS_FreeValue(ctx, now_open);
    return jsBool(ret);
}

// ============================================================================
// HTMLElement Core Registration Entry Point
// ============================================================================

@c fn qjs_register_html_element_core(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    registerHtmlElementCore(ctx, g);
    return jsUndefined();
}

fn heObjAsciiStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn heObjIsNestedBCDocMime(raw: []const u8): bool {
    const trimmed = heTrimAscii(raw);
    if (trimmed.len == 0) return false;
    const semi = std.mem.indexOfScalar(u8, trimmed, ';') ?? trimmed.len;
    const mime = heTrimAscii(trimmed[0..semi]);
    return std.ascii.eqlIgnoreCase(mime, "text/html") ||
        std.ascii.eqlIgnoreCase(mime, "application/xhtml+xml") ||
        std.ascii.eqlIgnoreCase(mime, "text/plain") ||
        std.ascii.eqlIgnoreCase(mime, "text/xml") ||
        std.ascii.eqlIgnoreCase(mime, "application/xml") ||
        std.ascii.eqlIgnoreCase(mime, "image/svg+xml");
}

fn heObjIsCrossDomainDoc(ctx: *JSContext, elem: JSValue, target_doc: JSValue): bool {
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, elem, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    if (owner_doc.tag != JS_TAG_OBJECT) return false;
    const od_set_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain_set") };
    const wd_set_v = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain_set") };
    const od_set = JS_ToBool(ctx, od_set_v) > 0;
    const wd_set = JS_ToBool(ctx, wd_set_v) > 0;
    JS_FreeValue(ctx, od_set_v);
    JS_FreeValue(ctx, wd_set_v);
    if (od_set != wd_set) return true;
    if (od_set && wd_set) {
        const od_dv = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, od_dv);
        const wd_dv = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, wd_dv);
        if (od_dv.tag != JS_TAG_STRING || wd_dv.tag != JS_TAG_STRING) return true;
        let od_len: usize = 0;
        let wd_len: usize = 0;
        const od_c = JS_ToCStringLen2(ctx, &od_len, od_dv, 0);
        if (od_c == null) return true;
        defer JS_FreeCString(ctx, od_c);
        const wd_c = JS_ToCStringLen2(ctx, &wd_len, wd_dv, 0);
        if (wd_c == null) return true;
        defer JS_FreeCString(ctx, wd_c);
        if (!std.mem.eql(u8, unsafe { od_c.?[0..od_len] }, unsafe { wd_c.?[0..wd_len] })) return true;
    }
    return false;
}

fn heObjCheckDataLoadable(ctx: *JSContext, this_val: JSValue, raw_data: []const u8, has_type_attr: bool): i32 {
    const trimmed = heTrimAscii(raw_data);
    if (trimmed.len == 0) return 0;
    if (heObjAsciiStartsWithIgnoreCase(trimmed, "data:") ||
        heObjAsciiStartsWithIgnoreCase(trimmed, "about:") ||
        heObjAsciiStartsWithIgnoreCase(trimmed, "blob:") ||
        heObjAsciiStartsWithIgnoreCase(trimmed, "javascript:"))
    {
        return 1;
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sync_xhr") };
    defer JS_FreeValue(ctx, sync_fn);
    if (!JS_IsFunction(ctx, sync_fn)) return -1;

    let url_js = unsafe { JS_GetPropertyStr(ctx, this_val, "data") };
    if (jsIsException(url_js)) {
        heClearExc(ctx);
        url_js = jsNewString(ctx, trimmed);
    } else if (url_js.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, url_js);
        url_js = jsNewString(ctx, trimmed);
    } else {
        let u_len: usize = 0;
        const u_c = JS_ToCStringLen2(ctx, &u_len, url_js, 0);
        if (u_c == null || u_len == 0) {
            if (u_c != null) JS_FreeCString(ctx, u_c);
            JS_FreeValue(ctx, url_js);
            url_js = jsNewString(ctx, trimmed);
        } else {
            JS_FreeCString(ctx, u_c);
        }
    }
    defer JS_FreeValue(ctx, url_js);

    const method_js = jsNewString(ctx, "GET");
    defer JS_FreeValue(ctx, method_js);
    const body_js = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, body_js);
    const ct_js = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, ct_js);
    const hdr_js = jsNewString(ctx, "{}");
    defer JS_FreeValue(ctx, hdr_js);

    let s_args: [5]JSValue = [url_js, method_js, body_js, ct_js, hdr_js];
    const raw_res = unsafe { JS_Call(ctx, sync_fn, g, 5, @ptrCast(&s_args[0])) };
    if (jsIsException(raw_res)) {
        heClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, raw_res);
    if (jsIsNull(raw_res) || jsIsUndefined(raw_res) || raw_res.tag != JS_TAG_STRING) return 0;

    let res_len: usize = 0;
    const res_c = JS_ToCStringLen2(ctx, &res_len, raw_res, 0);
    if (res_c == null) return 0;
    defer JS_FreeCString(ctx, res_c);

    const parsed = unsafe { JS_ParseJSON(ctx, res_c.?, res_len, "<object_sync_xhr>") };
    if (jsIsException(parsed)) {
        heClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, parsed);
    if (parsed.tag != JS_TAG_OBJECT) return 0;

    const st_val = unsafe { JS_GetPropertyStr(ctx, parsed, "status") };
    if (jsIsException(st_val)) {
        heClearExc(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, st_val);
    let st_i32: i32 = 0;
    if (JS_ToInt32(ctx, &st_i32, st_val) < 0) {
        heClearExc(ctx);
        return 0;
    }
    if (st_i32 <= 0 || st_i32 >= 400) return 0;

    if (!has_type_attr) {
        const hdrs_v = unsafe { JS_GetPropertyStr(ctx, parsed, "headers") };
        defer JS_FreeValue(ctx, hdrs_v);
        if (hdrs_v.tag == JS_TAG_OBJECT) {
            let ct_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v, "content-type") };
            if (ct_v.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, ct_v);
                ct_v = unsafe { JS_GetPropertyStr(ctx, hdrs_v, "Content-Type") };
            }
            defer JS_FreeValue(ctx, ct_v);
            if (ct_v.tag == JS_TAG_STRING) {
                let rct_len: usize = 0;
                const rct_c = JS_ToCStringLen2(ctx, &rct_len, ct_v, 0);
                if (rct_c != null) {
                    defer JS_FreeCString(ctx, rct_c);
                    const rct_s = heTrimAscii(unsafe { rct_c.?[0..rct_len] });
                    if (rct_s.len > 0 && !heObjIsNestedBCDocMime(rct_s)) return 0;
                }
            }
        }
    }

    return 1;
}

@c fn qjs_he_object_content_window_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");

    const conn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn_v) > 0;
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsNull();

    const data_v = heElGetAttr(ctx, this_val, "data");
    defer JS_FreeValue(ctx, data_v);
    if (data_v.tag != JS_TAG_STRING) return jsNull();
    let data_len: usize = 0;
    const data_c = JS_ToCStringLen2(ctx, &data_len, data_v, 0);
    if (data_c == null) return jsNull();
    defer JS_FreeCString(ctx, data_c);
    const data_s = heTrimAscii(unsafe { data_c.?[0..data_len] });
    if (data_s.len == 0) return jsNull();

    let type_ok = true;
    let has_type_attr = false;
    const type_v = heElGetAttr(ctx, this_val, "type");
    defer JS_FreeValue(ctx, type_v);
    if (type_v.tag == JS_TAG_STRING) {
        let type_len: usize = 0;
        const type_c = JS_ToCStringLen2(ctx, &type_len, type_v, 0);
        if (type_c != null) {
            defer JS_FreeCString(ctx, type_c);
            const type_s = heTrimAscii(unsafe { type_c.?[0..type_len] });
            if (type_s.len > 0) {
                has_type_attr = true;
                type_ok = heObjIsNestedBCDocMime(type_s);
            }
        }
    }
    if (!type_ok) return jsNull();

    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentWindow") };
    if (cached.tag == JS_TAG_OBJECT) {
        let already_verified = false;
        const ver_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_capsurf_obj_verified_data") };
        if (ver_v.tag == JS_TAG_STRING) {
            let ver_len: usize = 0;
            const ver_c = JS_ToCStringLen2(ctx, &ver_len, ver_v, 0);
            if (ver_c != null) {
                already_verified = std.mem.eql(u8, unsafe { ver_c.?[0..ver_len] }, data_s);
                JS_FreeCString(ctx, ver_c);
            }
        }
        JS_FreeValue(ctx, ver_v);
        if (already_verified) return cached;

        const cached_state = heObjCheckDataLoadable(ctx, this_val, data_s, has_type_attr);
        if (cached_state == 0) {
            unsafe {
                * = JS_SetPropertyStr(ctx, this_val, "_contentWindow", jsNull());
                * = JS_SetPropertyStr(ctx, this_val, "_contentDocument", jsNull());
                * = JS_SetPropertyStr(ctx, this_val, "_capsurf_obj_verified_data", jsNewString(ctx, ""));
            }
            JS_FreeValue(ctx, cached);
            return jsNull();
        }
        if (cached_state == 1) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_capsurf_obj_verified_data", jsNewString(ctx, data_s)); }
        }
        return cached;
    }
    JS_FreeValue(ctx, cached);

    const load_state = heObjCheckDataLoadable(ctx, this_val, data_s, has_type_attr);
    if (load_state == 0) {
        return jsNull();
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getOrCreateIframeWindow") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    let args: [1]JSValue = [this_val];
    const cw = unsafe { JS_Call(ctx, get_fn, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cw)) {
        heClearExc(ctx);
        return jsNull();
    }
    if (load_state == 1 && cw.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_capsurf_obj_verified_data", jsNewString(ctx, data_s)); }
    }
    return cw;
}

@c fn qjs_he_object_content_document_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!heRequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentDocument") };
    if (cached_doc.tag == JS_TAG_OBJECT) {
        if (heObjIsCrossDomainDoc(ctx, this_val, cached_doc)) {
            JS_FreeValue(ctx, cached_doc);
            return jsNull();
        }
        return cached_doc;
    }
    JS_FreeValue(ctx, cached_doc);
    const cw = qjs_he_object_content_window_get(ctx, this_val, argc, argv);
    defer JS_FreeValue(ctx, cw);
    if (cw.tag != JS_TAG_OBJECT) return jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, cw, "document") };
    if (jsIsException(doc)) {
        heClearExc(ctx);
        return jsNull();
    }
    if (doc.tag == JS_TAG_OBJECT) {
        if (heObjIsCrossDomainDoc(ctx, this_val, doc)) {
            JS_FreeValue(ctx, doc);
            return jsNull();
        }
        return doc;
    }
    JS_FreeValue(ctx, doc);
    return jsNull();
}

@c fn qjs_he_object_get_svg_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_he_object_content_document_get(ctx, this_val, argc, argv);
}

pub fn registerHtmlElementCore(ctx: *JSContext, global: JSValue) {
    // 0. Expose deferred re-entry hook so boot bridges can install HTMLElement.prototype
    //    methods/getters (click, focus, blur, dataset, etc.) after HTMLElement is created.
    const existing_reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_register_html_element_core") };
    const reg_is_fn = JS_IsFunction(ctx, existing_reg);
    JS_FreeValue(ctx, existing_reg);
    if (!reg_is_fn) {
        webidlDefineMethod(ctx, global, "__capsurf_register_html_element_core", qjs_register_html_element_core, 0);
    }

    // 1. __capsurf_notifyFileChooser (if not already defined)
    const existing_nfc = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_notifyFileChooser") };
    const nfc_is_fn = JS_IsFunction(ctx, existing_nfc);
    JS_FreeValue(ctx, existing_nfc);
    if (!nfc_is_fn) {
        webidlDefineMethod(ctx, global, "__capsurf_notifyFileChooser", qjs_he_notify_file_chooser, 1);
    }

    // 2. DOMStringMap constructor & prototype
    const dsm_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, dsm_proto, "DOMStringMap");
    const dsm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dom_string_map_ctor, "DOMStringMap", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dsm_ctor, dsm_proto);
    JS_FreeValue(ctx, dsm_proto);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "DOMStringMap", JS_DupValue(ctx, dsm_ctor), JS_PROP_C_W_E); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (isObjectOrFunction(win) && !heIsSameObj(win, global)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "DOMStringMap", JS_DupValue(ctx, dsm_ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, win);
    JS_FreeValue(ctx, dsm_ctor);

    // 3. Install HTMLElement.prototype extensions
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    if (!isObjectOrFunction(html_el_ctor)) return;

    const proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (!isObjectOrFunction(proto)) return;

    // dataset on HTMLElement.prototype, SVGElement.prototype, and MathMLElement.prototype
    heDefineGetterSetterFlags(ctx, proto, "dataset", qjs_he_get_dataset, null, JS_PROP_CONFIGURABLE);
    const svg_ctor = unsafe { JS_GetPropertyStr(ctx, global, "SVGElement") };
    if (isObjectOrFunction(svg_ctor)) {
        const svg_proto = unsafe { JS_GetPropertyStr(ctx, svg_ctor, "prototype") };
        if (isObjectOrFunction(svg_proto)) {
            heDefineGetterSetterFlags(ctx, svg_proto, "dataset", qjs_he_get_dataset, null, JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, svg_proto);
    }
    JS_FreeValue(ctx, svg_ctor);
    const mathml_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MathMLElement") };
    if (isObjectOrFunction(mathml_ctor)) {
        const mathml_proto = unsafe { JS_GetPropertyStr(ctx, mathml_ctor, "prototype") };
        if (isObjectOrFunction(mathml_proto)) {
            heDefineGetterSetterFlags(ctx, mathml_proto, "dataset", qjs_he_get_dataset, null, JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, mathml_proto);
    }
    JS_FreeValue(ctx, mathml_ctor);

    // HTMLElement core properties
    heDefineGetterSetterFlags(ctx, proto, "inert", qjs_he_get_inert, qjs_he_set_inert, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "translate", qjs_he_get_translate, qjs_he_set_translate, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "hidden", qjs_he_get_hidden, qjs_he_set_hidden, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "tabIndex", qjs_he_get_tab_index, qjs_he_set_tab_index, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "spellcheck", qjs_he_get_spellcheck, qjs_he_set_spellcheck, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "title", qjs_he_get_title, qjs_he_set_title, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "lang", qjs_he_get_lang, qjs_he_set_lang, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "dir", qjs_he_get_dir, qjs_he_set_dir, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "autofocus", qjs_he_get_autofocus, qjs_he_set_autofocus, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "accessKey", qjs_he_get_access_key, qjs_he_set_access_key, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "accessKeyLabel", qjs_he_get_access_key_label, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "nonce", qjs_he_get_nonce, qjs_he_set_nonce, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "inputMode", qjs_he_get_input_mode, qjs_he_set_input_mode, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "autocapitalize", qjs_he_get_autocapitalize, qjs_he_set_autocapitalize, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "autocorrect", qjs_he_get_autocorrect, qjs_he_set_autocorrect, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "enterKeyHint", qjs_he_get_enter_key_hint, qjs_he_set_enter_key_hint, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "contentEditable", qjs_he_get_content_editable, qjs_he_set_content_editable, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "isContentEditable", qjs_he_get_is_content_editable, null, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "writingSuggestions", qjs_he_get_writing_suggestions, qjs_he_set_writing_suggestions, JS_PROP_CONFIGURABLE);
    heDefineGetterSetterFlags(ctx, proto, "headingOffset", qjs_he_get_heading_offset, qjs_he_set_heading_offset, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    heDefineGetterSetterFlags(ctx, proto, "headingReset", qjs_he_get_heading_reset, qjs_he_set_heading_reset, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // Ensure HTMLDialogElement inherits from HTMLElement even if registered earlier
    const dlg_ctor = unsafe { JS_GetPropertyStr(ctx, global, "HTMLDialogElement") };
    if (isObjectOrFunction(dlg_ctor)) {
        const dlg_proto = unsafe { JS_GetPropertyStr(ctx, dlg_ctor, "prototype") };
        if (isObjectOrFunction(dlg_proto)) {
            * = JS_SetPrototype(ctx, dlg_proto, proto);
        }
        JS_FreeValue(ctx, dlg_proto);
        if (JS_IsFunction(ctx, html_el_ctor)) {
            * = JS_SetPrototype(ctx, dlg_ctor, html_el_ctor);
        }
    }
    JS_FreeValue(ctx, dlg_ctor);

    // click, focus, blur (only if missing)
    heDefineMethodIfMissing(ctx, proto, "click", qjs_he_click, 0);
    heDefineMethodIfMissing(ctx, proto, "focus", qjs_he_focus, 0);
    heDefineMethodIfMissing(ctx, proto, "blur", qjs_he_blur, 0);

    // popover, showPopover, hidePopover, togglePopover (only if missing)
    if (!heHasOwnPropDesc(ctx, proto, "popover")) {
        heDefineGetterSetterFlags(ctx, proto, "popover", qjs_he_get_popover, qjs_he_set_popover, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    heDefineMethodIfMissing(ctx, proto, "showPopover", qjs_he_show_popover, 0);
    heDefineMethodIfMissing(ctx, proto, "hidePopover", qjs_he_hide_popover, 0);
    heDefineMethodIfMissing(ctx, proto, "togglePopover", qjs_he_toggle_popover, 0);
    heDefineMethodIfMissing(ctx, proto, "attachInternals", qjs_helper_attach_internals, 0);

    // Override HTMLObjectElement contentWindow/contentDocument/getSVGDocument to return null on 404/fallback
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "HTMLObjectElement") };
    if (isObjectOrFunction(obj_ctor)) {
        const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        if (isObjectOrFunction(obj_proto)) {
            heDefineGetterSetterFlags(ctx, obj_proto, "contentWindow", qjs_he_object_content_window_get, null, JS_PROP_CONFIGURABLE);
            heDefineGetterSetterFlags(ctx, obj_proto, "contentDocument", qjs_he_object_content_document_get, null, JS_PROP_CONFIGURABLE);
            webidlDefineMethod(ctx, obj_proto, "getSVGDocument", qjs_he_object_get_svg_document, 0);
        }
        JS_FreeValue(ctx, obj_proto);
    }
    JS_FreeValue(ctx, obj_ctor);
}
