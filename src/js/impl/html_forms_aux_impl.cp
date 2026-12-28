// src/js/impl/html_forms_aux_impl.cp
// Pure CP native implementation for HTMLFieldSetElement, HTMLLegendElement,
// HTMLLabelElement, and Element.prototype.labels / getLabelsForControl.

import {
    JSRuntime,
    JS_GetRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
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
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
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
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}

let g_forms_aux_state_class_id: u32 = 0;

struct FormsAuxState {
    labels_cache: JSValue;
    wm_get: JSValue;
    wm_set: JSValue;
}

@c fn qjs_forms_aux_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_forms_aux_state_class_id)) {
        let st = unsafe { @as(*FormsAuxState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, st.labels_cache);
        JS_FreeValueRT(rt, st.wm_get);
        JS_FreeValueRT(rt, st.wm_set);
        unsafe { std.heap.c_allocator.destroy(st); } // Managed by QuickJS opaque class finalizer
    }
}

@c fn qjs_forms_aux_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_forms_aux_state_class_id)) {
        const st = unsafe { @as(*FormsAuxState, @ptrCast(ptr)) };
        JS_MarkValue(rt, st.labels_cache, mark_func);
        JS_MarkValue(rt, st.wm_get, mark_func);
        JS_MarkValue(rt, st.wm_set, mark_func);
    }
}

fn getFormsAuxState(ctx: *JSContext): (*FormsAuxState)? {
    if (g_forms_aux_state_class_id == 0) return null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = JS_GetPropertyStr(ctx, g, "__capsurf_forms_aux_state");
    defer JS_FreeValue(ctx, holder);
    if (jsIsUndefined(holder) || jsIsNull(holder)) return null;
    if (ptr := JS_GetOpaque(holder, g_forms_aux_state_class_id)) {
        return unsafe { @as(*FormsAuxState, @ptrCast(ptr)) };
    }
    return null;
}

fn faClearExc(ctx: *JSContext) {
    JS_FreeValue(ctx, JS_GetException(ctx));
}

fn faIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn faSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) return unsafe { a.u.uint64 == b.u.uint64 };
    return false;
}

fn faGetNodeType(ctx: *JSContext, v: JSValue): i32 {
    if (!faIsObj(v)) return 0;
    const nt = JS_GetPropertyStr(ctx, v, "nodeType");
    defer JS_FreeValue(ctx, nt);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, nt);
    return n;
}

fn faGetTagLower(ctx: *JSContext, el: JSValue, buf: []u8): []const u8 {
    if (!faIsObj(el)) return "";
    let tv = JS_GetPropertyStr(ctx, el, "tagName");
    if (jsIsUndefined(tv) || jsIsNull(tv)) {
        JS_FreeValue(ctx, tv);
        tv = JS_GetPropertyStr(ctx, el, "localName");
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(ctx, ptr);
    const n = @min(len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const ch = unsafe { ptr.?[i] };
        buf[i] = if (ch >= 'A' && ch <= 'Z') (ch + 32) else ch;
    }
    return buf[0..n];
}

fn faGetAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(name))];
    const r = unsafe { JS_Call(ctx, fn_val, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(r)) {
        faClearExc(ctx);
        return jsNull();
    }
    return r;
}

fn faHasAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8): bool {
    const fn_val = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [1]JSValue = [jsNewString(ctx, std.mem.span(name))];
        const r = unsafe { JS_Call(ctx, fn_val, el, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        if (jsIsException(r)) {
            faClearExc(ctx);
            return false;
        }
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return b;
    }
    const av = faGetAttr(ctx, el, name);
    const ok = !jsIsNull(av) && !jsIsUndefined(av);
    JS_FreeValue(ctx, av);
    return ok;
}

fn faSetAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8, val: JSValue) {
    const fn_val = JS_GetPropertyStr(ctx, el, "setAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [2]JSValue = [jsNewString(ctx, std.mem.span(name)), val];
    const r = unsafe { JS_Call(ctx, fn_val, el, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) faClearExc(ctx);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, args[0]);
}

fn faRemoveAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8) {
    const fn_val = JS_GetPropertyStr(ctx, el, "removeAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(name))];
    const r = unsafe { JS_Call(ctx, fn_val, el, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) faClearExc(ctx);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, args[0]);
}

fn faCallGlobal1(ctx: *JSContext, name: [*:0]const u8, arg0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const f = JS_GetPropertyStr(ctx, g, name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const r = unsafe { JS_Call(ctx, f, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        faClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

// ============================================================================
// HTMLFieldSetElement & HTMLLegendElement
// ============================================================================

@c fn qjs_empty_html_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && faIsObj(res)) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn faRequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (!faIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        faClearExc(ctx);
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
        faClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        faClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        faClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

fn faRequireFieldSetBrand(ctx: *JSContext, this_val: JSValue): bool {
    return faRequireLocalBrand(ctx, this_val, "fieldset");
}

@c fn qjs_fieldset_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "fieldset");
}

@c fn qjs_fieldset_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(faHasAttr(ctx, this_val, "disabled"));
}

@c fn qjs_fieldset_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsToBool(ctx, v)) {
        const empty_s = jsNewString(ctx, "");
        faSetAttr(ctx, this_val, "disabled", empty_s);
        JS_FreeValue(ctx, empty_s);
    } else {
        faRemoveAttr(ctx, this_val, "disabled");
    }
    return jsUndefined();
}

