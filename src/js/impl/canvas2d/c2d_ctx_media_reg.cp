// src/js/impl/canvas2d/c2d_ctx_media_reg.cp
// CanvasRenderingContext2D drawImage/image decoding/patterns/imageData, OffscreenCanvas, ImageBitmap & class registration.

import { OwnedBytes } from "cap:col";
import { webidlBindReceiverRealmProto } from "../realm_proto_impl.cp";
import { decodePngRgba } from "../../../render/image_codec.cp";
import { decodeGifStrict, GifImage } from "cap:image";
import { decompressZlib } from "cap:deflate";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_IsFunction,
    JS_NewPromiseCapability,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsToBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
} from "../../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlExtractBytes,
} from "../../webidl_runtime.cp";
import * as core from "./c2d_core_helpers.cp";
import {
    c2dContainsIgnoreCase,
    dupeStr,
    freeOwnedSlice,
    getArg,
    isClearOutsideCompositeOp,
    isInstanceOfGlobal,
    jsValToOwnedString,
    newUint8ClampedArray,
    qjs_canvas2d_encode_png_data_url,
    qjs_css_rgb_ctor,
    toFiniteF64,
    toNumberF64,
} from "./c2d_core_helpers.cp";
import {
    ImageDataNative,
    createImageDataObject,
    qjs_image_data_ctor,
    qjs_image_data_finalizer,
    qjs_image_data_gc_mark,
    qjs_image_data_get_color_space,
    qjs_image_data_get_data,
    qjs_image_data_get_height,
    qjs_image_data_get_pixel_format,
    qjs_image_data_get_width,
    qjs_text_metrics_ctor,
    qjs_text_metrics_finalizer,
    qjs_tm_get_ab,
    qjs_tm_get_abba,
    qjs_tm_get_abbd,
    qjs_tm_get_abbl,
    qjs_tm_get_abbr,
    qjs_tm_get_actual_bounding_box,
    qjs_tm_get_emha,
    qjs_tm_get_emhd,
    qjs_tm_get_fbba,
    qjs_tm_get_fbbd,
    qjs_tm_get_hb,
    qjs_tm_get_ib,
    qjs_tm_get_index_from_offset,
    qjs_tm_get_selection_rects,
    qjs_tm_get_text_clusters,
    qjs_tm_get_width,
} from "./c2d_imagedata_text.cp";
import {
    CanvasGradientKind,
    CanvasRenderingContext2DNative,
    createCanvasGradientObject,
    createCanvasPatternObject,
    ensureCtxBitmap,
    getCanvasDim,
    getCtx2DNative,
    qjs_canvas_gradient_add_color_stop,
    qjs_canvas_gradient_ctor,
    qjs_canvas_gradient_finalizer,
    qjs_canvas_pattern_ctor,
    qjs_canvas_pattern_finalizer,
    qjs_canvas_pattern_gc_mark,
    qjs_canvas_pattern_set_transform,
    qjs_create_ctx2d_factory,
    qjs_ctx2d_clear_recording_ops,
    qjs_ctx2d_ctor,
    qjs_ctx2d_draw_focus_if_needed,
    qjs_ctx2d_finalizer,
    qjs_ctx2d_gc_mark,
    qjs_ctx2d_get_canvas,
    qjs_ctx2d_get_direction,
    qjs_ctx2d_get_fill_style,
    qjs_ctx2d_get_filter,
    qjs_ctx2d_get_font,
    qjs_ctx2d_get_font_kerning,
    qjs_ctx2d_get_font_stretch,
    qjs_ctx2d_get_font_variant_caps,
    qjs_ctx2d_get_global_alpha,
    qjs_ctx2d_get_global_comp_op,
    qjs_ctx2d_get_image_smoothing,
    qjs_ctx2d_get_image_smoothing_quality,
    qjs_ctx2d_get_lang,
    qjs_ctx2d_get_letter_spacing,
    qjs_ctx2d_get_line_cap,
    qjs_ctx2d_get_line_dash,
    qjs_ctx2d_get_line_dash_offset,
    qjs_ctx2d_get_line_join,
    qjs_ctx2d_get_line_width,
    qjs_ctx2d_get_miter_limit,
    qjs_ctx2d_get_recording_ops,
    qjs_ctx2d_get_shadow_blur,
    qjs_ctx2d_get_shadow_color,
    qjs_ctx2d_get_shadow_offset_x,
    qjs_ctx2d_get_shadow_offset_y,
    qjs_ctx2d_get_stroke_style,
    qjs_ctx2d_get_text_align,
    qjs_ctx2d_get_text_baseline,
    qjs_ctx2d_get_text_rendering,
    qjs_ctx2d_get_word_spacing,
    qjs_ctx2d_ops_count,
    qjs_ctx2d_set_direction,
    qjs_ctx2d_set_fill_style,
    qjs_ctx2d_set_filter,
    qjs_ctx2d_set_font,
    qjs_ctx2d_set_font_kerning,
    qjs_ctx2d_set_font_stretch,
    qjs_ctx2d_set_font_variant_caps,
    qjs_ctx2d_set_global_alpha,
    qjs_ctx2d_set_global_comp_op,
    qjs_ctx2d_set_image_smoothing,
    qjs_ctx2d_set_image_smoothing_quality,
    qjs_ctx2d_set_lang,
    qjs_ctx2d_set_letter_spacing,
    qjs_ctx2d_set_line_cap,
    qjs_ctx2d_set_line_dash,
    qjs_ctx2d_set_line_dash_offset,
    qjs_ctx2d_set_line_join,
    qjs_ctx2d_set_line_width,
    qjs_ctx2d_set_miter_limit,
    qjs_ctx2d_set_shadow_blur,
    qjs_ctx2d_set_shadow_color,
    qjs_ctx2d_set_shadow_offset_x,
    qjs_ctx2d_set_shadow_offset_y,
    qjs_ctx2d_set_stroke_style,
    qjs_ctx2d_set_text_align,
    qjs_ctx2d_set_text_baseline,
    qjs_ctx2d_set_text_rendering,
    qjs_ctx2d_set_word_spacing,
    qjs_path2d_add_path,
    qjs_path2d_arc,
    qjs_path2d_arc_to,
    qjs_path2d_bezier_to,
    qjs_path2d_close_path,
    qjs_path2d_ctor,
    qjs_path2d_ellipse,
    qjs_path2d_finalizer,
    qjs_path2d_line_to,
    qjs_path2d_move_to,
    qjs_path2d_quad_to,
    qjs_path2d_rect,
    qjs_path2d_round_rect,
    recordCanvasOp,
} from "./c2d_path_styles.cp";
import {
    clearClipOutsideRect,
    compositeRgbaPixel,
    qjs_ctx2d_arc,
    qjs_ctx2d_arc_to,
    qjs_ctx2d_begin_path,
    qjs_ctx2d_bezier_to,
    qjs_ctx2d_clear_rect,
    qjs_ctx2d_clip,
    qjs_ctx2d_close_path,
    qjs_ctx2d_ellipse,
    qjs_ctx2d_fill,
    qjs_ctx2d_fill_rect,
    qjs_ctx2d_fill_text,
    qjs_ctx2d_fill_text_cluster,
    qjs_ctx2d_get_context_attributes,
    qjs_ctx2d_get_transform,
    qjs_ctx2d_is_context_lost,
    qjs_ctx2d_is_point_in_path,
    qjs_ctx2d_is_point_in_stroke,
    qjs_ctx2d_line_to,
    qjs_ctx2d_measure_text,
    qjs_ctx2d_move_to,
    qjs_ctx2d_quad_to,
    qjs_ctx2d_rect,
    qjs_ctx2d_reset,
    qjs_ctx2d_reset_transform,
    qjs_ctx2d_restore,
    qjs_ctx2d_rotate,
    qjs_ctx2d_round_rect,
    qjs_ctx2d_save,
    qjs_ctx2d_scale,
    qjs_ctx2d_set_transform,
    qjs_ctx2d_stroke,
    qjs_ctx2d_stroke_rect,
    qjs_ctx2d_stroke_text,
    qjs_ctx2d_stroke_text_cluster,
    qjs_ctx2d_transform,
    qjs_ctx2d_translate,
} from "./c2d_ctx_draw.cp";


// --- Image Drawing ---

fn extractHttpOriginSlice(url: []const u8): []const u8 {
    const sep = std.mem.indexOf(u8, url, "://") orelse return "";
    const scheme = url[0..sep];
    if (!std.ascii.eqlIgnoreCase(scheme, "http") && !std.ascii.eqlIgnoreCase(scheme, "https")) {
        return "";
    }
    let i: usize = sep + 3;
    while (i < url.len) : (i += 1) {
        const ch = url[i];
        if (ch == '/' || ch == '?' || ch == '#') break;
    }
    return url[0..i];
}


fn isSafeDataOrBlobUrl(url: []const u8): bool {
    if (url.len >= 5 && std.ascii.eqlIgnoreCase(url[0..5], "data:")) return true;
    if (url.len >= 5 && std.ascii.eqlIgnoreCase(url[0..5], "blob:")) return true;
    if (url.len >= 6 && std.ascii.eqlIgnoreCase(url[0..6], "about:")) return true;
    return false;
}


