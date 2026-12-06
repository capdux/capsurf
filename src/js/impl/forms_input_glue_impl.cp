// src/js/impl/forms_input_glue_impl.cp
// Native CP glue for HTMLInputElement helpers and File/UTF-8 helpers
// Sunk from src/js/shim/element/forms/input.js and src/js/shim/file.js

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_NewObject,
    JS_NewArray,
    JS_NewUint8ArrayCopy,
    JS_IsFunction,
    JS_Call,
    JS_ToInt32,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    jsNull,
    jsBool,
    jsException,
    jsIsException,
    jsIsNull,
    jsIsUndefined,
    jsToBool,
    jsNewString,
} from "../qjs_engine.cp";
import {
    webidlDefineMethod,
} from "../webidl_runtime.cp";

fn isValidInputType(s: []const u8): bool {
    if (std.mem.eql(u8, s, "button")) return true;
    if (std.mem.eql(u8, s, "checkbox")) return true;
    if (std.mem.eql(u8, s, "color")) return true;
    if (std.mem.eql(u8, s, "date")) return true;
    if (std.mem.eql(u8, s, "datetime-local")) return true;
    if (std.mem.eql(u8, s, "email")) return true;
    if (std.mem.eql(u8, s, "file")) return true;
    if (std.mem.eql(u8, s, "hidden")) return true;
    if (std.mem.eql(u8, s, "image")) return true;
    if (std.mem.eql(u8, s, "month")) return true;
    if (std.mem.eql(u8, s, "number")) return true;
    if (std.mem.eql(u8, s, "password")) return true;
    if (std.mem.eql(u8, s, "radio")) return true;
    if (std.mem.eql(u8, s, "range")) return true;
    if (std.mem.eql(u8, s, "reset")) return true;
    if (std.mem.eql(u8, s, "search")) return true;
    if (std.mem.eql(u8, s, "submit")) return true;
    if (std.mem.eql(u8, s, "tel")) return true;
    if (std.mem.eql(u8, s, "text")) return true;
    if (std.mem.eql(u8, s, "time")) return true;
    if (std.mem.eql(u8, s, "url")) return true;
    if (std.mem.eql(u8, s, "week")) return true;
    return false;
}

fn normalizeInputTypeVal(ctx: *JSContext, raw: JSValue): JSValue {
    if (!jsToBool(ctx, raw)) {
        return jsNewString(ctx, "text");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);

    const raw_slice = unsafe { ptr.?[0..len] };
    const trimmed = std.mem.trim(u8, raw_slice, " \t\r\n\x0b\x0c");
    if (trimmed.len == 0 || trimmed.len > 14) {
        return jsNewString(ctx, "text");
    }

    let buf: [16]u8 = undefined;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        buf[i] = std.ascii.toLower(trimmed[i]);
    }
    const lower = buf[0..trimmed.len];
    if (isValidInputType(lower)) {
        return jsNewString(ctx, lower);
    }
    return jsNewString(ctx, "text");
}

@c fn qjs_normalize_input_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "text");
    const raw = unsafe { argv[0] };
    return normalizeInputTypeVal(ctx, raw);
}

@c fn qjs_input_value_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "value");
    const val = unsafe { argv[0] };
    if (val.tag != JS_TAG_STRING) {
        return jsNewString(ctx, "value");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return jsNewString(ctx, "value");
    defer JS_FreeCString(ctx, ptr);

    const t = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, t, "checkbox") || std.mem.eql(u8, t, "radio")) {
        return jsNewString(ctx, "default/on");
    }
    if (std.mem.eql(u8, t, "file")) {
        return jsNewString(ctx, "filename");
    }
    if (std.mem.eql(u8, t, "hidden") ||
        std.mem.eql(u8, t, "submit") ||
        std.mem.eql(u8, t, "reset") ||
        std.mem.eql(u8, t, "image") ||
        std.mem.eql(u8, t, "button"))
    {
        return jsNewString(ctx, "default");
    }
    return jsNewString(ctx, "value");
}

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*c]const u8): (JSValue)? {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(fn_val)) return jsException();
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return null;
    }
    let dummy: [1]JSValue = undefined;
    const res = JS_Call(ctx, fn_val, obj, 0, unsafe { @ptrCast(&dummy) });
    JS_FreeValue(ctx, fn_val);
    return res;
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*c]const u8, arg0: JSValue): (JSValue)? {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(fn_val)) return jsException();
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return null;
    }
    let args: [1]JSValue = [ arg0 ];
    const res = JS_Call(ctx, fn_val, obj, 1, unsafe { @ptrCast(&args) });
    JS_FreeValue(ctx, fn_val);
    return res;
}

