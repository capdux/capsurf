// src/js/impl/wtg/wtg_wasm_instance.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_TAG_INT,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JSClassDef,
    JSGCObjectHeader,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObjectClass,
    JS_SetOpaque,
    JS_GetOpaque,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunctionData2,
    JS_SetPrototype,
    JS_Call,
    JS_ToInt32,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_IsFunction,
    JS_GetArrayBuffer,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlThrowTypeError, webidlThrowRangeError } from "../../webidl_runtime.cp";
import { ManagedVec } from "cap:col";
import {
    WASM_KIND_FUNC,
    WASM_KIND_TABLE,
    WASM_KIND_MEMORY,
    WASM_KIND_GLOBAL,
    WASM_EXTERN_FUNC,
    WASM_EXTERN_GLOBAL,
    WASM_EXTERN_TABLE,
    WASM_EXTERN_MEMORY,
    WASM_VALKIND_I32,
    WASM_VALKIND_I64,
    WASM_VALKIND_F32,
    WASM_VALKIND_F64,
    WASM_VALKIND_V128,
    WASM_VALKIND_EXTERNREF,
    WASM_VALKIND_FUNCREF,
    WASM_VALKIND_ANYREF,
    WASM_VALKIND_I31REF,
    WASMMemory,
    WASMTableType,
    WASMFuncType,
    WASMGlobalType,
    WasmLimitsT,
    WasmValT,
    WasmExportT,
    WasmImportT,
    WasmGlobalInstT,
    WasmTableInstT,
    WasmValtypeT,
    WasmExternT,
    WasmTrapT,
    WasmValtypeVecT,
    WasmExternVecT,
    WasmValVecT,
    WasmModuleHandle,
    WasmInstanceHandle,
    DEFAULT_WASM_STACK_SIZE,
    DEFAULT_WASM_HEAP_SIZE,
    wasmRtStore,
    wasmRtClassicStore,
    wasmRtGetImportCount,
    wasmRtGetImportType,
    wasmRtGetExportCount,
    wasmRtGetExportType,
    wasmRtFuncTypeGetParamCount,
    wasmRtFuncTypeGetParamValkind,
    wasmRtFuncTypeGetResultCount,
    wasmRtFuncTypeGetResultValkind,
    wasmRtGlobalTypeGetValkind,
    wasmRtGlobalTypeGetMutable,
    wasmRtMemoryTypeGetShared,
    wasmRtMemoryTypeGetInitPageCount,
    wasmRtMemoryTypeGetMaxPageCount,
    wasmRtTableTypeGetInitSize,
    wasmRtTableTypeGetMaxSize,
    wasmRtGetExportGlobalInst,
    wasmRtGetExportTableInst,
    wasmRtValtypeNew,
    wasmRtValtypeDelete,
    wasmRtValtypeVecNewUninitialized,
    wasmRtValtypeVecDelete,
    wasmRtFunctypeNew,
    wasmRtFunctypeDelete,
    wasmRtGlobaltypeNew,
    wasmRtGlobaltypeDelete,
    wasmRtGlobalNew,
    wasmRtGlobalAsExtern,
    wasmRtGlobalCopy,
    wasmRtGlobalDelete,
    wasmRtMemorytypeNew,
    wasmRtMemorytypeDelete,
    wasmRtMemoryNew,
    wasmRtMemoryAsExtern,
    wasmRtTabletypeNew,
    wasmRtTabletypeDelete,
    wasmRtTableNew,
    wasmRtTableAsExtern,
    wasmRtFuncNewWithEnv,
    wasmRtFuncAsExtern,
    wasmRtExternNewEmpty,
    wasmRtExternCopy,
    wasmRtExternDelete,
    wasmRtExternVecNewUninitialized,
    wasmRtExternVecDelete,
    wasmRtInstanceExports,
    wasmValI32,
    wasmValI64,
    wasmValRef,
    wasmLoadModule,
    wasmRtClassicLoad,
    wasmFindExportIndex,
    wasmFindExportFuncIndex,
    wasmFindExportLimits,
    wasmGetFuncSigKindsByIndex,
    wasmGetFuncRefSpecByIndex,
    wasmParseBinaryImports,
    wasmParseBinaryExports,
    wasmRewriteV128ImportModule,
    wasmHasI31GlobalInitExpr,
    wasmRewriteI31GlobalInitExprs,
    wasmInstantiateModule,
    wasmInstantiateModuleWithImports,
    wasmCreateTrap,
    wasmReadGlobalValue,
    wasmWriteGlobalValue,
    wasmInitGlobalValue,
    wasm_runtime_get_import_type,
    wasm_func_type_get_param_count,
    wasm_func_type_get_param_valkind,
    wasm_func_type_get_result_count,
    wasm_func_type_get_result_valkind,
} from "../../wasm_rt.cp";
import * as wasm_core from "./wtg_wasm_core.cp";
import {
    JS_GetClassProto,
    JS_GetOpaque2,
    JS_GetRuntime,
    JS_IsInstanceOf,
    JS_NewAtomLen,
    JS_NewObjectProto,
    JS_PreventExtensions,
    JS_ValueToAtom,
    wtgClearExc,
    wtgDupeZ,
    wtgGetArg,
    wtgIsBigInt,
    wtgIsNumber,
    wtgIsObj,
    wtgToSlice,
} from "./wtg_common.cp";
import {
    WASM_GLOBAL_KIND_EXTERNREF,
    WASM_GLOBAL_KIND_FUNCREF,
    WASM_GLOBAL_KIND_V128,
    WASM_MAX_PAGES,
    WasmFuncTypeOut,
    WasmGlobalBinding,
    WasmGlobalObjData,
    WasmGlobalRefInfo,
    WasmImportFuncEnv,
    WasmInstObjData,
    WasmMemoryData,
    WasmModObjData,
    WasmPendingMutGlobal,
    WasmPendingRefGlobal,
    WasmTableObjData,
    WasmTagObjData,
    WasmTagRecOut,
    wasm_global_copy,
    wasm_global_delete,
    wtgFreeWasmImportEnv,
    wtgJsToWasmVal,
    wtgWasmAsciiToValKind,
    wtgWasmCheckImportFuncRecEq,
    wtgWasmCopyErr,
    wtgWasmCreateBackingMemoryClassic,
    wtgWasmErrBufSlice,
    wtgWasmFindForwardedImportIndex,
    wtgWasmFindForwardedJsStringBuiltin,
    wtgWasmFindFuncTypeInTs,
    wtgWasmIsExportedFunc,
    wtgWasmIsRuntimeTrapMsg,
    wtgWasmIsStackOverflowMsg,
    wtgWasmMemCurPages,
    wtgWasmModRelease,
    wtgWasmRefTypeIsSubtype,
    wtgWasmResolveGlobalKindFromBytecode,
    wtgWasmResolveGlobalRefInfo,
    wtgWasmResolveTableIsI31,
    wtgWasmResolveTagParamsFromBytecode,
    wtgWasmThrowLinkError,
    wtgWasmThrowNamedError,
    wtgWasmThrowRuntimeError,
    wtgWasmValKindToAscii,
    wtgWasmValToJs,
    wtgWasmValidateRefSpec,
} from "./wtg_wasm_core.cp";
import {
    wtgEnsureWasmGlobalClass,
    wtgEnsureWasmTableClass,
    wtgEnsureWasmTagClass,
    wtgToEnforceRangeU32,
    wtgWasmForwardedImportCall,
    wtgWasmJsStringBuiltinCall,
    wtgWasmThrowUncaughtException,
    wtgWasmWrapMemory,
} from "./wtg_wasm_module.cp";

@c fn wtgWasmInstFinalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_inst_class_id)) {
        let data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr)) };
        data.handle.destroy();
        if (data.rewritten_mod.isValid()) {
            data.rewritten_mod.unload(std.heap.c_allocator);
        }
        for (env of data.import_envs) {
            wtgFreeWasmImportEnv(rt, env);
        }
        if (data.import_envs.len > 0) {
            unsafe { std.heap.c_allocator.free(data.import_envs); }
        }
        JS_FreeValueRT(rt, data.exports_obj);
        JS_FreeValueRT(rt, data.mod_val);
        if (md := data.mod_data) {
            wtgWasmModRelease(md);
            data.mod_data = null;
        }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmInstGcMark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_inst_class_id)) {
        const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.mod_val, mark_func);
        JS_MarkValue(rt, data.exports_obj, mark_func);
        for (env of data.import_envs) {
            JS_MarkValue(rt, env.js_fn, mark_func);
            JS_MarkValue(rt, env.target_inst_val, mark_func);
        }
    }
}

pub @c fn wtgWasmInstGetExports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.exports_obj);
}

@c fn wtgWasmExportFuncCall(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const inst_val = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const p_kinds_val = unsafe { func_data[2] };
    const r_kinds_val = unsafe { func_data[3] };
    const ref_spec_val = unsafe { func_data[4] };

    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    const func_inst = data.handle.lookupFunction(name_c);
    if (func_inst == null) {
        return wtgWasmThrowRuntimeError(ctx, "Exported Wasm function not found");
    }

    const p_kinds = wtgToSlice(ctx, alloc, p_kinds_val);
    defer unsafe { alloc.free(p_kinds); }
    const r_kinds = wtgToSlice(ctx, alloc, r_kinds_val);
    defer unsafe { alloc.free(r_kinds); }
    const ref_spec = if (!jsIsUndefined(ref_spec_val)) wtgToSlice(ctx, alloc, ref_spec_val) else "";
    defer if (ref_spec.len > 0) unsafe { alloc.free(ref_spec); }

    const param_count: usize = p_kinds.len;
    const result_count: usize = r_kinds.len;

    let stack_args: [16]WasmValT = undefined;
    let stack_res: [8]WasmValT = undefined;
    let heap_args: []WasmValT = [];
    let heap_res: []WasmValT = [];
    defer {
        if (heap_args.len > 0) unsafe { alloc.free(heap_args); }
        if (heap_res.len > 0) unsafe { alloc.free(heap_res); }
    }

    let args_slice: []WasmValT = if (param_count <= 16) stack_args[0..param_count] else blk: {
        heap_args = unsafe { alloc.alloc(WasmValT, param_count) } catch return webidlThrowRangeError(ctx, "Out of memory");
        break :blk heap_args;
    };
    let res_slice: []WasmValT = if (result_count <= 8) stack_res[0..result_count] else blk: {
        heap_res = unsafe { alloc.alloc(WasmValT, result_count) } catch return webidlThrowRangeError(ctx, "Out of memory");
        break :blk heap_res;
    };

    let i: usize = 0;
    let rs_pos: usize = 0;
    while (i < param_count) : (i += 1) {
        const arg_v = wtgGetArg(argc, argv, @as(i32, @intCast(i)));
        if (ref_spec.len > 0 && rs_pos <= ref_spec.len) {
            let rs_end = rs_pos;
            while (rs_end < ref_spec.len && ref_spec[rs_end] != ',') : (rs_end += 1) {}
            const tok = ref_spec[rs_pos..rs_end];
            rs_pos = if (rs_end < ref_spec.len) rs_end + 1 else ref_spec.len + 1;
            if (!wtgWasmValidateRefSpec(ctx, data, tok, arg_v)) return jsException();
        }
        const pk = wtgWasmAsciiToValKind(p_kinds[i]);
        const converted = wtgJsToWasmVal(ctx, data.handle.exec_env, pk, arg_v, data.handle.use_classic);
        if (converted == null) return jsException();
        args_slice[i] = converted.?;
    }
    let j: usize = 0;
    while (j < result_count) : (j += 1) {
        res_slice[j] = wasmValI32(0);
    }

    const args_ptr: [*]WasmValT! = if (param_count > 0) args_slice.ptr else unsafe { @ptrCast(&stack_args[0]) };
    const res_ptr: [*]WasmValT! = if (result_count > 0) res_slice.ptr else unsafe { @ptrCast(&stack_res[0]) };

    const ok = data.handle.call(
        func_inst,
        @as(u32, @intCast(result_count)),
        res_ptr,
        @as(u32, @intCast(param_count)),
        args_ptr,
    );
    if (!ok) {
        if (g_wasm_has_pending_js_exc) {
            data.handle.clearException();
            g_wasm_has_pending_js_exc = false;
            const exc = g_wasm_pending_js_exc_val;
            g_wasm_pending_js_exc_val = jsUndefined();
            return JS_Throw(ctx, exc);
        }
        const exc_opt = data.handle.getException();
        if (exc_p := exc_opt) {
            const msg = unsafe { std.mem.span(exc_p) };
            const msg_copy = unsafe { alloc.dupe(u8, msg) } catch "";
            defer if (msg_copy.len > 0) unsafe { alloc.free(msg_copy); }
            data.handle.clearException();
            const final_msg = if (msg_copy.len > 0) msg_copy else "Wasm runtime trap";
            if (std.mem.indexOf(u8, final_msg, "uncaught wasm exception") != null) {
                return wtgWasmThrowUncaughtException(ctx);
            }
            if (wtgWasmIsStackOverflowMsg(final_msg)) {
                return webidlThrowRangeError(ctx, final_msg);
            }
            return wtgWasmThrowRuntimeError(ctx, final_msg);
        }
        data.handle.clearException();
        return wtgWasmThrowRuntimeError(ctx, "Wasm runtime trap");
    }

    if (result_count == 0) return jsUndefined();
    if (result_count == 1) return wtgWasmValToJs(ctx, res_slice[0], wtgWasmAsciiToValKind(r_kinds[0]), data.handle.use_classic);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let k: usize = 0;
    while (k < result_count) : (k += 1) {
        const rv = wtgWasmValToJs(ctx, res_slice[k], wtgWasmAsciiToValKind(r_kinds[k]), data.handle.use_classic);
        if (jsIsException(rv)) {
            JS_FreeValue(ctx, arr);
            return rv;
        }
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(k)), rv);
    }
    return arr;
}

@c fn wtgWasmGlobalGetValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const inst_val = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    const inst_raw = data.handle.raw;
    if (inst_raw == null) return wtgWasmThrowRuntimeError(ctx, "Wasm instance destroyed");

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    let gi = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
    if (!wasmRtGetExportGlobalInst(inst_raw.?, name_c, &gi, data.handle.use_classic)) {
        return wtgWasmThrowRuntimeError(ctx, "Exported Wasm global not found");
    }
    if (wtgIsObj(this_val)) {
        const ht_val = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_global_heap_type") };
        if (ht_val.tag == JS_TAG_INT) {
            let ht_i: i32 = 0;
            if (JS_ToInt32(ctx, &ht_i, ht_val) == 0 && ht_i == -20) {
                gi.kind = WASM_VALKIND_I31REF;
            }
        }
        if (!jsIsException(ht_val)) JS_FreeValue(ctx, ht_val) else wtgClearExc(ctx);
    }
    if (gi.kind == WASM_VALKIND_V128) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: v128 globals cannot be converted to/from JS");
    }
    return wtgWasmValToJs(ctx, wasmReadGlobalValue(gi), gi.kind, data.handle.use_classic);
}

@c fn wtgWasmGlobalSetValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const inst_val = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    const inst_raw = data.handle.raw;
    if (inst_raw == null) return wtgWasmThrowRuntimeError(ctx, "Wasm instance destroyed");

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    let gi = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
    if (!wasmRtGetExportGlobalInst(inst_raw.?, name_c, &gi, data.handle.use_classic)) {
        return wtgWasmThrowRuntimeError(ctx, "Exported Wasm global not found");
    }
    if (wtgIsObj(this_val)) {
        const ht_val = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_global_heap_type") };
        if (ht_val.tag == JS_TAG_INT) {
            let ht_i: i32 = 0;
            if (JS_ToInt32(ctx, &ht_i, ht_val) == 0 && ht_i == -20) {
                gi.kind = WASM_VALKIND_I31REF;
            }
        }
        if (!jsIsException(ht_val)) JS_FreeValue(ctx, ht_val) else wtgClearExc(ctx);
    }
    if (gi.kind == WASM_VALKIND_V128) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: v128 globals cannot be converted to/from JS");
    }
    if (!gi.is_mutable) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: cannot set immutable global");
    }
    const wval = wtgJsToWasmVal(ctx, data.handle.exec_env, gi.kind, wtgGetArg(argc, argv, 0), data.handle.use_classic);
    if (wval == null) return jsException();
    * = wasmWriteGlobalValue(gi, wval.?);
    return jsUndefined();
}

