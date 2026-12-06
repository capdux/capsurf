// src/js/impl/canvas2d_impl.cp
// Native CP backend for Canvas2D Color Parsing (cap:css) & PNG Encoding (cap:image) (Phase 1316)

import { CssColor } from "cap:css";
import { PngCodec } from "../../render/png.cp";
import {
    JSContext,
    JSValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_NewArray,
    JS_SetPropertyUint32,
    jsInt,
    jsFloat,
    jsNull,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";
import { webidlExtractBytes } from "../webidl_runtime.cp";

@c fn qjs_canvas2d_parse_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len == 0) return jsNull();

    if (c := CssColor.parse(s)) {
        const arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(@as(i32, c.r)));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(@as(i32, c.g)));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(@as(i32, c.b)));
        * = JS_SetPropertyUint32(ctx, arr, 3, jsFloat(@as(f64, c.a) / 255.0));
        return arr;
    }
    return jsNull();
}

@c fn qjs_canvas2d_encode_png_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "data:image/png;base64,");
    let w_i: i32 = 0;
    let h_i: i32 = 0;
    * = JS_ToInt32(ctx, &w_i, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &h_i, unsafe { argv[1] });
    if (w_i <= 0 || h_i <= 0) return jsNewString(ctx, "data:image/png;base64,");

    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[2] }, alloc) orelse return jsNewString(ctx, "data:image/png;base64,");
    defer alloc.free(raw);

    const png_bytes = PngCodec.encodeRgbaWithLevel(raw, @intCast(w_i), @intCast(h_i), 1);
    if (png_bytes.len == 0) return jsNewString(ctx, "data:image/png;base64,");

    const prefix = "data:image/png;base64,";
    const enc_len = std.base64.standard.Encoder.calcSize(png_bytes.len);
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return jsNewString(ctx, "data:image/png;base64,");
    defer alloc.free(out);
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], png_bytes);
    return jsNewString(ctx, out);
}

pub fn registerCanvas2dHelpers(ctx: *JSContext, global_obj: JSValue) {
    defineMethod(ctx, global_obj, "__capsurf_css_parse_rgba", qjs_canvas2d_parse_color, 1);
    defineMethod(ctx, global_obj, "__capsurf_encode_png_data_url", qjs_canvas2d_encode_png_data_url, 3);
}