fn getAttrOrDefault(ctx: *JSContext, el: JSValue, attr_name: []const u8, fallback: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttribute");
    if (jsIsException(fn_val)) return jsException();
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return fallback;
    }
    const name_val = jsNewString(ctx, attr_name);
    let args: [1]JSValue = [ name_val ];
    const res = JS_Call(ctx, fn_val, el, 1, unsafe { @ptrCast(&args) });
    JS_FreeValue(ctx, name_val);
    JS_FreeValue(ctx, fn_val);
    JS_FreeValue(ctx, fallback);
    return res;
}

fn hasAttrOrFalse(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "hasAttribute");
    if (jsIsException(fn_val)) return jsException();
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return jsBool(false);
    }
    const name_val = jsNewString(ctx, attr_name);
    let args: [1]JSValue = [ name_val ];
    const res = JS_Call(ctx, fn_val, el, 1, unsafe { @ptrCast(&args) });
    JS_FreeValue(ctx, name_val);
    JS_FreeValue(ctx, fn_val);
    return res;
}

@c fn qjs_sanitize_for_input(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsException();
    const el = unsafe { argv[0] };
    const raw = if (argc >= 2) unsafe { argv[1] } else jsNull();

    const type_attr = getAttrOrDefault(ctx, el, "type", jsNewString(ctx, ""));
    if (jsIsException(type_attr)) return jsException();
    const t_val = normalizeInputTypeVal(ctx, type_attr);
    JS_FreeValue(ctx, type_attr);
    if (jsIsException(t_val)) return jsException();

    const multiple_val = hasAttrOrFalse(ctx, el, "multiple");
    if (jsIsException(multiple_val)) {
        JS_FreeValue(ctx, t_val);
        return jsException();
    }
    const min_val = getAttrOrDefault(ctx, el, "min", jsNull());
    if (jsIsException(min_val)) {
        JS_FreeValue(ctx, t_val);
        JS_FreeValue(ctx, multiple_val);
        return jsException();
    }
    const max_val = getAttrOrDefault(ctx, el, "max", jsNull());
    if (jsIsException(max_val)) {
        JS_FreeValue(ctx, t_val);
        JS_FreeValue(ctx, multiple_val);
        JS_FreeValue(ctx, min_val);
        return jsException();
    }
    const step_val = getAttrOrDefault(ctx, el, "step", jsNull());
    if (jsIsException(step_val)) {
        JS_FreeValue(ctx, t_val);
        JS_FreeValue(ctx, multiple_val);
        JS_FreeValue(ctx, min_val);
        JS_FreeValue(ctx, max_val);
        return jsException();
    }

    const opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, opts, "multiple", multiple_val);
    * = JS_SetPropertyStr(ctx, opts, "minAttr", min_val);
    * = JS_SetPropertyStr(ctx, opts, "maxAttr", max_val);
    * = JS_SetPropertyStr(ctx, opts, "stepAttr", step_val);

    const g = JS_GetGlobalObject(ctx);
    const sanitize_fn = JS_GetPropertyStr(ctx, g, "sanitizeInputValue");
    JS_FreeValue(ctx, g);
    if (!JS_IsFunction(ctx, sanitize_fn)) {
        JS_FreeValue(ctx, sanitize_fn);
        JS_FreeValue(ctx, t_val);
        JS_FreeValue(ctx, opts);
        return JS_DupValue(ctx, raw);
    }

    let args: [3]JSValue = [ t_val, raw, opts ];
    const out = JS_Call(ctx, sanitize_fn, jsNull(), 3, unsafe { @ptrCast(&args) });
    JS_FreeValue(ctx, sanitize_fn);
    JS_FreeValue(ctx, t_val);
    JS_FreeValue(ctx, opts);
    return out;
}