pub @c fn wtgWasmSyncGlobalPair(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) return jsUndefined();
    const src_g = unsafe { argv[0] };
    const dst_inst_val = unsafe { argv[1] };
    const dst_name_val = unsafe { argv[2] };
    const state_ab = unsafe { argv[3] };
    const is_init_val = unsafe { argv[4] };
    if (!wtgIsObj(src_g) || !wtgIsObj(dst_inst_val) || !wtgIsObj(state_ab)) return jsUndefined();

    const src_inst_val = unsafe { JS_GetPropertyStr(ctx, src_g, "__cap_wasm_inst") };
    defer JS_FreeValue(ctx, src_inst_val);
    const src_name_val = unsafe { JS_GetPropertyStr(ctx, src_g, "__cap_wasm_name") };
    defer JS_FreeValue(ctx, src_name_val);
    if (!wtgIsObj(src_inst_val) || jsIsUndefined(src_name_val)) return jsUndefined();

    const src_ptr = JS_GetOpaque2(ctx, src_inst_val, wasm_core.g_wasm_inst_class_id);
    const dst_ptr = JS_GetOpaque2(ctx, dst_inst_val, wasm_core.g_wasm_inst_class_id);
    if (src_ptr == null || dst_ptr == null) return jsUndefined();
    const src_data = unsafe { @as(*WasmInstObjData, @ptrCast(src_ptr.?)) };
    const dst_data = unsafe { @as(*WasmInstObjData, @ptrCast(dst_ptr.?)) };
    if (src_data.handle.raw == null || dst_data.handle.raw == null) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const src_name_slice = wtgToSlice(ctx, alloc, src_name_val);
    defer unsafe { alloc.free(src_name_slice); }
    const src_name_z = wtgDupeZ(alloc, src_name_slice) catch return jsUndefined();
    defer unsafe { alloc.free(src_name_z); }

    const dst_name_slice = wtgToSlice(ctx, alloc, dst_name_val);
    defer unsafe { alloc.free(dst_name_slice); }
    const dst_name_z = wtgDupeZ(alloc, dst_name_slice) catch return jsUndefined();
    defer unsafe { alloc.free(dst_name_z); }

    let src_gi = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
    let dst_gi = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
    if (!wasmRtGetExportGlobalInst(src_data.handle.raw.?, unsafe { @ptrCast(src_name_z.ptr) }, &src_gi, src_data.handle.use_classic)) return jsUndefined();
    if (!wasmRtGetExportGlobalInst(dst_data.handle.raw.?, unsafe { @ptrCast(dst_name_z.ptr) }, &dst_gi, dst_data.handle.use_classic)) return jsUndefined();
    if (src_gi.global_data == null || dst_gi.global_data == null) return jsUndefined();
    if (src_gi.kind != dst_gi.kind) return jsUndefined();

    let sz: usize = 0;
    if (src_gi.kind == WASM_VALKIND_I32 || src_gi.kind == WASM_VALKIND_F32) {
        sz = 4;
    } else if (src_gi.kind == WASM_VALKIND_I64 || src_gi.kind == WASM_VALKIND_F64) {
        sz = 8;
    } else if (src_gi.kind == WASM_VALKIND_V128) {
        sz = 16;
    } else {
        return jsUndefined();
    }

    let ab_len: usize = 0;
    const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, state_ab);
    if (ab_ptr == null || ab_len < sz) return jsUndefined();

    const s_bytes = unsafe { @as([*]u8!, @ptrCast(src_gi.global_data.?))[0..sz] };
    const d_bytes = unsafe { @as([*]u8!, @ptrCast(dst_gi.global_data.?))[0..sz] };
    const l_bytes = unsafe { ab_ptr.?[0..sz] };

    const is_init = jsToBool(ctx, is_init_val);
    if (is_init) {
        @memcpy(d_bytes, s_bytes);
        @memcpy(l_bytes, s_bytes);
    } else if (!std.mem.eql(u8, s_bytes, l_bytes)) {
        @memcpy(d_bytes, s_bytes);
        @memcpy(l_bytes, s_bytes);
    } else if (!std.mem.eql(u8, d_bytes, l_bytes)) {
        @memcpy(s_bytes, d_bytes);
        @memcpy(l_bytes, d_bytes);
    }
    return jsUndefined();
}

@c fn wtgWasmTableGetLength(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    let inst_val = unsafe { func_data[0] };
    let name_val = unsafe { func_data[1] };
    let free_live_inst: bool = false;
    let free_live_name: bool = false;
    if (wtgIsObj(this_val)) {
        const live_inst = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_live_inst") };
        const live_name = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_live_name") };
        if (wtgIsObj(live_inst) && !jsIsUndefined(live_name) && !jsIsException(live_name)) {
            inst_val = live_inst;
            name_val = live_name;
            free_live_inst = true;
            free_live_name = true;
        } else {
            if (!jsIsException(live_inst)) JS_FreeValue(ctx, live_inst) else wtgClearExc(ctx);
            if (!jsIsException(live_name)) JS_FreeValue(ctx, live_name) else wtgClearExc(ctx);
        }
    }
    defer {
        if (free_live_inst) JS_FreeValue(ctx, inst_val);
        if (free_live_name) JS_FreeValue(ctx, name_val);
    }
    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    const inst_raw = data.handle.raw;
    if (inst_raw == null) return jsInt(0);

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    let ti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
    if (!wasmRtGetExportTableInst(inst_raw.?, name_c, &ti, data.handle.use_classic)) {
        return jsInt(0);
    }
    return jsFloat(@as(f64, @floatFromInt(ti.cur_size)));
}

@c fn wtgWasmTableGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const inst_val = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    const inst_raw = data.handle.raw;
    if (inst_raw == null) return jsNull();

    const idx_opt = wtgToEnforceRangeU32(ctx, wtgGetArg(argc, argv, 0));
    if (idx_opt == null) return jsException();
    const idx = idx_opt.?;

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    let ti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
    if (!wasmRtGetExportTableInst(inst_raw.?, name_c, &ti, data.handle.use_classic)) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.get(): table not found");
    }
    if (idx >= ti.cur_size) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.get(): index out of bounds");
    }
    let is_i31: bool = false;
    if (wtgIsObj(this_val)) {
        const ht_val = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_table_elem_ht") };
        if (ht_val.tag == JS_TAG_INT) {
            let ht_i: i32 = 0;
            if (JS_ToInt32(ctx, &ht_i, ht_val) == 0 && ht_i == -20) is_i31 = true;
        }
        if (!jsIsException(ht_val)) JS_FreeValue(ctx, ht_val) else wtgClearExc(ctx);
    }
    if (is_i31 && ti.elems != null) {
        const elems = unsafe { @as([*]const usize!, @ptrCast(ti.elems.?)) };
        const slot_u = unsafe { elems[idx] };
        return wtgWasmValToJs(ctx, wasmValRef(WASM_VALKIND_ANYREF, slot_u), WASM_VALKIND_I31REF, data.handle.use_classic);
    }
    return jsNull();
}

@c fn wtgWasmTableSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const inst_val = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const ptr = JS_GetOpaque2(ctx, inst_val, wasm_core.g_wasm_inst_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmInstObjData, @ptrCast(ptr.?)) };
    const inst_raw = data.handle.raw;
    if (inst_raw == null) return wtgWasmThrowRuntimeError(ctx, "Wasm instance destroyed");

    const idx_opt = wtgToEnforceRangeU32(ctx, wtgGetArg(argc, argv, 0));
    if (idx_opt == null) return jsException();
    const idx = idx_opt.?;

    const alloc = std.heap.c_allocator;
    const name_slice = wtgToSlice(ctx, alloc, name_val);
    defer unsafe { alloc.free(name_slice); }
    const name_z = wtgDupeZ(alloc, name_slice) catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(name_z); }
    const name_c: [*:0]const u8 = unsafe { @ptrCast(name_z.ptr) };

    let ti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
    if (!wasmRtGetExportTableInst(inst_raw.?, name_c, &ti, data.handle.use_classic)) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.set(): table not found");
    }
    if (idx >= ti.cur_size) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.set(): index out of bounds");
    }
    let is_i31: bool = false;
    if (wtgIsObj(this_val)) {
        const ht_val = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_table_elem_ht") };
        if (ht_val.tag == JS_TAG_INT) {
            let ht_i: i32 = 0;
            if (JS_ToInt32(ctx, &ht_i, ht_val) == 0 && ht_i == -20) is_i31 = true;
        }
        if (!jsIsException(ht_val)) JS_FreeValue(ctx, ht_val) else wtgClearExc(ctx);
    }
    if (is_i31) {
        const val = if (argc >= 2) wtgGetArg(argc, argv, 1) else jsNull();
        const wval_opt = wtgJsToWasmVal(ctx, data.handle.exec_env, WASM_VALKIND_I31REF, val, data.handle.use_classic);
        if (wval_opt == null) return jsException();
        if (ti.elems != null) {
            let elems = unsafe { @as([*]usize!, @ptrCast(ti.elems.?)) };
            const slot_u: usize = @as(usize, @intCast(@as(u64, @bitCast(wval_opt.?.of.i64_val))));
            unsafe { elems[idx] = slot_u; }
        }
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "WebAssembly.Table.set(): value must be a WebAssembly function or null");
}

let g_wasm_v128_ret_hi: i64 = 0;

@tls let g_wasm_mv_results: [64]WasmValT = undefined;

@tls let g_wasm_mv_count: u32 = 0;

@tls let g_wasm_mv_read_idx: u32 = 0;

@tls let g_wasm_has_pending_js_exc: bool = false;

@tls let g_wasm_pending_js_exc_val: JSValue = undefined;

fn wtgWasmSavePendingJsExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    if (g_wasm_has_pending_js_exc) {
        JS_FreeValue(ctx, g_wasm_pending_js_exc_val);
    }
    g_wasm_pending_js_exc_val = exc;
    g_wasm_has_pending_js_exc = true;
}

@c fn wtgWasmV128GetHiTrampoline(env_ptr: *!?, args_vec: *const WasmValVecT, results_vec: *WasmValVecT): (*WasmTrapT)? {
    * = env_ptr;
    * = args_vec;
    if (results_vec.data != null) {
        let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
        unsafe { dst[0] = wasmValI64(g_wasm_v128_ret_hi); }
        results_vec.num_elems = 1;
    }
    return null;
}

@c fn wtgWasmMvGetNextTrampoline(env_ptr: *!?, args_vec: *const WasmValVecT, results_vec: *WasmValVecT): (*WasmTrapT)? {
    * = env_ptr;
    * = args_vec;
    if (results_vec.data != null) {
        let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
        if (g_wasm_mv_read_idx < g_wasm_mv_count) {
            unsafe { dst[0] = g_wasm_mv_results[g_wasm_mv_read_idx]; }
            g_wasm_mv_read_idx += 1;
        } else {
            unsafe { dst[0] = wasmValI32(0); }
        }
        results_vec.num_elems = 1;
    }
    return null;
}