@c fn qjs_fieldset_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = faGetAttr(ctx, this_val, "name");
    if (jsIsNull(av) || jsIsUndefined(av)) {
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "");
    }
    return av;
}

@c fn qjs_fieldset_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "undefined");
    faSetAttr(ctx, this_val, "name", v);
    if (argc < 1) JS_FreeValue(ctx, v);
    return jsUndefined();
}

@c fn qjs_fieldset_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const r = faCallGlobal1(ctx, "findAssociatedForm", this_val);
    if (jsIsUndefined(r)) {
        JS_FreeValue(ctx, r);
        return jsNull();
    }
    return r;
}

fn faIsFormAssociatedCustomElement(ctx: *JSContext, el: JSValue, tag: []const u8): bool {
    if (std.mem.indexOfScalar(u8, tag, '-') == null) return false;
    const ctor = JS_GetPropertyStr(ctx, el, "constructor");
    if (faIsObj(ctor)) {
        const def_by_ctor = faCallGlobal1(ctx, "__capsurf_getCustomElementByCtor", ctor);
        JS_FreeValue(ctx, ctor);
        if (faIsObj(def_by_ctor)) {
            const fa_v = JS_GetPropertyStr(ctx, def_by_ctor, "formAssociated");
            const is_fa = jsToBool(ctx, fa_v);
            JS_FreeValue(ctx, fa_v);
            JS_FreeValue(ctx, def_by_ctor);
            return is_fa;
        }
        JS_FreeValue(ctx, def_by_ctor);
    } else {
        JS_FreeValue(ctx, ctor);
    }
    const tag_js = jsNewString(ctx, tag);
    const def_by_tag = faCallGlobal1(ctx, "__capsurf_getCustomElementDefinition", tag_js);
    JS_FreeValue(ctx, tag_js);
    if (faIsObj(def_by_tag)) {
        const fa_v = JS_GetPropertyStr(ctx, def_by_tag, "formAssociated");
        const is_fa = jsToBool(ctx, fa_v);
        JS_FreeValue(ctx, fa_v);
        JS_FreeValue(ctx, def_by_tag);
        return is_fa;
    }
    JS_FreeValue(ctx, def_by_tag);
    return false;
}

fn faIsFormListed(ctx: *JSContext, el: JSValue): bool {
    let buf: [128]u8 = [0; 128];
    const tag = faGetTagLower(ctx, el, buf[0..]);
    if (std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "object") ||
        std.mem.eql(u8, tag, "output") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea"))
    {
        return true;
    }
    return faIsFormAssociatedCustomElement(ctx, el, tag);
}

fn walkFormListedDescendants(ctx: *JSContext, node: JSValue, out_arr: JSValue, idx: *u32) {
    if (!faIsObj(node)) return;
    let cur = JS_GetPropertyStr(ctx, node, "firstChild");
    while (faIsObj(cur)) {
        if (faGetNodeType(ctx, cur) == 1) {
            if (faIsFormListed(ctx, cur)) {
                * = JS_SetPropertyUint32(ctx, out_arr, idx.*, JS_DupValue(ctx, cur));
                idx.* += 1;
            }
            walkFormListedDescendants(ctx, cur, out_arr, idx);
        }
        const nx = JS_GetPropertyStr(ctx, cur, "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = nx;
    }
    JS_FreeValue(ctx, cur);
}

@c fn qjs_fieldset_elements_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const self_el = unsafe { func_data[0] };
    const out = JS_NewArray(ctx);
    let idx: u32 = 0;
    walkFormListedDescendants(ctx, self_el, out, &idx);
    return out;
}

@c fn qjs_fieldset_get_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const mk = JS_GetPropertyStr(ctx, g, "makeHtmlCollection");
    defer JS_FreeValue(ctx, mk);
    let fd: [1]JSValue = [this_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fieldset_elements_cb, "elementsCb", 0, 0, 1, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, cb);
    if (JS_IsFunction(ctx, mk)) {
        let args: [1]JSValue = [cb];
        const r = unsafe { JS_Call(ctx, mk, g, 1, @ptrCast(&args[0])) };
        if (!jsIsException(r)) return r;
        faClearExc(ctx);
    }
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, cb, jsUndefined(), 0, @ptrCast(&dummy[0])) };
}

fn faDefineReadonlyGetter(
    ctx: *JSContext,
    proto: JSValue,
    prop_name: [*:0]const u8,
    getter_name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, getter_name, 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g_fn, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

@c fn qjs_fieldset_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_fieldset_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "makeValidityState") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [this_val];
    return unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
}