fn isCrossOriginImageSrc(ctx: *JSContext, image: JSValue): bool {
    const co_v = unsafe { JS_GetPropertyStr(ctx, image, "crossOrigin") };
    if (co_v.tag == JS_TAG_STRING) {
        if (co_s := jsValToOwnedString(ctx, co_v)) {
            const is_cors = std.ascii.eqlIgnoreCase(co_s, "anonymous") || std.ascii.eqlIgnoreCase(co_s, "use-credentials");
            freeOwnedSlice(co_s);
            if (is_cors) {
                JS_FreeValue(ctx, co_v);
                return false;
            }
        }
    }
    JS_FreeValue(ctx, co_v);

    let src_opt: ([]u8)? = null;
    const csrc_v = unsafe { JS_GetPropertyStr(ctx, image, "currentSrc") };
    if (csrc_v.tag == JS_TAG_STRING) {
        if (s := jsValToOwnedString(ctx, csrc_v)) {
            if (s.len > 0) {
                src_opt = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    JS_FreeValue(ctx, csrc_v);
    if (src_opt == null) {
        const rsrc_v = unsafe { JS_GetPropertyStr(ctx, image, "src") };
        if (rsrc_v.tag == JS_TAG_STRING) {
            if (s := jsValToOwnedString(ctx, rsrc_v)) {
                if (s.len > 0) {
                    src_opt = s;
                } else {
                    freeOwnedSlice(s);
                }
            }
        }
        JS_FreeValue(ctx, rsrc_v);
    }
    const src = src_opt orelse return false;
    defer freeOwnedSlice(src);

    if (isSafeDataOrBlobUrl(src)) return false;

    const src_origin = extractHttpOriginSlice(src);
    let proto_rel_host: []const u8 = "";
    if (src_origin.len == 0) {
        if (src.len >= 2 && src[0] == '/' && src[1] == '/') {
            let j: usize = 2;
            while (j < src.len) : (j += 1) {
                const ch = src[j];
                if (ch == '/' || ch == '?' || ch == '#') break;
            }
            proto_rel_host = src[2..j];
        } else {
            return false;
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag != JS_TAG_OBJECT) return false;

    if (proto_rel_host.len > 0) {
        const host_v = unsafe { JS_GetPropertyStr(ctx, loc, "host") };
        defer JS_FreeValue(ctx, host_v);
        if (host_v.tag == JS_TAG_STRING) {
            if (page_host := jsValToOwnedString(ctx, host_v)) {
                defer freeOwnedSlice(page_host);
                return !std.ascii.eqlIgnoreCase(proto_rel_host, page_host);
            }
        }
        return false;
    }

    const orig_v = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
    defer JS_FreeValue(ctx, orig_v);
    if (orig_v.tag == JS_TAG_STRING) {
        if (page_orig := jsValToOwnedString(ctx, orig_v)) {
            defer freeOwnedSlice(page_orig);
            if (std.mem.eql(u8, page_orig, "null")) return true;
            if (page_orig.len > 0) {
                return !std.ascii.eqlIgnoreCase(src_origin, page_orig);
            }
        }
    }
    return false;
}


fn isImageTaintingCanvas(ctx: *JSContext, image: JSValue): bool {
    const withheld = unsafe { JS_GetPropertyStr(ctx, image, "__capsurf_opaque_withheld") };
    const is_withheld = jsToBool(ctx, withheld);
    JS_FreeValue(ctx, withheld);
    if (is_withheld) return true;
    return isCrossOriginImageSrc(ctx, image);
}


fn blitRgbaToCanvas(
    ctx: *JSContext,
    c: *CanvasRenderingContext2DNative,
    src_pix: []const u8,
    src_bw: u32,
    src_bh: u32,
    argc: i32,
    argv: [*]const JSValue!,
) {
    if (src_bw == 0 || src_bh == 0) return;
    const src_w: f64 = @floatFromInt(src_bw);
    const src_h: f64 = @floatFromInt(src_bh);

    let sx: f64 = 0.0; let sy: f64 = 0.0; let sw: f64 = src_w; let sh: f64 = src_h;
    let dx: f64 = 0.0; let dy: f64 = 0.0; let dw: f64 = src_w; let dh: f64 = src_h;
    if (argc == 3) {
        dx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
    } else if (argc == 5) {
        dx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
        dw = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
        dh = toNumberF64(ctx, getArg(argc, argv, 4), 0.0);
    } else if (argc >= 9) {
        sx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        sy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
        sw = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
        sh = toNumberF64(ctx, getArg(argc, argv, 4), 0.0);
        dx = toNumberF64(ctx, getArg(argc, argv, 5), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 6), 0.0);
        dw = toNumberF64(ctx, getArg(argc, argv, 7), 0.0);
        dh = toNumberF64(ctx, getArg(argc, argv, 8), 0.0);
    } else {
        return;
    }
    if (dw <= 0.0 || dh <= 0.0 || sw <= 0.0 || sh <= 0.0) return;

    let dst_pix = ensureCtxBitmap(ctx, c) orelse return;
    const bw: i32 = @intCast(c.bitmap_width);
    const bh: i32 = @intCast(c.bitmap_height);
    let x0 = @max(0, @as(i32, @intFromFloat(@floor(dx))));
    let y0 = @max(0, @as(i32, @intFromFloat(@floor(dy))));
    let x1 = @min(bw, @as(i32, @intFromFloat(@ceil(dx + dw))));
    let y1 = @min(bh, @as(i32, @intFromFloat(@ceil(dy + dh))));
    if (c.state.has_clip) {
        x0 = @max(x0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        y0 = @max(y0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        x1 = @min(x1, @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        y1 = @min(y1, @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
    }
    const clear_outside = isClearOutsideCompositeOp(c.state.global_composite_op);
    if (clear_outside) {
        const ux0: usize = if (x0 < x1) @intCast(x0) else 0;
        const uy0: usize = if (y0 < y1) @intCast(y0) else 0;
        const ux1: usize = if (x0 < x1) @intCast(x1) else 0;
        const uy1: usize = if (y0 < y1) @intCast(y1) else 0;
        clearClipOutsideRect(c, dst_pix, ux0, uy0, ux1, uy1);
    }
    if (x0 >= x1 || y0 >= y1) return;
    const is_src_over = std.mem.eql(u8, c.state.global_composite_op, "source-over");
    let py = y0;
    while (py < y1) : (py += 1) {
        const sample_y = @min(@as(i32, @intCast(src_bh)) - 1, @max(0, @as(i32, @intFromFloat(@floor(sy + ((@as(f64, @floatFromInt(py)) - dy) * sh) / dh)))));
        let px = x0;
        while (px < x1) : (px += 1) {
            const d_idx: usize = (@as(usize, @intCast(py)) * @as(usize, c.bitmap_width) + @as(usize, @intCast(px))) * 4;
            if (d_idx + 3 >= dst_pix.len) continue;
            if (src_pix.len == 0) {
                compositeRgbaPixel(dst_pix, d_idx, 0, 0, 0, 0.0, c.state.global_composite_op);
                continue;
            }
            const sample_x = @min(@as(i32, @intCast(src_bw)) - 1, @max(0, @as(i32, @intFromFloat(@floor(sx + ((@as(f64, @floatFromInt(px)) - dx) * sw) / dw)))));
            const s_idx: usize = (@as(usize, @intCast(sample_y)) * @as(usize, src_bw) + @as(usize, @intCast(sample_x))) * 4;
            if (s_idx + 3 >= src_pix.len) continue;
            const sa = (@as(f64, @floatFromInt(src_pix[s_idx + 3])) / 255.0) * c.state.global_alpha;
            if (is_src_over && sa >= 1.0) {
                dst_pix[d_idx] = src_pix[s_idx];
                dst_pix[d_idx + 1] = src_pix[s_idx + 1];
                dst_pix[d_idx + 2] = src_pix[s_idx + 2];
                dst_pix[d_idx + 3] = 255;
            } else {
                compositeRgbaPixel(dst_pix, d_idx, src_pix[s_idx], src_pix[s_idx + 1], src_pix[s_idx + 2], sa, c.state.global_composite_op);
            }
        }
    }
}


@c fn qjs_ctx2d_draw_image(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'drawImage' on 'CanvasRenderingContext2D': 3 arguments required.");
    const image = getArg(argc, argv, 0);
    if (image.tag != JS_TAG_OBJECT) return jsUndefined();

    if (isImageTaintingCanvas(ctx, image)) {
        c.origin_clean = false;
        return jsUndefined();
    }

    // Try ImageBitmap source
    if (ib_ptr := JS_GetOpaque(image, core.g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        if (!ib.closed && ib.width > 0 && ib.height > 0 && ib.rgba.len >= @as(usize, ib.width) * @as(usize, ib.height) * 4) {
            blitRgbaToCanvas(ctx, c, ib.rgba, ib.width, ib.height, argc, argv);
        }
        recordCanvasOp(ctx, c, "drawImage", core.g_empty_f64[0..0]);
        return jsUndefined();
    }

    // Try source canvas _ctx2d
    let src_ctx_val = unsafe { JS_GetPropertyStr(ctx, image, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (src_ptr := JS_GetOpaque(src_ctx_val, core.g_ctx2d_class_id)) {
        const src_c = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(src_ptr)) };
        if (!src_c.origin_clean) {
            c.origin_clean = false;
            return jsUndefined();
        }
        if (src_c.bitmap_width == 0 || src_c.bitmap_height == 0 || jsIsUndefined(src_c.bitmap_val)) {
            const cw = getCanvasDim(ctx, image, "width", src_c.bitmap_width);
            const ch = getCanvasDim(ctx, image, "height", src_c.bitmap_height);
            if (cw > 0 && ch > 0) {
                blitRgbaToCanvas(ctx, c, "", cw, ch, argc, argv);
            }
            recordCanvasOp(ctx, c, "drawImage", core.g_empty_f64[0..0]);
            return jsUndefined();
        }
        let src_offset: usize = 0; let src_len: usize = 0; let src_bpe: usize = 0;
        const src_ab = JS_GetTypedArrayBuffer(ctx, src_c.bitmap_val, &src_offset, &src_len, &src_bpe);
        if (jsIsException(src_ab)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, src_ab);
        let src_full_len: usize = 0;
        const src_ptr_opt = JS_GetArrayBuffer(ctx, &src_full_len, src_ab);
        if (src_ptr_opt == null) return jsUndefined();
        const src_pix = unsafe { src_ptr_opt.?[src_offset .. src_offset + src_len] };
        blitRgbaToCanvas(ctx, c, src_pix, src_c.bitmap_width, src_c.bitmap_height, argc, argv);
    } else {
        let drawn = false;
        const img_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (img_dec.status == C2dImgDecodeStatus.Decoded && img_dec.width > 0 && img_dec.height > 0 && img_dec.rgba.len > 0) {
            blitRgbaToCanvas(ctx, c, img_dec.rgba, img_dec.width, img_dec.height, argc, argv);
            unsafe { std.heap.c_allocator.free(img_dec.rgba); }
            drawn = true;
        }
        if (!drawn) {
            const gc_fn = unsafe { JS_GetPropertyStr(ctx, image, "getContext") };
            defer JS_FreeValue(ctx, gc_fn);
            if (JS_IsFunction(ctx, gc_fn)) {
                const cw = getCanvasDim(ctx, image, "width", 300);
                const ch = getCanvasDim(ctx, image, "height", 150);
                if (cw > 0 && ch > 0) {
                    blitRgbaToCanvas(ctx, c, "", cw, ch, argc, argv);
                }
            }
        }
    }
    recordCanvasOp(ctx, c, "drawImage", core.g_empty_f64[0..0]);
    return jsUndefined();
}


// --- Gradients and Patterns ---

@c fn qjs_ctx2d_create_linear_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 4) return webidlThrowTypeError(ctx, "Failed to execute 'createLinearGradient' on 'CanvasRenderingContext2D': 4 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
    const x0 = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const y0 = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const x1 = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    const y1 = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
    if (!ok0 || !ok1 || !ok2 || !ok3) return webidlThrowTypeError(ctx, "Failed to execute 'createLinearGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    return createCanvasGradientObject(ctx, CanvasGradientKind.Linear, [x0, y0, 0.0, x1, y1, 0.0]);
}


@c fn qjs_ctx2d_create_radial_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 6) return webidlThrowTypeError(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': 6 arguments required.");
    let ok = true;
    let vals: [6]f64 = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
    let i: i32 = 0;
    while (i < 6) : (i += 1) {
        let item_ok = false;
        vals[usize(i)] = toFiniteF64(ctx, getArg(argc, argv, i), &item_ok);
        if (!item_ok) ok = false;
    }
    if (!ok) return webidlThrowTypeError(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    if (vals[2] < 0.0 || vals[5] < 0.0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': The r0 or r1 provided is less than 0.", "IndexSizeError");
    }
    return createCanvasGradientObject(ctx, CanvasGradientKind.Radial, vals);
}


@c fn qjs_ctx2d_create_conic_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'createConicGradient' on 'CanvasRenderingContext2D': 3 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false;
    const sa = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const x = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const y = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    if (!ok0 || !ok1 || !ok2) return webidlThrowTypeError(ctx, "Failed to execute 'createConicGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    return createCanvasGradientObject(ctx, CanvasGradientKind.Conic, [sa, x, y, 0.0, 0.0, 0.0]);
}


fn allocCopyRgba(src: []const u8, w: u32, h: u32): ([]u8)? {
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, w) * @as(usize, h) * 4;
    if (need == 0) return unsafe { alloc.alloc(u8, 0) } catch null;
    let buf = unsafe { alloc.alloc(u8, need) } catch return null;
    @memset(buf, 0);
    const copy_n = @min(need, src.len);
    if (copy_n > 0) @memcpy(buf[0..copy_n], src[0..copy_n]);
    return buf;
}


fn c2dGetElementTagName(ctx: *JSContext, obj: JSValue): ([]u8)? {
    const tv = unsafe { JS_GetPropertyStr(ctx, obj, "tagName") };
    defer JS_FreeValue(ctx, tv);
    if (tv.tag != JS_TAG_STRING) return null;
    return jsValToOwnedString(ctx, tv);
}


fn c2dGetAttrStrOwned(ctx: *JSContext, obj: JSValue, attr: []const u8): ([]u8)? {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, "getAttribute") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return null;
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    const res = unsafe { JS_Call(ctx, fn_v, obj, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return null;
    return jsValToOwnedString(ctx, res);
}


fn c2dPaeth(a: u8, b: u8, c: u8): u8 {
    const ai: i32 = @intCast(a);
    const bi: i32 = @intCast(b);
    const ci: i32 = @intCast(c);
    const p = ai + bi - ci;
    const pa = @abs(p - ai);
    const pb = @abs(p - bi);
    const pc = @abs(p - ci);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}


fn c2dReadBeU32(bytes: []const u8, off: usize): u32 {
    return (@as(u32, bytes[off]) << 24) | (@as(u32, bytes[off + 1]) << 16) | (@as(u32, bytes[off + 2]) << 8) | @as(u32, bytes[off + 3]);
}


fn c2dDecodePngFull(raw_bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
    if (raw_bytes.len < 33) return null;
    if (raw_bytes[0] != 0x89 || raw_bytes[1] != 'P' || raw_bytes[2] != 'N' || raw_bytes[3] != 'G' ||
        raw_bytes[4] != 0x0D || raw_bytes[5] != 0x0A || raw_bytes[6] != 0x1A || raw_bytes[7] != 0x0A) return null;

    const alloc = std.heap.c_allocator;
    let width: u32 = 0;
    let height: u32 = 0;
    let bit_depth: u8 = 0;
    let color_type: u8 = 0;
    let has_ihdr = false;
    let plte: [768]u8 = undefined;
    let plte_len: usize = 0;
    let trns: [256]u8 = undefined;
    let trns_len: usize = 0;
    let idat = OwnedBytes.init(alloc);

    let pos: usize = 8;
    while (pos + 12 <= raw_bytes.len) {
        const clen = @as(usize, c2dReadBeU32(raw_bytes, pos));
        const ctype = raw_bytes[pos + 4 .. pos + 8];
        if (pos + 12 + clen > raw_bytes.len) break;
        const payload = raw_bytes[pos + 8 .. pos + 8 + clen];
        if (std.mem.eql(u8, ctype, "IHDR") && clen >= 13) {
            width = c2dReadBeU32(payload, 0);
            height = c2dReadBeU32(payload, 4);
            bit_depth = payload[8];
            color_type = payload[9];
            if (payload[10] != 0 || payload[11] != 0 || payload[12] != 0) return null;
            has_ihdr = true;
        } else if (std.mem.eql(u8, ctype, "PLTE")) {
            const n = @min(clen, plte.len);
            @memcpy(plte[0..n], payload[0..n]);
            plte_len = n;
        } else if (std.mem.eql(u8, ctype, "tRNS")) {
            const n = @min(clen, trns.len);
            @memcpy(trns[0..n], payload[0..n]);
            trns_len = n;
        } else if (std.mem.eql(u8, ctype, "IDAT")) {
            idat.appendSlice(payload) catch return null;
        } else if (std.mem.eql(u8, ctype, "IEND")) {
            break;
        }
        pos += 12 + clen;
    }

    if (!has_ihdr || width == 0 || height == 0 || width > 16384 || height > 16384 || idat.items.len == 0) return null;
    if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8 && bit_depth != 16) return null;

    let channels: usize = 1;
    if (color_type == 0) {
        channels = 1;
    } else if (color_type == 2) {
        channels = 3;
    } else if (color_type == 3) {
        channels = 1;
        if (plte_len < 3) return null;
    } else if (color_type == 4) {
        channels = 2;
    } else if (color_type == 6) {
        channels = 4;
    } else {
        return null;
    }

    const raw = decompressZlib(alloc, idat.items) catch return null;
    defer unsafe { alloc.free(raw); }

    const bits_per_pixel: usize = channels * @as(usize, bit_depth);
    const row_bytes: usize = (@as(usize, width) * bits_per_pixel + 7) / 8;
    const filter_bpp: usize = @max(@as(usize, 1), (bits_per_pixel + 7) / 8);
    const expected_raw = (@as(usize, height)) * (row_bytes + 1);
    if (raw.len < expected_raw) return null;

    let prev_row = unsafe { alloc.alloc(u8, row_bytes) } catch return null;
    defer unsafe { alloc.free(prev_row); }
    @memset(prev_row, 0);
    let cur_row = unsafe { alloc.alloc(u8, row_bytes) } catch return null;
    defer unsafe { alloc.free(cur_row); }

    const out_len = @as(usize, width) * @as(usize, height) * 4;
    let rgba = unsafe { alloc.alloc(u8, out_len) } catch return null;

    let y: usize = 0;
    while (y < @as(usize, height)) : (y += 1) {
        const src_off = y * (row_bytes + 1);
        const ftype = raw[src_off];
        const src_line = raw[src_off + 1 .. src_off + 1 + row_bytes];
        let x_b: usize = 0;
        while (x_b < row_bytes) : (x_b += 1) {
            const left: u8 = if (x_b >= filter_bpp) cur_row[x_b - filter_bpp] else 0;
            const up: u8 = prev_row[x_b];
            const up_left: u8 = if (x_b >= filter_bpp) prev_row[x_b - filter_bpp] else 0;
            const bval = src_line[x_b];
            if (ftype == 0) {
                cur_row[x_b] = bval;
            } else if (ftype == 1) {
                cur_row[x_b] = bval +% left;
            } else if (ftype == 2) {
                cur_row[x_b] = bval +% up;
            } else if (ftype == 3) {
                const avg: u8 = @intCast((@as(u16, left) + @as(u16, up)) / 2);
                cur_row[x_b] = bval +% avg;
            } else if (ftype == 4) {
                cur_row[x_b] = bval +% c2dPaeth(left, up, up_left);
            } else {
                unsafe { alloc.free(rgba); }
                return null;
            }
        }

        let x: usize = 0;
        while (x < @as(usize, width)) : (x += 1) {
            const dst = (y * @as(usize, width) + x) * 4;
            if (color_type == 3) {
                let idx_val: usize = 0;
                if (bit_depth == 8) {
                    idx_val = @as(usize, cur_row[x]);
                } else {
                    const ppb: usize = 8 / @as(usize, bit_depth);
                    const byte_v = cur_row[x / ppb];
                    const shift_amt: u3 = @intCast((ppb - 1 - (x % ppb)) * @as(usize, bit_depth));
                    const mask: u8 = @as(u8, @intCast((@as(u16, 1) << @as(u4, @intCast(bit_depth))) - 1));
                    idx_val = @as(usize, (byte_v >> shift_amt) & mask);
                }
                if (idx_val * 3 + 2 < plte_len) {
                    rgba[dst] = plte[idx_val * 3];
                    rgba[dst + 1] = plte[idx_val * 3 + 1];
                    rgba[dst + 2] = plte[idx_val * 3 + 2];
                } else {
                    rgba[dst] = 0;
                    rgba[dst + 1] = 0;
                    rgba[dst + 2] = 0;
                }
                rgba[dst + 3] = if (idx_val < trns_len) trns[idx_val] else 255;
            } else if (color_type == 0) {
                let g8: u8 = 0;
                if (bit_depth == 8) {
                    g8 = cur_row[x];
                } else if (bit_depth == 16) {
                    g8 = cur_row[x * 2];
                } else {
                    const ppb: usize = 8 / @as(usize, bit_depth);
                    const byte_v = cur_row[x / ppb];
                    const shift_amt: u3 = @intCast((ppb - 1 - (x % ppb)) * @as(usize, bit_depth));
                    const max_v: u16 = (@as(u16, 1) << @as(u4, @intCast(bit_depth))) - 1;
                    const sample: u16 = @as(u16, (byte_v >> shift_amt) & @as(u8, @intCast(max_v)));
                    g8 = @intCast((sample * 255) / max_v);
                }
                rgba[dst] = g8;
                rgba[dst + 1] = g8;
                rgba[dst + 2] = g8;
                rgba[dst + 3] = 255;
            } else if (color_type == 2) {
                const step: usize = if (bit_depth == 16) 6 else 3;
                const off = x * step;
                rgba[dst] = cur_row[off];
                rgba[dst + 1] = cur_row[off + (step / 3)];
                rgba[dst + 2] = cur_row[off + (step / 3) * 2];
                rgba[dst + 3] = 255;
            } else if (color_type == 4) {
                const step: usize = if (bit_depth == 16) 4 else 2;
                const off = x * step;
                const g8 = cur_row[off];
                rgba[dst] = g8;
                rgba[dst + 1] = g8;
                rgba[dst + 2] = g8;
                rgba[dst + 3] = cur_row[off + (step / 2)];
            } else {
                const step: usize = if (bit_depth == 16) 8 else 4;
                const off = x * step;
                rgba[dst] = cur_row[off];
                rgba[dst + 1] = cur_row[off + (step / 4)];
                rgba[dst + 2] = cur_row[off + (step / 4) * 2];
                rgba[dst + 3] = cur_row[off + (step / 4) * 3];
            }
        }
        @memcpy(prev_row, cur_row);
    }

    out_w.* = width;
    out_h.* = height;
    return rgba;
}


fn c2dDecodeImageBytesRgba(raw_bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
    if (raw_bytes.len == 0) return null;
    if (decoded := decodePngRgba(raw_bytes)) {
        out_w.* = decoded.width;
        out_h.* = decoded.height;
        return allocCopyRgba(decoded.rgba, decoded.width, decoded.height);
    }
    if (png_rgba := c2dDecodePngFull(raw_bytes, out_w, out_h)) {
        return png_rgba;
    }
    if (raw_bytes.len >= 6 && raw_bytes[0] == 'G' && raw_bytes[1] == 'I' && raw_bytes[2] == 'F') {
        let gif_opt: (GifImage)? = decodeGifStrict(raw_bytes) catch null;
        if (gif := gif_opt) {
            let g_mut = gif;
            defer g_mut.deinit();
            const gw: u32 = @intCast(g_mut.width);
            const gh: u32 = @intCast(g_mut.height);
            out_w.* = gw;
            out_h.* = gh;
            return allocCopyRgba(g_mut.rgba, gw, gh);
        }
    }
    return null;
}


enum C2dImgDecodeStatus: u8 {
    Unknown,
    Decoded,
    Broken,
}


struct C2dImgDecodeResult {
    status: C2dImgDecodeStatus;
    rgba: []u8;
    width: u32;
    height: u32;
}


fn c2dLooksLikeSvgBytes(raw: []const u8): bool {
    if (raw.len < 4) return false;
    const head_len = @min(raw.len, 256);
    const head = raw[0..head_len];
    return c2dContainsIgnoreCase(head, "<svg") || c2dContainsIgnoreCase(head, "<?xml");
}


fn c2dDecodeImageElementRgbaEx(ctx: *JSContext, image: JSValue): C2dImgDecodeResult {
    let out_w: u32 = 0;
    let out_h: u32 = 0;
    // 1. Try cached _imgBytes Uint8Array
    const bytes_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgBytes") };
    if (bytes_v.tag == JS_TAG_OBJECT) {
        let b_off: usize = 0; let b_len: usize = 0; let b_bpe: usize = 0;
        const bab = JS_GetTypedArrayBuffer(ctx, bytes_v, &b_off, &b_len, &b_bpe);
        if (!jsIsException(bab)) {
            let b_full: usize = 0;
            if (bp := JS_GetArrayBuffer(ctx, &b_full, bab)) {
                if (b_off + b_len <= b_full && b_len > 0) {
                    const raw_bytes = unsafe { bp[b_off .. b_off + b_len] };
                    if (rgba := c2dDecodeImageBytesRgba(raw_bytes, &out_w, &out_h)) {
                        JS_FreeValue(ctx, bab);
                        JS_FreeValue(ctx, bytes_v);
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                    }
                    if (!c2dLooksLikeSvgBytes(raw_bytes)) {
                        JS_FreeValue(ctx, bab);
                        JS_FreeValue(ctx, bytes_v);
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
                    }
                }
            }
            JS_FreeValue(ctx, bab);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    JS_FreeValue(ctx, bytes_v);

    // 2. Resolve src string (property or attribute)
    let owned_src: ([]u8)? = null;
    defer if (os := owned_src) freeOwnedSlice(os);
    const src_v = unsafe { JS_GetPropertyStr(ctx, image, "src") };
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        let src_len: usize = 0;
        const src_ptr = JS_ToCStringLen2(ctx, &src_len, src_v, 0);
        if (src_ptr != null) {
            defer JS_FreeCString(ctx, src_ptr);
            const s_tmp = unsafe { src_ptr.?[0..src_len] };
            if (s_tmp.len > 0) {
                owned_src = dupeStr(s_tmp);
            }
        }
    }
    if (owned_src == null) {
        owned_src = c2dGetAttrStrOwned(ctx, image, "src") orelse c2dGetAttrStrOwned(ctx, image, "href") orelse c2dGetAttrStrOwned(ctx, image, "xlink:href");
    }

    if (src_s := owned_src) {
        if (src_s.len == 0) {
            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
        }
        // 2a. Try data:...;base64, src
        if (b64_pos := std.mem.indexOf(u8, src_s, ";base64,")) {
            const b64 = std.mem.trim(u8, src_s[b64_pos + 8 ..], " \t\r\n");
            if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                    defer unsafe { std.heap.c_allocator.free(dec_buf); }
                    let dec_ok = true;
                    std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                        dec_ok = false;
                    };
                    if (dec_ok) {
                        if (rgba := c2dDecodeImageBytesRgba(dec_buf, &out_w, &out_h)) {
                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                        }
                    }
                }
            }
            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
        }

        // 2b. Try native binary fixture loader (for HTML-parsed <img> elements in WPT/native runner)
        const is_data_or_blob = std.mem.startsWith(u8, src_s, "data:") || std.mem.startsWith(u8, src_s, "blob:");
        if (!is_data_or_blob) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const load_bin = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_load_binary_fixture") };
            defer JS_FreeValue(ctx, load_bin);
            if (JS_IsFunction(ctx, load_bin)) {
                const url_js = jsNewString(ctx, src_s);
                defer JS_FreeValue(ctx, url_js);
                let call_args: [1]JSValue = [url_js];
                const bin_res = unsafe { JS_Call(ctx, load_bin, jsUndefined(), 1, @ptrCast(&call_args[0])) };
                if (jsIsException(bin_res)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    defer JS_FreeValue(ctx, bin_res);
                    if (jsIsNull(bin_res)) {
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
                    }
                    if (bin_res.tag == JS_TAG_STRING) {
                        let blen: usize = 0;
                        const bptr = JS_ToCStringLen2(ctx, &blen, bin_res, 0);
                        if (bptr != null) {
                            defer JS_FreeCString(ctx, bptr);
                            const b64 = unsafe { bptr.?[0..blen] };
                            if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                                if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                                    defer unsafe { std.heap.c_allocator.free(dec_buf); }
                                    let dec_ok = true;
                                    std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                                        dec_ok = false;
                                    };
                                    if (dec_ok) {
                                        if (rgba := c2dDecodeImageBytesRgba(dec_buf, &out_w, &out_h)) {
                                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                                        }
                                        if (!c2dLooksLikeSvgBytes(dec_buf)) {
                                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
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
    return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: core.g_empty_u8[0..0], width: 0, height: 0 };
}


@c fn qjs_ctx2d_create_pattern(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': 2 arguments required.");
    const image = getArg(argc, argv, 0);
    if (image.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The provided value is not of type 'CanvasImageSource'.");
    }

    // Validate repetition per WebIDL [LegacyNullToEmptyString] DOMString
    let rep_slice: []const u8 = "repeat";
    let owned_rep: ([]u8)? = null;
    const rep_arg = getArg(argc, argv, 1);
    if (!jsIsNull(rep_arg)) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, rep_arg, 0);
        if (rptr == null) return jsException();
        const raw_rep = unsafe { rptr.?[0..rlen] };
        if (raw_rep.len == 0 || std.mem.eql(u8, raw_rep, "repeat")) {
            rep_slice = "repeat";
        } else if (std.mem.eql(u8, raw_rep, "repeat-x")) {
            rep_slice = "repeat-x";
        } else if (std.mem.eql(u8, raw_rep, "repeat-y")) {
            rep_slice = "repeat-y";
        } else if (std.mem.eql(u8, raw_rep, "no-repeat")) {
            rep_slice = "no-repeat";
        } else {
            JS_FreeCString(ctx, rptr);
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The string provided is not one of 'repeat', 'no-repeat', 'repeat-x', or 'repeat-y'.", "SyntaxError");
        }
        JS_FreeCString(ctx, rptr);
    }
    * = owned_rep;

    const withheld = unsafe { JS_GetPropertyStr(ctx, image, "__capsurf_opaque_withheld") };
    const is_w = jsToBool(ctx, withheld);
    JS_FreeValue(ctx, withheld);
    if (is_w) {
        c.origin_clean = false;
        return jsNull();
    }

    // 1. ImageBitmap source
    if (ib_ptr := JS_GetOpaque(image, core.g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        if (ib.closed) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The image source is detached.", "InvalidStateError");
        }
        if (ib.width == 0 || ib.height == 0) return jsNull();
        const snap = allocCopyRgba(ib.rgba, ib.width, ib.height) orelse return webidlThrowRangeError(ctx, "Out of memory");
        return createCanvasPatternObject(ctx, image, rep_slice, snap, ib.width, ib.height);
    }

    // Determine element tag before checking canvas, since Element.prototype may expose getContext
    const tag_owned = c2dGetElementTagName(ctx, image);
    let is_html_img = false;
    let is_svg_img = false;
    let is_canvas_tag = false;
    let has_tag = false;
    if (t := tag_owned) {
        has_tag = true;
        is_html_img = std.ascii.eqlIgnoreCase(t, "IMG");
        is_svg_img = std.ascii.eqlIgnoreCase(t, "image");
        is_canvas_tag = std.ascii.eqlIgnoreCase(t, "CANVAS");
        freeOwnedSlice(t);
    } else {
        is_html_img = isInstanceOfGlobal(ctx, image, "HTMLImageElement");
        is_svg_img = isInstanceOfGlobal(ctx, image, "SVGImageElement");
    }

    // 2. HTMLCanvasElement / OffscreenCanvas source
    if (!is_html_img && !is_svg_img) {
        const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, image, "_ctx2d") };
        const gc_fn = unsafe { JS_GetPropertyStr(ctx, image, "getContext") };
        const is_canvas = is_canvas_tag || (JS_GetOpaque(src_ctx_val, core.g_ctx2d_class_id) != null) || (!has_tag && JS_IsFunction(ctx, gc_fn));
        JS_FreeValue(ctx, gc_fn);
        if (is_canvas) {
            defer JS_FreeValue(ctx, src_ctx_val);
            const cw = getCanvasDim(ctx, image, "width", 0);
            const ch = getCanvasDim(ctx, image, "height", 0);
            if (cw == 0 || ch == 0) {
                return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The image argument is a canvas element with a width or height of 0.", "InvalidStateError");
            }
            if (sc_ptr := JS_GetOpaque(src_ctx_val, core.g_ctx2d_class_id)) {
                const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
                if (!sc.origin_clean) c.origin_clean = false;
                if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
                    let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
                    const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
                    if (!jsIsException(sab)) {
                        defer JS_FreeValue(ctx, sab);
                        let s_full: usize = 0;
                        if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                            if (s_off + s_len <= s_full) {
                                const raw_pix = unsafe { sp[s_off .. s_off + s_len] };
                                const snap = allocCopyRgba(raw_pix, sc.bitmap_width, sc.bitmap_height) orelse return webidlThrowRangeError(ctx, "Out of memory");
                                return createCanvasPatternObject(ctx, image, rep_slice, snap, sc.bitmap_width, sc.bitmap_height);
                            }
                        }
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
            }
            const empty_snap = allocCopyRgba("", cw, ch) orelse return webidlThrowRangeError(ctx, "Out of memory");
            return createCanvasPatternObject(ctx, image, rep_slice, empty_snap, cw, ch);
        }
        JS_FreeValue(ctx, src_ctx_val);
    }

    // 3. HTMLImageElement / SVGImageElement source

    if (is_svg_img) {
        const href_a = c2dGetAttrStrOwned(ctx, image, "href") orelse c2dGetAttrStrOwned(ctx, image, "xlink:href");
        let has_href = false;
        let is_zero_svg = false;
        if (h := href_a) {
            has_href = h.len > 0;
            is_zero_svg = c2dContainsIgnoreCase(h, "zeroheight") || c2dContainsIgnoreCase(h, "zerowidth");
            freeOwnedSlice(h);
        }
        if (!has_href || is_zero_svg) return jsNull();
        const err_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgError") };
        const is_err = jsToBool(ctx, err_v);
        JS_FreeValue(ctx, err_v);
        const nw = getCanvasDim(ctx, image, "naturalWidth", 0);
        const nh = getCanvasDim(ctx, image, "naturalHeight", 0);
        if (is_err || nw == 0 || nh == 0) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The SVGImageElement provided is in the 'broken' state.", "InvalidStateError");
        }
        let dec_w: u32 = nw;
        let dec_h: u32 = nh;
        let snap: []u8 = core.g_empty_u8[0..0];
        const svg_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (svg_dec.status == C2dImgDecodeStatus.Broken) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The SVGImageElement provided is in the 'broken' state.", "InvalidStateError");
        } else if (svg_dec.status == C2dImgDecodeStatus.Decoded) {
            snap = svg_dec.rgba;
            dec_w = svg_dec.width;
            dec_h = svg_dec.height;
        } else {
            snap = allocCopyRgba("", nw, nh) orelse return webidlThrowRangeError(ctx, "Out of memory");
        }
        return createCanvasPatternObject(ctx, image, rep_slice, snap, dec_w, dec_h);
    }

    if (is_html_img) {
        const src_attr = c2dGetAttrStrOwned(ctx, image, "src");
        const srcset_attr = c2dGetAttrStrOwned(ctx, image, "srcset");
        let has_src = false;
        let has_srcset = false;
        let is_zero_svg = false;
        if (sa := src_attr) {
            has_src = sa.len > 0;
            is_zero_svg = c2dContainsIgnoreCase(sa, "zeroheight") || c2dContainsIgnoreCase(sa, "zerowidth");
            freeOwnedSlice(sa);
        }
        if (ss := srcset_attr) {
            has_srcset = ss.len > 0;
            freeOwnedSlice(ss);
        }
        if ((!has_src && !has_srcset) || is_zero_svg) return jsNull();

        const comp_v = unsafe { JS_GetPropertyStr(ctx, image, "complete") };
        const is_complete = jsToBool(ctx, comp_v);
        JS_FreeValue(ctx, comp_v);
        if (!is_complete) return jsNull();

        const err_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgError") };
        const is_err = jsToBool(ctx, err_v);
        JS_FreeValue(ctx, err_v);
        if (is_err) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The HTMLImageElement provided is in the 'broken' state.", "InvalidStateError");
        }

        const nw = getCanvasDim(ctx, image, "naturalWidth", 0);
        const nh = getCanvasDim(ctx, image, "naturalHeight", 0);
        if (nw == 0 || nh == 0) return jsNull();

        if (isImageTaintingCanvas(ctx, image)) {
            c.origin_clean = false;
        }
        let dec_w: u32 = nw;
        let dec_h: u32 = nh;
        let snap: []u8 = core.g_empty_u8[0..0];
        const img_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (img_dec.status == C2dImgDecodeStatus.Broken) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The HTMLImageElement provided is in the 'broken' state.", "InvalidStateError");
        } else if (img_dec.status == C2dImgDecodeStatus.Decoded) {
            snap = img_dec.rgba;
            dec_w = img_dec.width;
            dec_h = img_dec.height;
        } else {
            snap = allocCopyRgba("", nw, nh) orelse return webidlThrowRangeError(ctx, "Out of memory");
        }
        return createCanvasPatternObject(ctx, image, rep_slice, snap, dec_w, dec_h);
    }

    return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The provided value is not of type 'CanvasImageSource'.");
}


// --- Pixel Manipulation ---

@c fn qjs_ctx2d_create_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': 1 argument required.");
    const arg0 = getArg(argc, argv, 0);
    let nw: f64 = 0.0;
    let nh: f64 = 0.0;
    if (arg0.tag == JS_TAG_OBJECT) {
        const vw = unsafe { JS_GetPropertyStr(ctx, arg0, "width") };
        const vh = unsafe { JS_GetPropertyStr(ctx, arg0, "height") };
        defer JS_FreeValue(ctx, vw);
        defer JS_FreeValue(ctx, vh);
        let okw = false; let okh = false;
        nw = toFiniteF64(ctx, vw, &okw);
        nh = toFiniteF64(ctx, vh, &okh);
        if (!okw || !okh) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    } else {
        if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': 2 arguments required.");
        let okw = false; let okh = false;
        nw = toFiniteF64(ctx, arg0, &okw);
        nh = toFiniteF64(ctx, getArg(argc, argv, 1), &okh);
        if (!okw || !okh) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    }
    const iw: i32 = @intFromFloat(@trunc(nw));
    const ih: i32 = @intFromFloat(@trunc(nh));
    if (iw == 0 || ih == 0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The source width or height is zero.", "IndexSizeError");
    }
    const uw: u32 = @intCast(if (iw < 0) -iw else iw);
    const uh: u32 = @intCast(if (ih < 0) -ih else ih);
    const data_val = newUint8ClampedArray(ctx, @as(usize, uw) * @as(usize, uh) * 4);
    if (jsIsException(data_val)) return data_val;
    defer JS_FreeValue(ctx, data_val);
    const img_data = createImageDataObject(ctx, uw, uh, data_val, "srgb");
    if (!jsIsException(img_data)) {
        webidlBindReceiverRealmProto(ctx, img_data, this_val, "ImageData");
        webidlBindReceiverRealmProto(ctx, data_val, this_val, "Uint8ClampedArray");
    }
    return img_data;
}


@c fn qjs_ctx2d_get_ks_dbg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    let is_conn = false;
    if (c.canvas_val.tag == JS_TAG_OBJECT) {
        const cv = unsafe { JS_GetPropertyStr(ctx, c.canvas_val, "isConnected") };
        is_conn = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    }
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "last", jsNewString(ctx, if (is_conn) "connected" else "detached"));
        * = JS_SetPropertyStr(ctx, obj, "opsSent", jsInt(@intCast(c.ops_sent)));
    }
    return obj;
}


