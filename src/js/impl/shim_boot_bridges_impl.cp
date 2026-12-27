// src/js/impl/shim_boot_bridges_impl.cp
// Consolidated native CP boot & bridge layer sunk from remaining src/js/shim/ modules:
// util/strings.js, util/validation.js, mutations/observer.js, collections.js,
// cssom.js, fonts.js, element/element.js, element/html-element.js, element/html-classes.js,
// element/forms/{textarea,select,form,fieldset,label}.js, window.js, index.js.

import {
    JSContext,
    JSValue,
    JSPropertyDescriptor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_NewAtom,
    JS_FreeAtom,
    JS_Call,
    JS_CallConstructor,
    JS_IsFunction,
    JS_DupValue,
    JS_FreeValue,
    JS_GetException,
    JS_GetGlobalObject,
    JS_ToInt32,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_CFUNC_generic,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_TAG_OBJECT,
    jsUndefined,
    jsException,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
    jsToBool,
    jsNewString,
} from "../qjs_engine.cp";
import { webidlThrowTypeError } from "../webidl_runtime.cp";

@c {
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

@tls let g_sb_ctx_key: usize = 0;
@tls let g_sb_in_mod_atom: u32 = 0;

fn sbEnsureInModAtom(ctx: *JSContext): u32 {
    const ck = unsafe { @intFromPtr(ctx) };
    if (g_sb_ctx_key != ck || g_sb_in_mod_atom == 0) {
        g_sb_ctx_key = ck;
        g_sb_in_mod_atom = JS_NewAtom(ctx, "__capsurf_in_module_script");
    }
    return g_sb_in_mod_atom;
}

// ============================================================================
// Internal Helpers
// ============================================================================

fn sbIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn sbSameVal(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn sbClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn sbCallGlobalFn0(ctx: *JSContext, global: JSValue, name: [*c]const u8) {
    const fn_v = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, fn_v, global, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        sbClearExc(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn sbCallGlobalFn1(ctx: *JSContext, global: JSValue, name: [*c]const u8, arg0: JSValue) {
    const fn_v = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;
    let args: [1]JSValue = [arg0];
    const r = unsafe { JS_Call(ctx, fn_v, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        sbClearExc(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn sbAliasGlobal(ctx: *JSContext, global: JSValue, src_name: [*c]const u8, dst_name: [*c]const u8) {
    const v = JS_GetPropertyStr(ctx, global, src_name);
    if (jsIsException(v)) {
        sbClearExc(ctx);
        return;
    }
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return;
    }
    * = unsafe { JS_DefinePropertyValueStr(ctx, global, dst_name, v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
}

fn sbAliasOrFallback(
    ctx: *JSContext,
    global: JSValue,
    src_name: [*c]const u8,
    dst_name: [*c]const u8,
    fallback_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    argc_len: i32,
) {
    const v = JS_GetPropertyStr(ctx, global, src_name);
    if (!jsIsException(v) && JS_IsFunction(ctx, v)) {
        * = unsafe { JS_DefinePropertyValueStr(ctx, global, dst_name, v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
        return;
    }
    if (jsIsException(v)) {
        sbClearExc(ctx);
    } else {
        JS_FreeValue(ctx, v);
    }
    const fb = JS_NewCFunction2(ctx, fallback_fn, dst_name, argc_len, JS_CFUNC_generic, 0);
    * = unsafe { JS_DefinePropertyValueStr(ctx, global, dst_name, fb, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
}

fn sbIsDescConfigurable(ctx: *JSContext, global: JSValue, prop_name: []const u8): bool {
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return true;

    const pname = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, pname);
    let args: [2]JSValue = [global, pname];
    const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
    if (jsIsException(desc)) {
        sbClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, desc);
    if (!sbIsObj(desc)) return true;

    const cfg_v = JS_GetPropertyStr(ctx, desc, "configurable");
    defer JS_FreeValue(ctx, cfg_v);
    return jsToBool(ctx, cfg_v);
}

// ============================================================================
// Native Callbacks (util/strings.js, form/label fallbacks, window.js getters)
// ============================================================================

@c fn qjs_sb_error_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const raw_arg = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let msg_val = jsUndefined();
    let is_error_inst = false;

    if (sbIsObj(raw_arg)) {
        const err_ctor = JS_GetPropertyStr(ctx, g, "Error");
        defer JS_FreeValue(ctx, err_ctor);
        const err_proto = JS_GetPropertyStr(ctx, err_ctor, "prototype");
        defer JS_FreeValue(ctx, err_proto);
        if (sbIsObj(err_proto)) {
            const is_proto_fn = JS_GetPropertyStr(ctx, err_proto, "isPrototypeOf");
            defer JS_FreeValue(ctx, is_proto_fn);
            if (JS_IsFunction(ctx, is_proto_fn)) {
                let p_args: [1]JSValue = [raw_arg];
                const res = unsafe { JS_Call(ctx, is_proto_fn, err_proto, 1, @ptrCast(&p_args[0])) };
                if (jsIsException(res)) {
                    sbClearExc(ctx);
                } else {
                    is_error_inst = jsToBool(ctx, res);
                    JS_FreeValue(ctx, res);
                }
            }
        }
    }

    if (is_error_inst) {
        msg_val = JS_GetPropertyStr(ctx, raw_arg, "message");
    } else {
        let len: usize = 0;
        const cstr = JS_ToCStringLen2(ctx, &len, raw_arg, 0);
        if (cstr != null) {
            msg_val = jsNewString(ctx, unsafe { cstr.?[0..len] });
            JS_FreeCString(ctx, cstr);
        } else {
            sbClearExc(ctx);
            msg_val = jsNewString(ctx, "");
        }
    }

    const norm_fn = JS_GetPropertyStr(ctx, g, "__capsurf_normalizeErrorMessage");
    defer JS_FreeValue(ctx, norm_fn);
    if (JS_IsFunction(ctx, norm_fn)) {
        let nargs: [1]JSValue = [msg_val];
        const out = unsafe { JS_Call(ctx, norm_fn, g, 1, @ptrCast(&nargs[0])) };
        JS_FreeValue(ctx, msg_val);
        return out;
    }
    return msg_val;
}

@c fn qjs_sb_fallback_empty_array(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewArray(ctx);
}

@c fn qjs_sb_fallback_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_sb_element_set_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!sbIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setHTML' on 'Element': 1 argument required, but only 0 present.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const html_impl = JS_GetPropertyStr(ctx, global, "__capsurf_setHTMLImpl");
    if (JS_IsFunction(ctx, html_impl)) {
        const opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
        let args: [3]JSValue = [this_val, unsafe { argv[0] }, opts];
        const r = unsafe { JS_Call(ctx, html_impl, global, 3, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, html_impl);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    JS_FreeValue(ctx, html_impl);
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (cstr == null) return jsException();
    const s = jsNewString(ctx, unsafe { cstr.?[0..len] });
    JS_FreeCString(ctx, cstr);
    * = JS_SetPropertyStr(ctx, this_val, "innerHTML", s);
    return jsUndefined();
}

@c fn qjs_sb_window_document_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global_val = unsafe { func_data[0] };
    const doc_ref = unsafe { func_data[1] };

    // Fast path: matches wceCheckGlobalThis (global/undefined/null always pass).
    if (!sbSameVal(this_val, global_val) && !jsIsUndefined(this_val) && !jsIsNull(this_val)) {
        const chk_fn = JS_GetPropertyStr(ctx, global_val, "__capsurf_checkGlobalThis");
        defer JS_FreeValue(ctx, chk_fn);
        if (JS_IsFunction(ctx, chk_fn)) {
            let cargs: [1]JSValue = [this_val];
            const cr = unsafe { JS_Call(ctx, chk_fn, global_val, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(cr)) return jsException();
            JS_FreeValue(ctx, cr);
        }
    }

    // Own-property check avoids walking prototype/Proxy traps when not in a module script.
    let in_mod: i32 = 0;
    let in_mod_desc: JSPropertyDescriptor = undefined;
    const in_mod_rc = JS_GetOwnProperty(ctx, &in_mod_desc, global_val, sbEnsureInModAtom(ctx));
    if (in_mod_rc < 0) {
        sbClearExc(ctx);
        return JS_DupValue(ctx, doc_ref);
    }
    if (in_mod_rc > 0) {
        JS_FreeValue(ctx, in_mod_desc.getter);
        JS_FreeValue(ctx, in_mod_desc.setter);
        if ((in_mod_desc.flags & (1 << 4)) == 0) {
            * = JS_ToInt32(ctx, &in_mod, in_mod_desc.value);
            JS_FreeValue(ctx, in_mod_desc.value);
        } else {
            JS_FreeValue(ctx, in_mod_desc.value);
            const in_mod_v = JS_GetPropertyStr(ctx, global_val, "__capsurf_in_module_script");
            * = JS_ToInt32(ctx, &in_mod, in_mod_v);
            JS_FreeValue(ctx, in_mod_v);
        }
    }
    if (in_mod > 0) {
        const stack = JS_GetPropertyStr(ctx, global_val, "__capsurf_active_window_stack");
        defer JS_FreeValue(ctx, stack);
        if (sbIsObj(stack)) {
            const len_v = JS_GetPropertyStr(ctx, stack, "length");
            defer JS_FreeValue(ctx, len_v);
            let slen: i32 = 0;
            if (JS_ToInt32(ctx, &slen, len_v) == 0 && slen > 0) {
                const aw = JS_GetPropertyUint32(ctx, stack, @intCast(slen - 1));
                defer JS_FreeValue(ctx, aw);
                if (sbIsObj(aw) && !sbSameVal(aw, global_val)) {
                    const aw_doc = JS_GetPropertyStr(ctx, aw, "document");
                    if (!jsIsException(aw_doc) && jsToBool(ctx, aw_doc)) {
                        return aw_doc;
                    }
                    if (jsIsException(aw_doc)) {
                        sbClearExc(ctx);
                    } else {
                        JS_FreeValue(ctx, aw_doc);
                    }
                }
            }
        }
    }

    return JS_DupValue(ctx, doc_ref);
}

@c fn qjs_sb_window_self_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global_val = unsafe { func_data[0] };

    if (!sbSameVal(this_val, global_val) && !jsIsUndefined(this_val) && !jsIsNull(this_val)) {
        const chk_fn = JS_GetPropertyStr(ctx, global_val, "__capsurf_checkGlobalThis");
        defer JS_FreeValue(ctx, chk_fn);
        if (JS_IsFunction(ctx, chk_fn)) {
            let cargs: [1]JSValue = [this_val];
            const cr = unsafe { JS_Call(ctx, chk_fn, global_val, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(cr)) return jsException();
            JS_FreeValue(ctx, cr);
        }
    }

    return JS_DupValue(ctx, global_val);
}

// ============================================================================
// Sub-installers
// ============================================================================

fn sbInstallCssomBridges(ctx: *JSContext, global: JSValue) {
    const existing_wm = JS_GetPropertyStr(ctx, global, "__capsurf_inlineStyleLookup");
    if (!sbIsObj(existing_wm)) {
        JS_FreeValue(ctx, existing_wm);
        const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
        defer JS_FreeValue(ctx, wm_ctor);
        if (JS_IsFunction(ctx, wm_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(wm) && sbIsObj(wm)) {
                * = unsafe { JS_DefinePropertyValueStr(ctx, global, "__capsurf_inlineStyleLookup", wm, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
            } else {
                if (jsIsException(wm)) sbClearExc(ctx);
                else JS_FreeValue(ctx, wm);
            }
        }
    } else {
        JS_FreeValue(ctx, existing_wm);
    }

    sbCallGlobalFn0(ctx, global, "__capsurf_install_stylesheet_lists");

    const igcs = JS_GetPropertyStr(ctx, global, "__capsurf_installGetComputedStyle");
    if (JS_IsFunction(ctx, igcs)) {
        let args0: [1]JSValue = [global];
        const r0 = unsafe { JS_Call(ctx, igcs, global, 1, @ptrCast(&args0[0])) };
        if (jsIsException(r0)) sbClearExc(ctx); else JS_FreeValue(ctx, r0);

        const gt = JS_GetPropertyStr(ctx, global, "globalThis");
        if (sbIsObj(gt) && !sbSameVal(gt, global)) {
            let args1: [1]JSValue = [gt];
            const r1 = unsafe { JS_Call(ctx, igcs, global, 1, @ptrCast(&args1[0])) };
            if (jsIsException(r1)) sbClearExc(ctx); else JS_FreeValue(ctx, r1);
        }
        JS_FreeValue(ctx, gt);

        const win = JS_GetPropertyStr(ctx, global, "window");
        if (sbIsObj(win) && !sbSameVal(win, global)) {
            let args2: [1]JSValue = [win];
            const r2 = unsafe { JS_Call(ctx, igcs, global, 1, @ptrCast(&args2[0])) };
            if (jsIsException(r2)) sbClearExc(ctx); else JS_FreeValue(ctx, r2);
        }
        JS_FreeValue(ctx, win);
    }
    JS_FreeValue(ctx, igcs);

    sbCallGlobalFn0(ctx, global, "__capsurf_install_cssom_typed_tail");
}

fn sbInstallUnforgeableWindowProps(ctx: *JSContext, global: JSValue) {
    const doc_val = JS_GetPropertyStr(ctx, global, "document");
    if (!jsIsException(doc_val)) {
        if (jsToBool(ctx, doc_val) && sbIsDescConfigurable(ctx, global, "document")) {
            let ddata: [2]JSValue = [global, doc_val];
            const dget = unsafe { JS_NewCFunctionData2(ctx, qjs_sb_window_document_get, "get document", 0, 0, 2, @ptrCast(&ddata[0])) };
            const datom = JS_NewAtom(ctx, "document");
            defer JS_FreeAtom(ctx, datom);
            * = JS_DefinePropertyGetSet(ctx, global, datom, dget, jsUndefined(), JS_PROP_ENUMERABLE);
        }
        JS_FreeValue(ctx, doc_val);
    } else {
        sbClearExc(ctx);
    }

    if (sbIsDescConfigurable(ctx, global, "window")) {
        let wdata: [1]JSValue = [global];
        const wget = unsafe { JS_NewCFunctionData2(ctx, qjs_sb_window_self_get, "get window", 0, 0, 1, @ptrCast(&wdata[0])) };
        const watom = JS_NewAtom(ctx, "window");
        defer JS_FreeAtom(ctx, watom);
        * = JS_DefinePropertyGetSet(ctx, global, watom, wget, jsUndefined(), JS_PROP_ENUMERABLE);
    }

    if (sbIsDescConfigurable(ctx, global, "top")) {
        let tdata: [1]JSValue = [global];
        const tget = unsafe { JS_NewCFunctionData2(ctx, qjs_sb_window_self_get, "get top", 0, 0, 1, @ptrCast(&tdata[0])) };
        const tatom = JS_NewAtom(ctx, "top");
        defer JS_FreeAtom(ctx, tatom);
        * = JS_DefinePropertyGetSet(ctx, global, tatom, tget, jsUndefined(), JS_PROP_ENUMERABLE);
    }
}

fn sbInstallWindowBoot(ctx: *JSContext, global: JSValue) {
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_core_env");
    sbCallGlobalFn0(ctx, global, "__capsurf_install_css_typed_om");
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_lifecycle_doc");
    sbInstallUnforgeableWindowProps(ctx, global);
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_misc_tail");
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_kbd_focus");
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_hit_pointer");
    sbCallGlobalFn0(ctx, global, "__capsurf_install_window_tail_globals");
}

// ============================================================================
// Public Entry Point
// ============================================================================

pub fn registerShimBootBridges(ctx: *JSContext, global: JSValue) {
    // 1. util/strings.js
    sbAliasGlobal(ctx, global, "__capsurf_escapeHtml", "escapeHtml");
    sbAliasGlobal(ctx, global, "__capsurf_unescapeHtml", "unescapeHtml");
    sbAliasGlobal(ctx, global, "__capsurf_normalizeAttributeName", "normalizeAttributeName");
    sbAliasGlobal(ctx, global, "__capsurf_normalizeErrorMessage", "normalizeErrorMessage");
    const err_msg_fn = JS_NewCFunction2(ctx, qjs_sb_error_message, "errorMessage", 1, JS_CFUNC_generic, 0);
    * = unsafe { JS_DefinePropertyValueStr(ctx, global, "__capsurf_errorMessage", err_msg_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    sbCallGlobalFn0(ctx, global, "__capsurf_install_error_tostr");

    // 2. util/validation.js
    sbAliasGlobal(ctx, global, "__capsurf_isXmlName", "isXmlName");
    sbAliasGlobal(ctx, global, "__capsurf_validateName", "validateName");
    sbAliasGlobal(ctx, global, "__capsurf_validateAttributeName", "validateAttributeName");

    // 3. mutations/observer.js
    sbAliasGlobal(ctx, global, "__capsurf_notifyMutation", "notifyMutation");
    sbAliasGlobal(ctx, global, "__capsurf_suppressChildListMutations", "suppressChildListMutations");

    // 4. collections.js
    sbAliasGlobal(ctx, global, "__capsurf_makeHtmlCollection", "makeHtmlCollection");
    sbAliasGlobal(ctx, global, "__capsurf_makeHtmlOptionsCollection", "makeHtmlOptionsCollection");
    sbAliasGlobal(ctx, global, "__capsurf_makeHtmlAllCollection", "makeHtmlAllCollection");
    sbAliasGlobal(ctx, global, "__capsurf_makeLiveNodeList", "makeLiveNodeList");
    sbAliasGlobal(ctx, global, "__capsurf_getSelectOptionsCollection", "getSelectOptionsCollection");
    sbAliasGlobal(ctx, global, "__capsurf_getElementChildren", "getElementChildren");
    sbAliasGlobal(ctx, global, "__capsurf_getElementChildrenCollection", "getElementChildrenCollection");

    // 5. cssom.js & fonts.js
    sbInstallCssomBridges(ctx, global);
    sbCallGlobalFn0(ctx, global, "__capsurf_fonts_init");

    // 6. index.js boot sequence & element/forms/window installers
    sbCallGlobalFn1(ctx, global, "__capsurf_install_index_boot", global);
    sbCallGlobalFn0(ctx, global, "__capsurf_install_observable_when");

    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    if (sbIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        if (sbIsObj(el_proto)) {
            sbCallGlobalFn1(ctx, global, "__capsurf_register_element_ext", el_proto);
            const sh_v = JS_GetPropertyStr(ctx, el_proto, "setHTML");
            if (!JS_IsFunction(ctx, sh_v)) {
                const sh_fn = unsafe { JS_NewCFunction2(ctx, qjs_sb_element_set_html, "setHTML", 1, JS_CFUNC_generic, 0) };
                unsafe { * = JS_DefinePropertyValueStr(ctx, el_proto, "setHTML", sh_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE | JS_PROP_ENUMERABLE); }
            }
            JS_FreeValue(ctx, sh_v);
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);

    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_innertext_slot");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_element_core");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_input");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_image_iframe");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_media_track");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_html_forms_core");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_forms_aux");
    sbCallGlobalFn0(ctx, global, "__capsurf_register_forms_extra");
    // Re-wrap built-in HTML element ctors after batch1/batch3/pure_html_reflect overwrite them.
    sbCallGlobalFn0(ctx, global, "__capsurf_wrap_builtin_html_ctors");

    // Form/label helper aliases (element/forms/form.js & element/forms/label.js)
    sbAliasOrFallback(ctx, global, "__capsurf_collectFormControls", "collectFormControls", qjs_sb_fallback_empty_array, 1);
    sbAliasOrFallback(ctx, global, "__capsurf_submitForm", "submitForm", qjs_sb_fallback_noop, 2);
    sbAliasOrFallback(ctx, global, "__capsurf_collectLabelsArray", "collectLabelsArray", qjs_sb_fallback_empty_array, 1);
    sbAliasOrFallback(ctx, global, "__capsurf_getLabelsForControl", "getLabelsForControl", qjs_sb_fallback_empty_array, 1);

    // 7. window.js & index.js doc ext tail
    sbInstallWindowBoot(ctx, global);
    sbCallGlobalFn0(ctx, global, "__capsurf_install_index_doc_ext");
}
