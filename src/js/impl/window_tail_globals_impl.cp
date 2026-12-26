// src/js/impl/window_tail_globals_impl.cp
// Thin facade & @build_profile compile-time feature gate for window tail globals.
// Submodules live under src/js/impl/wtg/.

import * as BuildProfile from "../../build_profile.cp";
import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_SetPropertyStr,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_FreeValue,
    jsUndefined,
} from "../qjs_engine.cp";

import * as WtgConsoleIntlNotif from "./wtg/wtg_console_intl_notif.cp";
import * as WtgCachePopup from "./wtg/wtg_cache_popup.cp";
import * as WtgGlobalChecks from "./wtg/wtg_global_checks.cp";
import * as WtgCssomView from "./wtg/wtg_cssom_view.cp";
import * as WtgTestDriverB from "./wtg/wtg_test_driver_b.cp";
import * as WtgWasmModule from "./wtg/wtg_wasm_module.cp";
import * as WtgWasmRuntime from "./wtg/wtg_wasm_runtime.cp";

pub fn wasmModuleCloneId(ctx: *JSContext, val: JSValue): u32 {
    comptime if (BuildProfile.ENABLE_WASM) {
        return WtgWasmModule.wasmModuleCloneId(ctx, val);
    } else {
        * = ctx;
        * = val;
        return 0;
    }
}

pub fn wasmModuleFromCloneId(ctx: *JSContext, id: u32): JSValue {
    comptime if (BuildProfile.ENABLE_WASM) {
        return WtgWasmModule.wasmModuleFromCloneId(ctx, id);
    } else {
        * = ctx;
        * = id;
        return jsUndefined();
    }
}

pub fn installWebAssemblyFallback(ctx: *JSContext, global: JSValue) {
    comptime if (BuildProfile.ENABLE_WASM) {
        WtgWasmRuntime.installWebAssemblyFallback(ctx, global);
    } else {
        * = ctx;
        * = global;
    }
}

@c fn installWindowTailGlobalsFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    WtgConsoleIntlNotif.installIntlFallback(ctx, global);
    WtgConsoleIntlNotif.installNotification(ctx, global);
    WtgConsoleIntlNotif.installConsoleMethods(ctx, global);
    WtgCachePopup.installCacheAndStorage(ctx, global);
    WtgCachePopup.installWindowOpen(ctx, global);
    comptime if (BuildProfile.ENABLE_WASM) {
        WtgWasmRuntime.installWebAssemblyFallback(ctx, global);
    }
    WtgGlobalChecks.installGlobalReceiverChecks(ctx, global);
    comptime if (BuildProfile.ENABLE_TEST_DRIVER) {
        WtgTestDriverB.installTestDriverInternal(ctx, global);
    }
    WtgGlobalChecks.installSharedArrayBufferFallback(ctx, global);
    comptime if (BuildProfile.ENABLE_WASM) {
        WtgWasmRuntime.installWasmMemoryFallbacks(ctx, global);
    }
    WtgCssomView.installCssomViewFixes(ctx, global);
    WtgCssomView.installDocumentEventAndEditFixes(ctx, global);
    WtgCssomView.installEventHandlerAndMessagingFixes(ctx, global);
    WtgCssomView.installLegacyPlatformObjectFixes(ctx, global);

    return jsUndefined();
}

pub fn registerWindowTailGlobals(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installWindowTailGlobalsFn, "__capsurf_install_window_tail_globals", 0, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_install_window_tail_globals", fn_val); }
}