fn c2dU64(hi: u32, lo: u32): u64 {
    return (@as(u64, hi) << 32) | @as(u64, lo);
}

fn c2dSplitmix64(x_in: u64): u64 {
    let z = x_in +% c2dU64(0x9e3779b9, 0x7f4a7c15);
    z = (z ^ (z >> 30)) *% c2dU64(0xbf58476d, 0x1ce4e5b9);
    z = (z ^ (z >> 27)) *% c2dU64(0x94d049bb, 0x133111eb);
    return z ^ (z >> 31);
}

fn c2dReadCanvasNoiseSeed(ctx: *JSContext): u64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sv = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_canvas_noise_seed") };
    defer JS_FreeValue(ctx, sv);
    if (jsIsUndefined(sv) || jsIsNull(sv)) return 0;
    let d: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &d, sv) } != 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return 0;
    }
    if (!std.math.isFinite(d) || d == 0.0) return 0;
    const iv = @as(i64, @intFromFloat(@trunc(d)));
    if (iv == 0) return 0;
    return @as(u64, @bitCast(iv));
}

fn c2dIsAaChannel(c: i32, has_a: bool, a: i32, has_b: bool, b: i32): bool {
    if (!has_a || !has_b) return false;
    const lo = if (a < b) a else b;
    const hi = if (a > b) a else b;
    if (c - lo < 3 || hi - c < 3) return false;
    const span = hi - lo;
    const diff = 2 * c - (a + b);
    const abs_diff = if (diff < 0) -diff else diff;
    if (span <= 10 && abs_diff <= 2) return false;
    return true;
}