fn isFormTag(ctx: *JSContext, node: JSValue): bool {
    const tag_val = JS_GetPropertyStr(ctx, node, "tagName");
    if (jsIsException(tag_val)) {
        JS_FreeValue(ctx, tag_val);
        return false;
    }
    defer JS_FreeValue(ctx, tag_val);
    if (!jsToBool(ctx, tag_val)) return false;

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tag_val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);

    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, "form");
}

fn walkFindFormById(ctx: *JSContext, node: JSValue, form_id: []const u8): JSValue {
    if (!jsToBool(ctx, node)) return jsNull();

    const nt_val = JS_GetPropertyStr(ctx, node, "nodeType");
    if (!jsIsException(nt_val)) {
        let nt: i32 = 0;
        const ok = JS_ToInt32(ctx, &nt, nt_val) == 0;
        JS_FreeValue(ctx, nt_val);
        if (ok && nt == 1 && isFormTag(ctx, node)) {
            const nid_val = getAttrOrDefault(ctx, node, "id", jsNull());
            if (jsIsException(nid_val)) return jsException();
            defer JS_FreeValue(ctx, nid_val);
            if (nid_val.tag == JS_TAG_STRING) {
                let nlen: usize = 0;
                const nptr = JS_ToCStringLen2(ctx, &nlen, nid_val, 0);
                if (nptr != null) {
                    const nslice = unsafe { nptr.?[0..nlen] };
                    const matched = std.mem.eql(u8, nslice, form_id);
                    JS_FreeCString(ctx, nptr);
                    if (matched) return JS_DupValue(ctx, node);
                }
            }
        }
    } else {
        JS_FreeValue(ctx, nt_val);
    }

    let child = JS_GetPropertyStr(ctx, node, "firstChild");
    while (jsToBool(ctx, child)) {
        if (jsIsException(child)) return jsException();
        const found = walkFindFormById(ctx, child, form_id);
        if (!jsIsNull(found)) {
            JS_FreeValue(ctx, child);
            return found;
        }
        const next = JS_GetPropertyStr(ctx, child, "nextSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn getParentElemOrNode(ctx: *JSContext, node: JSValue): JSValue {
    const pe = JS_GetPropertyStr(ctx, node, "parentElement");
    if (jsIsException(pe)) return jsException();
    if (jsToBool(ctx, pe)) return pe;
    JS_FreeValue(ctx, pe);
    return JS_GetPropertyStr(ctx, node, "parentNode");
}

@c fn qjs_find_associated_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const element = unsafe { argv[0] };
    if (!jsToBool(ctx, element)) return jsNull();

    const has_form_val = hasAttrOrFalse(ctx, element, "form");
    if (jsIsException(has_form_val)) return jsException();
    const has_form_attr = jsToBool(ctx, has_form_val);
    JS_FreeValue(ctx, has_form_val);

    if (has_form_attr) {
        const form_attr = getAttrOrDefault(ctx, element, "form", jsNull());
        if (jsIsException(form_attr)) return jsException();
        defer JS_FreeValue(ctx, form_attr);

        if (!jsToBool(ctx, form_attr)) return jsNull();
        const conn_val = JS_GetPropertyStr(ctx, element, "isConnected");
        if (jsIsException(conn_val)) return jsException();
        const is_connected = jsToBool(ctx, conn_val);
        JS_FreeValue(ctx, conn_val);
        if (!is_connected) return jsNull();

        let root = jsNull();
        if (r := callMethod0(ctx, element, "getRootNode")) {
            if (jsIsException(r)) return jsException();
            root = r;
        }
        defer JS_FreeValue(ctx, root);

        if (jsToBool(ctx, root)) {
            if (f_opt := callMethod1(ctx, root, "getElementById", form_attr)) {
                if (jsIsException(f_opt)) return jsException();
                if (jsToBool(ctx, f_opt) && isFormTag(ctx, f_opt)) {
                    return f_opt;
                }
                JS_FreeValue(ctx, f_opt);
                return jsNull();
            }
        }

        // Walk root tree for detached documents/subtrees
        let walk_root = if (jsToBool(ctx, root)) JS_DupValue(ctx, root) else JS_DupValue(ctx, element);
        if (!jsToBool(ctx, root)) {
            while (true) {
                const pn = JS_GetPropertyStr(ctx, walk_root, "parentNode");
                if (jsIsException(pn)) {
                    JS_FreeValue(ctx, walk_root);
                    return jsException();
                }
                if (!jsToBool(ctx, pn)) {
                    JS_FreeValue(ctx, pn);
                    break;
                }
                JS_FreeValue(ctx, walk_root);
                walk_root = pn;
            }
        }
        defer JS_FreeValue(ctx, walk_root);

        let flen: usize = 0;
        const fptr = JS_ToCStringLen2(ctx, &flen, form_attr, 0);
        if (fptr == null) return jsNull();
        defer JS_FreeCString(ctx, fptr);
        const form_id = unsafe { fptr.?[0..flen] };
        return walkFindFormById(ctx, walk_root, form_id);
    }

    let curr = getParentElemOrNode(ctx, element);
    while (jsToBool(ctx, curr)) {
        if (jsIsException(curr)) return jsException();
        if (isFormTag(ctx, curr)) {
            return curr;
        }
        const next = getParentElemOrNode(ctx, curr);
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

fn callGlobalHook(ctx: *JSContext, target_global: JSValue, hook_name: [*c]const u8, argc: i32, argv: [*]const JSValue!): (JSValue)? {
    const fn_val = JS_GetPropertyStr(ctx, target_global, hook_name);
    if (jsIsException(fn_val)) return jsException();
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return null;
    }
    const res = JS_Call(ctx, fn_val, target_global, argc, argv);
    JS_FreeValue(ctx, fn_val);
    return res;
}

@c fn qjs_install_input_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let target = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else JS_GetGlobalObject(ctx);
    if (jsIsNull(target) || jsIsUndefined(target)) {
        JS_FreeValue(ctx, target);
        target = JS_GetGlobalObject(ctx);
    }
    defer JS_FreeValue(ctx, target);

    let dummy: [1]JSValue = undefined;
    if (res := callGlobalHook(ctx, target, "__capsurf_register_html_input", 0, unsafe { @ptrCast(&dummy) })) {
        JS_FreeValue(ctx, res);
    }
    return jsBool(true);
}

@c fn qjs_string_to_utf8(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const raw = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (argc < 1) JS_FreeValue(ctx, raw);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);

    const s_val = jsNewString(ctx, unsafe { ptr.?[0..len] });
    if (jsIsException(s_val)) return jsException();
    defer JS_FreeValue(ctx, s_val);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let args: [1]JSValue = [ s_val ];
    if (res := callGlobalHook(ctx, g, "__capsurf_utf8_encode", 1, unsafe { @ptrCast(&args) })) {
        return res;
    }
    let empty: [1]u8 = [ 0 ];
    return JS_NewUint8ArrayCopy(ctx, unsafe { @ptrCast(&empty) }, 0);
}