@c fn qjs_fieldset_get_validation_msg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "");
}

@c fn qjs_fieldset_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_fieldset_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_fieldset_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!faRequireFieldSetBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLFieldSetElement': 1 argument required, but only 0 present.");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_customValidityMessage", jsNewString(ctx, s)); }
    return jsUndefined();
}

@c fn qjs_legend_get_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLocalBrand(ctx, this_val, "legend")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = faGetAttr(ctx, this_val, "align");
    if (jsIsNull(av) || jsIsUndefined(av)) {
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "");
    }
    return av;
}

@c fn qjs_legend_set_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!faRequireLocalBrand(ctx, this_val, "legend")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "undefined");
    faSetAttr(ctx, this_val, "align", v);
    if (argc < 1) JS_FreeValue(ctx, v);
    return jsUndefined();
}

@c fn qjs_legend_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLocalBrand(ctx, this_val, "legend")) return webidlThrowTypeError(ctx, "Illegal invocation");
    let p = JS_GetPropertyStr(ctx, this_val, "parentElement");
    if (!faIsObj(p)) {
        JS_FreeValue(ctx, p);
        p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    }
    let buf: [64]u8 = [0; 64];
    while (faIsObj(p)) {
        const tag = faGetTagLower(ctx, p, buf[0..]);
        if (std.mem.eql(u8, tag, "fieldset")) {
            const f = JS_GetPropertyStr(ctx, p, "form");
            JS_FreeValue(ctx, p);
            return f;
        }
        let nx = JS_GetPropertyStr(ctx, p, "parentElement");
        if (!faIsObj(nx)) {
            JS_FreeValue(ctx, nx);
            nx = JS_GetPropertyStr(ctx, p, "parentNode");
        }
        JS_FreeValue(ctx, p);
        p = nx;
    }
    JS_FreeValue(ctx, p);
    return jsNull();
}

// ============================================================================
// HTMLLabelElement & Element.prototype.labels
// ============================================================================

fn faIsLabelable(ctx: *JSContext, el: JSValue): bool {
    if (!faIsObj(el) || faGetNodeType(ctx, el) != 1) return false;
    let buf: [64]u8 = [0; 64];
    if (std.mem.eql(u8, faGetTagLower(ctx, el, buf[0..]), "input")) {
        let tv = JS_GetPropertyStr(ctx, el, "type");
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            JS_FreeValue(ctx, tv);
            tv = faGetAttr(ctx, el, "type");
        }
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            JS_FreeValue(ctx, tv);
            return true;
        }
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
        if (ptr == null) {
            JS_FreeValue(ctx, tv);
            return true;
        }
        const res = !std.ascii.eqlIgnoreCase(unsafe { ptr.?[0..len] }, "hidden");
        JS_FreeCString(ctx, ptr);
        JS_FreeValue(ctx, tv);
        return res;
    }
    const tag = faGetTagLower(ctx, el, buf[0..]);
    return std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "meter") ||
        std.mem.eql(u8, tag, "output") ||
        std.mem.eql(u8, tag, "progress") ||
        faIsFormAssociatedCustomElement(ctx, el, tag);
}