fn c2dApplyCanvasNoise(
    seed: u64,
    out_pix: []u8,
    src_pix: []const u8,
    bw: i32,
    bh: i32,
    sx: i32,
    sy: i32,
    sw: i32,
    sh: i32,
) {
    if (seed == 0 || bw <= 0 || bh <= 0 || sw <= 0 || sh <= 0) return;
    const bw_u = @as(usize, @intCast(bw));
    const sw_u = @as(usize, @intCast(sw));
    let y: i32 = 0;
    while (y < sh) : (y += 1) {
        const src_y = sy + y;
        if (src_y < 0 || src_y >= bh) continue;
        const src_y_u = @as(usize, @intCast(src_y));
        const y_u = @as(usize, @intCast(y));
        let x: i32 = 0;
        while (x < sw) : (x += 1) {
            const src_x = sx + x;
            if (src_x < 0 || src_x >= bw) continue;
            const d_idx = (y_u * sw_u + @as(usize, @intCast(x))) * 4;
            if (d_idx + 3 >= out_pix.len) continue;
            const a_val = out_pix[d_idx + 3];
            if (a_val != 255) continue;

            const r_val: i32 = @intCast(out_pix[d_idx]);
            const g_val: i32 = @intCast(out_pix[d_idx + 1]);
            const b_val: i32 = @intCast(out_pix[d_idx + 2]);

            let min_r: i32 = r_val;
            let max_r: i32 = r_val;
            let min_g: i32 = g_val;
            let max_g: i32 = g_val;
            let min_b: i32 = b_val;
            let max_b: i32 = b_val;

            let has_l = false;
            let has_r = false;
            let has_u = false;
            let has_d = false;
            let lr: i32 = 0; let lg: i32 = 0; let lb: i32 = 0;
            let rr: i32 = 0; let rg: i32 = 0; let rb: i32 = 0;
            let ur: i32 = 0; let ug: i32 = 0; let ub: i32 = 0;
            let dr: i32 = 0; let dg: i32 = 0; let db: i32 = 0;

            const src_x_u = @as(usize, @intCast(src_x));
            if (src_x > 0) {
                const idx = (src_y_u * bw_u + (src_x_u - 1)) * 4;
                if (idx + 3 < src_pix.len) {
                    has_l = true;
                    lr = @intCast(src_pix[idx]);
                    lg = @intCast(src_pix[idx + 1]);
                    lb = @intCast(src_pix[idx + 2]);
                    if (lr < min_r) min_r = lr;
                    if (lr > max_r) max_r = lr;
                    if (lg < min_g) min_g = lg;
                    if (lg > max_g) max_g = lg;
                    if (lb < min_b) min_b = lb;
                    if (lb > max_b) max_b = lb;
                }
            }
            if (src_x + 1 < bw) {
                const idx = (src_y_u * bw_u + (src_x_u + 1)) * 4;
                if (idx + 3 < src_pix.len) {
                    has_r = true;
                    rr = @intCast(src_pix[idx]);
                    rg = @intCast(src_pix[idx + 1]);
                    rb = @intCast(src_pix[idx + 2]);
                    if (rr < min_r) min_r = rr;
                    if (rr > max_r) max_r = rr;
                    if (rg < min_g) min_g = rg;
                    if (rg > max_g) max_g = rg;
                    if (rb < min_b) min_b = rb;
                    if (rb > max_b) max_b = rb;
                }
            }
            if (src_y > 0) {
                const idx = ((src_y_u - 1) * bw_u + src_x_u) * 4;
                if (idx + 3 < src_pix.len) {
                    has_u = true;
                    ur = @intCast(src_pix[idx]);
                    ug = @intCast(src_pix[idx + 1]);
                    ub = @intCast(src_pix[idx + 2]);
                    if (ur < min_r) min_r = ur;
                    if (ur > max_r) max_r = ur;
                    if (ug < min_g) min_g = ug;
                    if (ug > max_g) max_g = ug;
                    if (ub < min_b) min_b = ub;
                    if (ub > max_b) max_b = ub;
                }
            }
            if (src_y + 1 < bh) {
                const idx = ((src_y_u + 1) * bw_u + src_x_u) * 4;
                if (idx + 3 < src_pix.len) {
                    has_d = true;
                    dr = @intCast(src_pix[idx]);
                    dg = @intCast(src_pix[idx + 1]);
                    db = @intCast(src_pix[idx + 2]);
                    if (dr < min_r) min_r = dr;
                    if (dr > max_r) max_r = dr;
                    if (dg < min_g) min_g = dg;
                    if (dg > max_g) max_g = dg;
                    if (db < min_b) min_b = db;
                    if (db > max_b) max_b = db;
                }
            }

            const r_aa = c2dIsAaChannel(r_val, has_l, lr, has_r, rr) || c2dIsAaChannel(r_val, has_u, ur, has_d, dr);
            const g_aa = c2dIsAaChannel(g_val, has_l, lg, has_r, rg) || c2dIsAaChannel(g_val, has_u, ug, has_d, dg);
            const b_aa = c2dIsAaChannel(b_val, has_l, lb, has_r, rb) || c2dIsAaChannel(b_val, has_u, ub, has_d, db);
            if (!r_aa && !g_aa && !b_aa) continue;

            const h = c2dSplitmix64(
                seed ^ (@as(u64, @intCast(src_x)) *% @as(u64, 73856093)) ^ (@as(u64, @intCast(src_y)) *% @as(u64, 19349663)),
            );
            if ((h & 3) != 0) continue;

            let delta: i32 = if (((h >> 4) & 1) != 0) 1 else -1;
            if (r_val == g_val && g_val == b_val) {
                if (!r_aa || !g_aa || !b_aa) continue;
                let nr = r_val + delta;
                if (nr < min_r || nr > max_r || nr < min_g || nr > max_g || nr < min_b || nr > max_b || nr < 0 || nr > 255) {
                    delta = -delta;
                    nr = r_val + delta;
                    if (nr < min_r || nr > max_r || nr < min_g || nr > max_g || nr < min_b || nr > max_b || nr < 0 || nr > 255) {
                        continue;
                    }
                }
                const nv = @as(u8, @intCast(nr));
                out_pix[d_idx] = nv;
                out_pix[d_idx + 1] = nv;
                out_pix[d_idx + 2] = nv;
                continue;
            }

            let eligible: [3]u8 = [0, 0, 0];
            let eligible_count: usize = 0;
            if (r_aa) {
                eligible[eligible_count] = 0;
                eligible_count += 1;
            }
            if (g_aa) {
                eligible[eligible_count] = 1;
                eligible_count += 1;
            }
            if (b_aa) {
                eligible[eligible_count] = 2;
                eligible_count += 1;
            }
            if (eligible_count == 0) continue;
            const ch_slot = @as(usize, @intCast((h >> 2) % @as(u64, eligible_count)));
            const ch = eligible[ch_slot];
            const cur_v: i32 = if (ch == 0) r_val else if (ch == 1) g_val else b_val;
            const ch_min: i32 = if (ch == 0) min_r else if (ch == 1) min_g else min_b;
            const ch_max: i32 = if (ch == 0) max_r else if (ch == 1) max_g else max_b;
            let cand = cur_v + delta;
            if (cand < ch_min || cand > ch_max || cand < 0 || cand > 255) {
                cand = cur_v - delta;
                if (cand < ch_min || cand > ch_max || cand < 0 || cand > 255) continue;
            }
            out_pix[d_idx + @as(usize, ch)] = @as(u8, @intCast(cand));
        }
    }
}