@c fn qjs_utf8_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const bytes = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let args: [1]JSValue = [ bytes ];
    if (res := callGlobalHook(ctx, g, "__capsurf_utf8_decode", 1, unsafe { @ptrCast(&args) })) {
        return res;
    }
    return jsNewString(ctx, "");
}

@c fn qjs_create_file_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const init_files = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let args: [1]JSValue = [ init_files ];
    if (res := callGlobalHook(ctx, g, "__capsurf_createFileList", 1, unsafe { @ptrCast(&args) })) {
        return res;
    }
    return JS_NewArray(ctx);
}

pub fn registerFormsInputGlue(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "normalizeInputType", qjs_normalize_input_type, 1);
    webidlDefineMethod(ctx, global, "inputValueMode", qjs_input_value_mode, 1);
    webidlDefineMethod(ctx, global, "sanitizeForInput", qjs_sanitize_for_input, 2);
    webidlDefineMethod(ctx, global, "findAssociatedForm", qjs_find_associated_form, 1);
    webidlDefineMethod(ctx, global, "installInputElement", qjs_install_input_element, 1);
    webidlDefineMethod(ctx, global, "__capsurf_install_input_glue", qjs_install_input_element, 1);
    webidlDefineMethod(ctx, global, "stringToUtf8", qjs_string_to_utf8, 1);
    webidlDefineMethod(ctx, global, "utf8ToString", qjs_utf8_to_string, 1);
    webidlDefineMethod(ctx, global, "createFileList", qjs_create_file_list, 1);
}