fn faFindById(ctx: *JSContext, node: JSValue, target_id: []const u8): JSValue {
    if (!faIsObj(node)) return jsNull();
    if (faGetNodeType(ctx, node) == 1) {
        let id_v = faGetAttr(ctx, node, "id");
        if (jsIsNull(id_v) || jsIsUndefined(id_v)) {
            JS_FreeValue(ctx, id_v);
            id_v = JS_GetPropertyStr(ctx, node, "id");
        }
        if (!jsIsNull(id_v) && !jsIsUndefined(id_v)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, id_v, 0);
            if (ptr != null) {
                const eq = std.mem.eql(u8, unsafe { ptr.?[0..len] }, target_id);
                JS_FreeCString(ctx, ptr);
                if (eq) {
                    JS_FreeValue(ctx, id_v);
                    return JS_DupValue(ctx, node);
                }
            }
        }
        JS_FreeValue(ctx, id_v);
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!faIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (faIsObj(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let n: i32 = 0;
        * = JS_ToInt32(ctx, &n, lv);
        JS_FreeValue(ctx, lv);
        if (n > 0) {
            let i: i32 = 0;
            while (i < n) : (i += 1) {
                const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
                const res = faFindById(ctx, ch, target_id);
                JS_FreeValue(ctx, ch);
                if (faIsObj(res)) {
                    JS_FreeValue(ctx, kids);
                    return res;
                }
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, kids);
            return jsNull();
        }
    }
    JS_FreeValue(ctx, kids);

    let c = JS_GetPropertyStr(ctx, node, "firstChild");
    while (faIsObj(c)) {
        const res = faFindById(ctx, c, target_id);
        if (faIsObj(res)) {
            JS_FreeValue(ctx, c);
            return res;
        }
        JS_FreeValue(ctx, res);
        const nx = JS_GetPropertyStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = nx;
    }
    JS_FreeValue(ctx, c);
    return jsNull();
}

fn faFindFirstLabelable(ctx: *JSContext, node: JSValue): JSValue {
    if (!faIsObj(node)) return jsNull();
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!faIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (faIsObj(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let n: i32 = 0;
        * = JS_ToInt32(ctx, &n, lv);
        JS_FreeValue(ctx, lv);
        let i: i32 = 0;
        while (i < n) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            if (faIsObj(ch) && faGetNodeType(ctx, ch) == 1) {
                if (faIsLabelable(ctx, ch)) {
                    JS_FreeValue(ctx, kids);
                    return ch;
                }
                const sub = faFindFirstLabelable(ctx, ch);
                JS_FreeValue(ctx, ch);
                if (faIsObj(sub)) {
                    JS_FreeValue(ctx, kids);
                    return sub;
                }
                JS_FreeValue(ctx, sub);
            } else {
                JS_FreeValue(ctx, ch);
            }
        }
    }
    JS_FreeValue(ctx, kids);
    return jsNull();
}

fn faGetLabelControl(ctx: *JSContext, label_el: JSValue): JSValue {
    if (!faIsObj(label_el)) return jsNull();
    if (faHasAttr(ctx, label_el, "for")) {
        const fv = faGetAttr(ctx, label_el, "for");
        defer JS_FreeValue(ctx, fv);
        if (jsIsNull(fv) || jsIsUndefined(fv)) return jsNull();
        let flen: usize = 0;
        const fptr = JS_ToCStringLen2(ctx, &flen, fv, 0);
        if (fptr == null || flen == 0) {
            if (fptr != null) JS_FreeCString(ctx, fptr);
            return jsNull();
        }
        defer JS_FreeCString(ctx, fptr);
        const for_id = unsafe { fptr.?[0..flen] };

        const grn = JS_GetPropertyStr(ctx, label_el, "getRootNode");
        let root = jsNull();
        if (JS_IsFunction(ctx, grn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            root = unsafe { JS_Call(ctx, grn, label_el, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(root)) {
                faClearExc(ctx);
                root = jsNull();
            }
        }
        JS_FreeValue(ctx, grn);
        if (!faIsObj(root)) {
            JS_FreeValue(ctx, root);
            return jsNull();
        }
        defer JS_FreeValue(ctx, root);

        const gebi = JS_GetPropertyStr(ctx, root, "getElementById");
        let el = jsNull();
        if (JS_IsFunction(ctx, gebi)) {
            let args: [1]JSValue = [JS_DupValue(ctx, fv)];
            el = unsafe { JS_Call(ctx, gebi, root, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            if (jsIsException(el)) {
                faClearExc(ctx);
                el = jsNull();
            }
        }
        JS_FreeValue(ctx, gebi);
        if (!faIsObj(el)) {
            JS_FreeValue(ctx, el);
            el = faFindById(ctx, root, for_id);
        }
        if (faIsObj(el) && faIsLabelable(ctx, el)) return el;
        JS_FreeValue(ctx, el);
        return jsNull();
    }
    return faFindFirstLabelable(ctx, label_el);
}

fn faWalkLabels(ctx: *JSContext, upg_fn: JSValue, g: JSValue, n: JSValue, control: JSValue, out_arr: JSValue, idx: *u32) {
    if (!faIsObj(n)) return;
    if (faGetNodeType(ctx, n) == 1) {
        let buf: [64]u8 = [0; 64];
        const tag = faGetTagLower(ctx, n, buf[0..]);
        if (std.mem.eql(u8, tag, "label")) {
            let up = JS_DupValue(ctx, n);
            if (JS_IsFunction(ctx, upg_fn)) {
                let args: [1]JSValue = [n];
                const u = unsafe { JS_Call(ctx, upg_fn, g, 1, @ptrCast(&args[0])) };
                if (!jsIsException(u) && faIsObj(u)) {
                    JS_FreeValue(ctx, up);
                    up = u;
                } else {
                    if (jsIsException(u)) faClearExc(ctx);
                    JS_FreeValue(ctx, u);
                }
            }
            const c = faGetLabelControl(ctx, up);
            if (faSameObj(c, control)) {
                * = JS_SetPropertyUint32(ctx, out_arr, idx.*, JS_DupValue(ctx, up));
                idx.* += 1;
            }
            JS_FreeValue(ctx, c);
            JS_FreeValue(ctx, up);
        }
    }
    let kids = JS_GetPropertyStr(ctx, n, "childNodes");
    if (!faIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, n, "_children");
    }
    if (faIsObj(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let len: i32 = 0;
        * = JS_ToInt32(ctx, &len, lv);
        JS_FreeValue(ctx, lv);
        if (len > 0) {
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
                faWalkLabels(ctx, upg_fn, g, ch, control, out_arr, idx);
                JS_FreeValue(ctx, ch);
            }
            JS_FreeValue(ctx, kids);
            return;
        }
    }
    JS_FreeValue(ctx, kids);

    let c = JS_GetPropertyStr(ctx, n, "firstChild");
    while (faIsObj(c)) {
        faWalkLabels(ctx, upg_fn, g, c, control, out_arr, idx);
        const nx = JS_GetPropertyStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = nx;
    }
    JS_FreeValue(ctx, c);
}

fn faCollectLabels(ctx: *JSContext, control: JSValue): JSValue {
    const arr = JS_NewArray(ctx);
    if (!faIsLabelable(ctx, control)) return arr;
    const grn = JS_GetPropertyStr(ctx, control, "getRootNode");
    let root = jsNull();
    if (JS_IsFunction(ctx, grn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        root = unsafe { JS_Call(ctx, grn, control, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(root)) {
            faClearExc(ctx);
            root = jsNull();
        }
    }
    JS_FreeValue(ctx, grn);
    if (!faIsObj(root)) {
        JS_FreeValue(ctx, root);
        return arr;
    }
    defer JS_FreeValue(ctx, root);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upg = JS_GetPropertyStr(ctx, g, "upgradeElement");
    defer JS_FreeValue(ctx, upg);
    let idx: u32 = 0;
    faWalkLabels(ctx, upg, g, root, control, arr, &idx);
    return arr;
}

@c fn qjs_collect_labels_array(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return JS_NewArray(ctx);
    return faCollectLabels(ctx, unsafe { argv[0] });
}

@c fn qjs_get_labels_for_control(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const control = unsafe { argv[0] };
    if (!faIsObj(control)) return jsNull();
    if (st := getFormsAuxState(ctx)) {
        if (JS_IsFunction(ctx, st.wm_get)) {
            let gargs: [1]JSValue = [control];
            const cached = unsafe { JS_Call(ctx, st.wm_get, st.labels_cache, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cached) && faIsObj(cached)) return cached;
            if (jsIsException(cached)) faClearExc(ctx);
            JS_FreeValue(ctx, cached);
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_nl = JS_GetPropertyStr(ctx, g, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_nl);
    let nl = jsUndefined();
    if (JS_IsFunction(ctx, make_nl)) {
        const empty_arr = JS_NewArray(ctx);
        let cargs: [1]JSValue = [empty_arr];
        nl = unsafe { JS_Call(ctx, make_nl, g, 1, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, empty_arr);
        if (jsIsException(nl)) {
            faClearExc(ctx);
            nl = JS_NewObject(ctx);
        }
    } else {
        nl = JS_NewObject(ctx);
    }
    // Attach live Proxy via JS Proxy or return NodeList snapshot-backed proxy
    const proxy_ctor = JS_GetPropertyStr(ctx, g, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    if (JS_IsFunction(ctx, proxy_ctor)) {
        const handler = JS_NewObject(ctx);
        let fd: [1]JSValue = [control];
        const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_labels_proxy_get, "get", 3, 0, 1, @ptrCast(&fd[0])) };
        const has_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_labels_proxy_has, "has", 2, 0, 1, @ptrCast(&fd[0])) };
        * = JS_SetPropertyStr(ctx, handler, "get", get_fn);
        * = JS_SetPropertyStr(ctx, handler, "has", has_fn);
        let pargs: [2]JSValue = [nl, handler];
        const px = unsafe { JS_CallConstructor(ctx, proxy_ctor, 2, @ptrCast(&pargs[0])) };
        JS_FreeValue(ctx, handler);
        JS_FreeValue(ctx, nl);
        if (!jsIsException(px)) {
            if (st := getFormsAuxState(ctx)) {
                if (JS_IsFunction(ctx, st.wm_set)) {
                    let sargs: [2]JSValue = [control, px];
                    const sr = unsafe { JS_Call(ctx, st.wm_set, st.labels_cache, 2, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) faClearExc(ctx);
                    JS_FreeValue(ctx, sr);
                }
            }
            return px;
        }
        faClearExc(ctx);
    }
    return nl;
}

@c fn qjs_labels_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const control = unsafe { func_data[0] };
    const target = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const prop = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const receiver = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    let len: usize = 0;
    if (prop.tag == 3) {
        // JS_TAG_STRING
    }
    const ptr = JS_ToCStringLen2(ctx, &len, prop, 0);
    if (ptr != null) {
        const ps = unsafe { ptr.?[0..len] };
        if (std.mem.eql(u8, ps, "length")) {
            JS_FreeCString(ctx, ptr);
            const arr = faCollectLabels(ctx, control);
            defer JS_FreeValue(ctx, arr);
            return JS_GetPropertyStr(ctx, arr, "length");
        }
        if (std.mem.eql(u8, ps, "item")) {
            JS_FreeCString(ctx, ptr);
            let fd: [1]JSValue = [control];
            return unsafe { JS_NewCFunctionData2(ctx, qjs_labels_item, "item", 1, 0, 1, @ptrCast(&fd[0])) };
        }
        let is_digits = ps.len > 0;
        for (ch of ps) {
            if (ch < '0' || ch > '9') { is_digits = false; break; }
        }
        if (is_digits) {
            const idx = std.fmt.parseInt(u32, ps, 10) catch 0xffffffff;
            JS_FreeCString(ctx, ptr);
            const arr = faCollectLabels(ctx, control);
            defer JS_FreeValue(ctx, arr);
            const lv = JS_GetPropertyStr(ctx, arr, "length");
            let n: u32 = 0;
            let fn_num: f64 = 0.0;
            * = JS_ToFloat64(ctx, &fn_num, lv);
            JS_FreeValue(ctx, lv);
            n = if (fn_num > 0.0) @as(u32, @intFromFloat(fn_num)) else 0;
            if (idx < n) return JS_GetPropertyUint32(ctx, arr, idx);
            return jsUndefined();
        }
        JS_FreeCString(ctx, ptr);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_obj = JS_GetPropertyStr(ctx, g, "Symbol");
    defer JS_FreeValue(ctx, sym_obj);
    const sym_iter = JS_GetPropertyStr(ctx, sym_obj, "iterator");
    defer JS_FreeValue(ctx, sym_iter);
    if (prop.tag == sym_iter.tag && unsafe { prop.u.uint64 == sym_iter.u.uint64 }) {
        let fd: [1]JSValue = [control];
        return unsafe { JS_NewCFunctionData2(ctx, qjs_labels_iter_fn, "[Symbol.iterator]", 0, 0, 1, @ptrCast(&fd[0])) };
    }

    const refl = JS_GetPropertyStr(ctx, g, "Reflect");
    defer JS_FreeValue(ctx, refl);
    const rget = JS_GetPropertyStr(ctx, refl, "get");
    defer JS_FreeValue(ctx, rget);
    if (JS_IsFunction(ctx, rget)) {
        let rargs: [3]JSValue = [target, prop, receiver];
        return unsafe { JS_Call(ctx, rget, refl, 3, @ptrCast(&rargs[0])) };
    }
    return jsUndefined();
}

@c fn qjs_labels_proxy_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const control = unsafe { func_data[0] };
    const target = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const prop = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, prop, 0);
    if (ptr != null) {
        const ps = unsafe { ptr.?[0..len] };
        if (std.mem.eql(u8, ps, "length") || std.mem.eql(u8, ps, "item")) {
            JS_FreeCString(ctx, ptr);
            return jsBool(true);
        }
        let is_digits = ps.len > 0;
        for (ch of ps) {
            if (ch < '0' || ch > '9') { is_digits = false; break; }
        }
        if (is_digits) {
            const idx = std.fmt.parseInt(u32, ps, 10) catch 0xffffffff;
            JS_FreeCString(ctx, ptr);
            const arr = faCollectLabels(ctx, control);
            defer JS_FreeValue(ctx, arr);
            const lv = JS_GetPropertyStr(ctx, arr, "length");
            let fn_num: f64 = 0.0;
            * = JS_ToFloat64(ctx, &fn_num, lv);
            JS_FreeValue(ctx, lv);
            const n: u32 = if (fn_num > 0.0) @as(u32, @intFromFloat(fn_num)) else 0;
            return jsBool(idx < n);
        }
        JS_FreeCString(ctx, ptr);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = JS_GetPropertyStr(ctx, g, "Reflect");
    defer JS_FreeValue(ctx, refl);
    const rhas = JS_GetPropertyStr(ctx, refl, "has");
    defer JS_FreeValue(ctx, rhas);
    if (JS_IsFunction(ctx, rhas)) {
        let rargs: [2]JSValue = [target, prop];
        return unsafe { JS_Call(ctx, rhas, refl, 2, @ptrCast(&rargs[0])) };
    }
    return jsBool(false);
}

@c fn qjs_labels_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const control = unsafe { func_data[0] };
    const arr = faCollectLabels(ctx, control);
    defer JS_FreeValue(ctx, arr);
    let idx_f: f64 = -1.0;
    if (argc >= 1) * = JS_ToFloat64(ctx, &idx_f, unsafe { argv[0] });
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    let n_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &n_f, lv);
    JS_FreeValue(ctx, lv);
    if (!std.math.isNan(idx_f) && idx_f >= 0.0 && idx_f < n_f) {
        return JS_GetPropertyUint32(ctx, arr, @as(u32, @intFromFloat(idx_f)));
    }
    return jsNull();
}

@c fn qjs_labels_iter_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const control = unsafe { func_data[0] };
    const arr = faCollectLabels(ctx, control);
    defer JS_FreeValue(ctx, arr);
    const vals_fn = JS_GetPropertyStr(ctx, arr, "values");
    defer JS_FreeValue(ctx, vals_fn);
    if (JS_IsFunction(ctx, vals_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, vals_fn, arr, 0, @ptrCast(&dummy[0])) };
    }
    return jsUndefined();
}

@c fn qjs_label_get_html_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLocalBrand(ctx, this_val, "label")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = faGetAttr(ctx, this_val, "for");
    if (jsIsNull(av) || jsIsUndefined(av)) {
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "");
    }
    return av;
}

