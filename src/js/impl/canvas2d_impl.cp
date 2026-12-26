// src/js/impl/canvas2d_impl.cp
// Thin facade & @build_profile compile-time feature gate for Canvas 2D API.
// Submodules live under src/js/impl/canvas2d/.
// Under `--profile=lite`, the entire Canvas 2D subsystem is statically eliminated
// at compile time via `BuildProfile.ENABLE_CANVAS2D`.

import * as BuildProfile from "../../build_profile.cp";
import { JSRuntime, JSContext, JSValue, jsUndefined } from "../qjs_engine.cp";
import * as C2dCore from "./canvas2d/c2d_core_helpers.cp";
import * as C2dMediaReg from "./canvas2d/c2d_ctx_media_reg.cp";

pub fn registerCanvas2dHelpers(ctx: *JSContext, global_obj: JSValue) {
    if (comptime BuildProfile.ENABLE_CANVAS2D) {
        C2dCore.registerCanvas2dHelpers(ctx, global_obj);
    } else {
        * = ctx;
        * = global_obj;
    }
}

pub fn registerCanvas2DClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (comptime BuildProfile.ENABLE_CANVAS2D) {
        C2dMediaReg.registerCanvas2DClasses(ctx, rt, global_obj);
    } else {
        * = ctx;
        * = rt;
        * = global_obj;
    }
}

pub fn getImageBitmapClassId(): u32 {
    if (comptime BuildProfile.ENABLE_CANVAS2D) {
        return C2dMediaReg.getImageBitmapClassId();
    } else {
        return 0;
    }
}

pub fn cloneImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    if (comptime BuildProfile.ENABLE_CANVAS2D) {
        return C2dMediaReg.cloneImageBitmapJS(ctx, val);
    } else {
        * = ctx;
        * = val;
        return jsUndefined();
    }
}

pub fn transferImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    if (comptime BuildProfile.ENABLE_CANVAS2D) {
        return C2dMediaReg.transferImageBitmapJS(ctx, val);
    } else {
        * = ctx;
        * = val;
        return jsUndefined();
    }
}