@c fn wtgWasmImportTrampoline(env_ptr: *!?, args_vec: *const WasmValVecT, results_vec: *WasmValVecT): (*WasmTrapT)? {
    if (env_ptr == null) return null;
    const env = unsafe { @as(*WasmImportFuncEnv, @ptrCast(env_ptr.?)) };
    const ctx = env.ctx;
    const p_count: u32 = @as(u32, @intCast(env.p_kinds.len));
    const r_count: u32 = @as(u32, @intCast(env.r_kinds.len));
    const is_mv_rewritten: bool = (r_count == 0 && env.orig_r_kinds.len > 1);
    const eff_r_count: u32 = if (is_mv_rewritten) @as(u32, @intCast(env.orig_r_kinds.len)) else r_count;
    const eff_r_kinds: []const u8 = if (is_mv_rewritten) env.orig_r_kinds else env.r_kinds;
    const alloc = std.heap.c_allocator;

    let arg_vals: []WasmValT = [];
    if (p_count > 0) {
        arg_vals = unsafe { alloc.alloc(WasmValT, p_count) } catch return null;
        if (args_vec.data != null) {
            const src = unsafe { @as([*]const WasmValT!, @ptrCast(args_vec.data.?)) };
            let i: u32 = 0;
            while (i < p_count) : (i += 1) {
                arg_vals[i] = unsafe { src[i] };
            }
        }
    }
    defer if (arg_vals.len > 0) unsafe { alloc.free(arg_vals); }

    let res_vals: []WasmValT = [];
    if (eff_r_count > 0) {
        res_vals = unsafe { alloc.alloc(WasmValT, eff_r_count) } catch return null;
        let ri: u32 = 0;
        while (ri < eff_r_count) : (ri += 1) {
            res_vals[ri] = WasmValT{
                kind: eff_r_kinds[ri],
                paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
                of: .{ i64_val: 0 },
            };
        }
    }
    defer if (res_vals.len > 0) unsafe { alloc.free(res_vals); }

    // Direct WAMR-to-WAMR call preserves exact bit patterns (including NaN payloads)
    if (wtgIsObj(env.target_inst_val) && env.target_func_name.len > 0) {
        const tptr = JS_GetOpaque(env.target_inst_val, wasm_core.g_wasm_inst_class_id);
        if (tptr != null) {
            let tdata = unsafe { @as(*WasmInstObjData, @ptrCast(tptr.?)) };
            const name_z = unsafe { @as([*:0]const u8, @ptrCast(env.target_func_name.ptr)) };
            const f_inst = tdata.handle.lookupFunction(name_z);
            if (f_inst != null) {
                if (env.has_v128) {
                    let raw_argv: [64]u32 = @splat(0);
                    let cell: u32 = 0;
                    let ai: usize = 0;
                    for (okind of env.orig_p_kinds) {
                        if (okind == WASM_VALKIND_V128) {
                            if (ai + 1 < arg_vals.len && cell + 4 <= 64) {
                                const lo64 = @as(u64, @bitCast(arg_vals[ai].of.i64_val));
                                const hi64 = @as(u64, @bitCast(arg_vals[ai + 1].of.i64_val));
                                raw_argv[cell] = @as(u32, @truncate(lo64));
                                raw_argv[cell + 1] = @as(u32, @truncate(lo64 >> 32));
                                raw_argv[cell + 2] = @as(u32, @truncate(hi64));
                                raw_argv[cell + 3] = @as(u32, @truncate(hi64 >> 32));
                                cell += 4;
                                ai += 2;
                            }
                        } else if (okind == WASM_VALKIND_I64 || okind == WASM_VALKIND_F64) {
                            if (ai < arg_vals.len && cell + 2 <= 64) {
                                const v64 = @as(u64, @bitCast(arg_vals[ai].of.i64_val));
                                raw_argv[cell] = @as(u32, @truncate(v64));
                                raw_argv[cell + 1] = @as(u32, @truncate(v64 >> 32));
                                cell += 2;
                                ai += 1;
                            }
                        } else {
                            if (ai < arg_vals.len && cell + 1 <= 64) {
                                const v64 = @as(u64, @bitCast(arg_vals[ai].of.i64_val));
                                raw_argv[cell] = @as(u32, @truncate(v64));
                                cell += 1;
                                ai += 1;
                            }
                        }
                    }
                    const ok = tdata.handle.callRaw(f_inst, cell, unsafe { @ptrCast(&raw_argv[0]) });
                    if (!ok) {
                        const exc_opt = tdata.handle.getException();
                        let trap_msg: []const u8 = "Wasm trap in imported function";
                        if (exc_p := exc_opt) {
                            trap_msg = unsafe { std.mem.span(exc_p) };
                        }
                        const trap = wasmCreateTrap(trap_msg);
                        tdata.handle.clearException();
                        return trap;
                    }
                    if (env.orig_r_kinds.len == 1 && results_vec.data != null) {
                        let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
                        const rk = env.orig_r_kinds[0];
                        if (rk == WASM_VALKIND_V128) {
                            const lo64: u64 = (@as(u64, raw_argv[1]) << 32) | @as(u64, raw_argv[0]);
                            const hi64: u64 = (@as(u64, raw_argv[3]) << 32) | @as(u64, raw_argv[2]);
                            g_wasm_v128_ret_hi = @as(i64, @bitCast(hi64));
                            unsafe { dst[0] = wasmValI64(@as(i64, @bitCast(lo64))); }
                            results_vec.num_elems = 1;
                        } else if (rk == WASM_VALKIND_I64 || rk == WASM_VALKIND_F64) {
                            const v64: u64 = (@as(u64, raw_argv[1]) << 32) | @as(u64, raw_argv[0]);
                            unsafe {
                                dst[0] = WasmValT{
                                    kind: rk,
                                    paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
                                    of: .{ i64_val: @as(i64, @bitCast(v64)) },
                                };
                            }
                            results_vec.num_elems = 1;
                        } else {
                            unsafe {
                                dst[0] = WasmValT{
                                    kind: rk,
                                    paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
                                    of: .{ i64_val: @as(i64, raw_argv[0]) },
                                };
                            }
                            results_vec.num_elems = 1;
                        }
                    }
                    return null;
                }
                let dummy_a: [1]WasmValT = [ wasmValI32(0) ];
                let dummy_r: [1]WasmValT = [ wasmValI32(0) ];
                const a_ptr: [*]WasmValT! = if (p_count > 0) arg_vals.ptr else unsafe { @ptrCast(&dummy_a[0]) };
                const r_ptr: [*]WasmValT! = if (eff_r_count > 0) res_vals.ptr else unsafe { @ptrCast(&dummy_r[0]) };
                const ok = tdata.handle.call(f_inst, eff_r_count, r_ptr, p_count, a_ptr);
                if (!ok) {
                    const exc_opt = tdata.handle.getException();
                    let trap_msg: []const u8 = "Wasm trap in imported function";
                    if (exc_p := exc_opt) {
                        trap_msg = unsafe { std.mem.span(exc_p) };
                    }
                    const trap = wasmCreateTrap(trap_msg);
                    tdata.handle.clearException();
                    return trap;
                }
                if (is_mv_rewritten) {
                    g_wasm_mv_count = eff_r_count;
                    g_wasm_mv_read_idx = 0;
                    let ri: u32 = 0;
                    while (ri < eff_r_count && ri < 64) : (ri += 1) {
                        g_wasm_mv_results[ri] = res_vals[ri];
                    }
                } else if (r_count > 0 && results_vec.data != null) {
                    let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
                    let ri: u32 = 0;
                    while (ri < r_count) : (ri += 1) {
                        unsafe { dst[ri] = res_vals[ri]; }
                    }
                    results_vec.num_elems = r_count;
                }
                return null;
            }
        }
    }

    // Fallback: call JS function
    if (env.is_suspending && wasm_core.g_wasm_jspi_depth == 0) {
        * = wtgWasmThrowNamedError(ctx, "SuspendError", "trying to suspend without WebAssembly.promising");
        wtgWasmSavePendingJsExc(ctx);
        return wasmCreateTrap("WebAssembly.SuspendError: trying to suspend without WebAssembly.promising");
    }
    let js_args: []JSValue = [];
    if (p_count > 0) {
        js_args = unsafe { alloc.alloc(JSValue, p_count) } catch return null;
        let pi: u32 = 0;
        while (pi < p_count) : (pi += 1) {
            js_args[pi] = wtgWasmValToJs(ctx, arg_vals[pi], env.p_kinds[pi], false);
        }
    }
    defer {
        for (av of js_args) JS_FreeValue(ctx, av);
        if (js_args.len > 0) unsafe { alloc.free(js_args); }
    }

    let dummy_js: [1]JSValue = [ jsUndefined() ];
    const js_argv: [*]JSValue! = if (p_count > 0) js_args.ptr else unsafe { @ptrCast(&dummy_js[0]) };
    const saved_jspi_depth = wasm_core.g_wasm_jspi_depth;
    wasm_core.g_wasm_jspi_depth = 0;
    defer {
        wasm_core.g_wasm_jspi_depth = saved_jspi_depth;
    }
    const js_res = unsafe { JS_Call(ctx, env.js_fn, jsUndefined(), @as(i32, @intCast(p_count)), js_argv) };
    if (jsIsException(js_res)) {
        wtgWasmSavePendingJsExc(ctx);
        return wasmCreateTrap("JS exception in imported function");
    }
    defer JS_FreeValue(ctx, js_res);

    if (eff_r_count > 0 && (is_mv_rewritten || results_vec.data != null)) {
        if (eff_r_count == 1) {
            let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
            const wv_opt = wtgJsToWasmVal(ctx, null, eff_r_kinds[0], js_res, false);
            if (wv := wv_opt) {
                unsafe { dst[0] = wv; }
                results_vec.num_elems = 1;
            } else {
                wtgWasmSavePendingJsExc(ctx);
                return wasmCreateTrap("Failed to convert JS return value");
            }
        } else {
            // Spec: iterate js_res via @@iterator, collect all values first, then convert each
            let collected = ManagedVec<JSValue>.init(alloc);
            defer {
                for (cv of collected.items) JS_FreeValue(ctx, cv);
                collected.deinit();
            }
            let iter_ok: bool = false;
            if (wtgIsObj(js_res)) {
                const global = JS_GetGlobalObject(ctx);
                const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
                const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
                JS_FreeValue(ctx, sym_ctor);
                JS_FreeValue(ctx, global);
                if (!jsIsUndefined(iter_sym) && !jsIsException(iter_sym)) {
                    const iter_atom = unsafe { JS_ValueToAtom(ctx, iter_sym) };
                    const iter_method = JS_GetProperty(ctx, js_res, iter_atom);
                    JS_FreeAtom(ctx, iter_atom);
                    if (!jsIsException(iter_method) && JS_IsFunction(ctx, iter_method)) {
                        let no_args: [1]JSValue = [jsUndefined()];
                        const iter_obj = unsafe { JS_Call(ctx, iter_method, js_res, 0, @ptrCast(&no_args[0])) };
                        JS_FreeValue(ctx, iter_method);
                        if (!jsIsException(iter_obj) && wtgIsObj(iter_obj)) {
                            const next_fn = unsafe { JS_GetPropertyStr(ctx, iter_obj, "next") };
                            if (!jsIsException(next_fn) && JS_IsFunction(ctx, next_fn)) {
                                iter_ok = true;
                                while (true) {
                                    const step = unsafe { JS_Call(ctx, next_fn, iter_obj, 0, @ptrCast(&no_args[0])) };
                                    if (jsIsException(step) || !wtgIsObj(step)) {
                                        if (!jsIsException(step)) JS_FreeValue(ctx, step) else wtgClearExc(ctx);
                                        iter_ok = false;
                                        break;
                                    }
                                    const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                                    if (jsIsException(done_v)) {
                                        wtgClearExc(ctx);
                                        JS_FreeValue(ctx, step);
                                        iter_ok = false;
                                        break;
                                    }
                                    const is_done = jsToBool(ctx, done_v);
                                    JS_FreeValue(ctx, done_v);
                                    if (is_done) {
                                        JS_FreeValue(ctx, step);
                                        break;
                                    }
                                    const val_v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                                    JS_FreeValue(ctx, step);
                                    if (jsIsException(val_v)) {
                                        wtgClearExc(ctx);
                                        iter_ok = false;
                                        break;
                                    }
                                    collected.push(val_v) catch {
                                        JS_FreeValue(ctx, val_v);
                                        iter_ok = false;
                                        break;
                                    };
                                }
                            } else {
                                if (!jsIsException(next_fn)) JS_FreeValue(ctx, next_fn) else wtgClearExc(ctx);
                            }
                            JS_FreeValue(ctx, next_fn);
                            JS_FreeValue(ctx, iter_obj);
                        } else {
                            if (!jsIsException(iter_obj)) JS_FreeValue(ctx, iter_obj) else wtgClearExc(ctx);
                        }
                    } else {
                        if (!jsIsException(iter_method)) JS_FreeValue(ctx, iter_method) else wtgClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, iter_sym);
            }
            if (!iter_ok || collected.items.len != @as(usize, eff_r_count)) {
                return wasmCreateTrap("Multi-value JS return is not iterable or has wrong length");
            }
            if (is_mv_rewritten) {
                g_wasm_mv_count = eff_r_count;
                g_wasm_mv_read_idx = 0;
                let ri: u32 = 0;
                while (ri < eff_r_count) : (ri += 1) {
                    const wv_opt = wtgJsToWasmVal(ctx, null, eff_r_kinds[ri], collected.items[ri], false);
                    if (wv := wv_opt) {
                        if (ri < 64) {
                            g_wasm_mv_results[ri] = wv;
                        }
                    } else {
                        wtgWasmSavePendingJsExc(ctx);
                        return wasmCreateTrap("Failed to convert multi-value JS return element");
                    }
                }
            } else {
                let dst = unsafe { @as([*]WasmValT!, @ptrCast(results_vec.data.?)) };
                let ri: u32 = 0;
                while (ri < eff_r_count) : (ri += 1) {
                    const wv_opt = wtgJsToWasmVal(ctx, null, eff_r_kinds[ri], collected.items[ri], false);
                    if (wv := wv_opt) {
                        unsafe { dst[ri] = wv; }
                    } else {
                        wtgWasmSavePendingJsExc(ctx);
                        return wasmCreateTrap("Failed to convert multi-value JS return element");
                    }
                }
                results_vec.num_elems = eff_r_count;
            }
        }
    }
    return null;
}

pub @c fn wtgWasmInstanceCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Instance: must be invoked with 'new'");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const mod_ctor = unsafe { JS_GetPropertyStr(ctx, wasm, "Module") };
    defer JS_FreeValue(ctx, mod_ctor);

    const mod = wtgGetArg(argc, argv, 0);
    if (!wtgIsObj(mod) || (JS_IsFunction(ctx, mod_ctor) && unsafe { JS_IsInstanceOf(ctx, mod, mod_ctor) } <= 0)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Instance: Argument 0 must be a WebAssembly.Module");
    }

    const mod_ptr = JS_GetOpaque2(ctx, mod, wasm_core.g_wasm_mod_class_id);
    if (mod_ptr == null) {
        return webidlThrowTypeError(ctx, "WebAssembly.Instance: Argument 0 must be a WebAssembly.Module");
    }
    let mod_data = unsafe { @as(*WasmModObjData, @ptrCast(mod_ptr.?)) };
    const alloc = std.heap.c_allocator;

    const mod_raw = mod_data.handle.raw;
    const mod_uc = mod_data.handle.use_classic;
    const imp_count: i32 = if (mod_raw != null) wasmRtGetImportCount(mod_raw.?, mod_uc) else 0;
    const import_obj = wtgGetArg(argc, argv, 1);
    if (!jsIsUndefined(import_obj) && !wtgIsObj(import_obj)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Instance: importObject must be an object");
    }
    if (imp_count > 0 && jsIsUndefined(import_obj)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Instance: importObject must be an object");
    }

    let err_buf: [256]u8 = @splat(0);
    let inst_handle = WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
    let env_list = ManagedVec<*WasmImportFuncEnv>.init(alloc);
    let imp_funcs = ManagedVec<JSValue>.init(alloc);
    let imp_globals = ManagedVec<JSValue>.init(alloc);
    let imp_mems = ManagedVec<JSValue>.init(alloc);
    let imp_tables = ManagedVec<JSValue>.init(alloc);
    let pending_mut_globals = ManagedVec<WasmPendingMutGlobal>.init(alloc);
    let pending_ref_globals = ManagedVec<WasmPendingRefGlobal>.init(alloc);
    defer {
        for (v of imp_funcs.items) JS_FreeValue(ctx, v);
        imp_funcs.deinit();
        for (v of imp_globals.items) JS_FreeValue(ctx, v);
        imp_globals.deinit();
        for (v of imp_mems.items) JS_FreeValue(ctx, v);
        imp_mems.deinit();
        for (v of imp_tables.items) JS_FreeValue(ctx, v);
        imp_tables.deinit();
        for (pmg of pending_mut_globals.items) {
            if (wgc := pmg.wg_copy) {
                if (mod_uc) {
                    wasmRtGlobalDelete(wgc, true);
                } else {
                    unsafe { wasm_global_delete(wgc); }
                }
            }
        }
        pending_mut_globals.deinit();
        for (prg of pending_ref_globals.items) {
            JS_FreeValue(ctx, prg.val);
        }
        pending_ref_globals.deinit();
    }
    let rewritten_mod = WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [], use_classic: false };
    let is_bytecode_rewritten: bool = false;
    let active_mod_handle = mod_data.handle;
    let active_mod_raw = mod_raw;
    let active_imp_count = imp_count;
    let active_uc = mod_uc;

    // If the module has any imported function using v128, rewrite its pristine original bytecode
    // to scalarize v128 imports (note: mod_data.handle.bytecode is mutated in-place by WAMR load).
    if (!mod_uc && imp_count > 0 && mod_raw != null && mod_data.handle.orig_bytecode.len > 0) {
        const rw_opt = wasmRewriteV128ImportModule(alloc, mod_data.handle.orig_bytecode);
        if (rw_bytes := rw_opt) {
            let rw_err: [128]u8 = @splat(0);
            rewritten_mod = wasmLoadModule(alloc, rw_bytes, rw_err[0..128]);
            unsafe { alloc.free(rw_bytes); }
            if (rewritten_mod.isValid()) {
                is_bytecode_rewritten = true;
                active_mod_handle = rewritten_mod;
                active_mod_raw = rewritten_mod.raw;
                active_uc = rewritten_mod.use_classic;
                active_imp_count = wasmRtGetImportCount(active_mod_raw.?, active_uc);
            }
        }
    }

    // Workaround WAMR loader/runtime gap: (ref.i31 (global.get G)) in table/global init exprs.
    // Resolve immutable imported i32 global values from import_obj and materialize them as
    // (ref.i31 (i32.const V)) (with a hidden trailing immutable global for table init exprs).
    if (!active_uc && active_imp_count > 0 && active_mod_raw != null && mod_data.handle.orig_bytecode.len > 0 && wtgIsObj(import_obj) && wasmHasI31GlobalInitExpr(mod_data.handle.orig_bytecode)) {
        const i31_bin_imps = wasmParseBinaryImports(alloc, mod_data.handle.orig_bytecode);
        defer if (i31_bin_imps.len > 0) unsafe { alloc.free(i31_bin_imps); }
        let imp_i32_vals = ManagedVec<i32>.init(alloc);
        defer imp_i32_vals.deinit();
        let imp_i32_valid = ManagedVec<bool>.init(alloc);
        defer imp_i32_valid.deinit();
        for (bi of i31_bin_imps) {
            if (bi.kind != 3) continue;
            let got_val: bool = false;
            let iv: i32 = 0;
            if (bi.val_type == 0x7f && bi.mutability == 0 && bi.module_name.len < 255 && bi.name.len < 255) {
                let m_buf: [256]u8 = @splat(0);
                @memcpy(m_buf[0..bi.module_name.len], bi.module_name);
                let n_buf: [256]u8 = @splat(0);
                @memcpy(n_buf[0..bi.name.len], bi.name);
                const cns = unsafe { JS_GetPropertyStr(ctx, import_obj, @ptrCast(&m_buf[0])) };
                if (wtgIsObj(cns)) {
                    const cv = unsafe { JS_GetPropertyStr(ctx, cns, @ptrCast(&n_buf[0])) };
                    if (!jsIsException(cv) && !jsIsUndefined(cv)) {
                        let raw_v = cv;
                        let free_rv: bool = false;
                        if (gop := JS_GetOpaque(cv, wasm_core.g_wasm_global_class_id)) {
                            const gd = unsafe { @as(*WasmGlobalObjData, @ptrCast(gop)) };
                            if (gd.kind == WASM_VALKIND_I32 && !gd.is_mutable) {
                                raw_v = gd.value;
                            }
                        } else if (wtgIsObj(cv)) {
                            raw_v = unsafe { JS_GetPropertyStr(ctx, cv, "value") };
                            free_rv = true;
                        }
                        if (!jsIsException(raw_v) && !jsIsUndefined(raw_v)) {
                            if (JS_ToInt32(ctx, &iv, raw_v) == 0) {
                                got_val = true;
                            } else {
                                wtgClearExc(ctx);
                            }
                        }
                        if (free_rv) JS_FreeValue(ctx, raw_v);
                    } else {
                        wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, cv);
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, cns);
            }
            imp_i32_vals.push(iv) catch {};
            imp_i32_valid.push(got_val) catch {};
        }
        if (i31_rw := wasmRewriteI31GlobalInitExprs(alloc, mod_data.handle.orig_bytecode, imp_i32_vals.items, imp_i32_valid.items)) {
            let i31_err: [128]u8 = @splat(0);
            const i31_mod = wasmLoadModule(alloc, i31_rw, i31_err[0..128]);
            unsafe { alloc.free(i31_rw); }
            if (i31_mod.isValid()) {
                if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                rewritten_mod = i31_mod;
                is_bytecode_rewritten = true;
                active_mod_handle = rewritten_mod;
                active_mod_raw = rewritten_mod.raw;
                active_uc = rewritten_mod.use_classic;
                active_imp_count = wasmRtGetImportCount(active_mod_raw.?, active_uc);
            }
        }
    }

    if (!active_uc && active_imp_count > 0 && active_mod_raw != null && mod_data.handle.orig_bytecode.len > 0 && wtgIsObj(import_obj)) {
        let need_classic: bool = false;
        let ci_k: i32 = 0;
        while (ci_k < active_imp_count) : (ci_k += 1) {
            let ct = WasmImportT{ module_name: null, name: null, kind: 0, linked: false, type_ptr: null };
            wasmRtGetImportType(active_mod_raw.?, ci_k, &ct, false);
            if ((ct.kind == WASM_KIND_MEMORY || ct.kind == WASM_KIND_TABLE) && ct.module_name != null && ct.name != null) {
                const cns = unsafe { JS_GetPropertyStr(ctx, import_obj, ct.module_name) };
                if (wtgIsObj(cns)) {
                    const cv = unsafe { JS_GetPropertyStr(ctx, cns, ct.name) };
                    if (wtgIsObj(cv)) {
                        if (ct.kind == WASM_KIND_MEMORY) {
                            if (cop := JS_GetOpaque(cv, wasm_core.g_wasm_mem_class_id)) {
                                const cmd = unsafe { @as(*WasmMemoryData, @ptrCast(cop)) };
                                if (cmd.use_classic) need_classic = true;
                            }
                        } else {
                            if (cop := JS_GetOpaque(cv, wasm_core.g_wasm_table_class_id)) {
                                const ctd = unsafe { @as(*WasmTableObjData, @ptrCast(cop)) };
                                if (ctd.use_classic) need_classic = true;
                            }
                        }
                    }
                    JS_FreeValue(ctx, cv);
                }
                JS_FreeValue(ctx, cns);
                if (need_classic) break;
            }
        }
        if (need_classic) {
            if (c_copy := unsafe { alloc.alloc(u8, mod_data.handle.orig_bytecode.len) } catch null) {
                @memcpy(c_copy, mod_data.handle.orig_bytecode);
                let c_err: [128]u8 = @splat(0);
                if (c_raw := wasmRtClassicLoad(c_copy.ptr, @as(u32, @intCast(c_copy.len)), unsafe { @ptrCast(&c_err[0]) }, 128)) {
                    if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                    if (c_orig := unsafe { alloc.alloc(u8, mod_data.handle.orig_bytecode.len) } catch null) {
                        @memcpy(c_orig, mod_data.handle.orig_bytecode);
                        rewritten_mod = WasmModuleHandle{ raw: c_raw, bytecode: c_copy, orig_bytecode: c_orig, use_classic: true };
                    } else {
                        rewritten_mod = WasmModuleHandle{ raw: c_raw, bytecode: c_copy, orig_bytecode: [], use_classic: true };
                    }
                    active_mod_handle = rewritten_mod;
                    active_mod_raw = rewritten_mod.raw;
                    active_uc = true;
                    active_imp_count = wasmRtGetImportCount(active_mod_raw.?, true);
                } else {
                    unsafe { alloc.free(c_copy); }
                }
            }
        }
    }

    // Validate tag imports (kind == 4) from original bytecode since WAMR wasm_module_imports omits them.
    if (mod_data.handle.orig_bytecode.len > 0) {
        const pre_bin_imports = wasmParseBinaryImports(alloc, mod_data.handle.orig_bytecode);
        defer if (pre_bin_imports.len > 0) unsafe { alloc.free(pre_bin_imports); }
        let has_tag_imp: bool = false;
        for (pbi of pre_bin_imports) {
            if (pbi.kind == 4) { has_tag_imp = true; break; }
        }
        if (has_tag_imp) {
            if (!wtgIsObj(import_obj)) {
                if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                return webidlThrowTypeError(ctx, "WebAssembly.Instance: importObject must be an object");
            }
            // Locate type section (id == 1) and import section (id == 2) in orig_bytecode for tag signature checking
            let ts_bytes: []const u8 = [];
            let is_bytes: []const u8 = [];
            let scan_p: usize = 8;
            while (scan_p < mod_data.handle.orig_bytecode.len) {
                const sid = mod_data.handle.orig_bytecode[scan_p];
                scan_p += 1;
                let slen: u32 = 0;
                let sshift: u5 = 0;
                while (scan_p < mod_data.handle.orig_bytecode.len) {
                    const b = mod_data.handle.orig_bytecode[scan_p];
                    scan_p += 1;
                    slen |= (@as(u32, b & 0x7f) << sshift);
                    if ((b & 0x80) == 0) break;
                    if (sshift < 28) sshift += 7 else break;
                }
                if (scan_p + @as(usize, slen) > mod_data.handle.orig_bytecode.len) break;
                const spay = mod_data.handle.orig_bytecode[scan_p .. scan_p + @as(usize, slen)];
                if (sid == 1) ts_bytes = spay;
                if (sid == 2) is_bytes = spay;
                scan_p += @as(usize, slen);
            }
            // Walk import section to validate each kind == 4 entry
            if (is_bytes.len > 0) {
                let ip_t: usize = 0;
                let ic_t: u32 = 0;
                let sh_t: u5 = 0;
                while (ip_t < is_bytes.len) {
                    const b = is_bytes[ip_t]; ip_t += 1;
                    ic_t |= (@as(u32, b & 0x7f) << sh_t);
                    if ((b & 0x80) == 0) break;
                    if (sh_t < 28) sh_t += 7 else break;
                }
                let ii_t: u32 = 0;
                while (ii_t < ic_t) : (ii_t += 1) {
                    let mlen_t: u32 = 0; let shm: u5 = 0;
                    while (ip_t < is_bytes.len) { const b = is_bytes[ip_t]; ip_t += 1; mlen_t |= (@as(u32, b & 0x7f) << shm); if ((b & 0x80) == 0) break; if (shm < 28) shm += 7 else break; }
                    if (ip_t + @as(usize, mlen_t) > is_bytes.len) break;
                    const m_slice = is_bytes[ip_t .. ip_t + @as(usize, mlen_t)];
                    ip_t += @as(usize, mlen_t);
                    let nlen_t: u32 = 0; let shn: u5 = 0;
                    while (ip_t < is_bytes.len) { const b = is_bytes[ip_t]; ip_t += 1; nlen_t |= (@as(u32, b & 0x7f) << shn); if ((b & 0x80) == 0) break; if (shn < 28) shn += 7 else break; }
                    if (ip_t + @as(usize, nlen_t) > is_bytes.len) break;
                    const n_slice = is_bytes[ip_t .. ip_t + @as(usize, nlen_t)];
                    ip_t += @as(usize, nlen_t);
                    if (ip_t >= is_bytes.len) break;
                    const kind_t = is_bytes[ip_t]; ip_t += 1;
                    if (kind_t == 0) {
                        while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {}
                        if (ip_t < is_bytes.len) ip_t += 1;
                    } else if (kind_t == 1) {
                        if (ip_t < is_bytes.len) ip_t += 1;
                        let lf: u8 = 0;
                        if (ip_t < is_bytes.len) { lf = is_bytes[ip_t]; ip_t += 1; }
                        while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {}
                        if (ip_t < is_bytes.len) ip_t += 1;
                        if ((lf & 1) != 0) { while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {} if (ip_t < is_bytes.len) ip_t += 1; }
                    } else if (kind_t == 2) {
                        let mf: u8 = 0;
                        if (ip_t < is_bytes.len) { mf = is_bytes[ip_t]; ip_t += 1; }
                        while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {}
                        if (ip_t < is_bytes.len) ip_t += 1;
                        if ((mf & 1) != 0) { while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {} if (ip_t < is_bytes.len) ip_t += 1; }
                    } else if (kind_t == 3) {
                        if (ip_t < is_bytes.len) {
                            const gvt_b = is_bytes[ip_t]; ip_t += 1;
                            if (gvt_b == 0x63 || gvt_b == 0x64) { while (ip_t < is_bytes.len && (is_bytes[ip_t] & 0x80) != 0) : (ip_t += 1) {} if (ip_t < is_bytes.len) ip_t += 1; }
                        }
                        if (ip_t < is_bytes.len) ip_t += 1;
                    } else if (kind_t == 4) {
                        if (ip_t < is_bytes.len) ip_t += 1; // attribute byte
                        let tidx_t: u32 = 0; let sht: u5 = 0;
                        while (ip_t < is_bytes.len) { const b = is_bytes[ip_t]; ip_t += 1; tidx_t |= (@as(u32, b & 0x7f) << sht); if ((b & 0x80) == 0) break; if (sht < 28) sht += 7 else break; }
                        let mn_buf: [256]u8 = @splat(0);
                        let fn_buf: [256]u8 = @splat(0);
                        if (m_slice.len >= 256 || n_slice.len >= 256) {
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return wtgWasmThrowLinkError(ctx, "Imported tag name too long");
                        }
                        @memcpy(mn_buf[0..m_slice.len], m_slice);
                        @memcpy(fn_buf[0..n_slice.len], n_slice);
                        const mod_ns_t = unsafe { JS_GetPropertyStr(ctx, import_obj, @ptrCast(&mn_buf[0])) };
                        if (jsIsException(mod_ns_t)) {
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return jsException();
                        }
                        if (!wtgIsObj(mod_ns_t)) {
                            JS_FreeValue(ctx, mod_ns_t);
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return webidlThrowTypeError(ctx, "Missing import module namespace for tag");
                        }
                        const imp_tag_v = unsafe { JS_GetPropertyStr(ctx, mod_ns_t, @ptrCast(&fn_buf[0])) };
                        JS_FreeValue(ctx, mod_ns_t);
                        if (jsIsException(imp_tag_v)) {
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return jsException();
                        }
                        const tag_op = if (wtgIsObj(imp_tag_v)) JS_GetOpaque(imp_tag_v, wasm_core.g_wasm_tag_class_id) else null;
                        if (tag_op == null) {
                            JS_FreeValue(ctx, imp_tag_v);
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return wtgWasmThrowLinkError(ctx, "Imported tag is not a WebAssembly.Tag");
                        }
                        const tag_d = unsafe { @as(*WasmTagObjData, @ptrCast(tag_op.?)) };
                        // Match tag_d.params (and rec group identity when present) against type tidx_t in ts_bytes
                        let sig_ok: bool = false;
                        if (ts_bytes.len > 0) {
                            let fto = WasmFuncTypeOut{ rcnt: 0, rec_idx: 0, rec_slice: [] };
                            if (pslice := wtgWasmFindFuncTypeInTs(ts_bytes, tidx_t, &fto)) {
                                if (fto.rcnt == 0) {
                                    if (fto.rec_slice.len > 0 || tag_d.rec_bytes.len > 0) {
                                        if (fto.rec_idx == tag_d.rec_idx && std.mem.eql(u8, fto.rec_slice, tag_d.rec_bytes)) {
                                            sig_ok = true;
                                        }
                                    } else if (pslice.len == tag_d.params.len) {
                                        sig_ok = true;
                                        let pi: usize = 0;
                                        while (pi < pslice.len) : (pi += 1) {
                                            const pb = pslice[pi];
                                            const pvk: u8 = if (pb == 0x7f) WASM_VALKIND_I32
                                                else if (pb == 0x7e) WASM_VALKIND_I64
                                                else if (pb == 0x7d) WASM_VALKIND_F32
                                                else if (pb == 0x7c) WASM_VALKIND_F64
                                                else if (pb == 0x7b) WASM_GLOBAL_KIND_V128
                                                else if (pb == 0x70) WASM_GLOBAL_KIND_FUNCREF
                                                else if (pb == 0x6f) WASM_GLOBAL_KIND_EXTERNREF
                                                else 255;
                                            if (pvk != tag_d.params[pi]) { sig_ok = false; break; }
                                        }
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, imp_tag_v);
                        if (!sig_ok) {
                            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
                            return wtgWasmThrowLinkError(ctx, "Imported tag signature mismatch");
                        }
                    }
                }
            }
        }
    }

    if (active_imp_count > 0) {
        const store_opt = if (active_uc) wasmRtClassicStore() else wasmRtStore();
        if (store_opt == null) {
            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
            return wtgWasmThrowLinkError(ctx, "WAMR store not initialized");
        }
        const store = store_opt.?;
        let imports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
        wasmRtExternVecNewUninitialized(&imports, @as(usize, @intCast(active_imp_count)), active_uc);
        let imp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(imports.data.?)) };
        let ii_z: i32 = 0;
        while (ii_z < active_imp_count) : (ii_z += 1) {
            unsafe { imp_data[ii_z] = null; }
        }

        const bin_imports = if (!is_bytecode_rewritten && mod_data.handle.orig_bytecode.len > 0) wasmParseBinaryImports(alloc, mod_data.handle.orig_bytecode) else [];
        defer if (bin_imports.len > 0) unsafe { alloc.free(bin_imports); }
        const use_bin_order: bool = (bin_imports.len == @as(usize, @intCast(active_imp_count)));

        let ii: i32 = 0;
        let imp_added: usize = 0;
        let link_err: bool = false;
        let type_err: bool = false;
        let js_exc_pending: bool = false;
        while (ii < active_imp_count) : (ii += 1) {
            const wamr_idx: i32 = if (use_bin_order) @as(i32, @intCast(bin_imports[@as(usize, @intCast(ii))].wamr_index)) else ii;
            const slot_idx: usize = @as(usize, @intCast(wamr_idx));
            let imp_t = WasmImportT{ module_name: null, name: null, kind: 0, linked: false, type_ptr: null };
            wasmRtGetImportType(active_mod_raw.?, wamr_idx, &imp_t, active_uc);
            if (imp_t.kind == WASM_KIND_FUNC && imp_t.type_ptr != null) {
                // Handle synthetic __cap_v128.get_hi and __cap_mv.get_* helper imports injected by rewriter
                if (rewritten_mod.isValid() && imp_t.module_name != null && imp_t.name != null) {
                    const mn_s = unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(imp_t.module_name))) };
                    const fn_s = unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(imp_t.name))) };
                    if (std.mem.eql(u8, mn_s, "__cap_v128") && std.mem.eql(u8, fn_s, "get_hi")) {
                        let hp_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                        let hr_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                        wasmRtValtypeVecNewUninitialized(&hp_vec, 0, active_uc);
                        wasmRtValtypeVecNewUninitialized(&hr_vec, 1, active_uc);
                        hp_vec.num_elems = 0;
                        let hrv_data = unsafe { @as([*](*WasmValtypeT)?!, @ptrCast(hr_vec.data.?)) };
                        unsafe { hrv_data[0] = wasmRtValtypeNew(WASM_VALKIND_I64, active_uc); }
                        hr_vec.num_elems = 1;
                        const h_ft = wasmRtFunctypeNew(&hp_vec, &hr_vec, active_uc);
                        if (h_ft != null) {
                            const h_wf = wasmRtFuncNewWithEnv(store, h_ft.?, unsafe { @ptrCast(@constCast(&wtgWasmV128GetHiTrampoline)) }, null, null, active_uc);
                            wasmRtFunctypeDelete(h_ft.?, active_uc);
                            if (wf := h_wf) {
                                unsafe { imp_data[slot_idx] = wasmRtFuncAsExtern(wf, active_uc); }
                                imp_added += 1;
                                continue;
                            }
                        }
                        wtgWasmCopyErr(err_buf[0..256], "Failed to bind __cap_v128.get_hi helper");
                        link_err = true;
                        break;
                    }
                    if (std.mem.eql(u8, mn_s, "__cap_mv")) {
                        const mv_vk: u8 = if (std.mem.eql(u8, fn_s, "get_i32")) WASM_VALKIND_I32
                            else if (std.mem.eql(u8, fn_s, "get_i64")) WASM_VALKIND_I64
                            else if (std.mem.eql(u8, fn_s, "get_f32")) WASM_VALKIND_F32
                            else WASM_VALKIND_F64;
                        let hp_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                        let hr_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                        wasmRtValtypeVecNewUninitialized(&hp_vec, 0, active_uc);
                        wasmRtValtypeVecNewUninitialized(&hr_vec, 1, active_uc);
                        hp_vec.num_elems = 0;
                        let hrv_data = unsafe { @as([*](*WasmValtypeT)?!, @ptrCast(hr_vec.data.?)) };
                        unsafe { hrv_data[0] = wasmRtValtypeNew(mv_vk, active_uc); }
                        hr_vec.num_elems = 1;
                        const h_ft = wasmRtFunctypeNew(&hp_vec, &hr_vec, active_uc);
                        if (h_ft != null) {
                            const h_wf = wasmRtFuncNewWithEnv(store, h_ft.?, unsafe { @ptrCast(@constCast(&wtgWasmMvGetNextTrampoline)) }, null, null, active_uc);
                            wasmRtFunctypeDelete(h_ft.?, active_uc);
                            if (wf := h_wf) {
                                unsafe { imp_data[slot_idx] = wasmRtFuncAsExtern(wf, active_uc); }
                                imp_added += 1;
                                continue;
                            }
                        }
                        wtgWasmCopyErr(err_buf[0..256], "Failed to bind __cap_mv helper");
                        link_err = true;
                        break;
                    }
                }
                if (mod_data.builtin_js_string && imp_t.module_name != null) {
                    const mn_js_str = unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(imp_t.module_name))) };
                    if (std.mem.eql(u8, mn_js_str, "wasm:js-string")) {
                        const empty_f = wasmRtExternNewEmpty(store, WASM_EXTERN_FUNC, active_uc);
                        if (empty_f != null) {
                            unsafe { imp_data[slot_idx] = empty_f; }
                            imp_added += 1;
                            continue;
                        }
                    }
                }
                if (!wtgIsObj(import_obj) || imp_t.module_name == null || imp_t.name == null) {
                    wtgWasmCopyErr(err_buf[0..256], "Missing import object for imported function");
                    type_err = true;
                    break;
                }
                const mod_ns = unsafe { JS_GetPropertyStr(ctx, import_obj, imp_t.module_name) };
                if (jsIsException(mod_ns)) {
                    js_exc_pending = true;
                    break;
                }
                if (!wtgIsObj(mod_ns)) {
                    JS_FreeValue(ctx, mod_ns);
                    wtgWasmCopyErr(err_buf[0..256], "Missing import module namespace");
                    type_err = true;
                    break;
                }
                const raw_imp_val = unsafe { JS_GetPropertyStr(ctx, mod_ns, imp_t.name) };
                JS_FreeValue(ctx, mod_ns);
                if (jsIsException(raw_imp_val)) {
                    js_exc_pending = true;
                    break;
                }
                let imp_val = raw_imp_val;
                let imp_is_suspending: bool = false;
                if (!JS_IsFunction(ctx, imp_val) && wtgIsObj(imp_val)) {
                    const susp_fn = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_suspending_fn") };
                    if (JS_IsFunction(ctx, susp_fn)) {
                        JS_FreeValue(ctx, imp_val);
                        imp_val = susp_fn;
                        imp_is_suspending = true;
                    } else {
                        JS_FreeValue(ctx, susp_fn);
                    }
                }
                if (!JS_IsFunction(ctx, imp_val)) {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Imported function is not callable");
                    link_err = true;
                    break;
                }

                const ft_raw = unsafe { @as(*WASMFuncType, @ptrCast(imp_t.type_ptr.?)) };
                const p_count = wasmRtFuncTypeGetParamCount(ft_raw, active_uc);
                const r_count = wasmRtFuncTypeGetResultCount(ft_raw, active_uc);

                let p_kinds = unsafe { alloc.alloc(u8, p_count) } catch {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Out of memory allocating param kinds");
                    link_err = true;
                    break;
                };
                let r_kinds = unsafe { alloc.alloc(u8, r_count) } catch {
                    unsafe { alloc.free(p_kinds); }
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Out of memory allocating result kinds");
                    link_err = true;
                    break;
                };

                let params_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                let results_vec = WasmValtypeVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                wasmRtValtypeVecNewUninitialized(&params_vec, p_count, active_uc);
                wasmRtValtypeVecNewUninitialized(&results_vec, r_count, active_uc);

                let has_unsupported_vt: bool = false;
                let pi: u32 = 0;
                while (pi < p_count) : (pi += 1) {
                    const vk = wasmRtFuncTypeGetParamValkind(ft_raw, pi, active_uc);
                    p_kinds[pi] = vk;
                    const vt_opt = wasmRtValtypeNew(vk, active_uc);
                    let pv_data = unsafe { @as([*](*WasmValtypeT)?!, @ptrCast(params_vec.data.?)) };
                    unsafe { pv_data[pi] = vt_opt; }
                    if (vt_opt == null) {
                        has_unsupported_vt = true;
                    }
                }
                params_vec.num_elems = p_count;
                let ri: u32 = 0;
                while (ri < r_count) : (ri += 1) {
                    const vk = wasmRtFuncTypeGetResultValkind(ft_raw, ri, active_uc);
                    r_kinds[ri] = vk;
                    const vt_opt = wasmRtValtypeNew(vk, active_uc);
                    let rv_data = unsafe { @as([*](*WasmValtypeT)?!, @ptrCast(results_vec.data.?)) };
                    unsafe { rv_data[ri] = vt_opt; }
                    if (vt_opt == null) {
                        has_unsupported_vt = true;
                    }
                }
                results_vec.num_elems = r_count;

                // WAMR wasm-c-api (WASM_ENABLE_GC=1) rejects GC ref types (anyref/eqref/externref)
                // in wasm_valtype_new/cmp_val_kind_with_val_type. Use an empty placeholder extern
                // so modules that import unused GC-ref harness helpers (e.g. spectest.hostref/eq_ref)
                // still link and instantiate cleanly.
                if (has_unsupported_vt) {
                    if (!rewritten_mod.isValid() && mod_data.handle.orig_bytecode.len > 0) {
                        const maybe_inst_g = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_inst") };
                        const maybe_name_g = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_name") };
                        let gc_sig_mismatch: bool = false;
                        if (wtgIsObj(maybe_inst_g) && !jsIsUndefined(maybe_name_g)) {
                            if (src_inst_ptr := JS_GetOpaque(maybe_inst_g, wasm_core.g_wasm_inst_class_id)) {
                                const src_inst_d = unsafe { @as(*WasmInstObjData, @ptrCast(src_inst_ptr)) };
                                if (src_mod_d := src_inst_d.mod_data) {
                                    if (src_mod_d.handle.orig_bytecode.len > 0) {
                                        const exp_ns = wtgToSlice(ctx, alloc, maybe_name_g);
                                        if (!wtgWasmCheckImportFuncRecEq(alloc, src_mod_d.handle.orig_bytecode, exp_ns, mod_data.handle.orig_bytecode, @as(u32, @intCast(ii)))) {
                                            gc_sig_mismatch = true;
                                        }
                                        unsafe { alloc.free(exp_ns); }
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, maybe_inst_g);
                        JS_FreeValue(ctx, maybe_name_g);
                        if (gc_sig_mismatch) {
                            wasmRtValtypeVecDelete(&params_vec, active_uc);
                            wasmRtValtypeVecDelete(&results_vec, active_uc);
                            unsafe { alloc.free(p_kinds); }
                            unsafe { alloc.free(r_kinds); }
                            JS_FreeValue(ctx, imp_val);
                            wtgWasmCopyErr(err_buf[0..256], "Imported Wasm function signature mismatch");
                            link_err = true;
                            break;
                        }
                    }
                    wasmRtValtypeVecDelete(&params_vec, active_uc);
                    wasmRtValtypeVecDelete(&results_vec, active_uc);
                    unsafe { alloc.free(p_kinds); }
                    unsafe { alloc.free(r_kinds); }
                    JS_FreeValue(ctx, imp_val);
                    const empty_f = wasmRtExternNewEmpty(store, WASM_EXTERN_FUNC, active_uc);
                    if (empty_f != null) {
                        unsafe { imp_data[slot_idx] = empty_f; }
                        imp_added += 1;
                    } else {
                        wtgWasmCopyErr(err_buf[0..256], "Failed to create placeholder extern for GC-ref imported function");
                        link_err = true;
                        break;
                    }
                    continue;
                }

                // wasm_functype_new takes ownership of params_vec and results_vec; do NOT delete them here
                const c_ft_opt = wasmRtFunctypeNew(&params_vec, &results_vec, active_uc);
                if (c_ft_opt == null) {
                    unsafe { alloc.free(p_kinds); }
                    unsafe { alloc.free(r_kinds); }
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Failed to allocate wasm_functype_t for imported function");
                    link_err = true;
                    break;
                }

                // Check if this JS function is a CapSurf-exported Wasm function
                let target_inst_val = jsUndefined();
                let target_func_name: []u8 = [];
                const maybe_inst = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_inst") };
                const maybe_name = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_name") };
                if (wtgIsObj(maybe_inst) && !jsIsUndefined(maybe_name)) {
                    // Verify exported Wasm function signature matches import signature (non-v128 rewritten)
                    if (!rewritten_mod.isValid()) {
                        const maybe_pk = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_pk") };
                        const maybe_rk = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_rk") };
                        let sig_mismatch: bool = false;
                        if (!jsIsUndefined(maybe_pk) && !jsIsUndefined(maybe_rk)) {
                            const epk = wtgToSlice(ctx, alloc, maybe_pk);
                            const erk = wtgToSlice(ctx, alloc, maybe_rk);
                            if (epk.len != p_count || erk.len != r_count) {
                                sig_mismatch = true;
                            } else {
                                let si: u32 = 0;
                                while (si < p_count) : (si += 1) {
                                    if (wtgWasmAsciiToValKind(epk[si]) != p_kinds[si]) {
                                        sig_mismatch = true;
                                        break;
                                    }
                                }
                                if (!sig_mismatch) {
                                    let sri: u32 = 0;
                                    while (sri < r_count) : (sri += 1) {
                                        if (wtgWasmAsciiToValKind(erk[sri]) != r_kinds[sri]) {
                                            sig_mismatch = true;
                                            break;
                                        }
                                    }
                                }
                            }
                            unsafe { alloc.free(epk); }
                            unsafe { alloc.free(erk); }
                        }
                        JS_FreeValue(ctx, maybe_pk);
                        JS_FreeValue(ctx, maybe_rk);
                        if (!sig_mismatch && mod_data.handle.orig_bytecode.len > 0) {
                            if (src_inst_ptr := JS_GetOpaque(maybe_inst, wasm_core.g_wasm_inst_class_id)) {
                                const src_inst_d = unsafe { @as(*WasmInstObjData, @ptrCast(src_inst_ptr)) };
                                if (src_mod_d := src_inst_d.mod_data) {
                                    if (src_mod_d.handle.orig_bytecode.len > 0) {
                                        const exp_ns = wtgToSlice(ctx, alloc, maybe_name);
                                        if (!wtgWasmCheckImportFuncRecEq(alloc, src_mod_d.handle.orig_bytecode, exp_ns, mod_data.handle.orig_bytecode, @as(u32, @intCast(ii)))) {
                                            sig_mismatch = true;
                                        }
                                        unsafe { alloc.free(exp_ns); }
                                    }
                                }
                            }
                        }
                        if (sig_mismatch) {
                            JS_FreeValue(ctx, maybe_inst);
                            JS_FreeValue(ctx, maybe_name);
                            wasmRtFunctypeDelete(c_ft_opt.?, active_uc);
                            unsafe { alloc.free(p_kinds); }
                            unsafe { alloc.free(r_kinds); }
                            JS_FreeValue(ctx, imp_val);
                            wtgWasmCopyErr(err_buf[0..256], "Imported Wasm function signature mismatch");
                            link_err = true;
                            break;
                        }
                    }
                    target_inst_val = maybe_inst;
                    const ns = wtgToSlice(ctx, alloc, maybe_name);
                    const nz = wtgDupeZ(alloc, ns) catch [];
                    unsafe { alloc.free(ns); }
                    target_func_name = nz;
                } else {
                    JS_FreeValue(ctx, maybe_inst);
                }
                JS_FreeValue(ctx, maybe_name);

                let orig_p_kinds: []u8 = [];
                let orig_r_kinds: []u8 = [];
                let imp_has_v128: bool = false;
                if (rewritten_mod.isValid() && mod_raw != null && ii < imp_count) {
                    let orig_imp = WasmImportT{ module_name: null, name: null, kind: 0, linked: false, type_ptr: null };
                    unsafe { wasm_runtime_get_import_type(mod_raw.?, ii, &orig_imp); }
                    if (orig_imp.kind == WASM_KIND_FUNC && orig_imp.type_ptr != null) {
                        const oft = unsafe { @as(*WASMFuncType, @ptrCast(orig_imp.type_ptr.?)) };
                        const opc = unsafe { wasm_func_type_get_param_count(oft) };
                        const orc = unsafe { wasm_func_type_get_result_count(oft) };
                        let has_v: bool = false;
                        let opi: u32 = 0;
                        while (opi < opc) : (opi += 1) {
                            if (unsafe { wasm_func_type_get_param_valkind(oft, opi) } == WASM_VALKIND_V128) has_v = true;
                        }
                        let ori: u32 = 0;
                        while (ori < orc) : (ori += 1) {
                            if (unsafe { wasm_func_type_get_result_valkind(oft, ori) } == WASM_VALKIND_V128) has_v = true;
                        }
                        if (has_v || orc > 1) {
                            if (has_v) {
                                imp_has_v128 = true;
                                if (opc > 0) {
                                    orig_p_kinds = unsafe { alloc.alloc(u8, opc) } catch [];
                                    if (orig_p_kinds.len == opc) {
                                        opi = 0;
                                        while (opi < opc) : (opi += 1) {
                                            orig_p_kinds[opi] = unsafe { wasm_func_type_get_param_valkind(oft, opi) };
                                        }
                                    }
                                }
                            }
                            if (orc > 0) {
                                orig_r_kinds = unsafe { alloc.alloc(u8, orc) } catch [];
                                if (orig_r_kinds.len == orc) {
                                    ori = 0;
                                    while (ori < orc) : (ori += 1) {
                                        orig_r_kinds[ori] = unsafe { wasm_func_type_get_result_valkind(oft, ori) };
                                    }
                                }
                            }
                        }
                    }
                }

                let env = unsafe { alloc.create(WasmImportFuncEnv) } catch {
                    wasmRtFunctypeDelete(c_ft_opt.?, active_uc);
                    unsafe { alloc.free(p_kinds); }
                    unsafe { alloc.free(r_kinds); }
                    if (orig_p_kinds.len > 0) unsafe { alloc.free(orig_p_kinds); }
                    if (orig_r_kinds.len > 0) unsafe { alloc.free(orig_r_kinds); }
                    if (target_func_name.len > 0) unsafe { alloc.free(target_func_name); }
                    JS_FreeValue(ctx, target_inst_val);
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Out of memory allocating import func env");
                    link_err = true;
                    break;
                };
                env.* = WasmImportFuncEnv{
                    ctx: ctx,
                    js_fn: imp_val,
                    target_inst_val: target_inst_val,
                    target_func_name: target_func_name,
                    p_kinds: p_kinds,
                    r_kinds: r_kinds,
                    orig_p_kinds: orig_p_kinds,
                    orig_r_kinds: orig_r_kinds,
                    has_v128: imp_has_v128,
                    is_suspending: imp_is_suspending,
                };
                env_list.push(env) catch {
                    wasmRtFunctypeDelete(c_ft_opt.?, active_uc);
                    wtgFreeWasmImportEnv(JS_GetRuntime(ctx), env);
                    wtgWasmCopyErr(err_buf[0..256], "Out of memory recording import func env");
                    link_err = true;
                    break;
                };

                const wf_opt = wasmRtFuncNewWithEnv(store, c_ft_opt.?, unsafe { @ptrCast(@constCast(&wtgWasmImportTrampoline)) }, env, null, active_uc);
                wasmRtFunctypeDelete(c_ft_opt.?, active_uc);
                if (wf := wf_opt) {
                    imp_funcs.push(JS_DupValue(ctx, env.js_fn)) catch {};
                    unsafe { imp_data[slot_idx] = wasmRtFuncAsExtern(wf, active_uc); }
                    imp_added += 1;
                } else {
                    wtgWasmCopyErr(err_buf[0..256], "wasm_func_new_with_env failed for imported function");
                    link_err = true;
                    break;
                }
            } else if (imp_t.kind == WASM_KIND_GLOBAL && imp_t.type_ptr != null) {
                if (mod_data.has_imported_string_constants && use_bin_order) {
                    const bi_g = bin_imports[@as(usize, @intCast(ii))];
                    if (std.mem.eql(u8, bi_g.module_name, mod_data.imported_string_constants)) {
                        const orig_gidx: u32 = @as(u32, @intCast(imp_globals.items.len));
                        const str_js = jsNewString(ctx, bi_g.name);
                        pending_ref_globals.push(WasmPendingRefGlobal{
                            orig_gidx: orig_gidx,
                            vk: WASM_VALKIND_EXTERNREF,
                            val: str_js,
                        }) catch {
                            JS_FreeValue(ctx, str_js);
                        };
                        imp_globals.push(jsUndefined()) catch {};
                        const empty_g = wasmRtExternNewEmpty(store, WASM_EXTERN_GLOBAL, active_uc);
                        if (empty_g != null) {
                            unsafe { imp_data[slot_idx] = empty_g; }
                            imp_added += 1;
                        }
                        continue;
                    }
                }
                if (!wtgIsObj(import_obj) || imp_t.module_name == null || imp_t.name == null) {
                    wtgWasmCopyErr(err_buf[0..256], "Missing import object for imported global");
                    type_err = true;
                    break;
                }
                const mod_ns = unsafe { JS_GetPropertyStr(ctx, import_obj, imp_t.module_name) };
                if (jsIsException(mod_ns)) {
                    js_exc_pending = true;
                    break;
                }
                if (!wtgIsObj(mod_ns)) {
                    JS_FreeValue(ctx, mod_ns);
                    wtgWasmCopyErr(err_buf[0..256], "Missing import module namespace for global");
                    type_err = true;
                    break;
                }
                const imp_val = unsafe { JS_GetPropertyStr(ctx, mod_ns, imp_t.name) };
                JS_FreeValue(ctx, mod_ns);
                if (jsIsException(imp_val)) {
                    js_exc_pending = true;
                    break;
                }
                if (jsIsUndefined(imp_val)) {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Imported global is undefined");
                    link_err = true;
                    break;
                }

                const gt_raw = unsafe { @as(*WASMGlobalType, @ptrCast(imp_t.type_ptr.?)) };
                let vk = wasmRtGlobalTypeGetValkind(gt_raw, active_uc);
                const is_mut = wasmRtGlobalTypeGetMutable(gt_raw, active_uc);
                if (use_bin_order) {
                    const bi_gvk = bin_imports[@as(usize, @intCast(ii))];
                    if (bi_gvk.val_type == 0x63 || bi_gvk.val_type == 0x64) {
                        if (bi_gvk.heap_type == -17 || bi_gvk.heap_type == -14) {
                            vk = WASM_VALKIND_EXTERNREF;
                        } else if (bi_gvk.heap_type == -16 || bi_gvk.heap_type == -13 || bi_gvk.heap_type >= 0) {
                            vk = WASM_VALKIND_FUNCREF;
                        } else {
                            vk = WASM_VALKIND_ANYREF;
                        }
                    }
                }

                // Validate WebAssembly.Global kind & mutability when provided
                let is_wasm_global_obj: bool = false;
                let direct_global_val = jsUndefined();
                let has_direct_global_val: bool = false;
                const g_opaque = JS_GetOpaque(imp_val, wasm_core.g_wasm_global_class_id);
                if (g_opaque != null) {
                    is_wasm_global_obj = true;
                    const gd = unsafe { @as(*WasmGlobalObjData, @ptrCast(g_opaque.?)) };
                    const gd_vk: u8 = if (gd.kind == WASM_GLOBAL_KIND_FUNCREF) WASM_VALKIND_FUNCREF
                        else if (gd.kind == WASM_GLOBAL_KIND_EXTERNREF) WASM_VALKIND_EXTERNREF
                        else if (gd.kind == WASM_GLOBAL_KIND_V128) WASM_VALKIND_V128
                        else gd.kind;
                    if (gd_vk != vk || gd.is_mutable != is_mut) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible WebAssembly.Global import type or mutability");
                        link_err = true;
                        break;
                    }
                    direct_global_val = gd.value;
                    has_direct_global_val = true;
                } else if (wtgIsObj(imp_val)) {
                    const gm_prop = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_global_mut") };
                    const gk_prop = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_global_kind") };
                    if (!jsIsUndefined(gm_prop) && !jsIsUndefined(gk_prop)) {
                        is_wasm_global_obj = true;
                        const emut = jsToBool(ctx, gm_prop);
                        let ek_i: i32 = 0;
                        * = JS_ToInt32(ctx, &ek_i, gk_prop);
                        JS_FreeValue(ctx, gm_prop);
                        JS_FreeValue(ctx, gk_prop);
                        let compat: bool = (@as(u8, @intCast(ek_i)) == vk) && (emut == is_mut);
                        if (compat && use_bin_order) {
                            const bi_gchk = bin_imports[@as(usize, @intCast(ii))];
                            const imp_is_ref: bool = (bi_gchk.val_type == 0x63 || bi_gchk.val_type == 0x64 || bi_gchk.val_type == 0x70 || bi_gchk.val_type == 0x6f);
                            if (imp_is_ref) {
                                const gn_prop = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_global_ref_null") };
                                const gh_prop = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_global_heap_type") };
                                if (!jsIsUndefined(gn_prop) && !jsIsUndefined(gh_prop)) {
                                    const exp_null = jsToBool(ctx, gn_prop);
                                    let exp_ht: i32 = 0;
                                    * = JS_ToInt32(ctx, &exp_ht, gh_prop);
                                    const imp_null: bool = (bi_gchk.val_type != 0x64);
                                    const imp_ht: i32 = if (bi_gchk.val_type == 0x70) -16
                                        else if (bi_gchk.val_type == 0x6f) -17
                                        else bi_gchk.heap_type;
                                    compat = wtgWasmRefTypeIsSubtype(exp_null, exp_ht, imp_null, imp_ht, is_mut);
                                }
                                JS_FreeValue(ctx, gn_prop);
                                JS_FreeValue(ctx, gh_prop);
                            }
                        }
                        if (!compat) {
                            JS_FreeValue(ctx, imp_val);
                            wtgWasmCopyErr(err_buf[0..256], "Incompatible exported WebAssembly.Global import");
                            link_err = true;
                            break;
                        }
                    } else {
                        JS_FreeValue(ctx, gm_prop);
                        JS_FreeValue(ctx, gk_prop);
                    }
                }
                if (is_mut && !is_wasm_global_obj) {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Mutable global import must be a WebAssembly.Global");
                    link_err = true;
                    break;
                }
                if (!is_wasm_global_obj) {
                    if (vk == WASM_VALKIND_I64) {
                        if (!wtgIsBigInt(imp_val)) {
                            JS_FreeValue(ctx, imp_val);
                            wtgWasmCopyErr(err_buf[0..256], "Imported i64 global must be a BigInt or WebAssembly.Global");
                            link_err = true;
                            break;
                        }
                    } else if (vk == WASM_VALKIND_I32 || vk == WASM_VALKIND_F32 || vk == WASM_VALKIND_F64) {
                        if (!wtgIsNumber(imp_val)) {
                            JS_FreeValue(ctx, imp_val);
                            wtgWasmCopyErr(err_buf[0..256], "Imported numeric global must be a Number or WebAssembly.Global");
                            link_err = true;
                            break;
                        }
                    }
                }

                if (vk == WASM_VALKIND_I32 || vk == WASM_VALKIND_I64 || vk == WASM_VALKIND_F32 || vk == WASM_VALKIND_F64) {
                    let raw_val = imp_val;
                    let free_raw: bool = false;
                    if (has_direct_global_val) {
                        raw_val = direct_global_val;
                    } else if (wtgIsObj(imp_val)) {
                        raw_val = unsafe { JS_GetPropertyStr(ctx, imp_val, "value") };
                        free_raw = true;
                    }
                    const wv_opt = wtgJsToWasmVal(ctx, null, vk, raw_val, false);
                    if (free_raw) JS_FreeValue(ctx, raw_val);
                    if (wv_opt == null) {
                        JS_FreeValue(ctx, imp_val);
                        wtgClearExc(ctx);
                        wtgWasmCopyErr(err_buf[0..256], "Invalid value for imported global");
                        link_err = true;
                        break;
                    }
                    let wv = wv_opt.?;
                    const vt_opt = wasmRtValtypeNew(vk, active_uc);
                    if (vt_opt == null) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Unsupported valtype for imported global");
                        link_err = true;
                        break;
                    }
                    const mut_u8: u8 = if (is_mut) 1 else 0;
                    const c_gt_opt = wasmRtGlobaltypeNew(vt_opt.?, mut_u8, active_uc);
                    if (c_gt_opt == null) {
                        JS_FreeValue(ctx, imp_val);
                        wasmRtValtypeDelete(vt_opt.?, active_uc);
                        wtgWasmCopyErr(err_buf[0..256], "Failed to allocate wasm_globaltype_t");
                        link_err = true;
                        break;
                    }
                    const wg_opt = wasmRtGlobalNew(store, c_gt_opt.?, &wv, active_uc);
                    wasmRtGlobaltypeDelete(c_gt_opt.?, active_uc);
                    if (wg := wg_opt) {
                        if (is_mut && g_opaque != null) {
                            pending_mut_globals.push(WasmPendingMutGlobal{
                                gd: unsafe { @as(*WasmGlobalObjData, @ptrCast(g_opaque.?)) },
                                wg: wg,
                                wg_copy: null,
                            }) catch {};
                        }
                        imp_globals.push(if (is_wasm_global_obj) JS_DupValue(ctx, imp_val) else jsUndefined()) catch {};
                        JS_FreeValue(ctx, imp_val);
                        unsafe { imp_data[slot_idx] = wasmRtGlobalAsExtern(wg, active_uc); }
                        imp_added += 1;
                    } else {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "wasm_global_new failed for imported global");
                        link_err = true;
                        break;
                    }
                } else {
                    if (vk == WASM_VALKIND_EXTERNREF || vk == WASM_VALKIND_FUNCREF) {
                        const orig_gidx: u32 = @as(u32, @intCast(imp_globals.items.len));
                        let raw_val = imp_val;
                        let free_raw: bool = false;
                        if (has_direct_global_val) {
                            raw_val = direct_global_val;
                        } else if (wtgIsObj(imp_val) && is_wasm_global_obj) {
                            raw_val = unsafe { JS_GetPropertyStr(ctx, imp_val, "value") };
                            free_raw = true;
                        }
                        pending_ref_globals.push(WasmPendingRefGlobal{
                            orig_gidx: orig_gidx,
                            vk: vk,
                            val: JS_DupValue(ctx, raw_val),
                        }) catch {};
                        if (free_raw) JS_FreeValue(ctx, raw_val);
                    }
                    imp_globals.push(if (is_wasm_global_obj) JS_DupValue(ctx, imp_val) else jsUndefined()) catch {};
                    JS_FreeValue(ctx, imp_val);
                    const empty_g = wasmRtExternNewEmpty(store, WASM_EXTERN_GLOBAL, active_uc);
                    if (empty_g != null) {
                        unsafe { imp_data[slot_idx] = empty_g; }
                        imp_added += 1;
                    }
                }
            } else if (imp_t.kind == WASM_KIND_MEMORY) {
                if (!wtgIsObj(import_obj) || imp_t.module_name == null || imp_t.name == null) {
                    wtgWasmCopyErr(err_buf[0..256], "Missing import object for imported memory");
                    type_err = true;
                    break;
                }
                const mod_ns = unsafe { JS_GetPropertyStr(ctx, import_obj, imp_t.module_name) };
                if (jsIsException(mod_ns)) {
                    js_exc_pending = true;
                    break;
                }
                if (!wtgIsObj(mod_ns)) {
                    JS_FreeValue(ctx, mod_ns);
                    wtgWasmCopyErr(err_buf[0..256], "Missing import module namespace for memory");
                    type_err = true;
                    break;
                }
                const imp_val = unsafe { JS_GetPropertyStr(ctx, mod_ns, imp_t.name) };
                JS_FreeValue(ctx, mod_ns);
                if (jsIsException(imp_val)) {
                    js_exc_pending = true;
                    break;
                }
                const mem_opaque = if (wtgIsObj(imp_val)) JS_GetOpaque(imp_val, wasm_core.g_wasm_mem_class_id) else null;
                if (mem_opaque == null) {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Imported memory is not a WebAssembly.Memory");
                    link_err = true;
                    break;
                }
                const md = unsafe { @as(*WasmMemoryData, @ptrCast(mem_opaque.?)) };
                const cur_pages: u32 = if (wm := md.wamr_mem) wtgWasmMemCurPages(wm, md.use_classic) else md.pages;
                if (use_bin_order) {
                    const bi_mem = bin_imports[@as(usize, @intCast(ii))];
                    if (cur_pages < bi_mem.min || md.shared != bi_mem.shared || md.is_i64 != bi_mem.is_i64) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported memory limits, sharedness, or index type");
                        link_err = true;
                        break;
                    }
                    if (bi_mem.has_max && (!md.has_max || md.max_pages > bi_mem.max)) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported memory maximum size");
                        link_err = true;
                        break;
                    }
                } else if (imp_t.type_ptr != null) {
                    const mt_raw = unsafe { @as(*WASMMemory, @ptrCast(imp_t.type_ptr.?)) };
                    const req_min = wasmRtMemoryTypeGetInitPageCount(mt_raw, active_uc);
                    const req_max = wasmRtMemoryTypeGetMaxPageCount(mt_raw, active_uc);
                    const req_shared = wasmRtMemoryTypeGetShared(mt_raw, active_uc);
                    if (cur_pages < req_min || md.shared != req_shared) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported memory limits or sharedness");
                        link_err = true;
                        break;
                    }
                    if (req_max > 0 && req_max < WASM_MAX_PAGES && (!md.has_max || md.max_pages > req_max)) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported memory maximum size");
                        link_err = true;
                        break;
                    }
                }
                const md_backing_ext = md.backing_ext;
                let m_limits = WasmLimitsT{
                    min: cur_pages,
                    max: if (md.has_max) md.max_pages else @as(u32, 0xFFFFFFFF),
                };
                imp_mems.push(JS_DupValue(ctx, imp_val)) catch {};
                JS_FreeValue(ctx, imp_val);
                if (active_uc == md.use_classic) {
                    if (b_ext := md_backing_ext) {
                        const c_ext_opt = wasmRtExternCopy(b_ext, active_uc);
                        if (c_ext := c_ext_opt) {
                            unsafe { imp_data[slot_idx] = c_ext; }
                            imp_added += 1;
                            continue;
                        }
                    }
                }
                if (active_uc && !md.use_classic) {
                    if (bm := wtgWasmCreateBackingMemoryClassic(cur_pages, md.max_pages, md.has_max)) {
                        unsafe { imp_data[slot_idx] = bm.ext_ptr; }
                        imp_added += 1;
                        continue;
                    }
                }
                const c_mt_opt = wasmRtMemorytypeNew(&m_limits, active_uc);
                if (c_mt_opt != null) {
                    const wm_opt = wasmRtMemoryNew(store, c_mt_opt.?, active_uc);
                    wasmRtMemorytypeDelete(c_mt_opt.?, active_uc);
                    if (wm := wm_opt) {
                        unsafe { imp_data[slot_idx] = wasmRtMemoryAsExtern(wm, active_uc); }
                        imp_added += 1;
                        continue;
                    }
                }
                const empty_m = wasmRtExternNewEmpty(store, WASM_EXTERN_MEMORY, active_uc);
                if (empty_m != null) {
                    unsafe { imp_data[slot_idx] = empty_m; }
                    imp_added += 1;
                }
            } else if (imp_t.kind == WASM_KIND_TABLE) {
                if (!wtgIsObj(import_obj) || imp_t.module_name == null || imp_t.name == null) {
                    wtgWasmCopyErr(err_buf[0..256], "Missing import object for imported table");
                    type_err = true;
                    break;
                }
                const mod_ns = unsafe { JS_GetPropertyStr(ctx, import_obj, imp_t.module_name) };
                if (jsIsException(mod_ns)) {
                    js_exc_pending = true;
                    break;
                }
                if (!wtgIsObj(mod_ns)) {
                    JS_FreeValue(ctx, mod_ns);
                    wtgWasmCopyErr(err_buf[0..256], "Missing import module namespace for table");
                    type_err = true;
                    break;
                }
                const imp_val = unsafe { JS_GetPropertyStr(ctx, mod_ns, imp_t.name) };
                JS_FreeValue(ctx, mod_ns);
                if (jsIsException(imp_val)) {
                    js_exc_pending = true;
                    break;
                }
                const tbl_opaque = if (wtgIsObj(imp_val)) JS_GetOpaque(imp_val, wasm_core.g_wasm_table_class_id) else null;
                let tbl_len: usize = 0;
                let tbl_has_max: bool = false;
                let tbl_max: u64 = 0;
                let tbl_is_i64: bool = false;
                let is_valid_tbl: bool = false;
                let tbl_backing_ext: (*WasmExternT)? = null;
                let tbl_use_classic: bool = false;
                if (tbl_opaque != null) {
                    const td = unsafe { @as(*WasmTableObjData, @ptrCast(tbl_opaque.?)) };
                    tbl_len = td.len;
                    tbl_backing_ext = td.backing_ext;
                    tbl_use_classic = td.use_classic;
                    const live_len_v = unsafe { JS_GetPropertyStr(ctx, imp_val, "length") };
                    if (!jsIsUndefined(live_len_v) && !jsIsException(live_len_v)) {
                        let tl_i: i32 = 0;
                        * = JS_ToInt32(ctx, &tl_i, live_len_v);
                        if (tl_i >= 0 && @as(usize, @intCast(tl_i)) > tbl_len) {
                            tbl_len = @as(usize, @intCast(tl_i));
                        }
                    }
                    if (!jsIsException(live_len_v)) JS_FreeValue(ctx, live_len_v) else wtgClearExc(ctx);
                    tbl_has_max = td.has_max;
                    tbl_max = td.max_len;
                    tbl_is_i64 = td.is_i64;
                    is_valid_tbl = true;
                } else if (wtgIsObj(imp_val)) {
                    const tl_prop = unsafe { JS_GetPropertyStr(ctx, imp_val, "__cap_wasm_table_len") };
                    if (!jsIsUndefined(tl_prop) && !jsIsException(tl_prop)) {
                        const live_len_v = unsafe { JS_GetPropertyStr(ctx, imp_val, "length") };
                        let tl_i: i32 = 0;
                        if (!jsIsUndefined(live_len_v) && !jsIsException(live_len_v)) {
                            * = JS_ToInt32(ctx, &tl_i, live_len_v);
                        } else {
                            * = JS_ToInt32(ctx, &tl_i, tl_prop);
                        }
                        if (!jsIsException(live_len_v)) JS_FreeValue(ctx, live_len_v) else wtgClearExc(ctx);
                        tbl_len = if (tl_i >= 0) @as(usize, @intCast(tl_i)) else 0;
                        is_valid_tbl = true;
                    }
                    JS_FreeValue(ctx, tl_prop);
                }
                if (!is_valid_tbl) {
                    JS_FreeValue(ctx, imp_val);
                    wtgWasmCopyErr(err_buf[0..256], "Imported table is not a WebAssembly.Table");
                    link_err = true;
                    break;
                }
                if (use_bin_order) {
                    const bi_tbl = bin_imports[@as(usize, @intCast(ii))];
                    if (tbl_is_i64 != bi_tbl.is_i64) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported table index type");
                        link_err = true;
                        break;
                    }
                    if (tbl_len < @as(usize, bi_tbl.min)) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Imported table is smaller than required minimum");
                        link_err = true;
                        break;
                    }
                    if (bi_tbl.has_max && (!tbl_has_max || tbl_max > @as(u64, bi_tbl.max))) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported table maximum size");
                        link_err = true;
                        break;
                    }
                } else if (imp_t.type_ptr != null) {
                    const tt_raw = unsafe { @as(*WASMTableType, @ptrCast(imp_t.type_ptr.?)) };
                    const req_min = wasmRtTableTypeGetInitSize(tt_raw, active_uc);
                    const req_max = wasmRtTableTypeGetMaxSize(tt_raw, active_uc);
                    if (tbl_len < @as(usize, req_min)) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Imported table is smaller than required minimum");
                        link_err = true;
                        break;
                    }
                    if (req_max < @as(u32, 0x10000) && (!tbl_has_max || tbl_max > @as(u64, req_max))) {
                        JS_FreeValue(ctx, imp_val);
                        wtgWasmCopyErr(err_buf[0..256], "Incompatible imported table maximum size");
                        link_err = true;
                        break;
                    }
                }
                let t_limits = WasmLimitsT{
                    min: @as(u32, @intCast(tbl_len)),
                    max: if (tbl_has_max && tbl_max <= @as(u64, 0xFFFFFFFF)) @as(u32, @intCast(tbl_max)) else @as(u32, 0xFFFFFFFF),
                };
                imp_tables.push(JS_DupValue(ctx, imp_val)) catch {};
                JS_FreeValue(ctx, imp_val);
                if (active_uc == tbl_use_classic) {
                    if (tb_ext := tbl_backing_ext) {
                        const c_ext_opt = wasmRtExternCopy(tb_ext, active_uc);
                        if (c_ext := c_ext_opt) {
                            unsafe { imp_data[slot_idx] = c_ext; }
                            imp_added += 1;
                            continue;
                        }
                    }
                }
                const t_vt_opt = wasmRtValtypeNew(WASM_VALKIND_FUNCREF, active_uc);
                if (t_vt_opt != null) {
                    const c_tt_opt = wasmRtTabletypeNew(t_vt_opt.?, &t_limits, active_uc);
                    if (c_tt_opt != null) {
                        const wt_opt = wasmRtTableNew(store, c_tt_opt.?, null, active_uc);
                        wasmRtTabletypeDelete(c_tt_opt.?, active_uc);
                        if (wt := wt_opt) {
                            unsafe { imp_data[slot_idx] = wasmRtTableAsExtern(wt, active_uc); }
                            imp_added += 1;
                            continue;
                        }
                    } else {
                        wasmRtValtypeDelete(t_vt_opt.?, active_uc);
                    }
                }
                const empty_t = wasmRtExternNewEmpty(store, WASM_EXTERN_TABLE, active_uc);
                if (empty_t != null) {
                    unsafe { imp_data[slot_idx] = empty_t; }
                    imp_added += 1;
                }
            }
        }

        imports.num_elems = imp_added;
        if (!js_exc_pending && !type_err && !link_err) {
            inst_handle = wasmInstantiateModuleWithImports(active_mod_handle, &imports, DEFAULT_WASM_STACK_SIZE, DEFAULT_WASM_HEAP_SIZE, err_buf[0..256]);
            if (inst_handle.isValid()) {
                for (*pmg of pending_mut_globals.items) {
                    if (active_uc) {
                        pmg.wg_copy = wasmRtGlobalCopy(pmg.wg, true);
                    } else {
                        pmg.wg_copy = unsafe { wasm_global_copy(pmg.wg) };
                    }
                }
                if (inst_raw_ok := inst_handle.raw) {
                    for (prg of pending_ref_globals.items) {
                        let ig_buf: [32]u8 = @splat(0);
                        const ig_s = std.fmt.bufPrint(ig_buf[0..31], "__cap_ig_{d}", .{ prg.orig_gidx }) catch continue;
                        ig_buf[ig_s.len] = 0;
                        let ig_inst = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
                        if (wasmRtGetExportGlobalInst(inst_raw_ok, unsafe { @ptrCast(&ig_buf) }, &ig_inst, inst_handle.use_classic)) {
                            const wval_opt = wtgJsToWasmVal(ctx, inst_handle.exec_env, prg.vk, prg.val, inst_handle.use_classic);
                            if (wv_init := wval_opt) {
                                * = wasmInitGlobalValue(ig_inst, wv_init);
                            } else {
                                wtgClearExc(ctx);
                            }
                        }
                    }
                    if (pending_ref_globals.items.len > 0) {
                        const elem_init_fn = inst_handle.lookupFunction("__cap_wasm_elem_init__");
                        if (elem_init_fn != null) {
                            let dummy_a: [1]WasmValT = [ wasmValI32(0) ];
                            let dummy_r: [1]WasmValT = [ wasmValI32(0) ];
                            const a_ptr: [*]WasmValT! = unsafe { @ptrCast(&dummy_a[0]) };
                            const r_ptr: [*]WasmValT! = unsafe { @ptrCast(&dummy_r[0]) };
                            * = inst_handle.call(elem_init_fn, 0, r_ptr, 0, a_ptr);
                        }
                    }
                }
            }
        }
        wasmRtExternVecDelete(&imports, active_uc);
        if (js_exc_pending || type_err || link_err || !inst_handle.isValid()) {
            for (env of env_list.items) {
                wtgFreeWasmImportEnv(JS_GetRuntime(ctx), env);
            }
            env_list.deinit();
            // Keep rewritten_mod alive on runtime trap (!inst_handle.isValid()) because active elem segments
            // may have already written func_obj referencing this module's types into an imported table.
            if ((js_exc_pending || type_err || link_err) && rewritten_mod.isValid()) rewritten_mod.unload(alloc);
            if (js_exc_pending) {
                return jsException();
            }
            if (g_wasm_has_pending_js_exc) {
                g_wasm_has_pending_js_exc = false;
                const exc = g_wasm_pending_js_exc_val;
                g_wasm_pending_js_exc_val = jsUndefined();
                return JS_Throw(ctx, exc);
            }
            const msg = wtgWasmErrBufSlice(err_buf[0..256]);
            const final_msg = if (msg.len > 0) msg else "Failed to instantiate WebAssembly module";
            if (type_err) {
                return webidlThrowTypeError(ctx, final_msg);
            }
            if (!link_err) {
                if (wtgWasmIsStackOverflowMsg(final_msg)) {
                    return webidlThrowRangeError(ctx, final_msg);
                }
                if (wtgWasmIsRuntimeTrapMsg(final_msg)) {
                    return wtgWasmThrowRuntimeError(ctx, final_msg);
                }
            }
            return wtgWasmThrowLinkError(ctx, final_msg);
        }
    } else {
        inst_handle = wasmInstantiateModule(active_mod_handle, DEFAULT_WASM_STACK_SIZE, DEFAULT_WASM_HEAP_SIZE, err_buf[0..256]);
        if (!inst_handle.isValid()) {
            if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
            const msg = wtgWasmErrBufSlice(err_buf[0..256]);
            const final_msg = if (msg.len > 0) msg else "Failed to instantiate WebAssembly module";
            if (wtgWasmIsStackOverflowMsg(final_msg)) {
                return webidlThrowRangeError(ctx, final_msg);
            }
            if (wtgWasmIsRuntimeTrapMsg(final_msg)) {
                return wtgWasmThrowRuntimeError(ctx, final_msg);
            }
            return wtgWasmThrowLinkError(ctx, final_msg);
        }
    }

    const import_envs_owned = env_list.toOwnedSlice() catch [];
    let inst_data = unsafe { alloc.create(WasmInstObjData) } catch {
        for (env of import_envs_owned) {
            wtgFreeWasmImportEnv(JS_GetRuntime(ctx), env);
        }
        if (import_envs_owned.len > 0) unsafe { alloc.free(import_envs_owned); }
        inst_handle.destroy();
        if (rewritten_mod.isValid()) rewritten_mod.unload(alloc);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    mod_data.ref_count += 1;
    inst_data.* = WasmInstObjData{
        handle: inst_handle,
        mod_val: JS_DupValue(ctx, mod),
        mod_data: mod_data,
        rewritten_mod: rewritten_mod,
        import_envs: import_envs_owned,
        exports_obj: jsUndefined(),
    };

    const inst_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_inst_class_id);
    if (jsIsException(inst_obj)) {
        inst_data.handle.destroy();
        if (inst_data.rewritten_mod.isValid()) inst_data.rewritten_mod.unload(alloc);
        for (env of inst_data.import_envs) {
            wtgFreeWasmImportEnv(JS_GetRuntime(ctx), env);
        }
        if (inst_data.import_envs.len > 0) unsafe { alloc.free(inst_data.import_envs); }
        JS_FreeValue(ctx, inst_data.mod_val);
        wtgWasmModRelease(mod_data);
        unsafe { alloc.destroy(inst_data); }
        return inst_obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, inst_obj, proto);
    }
    JS_FreeValue(ctx, proto);
    for (*pmg of pending_mut_globals.items) {
        if (wgc := pmg.wg_copy) {
            pmg.gd.bindings.push(WasmGlobalBinding{
                wg: wgc,
                inst_val: JS_DupValue(ctx, inst_obj),
            }) catch {
                if (active_uc) {
                    wasmRtGlobalDelete(wgc, true);
                } else {
                    unsafe { wasm_global_delete(wgc); }
                }
            };
            pmg.wg_copy = null;
        }
    }
    * = JS_SetOpaque(inst_obj, inst_data);
    unsafe { * = JS_SetPropertyStr(ctx, inst_obj, "_module", JS_DupValue(ctx, mod)); }

    const wasm_fn_ctor_val = unsafe { JS_GetPropertyStr(ctx, wasm, "Function") };
    const wasm_fn_proto_val = if (wtgIsObj(wasm_fn_ctor_val)) unsafe { JS_GetPropertyStr(ctx, wasm_fn_ctor_val, "prototype") } else jsUndefined();
    JS_FreeValue(ctx, wasm_fn_ctor_val);
    defer JS_FreeValue(ctx, wasm_fn_proto_val);

    const exports = unsafe { JS_NewObjectProto(ctx, jsNull()) };
    const inst_raw = inst_data.handle.raw;
    const inst_uc = inst_data.handle.use_classic;
    if (mod_raw != null && inst_raw != null) {
        const exp_count = wasmRtGetExportCount(mod_raw.?, mod_uc);
        const bin_exports = if (mod_data.handle.orig_bytecode.len > 0) wasmParseBinaryExports(alloc, mod_data.handle.orig_bytecode) else [];
        defer if (bin_exports.len > 0) unsafe { alloc.free(bin_exports); }
        let ei: i32 = 0;
        while (ei < exp_count) : (ei += 1) {
            let exp_t = WasmExportT{ name: null, kind: 0, type_ptr: null };
            wasmRtGetExportType(mod_raw.?, ei, &exp_t, mod_uc);
            if (exp_t.name == null) continue;
            const exp_name = unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(exp_t.name))) };
            const real_exp_name: []const u8 = if (bin_exports.len == @as(usize, @intCast(exp_count)))
                bin_exports[@as(usize, @intCast(ei))].name
            else
                exp_name;
            const exp_atom = unsafe { JS_NewAtomLen(ctx, real_exp_name.ptr, real_exp_name.len) };
            defer JS_FreeAtom(ctx, exp_atom);
            const name_js = jsNewString(ctx, exp_name);
            defer JS_FreeValue(ctx, name_js);

            if (exp_t.kind == WASM_KIND_FUNC && exp_t.type_ptr != null) {
                let reused_fn: bool = false;
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (fidx := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 0)) {
                        if (@as(usize, fidx) < imp_funcs.items.len && wtgWasmIsExportedFunc(ctx, imp_funcs.items[fidx])) {
                            * = JS_DefinePropertyValue(ctx, exports, exp_atom, JS_DupValue(ctx, imp_funcs.items[fidx]), JS_PROP_ENUMERABLE);
                            reused_fn = true;
                        }
                    }
                }
                if (reused_fn) continue;
                const ft = unsafe { @as(*WASMFuncType, @ptrCast(exp_t.type_ptr.?)) };
                const p_count = wasmRtFuncTypeGetParamCount(ft, mod_uc);
                const r_count = wasmRtFuncTypeGetResultCount(ft, mod_uc);
                let p_buf = unsafe { alloc.alloc(u8, p_count) } catch continue;
                defer unsafe { alloc.free(p_buf); }
                let r_buf = unsafe { alloc.alloc(u8, r_count) } catch continue;
                defer unsafe { alloc.free(r_buf); }
                let has_unknown_vk: bool = false;
                let pi: u32 = 0;
                while (pi < p_count) : (pi += 1) {
                    const pvk = wasmRtFuncTypeGetParamValkind(ft, pi, mod_uc);
                    if (pvk == 255) has_unknown_vk = true;
                    p_buf[pi] = wtgWasmValKindToAscii(pvk);
                }
                let ri: u32 = 0;
                while (ri < r_count) : (ri += 1) {
                    const rvk = wasmRtFuncTypeGetResultValkind(ft, ri, mod_uc);
                    if (rvk == 255) has_unknown_vk = true;
                    r_buf[ri] = wtgWasmValKindToAscii(rvk);
                }
                let ref_spec_buf: []u8 = [];
                defer if (ref_spec_buf.len > 0) unsafe { alloc.free(ref_spec_buf); }
                let fn_name_buf: [32]u8 = @splat(0);
                let fn_name_c: [*:0]const u8 = unsafe { @ptrCast(exp_t.name) };
                let builtin_magic: i32 = -1;
                let fwd_imp_fn = jsUndefined();
                let has_fwd_imp: bool = false;
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (fidx := wasmFindExportFuncIndex(mod_data.handle.orig_bytecode, real_exp_name)) {
                        if (mod_data.builtin_js_string) {
                            builtin_magic = wtgWasmFindForwardedJsStringBuiltin(alloc, mod_data.handle.orig_bytecode, fidx);
                        }
                        if (has_unknown_vk) {
                            const p_raw_opt: ([]u8)? = unsafe { alloc.alloc(u8, p_count) } catch null;
                            if (p_raw := p_raw_opt) {
                                defer if (p_raw.len > 0) unsafe { alloc.free(p_raw); }
                                const r_raw_opt: ([]u8)? = unsafe { alloc.alloc(u8, r_count) } catch null;
                                if (r_raw := r_raw_opt) {
                                    defer if (r_raw.len > 0) unsafe { alloc.free(r_raw); }
                                    if (wasmGetFuncSigKindsByIndex(alloc, mod_data.handle.orig_bytecode, fidx, p_raw, r_raw)) {
                                        let kpi: usize = 0;
                                        while (kpi < p_raw.len) : (kpi += 1) {
                                            p_buf[kpi] = wtgWasmValKindToAscii(p_raw[kpi]);
                                        }
                                        let kri: usize = 0;
                                        while (kri < r_raw.len) : (kri += 1) {
                                            r_buf[kri] = wtgWasmValKindToAscii(r_raw[kri]);
                                        }
                                    }
                                }
                            }
                        }
                        if (p_count > 0) {
                            let need_ref_spec = has_unknown_vk;
                            if (!need_ref_spec) {
                                let rsi: usize = 0;
                                while (rsi < p_buf.len) : (rsi += 1) {
                                    const ch = p_buf[rsi];
                                    if (ch == 'e' || ch == 'r' || ch == 'a' || ch == 'j') {
                                        need_ref_spec = true;
                                        break;
                                    }
                                }
                            }
                            if (need_ref_spec) {
                                ref_spec_buf = wasmGetFuncRefSpecByIndex(alloc, mod_data.handle.orig_bytecode, fidx);
                            }
                        }
                        if (builtin_magic < 0 && wtgIsObj(import_obj)) {
                            let has_ref_sig: bool = has_unknown_vk;
                            if (!has_ref_sig) {
                                let sp: usize = 0;
                                while (sp < p_buf.len) : (sp += 1) {
                                    if (p_buf[sp] == 'e' || p_buf[sp] == 'a') { has_ref_sig = true; break; }
                                }
                            }
                            if (!has_ref_sig) {
                                let sr: usize = 0;
                                while (sr < r_buf.len) : (sr += 1) {
                                    if (r_buf[sr] == 'e' || r_buf[sr] == 'a') { has_ref_sig = true; break; }
                                }
                            }
                            if (has_ref_sig) {
                                const fwd_fi = wtgWasmFindForwardedImportIndex(alloc, mod_data.handle.orig_bytecode, fidx, p_count);
                                if (fwd_fi >= 0) {
                                    const bi_list = wasmParseBinaryImports(alloc, mod_data.handle.orig_bytecode);
                                    defer if (bi_list.len > 0) unsafe { alloc.free(bi_list); }
                                    let cur_fi: i32 = 0;
                                    for (bi of bi_list) {
                                        if (bi.kind != 0) continue;
                                        if (cur_fi == fwd_fi) {
                                            const mn_z = wtgDupeZ(alloc, bi.module_name) catch "";
                                            const fn_z = wtgDupeZ(alloc, bi.name) catch "";
                                            defer if (mn_z.len > 0) unsafe { alloc.free(mn_z); }
                                            defer if (fn_z.len > 0) unsafe { alloc.free(fn_z); }
                                            if (mn_z.len > 0 && fn_z.len > 0) {
                                                const m_ns = unsafe { JS_GetPropertyStr(ctx, import_obj, @ptrCast(mn_z.ptr)) };
                                                if (wtgIsObj(m_ns)) {
                                                    const cand = unsafe { JS_GetPropertyStr(ctx, m_ns, @ptrCast(fn_z.ptr)) };
                                                    if (JS_IsFunction(ctx, cand)) {
                                                        fwd_imp_fn = cand;
                                                        has_fwd_imp = true;
                                                    } else {
                                                        JS_FreeValue(ctx, cand);
                                                    }
                                                }
                                                JS_FreeValue(ctx, m_ns);
                                            }
                                            break;
                                        }
                                        cur_fi += 1;
                                    }
                                }
                            }
                        }
                        const idx_s = std.fmt.bufPrint(fn_name_buf[0..31], "{d}", .{ fidx }) catch "";
                        if (idx_s.len > 0) {
                            fn_name_buf[idx_s.len] = 0;
                            fn_name_c = unsafe { @ptrCast(&fn_name_buf[0]) };
                        }
                    }
                }
                defer if (has_fwd_imp) JS_FreeValue(ctx, fwd_imp_fn);
                const pk_js = jsNewString(ctx, p_buf);
                defer JS_FreeValue(ctx, pk_js);
                const rk_js = jsNewString(ctx, r_buf);
                defer JS_FreeValue(ctx, rk_js);
                const rs_js = if (ref_spec_buf.len > 0) jsNewString(ctx, ref_spec_buf) else jsUndefined();
                defer if (ref_spec_buf.len > 0) JS_FreeValue(ctx, rs_js);
                let fdata: [5]JSValue = [ inst_obj, name_js, pk_js, rk_js, rs_js ];
                let fwd_data: [1]JSValue = [ fwd_imp_fn ];
                const fwd_magic: i32 = if (r_buf.len == 1 && r_buf[0] == 'i') 1 else 0;
                const fn_obj = if (builtin_magic >= 0)
                    unsafe { JS_NewCFunctionData2(ctx, wtgWasmJsStringBuiltinCall, fn_name_c, @as(i32, @intCast(p_count)), builtin_magic, 0, @ptrCast(&fdata[0])) }
                else if (has_fwd_imp)
                    unsafe { JS_NewCFunctionData2(ctx, wtgWasmForwardedImportCall, fn_name_c, @as(i32, @intCast(p_count)), fwd_magic, 1, @ptrCast(&fwd_data[0])) }
                else
                    unsafe { JS_NewCFunctionData2(ctx, wtgWasmExportFuncCall, fn_name_c, @as(i32, @intCast(p_count)), 0, 5, @ptrCast(&fdata[0])) };
                if (wtgIsObj(wasm_fn_proto_val)) {
                    * = JS_SetPrototype(ctx, fn_obj, wasm_fn_proto_val);
                }
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, fn_obj, "__cap_wasm_inst", JS_DupValue(ctx, inst_obj), 0);
                    * = JS_DefinePropertyValueStr(ctx, fn_obj, "__cap_wasm_name", JS_DupValue(ctx, name_js), 0);
                    * = JS_DefinePropertyValueStr(ctx, fn_obj, "__cap_wasm_pk", JS_DupValue(ctx, pk_js), 0);
                    * = JS_DefinePropertyValueStr(ctx, fn_obj, "__cap_wasm_rk", JS_DupValue(ctx, rk_js), 0);
                }
                * = JS_DefinePropertyValue(ctx, exports, exp_atom, fn_obj, JS_PROP_ENUMERABLE);
            } else if (exp_t.kind == WASM_KIND_MEMORY) {
                let reused_mem: bool = false;
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (midx := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 2)) {
                        if (@as(usize, midx) < imp_mems.items.len) {
                            const reused_mem_val = imp_mems.items[midx];
                            if (mem_op := JS_GetOpaque(reused_mem_val, wasm_core.g_wasm_mem_class_id)) {
                                if (wm := unsafe { inst_data.handle.lookupMemory(@as([*:0]const u8, @ptrCast(exp_t.name))) }) {
                                    let md = unsafe { @as(*WasmMemoryData, @ptrCast(mem_op)) };
                                    md.wamr_mem = wm;
                                    md.use_classic = inst_uc;
                                    md.pages = wtgWasmMemCurPages(wm, inst_uc);
                                }
                            }
                            * = JS_DefinePropertyValue(ctx, exports, exp_atom, JS_DupValue(ctx, reused_mem_val), JS_PROP_ENUMERABLE);
                            reused_mem = true;
                        }
                    }
                }
                if (reused_mem) continue;
                const wm_opt = unsafe { inst_data.handle.lookupMemory(@as([*:0]const u8, @ptrCast(exp_t.name))) };
                if (wm := wm_opt) {
                    let exported_ext: (*WasmExternT)? = null;
                    if (c_inst := inst_data.handle.c_inst) {
                        let c_exports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                        wasmRtInstanceExports(c_inst, &c_exports, inst_uc);
                        const eidx_u: usize = @as(usize, @intCast(ei));
                        if (eidx_u < c_exports.num_elems && c_exports.data != null) {
                            const exp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(c_exports.data.?)) };
                            if (src_ext := unsafe { exp_data[eidx_u] }) {
                                exported_ext = wasmRtExternCopy(src_ext, inst_uc);
                            }
                        }
                        wasmRtExternVecDelete(&c_exports, inst_uc);
                    }
                    const mem_lim_opt = if (mod_data.handle.orig_bytecode.len > 0) wasmFindExportLimits(mod_data.handle.orig_bytecode, real_exp_name, 2) else null;
                    const exp_mem_is_i64: bool = if (ml := mem_lim_opt) ml.is_i64 else false;
                    const mem_obj = wtgWasmWrapMemory(ctx, inst_obj, wm, inst_uc, exported_ext, exp_mem_is_i64);
                    if (!jsIsException(mem_obj)) {
                        if (ml := mem_lim_opt) {
                            const mem_op = JS_GetOpaque(mem_obj, wasm_core.g_wasm_mem_class_id);
                            if (mem_op != null) {
                                let md = unsafe { @as(*WasmMemoryData, @ptrCast(mem_op.?)) };
                                md.has_max = ml.has_max;
                                if (ml.has_max) {
                                    md.max_pages = if (ml.max > @as(u64, WASM_MAX_PAGES)) WASM_MAX_PAGES else @as(u32, @intCast(ml.max));
                                }
                            }
                        }
                        * = JS_DefinePropertyValue(ctx, exports, exp_atom, mem_obj, JS_PROP_ENUMERABLE);
                    } else {
                        if (e := exported_ext) {
                            wasmRtExternDelete(e, inst_uc);
                        }
                        wtgClearExc(ctx);
                    }
                }
            } else if (exp_t.kind == WASM_KIND_GLOBAL) {
                let reused_g: bool = false;
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (gidx := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 3)) {
                        if (@as(usize, gidx) < imp_globals.items.len && wtgIsObj(imp_globals.items[gidx])) {
                            const ig_val = imp_globals.items[gidx];
                            * = JS_DefinePropertyValue(ctx, exports, exp_atom, JS_DupValue(ctx, ig_val), JS_PROP_ENUMERABLE);
                            reused_g = true;
                        }
                    }
                }
                if (reused_g) continue;
                wtgEnsureWasmGlobalClass(ctx);
                const g_obj = JS_NewObject(ctx);
                const g_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_global_class_id);
                if (wtgIsObj(g_proto)) {
                    * = JS_SetPrototype(ctx, g_obj, g_proto);
                }
                JS_FreeValue(ctx, g_proto);
                let gdata: [2]JSValue = [ inst_obj, name_js ];
                const getter = unsafe { JS_NewCFunctionData2(ctx, wtgWasmGlobalGetValue, "get value", 0, 0, 2, @ptrCast(&gdata[0])) };
                const setter = unsafe { JS_NewCFunctionData2(ctx, wtgWasmGlobalSetValue, "set value", 1, 0, 2, @ptrCast(&gdata[0])) };
                const atom = JS_NewAtom(ctx, "value");
                * = JS_DefinePropertyGetSet(ctx, g_obj, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                JS_FreeAtom(ctx, atom);
                const valof_fn = unsafe { JS_NewCFunctionData2(ctx, wtgWasmGlobalGetValue, "valueOf", 0, 0, 2, @ptrCast(&gdata[0])) };
                unsafe { * = JS_DefinePropertyValueStr(ctx, g_obj, "valueOf", valof_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                let egi = WasmGlobalInstT{ kind: 0, is_mutable: false, global_data: null };
                if (wasmRtGetExportGlobalInst(inst_raw.?, unsafe { @as([*:0]const u8, @ptrCast(exp_t.name)) }, &egi, inst_uc)) {
                    let exp_gk: u8 = egi.kind;
                    let exp_ref = WasmGlobalRefInfo{ is_ref: false, nullable: true, heap_type: 0 };
                    if (mod_data.handle.orig_bytecode.len > 0) {
                        if (gidx_k := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 3)) {
                            if (exp_gk == 0) {
                                exp_gk = wtgWasmResolveGlobalKindFromBytecode(mod_data.handle.orig_bytecode, gidx_k, exp_gk);
                            }
                            exp_ref = wtgWasmResolveGlobalRefInfo(mod_data.handle.orig_bytecode, gidx_k);
                        }
                    }
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_global_kind", jsInt(@as(i32, exp_gk)), 0);
                        * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_global_mut", jsBool(egi.is_mutable), 0);
                        if (exp_ref.is_ref) {
                            * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_global_ref_null", jsBool(exp_ref.nullable), 0);
                            * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_global_heap_type", jsInt(exp_ref.heap_type), 0);
                        }
                        * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_inst", JS_DupValue(ctx, inst_obj), 0);
                        * = JS_DefinePropertyValueStr(ctx, g_obj, "__cap_wasm_name", JS_DupValue(ctx, name_js), 0);
                    }
                }
                * = JS_DefinePropertyValue(ctx, exports, exp_atom, g_obj, JS_PROP_ENUMERABLE);
            } else if (exp_t.kind == WASM_KIND_TABLE) {
                let reused_t: bool = false;
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (tidx := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 1)) {
                        if (@as(usize, tidx) < imp_tables.items.len) {
                            const reused_tbl_val = imp_tables.items[tidx];
                            let eti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
                            if (wasmRtGetExportTableInst(inst_raw.?, unsafe { @as([*:0]const u8, @ptrCast(exp_t.name)) }, &eti, inst_uc)) {
                                unsafe {
                                    * = JS_DefinePropertyValueStr(ctx, reused_tbl_val, "__cap_wasm_live_inst", JS_DupValue(ctx, inst_obj), 0);
                                    * = JS_DefinePropertyValueStr(ctx, reused_tbl_val, "__cap_wasm_live_name", JS_DupValue(ctx, name_js), 0);
                                }
                            }
                            * = JS_DefinePropertyValue(ctx, exports, exp_atom, JS_DupValue(ctx, reused_tbl_val), JS_PROP_ENUMERABLE);
                            reused_t = true;
                        }
                    }
                }
                if (reused_t) continue;
                wtgEnsureWasmTableClass(ctx);
                const t_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_table_class_id);
                const t_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_table_class_id);
                if (wtgIsObj(t_proto)) {
                    * = JS_SetPrototype(ctx, t_obj, t_proto);
                }
                JS_FreeValue(ctx, t_proto);
                let eti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
                const has_eti = wasmRtGetExportTableInst(inst_raw.?, unsafe { @as([*:0]const u8, @ptrCast(exp_t.name)) }, &eti, inst_uc);
                let exported_ext: (*WasmExternT)? = null;
                if (c_inst := inst_data.handle.c_inst) {
                    let c_exports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                    wasmRtInstanceExports(c_inst, &c_exports, inst_uc);
                    const eidx_u: usize = @as(usize, @intCast(ei));
                    if (eidx_u < c_exports.num_elems && c_exports.data != null) {
                        const exp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(c_exports.data.?)) };
                        if (src_ext := unsafe { exp_data[eidx_u] }) {
                            exported_ext = wasmRtExternCopy(src_ext, inst_uc);
                        }
                    }
                    wasmRtExternVecDelete(&c_exports, inst_uc);
                }
                const td_opt: (*WasmTableObjData)? = unsafe { alloc.create(WasmTableObjData) } catch null;
                if (td := td_opt) {
                    const tbl_lim_opt = if (mod_data.handle.orig_bytecode.len > 0) wasmFindExportLimits(mod_data.handle.orig_bytecode, real_exp_name, 1) else null;
                    let has_max_v: bool = has_eti && eti.max_size < @as(u32, 0xFFFFFFFF);
                    let max_len_v: u64 = if (has_max_v) @as(u64, eti.max_size) else 0;
                    let tbl_i64_v: bool = false;
                    if (tl := tbl_lim_opt) {
                        tbl_i64_v = tl.is_i64;
                        has_max_v = tl.has_max;
                        max_len_v = if (tl.has_max) tl.max else 0;
                    }
                    td.* = WasmTableObjData{
                        elems: null,
                        len: if (has_eti) @as(usize, eti.cur_size) else 0,
                        cap: 0,
                        max_len: max_len_v,
                        has_max: has_max_v,
                        is_i64: tbl_i64_v,
                        is_externref: has_eti && eti.elem_kind == WASM_VALKIND_EXTERNREF,
                        backing_inst: null,
                        backing_mod: null,
                        backing_ext: exported_ext,
                        use_classic: inst_uc,
                    };
                    * = JS_SetOpaque(t_obj, td);
                } else if (e := exported_ext) {
                    wasmRtExternDelete(e, inst_uc);
                }
                let tdata: [2]JSValue = [ inst_obj, name_js ];
                const len_getter = unsafe { JS_NewCFunctionData2(ctx, wtgWasmTableGetLength, "get length", 0, 0, 2, @ptrCast(&tdata[0])) };
                const atom = JS_NewAtom(ctx, "length");
                * = JS_DefinePropertyGetSet(ctx, t_obj, atom, len_getter, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                JS_FreeAtom(ctx, atom);
                const get_fn = unsafe { JS_NewCFunctionData2(ctx, wtgWasmTableGet, "get", 1, 0, 2, @ptrCast(&tdata[0])) };
                unsafe { * = JS_SetPropertyStr(ctx, t_obj, "get", get_fn); }
                if (mod_data.handle.orig_bytecode.len > 0) {
                    if (tidx_i31 := wasmFindExportIndex(mod_data.handle.orig_bytecode, real_exp_name, 1)) {
                        if (wtgWasmResolveTableIsI31(mod_data.handle.orig_bytecode, tidx_i31)) {
                            unsafe { * = JS_DefinePropertyValueStr(ctx, t_obj, "__cap_wasm_table_elem_ht", jsInt(-20), 0); }
                            const set_fn = unsafe { JS_NewCFunctionData2(ctx, wtgWasmTableSet, "set", 1, 0, 2, @ptrCast(&tdata[0])) };
                            unsafe { * = JS_SetPropertyStr(ctx, t_obj, "set", set_fn); }
                        }
                    }
                }
                if (has_eti) {
                    unsafe { * = JS_DefinePropertyValueStr(ctx, t_obj, "__cap_wasm_table_len", jsInt(@as(i32, @intCast(eti.cur_size))), 0); }
                }
                * = JS_DefinePropertyValue(ctx, exports, exp_atom, t_obj, JS_PROP_ENUMERABLE);
            }
        }
        // Export WebAssembly.Tag objects (kind == 4) omitted by WAMR wasm_module_exports.
        for (be of bin_exports) {
            if (be.kind != 4) continue;
            let tag_rec_out = WasmTagRecOut{ rec_idx: 0, rec_bytes: [] };
            if (params := wtgWasmResolveTagParamsFromBytecode(alloc, mod_data.handle.orig_bytecode, be.index, &tag_rec_out)) {
                const tag_d_opt = unsafe { alloc.create(WasmTagObjData) } catch null;
                if (td := tag_d_opt) {
                    td.* = WasmTagObjData{ params: params, rec_idx: tag_rec_out.rec_idx, rec_bytes: tag_rec_out.rec_bytes };
                    wtgEnsureWasmTagClass(ctx);
                    const tag_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_tag_class_id);
                    if (!jsIsException(tag_obj)) {
                        * = JS_SetOpaque(tag_obj, td);
                        const tag_atom = unsafe { JS_NewAtomLen(ctx, be.name.ptr, be.name.len) };
                        * = JS_DefinePropertyValue(ctx, exports, tag_atom, tag_obj, JS_PROP_ENUMERABLE);
                        JS_FreeAtom(ctx, tag_atom);
                    } else {
                        if (params.len > 0) unsafe { alloc.free(params); }
                        if (tag_rec_out.rec_bytes.len > 0) unsafe { alloc.free(tag_rec_out.rec_bytes); }
                        unsafe { alloc.destroy(td); }
                    }
                } else {
                    if (params.len > 0) unsafe { alloc.free(params); }
                    if (tag_rec_out.rec_bytes.len > 0) unsafe { alloc.free(tag_rec_out.rec_bytes); }
                }
            }
        }
    }
    unsafe { * = JS_PreventExtensions(ctx, exports); }
    inst_data.exports_obj = exports;
    return inst_obj;
}

pub fn wtgEnsureWasmInstClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_inst_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_inst_class_id);
    }
    let inst_def = JSClassDef{
        class_name: "WebAssembly.Instance",
        finalizer: wtgWasmInstFinalizer,
        gc_mark: wtgWasmInstGcMark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_inst_class_id, &inst_def);
}