@c fn qjs_label_set_html_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!faRequireLocalBrand(ctx, this_val, "label")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "undefined");
    faSetAttr(ctx, this_val, "for", v);
    if (argc < 1) JS_FreeValue(ctx, v);
    return jsUndefined();
}

@c fn qjs_label_get_control(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLocalBrand(ctx, this_val, "label")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return faGetLabelControl(ctx, this_val);
}

@c fn qjs_label_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLocalBrand(ctx, this_val, "label")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const c = faGetLabelControl(ctx, this_val);
    defer JS_FreeValue(ctx, c);
    if (faIsObj(c)) {
        let tag_buf: [128]u8 = [0; 128];
        const tag = faGetTagLower(ctx, c, tag_buf[0..]);
        if (faIsFormAssociatedCustomElement(ctx, c, tag)) {
            const r = faCallGlobal1(ctx, "findAssociatedForm", c);
            if (jsIsUndefined(r)) {
                JS_FreeValue(ctx, r);
                return jsNull();
            }
            return r;
        }
        return JS_GetPropertyStr(ctx, c, "form");
    }
    return jsNull();
}

fn faHasOwnProp(ctx: *JSContext, obj: JSValue, prop_name: []const u8): bool {
    if (!faIsObj(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!faIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return false;
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, obj_proto);
    if (!faIsObj(obj_proto)) return false;
    const hop = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, hop);
    if (!JS_IsFunction(ctx, hop)) return false;
    const key = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, key);
    let argv: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, hop, obj, 1, @ptrCast(&argv[0])) };
    if (jsIsException(res)) {
        faClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn faRequireLabelableBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!faIsObj(this_val)) return false;
    if (faHasOwnProp(ctx, this_val, "constructor")) return false;
    if (faGetNodeType(ctx, this_val) != 1) return false;
    const tv = JS_GetPropertyStr(ctx, this_val, "localName");
    if (jsIsException(tv)) {
        faClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        faClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, "input") ||
        std.ascii.eqlIgnoreCase(s, "button") ||
        std.ascii.eqlIgnoreCase(s, "select") ||
        std.ascii.eqlIgnoreCase(s, "textarea") ||
        std.ascii.eqlIgnoreCase(s, "meter") ||
        std.ascii.eqlIgnoreCase(s, "output") ||
        std.ascii.eqlIgnoreCase(s, "progress");
}

