// src/js/impl/cssom_impl.cp
// Native CP helpers for CSSOM (@supports & named colors via cap:css + cascade.cp) (Phase 1318B)

import { CssColor } from "cap:css";
import { cssEvalSupports, cssEvalSupportsDecl } from "../../css/cascade.cp";
import {
    JSContext,
    JSValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    jsBool,
    jsNull,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

@c fn qjs_css_eval_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let empty_ns: [0][]const u8 = [];
    return jsBool(cssEvalSupports(s, empty_ns[0..0]));
}

@c fn qjs_css_decl_supported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    let p_len: usize = 0;
    const p_ptr = JS_ToCStringLen2(ctx, &p_len, unsafe { argv[0] }, 0);
    if (p_ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, p_ptr);
    let v_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &v_len, unsafe { argv[1] }, 0);
    if (v_ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, v_ptr);
    const prop = unsafe { p_ptr.?[0..p_len] };
    const val = unsafe { v_ptr.?[0..v_len] };
    let empty_ns: [0][]const u8 = [];
    return jsBool(cssEvalSupportsDecl(prop, val, empty_ns[0..0]));
}

@c fn qjs_named_color_rgb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return jsNull();
    for (ch of s) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) return jsNull();
    }
    if (std.ascii.eqlIgnoreCase(s, "transparent")) {
        return jsNewString(ctx, "rgba(0, 0, 0, 0)");
    }
    if (c := CssColor.parse(s)) {
        if (c.a == 255) {
            let buf: [32]u8 = undefined;
            const formatted = std.fmt.bufPrint(buf[0..], "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) catch return jsNull();
            return jsNewString(ctx, formatted);
        }
    }
    return jsNull();
}

pub fn registerCssomHelpers(ctx: *JSContext, global_obj: JSValue) {
    defineMethod(ctx, global_obj, "__capsurf_css_eval_supports", qjs_css_eval_supports, 1);
    defineMethod(ctx, global_obj, "__capsurf_css_decl_supported", qjs_css_decl_supported, 2);
    defineMethod(ctx, global_obj, "__capsurf_named_color_rgb", qjs_named_color_rgb, 1);
}