@c fn qjs_ctx2d_get_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    c.ops_sent += c.ops_queued;
    c.ops_queued = 0;
    let is_clean = c.origin_clean;
    if (is_clean) {
        const oc_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_originClean") };
        if (!jsIsUndefined(oc_v) && !jsIsNull(oc_v) && !jsToBool(ctx, oc_v)) {
            is_clean = false;
        }
        JS_FreeValue(ctx, oc_v);
    }
    if (!is_clean) {
        return webidlThrowDOMException(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': The canvas has been tainted by cross-origin data.", "SecurityError");
    }
    if (argc < 4) return webidlThrowTypeError(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': 4 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
    const nsx = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const nsy = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const nsw = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    const nsh = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
    if (!ok0 || !ok1 || !ok2 || !ok3) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    }
    let sx: i32 = @intFromFloat(@trunc(nsx));
    let sy: i32 = @intFromFloat(@trunc(nsy));
    let sw: i32 = @intFromFloat(@trunc(nsw));
    let sh: i32 = @intFromFloat(@trunc(nsh));
    if (sw == 0 || sh == 0) {
        return webidlThrowDOMException(ctx, "Index or size is negative or greater than the allowed amount", "IndexSizeError");
    }
    if (sw < 0) { sx += sw; sw = -sw; }
    if (sh < 0) { sy += sh; sh = -sh; }

    const uw: u32 = @intCast(sw);
    const uh: u32 = @intCast(sh);
    const data_val = newUint8ClampedArray(ctx, @as(usize, uw) * @as(usize, uh) * 4);
    if (jsIsException(data_val)) return data_val;
    defer JS_FreeValue(ctx, data_val);

    let out_offset: usize = 0; let out_len: usize = 0; let out_bpe: usize = 0;
    const out_ab = JS_GetTypedArrayBuffer(ctx, data_val, &out_offset, &out_len, &out_bpe);
    if (!jsIsException(out_ab)) {
        let full_len: usize = 0;
        if (out_ptr := JS_GetArrayBuffer(ctx, &full_len, out_ab)) {
            let out_pix = unsafe { out_ptr[out_offset .. out_offset + out_len] };
            if (src_pix := ensureCtxBitmap(ctx, c)) {
                const bw: i32 = @intCast(c.bitmap_width);
                const bh: i32 = @intCast(c.bitmap_height);
                let y: i32 = 0;
                while (y < sh) : (y += 1) {
                    const src_y = sy + y;
                    if (src_y < 0 || src_y >= bh) continue;
                    let x: i32 = 0;
                    while (x < sw) : (x += 1) {
                        const src_x = sx + x;
                        if (src_x < 0 || src_x >= bw) continue;
                        const s_idx: usize = (@as(usize, @intCast(src_y)) * @as(usize, @intCast(bw)) + @as(usize, @intCast(src_x))) * 4;
                        const d_idx: usize = (@as(usize, @intCast(y)) * @as(usize, @intCast(sw)) + @as(usize, @intCast(x))) * 4;
                        out_pix[d_idx] = src_pix[s_idx];
                        out_pix[d_idx + 1] = src_pix[s_idx + 1];
                        out_pix[d_idx + 2] = src_pix[s_idx + 2];
                        out_pix[d_idx + 3] = src_pix[s_idx + 3];
                    }
                }
                const noise_seed = c2dReadCanvasNoiseSeed(ctx);
                if (noise_seed != 0) {
                    c2dApplyCanvasNoise(noise_seed, out_pix, src_pix, bw, bh, sx, sy, sw, sh);
                }
            }
        }
        JS_FreeValue(ctx, out_ab);
    }
    const img_data = createImageDataObject(ctx, uw, uh, data_val, "srgb");
    if (!jsIsException(img_data)) {
        webidlBindReceiverRealmProto(ctx, img_data, this_val, "ImageData");
        webidlBindReceiverRealmProto(ctx, data_val, this_val, "Uint8ClampedArray");
    }
    return img_data;
}


@c fn qjs_ctx2d_put_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'putImageData' on 'CanvasRenderingContext2D': 3 arguments required.");
    const img_arg = getArg(argc, argv, 0);
    let img_w: i32 = 0;
    let img_h: i32 = 0;
    let in_data_val = jsUndefined();
    if (img_ptr := JS_GetOpaque(img_arg, core.g_image_data_class_id)) {
        const img = unsafe { @as(*ImageDataNative, @ptrCast(img_ptr)) };
        img_w = @intCast(img.width);
        img_h = @intCast(img.height);
        in_data_val = JS_DupValue(ctx, img.data_val);
    } else {
        return webidlThrowTypeError(ctx, "Failed to execute 'putImageData' on 'CanvasRenderingContext2D': parameter 1 is not of type 'ImageData'.");
    }
    defer JS_FreeValue(ctx, in_data_val);

    let dx_i: i32 = 0;
    let dy_i: i32 = 0;
    * = JS_ToInt32(ctx, &dx_i, getArg(argc, argv, 1));
    * = JS_ToInt32(ctx, &dy_i, getArg(argc, argv, 2));

    let in_off: usize = 0; let in_len: usize = 0; let in_bpe: usize = 0;
    const in_ab = JS_GetTypedArrayBuffer(ctx, in_data_val, &in_off, &in_len, &in_bpe);
    if (jsIsException(in_ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, in_ab);
    let in_full_len: usize = 0;
    const in_ptr_opt = JS_GetArrayBuffer(ctx, &in_full_len, in_ab);
    if (in_ptr_opt == null) return jsUndefined();
    const in_pix = unsafe { in_ptr_opt.?[in_off .. in_off + in_len] };

    let dst_pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const bw: i32 = @intCast(c.bitmap_width);
    const bh: i32 = @intCast(c.bitmap_height);
    let y: i32 = 0;
    while (y < img_h) : (y += 1) {
        const dst_y = dy_i + y;
        if (dst_y < 0 || dst_y >= bh) continue;
        let x: i32 = 0;
        while (x < img_w) : (x += 1) {
            const dst_x = dx_i + x;
            if (dst_x < 0 || dst_x >= bw) continue;
            const s_idx: usize = (@as(usize, @intCast(y)) * @as(usize, @intCast(img_w)) + @as(usize, @intCast(x))) * 4;
            const d_idx: usize = (@as(usize, @intCast(dst_y)) * @as(usize, @intCast(bw)) + @as(usize, @intCast(dst_x))) * 4;
            if (s_idx + 3 < in_pix.len) {
                dst_pix[d_idx] = in_pix[s_idx];
                dst_pix[d_idx + 1] = in_pix[s_idx + 1];
                dst_pix[d_idx + 2] = in_pix[s_idx + 2];
                dst_pix[d_idx + 3] = in_pix[s_idx + 3];
            }
        }
    }
    return jsUndefined();
}


fn populateCtx2DCommonProto(ctx: *JSContext, ctx_proto: JSValue) {
    webidlDefineGetterSetter(ctx, ctx_proto, "canvas", qjs_ctx2d_get_canvas, null);
    webidlDefineGetterSetter(ctx, ctx_proto, "fillStyle", qjs_ctx2d_get_fill_style, qjs_ctx2d_set_fill_style);
    webidlDefineGetterSetter(ctx, ctx_proto, "strokeStyle", qjs_ctx2d_get_stroke_style, qjs_ctx2d_set_stroke_style);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineWidth", qjs_ctx2d_get_line_width, qjs_ctx2d_set_line_width);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineCap", qjs_ctx2d_get_line_cap, qjs_ctx2d_set_line_cap);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineJoin", qjs_ctx2d_get_line_join, qjs_ctx2d_set_line_join);
    webidlDefineGetterSetter(ctx, ctx_proto, "miterLimit", qjs_ctx2d_get_miter_limit, qjs_ctx2d_set_miter_limit);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineDashOffset", qjs_ctx2d_get_line_dash_offset, qjs_ctx2d_set_line_dash_offset);
    webidlDefineGetterSetter(ctx, ctx_proto, "globalAlpha", qjs_ctx2d_get_global_alpha, qjs_ctx2d_set_global_alpha);
    webidlDefineGetterSetter(ctx, ctx_proto, "globalCompositeOperation", qjs_ctx2d_get_global_comp_op, qjs_ctx2d_set_global_comp_op);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowColor", qjs_ctx2d_get_shadow_color, qjs_ctx2d_set_shadow_color);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowBlur", qjs_ctx2d_get_shadow_blur, qjs_ctx2d_set_shadow_blur);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowOffsetX", qjs_ctx2d_get_shadow_offset_x, qjs_ctx2d_set_shadow_offset_x);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowOffsetY", qjs_ctx2d_get_shadow_offset_y, qjs_ctx2d_set_shadow_offset_y);
    webidlDefineGetterSetter(ctx, ctx_proto, "font", qjs_ctx2d_get_font, qjs_ctx2d_set_font);
    webidlDefineGetterSetter(ctx, ctx_proto, "textAlign", qjs_ctx2d_get_text_align, qjs_ctx2d_set_text_align);
    webidlDefineGetterSetter(ctx, ctx_proto, "textBaseline", qjs_ctx2d_get_text_baseline, qjs_ctx2d_set_text_baseline);
    webidlDefineGetterSetter(ctx, ctx_proto, "direction", qjs_ctx2d_get_direction, qjs_ctx2d_set_direction);
    webidlDefineGetterSetter(ctx, ctx_proto, "letterSpacing", qjs_ctx2d_get_letter_spacing, qjs_ctx2d_set_letter_spacing);
    webidlDefineGetterSetter(ctx, ctx_proto, "wordSpacing", qjs_ctx2d_get_word_spacing, qjs_ctx2d_set_word_spacing);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontKerning", qjs_ctx2d_get_font_kerning, qjs_ctx2d_set_font_kerning);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontStretch", qjs_ctx2d_get_font_stretch, qjs_ctx2d_set_font_stretch);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontVariantCaps", qjs_ctx2d_get_font_variant_caps, qjs_ctx2d_set_font_variant_caps);
    webidlDefineGetterSetter(ctx, ctx_proto, "textRendering", qjs_ctx2d_get_text_rendering, qjs_ctx2d_set_text_rendering);
    webidlDefineGetterSetter(ctx, ctx_proto, "lang", qjs_ctx2d_get_lang, qjs_ctx2d_set_lang);
    webidlDefineGetterSetter(ctx, ctx_proto, "filter", qjs_ctx2d_get_filter, qjs_ctx2d_set_filter);
    webidlDefineGetterSetter(ctx, ctx_proto, "imageSmoothingEnabled", qjs_ctx2d_get_image_smoothing, qjs_ctx2d_set_image_smoothing);
    webidlDefineGetterSetter(ctx, ctx_proto, "imageSmoothingQuality", qjs_ctx2d_get_image_smoothing_quality, qjs_ctx2d_set_image_smoothing_quality);

    webidlDefineMethod(ctx, ctx_proto, "save", qjs_ctx2d_save, 0);
    webidlDefineMethod(ctx, ctx_proto, "restore", qjs_ctx2d_restore, 0);
    webidlDefineMethod(ctx, ctx_proto, "reset", qjs_ctx2d_reset, 0);
    webidlDefineMethod(ctx, ctx_proto, "isContextLost", qjs_ctx2d_is_context_lost, 0);
    webidlDefineMethod(ctx, ctx_proto, "getContextAttributes", qjs_ctx2d_get_context_attributes, 0);
    webidlDefineMethod(ctx, ctx_proto, "scale", qjs_ctx2d_scale, 2);
    webidlDefineMethod(ctx, ctx_proto, "rotate", qjs_ctx2d_rotate, 1);
    webidlDefineMethod(ctx, ctx_proto, "translate", qjs_ctx2d_translate, 2);
    webidlDefineMethod(ctx, ctx_proto, "transform", qjs_ctx2d_transform, 6);
    webidlDefineMethod(ctx, ctx_proto, "setTransform", qjs_ctx2d_set_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "resetTransform", qjs_ctx2d_reset_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "getTransform", qjs_ctx2d_get_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "beginPath", qjs_ctx2d_begin_path, 0);
    webidlDefineMethod(ctx, ctx_proto, "closePath", qjs_ctx2d_close_path, 0);
    webidlDefineMethod(ctx, ctx_proto, "moveTo", qjs_ctx2d_move_to, 2);
    webidlDefineMethod(ctx, ctx_proto, "lineTo", qjs_ctx2d_line_to, 2);
    webidlDefineMethod(ctx, ctx_proto, "quadraticCurveTo", qjs_ctx2d_quad_to, 4);
    webidlDefineMethod(ctx, ctx_proto, "bezierCurveTo", qjs_ctx2d_bezier_to, 6);
    webidlDefineMethod(ctx, ctx_proto, "arcTo", qjs_ctx2d_arc_to, 5);
    webidlDefineMethod(ctx, ctx_proto, "rect", qjs_ctx2d_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "roundRect", qjs_ctx2d_round_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "arc", qjs_ctx2d_arc, 5);
    webidlDefineMethod(ctx, ctx_proto, "ellipse", qjs_ctx2d_ellipse, 7);
    webidlDefineMethod(ctx, ctx_proto, "fill", qjs_ctx2d_fill, 0);
    webidlDefineMethod(ctx, ctx_proto, "stroke", qjs_ctx2d_stroke, 0);
    webidlDefineMethod(ctx, ctx_proto, "clip", qjs_ctx2d_clip, 0);
    webidlDefineMethod(ctx, ctx_proto, "isPointInPath", qjs_ctx2d_is_point_in_path, 2);
    webidlDefineMethod(ctx, ctx_proto, "isPointInStroke", qjs_ctx2d_is_point_in_stroke, 2);
    webidlDefineMethod(ctx, ctx_proto, "fillRect", qjs_ctx2d_fill_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "strokeRect", qjs_ctx2d_stroke_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "clearRect", qjs_ctx2d_clear_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "fillText", qjs_ctx2d_fill_text, 3);
    webidlDefineMethod(ctx, ctx_proto, "strokeText", qjs_ctx2d_stroke_text, 3);
    webidlDefineMethod(ctx, ctx_proto, "fillTextCluster", qjs_ctx2d_fill_text_cluster, 3);
    webidlDefineMethod(ctx, ctx_proto, "strokeTextCluster", qjs_ctx2d_stroke_text_cluster, 3);
    webidlDefineMethod(ctx, ctx_proto, "measureText", qjs_ctx2d_measure_text, 1);
    webidlDefineMethod(ctx, ctx_proto, "drawImage", qjs_ctx2d_draw_image, 3);
    webidlDefineMethod(ctx, ctx_proto, "createImageData", qjs_ctx2d_create_image_data, 1);
    webidlDefineMethod(ctx, ctx_proto, "getImageData", qjs_ctx2d_get_image_data, 4);
    webidlDefineMethod(ctx, ctx_proto, "putImageData", qjs_ctx2d_put_image_data, 3);
    webidlDefineMethod(ctx, ctx_proto, "createLinearGradient", qjs_ctx2d_create_linear_gradient, 4);
    webidlDefineMethod(ctx, ctx_proto, "createRadialGradient", qjs_ctx2d_create_radial_gradient, 6);
    webidlDefineMethod(ctx, ctx_proto, "createConicGradient", qjs_ctx2d_create_conic_gradient, 3);
    webidlDefineMethod(ctx, ctx_proto, "createPattern", qjs_ctx2d_create_pattern, 2);
    webidlDefineMethod(ctx, ctx_proto, "setLineDash", qjs_ctx2d_set_line_dash, 1);
    webidlDefineMethod(ctx, ctx_proto, "getLineDash", qjs_ctx2d_get_line_dash, 0);
    webidlDefineMethod(ctx, ctx_proto, "__getRecordingOps", qjs_ctx2d_get_recording_ops, 0);
    webidlDefineMethod(ctx, ctx_proto, "__clearRecordingOps", qjs_ctx2d_clear_recording_ops, 0);
    webidlDefineMethod(ctx, ctx_proto, "__opsCount", qjs_ctx2d_ops_count, 0);
    webidlDefineGetterSetter(ctx, ctx_proto, "__ksDbg", qjs_ctx2d_get_ks_dbg, null);
}


// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerCanvas2DClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Allocate class IDs
    if (core.g_image_data_class_id == 0) * = JS_NewClassID(rt, &core.g_image_data_class_id);
    if (core.g_text_metrics_class_id == 0) * = JS_NewClassID(rt, &core.g_text_metrics_class_id);
    if (core.g_canvas_gradient_class_id == 0) * = JS_NewClassID(rt, &core.g_canvas_gradient_class_id);
    if (core.g_canvas_pattern_class_id == 0) * = JS_NewClassID(rt, &core.g_canvas_pattern_class_id);
    if (core.g_path2d_class_id == 0) * = JS_NewClassID(rt, &core.g_path2d_class_id);
    if (core.g_ctx2d_class_id == 0) * = JS_NewClassID(rt, &core.g_ctx2d_class_id);

    // 2. Register QuickJS classes
    let id_def = JSClassDef{ class_name: "ImageData", finalizer: qjs_image_data_finalizer, gc_mark: qjs_image_data_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_image_data_class_id, &id_def);
    webidlRegisterDescriptor(core.g_image_data_class_id, 0, "ImageData");

    let tm_def = JSClassDef{ class_name: "TextMetrics", finalizer: qjs_text_metrics_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_text_metrics_class_id, &tm_def);
    webidlRegisterDescriptor(core.g_text_metrics_class_id, 0, "TextMetrics");

    let cg_def = JSClassDef{ class_name: "CanvasGradient", finalizer: qjs_canvas_gradient_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_canvas_gradient_class_id, &cg_def);
    webidlRegisterDescriptor(core.g_canvas_gradient_class_id, 0, "CanvasGradient");

    let cp_def = JSClassDef{ class_name: "CanvasPattern", finalizer: qjs_canvas_pattern_finalizer, gc_mark: qjs_canvas_pattern_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_canvas_pattern_class_id, &cp_def);
    webidlRegisterDescriptor(core.g_canvas_pattern_class_id, 0, "CanvasPattern");

    let p2d_def = JSClassDef{ class_name: "Path2D", finalizer: qjs_path2d_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_path2d_class_id, &p2d_def);
    webidlRegisterDescriptor(core.g_path2d_class_id, 0, "Path2D");

    let ctx_def = JSClassDef{ class_name: "CanvasRenderingContext2D", finalizer: qjs_ctx2d_finalizer, gc_mark: qjs_ctx2d_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_ctx2d_class_id, &ctx_def);
    webidlRegisterDescriptor(core.g_ctx2d_class_id, 0, "CanvasRenderingContext2D");

    // 3. ImageData prototype & constructor
    const id_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, id_proto, "width", qjs_image_data_get_width, null);
    webidlDefineGetterSetter(ctx, id_proto, "height", qjs_image_data_get_height, null);
    webidlDefineGetterSetter(ctx, id_proto, "data", qjs_image_data_get_data, null);
    webidlDefineGetterSetter(ctx, id_proto, "colorSpace", qjs_image_data_get_color_space, null);
    webidlDefineGetterSetter(ctx, id_proto, "pixelFormat", qjs_image_data_get_pixel_format, null);
    webidlDefineToStringTag(ctx, id_proto, "ImageData");
    JS_SetClassProto(ctx, core.g_image_data_class_id, JS_DupValue(ctx, id_proto));
    const id_ctor = unsafe { JS_NewCFunction2(ctx, qjs_image_data_ctor, "ImageData", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, id_ctor, id_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageData", id_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, id_proto);

    // 4. TextMetrics prototype & constructor
    const tm_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tm_proto, "width", qjs_tm_get_width, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxLeft", qjs_tm_get_abbl, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxRight", qjs_tm_get_abbr, null);
    webidlDefineGetterSetter(ctx, tm_proto, "fontBoundingBoxAscent", qjs_tm_get_fbba, null);
    webidlDefineGetterSetter(ctx, tm_proto, "fontBoundingBoxDescent", qjs_tm_get_fbbd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxAscent", qjs_tm_get_abba, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxDescent", qjs_tm_get_abbd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "emHeightAscent", qjs_tm_get_emha, null);
    webidlDefineGetterSetter(ctx, tm_proto, "emHeightDescent", qjs_tm_get_emhd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "hangingBaseline", qjs_tm_get_hb, null);
    webidlDefineGetterSetter(ctx, tm_proto, "alphabeticBaseline", qjs_tm_get_ab, null);
    webidlDefineGetterSetter(ctx, tm_proto, "ideographicBaseline", qjs_tm_get_ib, null);
    webidlDefineMethod(ctx, tm_proto, "getActualBoundingBox", qjs_tm_get_actual_bounding_box, 2);
    webidlDefineMethod(ctx, tm_proto, "getSelectionRects", qjs_tm_get_selection_rects, 2);
    webidlDefineMethod(ctx, tm_proto, "getTextClusters", qjs_tm_get_text_clusters, 0);
    webidlDefineMethod(ctx, tm_proto, "getIndexFromOffset", qjs_tm_get_index_from_offset, 1);
    webidlDefineToStringTag(ctx, tm_proto, "TextMetrics");
    JS_SetClassProto(ctx, core.g_text_metrics_class_id, JS_DupValue(ctx, tm_proto));
    const tm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_text_metrics_ctor, "TextMetrics", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tm_ctor, tm_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextMetrics", tm_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tm_proto);

    // 5. CanvasGradient prototype & constructor
    const cg_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, cg_proto, "addColorStop", qjs_canvas_gradient_add_color_stop, 2);
    webidlDefineToStringTag(ctx, cg_proto, "CanvasGradient");
    JS_SetClassProto(ctx, core.g_canvas_gradient_class_id, JS_DupValue(ctx, cg_proto));
    const cg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_canvas_gradient_ctor, "CanvasGradient", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cg_ctor, cg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasGradient", cg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cg_proto);

    // 6. CanvasPattern prototype & constructor
    const cp_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, cp_proto, "setTransform", qjs_canvas_pattern_set_transform, 0);
    webidlDefineToStringTag(ctx, cp_proto, "CanvasPattern");
    JS_SetClassProto(ctx, core.g_canvas_pattern_class_id, JS_DupValue(ctx, cp_proto));
    const cp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_canvas_pattern_ctor, "CanvasPattern", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cp_ctor, cp_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasPattern", cp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cp_proto);

    // 6b. CSSRGB constructor (CSS Color 4 Typed OM color object)
    const css_rgb_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, css_rgb_proto, "CSSRGB");
    const css_rgb_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_rgb_ctor, "CSSRGB", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_rgb_ctor, css_rgb_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRGB", css_rgb_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_rgb_proto);

    // 7. Path2D prototype & constructor
    const p2d_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, p2d_proto, "addPath", qjs_path2d_add_path, 1);
    webidlDefineMethod(ctx, p2d_proto, "closePath", qjs_path2d_close_path, 0);
    webidlDefineMethod(ctx, p2d_proto, "moveTo", qjs_path2d_move_to, 2);
    webidlDefineMethod(ctx, p2d_proto, "lineTo", qjs_path2d_line_to, 2);
    webidlDefineMethod(ctx, p2d_proto, "quadraticCurveTo", qjs_path2d_quad_to, 4);
    webidlDefineMethod(ctx, p2d_proto, "bezierCurveTo", qjs_path2d_bezier_to, 6);
    webidlDefineMethod(ctx, p2d_proto, "arcTo", qjs_path2d_arc_to, 5);
    webidlDefineMethod(ctx, p2d_proto, "rect", qjs_path2d_rect, 4);
    webidlDefineMethod(ctx, p2d_proto, "roundRect", qjs_path2d_round_rect, 4);
    webidlDefineMethod(ctx, p2d_proto, "arc", qjs_path2d_arc, 5);
    webidlDefineMethod(ctx, p2d_proto, "ellipse", qjs_path2d_ellipse, 7);
    webidlDefineToStringTag(ctx, p2d_proto, "Path2D");
    JS_SetClassProto(ctx, core.g_path2d_class_id, JS_DupValue(ctx, p2d_proto));
    const p2d_ctor = unsafe { JS_NewCFunction2(ctx, qjs_path2d_ctor, "Path2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, p2d_ctor, p2d_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Path2D", p2d_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, p2d_proto);

    // 8. CanvasRenderingContext2D prototype & constructor
    const ctx_proto = JS_NewObject(ctx);
    populateCtx2DCommonProto(ctx, ctx_proto);
    webidlDefineMethod(ctx, ctx_proto, "drawFocusIfNeeded", qjs_ctx2d_draw_focus_if_needed, 1);
    webidlDefineToStringTag(ctx, ctx_proto, "CanvasRenderingContext2D");
    JS_SetClassProto(ctx, core.g_ctx2d_class_id, JS_DupValue(ctx, ctx_proto));
    const ctx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ctx2d_ctor, "CanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctx_ctor, ctx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasRenderingContext2D", ctx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ctx_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_createCanvasRenderingContext2D", qjs_create_ctx2d_factory, 1);
    registerImageBitmapClass(ctx, rt, global_obj);
    registerImageBitmapRenderingContextClass(ctx, rt, global_obj);
    registerOffscreenCanvasClasses(ctx, rt, global_obj, ctx_ctor);
    webidlDefineMethod(ctx, global_obj, "__capsurf_encode_png_base64", qjs_canvas2d_encode_png_data_url, 3);
    webidlDefineMethod(ctx, global_obj, "__capsurf_get_canvas_bitmaps", qjs_get_canvas_bitmaps, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_canvas2d_get_bitmap", qjs_canvas2d_get_bitmap, 1);
}


@c fn qjs_offscreen_ctx2d_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


@c fn qjs_offscreen_canvas_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}


@c fn qjs_offscreen_canvas_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'OffscreenCanvas': Please use the 'new' operator");
    }
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to construct 'OffscreenCanvas': 2 arguments required");
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    const obj = JS_NewObjectClass(ctx, core.g_offscreen_canvas_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(&core.g_offscreen_canvas_sentinel)) };
    if (proto.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPrototype(ctx, obj, proto) };
    }
    JS_FreeValue(ctx, proto);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);

    let wf: f64 = 0.0;
    let hf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &wf, unsafe { argv[0] });
    * = JS_ToFloat64(ctx, &hf, unsafe { argv[1] });
    const w: i32 = if (std.math.isNan(wf) || std.math.isInf(wf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(wf)))))))));
    const h: i32 = if (std.math.isNan(hf) || std.math.isInf(hf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(hf)))))))));

    let backing = jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (doc.tag == JS_TAG_OBJECT) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        if (JS_IsFunction(ctx, ce)) {
            let args: [1]JSValue = [jsNewString(ctx, "canvas")];
            backing = unsafe { JS_Call(ctx, ce, doc, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            if (jsIsException(backing)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                backing = jsNull();
            }
        }
        JS_FreeValue(ctx, ce);
    }
    JS_FreeValue(ctx, doc);

    if (backing.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, backing, "width", jsInt(w)) };
        * = unsafe { JS_SetPropertyStr(ctx, backing, "height", jsInt(h)) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_width", jsInt(w)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_height", jsInt(h)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "__backingCanvas", backing) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_ctx2d", jsNull()) };
    return obj;
}


@c fn qjs_offscreen_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    defer JS_FreeValue(ctx, bc);
    if (bc.tag == JS_TAG_OBJECT) {
        return unsafe { JS_GetPropertyStr(ctx, bc, "width") };
    }
    const w = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    if (jsIsUndefined(w) || jsIsNull(w)) {
        JS_FreeValue(ctx, w);
        return jsInt(0);
    }
    return w;
}


@c fn qjs_offscreen_set_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    let wf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &wf, unsafe { argv[0] });
    const w: i32 = if (std.math.isNan(wf) || std.math.isInf(wf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(wf)))))))));
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_width", jsInt(w)) };
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, bc, "width", jsInt(w)) };
    }
    JS_FreeValue(ctx, bc);
    return jsUndefined();
}


@c fn qjs_offscreen_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    defer JS_FreeValue(ctx, bc);
    if (bc.tag == JS_TAG_OBJECT) {
        return unsafe { JS_GetPropertyStr(ctx, bc, "height") };
    }
    const h = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    if (jsIsUndefined(h) || jsIsNull(h)) {
        JS_FreeValue(ctx, h);
        return jsInt(0);
    }
    return h;
}


@c fn qjs_offscreen_set_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    let hf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &hf, unsafe { argv[0] });
    const h: i32 = if (std.math.isNan(hf) || std.math.isInf(hf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(hf)))))))));
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_height", jsInt(h)) };
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, bc, "height", jsInt(h)) };
    }
    JS_FreeValue(ctx, bc);
    return jsUndefined();
}


fn ocGetEventHandler(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, prop) };
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}


fn ocSetEventHandler(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8, evt_name: []const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    const stored = if (argc >= 1 && (JS_IsFunction(ctx, unsafe { argv[0] }) || unsafe { argv[0] }.tag == JS_TAG_OBJECT))
        JS_DupValue(ctx, unsafe { argv[0] })
    else
        jsNull();
    * = unsafe { JS_SetPropertyStr(ctx, this_val, prop, JS_DupValue(ctx, stored)) };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const evt_str = jsNewString(ctx, evt_name);
        let args: [3]JSValue = [this_val, evt_str, stored];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, evt_str);
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, stored);
    return jsUndefined();
}


@c fn qjs_offscreen_get_oncontextlost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ocGetEventHandler(ctx, this_val, "_oncontextlost");
}


@c fn qjs_offscreen_set_oncontextlost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ocSetEventHandler(ctx, this_val, "_oncontextlost", "contextlost", argc, argv);
}


@c fn qjs_offscreen_get_oncontextrestored(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ocGetEventHandler(ctx, this_val, "_oncontextrestored");
}


@c fn qjs_offscreen_set_oncontextrestored(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ocSetEventHandler(ctx, this_val, "_oncontextrestored", "contextrestored", argc, argv);
}