@c fn qjs_el_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!faRequireLabelableBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let buf: [64]u8 = [0; 64];
    const is_input = std.mem.eql(u8, faGetTagLower(ctx, this_val, buf[0..]), "input");
    if (is_input) {
        let tv = JS_GetPropertyStr(ctx, this_val, "type");
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            JS_FreeValue(ctx, tv);
            tv = faGetAttr(ctx, this_val, "type");
        }
        if (!jsIsUndefined(tv) && !jsIsNull(tv)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
            if (ptr != null) {
                const is_hid = std.ascii.eqlIgnoreCase(unsafe { ptr.?[0..len] }, "hidden");
                JS_FreeCString(ctx, ptr);
                if (is_hid) {
                    JS_FreeValue(ctx, tv);
                    return jsNull();
                }
            }
        }
        JS_FreeValue(ctx, tv);
    } else {
        const tag = faGetTagLower(ctx, this_val, buf[0..]);
        if (!std.mem.eql(u8, tag, "button") && !std.mem.eql(u8, tag, "select") &&
            !std.mem.eql(u8, tag, "textarea") && !std.mem.eql(u8, tag, "meter") &&
            !std.mem.eql(u8, tag, "output") && !std.mem.eql(u8, tag, "progress"))
        {
            return jsUndefined();
        }
    }
    let a: [1]JSValue = [this_val];
    return qjs_get_labels_for_control(ctx, jsUndefined(), 1, unsafe { @ptrCast(&a[0]) });
}