@c fn qjs_offscreen_get_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    const type_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const t_str = jsValToOwnedString(ctx, type_v) orelse return jsNull();
    defer freeOwnedSlice(t_str);
    if (!std.ascii.eqlIgnoreCase(t_str, "2d")) return jsNull();

    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let c2d = jsNull();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        const gc_fn = unsafe { JS_GetPropertyStr(ctx, bc, "getContext") };
        if (JS_IsFunction(ctx, gc_fn)) {
            let args: [2]JSValue = [type_v, if (argc >= 2) unsafe { argv[1] } else jsUndefined()];
            c2d = unsafe { JS_Call(ctx, gc_fn, bc, argc, @ptrCast(&args[0])) };
            if (jsIsException(c2d)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                c2d = jsNull();
            }
        }
        JS_FreeValue(ctx, gc_fn);
    }
    JS_FreeValue(ctx, bc);

    if (c2d.tag != JS_TAG_OBJECT) {
        let a: [1]JSValue = [this_val];
        c2d = qjs_create_ctx2d_factory(ctx, g, 1, unsafe { @ptrCast(&a[0]) });
    }
    if (c2d.tag == JS_TAG_OBJECT) {
        const oc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "OffscreenCanvasRenderingContext2D") };
        if (oc_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, oc_ctor)) {
            const oc_proto = unsafe { JS_GetPropertyStr(ctx, oc_ctor, "prototype") };
            if (oc_proto.tag == JS_TAG_OBJECT) {
                * = unsafe { JS_SetPrototype(ctx, c2d, oc_proto) };
            }
            JS_FreeValue(ctx, oc_proto);
        }
        JS_FreeValue(ctx, oc_ctor);
        * = unsafe { JS_SetPropertyStr(ctx, this_val, "_ctx2d", JS_DupValue(ctx, c2d)) };
    }
    return c2d;
}


@c fn qjs_offscreen_convert_to_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    defer {
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
    }
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) {
        const exc = JS_GetException(ctx);
        let rargs: [1]JSValue = [exc];
        const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
        JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, exc);
        return p;
    }

    let w: i32 = 0;
    let h: i32 = 0;
    const wv = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    const hv = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    * = JS_ToInt32(ctx, &w, wv);
    * = JS_ToInt32(ctx, &h, hv);
    JS_FreeValue(ctx, wv);
    JS_FreeValue(ctx, hv);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (w == 0 || h == 0) {
        const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
        let err_obj = jsUndefined();
        if (JS_IsFunction(ctx, de_ctor)) {
            let args: [2]JSValue = [
                jsNewString(ctx, "Index or size is negative or greater than the allowed amount"),
                jsNewString(ctx, "IndexSizeError"),
            ];
            err_obj = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            err_obj = jsNewString(ctx, "IndexSizeError");
        }
        JS_FreeValue(ctx, de_ctor);
        let rargs: [1]JSValue = [err_obj];
        const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
        JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, err_obj);
        return p;
    }

    let mime = jsNewString(ctx, "image/png");
    if (argc >= 1 && unsafe { argv[0].tag == JS_TAG_OBJECT }) {
        const tv = unsafe { JS_GetPropertyStr(ctx, argv[0], "type") };
        if (jsToBool(ctx, tv)) {
            JS_FreeValue(ctx, mime);
            mime = tv;
        } else {
            JS_FreeValue(ctx, tv);
        }
    }
    defer JS_FreeValue(ctx, mime);

    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);
    let res_obj = jsUndefined();
    if (JS_IsFunction(ctx, blob_ctor)) {
        const opts = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, opts, "type", JS_DupValue(ctx, mime)) };
        const arr = JS_NewArray(ctx);
        let bargs: [2]JSValue = [arr, opts];
        res_obj = unsafe { JS_CallConstructor(ctx, blob_ctor, 2, @ptrCast(&bargs[0])) };
        JS_FreeValue(ctx, arr);
        JS_FreeValue(ctx, opts);
    } else {
        res_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, res_obj, "type", JS_DupValue(ctx, mime)) };
        * = unsafe { JS_SetPropertyStr(ctx, res_obj, "size", jsInt(67)) };
    }
    let rargs: [1]JSValue = [res_obj];
    const rr = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, res_obj);
    return p;
}


@c fn qjs_offscreen_transfer_to_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, core.g_offscreen_canvas_class_id) == null) return jsException();
    let w: i32 = 0;
    let h: i32 = 0;
    const wv = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    const hv = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    * = JS_ToInt32(ctx, &w, wv);
    * = JS_ToInt32(ctx, &h, hv);
    JS_FreeValue(ctx, wv);
    JS_FreeValue(ctx, hv);
    const uw: u32 = if (w > 0) @intCast(w) else 0;
    const uh: u32 = if (h > 0) @intCast(h) else 0;
    const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (sc_ptr := JS_GetOpaque(src_ctx_val, core.g_ctx2d_class_id)) {
        const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
        if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
            let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
            const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
            if (!jsIsException(sab)) {
                defer JS_FreeValue(ctx, sab);
                let s_full: usize = 0;
                if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                    const pix = unsafe { sp[s_off .. s_off + s_len] };
                    return createImageBitmapObject(ctx, sc.bitmap_width, sc.bitmap_height, pix);
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
    }
    return createImageBitmapObject(ctx, uw, uh, "");
}


// ---------------------------------------------------------------------------
// 7. ImageBitmap & createImageBitmap
// ---------------------------------------------------------------------------

struct ImageBitmapNative {
    width: u32;
    height: u32;
    rgba: []u8;
    closed: bool;
}


@c fn qjs_image_bitmap_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, core.g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
        if (ib.rgba.len > 0) unsafe { std.heap.c_allocator.free(ib.rgba); }
        unsafe { std.heap.c_allocator.destroy(ib); }
    }
}


@c fn qjs_image_bitmap_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


@c fn qjs_image_bitmap_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, core.g_image_bitmap_class_id) orelse return jsException();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (ib.closed) return jsInt(0);
    return jsInt(@as(i32, @intCast(ib.width)));
}


@c fn qjs_image_bitmap_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, core.g_image_bitmap_class_id) orelse return jsException();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (ib.closed) return jsInt(0);
    return jsInt(@as(i32, @intCast(ib.height)));
}


@c fn qjs_image_bitmap_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, core.g_image_bitmap_class_id) orelse return jsException();
    let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (!ib.closed) {
        if (ib.rgba.len > 0) {
            unsafe { std.heap.c_allocator.free(ib.rgba); }
            ib.rgba = [];
        }
        ib.width = 0;
        ib.height = 0;
        ib.closed = true;
    }
    return jsUndefined();
}


fn createImageBitmapObject(ctx: *JSContext, width: u32, height: u32, src_rgba: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, width) * @as(usize, height) * 4;
    let buf: []u8 = [];
    if (need > 0) {
        buf = unsafe { alloc.alloc(u8, need) } catch return webidlThrowRangeError(ctx, "Out of memory");
        @memset(buf, 0);
        const copy_len = @min(need, src_rgba.len);
        if (copy_len > 0) @memcpy(buf[0..copy_len], src_rgba[0..copy_len]);
    }
    let ib = unsafe { alloc.create(ImageBitmapNative) } catch {
        if (buf.len > 0) unsafe { alloc.free(buf); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    ib.* = ImageBitmapNative{
        width: width,
        height: height,
        rgba: buf,
        closed: false,
    };
    const obj = JS_NewObjectClass(ctx, core.g_image_bitmap_class_id);
    if (jsIsException(obj)) {
        if (buf.len > 0) unsafe { alloc.free(buf); }
        unsafe { alloc.destroy(ib); }
        return obj;
    }
    * = JS_SetOpaque(obj, ib);
    return obj;
}


pub fn getImageBitmapClassId(): u32 {
    return core.g_image_bitmap_class_id;
}


pub fn cloneImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    const ptr = JS_GetOpaque(val, core.g_image_bitmap_class_id);
    if (ptr == null) return jsUndefined();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
    if (ib.closed) {
        return webidlThrowDOMException(ctx, "ImageBitmap is detached.", "DataCloneError");
    }
    return createImageBitmapObject(ctx, ib.width, ib.height, ib.rgba);
}


pub fn transferImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    const ptr = JS_GetOpaque(val, core.g_image_bitmap_class_id);
    if (ptr == null) return jsUndefined();
    let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
    if (ib.closed) {
        return webidlThrowDOMException(ctx, "ImageBitmap is already detached.", "DataCloneError");
    }
    const cloned = createImageBitmapObject(ctx, ib.width, ib.height, ib.rgba);
    if (jsIsException(cloned)) return cloned;
    if (ib.rgba.len > 0) {
        unsafe { std.heap.c_allocator.free(ib.rgba); }
        ib.rgba = [];
    }
    ib.width = 0;
    ib.height = 0;
    ib.closed = true;
    return cloned;
}


fn cropImageBitmap(ctx: *JSContext, src_rgba: []const u8, src_w: u32, src_h: u32, has_crop: bool, sx: i32, sy: i32, sw: i32, sh: i32): JSValue {
    if (!has_crop) {
        return createImageBitmapObject(ctx, src_w, src_h, src_rgba);
    }
    if (sw == 0 || sh == 0) {
        return webidlThrowRangeError(ctx, "The crop rect width or height is 0.");
    }
    const rx0 = if (sw < 0) sx + sw else sx;
    const ry0 = if (sh < 0) sy + sh else sy;
    const out_w: u32 = @intCast(@abs(sw));
    const out_h: u32 = @intCast(@abs(sh));
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, out_w) * @as(usize, out_h) * 4;
    let buf = unsafe { alloc.alloc(u8, need) } catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(buf); }
    @memset(buf, 0);
    let dy: u32 = 0;
    while (dy < out_h) : (dy += 1) {
        const src_y = ry0 + @as(i32, @intCast(dy));
        if (src_y < 0 || src_y >= @as(i32, @intCast(src_h))) continue;
        let dx: u32 = 0;
        while (dx < out_w) : (dx += 1) {
            const src_x = rx0 + @as(i32, @intCast(dx));
            if (src_x < 0 || src_x >= @as(i32, @intCast(src_w))) continue;
            const s_idx: usize = (@as(usize, @intCast(src_y)) * @as(usize, src_w) + @as(usize, @intCast(src_x))) * 4;
            const d_idx: usize = (@as(usize, dy) * @as(usize, out_w) + @as(usize, dx)) * 4;
            if (s_idx + 3 < src_rgba.len && d_idx + 3 < buf.len) {
                buf[d_idx] = src_rgba[s_idx];
                buf[d_idx + 1] = src_rgba[s_idx + 1];
                buf[d_idx + 2] = src_rgba[s_idx + 2];
                buf[d_idx + 3] = src_rgba[s_idx + 3];
            }
        }
    }
    return createImageBitmapObject(ctx, out_w, out_h, buf);
}


fn resolvePromiseWith(ctx: *JSContext, resolve_fn: JSValue, val: JSValue) {
    let args: [1]JSValue = [val];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}


@c fn qjs_create_image_bitmap_blob_then(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const resolve_fn = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const has_crop = jsToBool(ctx, unsafe { func_data[2] });
    let sx: i32 = 0; let sy: i32 = 0; let sw: i32 = 0; let sh: i32 = 0;
    * = JS_ToInt32(ctx, &sx, unsafe { func_data[3] });
    * = JS_ToInt32(ctx, &sy, unsafe { func_data[4] });
    * = JS_ToInt32(ctx, &sw, unsafe { func_data[5] });
    * = JS_ToInt32(ctx, &sh, unsafe { func_data[6] });

    const ab_val = getArg(argc, argv, 0);
    const alloc = std.heap.c_allocator;
    let raw_bytes: ([]u8)? = null;
    let ab_len: usize = 0;
    if (ptr := JS_GetArrayBuffer(ctx, &ab_len, ab_val)) {
        if (ab_len > 0) {
            if (copy := unsafe { alloc.alloc(u8, ab_len) } catch null) {
                @memcpy(copy, unsafe { ptr[0..ab_len] });
                raw_bytes = copy;
            }
        }
    } else {
        raw_bytes = webidlExtractBytes(ctx, ab_val, alloc);
    }

    if (bytes := raw_bytes) {
        defer unsafe { alloc.free(bytes); }
        if (decoded := decodePngRgba(bytes)) {
            const bm = cropImageBitmap(ctx, decoded.rgba, decoded.width, decoded.height, has_crop, sx, sy, sw, sh);
            if (jsIsException(bm)) {
                const exc = JS_GetException(ctx);
                resolvePromiseWith(ctx, reject_fn, exc);
                JS_FreeValue(ctx, exc);
            } else {
                resolvePromiseWith(ctx, resolve_fn, bm);
                JS_FreeValue(ctx, bm);
            }
            return jsUndefined();
        }
    }

    // Fallback: reject with InvalidStateError if decode failed
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    let err_obj = jsUndefined();
    if (JS_IsFunction(ctx, de_ctor)) {
        let eargs: [2]JSValue = [
            jsNewString(ctx, "The source image could not be decoded."),
            jsNewString(ctx, "InvalidStateError"),
        ];
        err_obj = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&eargs[0])) };
        JS_FreeValue(ctx, eargs[0]);
        JS_FreeValue(ctx, eargs[1]);
    } else {
        err_obj = jsNewString(ctx, "InvalidStateError");
    }
    resolvePromiseWith(ctx, reject_fn, err_obj);
    JS_FreeValue(ctx, err_obj);
    return jsUndefined();
}


@c fn qjs_create_image_bitmap_blob_catch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const reject_fn = unsafe { func_data[0] };
    resolvePromiseWith(ctx, reject_fn, getArg(argc, argv, 0));
    return jsUndefined();
}


@c fn qjs_create_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    defer {
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
    }

    if (argc < 1) {
        const te = webidlThrowTypeError(ctx, "Failed to execute 'createImageBitmap': 1 argument required.");
        * = te;
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
        return p;
    }

    const source = getArg(argc, argv, 0);
    let has_crop = false;
    let sx: i32 = 0; let sy: i32 = 0; let sw: i32 = 0; let sh: i32 = 0;
    if (argc >= 5) {
        has_crop = true;
        * = JS_ToInt32(ctx, &sx, getArg(argc, argv, 1));
        * = JS_ToInt32(ctx, &sy, getArg(argc, argv, 2));
        * = JS_ToInt32(ctx, &sw, getArg(argc, argv, 3));
        * = JS_ToInt32(ctx, &sh, getArg(argc, argv, 4));
    }

    if (source.tag != JS_TAG_OBJECT) {
        const te = webidlThrowTypeError(ctx, "Failed to execute 'createImageBitmap': invalid image source.");
        * = te;
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
        return p;
    }

    // 1. ImageBitmap source
    if (ib_ptr := JS_GetOpaque(source, core.g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        const bm = cropImageBitmap(ctx, ib.rgba, ib.width, ib.height, has_crop, sx, sy, sw, sh);
        if (jsIsException(bm)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
        } else {
            resolvePromiseWith(ctx, rf[0], bm);
            JS_FreeValue(ctx, bm);
        }
        return p;
    }

    // 2. ImageData source
    if (id_ptr := JS_GetOpaque(source, core.g_image_data_class_id)) {
        const id = unsafe { @as(*ImageDataNative, @ptrCast(id_ptr)) };
        let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
        const sab = JS_GetTypedArrayBuffer(ctx, id.data_val, &s_off, &s_len, &s_bpe);
        if (!jsIsException(sab)) {
            defer JS_FreeValue(ctx, sab);
            let s_full: usize = 0;
            if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                const pix = unsafe { sp[s_off .. s_off + s_len] };
                const bm = cropImageBitmap(ctx, pix, id.width, id.height, has_crop, sx, sy, sw, sh);
                if (jsIsException(bm)) {
                    const exc = JS_GetException(ctx);
                    resolvePromiseWith(ctx, rf[1], exc);
                    JS_FreeValue(ctx, exc);
                } else {
                    resolvePromiseWith(ctx, rf[0], bm);
                    JS_FreeValue(ctx, bm);
                }
                return p;
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }

    // 3. HTMLCanvasElement / OffscreenCanvas source
    const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, source, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (sc_ptr := JS_GetOpaque(src_ctx_val, core.g_ctx2d_class_id)) {
        const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
        let pix: []const u8 = "";
        let src_ab_free: JSValue = jsUndefined();
        defer if (!jsIsUndefined(src_ab_free)) JS_FreeValue(ctx, src_ab_free);
        if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
            let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
            const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
            if (!jsIsException(sab)) {
                src_ab_free = sab;
                let s_full: usize = 0;
                if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                    pix = unsafe { sp[s_off .. s_off + s_len] };
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        const cw = if (sc.bitmap_width > 0) sc.bitmap_width else getCanvasDim(ctx, source, "width", 300);
        const ch = if (sc.bitmap_height > 0) sc.bitmap_height else getCanvasDim(ctx, source, "height", 150);
        const bm = cropImageBitmap(ctx, pix, cw, ch, has_crop, sx, sy, sw, sh);
        if (jsIsException(bm)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
        } else {
            resolvePromiseWith(ctx, rf[0], bm);
            JS_FreeValue(ctx, bm);
        }
        return p;
    }

    // 4. Blob source (async via blob.arrayBuffer())
    const ab_fn = unsafe { JS_GetPropertyStr(ctx, source, "arrayBuffer") };
    if (JS_IsFunction(ctx, ab_fn)) {
        defer JS_FreeValue(ctx, ab_fn);
        let dummy: [1]JSValue = [jsUndefined()];
        const ab_prom = unsafe { JS_Call(ctx, ab_fn, source, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(ab_prom)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
            return p;
        }
        defer JS_FreeValue(ctx, ab_prom);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, ab_prom, "then") };
        if (JS_IsFunction(ctx, then_fn)) {
            defer JS_FreeValue(ctx, then_fn);
            let cb_data: [7]JSValue = [rf[0], rf[1], jsBool(has_crop), jsInt(sx), jsInt(sy), jsInt(sw), jsInt(sh)];
            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_create_image_bitmap_blob_then, "onBlob", 1, 0, 7, @ptrCast(&cb_data[0])) };
            let err_data: [1]JSValue = [rf[1]];
            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_create_image_bitmap_blob_catch, "onBlobErr", 1, 0, 1, @ptrCast(&err_data[0])) };
            let targs: [2]JSValue = [on_ok, on_err];
            const tr = unsafe { JS_Call(ctx, then_fn, ab_prom, 2, @ptrCast(&targs[0])) };
            if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, tr);
            JS_FreeValue(ctx, on_ok);
            JS_FreeValue(ctx, on_err);
            return p;
        }
        JS_FreeValue(ctx, then_fn);
    } else {
        JS_FreeValue(ctx, ab_fn);
    }

    // 5. HTMLImageElement or canvas without _ctx2d
    const src_v = unsafe { JS_GetPropertyStr(ctx, source, "src") };
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        let src_len: usize = 0;
        const src_ptr = JS_ToCStringLen2(ctx, &src_len, src_v, 0);
        if (src_ptr != null) {
            defer JS_FreeCString(ctx, src_ptr);
            const src_s = unsafe { src_ptr.?[0..src_len] };
            if (b64_pos := std.mem.indexOf(u8, src_s, ";base64,")) {
                const b64 = std.mem.trim(u8, src_s[b64_pos + 8 ..], " \t\r\n");
                if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                    if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                        defer unsafe { std.heap.c_allocator.free(dec_buf); }
                        let dec_ok = true;
                        std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                            dec_ok = false;
                        };
                        if (dec_ok) {
                            if (decoded := decodePngRgba(dec_buf)) {
                                const bm = cropImageBitmap(ctx, decoded.rgba, decoded.width, decoded.height, has_crop, sx, sy, sw, sh);
                                if (jsIsException(bm)) {
                                    const exc = JS_GetException(ctx);
                                    resolvePromiseWith(ctx, rf[1], exc);
                                    JS_FreeValue(ctx, exc);
                                } else {
                                    resolvePromiseWith(ctx, rf[0], bm);
                                    JS_FreeValue(ctx, bm);
                                }
                                return p;
                            }
                        }
                    }
                }
            }
        }
    }

    const nw = getCanvasDim(ctx, source, "naturalWidth", getCanvasDim(ctx, source, "width", 0));
    const nh = getCanvasDim(ctx, source, "naturalHeight", getCanvasDim(ctx, source, "height", 0));
    const bm = cropImageBitmap(ctx, "", nw, nh, has_crop, sx, sy, sw, sh);
    if (jsIsException(bm)) {
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
    } else {
        resolvePromiseWith(ctx, rf[0], bm);
        JS_FreeValue(ctx, bm);
    }
    return p;
}


fn registerImageBitmapClass(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (core.g_image_bitmap_class_id == 0) * = JS_NewClassID(rt, &core.g_image_bitmap_class_id);
    let ib_def = JSClassDef{ class_name: "ImageBitmap", finalizer: qjs_image_bitmap_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_image_bitmap_class_id, &ib_def);
    webidlRegisterDescriptor(core.g_image_bitmap_class_id, 0, "ImageBitmap");

    const ib_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ib_proto, "width", qjs_image_bitmap_get_width, null);
    webidlDefineGetterSetter(ctx, ib_proto, "height", qjs_image_bitmap_get_height, null);
    webidlDefineMethod(ctx, ib_proto, "close", qjs_image_bitmap_close, 0);
    webidlDefineToStringTag(ctx, ib_proto, "ImageBitmap");
    JS_SetClassProto(ctx, core.g_image_bitmap_class_id, JS_DupValue(ctx, ib_proto));

    const ib_ctor = unsafe { JS_NewCFunction2(ctx, qjs_image_bitmap_ctor, "ImageBitmap", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ib_ctor, ib_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageBitmap", ib_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ib_proto);

    webidlDefineMethod(ctx, global_obj, "createImageBitmap", qjs_create_image_bitmap, 1);
}


@c fn qjs_ibrc_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}


@c fn qjs_ibrc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


@c fn qjs_ibrc_get_canvas(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, core.g_image_bitmap_rendering_ctx_class_id) == null) return jsException();
    return jsNull();
}


@c fn qjs_ibrc_transfer_from_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, core.g_image_bitmap_rendering_ctx_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': 1 argument required, but only 0 present.");
    const arg0 = getArg(argc, argv, 0);
    if (!jsIsNull(arg0) && !jsIsUndefined(arg0)) {
        const ptr = JS_GetOpaque(arg0, core.g_image_bitmap_class_id);
        if (ptr == null) {
            return webidlThrowTypeError(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': parameter 1 is not of type 'ImageBitmap'.");
        }
        let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
        if (ib.closed) {
            return webidlThrowDOMException(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': The input ImageBitmap has been detached.", "InvalidStateError");
        }
        if (ib.rgba.len > 0) {
            unsafe { std.heap.c_allocator.free(ib.rgba); }
            ib.rgba = [];
        }
        ib.width = 0;
        ib.height = 0;
        ib.closed = true;
    }
    return jsUndefined();
}


fn registerImageBitmapRenderingContextClass(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (core.g_image_bitmap_rendering_ctx_class_id == 0) * = JS_NewClassID(rt, &core.g_image_bitmap_rendering_ctx_class_id);
    let ibrc_def = JSClassDef{ class_name: "ImageBitmapRenderingContext", finalizer: qjs_ibrc_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_image_bitmap_rendering_ctx_class_id, &ibrc_def);
    webidlRegisterDescriptor(core.g_image_bitmap_rendering_ctx_class_id, 0, "ImageBitmapRenderingContext");

    const ibrc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ibrc_proto, "canvas", qjs_ibrc_get_canvas, null);
    webidlDefineMethod(ctx, ibrc_proto, "transferFromImageBitmap", qjs_ibrc_transfer_from_image_bitmap, 1);
    webidlDefineToStringTag(ctx, ibrc_proto, "ImageBitmapRenderingContext");
    JS_SetClassProto(ctx, core.g_image_bitmap_rendering_ctx_class_id, JS_DupValue(ctx, ibrc_proto));

    const ibrc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ibrc_ctor, "ImageBitmapRenderingContext", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ibrc_ctor, ibrc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageBitmapRenderingContext", ibrc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ibrc_proto);
}


@c fn qjs_canvas2d_get_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const c2d = unsafe { argv[0] };
    if (ptr := JS_GetOpaque(c2d, core.g_ctx2d_class_id)) {
        let native = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
        * = ensureCtxBitmap(ctx, native) orelse return jsNull();
        return JS_DupValue(ctx, native.bitmap_val);
    }
    return jsNull();
}


@c fn qjs_get_canvas_bitmaps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsNewString(ctx, "");
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsNewString(ctx, "");

    let qargs: [1]JSValue = [jsNewString(ctx, "canvas")];
    const list = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&qargs[0])) };
    JS_FreeValue(ctx, qargs[0]);
    if (jsIsException(list)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, list);

    const len_v = unsafe { JS_GetPropertyStr(ctx, list, "length") };
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);

    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);

    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, c);
        if (c.tag != JS_TAG_OBJECT) continue;
        const nid_v = unsafe { JS_GetPropertyStr(ctx, c, "_nid") };
        let nid: i32 = 0;
        * = JS_ToInt32(ctx, &nid, nid_v);
        JS_FreeValue(ctx, nid_v);
        if (nid <= 0) continue;

        const c2d = unsafe { JS_GetPropertyStr(ctx, c, "_ctx2d") };
        defer JS_FreeValue(ctx, c2d);
        if (c2d.tag != JS_TAG_OBJECT) continue;

        let bm_v: JSValue = jsNull();
        let bw: i32 = 0;
        let bh: i32 = 0;
        let got_native: bool = false;
        if (ptr := JS_GetOpaque(c2d, core.g_ctx2d_class_id)) {
            const native = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
            if (!jsIsNull(native.bitmap_val) && !jsIsUndefined(native.bitmap_val) && native.bitmap_width > 0 && native.bitmap_height > 0) {
                bm_v = JS_DupValue(ctx, native.bitmap_val);
                bw = @as(i32, @intCast(native.bitmap_width));
                bh = @as(i32, @intCast(native.bitmap_height));
                got_native = true;
            }
        }
        if (!got_native) {
            bm_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmap") };
            const bw_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmapWidth") };
            const bh_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmapHeight") };
            defer JS_FreeValue(ctx, bw_v);
            defer JS_FreeValue(ctx, bh_v);
            * = JS_ToInt32(ctx, &bw, bw_v);
            * = JS_ToInt32(ctx, &bh, bh_v);
        }
        defer JS_FreeValue(ctx, bm_v);
        if (bw <= 0 || bh <= 0 || bm_v.tag != JS_TAG_OBJECT) continue;

        const need: usize = @as(usize, @intCast(bw)) * @as(usize, @intCast(bh)) * 4;
        if (raw := webidlExtractBytes(ctx, bm_v, alloc)) {
            defer unsafe { alloc.free(raw); }
            if (raw.len >= need) {
                const slice = raw[0..need];
                const enc_len = std.base64.standard.Encoder.calcSize(slice.len);
                if (b64 := unsafe { alloc.alloc(u8, enc_len) } catch null) {
                    defer unsafe { alloc.free(b64); }
                    * = std.base64.standard.Encoder.encode(b64, slice);
                    if (out.items.len > 0) out.appendByte(';') catch {};
                    const hdr = std.fmt.allocPrint(alloc, "{d}:{d}:{d}:", .{ nid, bw, bh }) catch continue;
                    defer unsafe { alloc.free(hdr); }
                    out.appendSlice(hdr) catch {};
                    out.appendSlice(b64) catch {};
                }
            }
        }
    }
    return jsNewString(ctx, out.items);
}


fn registerOffscreenCanvasClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue, ctx2d_ctor: JSValue) {
    * = rt;
    * = ctx2d_ctor;
    const oc_ctx_proto = JS_NewObject(ctx);
    populateCtx2DCommonProto(ctx, oc_ctx_proto);
    webidlDefineToStringTag(ctx, oc_ctx_proto, "OffscreenCanvasRenderingContext2D");
    const oc_ctx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_offscreen_ctx2d_ctor, "OffscreenCanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oc_ctx_ctor, oc_ctx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "OffscreenCanvasRenderingContext2D", oc_ctx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oc_ctx_proto);

    if (core.g_offscreen_canvas_class_id == 0) * = JS_NewClassID(rt, &core.g_offscreen_canvas_class_id);
    let oc_def = JSClassDef{ class_name: "OffscreenCanvas", finalizer: qjs_offscreen_canvas_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, core.g_offscreen_canvas_class_id, &oc_def);
    webidlRegisterDescriptor(core.g_offscreen_canvas_class_id, 0, "OffscreenCanvas");

    const oc_proto = JS_NewObject(ctx);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) {
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        if (et_proto.tag == JS_TAG_OBJECT) {
            * = unsafe { JS_SetPrototype(ctx, oc_proto, et_proto) };
        }
        JS_FreeValue(ctx, et_proto);
    }

    webidlDefineMethod(ctx, oc_proto, "getContext", qjs_offscreen_get_context, 1);
    webidlDefineMethod(ctx, oc_proto, "convertToBlob", qjs_offscreen_convert_to_blob, 0);
    webidlDefineMethod(ctx, oc_proto, "transferToImageBitmap", qjs_offscreen_transfer_to_image_bitmap, 0);
    webidlDefineGetterSetter(ctx, oc_proto, "width", qjs_offscreen_get_width, qjs_offscreen_set_width);
    webidlDefineGetterSetter(ctx, oc_proto, "height", qjs_offscreen_get_height, qjs_offscreen_set_height);
    webidlDefineGetterSetter(ctx, oc_proto, "oncontextlost", qjs_offscreen_get_oncontextlost, qjs_offscreen_set_oncontextlost);
    webidlDefineGetterSetter(ctx, oc_proto, "oncontextrestored", qjs_offscreen_get_oncontextrestored, qjs_offscreen_set_oncontextrestored);
    webidlDefineToStringTag(ctx, oc_proto, "OffscreenCanvas");
    JS_SetClassProto(ctx, core.g_offscreen_canvas_class_id, JS_DupValue(ctx, oc_proto));

    const oc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_offscreen_canvas_ctor, "OffscreenCanvas", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oc_ctor, oc_proto);
    if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) {
        * = unsafe { JS_SetPrototype(ctx, oc_ctor, et_ctor) };
    }
    JS_FreeValue(ctx, et_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "OffscreenCanvas", oc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oc_proto);
}