// ============================================================================
// Registration Hook
// ============================================================================

@c fn qjs_register_forms_aux(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const el_ctor = JS_GetPropertyStr(ctx, g, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    const el_proto = if (faIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else JS_NewObject(ctx);
    defer JS_FreeValue(ctx, el_proto);

    const html_ctor = JS_GetPropertyStr(ctx, g, "HTMLElement");
    defer JS_FreeValue(ctx, html_ctor);
    const html_proto = if (faIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) JS_GetPropertyStr(ctx, html_ctor, "prototype") else JS_DupValue(ctx, el_proto);
    defer JS_FreeValue(ctx, html_proto);

    // 1. HTMLFieldSetElement
    const fs_proto = JS_NewObject(ctx);
    if (faIsObj(html_proto)) * = JS_SetPrototype(ctx, fs_proto, html_proto);
    webidlDefineGetterSetter(ctx, fs_proto, "type", qjs_fieldset_get_type, null);
    webidlDefineGetterSetter(ctx, fs_proto, "disabled", qjs_fieldset_get_disabled, qjs_fieldset_set_disabled);
    webidlDefineGetterSetter(ctx, fs_proto, "name", qjs_fieldset_get_name, qjs_fieldset_set_name);
    webidlDefineGetterSetter(ctx, fs_proto, "form", qjs_fieldset_get_form, null);
    webidlDefineGetterSetter(ctx, fs_proto, "elements", qjs_fieldset_get_elements, null);
    faDefineReadonlyGetter(ctx, fs_proto, "willValidate", "get willValidate", qjs_fieldset_get_will_validate);
    faDefineReadonlyGetter(ctx, fs_proto, "validity", "get validity", qjs_fieldset_get_validity);
    faDefineReadonlyGetter(ctx, fs_proto, "validationMessage", "get validationMessage", qjs_fieldset_get_validation_msg);
    webidlDefineMethod(ctx, fs_proto, "checkValidity", qjs_fieldset_check_validity, 0);
    webidlDefineMethod(ctx, fs_proto, "reportValidity", qjs_fieldset_report_validity, 0);
    webidlDefineMethod(ctx, fs_proto, "setCustomValidity", qjs_fieldset_set_custom_validity, 1);
    webidlDefineToStringTag(ctx, fs_proto, "HTMLFieldSetElement");
    const fs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_empty_html_ctor, "HTMLFieldSetElement", 0, JS_CFUNC_constructor, 0) };
    if (faIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) * = JS_SetPrototype(ctx, fs_ctor, html_ctor);
    * = JS_SetConstructor(ctx, fs_ctor, fs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "HTMLFieldSetElement", fs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, fs_proto);

    // 2. HTMLLegendElement
    const leg_proto = JS_NewObject(ctx);
    if (faIsObj(html_proto)) * = JS_SetPrototype(ctx, leg_proto, html_proto);
    webidlDefineGetterSetter(ctx, leg_proto, "form", qjs_legend_get_form, null);
    webidlDefineGetterSetter(ctx, leg_proto, "align", qjs_legend_get_align, qjs_legend_set_align);
    webidlDefineToStringTag(ctx, leg_proto, "HTMLLegendElement");
    const leg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_empty_html_ctor, "HTMLLegendElement", 0, JS_CFUNC_constructor, 0) };
    if (faIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) * = JS_SetPrototype(ctx, leg_ctor, html_ctor);
    * = JS_SetConstructor(ctx, leg_ctor, leg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "HTMLLegendElement", leg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, leg_proto);

    // 3. HTMLLabelElement
    const lbl_proto = JS_NewObject(ctx);
    if (faIsObj(html_proto)) * = JS_SetPrototype(ctx, lbl_proto, html_proto);
    webidlDefineGetterSetter(ctx, lbl_proto, "htmlFor", qjs_label_get_html_for, qjs_label_set_html_for);
    webidlDefineGetterSetter(ctx, lbl_proto, "control", qjs_label_get_control, null);
    webidlDefineGetterSetter(ctx, lbl_proto, "form", qjs_label_get_form, null);
    webidlDefineToStringTag(ctx, lbl_proto, "HTMLLabelElement");
    const lbl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_empty_html_ctor, "HTMLLabelElement", 0, JS_CFUNC_constructor, 0) };
    if (faIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) * = JS_SetPrototype(ctx, lbl_ctor, html_ctor);
    * = JS_SetConstructor(ctx, lbl_ctor, lbl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "HTMLLabelElement", lbl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, lbl_proto);

    // 4. Element.prototype.labels
    if (faIsObj(el_proto)) {
        webidlDefineGetterSetter(ctx, el_proto, "labels", qjs_el_get_labels, null);
    }
    return jsBool(true);
}

pub fn registerHtmlFormsAux(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_forms_aux_state_class_id == 0) * = JS_NewClassID(rt, &g_forms_aux_state_class_id);
    let def = JSClassDef{
        class_name: "__CapsurfFormsAuxState",
        finalizer: qjs_forms_aux_state_finalizer,
        gc_mark: qjs_forms_aux_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_forms_aux_state_class_id, &def);

    const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
    const wm_proto = JS_GetPropertyStr(ctx, wm_ctor, "prototype");
    let dummy: [1]JSValue = [jsUndefined()];
    let st = unsafe { std.heap.c_allocator.create(FormsAuxState) } catch null; // Lifetime owned by QuickJS opaque class finalizer
    if (sp := st) {
        sp.* = FormsAuxState{
            labels_cache: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            wm_get: JS_GetPropertyStr(ctx, wm_proto, "get"),
            wm_set: JS_GetPropertyStr(ctx, wm_proto, "set"),
        };
        const holder = JS_NewObjectClass(ctx, g_forms_aux_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(sp)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_forms_aux_state", holder, 0); }
    }
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);

    webidlDefineMethod(ctx, global, "__capsurf_register_forms_aux", qjs_register_forms_aux, 0);
    webidlDefineMethod(ctx, global, "__capsurf_getLabelsForControl", qjs_get_labels_for_control, 1);
    webidlDefineMethod(ctx, global, "__capsurf_collectLabelsArray", qjs_collect_labels_array, 1);
}
