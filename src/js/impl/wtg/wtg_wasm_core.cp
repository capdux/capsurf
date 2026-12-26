// src/js/impl/wtg/wtg_wasm_core.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_SetPrototype,
    JS_Call,
    JS_CallConstructor,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_Throw,
    JS_NewError,
    JS_IsArray,
    JS_IsFunction,
    JS_Eval,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    jsInt,
    jsFloat,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlThrowTypeError } from "../../webidl_runtime.cp";
import { ManagedVec } from "cap:col";
import {
    WASM_VALKIND_I32,
    WASM_VALKIND_I64,
    WASM_VALKIND_F32,
    WASM_VALKIND_F64,
    WASM_VALKIND_V128,
    WASM_VALKIND_EXTERNREF,
    WASM_VALKIND_FUNCREF,
    WASM_VALKIND_ANYREF,
    WASM_VALKIND_I31REF,
    WASMMemoryInstance,
    WASMModuleCommon,
    WasmInstanceT,
    WASMExecEnv,
    WasmValT,
    WasmGlobalT,
    WasmExternT,
    WasmTrapT,
    WasmExternVecT,
    WasmModuleHandle,
    WasmInstanceHandle,
    DEFAULT_WASM_STACK_SIZE,
    DEFAULT_WASM_HEAP_SIZE,
    wasmRtStore,
    wasmRtClassicStore,
    wasmRtMemoryGetCurPageCount,
    wasmRtMemoryGetBytesPerPage,
    wasmRtExternCopy,
    wasmRtExternVecDelete,
    wasmRtInstanceExports,
    wasmValI32,
    wasmValI64,
    wasmValF32,
    wasmValF64,
    wasmValRef,
    wasmValAsI32,
    wasmValAsI64,
    wasmValAsF32,
    wasmValAsF64,
    wasmRtClassicLoad,
    wasmRtClassicUnload,
    wasmRtInstanceNewWithArgs,
    wasmRtInstanceDelete,
    wasmRtTrapDelete,
    wasmRtLookupMemory,
    wasmReadUleb32,
    wasmParseBinaryImports,
    wasm_extern_vec_delete,
    wasm_runtime_load,
    wasm_runtime_unload,
    wasm_runtime_lookup_memory,
    wasm_instance_new_with_args,
    wasm_instance_delete,
    wasm_instance_exports,
    wasm_extern_copy,
    wasm_trap_delete,
    wasmRtExternrefObjNew,
    wasmRtExternrefObjToInternalObj,
    wasmRtObjIsExternrefObj,
    wasmRtAnyrefObjNew,
    wasmRtAnyrefObjGetValue,
    wasmRtObjIsAnyrefObj,
    wasmRtObjIsFuncObj,
    wasmRtObjIsI31Obj,
    wasmRtObjIsArrayObj,
    wasmRtObjIsStructObj,
    wasmRtObjIsEqObj,
    wasmRtObjIsInstanceOfTypeIdx,
    wasmRtGetModuleFromInst,
    wasmRtI31ObjNew,
    wasmRtI31ObjGetValue,
} from "../../wasm_rt.cp";
import {
    JS_NewBigInt64,
    JS_ToBigInt64,
    wtgClearExc,
    wtgIsBigInt,
    wtgIsNumber,
    wtgIsObj,
    wtgToJsString,
    wtgToSlice,
} from "./wtg_common.cp";

pub let g_wasm_mod_class_id: u32 = 0;

pub let g_wasm_inst_class_id: u32 = 0;

pub struct WasmModObjData {
    handle: WasmModuleHandle;
    ref_count: u32;
    builtin_js_string: bool;
    has_imported_string_constants: bool;
    imported_string_constants: []u8;
}

pub let g_wasm_jspi_depth: u32 = 0;

pub struct WasmImportFuncEnv {
    ctx: *JSContext;
    js_fn: JSValue;
    target_inst_val: JSValue;
    target_func_name: []u8;
    p_kinds: []u8;
    r_kinds: []u8;
    orig_p_kinds: []u8;
    orig_r_kinds: []u8;
    has_v128: bool;
    is_suspending: bool;
}

pub struct WasmInstObjData {
    handle: WasmInstanceHandle;
    mod_val: JSValue;
    mod_data: (*WasmModObjData)?;
    rewritten_mod: WasmModuleHandle;
    import_envs: []const (*WasmImportFuncEnv);
    exports_obj: JSValue;
}

pub fn wtgWasmModRelease(data: *WasmModObjData) {
    if (data.ref_count > 1) {
        data.ref_count -= 1;
        return;
    }
    data.ref_count = 0;
    if (data.imported_string_constants.len > 0) {
        unsafe { std.heap.c_allocator.free(data.imported_string_constants); }
        data.imported_string_constants = [];
    }
    data.handle.unload(std.heap.c_allocator);
    unsafe { std.heap.c_allocator.destroy(data); }
}

pub fn wtgWasmCopyErr(err_buf: []u8, msg: []const u8) {
    if (err_buf.len == 0) return;
    const n = @min(msg.len, err_buf.len - 1);
    if (n > 0) @memcpy(err_buf[0..n], msg[0..n]);
    err_buf[n] = 0;
}

pub fn wtgFreeWasmImportEnv(rt: *JSRuntime, env: *WasmImportFuncEnv) {
    const alloc = std.heap.c_allocator;
    JS_FreeValueRT(rt, env.js_fn);
    JS_FreeValueRT(rt, env.target_inst_val);
    if (env.target_func_name.len > 0) unsafe { alloc.free(env.target_func_name); }
    if (env.p_kinds.len > 0) unsafe { alloc.free(env.p_kinds); }
    if (env.r_kinds.len > 0) unsafe { alloc.free(env.r_kinds); }
    if (env.orig_p_kinds.len > 0) unsafe { alloc.free(env.orig_p_kinds); }
    if (env.orig_r_kinds.len > 0) unsafe { alloc.free(env.orig_r_kinds); }
    unsafe { alloc.destroy(env); }
}

pub fn wtgWasmIsExportedFunc(ctx: *JSContext, val: JSValue): bool {
    if (!JS_IsFunction(ctx, val)) return false;
    const p1 = unsafe { JS_GetPropertyStr(ctx, val, "__cap_wasm_inst") };
    const is_exp = !jsIsUndefined(p1);
    JS_FreeValue(ctx, p1);
    if (is_exp) return true;
    const p2 = unsafe { JS_GetPropertyStr(ctx, val, "__cap_wasm_is_func") };
    const is_wf = !jsIsUndefined(p2);
    JS_FreeValue(ctx, p2);
    return is_wf;
}

pub fn wtgWasmErrBufSlice(buf: []const u8): []const u8 {
    let i: usize = 0;
    while (i < buf.len && buf[i] != 0) : (i += 1) {}
    return buf[0..i];
}

pub fn wtgWasmExtractBytes(ctx: *JSContext, alloc: std.mem.Allocator, buf: JSValue): ([]u8)? {
    if (!wtgIsObj(buf)) return null;
    let ab_len: usize = 0;
    const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, buf);
    if (ab_ptr != null) {
        const out = unsafe { alloc.alloc(u8, ab_len) } catch return null;
        if (ab_len > 0) unsafe { @memcpy(out, ab_ptr.?[0..ab_len]); }
        return out;
    }
    wtgClearExc(ctx);

    let byte_off: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const ta_ab = JS_GetTypedArrayBuffer(ctx, buf, &byte_off, &byte_len, &bpe);
    if (!jsIsException(ta_ab) && !jsIsUndefined(ta_ab)) {
        defer JS_FreeValue(ctx, ta_ab);
        let full_len: usize = 0;
        const full_ptr = JS_GetArrayBuffer(ctx, &full_len, ta_ab);
        if (full_ptr != null && byte_off + byte_len <= full_len) {
            const out = unsafe { alloc.alloc(u8, byte_len) } catch return null;
            if (byte_len > 0) unsafe { @memcpy(out, full_ptr.?[byte_off..(byte_off + byte_len)]); }
            return out;
        }
    } else {
        wtgClearExc(ctx);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    const is_view = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
    defer JS_FreeValue(ctx, is_view);
    if (JS_IsFunction(ctx, is_view)) {
        const v_args: [1]JSValue = [ buf ];
        const iv_res = unsafe { JS_Call(ctx, is_view, ab_ctor, 1, @ptrCast(&v_args[0])) };
        const is_v = jsToBool(ctx, iv_res);
        JS_FreeValue(ctx, iv_res);
        if (is_v) {
            const inner_buf = unsafe { JS_GetPropertyStr(ctx, buf, "buffer") };
            defer JS_FreeValue(ctx, inner_buf);
            let ib_len: usize = 0;
            const ib_ptr = JS_GetArrayBuffer(ctx, &ib_len, inner_buf);
            if (ib_ptr != null) {
                let off_v: i32 = 0;
                let len_v: i32 = 0;
                const ov = unsafe { JS_GetPropertyStr(ctx, buf, "byteOffset") };
                const lv = unsafe { JS_GetPropertyStr(ctx, buf, "byteLength") };
                * = JS_ToInt32(ctx, &off_v, ov);
                * = JS_ToInt32(ctx, &len_v, lv);
                JS_FreeValue(ctx, ov);
                JS_FreeValue(ctx, lv);
                const off_u: usize = if (off_v >= 0) @intCast(off_v) else 0;
                const len_u: usize = if (len_v >= 0) @intCast(len_v) else 0;
                if (off_u + len_u <= ib_len) {
                    const out = unsafe { alloc.alloc(u8, len_u) } catch return null;
                    if (len_u > 0) unsafe { @memcpy(out, ib_ptr.?[off_u..(off_u + len_u)]); }
                    return out;
                }
            }
        }
    }
    return null;
}

pub @c fn wtgWasmErrCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const err_name = unsafe { func_data[0] };
    const e = JS_NewError(ctx);
    if (argc > 0 && !jsIsUndefined(unsafe { argv[0] })) {
        const msg = wtgToJsString(ctx, unsafe { argv[0] });
        if (!jsIsException(msg)) {
            unsafe { * = JS_SetPropertyStr(ctx, e, "message", msg); }
        } else {
            wtgClearExc(ctx);
        }
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, e, proto);
    }
    JS_FreeValue(ctx, proto);
    unsafe { * = JS_SetPropertyStr(ctx, e, "name", JS_DupValue(ctx, err_name)); }
    return e;
}

pub fn wtgWasmThrowNamedError(ctx: *JSContext, err_name: []const u8, msg: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    let name_buf: [32]u8 = @splat(0);
    const nlen = @min(err_name.len, 31);
    if (nlen > 0) @memcpy(name_buf[0..nlen], err_name[0..nlen]);
    const ctor = unsafe { JS_GetPropertyStr(ctx, wasm, @ptrCast(&name_buf[0])) };
    defer JS_FreeValue(ctx, ctor);
    const mv = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, mv);
    if (JS_IsFunction(ctx, ctor)) {
        const args: [1]JSValue = [ mv ];
        const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(err_obj)) {
            return JS_Throw(ctx, err_obj);
        }
        wtgClearExc(ctx);
    }
    return webidlThrowTypeError(ctx, msg);
}

pub fn wtgWasmThrowCompileError(ctx: *JSContext, msg: []const u8): JSValue {
    return wtgWasmThrowNamedError(ctx, "CompileError", msg);
}

pub fn wtgWasmThrowLinkError(ctx: *JSContext, msg: []const u8): JSValue {
    return wtgWasmThrowNamedError(ctx, "LinkError", msg);
}

pub fn wtgWasmThrowRuntimeError(ctx: *JSContext, msg: []const u8): JSValue {
    return wtgWasmThrowNamedError(ctx, "RuntimeError", msg);
}

pub fn wtgWasmIsStackOverflowMsg(msg: []const u8): bool {
    return std.mem.indexOf(u8, msg, "stack overflow") != null
        || std.mem.indexOf(u8, msg, "call stack exhausted") != null;
}

pub fn wtgWasmIsRuntimeTrapMsg(msg: []const u8): bool {
    return std.mem.indexOf(u8, msg, "Exception:") != null
        || std.mem.indexOf(u8, msg, "out of bounds memory access") != null
        || std.mem.indexOf(u8, msg, "out of bounds table access") != null
        || std.mem.indexOf(u8, msg, "unreachable") != null
        || std.mem.indexOf(u8, msg, "integer divide by zero") != null
        || std.mem.indexOf(u8, msg, "integer overflow") != null
        || std.mem.indexOf(u8, msg, "invalid conversion to integer") != null
        || std.mem.indexOf(u8, msg, "uninitialized element") != null
        || std.mem.indexOf(u8, msg, "undefined element") != null
        || std.mem.indexOf(u8, msg, "indirect call type mismatch") != null
        || std.mem.indexOf(u8, msg, "null function reference") != null
        || std.mem.indexOf(u8, msg, "null reference") != null
        || std.mem.indexOf(u8, msg, "Wasm trap") != null;
}

pub fn wtgWasmValKindToAscii(vk: u8): u8 {
    if (vk == WASM_VALKIND_I32) return 'i';
    if (vk == WASM_VALKIND_I64) return 'I';
    if (vk == WASM_VALKIND_F32) return 'f';
    if (vk == WASM_VALKIND_F64) return 'F';
    if (vk == WASM_VALKIND_V128) return 'v';
    if (vk == WASM_VALKIND_EXTERNREF) return 'e';
    if (vk == WASM_VALKIND_FUNCREF) return 'r';
    if (vk == WASM_VALKIND_ANYREF) return 'a';
    if (vk == WASM_VALKIND_I31REF) return 'j';
    return 'i';
}

pub fn wtgWasmAsciiToValKind(ch: u8): u8 {
    if (ch == 'i') return WASM_VALKIND_I32;
    if (ch == 'I') return WASM_VALKIND_I64;
    if (ch == 'f') return WASM_VALKIND_F32;
    if (ch == 'F') return WASM_VALKIND_F64;
    if (ch == 'v') return WASM_VALKIND_V128;
    if (ch == 'e') return WASM_VALKIND_EXTERNREF;
    if (ch == 'r') return WASM_VALKIND_FUNCREF;
    if (ch == 'a') return WASM_VALKIND_ANYREF;
    if (ch == 'j') return WASM_VALKIND_I31REF;
    return ch;
}

@c fn wtgWasmFuncrefStub(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

fn wtgWasmGetExternrefTable(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    if (!wtgIsObj(wasm)) return jsUndefined();
    const existing = unsafe { JS_GetPropertyStr(ctx, wasm, "__externrefs") };
    if (JS_IsArray(existing)) return existing;
    JS_FreeValue(ctx, existing);
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return jsUndefined();
    * = JS_SetPropertyUint32(ctx, arr, 0, jsNull());
    unsafe { * = JS_DefinePropertyValueStr(ctx, wasm, "__externrefs", JS_DupValue(ctx, arr), 0); }
    return arr;
}

fn wtgWasmInternExternref(ctx: *JSContext, val: JSValue): usize {
    const tbl = wtgWasmGetExternrefTable(ctx);
    if (!JS_IsArray(tbl)) {
        JS_FreeValue(ctx, tbl);
        return 0;
    }
    defer JS_FreeValue(ctx, tbl);
    const len_v = unsafe { JS_GetPropertyStr(ctx, tbl, "length") };
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    JS_FreeValue(ctx, len_v);
    let len_u: u32 = if (len_i > 0) @as(u32, @intCast(len_i)) else 0;
    if (len_u == 0) {
        * = JS_SetPropertyUint32(ctx, tbl, 0, jsNull());
        len_u = 1;
    }
    * = JS_SetPropertyUint32(ctx, tbl, len_u, JS_DupValue(ctx, val));
    return @as(usize, len_u);
}

fn wtgWasmLookupExternref(ctx: *JSContext, slot_id: usize): JSValue {
    if (slot_id == 0) return jsNull();
    const tbl = wtgWasmGetExternrefTable(ctx);
    if (!JS_IsArray(tbl)) {
        JS_FreeValue(ctx, tbl);
        return jsNull();
    }
    defer JS_FreeValue(ctx, tbl);
    return JS_GetPropertyUint32(ctx, tbl, @as(u32, @intCast(slot_id)));
}

fn wtgWasmGetGcHelper(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    if (!wtgIsObj(wasm)) return jsUndefined();
    const existing = unsafe { JS_GetPropertyStr(ctx, wasm, "__gc_helper") };
    if (wtgIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);
    const src: []const u8 = "(function(){const wm=new WeakMap();const reject=()=>{throw new TypeError(\"Cannot modify WebAssembly GC object\");};const h={get:()=>undefined,set:reject,defineProperty:reject,deleteProperty:reject,setPrototypeOf:reject,getPrototypeOf:()=>null,isExtensible:()=>false,preventExtensions:reject,ownKeys:()=>[],getOwnPropertyDescriptor:()=>undefined,has:()=>false};return{make(p){const o=new Proxy(Object.freeze(Object.create(null)),h);wm.set(o,p);return o;},get(v){return wm.get(v);}};})()";
    const helper = unsafe { JS_Eval(ctx, src.ptr, src.len, "<wasm-gc-helper>", 0) };
    if (jsIsException(helper) || !wtgIsObj(helper)) {
        JS_FreeValue(ctx, helper);
        return jsUndefined();
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, wasm, "__gc_helper", JS_DupValue(ctx, helper), 0); }
    return helper;
}

fn wtgWasmMakeGcObject(ctx: *JSContext, ptr_i64: i64): JSValue {
    const helper = wtgWasmGetGcHelper(ctx);
    if (wtgIsObj(helper)) {
        defer JS_FreeValue(ctx, helper);
        const make_fn = unsafe { JS_GetPropertyStr(ctx, helper, "make") };
        defer JS_FreeValue(ctx, make_fn);
        if (JS_IsFunction(ctx, make_fn)) {
            let arg: [1]JSValue = [unsafe { JS_NewBigInt64(ctx, ptr_i64) }];
            defer JS_FreeValue(ctx, arg[0]);
            const res = unsafe { JS_Call(ctx, make_fn, helper, 1, @ptrCast(&arg[0])) };
            if (!jsIsException(res) && wtgIsObj(res)) {
                return res;
            }
            JS_FreeValue(ctx, res);
        }
    }
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "__cap_wasm_gc_ptr", JS_NewBigInt64(ctx, ptr_i64), 0); }
    return obj;
}

fn wtgWasmLookupGcPtrFromHelper(ctx: *JSContext, val: JSValue): usize {
    const helper = wtgWasmGetGcHelper(ctx);
    if (!wtgIsObj(helper)) {
        JS_FreeValue(ctx, helper);
        return 0;
    }
    defer JS_FreeValue(ctx, helper);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, helper, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return 0;
    let arg: [1]JSValue = [val];
    const p_val = unsafe { JS_Call(ctx, get_fn, helper, 1, @ptrCast(&arg[0])) };
    defer JS_FreeValue(ctx, p_val);
    if (wtgIsBigInt(p_val)) {
        let ptr_i64: i64 = 0;
        if (unsafe { JS_ToBigInt64(ctx, &ptr_i64, p_val) } == 0 && ptr_i64 != 0) {
            return @as(usize, @intCast(@as(u64, @bitCast(ptr_i64))));
        }
    }
    return 0;
}

pub fn wtgJsToWasmVal(ctx: *JSContext, exec_env: (*WASMExecEnv)?, kind: u8, val: JSValue, use_classic: bool): WasmValT? {
    if (kind == WASM_VALKIND_I32) {
        let i: i32 = 0;
        if (JS_ToInt32(ctx, &i, val) < 0) return null;
        return wasmValI32(i);
    } else if (kind == WASM_VALKIND_I64) {
        let i: i64 = 0;
        if (unsafe { JS_ToBigInt64(ctx, &i, val) } < 0) return null;
        return wasmValI64(i);
    } else if (kind == WASM_VALKIND_F32) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, val) < 0) return null;
        const f: f32 = @floatCast(d);
        return wasmValF32(f);
    } else if (kind == WASM_VALKIND_F64) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, val) < 0) return null;
        return wasmValF64(d);
    } else if (kind == WASM_VALKIND_I31REF) {
        if (jsIsNull(val)) return wasmValRef(WASM_VALKIND_EXTERNREF, 0);
        if (wtgIsObj(val)) {
            const ptr_u = wtgWasmGetGcPtr(ctx, val);
            if (ptr_u != 0 && unsafe { wasmRtObjIsI31Obj(@ptrFromInt(ptr_u), use_classic) }) {
                return wasmValRef(WASM_VALKIND_EXTERNREF, ptr_u);
            }
            * = webidlThrowTypeError(ctx, "WebAssembly i31ref value must be an integer in [-2^30, 2^30 - 1] or null");
            return null;
        }
        if (wtgIsNumber(val)) {
            let d: f64 = 0.0;
            if (JS_ToFloat64(ctx, &d, val) < 0) return null;
            if (!std.math.isNan(d) && std.math.isFinite(d) && d == @trunc(d) && d >= -1073741824.0 && d <= 1073741823.0) {
                const i31_i32: i32 = @intFromFloat(d);
                const i31_u32: u32 = @as(u32, @bitCast(i31_i32)) & @as(u32, 0x7FFFFFFF);
                const i31_obj = unsafe { wasmRtI31ObjNew(i31_u32, use_classic) };
                return wasmValRef(WASM_VALKIND_EXTERNREF, i31_obj);
            }
        }
        * = webidlThrowTypeError(ctx, "WebAssembly i31ref value must be an integer in [-2^30, 2^30 - 1] or null");
        return null;
    } else if (kind == WASM_VALKIND_EXTERNREF || kind == WASM_VALKIND_ANYREF) {
        if (jsIsNull(val)) return wasmValRef(WASM_VALKIND_EXTERNREF, 0);
        if (kind == WASM_VALKIND_ANYREF && wtgIsNumber(val)) {
            let d: f64 = 0.0;
            if (JS_ToFloat64(ctx, &d, val) == 0 && !std.math.isNan(d) && std.math.isFinite(d) && d == @trunc(d) && d >= -1073741824.0 && d <= 1073741823.0) {
                const i31_i32: i32 = @intFromFloat(d);
                const i31_u32: u32 = @as(u32, @bitCast(i31_i32)) & @as(u32, 0x7FFFFFFF);
                const i31_obj = unsafe { wasmRtI31ObjNew(i31_u32, use_classic) };
                return wasmValRef(WASM_VALKIND_EXTERNREF, i31_obj);
            }
        }
        if (wtgIsObj(val)) {
            const ptr_u = wtgWasmGetGcPtr(ctx, val);
            if (ptr_u != 0) {
                return wasmValRef(WASM_VALKIND_EXTERNREF, ptr_u);
            }
        }
        const slot_id = wtgWasmInternExternref(ctx, val);
        if (slot_id == 0) return wasmValRef(WASM_VALKIND_EXTERNREF, 0);
        if (ee := exec_env) {
            const host_p: *!? = unsafe { @ptrFromInt(slot_id) };
            let gc_obj: *!? = null;
            if (kind == WASM_VALKIND_ANYREF) {
                gc_obj = unsafe { wasmRtAnyrefObjNew(ee, host_p, use_classic) };
            } else {
                gc_obj = unsafe { wasmRtExternrefObjNew(ee, host_p, use_classic) };
            }
            if (g := gc_obj) {
                return wasmValRef(WASM_VALKIND_EXTERNREF, unsafe { @intFromPtr(g) });
            }
        }
        return wasmValRef(WASM_VALKIND_EXTERNREF, slot_id);
    } else if (kind == WASM_VALKIND_FUNCREF) {
        if (jsIsNull(val)) return wasmValRef(WASM_VALKIND_FUNCREF, 0);
        if (!JS_IsFunction(ctx, val)) {
            * = webidlThrowTypeError(ctx, "WebAssembly funcref value must be a function or null");
            return null;
        }
        const ptr_u = wtgWasmGetGcPtr(ctx, val);
        if (ptr_u != 0) {
            return wasmValRef(WASM_VALKIND_FUNCREF, ptr_u);
        }
        return wasmValRef(WASM_VALKIND_FUNCREF, 0);
    }
    return wasmValI32(0);
}

pub fn wtgWasmValToJs(ctx: *JSContext, val: WasmValT, expected_kind: u8, use_classic: bool): JSValue {
    if (expected_kind == WASM_VALKIND_EXTERNREF || expected_kind == WASM_VALKIND_FUNCREF
        || expected_kind == WASM_VALKIND_ANYREF || expected_kind == WASM_VALKIND_I31REF
        || val.kind == WASM_VALKIND_EXTERNREF || val.kind == WASM_VALKIND_FUNCREF)
    {
        const raw_u: usize = @as(usize, @intCast(@as(u64, @bitCast(val.of.i64_val))));
        if (raw_u == 0) return jsNull();
        const gc_ptr: *!? = unsafe { @ptrFromInt(raw_u) };
        if (unsafe { wasmRtObjIsI31Obj(gc_ptr, use_classic) }) {
            const i31_u = unsafe { wasmRtI31ObjGetValue(raw_u, true, use_classic) };
            return jsInt(@as(i32, @bitCast(i31_u)));
        }
        if (unsafe { wasmRtObjIsExternrefObj(gc_ptr, use_classic) }) {
            const inner_opt = unsafe { wasmRtExternrefObjToInternalObj(gc_ptr, use_classic) };
            if (inner_p := inner_opt) {
                if (unsafe { wasmRtObjIsAnyrefObj(inner_p, use_classic) }) {
                    const host_p = unsafe { wasmRtAnyrefObjGetValue(inner_p, use_classic) };
                    if (hp := host_p) {
                        return wtgWasmLookupExternref(ctx, unsafe { @intFromPtr(hp) });
                    }
                    return jsNull();
                }
                const inner_u = unsafe { @intFromPtr(inner_p) };
                if (unsafe { wasmRtObjIsI31Obj(inner_p, use_classic) }) {
                    const i31_u = unsafe { wasmRtI31ObjGetValue(inner_u, true, use_classic) };
                    return jsInt(@as(i32, @bitCast(i31_u)));
                }
                if (unsafe { wasmRtObjIsArrayObj(inner_p, use_classic) } || unsafe { wasmRtObjIsStructObj(inner_p, use_classic) }) {
                    const ptr_i64: i64 = @as(i64, @bitCast(@as(u64, inner_u)));
                    return wtgWasmMakeGcObject(ctx, ptr_i64);
                }
                if (unsafe { wasmRtObjIsFuncObj(inner_p, use_classic) }) {
                    const fn_val = JS_NewCFunction2(ctx, wtgWasmFuncrefStub, "", 0, JS_CFUNC_generic, 0);
                    const ptr_i64: i64 = @as(i64, @bitCast(@as(u64, inner_u)));
                    unsafe { * = JS_DefinePropertyValueStr(ctx, fn_val, "__cap_wasm_gc_ptr", JS_NewBigInt64(ctx, ptr_i64), 0); }
                    return fn_val;
                }
                return jsNull();
            }
            return jsNull();
        }
        if (unsafe { wasmRtObjIsAnyrefObj(gc_ptr, use_classic) }) {
            const host_p = unsafe { wasmRtAnyrefObjGetValue(gc_ptr, use_classic) };
            if (hp := host_p) {
                return wtgWasmLookupExternref(ctx, unsafe { @intFromPtr(hp) });
            }
            return jsNull();
        }
        if (unsafe { wasmRtObjIsArrayObj(gc_ptr, use_classic) }) {
            const ptr_i64: i64 = @as(i64, @bitCast(@as(u64, raw_u)));
            return wtgWasmMakeGcObject(ctx, ptr_i64);
        }
        if (unsafe { wasmRtObjIsStructObj(gc_ptr, use_classic) }) {
            const ptr_i64: i64 = @as(i64, @bitCast(@as(u64, raw_u)));
            return wtgWasmMakeGcObject(ctx, ptr_i64);
        }
        if (expected_kind == WASM_VALKIND_FUNCREF || unsafe { wasmRtObjIsFuncObj(gc_ptr, use_classic) }) {
            const fn_val = JS_NewCFunction2(ctx, wtgWasmFuncrefStub, "", 0, JS_CFUNC_generic, 0);
            const ptr_i64: i64 = @as(i64, @bitCast(@as(u64, raw_u)));
            unsafe { * = JS_DefinePropertyValueStr(ctx, fn_val, "__cap_wasm_gc_ptr", JS_NewBigInt64(ctx, ptr_i64), 0); }
            return fn_val;
        }
        return JS_NewObject(ctx);
    }
    if (val.kind == WASM_VALKIND_I32) {
        return jsInt(wasmValAsI32(val));
    } else if (val.kind == WASM_VALKIND_I64) {
        return unsafe { JS_NewBigInt64(ctx, wasmValAsI64(val)) };
    } else if (val.kind == WASM_VALKIND_F32) {
        const d: f64 = @floatCast(wasmValAsF32(val));
        return jsFloat(d);
    } else if (val.kind == WASM_VALKIND_F64) {
        return jsFloat(wasmValAsF64(val));
    }
    return jsUndefined();
}

pub fn wtgWasmGetGcPtr(ctx: *JSContext, val: JSValue): usize {
    if (!wtgIsObj(val) && !JS_IsFunction(ctx, val)) return 0;
    const helper_ptr = wtgWasmLookupGcPtrFromHelper(ctx, val);
    if (helper_ptr != 0) return helper_ptr;
    const gc_p_val = unsafe { JS_GetPropertyStr(ctx, val, "__cap_wasm_gc_ptr") };
    if (wtgIsBigInt(gc_p_val)) {
        let ptr_i64: i64 = 0;
        const ok = unsafe { JS_ToBigInt64(ctx, &ptr_i64, gc_p_val) } == 0;
        JS_FreeValue(ctx, gc_p_val);
        if (ok && ptr_i64 != 0) {
            return @as(usize, @intCast(@as(u64, @bitCast(ptr_i64))));
        }
        return 0;
    }
    JS_FreeValue(ctx, gc_p_val);
    return 0;
}

fn wtgWasmIsValidI31Number(ctx: *JSContext, val: JSValue): bool {
    if (!wtgIsNumber(val)) return false;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) return false;
    return !std.math.isNan(d) && std.math.isFinite(d) && d == @trunc(d) && d >= -1073741824.0 && d <= 1073741823.0;
}

pub fn wtgWasmValidateRefSpec(ctx: *JSContext, data: *WasmInstObjData, tok: []const u8, val: JSValue): bool {
    if (tok.len == 0 || (tok.len == 1 && tok[0] == '-')) return true;
    if (tok.len < 2) return true;
    const nullable = tok[0] == '?';
    const code = tok[1];
    const uc = data.handle.use_classic;

    if (jsIsNull(val)) {
        if (!nullable) {
            * = webidlThrowTypeError(ctx, "WebAssembly non-nullable reference cannot be null");
            return false;
        }
        return true;
    }

    if (code == 'a' || code == 'e') return true;
    if (code == 'n' || code == 'o' || code == 'x') {
        * = webidlThrowTypeError(ctx, "WebAssembly null reference type requires null");
        return false;
    }
    if (code == 'j') {
        if (wtgWasmIsValidI31Number(ctx, val)) return true;
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u != 0 && unsafe { wasmRtObjIsI31Obj(@ptrFromInt(gc_u), uc) }) return true;
        * = webidlThrowTypeError(ctx, "WebAssembly i31ref value must be an integer in [-2^30, 2^30 - 1]");
        return false;
    }
    if (code == 'q') {
        if (wtgWasmIsValidI31Number(ctx, val)) return true;
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u != 0 && unsafe { wasmRtObjIsEqObj(@ptrFromInt(gc_u), uc) }) return true;
        * = webidlThrowTypeError(ctx, "WebAssembly eqref value must be an eq reference");
        return false;
    }
    if (code == 's') {
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u != 0 && unsafe { wasmRtObjIsStructObj(@ptrFromInt(gc_u), uc) }) return true;
        * = webidlThrowTypeError(ctx, "WebAssembly structref value must be a struct reference");
        return false;
    }
    if (code == 'y') {
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u != 0 && unsafe { wasmRtObjIsArrayObj(@ptrFromInt(gc_u), uc) }) return true;
        * = webidlThrowTypeError(ctx, "WebAssembly arrayref value must be an array reference");
        return false;
    }
    if (code == 'r') {
        if (wtgWasmIsExportedFunc(ctx, val)) return true;
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u != 0 && unsafe { wasmRtObjIsFuncObj(@ptrFromInt(gc_u), uc) }) return true;
        * = webidlThrowTypeError(ctx, "WebAssembly funcref value must be an exported WebAssembly function");
        return false;
    }
    if (code == 'S' || code == 'Y') {
        const gc_u = wtgWasmGetGcPtr(ctx, val);
        if (gc_u == 0) {
            * = webidlThrowTypeError(ctx, "WebAssembly concrete GC reference type mismatch");
            return false;
        }
        const gc_ptr: *!? = unsafe { @ptrFromInt(gc_u) };
        if (code == 'S' && !unsafe { wasmRtObjIsStructObj(gc_ptr, uc) }) {
            * = webidlThrowTypeError(ctx, "WebAssembly concrete struct reference required");
            return false;
        }
        if (code == 'Y' && !unsafe { wasmRtObjIsArrayObj(gc_ptr, uc) }) {
            * = webidlThrowTypeError(ctx, "WebAssembly concrete array reference required");
            return false;
        }
        const idx_str = tok[2..];
        const tidx = std.fmt.parseInt(u32, idx_str, 10) catch {
            * = webidlThrowTypeError(ctx, "WebAssembly concrete GC type index invalid");
            return false;
        };
        if (inst_raw := data.handle.raw) {
            if (mod_raw := wasmRtGetModuleFromInst(inst_raw, uc)) {
                if (!unsafe { wasmRtObjIsInstanceOfTypeIdx(gc_ptr, tidx, mod_raw, uc) }) {
                    * = webidlThrowTypeError(ctx, "WebAssembly concrete GC reference subtype mismatch");
                    return false;
                }
            }
        }
        return true;
    }
    if (code == 'R') {
        if (!wtgWasmIsExportedFunc(ctx, val)) {
            * = webidlThrowTypeError(ctx, "WebAssembly concrete funcref must be an exported WebAssembly function");
            return false;
        }
        const rest = tok[2..];
        if (c1 := std.mem.indexOfScalar(u8, rest, ':')) {
            const after_c1 = rest[c1 + 1 ..];
            if (c2 := std.mem.indexOfScalar(u8, after_c1, ':')) {
                const exp_pk = after_c1[0..c2];
                const exp_rk = after_c1[c2 + 1 ..];
                const alloc = std.heap.c_allocator;
                const pk_v = unsafe { JS_GetPropertyStr(ctx, val, "__cap_wasm_pk") };
                defer JS_FreeValue(ctx, pk_v);
                const rk_v = unsafe { JS_GetPropertyStr(ctx, val, "__cap_wasm_rk") };
                defer JS_FreeValue(ctx, rk_v);
                if (!jsIsUndefined(pk_v) && !jsIsUndefined(rk_v)) {
                    const got_pk = wtgToSlice(ctx, alloc, pk_v);
                    defer unsafe { alloc.free(got_pk); }
                    const got_rk = wtgToSlice(ctx, alloc, rk_v);
                    defer unsafe { alloc.free(got_rk); }
                    if (!std.mem.eql(u8, got_pk, exp_pk) || !std.mem.eql(u8, got_rk, exp_rk)) {
                        * = webidlThrowTypeError(ctx, "WebAssembly concrete funcref signature mismatch");
                        return false;
                    }
                }
            }
        }
        return true;
    }
    return true;
}

pub @c {
    fn wasm_global_copy(src: *const WasmGlobalT): (*WasmGlobalT)?;
    fn wasm_global_delete(g: *WasmGlobalT);
    fn wasm_global_get(g: *const WasmGlobalT, out: *WasmValT);
    fn wasm_global_set(g: *WasmGlobalT, v: *const WasmValT);
}

pub fn wtgWasmMemCurPages(wm: *WASMMemoryInstance, use_classic: bool): u32 {
    const raw_pages = wasmRtMemoryGetCurPageCount(wm, use_classic);
    const raw_bpp = wasmRtMemoryGetBytesPerPage(wm, use_classic);
    const bpp: u64 = if (raw_bpp > 0) raw_bpp else @as(u64, WASM_PAGE_SIZE);
    const scaled: u64 = (raw_pages * bpp) / @as(u64, WASM_PAGE_SIZE);
    return @as(u32, @intCast(scaled));
}

fn wtgWasmJsStringBuiltinMagic(name: []const u8): i32 {
    if (std.mem.eql(u8, name, "length")) return 0;
    if (std.mem.eql(u8, name, "concat")) return 1;
    if (std.mem.eql(u8, name, "equals")) return 2;
    if (std.mem.eql(u8, name, "test")) return 3;
    if (std.mem.eql(u8, name, "cast")) return 4;
    if (std.mem.eql(u8, name, "compare")) return 5;
    if (std.mem.eql(u8, name, "fromCharCode")) return 6;
    if (std.mem.eql(u8, name, "fromCodePoint")) return 7;
    if (std.mem.eql(u8, name, "charCodeAt")) return 8;
    if (std.mem.eql(u8, name, "codePointAt")) return 9;
    if (std.mem.eql(u8, name, "substring")) return 10;
    if (std.mem.eql(u8, name, "fromCharCodeArray")) return 11;
    if (std.mem.eql(u8, name, "intoCharCodeArray")) return 12;
    return -1;
}

pub fn wtgWasmFindForwardedImportIndex(alloc: std.mem.Allocator, bytes: []const u8, fidx: u32, expect_params: u32): i32 {
    if (bytes.len < 8) return -1;
    const bin_imports = wasmParseBinaryImports(alloc, bytes);
    defer if (bin_imports.len > 0) unsafe { alloc.free(bin_imports); }
    let imp_func_count: u32 = 0;
    for (bi of bin_imports) {
        if (bi.kind == 0) imp_func_count += 1;
    }
    if (fidx < imp_func_count) return -1;
    const local_idx = fidx - imp_func_count;

    let pos: usize = 8;
    let code_payload: []const u8 = [];
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen = wasmReadUleb32(bytes, pos);
        if (!slen.ok) return -1;
        pos = slen.next;
        const sec_end = pos + @as(usize, slen.val);
        if (sec_end > bytes.len) return -1;
        if (sid == 10) {
            code_payload = bytes[pos..sec_end];
            break;
        }
        pos = sec_end;
    }
    if (code_payload.len == 0) return -1;
    const cnt = wasmReadUleb32(code_payload, 0);
    if (!cnt.ok || local_idx >= cnt.val) return -1;
    let cp: usize = cnt.next;
    let ci: u32 = 0;
    while (ci <= local_idx) : (ci += 1) {
        const bsz = wasmReadUleb32(code_payload, cp);
        if (!bsz.ok) return -1;
        const b_start = bsz.next;
        const b_end = b_start + @as(usize, bsz.val);
        if (b_end > code_payload.len) return -1;
        if (ci == local_idx) {
            const body = code_payload[b_start..b_end];
            if (body.len < 3) return -1;
            const decl_cnt = wasmReadUleb32(body, 0);
            if (!decl_cnt.ok) return -1;
            let bp: usize = decl_cnt.next;
            let di: u32 = 0;
            while (di < decl_cnt.val) : (di += 1) {
                const lcnt = wasmReadUleb32(body, bp);
                if (!lcnt.ok) return -1;
                bp = lcnt.next;
                if (bp >= body.len) return -1;
                const vt = body[bp];
                bp += 1;
                if (vt == 0x63 || vt == 0x64) {
                    let shift_ok: bool = false;
                    while (bp < body.len) {
                        const hb = body[bp];
                        bp += 1;
                        if ((hb & 0x80) == 0) {
                            shift_ok = true;
                            break;
                        }
                    }
                    if (!shift_ok) return -1;
                }
            }
            let got_params: u32 = 0;
            while (bp < body.len && body[bp] == 0x20) {
                const lidx = wasmReadUleb32(body, bp + 1);
                if (!lidx.ok || lidx.val != got_params) return -1;
                got_params += 1;
                bp = lidx.next;
            }
            if (got_params != expect_params) return -1;
            if (bp >= body.len || body[bp] != 0x10) return -1;
            const target = wasmReadUleb32(body, bp + 1);
            if (!target.ok || target.next >= body.len || body[target.next] != 0x0b || target.next + 1 != body.len) return -1;
            if (target.val >= imp_func_count) return -1;
            return @as(i32, @intCast(target.val));
        }
        cp = b_end;
    }
    return -1;
}

pub fn wtgWasmFindForwardedJsStringBuiltin(alloc: std.mem.Allocator, bytes: []const u8, fidx: u32): i32 {
    if (bytes.len < 8) return -1;
    const bin_imports = wasmParseBinaryImports(alloc, bytes);
    defer if (bin_imports.len > 0) unsafe { alloc.free(bin_imports); }
    let imp_func_count: u32 = 0;
    for (bi of bin_imports) {
        if (bi.kind == 0) imp_func_count += 1;
    }
    if (fidx < imp_func_count) return -1;
    const local_idx = fidx - imp_func_count;

    let pos: usize = 8;
    let code_payload: []const u8 = [];
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen = wasmReadUleb32(bytes, pos);
        if (!slen.ok) return -1;
        pos = slen.next;
        const sec_end = pos + @as(usize, slen.val);
        if (sec_end > bytes.len) return -1;
        if (sid == 10) {
            code_payload = bytes[pos..sec_end];
            break;
        }
        pos = sec_end;
    }
    if (code_payload.len == 0) return -1;
    const cnt = wasmReadUleb32(code_payload, 0);
    if (!cnt.ok || local_idx >= cnt.val) return -1;
    let cp: usize = cnt.next;
    let ci: u32 = 0;
    while (ci <= local_idx) : (ci += 1) {
        const bsz = wasmReadUleb32(code_payload, cp);
        if (!bsz.ok) return -1;
        const b_start = bsz.next;
        const b_end = b_start + @as(usize, bsz.val);
        if (b_end > code_payload.len) return -1;
        if (ci == local_idx) {
            const body = code_payload[b_start..b_end];
            if (body.len < 3) return -1;
            const decl_cnt = wasmReadUleb32(body, 0);
            if (!decl_cnt.ok) return -1;
            let bp: usize = decl_cnt.next;
            let di: u32 = 0;
            while (di < decl_cnt.val) : (di += 1) {
                const lcnt = wasmReadUleb32(body, bp);
                if (!lcnt.ok) return -1;
                bp = lcnt.next;
                if (bp >= body.len) return -1;
                const vt = body[bp];
                bp += 1;
                if (vt == 0x63 || vt == 0x64) {
                    let shift_ok: bool = false;
                    while (bp < body.len) {
                        const hb = body[bp];
                        bp += 1;
                        if ((hb & 0x80) == 0) {
                            shift_ok = true;
                            break;
                        }
                    }
                    if (!shift_ok) return -1;
                }
            }
            while (bp < body.len && body[bp] == 0x20) {
                const lidx = wasmReadUleb32(body, bp + 1);
                if (!lidx.ok) return -1;
                bp = lidx.next;
            }
            if (bp >= body.len || body[bp] != 0x10) return -1;
            const target = wasmReadUleb32(body, bp + 1);
            if (!target.ok || target.next >= body.len || body[target.next] != 0x0b || target.next + 1 != body.len) return -1;
            let cur_fi: u32 = 0;
            for (bi of bin_imports) {
                if (bi.kind != 0) continue;
                if (cur_fi == target.val) {
                    if (std.mem.eql(u8, bi.module_name, "wasm:js-string")) {
                        return wtgWasmJsStringBuiltinMagic(bi.name);
                    }
                    return -1;
                }
                cur_fi += 1;
            }
            return -1;
        }
        cp = b_end;
    }
    return -1;
}

fn wtgWasmSkipUleb(bytes: []const u8, pos: usize): usize {
    let p = pos;
    while (p < bytes.len && (bytes[p] & 0x80) != 0) : (p += 1) {}
    if (p < bytes.len) p += 1;
    return p;
}

fn wtgWasmReadUleb(bytes: []const u8, pos: usize, out_val: *u32): usize {
    let p = pos;
    let v: u32 = 0;
    let sh: u5 = 0;
    while (p < bytes.len) {
        const b = bytes[p];
        p += 1;
        v |= (@as(u32, b & 0x7f) << sh);
        if ((b & 0x80) == 0) break;
        if (sh < 28) sh += 7 else break;
    }
    out_val.* = v;
    return p;
}

fn wtgWasmReadSleb(bytes: []const u8, pos: usize, out_val: *i64): usize {
    let p = pos;
    let v: i64 = 0;
    let sh: u6 = 0;
    let b: u8 = 0;
    while (p < bytes.len) {
        b = bytes[p];
        p += 1;
        v |= (@as(i64, b & 0x7f) << sh);
        sh += 7;
        if ((b & 0x80) == 0) break;
        if (sh >= 63) break;
    }
    if (sh < 64 && (b & 0x40) != 0) {
        v |= (@as(i64, -1) << sh);
    }
    out_val.* = v;
    return p;
}

pub struct WasmGlobalRefInfo {
    is_ref: bool;
    nullable: bool;
    heap_type: i32;
}

fn wtgWasmDecodeGlobalRefInfo(vt: u8, ht: i64): WasmGlobalRefInfo {
    if (vt == 0x63) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: @as(i32, @intCast(ht)) };
    if (vt == 0x64) return WasmGlobalRefInfo{ is_ref: true, nullable: false, heap_type: @as(i32, @intCast(ht)) };
    if (vt == 0x70) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -16 };
    if (vt == 0x6f) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -17 };
    if (vt == 0x6e) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -18 };
    if (vt == 0x6d) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -19 };
    if (vt == 0x6c) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -20 };
    if (vt == 0x6b) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -21 };
    if (vt == 0x6a) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -22 };
    if (vt == 0x71) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -15 };
    if (vt == 0x72) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -14 };
    if (vt == 0x73) return WasmGlobalRefInfo{ is_ref: true, nullable: true, heap_type: -13 };
    return WasmGlobalRefInfo{ is_ref: false, nullable: true, heap_type: 0 };
}

pub fn wtgWasmRefTypeIsSubtype(exp_null: bool, exp_ht: i32, imp_null: bool, imp_ht: i32, is_mut: bool): bool {
    if (is_mut) {
        return exp_null == imp_null && exp_ht == imp_ht;
    }
    if (exp_null && !imp_null) return false;
    if (exp_ht == imp_ht) return true;
    if (exp_ht >= 0 && imp_ht == -16) return true;
    if (exp_ht == -13 && (imp_ht == -16 || imp_ht >= 0)) return true;
    if (exp_ht == -14 && imp_ht == -17) return true;
    if (exp_ht == -15 && (imp_ht == -18 || imp_ht == -19 || imp_ht == -20 || imp_ht == -21 || imp_ht == -22)) return true;
    if ((exp_ht == -20 || exp_ht == -21 || exp_ht == -22) && (imp_ht == -19 || imp_ht == -18)) return true;
    if (exp_ht == -19 && imp_ht == -18) return true;
    return false;
}

pub fn wtgWasmResolveTableIsI31(bytes: []const u8, target_tidx: u32): bool {
    if (bytes.len < 8) return false;
    let is_bytes: []const u8 = [];
    let ts_bytes: []const u8 = [];
    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos]; pos += 1;
        let slen: u32 = 0;
        pos = wtgWasmReadUleb(bytes, pos, &slen);
        const s_end = pos + @as(usize, slen);
        if (s_end > bytes.len) break;
        if (sid == 2) is_bytes = bytes[pos..s_end];
        if (sid == 4) ts_bytes = bytes[pos..s_end];
        pos = s_end;
    }
    let cur_tidx: u32 = 0;
    if (is_bytes.len > 0) {
        let ip: usize = 0;
        let ic: u32 = 0;
        ip = wtgWasmReadUleb(is_bytes, ip, &ic);
        let ii: u32 = 0;
        while (ii < ic && ip < is_bytes.len) : (ii += 1) {
            let mlen: u32 = 0;
            ip = wtgWasmReadUleb(is_bytes, ip, &mlen);
            ip += @as(usize, mlen);
            let nlen: u32 = 0;
            ip = wtgWasmReadUleb(is_bytes, ip, &nlen);
            ip += @as(usize, nlen);
            if (ip >= is_bytes.len) break;
            const kind = is_bytes[ip]; ip += 1;
            if (kind == 0) {
                ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 1) {
                if (ip >= is_bytes.len) break;
                const vt = is_bytes[ip]; ip += 1;
                let ht: i64 = 0;
                if (vt == 0x63 || vt == 0x64) ip = wtgWasmReadSleb(is_bytes, ip, &ht);
                if (cur_tidx == target_tidx) return vt == 0x6c || ((vt == 0x63 || vt == 0x64) && ht == -20);
                cur_tidx += 1;
                if (ip < is_bytes.len) {
                    const flags = is_bytes[ip]; ip += 1;
                    ip = wtgWasmSkipUleb(is_bytes, ip);
                    if ((flags & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
                }
            } else if (kind == 2) {
                if (ip < is_bytes.len) {
                    const flags = is_bytes[ip]; ip += 1;
                    ip = wtgWasmSkipUleb(is_bytes, ip);
                    if ((flags & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
                }
            } else if (kind == 3) {
                if (ip >= is_bytes.len) break;
                const vt = is_bytes[ip]; ip += 1;
                if (vt == 0x63 || vt == 0x64) ip = wtgWasmSkipUleb(is_bytes, ip);
                if (ip < is_bytes.len) ip += 1;
            } else if (kind == 4) {
                if (ip < is_bytes.len) ip += 1;
                ip = wtgWasmSkipUleb(is_bytes, ip);
            }
        }
    }
    if (ts_bytes.len > 0) {
        let tp: usize = 0;
        let tc: u32 = 0;
        tp = wtgWasmReadUleb(ts_bytes, tp, &tc);
        let ti: u32 = 0;
        while (ti < tc && tp < ts_bytes.len) : (ti += 1) {
            let has_init: bool = false;
            if (ts_bytes[tp] == 0x40 && tp + 1 < ts_bytes.len && ts_bytes[tp + 1] == 0x00) {
                has_init = true;
                tp += 2;
            }
            if (tp >= ts_bytes.len) break;
            const vt = ts_bytes[tp]; tp += 1;
            let ht: i64 = 0;
            if (vt == 0x63 || vt == 0x64) tp = wtgWasmReadSleb(ts_bytes, tp, &ht);
            if (cur_tidx == target_tidx) return vt == 0x6c || ((vt == 0x63 || vt == 0x64) && ht == -20);
            cur_tidx += 1;
            if (tp < ts_bytes.len) {
                const flags = ts_bytes[tp]; tp += 1;
                tp = wtgWasmSkipUleb(ts_bytes, tp);
                if ((flags & 1) != 0) tp = wtgWasmSkipUleb(ts_bytes, tp);
            }
            if (has_init) {
                while (tp < ts_bytes.len) {
                    const op = ts_bytes[tp]; tp += 1;
                    if (op == 0x0b) break;
                    if (op == 0x41 || op == 0x42 || op == 0x23 || op == 0xd2 || op == 0xd0) {
                        tp = wtgWasmSkipUleb(ts_bytes, tp);
                    } else if (op == 0x43) {
                        tp += 4;
                    } else if (op == 0x44) {
                        tp += 8;
                    }
                }
            }
        }
    }
    return false;
}

pub fn wtgWasmResolveGlobalRefInfo(bytes: []const u8, target_gidx: u32): WasmGlobalRefInfo {
    const none = WasmGlobalRefInfo{ is_ref: false, nullable: true, heap_type: 0 };
    if (bytes.len < 8) return none;
    let is_bytes: []const u8 = [];
    let gs_bytes: []const u8 = [];
    let sp: usize = 8;
    while (sp < bytes.len) {
        const sid = bytes[sp];
        sp += 1;
        let slen: u32 = 0;
        sp = wtgWasmReadUleb(bytes, sp, &slen);
        if (sp + @as(usize, slen) > bytes.len) break;
        if (sid == 2) is_bytes = bytes[sp .. sp + @as(usize, slen)];
        if (sid == 6) gs_bytes = bytes[sp .. sp + @as(usize, slen)];
        sp += @as(usize, slen);
    }
    let cur_gidx: u32 = 0;
    if (is_bytes.len > 0) {
        let ip: usize = 0;
        let ic: u32 = 0;
        ip = wtgWasmReadUleb(is_bytes, ip, &ic);
        let ii: u32 = 0;
        while (ii < ic && ip < is_bytes.len) : (ii += 1) {
            let mlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &mlen); ip += @as(usize, mlen);
            let nlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &nlen); ip += @as(usize, nlen);
            if (ip >= is_bytes.len) break;
            const kind = is_bytes[ip]; ip += 1;
            if (kind == 0) {
                ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 1) {
                if (ip < is_bytes.len) ip += 1;
                let lf: u8 = 0;
                if (ip < is_bytes.len) { lf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((lf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 2) {
                let mf: u8 = 0;
                if (ip < is_bytes.len) { mf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((mf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 3) {
                if (ip >= is_bytes.len) break;
                const vt = is_bytes[ip]; ip += 1;
                let ht: i64 = 0;
                if (vt == 0x63 || vt == 0x64) ip = wtgWasmReadSleb(is_bytes, ip, &ht);
                if (ip < is_bytes.len) ip += 1;
                if (cur_gidx == target_gidx) return wtgWasmDecodeGlobalRefInfo(vt, ht);
                cur_gidx += 1;
            } else if (kind == 4) {
                if (ip < is_bytes.len) ip += 1;
                ip = wtgWasmSkipUleb(is_bytes, ip);
            }
        }
    }
    if (gs_bytes.len > 0) {
        let gp: usize = 0;
        let gc: u32 = 0;
        gp = wtgWasmReadUleb(gs_bytes, gp, &gc);
        let gi: u32 = 0;
        while (gi < gc && gp < gs_bytes.len) : (gi += 1) {
            const vt = gs_bytes[gp]; gp += 1;
            let ht: i64 = 0;
            if (vt == 0x63 || vt == 0x64) gp = wtgWasmReadSleb(gs_bytes, gp, &ht);
            if (gp < gs_bytes.len) gp += 1;
            if (cur_gidx == target_gidx) return wtgWasmDecodeGlobalRefInfo(vt, ht);
            cur_gidx += 1;
            while (gp < gs_bytes.len) {
                const op = gs_bytes[gp]; gp += 1;
                if (op == 0x0b) break;
                if (op == 0x41 || op == 0x42 || op == 0x23 || op == 0xd2 || op == 0xd0) {
                    gp = wtgWasmSkipUleb(gs_bytes, gp);
                } else if (op == 0x43) {
                    if (gp + 4 <= gs_bytes.len) gp += 4;
                } else if (op == 0x44) {
                    if (gp + 8 <= gs_bytes.len) gp += 8;
                }
            }
        }
    }
    return none;
}

pub fn wtgWasmResolveGlobalKindFromBytecode(bytes: []const u8, target_gidx: u32, fallback_kind: u8): u8 {
    if (bytes.len < 8) return fallback_kind;
    let is_bytes: []const u8 = [];
    let gs_bytes: []const u8 = [];
    let sp: usize = 8;
    while (sp < bytes.len) {
        const sid = bytes[sp];
        sp += 1;
        let slen: u32 = 0;
        sp = wtgWasmReadUleb(bytes, sp, &slen);
        if (sp + @as(usize, slen) > bytes.len) break;
        if (sid == 2) is_bytes = bytes[sp .. sp + @as(usize, slen)];
        if (sid == 6) gs_bytes = bytes[sp .. sp + @as(usize, slen)];
        sp += @as(usize, slen);
    }
    let cur_gidx: u32 = 0;
    if (is_bytes.len > 0) {
        let ip: usize = 0;
        let ic: u32 = 0;
        ip = wtgWasmReadUleb(is_bytes, ip, &ic);
        let ii: u32 = 0;
        while (ii < ic && ip < is_bytes.len) : (ii += 1) {
            let mlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &mlen); ip += @as(usize, mlen);
            let nlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &nlen); ip += @as(usize, nlen);
            if (ip >= is_bytes.len) break;
            const kind = is_bytes[ip]; ip += 1;
            if (kind == 0) {
                ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 1) {
                if (ip < is_bytes.len) ip += 1;
                let lf: u8 = 0;
                if (ip < is_bytes.len) { lf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((lf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 2) {
                let mf: u8 = 0;
                if (ip < is_bytes.len) { mf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((mf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 3) {
                if (ip >= is_bytes.len) break;
                const vt = is_bytes[ip]; ip += 1;
                let ht: i64 = 0;
                if (vt == 0x63 || vt == 0x64) ip = wtgWasmReadSleb(is_bytes, ip, &ht);
                if (ip < is_bytes.len) ip += 1;
                if (cur_gidx == target_gidx) {
                    if (vt == 0x6c) return WASM_VALKIND_I31REF;
                    if (vt == 0x63 || vt == 0x64) {
                        if (ht == -17) return WASM_VALKIND_EXTERNREF;
                        if (ht == -16 || ht >= 0) return WASM_VALKIND_FUNCREF;
                        if (ht == -20) return WASM_VALKIND_I31REF;
                        return WASM_VALKIND_ANYREF;
                    }
                    return fallback_kind;
                }
                cur_gidx += 1;
            } else if (kind == 4) {
                if (ip < is_bytes.len) ip += 1;
                ip = wtgWasmSkipUleb(is_bytes, ip);
            }
        }
    }
    if (gs_bytes.len > 0) {
        let gp: usize = 0;
        let gc: u32 = 0;
        gp = wtgWasmReadUleb(gs_bytes, gp, &gc);
        let gi: u32 = 0;
        while (gi < gc && gp < gs_bytes.len) : (gi += 1) {
            const vt = gs_bytes[gp]; gp += 1;
            let ht: i64 = 0;
            if (vt == 0x63 || vt == 0x64) gp = wtgWasmReadSleb(gs_bytes, gp, &ht);
            if (gp < gs_bytes.len) gp += 1; // mutability
            if (cur_gidx == target_gidx) {
                if (vt == 0x6c) return WASM_VALKIND_I31REF;
                if (vt == 0x63 || vt == 0x64) {
                    if (ht == -17) return WASM_VALKIND_EXTERNREF;
                    if (ht == -16 || ht >= 0) return WASM_VALKIND_FUNCREF;
                    if (ht == -20) return WASM_VALKIND_I31REF;
                    return WASM_VALKIND_ANYREF;
                }
                return fallback_kind;
            }
            cur_gidx += 1;
            // Skip constant init expr until 0x0b (end)
            while (gp < gs_bytes.len) {
                const op = gs_bytes[gp]; gp += 1;
                if (op == 0x0b) break;
                if (op == 0x41 || op == 0x42 || op == 0x23 || op == 0xd2 || op == 0xd0) {
                    gp = wtgWasmSkipUleb(gs_bytes, gp);
                } else if (op == 0x43) {
                    if (gp + 4 <= gs_bytes.len) gp += 4;
                } else if (op == 0x44) {
                    if (gp + 8 <= gs_bytes.len) gp += 8;
                }
            }
        }
    }
    return fallback_kind;
}

fn wtgWasmSkipTsValType(bytes: []const u8, pos: usize): usize {
    if (pos >= bytes.len) return pos;
    const vt = bytes[pos];
    let np = pos + 1;
    if (vt == 0x63 || vt == 0x64) {
        while (np < bytes.len) {
            const b = bytes[np];
            np += 1;
            if ((b & 0x80) == 0) break;
        }
    }
    return np;
}

pub struct WasmFuncTypeOut {
    rcnt: u32,
    rec_idx: u32,
    rec_slice: []const u8,
}

pub struct WasmTagRecOut {
    rec_idx: u32,
    rec_bytes: []u8,
}

pub fn wtgWasmFindFuncTypeInTs(
    ts_bytes: []const u8,
    target_tidx: u32,
    out_ft: *WasmFuncTypeOut,
): ([]const u8)? {
    out_ft.rcnt = 0;
    out_ft.rec_idx = 0;
    out_ft.rec_slice = [];
    if (ts_bytes.len == 0) return null;
    let rp: usize = 0;
    let entry_cnt: u32 = 0;
    rp = wtgWasmReadUleb(ts_bytes, rp, &entry_cnt);
    let ei: u32 = 0;
    let cur_tidx: u32 = 0;
    while (ei < entry_cnt && rp < ts_bytes.len) : (ei += 1) {
        const entry_start = rp;
        let sub_cnt: u32 = 1;
        let is_rec: bool = false;
        if (ts_bytes[rp] == 0x4e) {
            is_rec = true;
            rp += 1;
            rp = wtgWasmReadUleb(ts_bytes, rp, &sub_cnt);
        }
        let target_found_in_entry: bool = false;
        let found_pslice: []const u8 = [];
        let found_rcnt: u32 = 0;
        let found_sub_idx: u32 = 0;
        let si: u32 = 0;
        while (si < sub_cnt && rp < ts_bytes.len) : (si += 1) {
            if (ts_bytes[rp] == 0x50 || ts_bytes[rp] == 0x4f) {
                rp += 1;
                let sup_cnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &sup_cnt);
                let sui: u32 = 0;
                while (sui < sup_cnt && rp < ts_bytes.len) : (sui += 1) {
                    rp = wtgWasmSkipUleb(ts_bytes, rp);
                }
            }
            if (rp >= ts_bytes.len) return null;
            const form = ts_bytes[rp];
            rp += 1;
            if (form == 0x60) {
                let pcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &pcnt);
                if (rp + @as(usize, pcnt) > ts_bytes.len) return null;
                const pslice = ts_bytes[rp .. rp + @as(usize, pcnt)];
                rp += @as(usize, pcnt);
                let rcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &rcnt);
                if (rp + @as(usize, rcnt) > ts_bytes.len) return null;
                rp += @as(usize, rcnt);
                if (cur_tidx == target_tidx) {
                    target_found_in_entry = true;
                    found_pslice = pslice;
                    found_rcnt = rcnt;
                    found_sub_idx = si;
                }
            } else if (form == 0x5f) {
                let fcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &fcnt);
                let fi: u32 = 0;
                while (fi < fcnt && rp < ts_bytes.len) : (fi += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                    if (rp < ts_bytes.len) rp += 1;
                }
                if (cur_tidx == target_tidx) return null;
            } else if (form == 0x5e) {
                rp = wtgWasmSkipTsValType(ts_bytes, rp);
                if (rp < ts_bytes.len) rp += 1;
                if (cur_tidx == target_tidx) return null;
            } else {
                return null;
            }
            cur_tidx += 1;
        }
        if (target_found_in_entry) {
            out_ft.rcnt = found_rcnt;
            if (is_rec) {
                out_ft.rec_idx = found_sub_idx;
                out_ft.rec_slice = ts_bytes[entry_start..rp];
            }
            return found_pslice;
        }
    }
    return null;
}

struct WasmTsTypeInfo {
    rec_id: u32,
    rec_start: u32,
    rec_size: u32,
    rec_sub_idx: u32,
    is_final: bool,
    sup_off: u32,
    sup_count: u32,
    body_start: usize,
    body_end: usize,
}

struct WasmTsRecInfo {
    start_tidx: u32,
    size: u32,
}

struct WasmTsTable {
    ts: []const u8,
    types: []WasmTsTypeInfo,
    recs: []WasmTsRecInfo,
    sups: []u32,
    valid: bool,
}

struct WasmTsValType {
    is_ref: bool,
    nullable: bool,
    ht: i64,
    next_pos: usize,
    valid: bool,
}

fn wtgWasmTsReadValType(bytes: []const u8, pos: usize): WasmTsValType {
    if (pos >= bytes.len) return WasmTsValType{ is_ref: false, nullable: false, ht: 0, next_pos: pos, valid: false };
    const b = bytes[pos];
    if (b == 0x63 || b == 0x64) {
        let ht: i64 = 0;
        const np = wtgWasmReadSleb(bytes, pos + 1, &ht);
        return WasmTsValType{ is_ref: true, nullable: (b == 0x63), ht: ht, next_pos: np, valid: true };
    }
    if (b >= 0x69 && b <= 0x74) {
        return WasmTsValType{ is_ref: true, nullable: true, ht: @as(i64, b) - 128, next_pos: pos + 1, valid: true };
    }
    return WasmTsValType{ is_ref: false, nullable: false, ht: @as(i64, b), next_pos: pos + 1, valid: true };
}

fn wtgWasmTsFreeTable(alloc: std.mem.Allocator, tbl: *WasmTsTable) {
    if (tbl.types.len > 0) unsafe { alloc.free(tbl.types); }
    if (tbl.recs.len > 0) unsafe { alloc.free(tbl.recs); }
    if (tbl.sups.len > 0) unsafe { alloc.free(tbl.sups); }
    tbl.types = [];
    tbl.recs = [];
    tbl.sups = [];
    tbl.valid = false;
}

fn wtgWasmTsParseTable(alloc: std.mem.Allocator, ts_bytes: []const u8): WasmTsTable {
    let out = WasmTsTable{ ts: ts_bytes, types: [], recs: [], sups: [], valid: false };
    if (ts_bytes.len == 0) return out;

    // Pass 1: count total types, rec groups, and supertype entries
    let rp: usize = 0;
    let entry_cnt: u32 = 0;
    rp = wtgWasmReadUleb(ts_bytes, rp, &entry_cnt);
    let total_types: u32 = 0;
    let total_sups: u32 = 0;
    let ei: u32 = 0;
    while (ei < entry_cnt && rp < ts_bytes.len) : (ei += 1) {
        let sub_cnt: u32 = 1;
        if (ts_bytes[rp] == 0x4e) {
            rp += 1;
            rp = wtgWasmReadUleb(ts_bytes, rp, &sub_cnt);
        }
        let si: u32 = 0;
        while (si < sub_cnt && rp < ts_bytes.len) : (si += 1) {
            if (ts_bytes[rp] == 0x50 || ts_bytes[rp] == 0x4f) {
                rp += 1;
                let sup_cnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &sup_cnt);
                total_sups += sup_cnt;
                let sui: u32 = 0;
                while (sui < sup_cnt && rp < ts_bytes.len) : (sui += 1) {
                    rp = wtgWasmSkipUleb(ts_bytes, rp);
                }
            }
            if (rp >= ts_bytes.len) return out;
            const form = ts_bytes[rp];
            rp += 1;
            if (form == 0x60) {
                let pcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &pcnt);
                let pi: u32 = 0;
                while (pi < pcnt && rp < ts_bytes.len) : (pi += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                }
                let rcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &rcnt);
                let ri: u32 = 0;
                while (ri < rcnt && rp < ts_bytes.len) : (ri += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                }
            } else if (form == 0x5f) {
                let fcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &fcnt);
                let fi: u32 = 0;
                while (fi < fcnt && rp < ts_bytes.len) : (fi += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                    if (rp < ts_bytes.len) rp += 1;
                }
            } else if (form == 0x5e) {
                rp = wtgWasmSkipTsValType(ts_bytes, rp);
                if (rp < ts_bytes.len) rp += 1;
            } else {
                return out;
            }
            total_types += 1;
        }
    }
    if (total_types == 0 || entry_cnt == 0) return out;

    let types_buf = unsafe { alloc.alloc(WasmTsTypeInfo, total_types) } catch return out;
    let recs_buf = unsafe { alloc.alloc(WasmTsRecInfo, entry_cnt) } catch {
        unsafe { alloc.free(types_buf); }
        return out;
    };
    let sups_buf: []u32 = [];
    if (total_sups > 0) {
        sups_buf = unsafe { alloc.alloc(u32, total_sups) } catch {
            unsafe { alloc.free(types_buf); }
            unsafe { alloc.free(recs_buf); }
            return out;
        };
    }

    // Pass 2: populate metadata slices
    rp = 0;
    let ec2: u32 = 0;
    rp = wtgWasmReadUleb(ts_bytes, rp, &ec2);
    let cur_tidx: u32 = 0;
    let cur_sup_off: u32 = 0;
    ei = 0;
    while (ei < ec2 && rp < ts_bytes.len) : (ei += 1) {
        const rec_start = cur_tidx;
        let sub_cnt: u32 = 1;
        if (ts_bytes[rp] == 0x4e) {
            rp += 1;
            rp = wtgWasmReadUleb(ts_bytes, rp, &sub_cnt);
        }
        recs_buf[ei] = WasmTsRecInfo{ start_tidx: rec_start, size: sub_cnt };
        let si: u32 = 0;
        while (si < sub_cnt && rp < ts_bytes.len) : (si += 1) {
            let is_final: bool = true;
            let sup_off: u32 = cur_sup_off;
            let sup_cnt: u32 = 0;
            if (ts_bytes[rp] == 0x50 || ts_bytes[rp] == 0x4f) {
                is_final = (ts_bytes[rp] == 0x4f);
                rp += 1;
                rp = wtgWasmReadUleb(ts_bytes, rp, &sup_cnt);
                let sui: u32 = 0;
                while (sui < sup_cnt && rp < ts_bytes.len) : (sui += 1) {
                    let sidx: u32 = 0;
                    rp = wtgWasmReadUleb(ts_bytes, rp, &sidx);
                    if (cur_sup_off < total_sups) {
                        sups_buf[cur_sup_off] = sidx;
                        cur_sup_off += 1;
                    }
                }
            }
            const body_start = rp;
            if (rp >= ts_bytes.len) {
                unsafe { alloc.free(types_buf); }
                unsafe { alloc.free(recs_buf); }
                if (sups_buf.len > 0) unsafe { alloc.free(sups_buf); }
                return out;
            }
            const form = ts_bytes[rp];
            rp += 1;
            if (form == 0x60) {
                let pcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &pcnt);
                let pi: u32 = 0;
                while (pi < pcnt && rp < ts_bytes.len) : (pi += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                }
                let rcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &rcnt);
                let ri: u32 = 0;
                while (ri < rcnt && rp < ts_bytes.len) : (ri += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                }
            } else if (form == 0x5f) {
                let fcnt: u32 = 0;
                rp = wtgWasmReadUleb(ts_bytes, rp, &fcnt);
                let fi: u32 = 0;
                while (fi < fcnt && rp < ts_bytes.len) : (fi += 1) {
                    rp = wtgWasmSkipTsValType(ts_bytes, rp);
                    if (rp < ts_bytes.len) rp += 1;
                }
            } else if (form == 0x5e) {
                rp = wtgWasmSkipTsValType(ts_bytes, rp);
                if (rp < ts_bytes.len) rp += 1;
            }
            const body_end = rp;
            types_buf[cur_tidx] = WasmTsTypeInfo{
                rec_id: ei,
                rec_start: rec_start,
                rec_size: sub_cnt,
                rec_sub_idx: si,
                is_final: is_final,
                sup_off: sup_off,
                sup_count: sup_cnt,
                body_start: body_start,
                body_end: body_end,
            };
            cur_tidx += 1;
        }
    }

    out.types = types_buf;
    out.recs = recs_buf;
    out.sups = sups_buf;
    out.valid = true;
    return out;
}

fn wtgWasmTsTypeIdxEquiv(
    src_tbl: *const WasmTsTable,
    s_tidx: u32,
    s_rec_start: u32,
    s_rec_end: u32,
    imp_tbl: *const WasmTsTable,
    i_tidx: u32,
    i_rec_start: u32,
    i_rec_end: u32,
    memo: []u8,
    memo_stride: usize,
    depth: u32,
): bool {
    const s_in = (s_tidx >= s_rec_start && s_tidx < s_rec_end);
    const i_in = (i_tidx >= i_rec_start && i_tidx < i_rec_end);
    if (s_in || i_in) {
        return s_in && i_in && ((s_tidx - s_rec_start) == (i_tidx - i_rec_start));
    }
    if (depth > 64) return false;
    if (s_tidx >= src_tbl.types.len || i_tidx >= imp_tbl.types.len) return false;
    const s_info = src_tbl.types[s_tidx];
    const i_info = imp_tbl.types[i_tidx];
    if (s_info.rec_sub_idx != i_info.rec_sub_idx) return false;
    return wtgWasmTsRecGroupsEquiv(src_tbl, s_info.rec_id, imp_tbl, i_info.rec_id, memo, memo_stride, depth + 1);
}

fn wtgWasmTsValTypesEquiv(
    src_tbl: *const WasmTsTable,
    sp: *usize,
    s_rec_start: u32,
    s_rec_end: u32,
    imp_tbl: *const WasmTsTable,
    ip: *usize,
    i_rec_start: u32,
    i_rec_end: u32,
    memo: []u8,
    memo_stride: usize,
    depth: u32,
): bool {
    const sv = wtgWasmTsReadValType(src_tbl.ts, sp.*);
    const iv = wtgWasmTsReadValType(imp_tbl.ts, ip.*);
    if (!sv.valid || !iv.valid) return false;
    sp.* = sv.next_pos;
    ip.* = iv.next_pos;
    if (sv.is_ref != iv.is_ref) return false;
    if (!sv.is_ref) return sv.ht == iv.ht;
    if (sv.nullable != iv.nullable) return false;
    if (sv.ht < 0 || iv.ht < 0) return sv.ht == iv.ht;
    return wtgWasmTsTypeIdxEquiv(
        src_tbl,
        @as(u32, @intCast(sv.ht)),
        s_rec_start,
        s_rec_end,
        imp_tbl,
        @as(u32, @intCast(iv.ht)),
        i_rec_start,
        i_rec_end,
        memo,
        memo_stride,
        depth,
    );
}

fn wtgWasmTsBodiesEquiv(
    src_tbl: *const WasmTsTable,
    s_info: WasmTsTypeInfo,
    imp_tbl: *const WasmTsTable,
    i_info: WasmTsTypeInfo,
    memo: []u8,
    memo_stride: usize,
    depth: u32,
): bool {
    let sp = s_info.body_start;
    let ip = i_info.body_start;
    if (sp >= s_info.body_end || ip >= i_info.body_end) return false;
    const s_form = src_tbl.ts[sp];
    const i_form = imp_tbl.ts[ip];
    if (s_form != i_form) return false;
    sp += 1;
    ip += 1;
    const s_rec_end = s_info.rec_start + s_info.rec_size;
    const i_rec_end = i_info.rec_start + i_info.rec_size;
    if (s_form == 0x60) {
        let spc: u32 = 0;
        let ipc: u32 = 0;
        sp = wtgWasmReadUleb(src_tbl.ts, sp, &spc);
        ip = wtgWasmReadUleb(imp_tbl.ts, ip, &ipc);
        if (spc != ipc) return false;
        let pi: u32 = 0;
        while (pi < spc) : (pi += 1) {
            if (!wtgWasmTsValTypesEquiv(src_tbl, &sp, s_info.rec_start, s_rec_end, imp_tbl, &ip, i_info.rec_start, i_rec_end, memo, memo_stride, depth)) {
                return false;
            }
        }
        let src_rc: u32 = 0;
        let imp_rc: u32 = 0;
        sp = wtgWasmReadUleb(src_tbl.ts, sp, &src_rc);
        ip = wtgWasmReadUleb(imp_tbl.ts, ip, &imp_rc);
        if (src_rc != imp_rc) return false;
        let ri: u32 = 0;
        while (ri < src_rc) : (ri += 1) {
            if (!wtgWasmTsValTypesEquiv(src_tbl, &sp, s_info.rec_start, s_rec_end, imp_tbl, &ip, i_info.rec_start, i_rec_end, memo, memo_stride, depth)) {
                return false;
            }
        }
        return true;
    } else if (s_form == 0x5f) {
        let sfc: u32 = 0;
        let ifc: u32 = 0;
        sp = wtgWasmReadUleb(src_tbl.ts, sp, &sfc);
        ip = wtgWasmReadUleb(imp_tbl.ts, ip, &ifc);
        if (sfc != ifc) return false;
        let fi: u32 = 0;
        while (fi < sfc) : (fi += 1) {
            if (!wtgWasmTsValTypesEquiv(src_tbl, &sp, s_info.rec_start, s_rec_end, imp_tbl, &ip, i_info.rec_start, i_rec_end, memo, memo_stride, depth)) {
                return false;
            }
            if (sp >= src_tbl.ts.len || ip >= imp_tbl.ts.len) return false;
            if (src_tbl.ts[sp] != imp_tbl.ts[ip]) return false;
            sp += 1;
            ip += 1;
        }
        return true;
    } else if (s_form == 0x5e) {
        if (!wtgWasmTsValTypesEquiv(src_tbl, &sp, s_info.rec_start, s_rec_end, imp_tbl, &ip, i_info.rec_start, i_rec_end, memo, memo_stride, depth)) {
            return false;
        }
        if (sp >= src_tbl.ts.len || ip >= imp_tbl.ts.len) return false;
        return src_tbl.ts[sp] == imp_tbl.ts[ip];
    }
    return false;
}

fn wtgWasmTsRecGroupsEquiv(
    src_tbl: *const WasmTsTable,
    s_rec_id: u32,
    imp_tbl: *const WasmTsTable,
    i_rec_id: u32,
    memo: []u8,
    memo_stride: usize,
    depth: u32,
): bool {
    if (s_rec_id >= src_tbl.recs.len || i_rec_id >= imp_tbl.recs.len) return false;
    const use_memo = memo.len > 0 && @as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id) < memo.len;
    if (use_memo) {
        const cached = memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)];
        if (cached == 1) return false;
        if (cached == 2) return true;
    }
    const s_rec = src_tbl.recs[s_rec_id];
    const i_rec = imp_tbl.recs[i_rec_id];
    if (s_rec.size != i_rec.size) {
        if (use_memo) memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)] = 1;
        return false;
    }
    const s_rec_end = s_rec.start_tidx + s_rec.size;
    const i_rec_end = i_rec.start_tidx + i_rec.size;
    let k: u32 = 0;
    while (k < s_rec.size) : (k += 1) {
        const s_info = src_tbl.types[s_rec.start_tidx + k];
        const i_info = imp_tbl.types[i_rec.start_tidx + k];
        if (s_info.is_final != i_info.is_final || s_info.sup_count != i_info.sup_count) {
            if (use_memo) memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)] = 1;
            return false;
        }
        let m: u32 = 0;
        while (m < s_info.sup_count) : (m += 1) {
            const s_sup = src_tbl.sups[s_info.sup_off + m];
            const i_sup = imp_tbl.sups[i_info.sup_off + m];
            if (!wtgWasmTsTypeIdxEquiv(src_tbl, s_sup, s_rec.start_tidx, s_rec_end, imp_tbl, i_sup, i_rec.start_tidx, i_rec_end, memo, memo_stride, depth)) {
                if (use_memo) memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)] = 1;
                return false;
            }
        }
        if (!wtgWasmTsBodiesEquiv(src_tbl, s_info, imp_tbl, i_info, memo, memo_stride, depth)) {
            if (use_memo) memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)] = 1;
            return false;
        }
    }
    if (use_memo) memo[@as(usize, s_rec_id) * memo_stride + @as(usize, i_rec_id)] = 2;
    return true;
}

fn wtgWasmTsTypeIsSubtype(
    src_tbl: *const WasmTsTable,
    src_tidx: u32,
    imp_tbl: *const WasmTsTable,
    imp_tidx: u32,
    memo: []u8,
    memo_stride: usize,
    depth: u32,
): bool {
    if (depth > 256) return false;
    if (src_tidx >= src_tbl.types.len || imp_tidx >= imp_tbl.types.len) return false;
    const s_info = src_tbl.types[src_tidx];
    const i_info = imp_tbl.types[imp_tidx];
    if (s_info.rec_sub_idx == i_info.rec_sub_idx) {
        if (wtgWasmTsRecGroupsEquiv(src_tbl, s_info.rec_id, imp_tbl, i_info.rec_id, memo, memo_stride, 0)) {
            return true;
        }
    }
    let m: u32 = 0;
    while (m < s_info.sup_count) : (m += 1) {
        const s_sup = src_tbl.sups[s_info.sup_off + m];
        if (wtgWasmTsTypeIsSubtype(src_tbl, s_sup, imp_tbl, imp_tidx, memo, memo_stride, depth + 1)) {
            return true;
        }
    }
    return false;
}

pub fn wtgWasmCheckImportFuncRecEq(
    alloc: std.mem.Allocator,
    src_bytes: []const u8,
    src_export_name: []const u8,
    imp_bytes: []const u8,
    imp_idx: u32,
): bool {
    if (src_bytes.len < 8 || imp_bytes.len < 8) return true;
    // Locate sections in src_bytes
    let src_ts: []const u8 = [];
    let src_is: []const u8 = [];
    let src_fs: []const u8 = [];
    let src_es: []const u8 = [];
    let sp: usize = 8;
    while (sp < src_bytes.len) {
        const sid = src_bytes[sp];
        sp += 1;
        let slen: u32 = 0;
        sp = wtgWasmReadUleb(src_bytes, sp, &slen);
        if (sp + @as(usize, slen) > src_bytes.len) break;
        const pay = src_bytes[sp .. sp + @as(usize, slen)];
        if (sid == 1) src_ts = pay;
        else if (sid == 2) src_is = pay;
        else if (sid == 3) src_fs = pay;
        else if (sid == 7) src_es = pay;
        sp += @as(usize, slen);
    }
    // Locate sections in imp_bytes
    let imp_ts: []const u8 = [];
    let imp_is: []const u8 = [];
    let ip: usize = 8;
    while (ip < imp_bytes.len) {
        const sid = imp_bytes[ip];
        ip += 1;
        let slen: u32 = 0;
        ip = wtgWasmReadUleb(imp_bytes, ip, &slen);
        if (ip + @as(usize, slen) > imp_bytes.len) break;
        const pay = imp_bytes[ip .. ip + @as(usize, slen)];
        if (sid == 1) imp_ts = pay;
        else if (sid == 2) imp_is = pay;
        ip += @as(usize, slen);
    }
    if (src_ts.len == 0 || src_es.len == 0 || imp_ts.len == 0 || imp_is.len == 0) return true;

    // Find exported function index in src_bytes
    let src_fidx: u32 = 0;
    let found_exp: bool = false;
    {
        let ep: usize = 0;
        let ec: u32 = 0;
        ep = wtgWasmReadUleb(src_es, ep, &ec);
        let ei: u32 = 0;
        while (ei < ec && ep < src_es.len) : (ei += 1) {
            let nlen: u32 = 0;
            ep = wtgWasmReadUleb(src_es, ep, &nlen);
            if (ep + @as(usize, nlen) + 1 > src_es.len) return true;
            const ename = src_es[ep .. ep + @as(usize, nlen)];
            ep += @as(usize, nlen);
            const kind = src_es[ep];
            ep += 1;
            let idx: u32 = 0;
            ep = wtgWasmReadUleb(src_es, ep, &idx);
            if (kind == 0 && std.mem.eql(u8, ename, src_export_name)) {
                src_fidx = idx;
                found_exp = true;
                break;
            }
        }
    }
    if (!found_exp) return true;

    // Resolve src_fidx -> src_tidx
    let src_tidx: u32 = 0;
    let found_src_t: bool = false;
    let src_imp_fc: u32 = 0;
    if (src_is.len > 0) {
        let p: usize = 0;
        let ic: u32 = 0;
        p = wtgWasmReadUleb(src_is, p, &ic);
        let ii: u32 = 0;
        while (ii < ic && p < src_is.len) : (ii += 1) {
            let mlen: u32 = 0; p = wtgWasmReadUleb(src_is, p, &mlen); p += @as(usize, mlen);
            let nlen: u32 = 0; p = wtgWasmReadUleb(src_is, p, &nlen); p += @as(usize, nlen);
            if (p >= src_is.len) return true;
            const kind = src_is[p]; p += 1;
            if (kind == 0) {
                let tid: u32 = 0;
                p = wtgWasmReadUleb(src_is, p, &tid);
                if (src_imp_fc == src_fidx) { src_tidx = tid; found_src_t = true; break; }
                src_imp_fc += 1;
            } else if (kind == 1) {
                p = wtgWasmSkipTsValType(src_is, p);
                if (p >= src_is.len) return true;
                const fl = src_is[p]; p += 1;
                let lim: u32 = 0; p = wtgWasmReadUleb(src_is, p, &lim);
                if ((fl & 1) != 0) p = wtgWasmReadUleb(src_is, p, &lim);
            } else if (kind == 2) {
                if (p >= src_is.len) return true;
                const fl = src_is[p]; p += 1;
                let lim: u32 = 0; p = wtgWasmReadUleb(src_is, p, &lim);
                if ((fl & 1) != 0) p = wtgWasmReadUleb(src_is, p, &lim);
            } else if (kind == 3) {
                p = wtgWasmSkipTsValType(src_is, p);
                if (p < src_is.len) p += 1;
            } else if (kind == 4) {
                if (p < src_is.len) p += 1;
                let tid: u32 = 0; p = wtgWasmReadUleb(src_is, p, &tid);
            } else {
                return true;
            }
        }
    }
    if (!found_src_t && src_fs.len > 0 && src_fidx >= src_imp_fc) {
        const want_def = src_fidx - src_imp_fc;
        let p: usize = 0;
        let fc: u32 = 0;
        p = wtgWasmReadUleb(src_fs, p, &fc);
        if (want_def < fc) {
            let fi: u32 = 0;
            while (fi <= want_def && p < src_fs.len) : (fi += 1) {
                let tid: u32 = 0;
                p = wtgWasmReadUleb(src_fs, p, &tid);
                if (fi == want_def) { src_tidx = tid; found_src_t = true; break; }
            }
        }
    }
    if (!found_src_t) return true;

    // Resolve imp_idx -> imp_tidx
    let imp_tidx: u32 = 0;
    let found_imp_t: bool = false;
    {
        let p: usize = 0;
        let ic: u32 = 0;
        p = wtgWasmReadUleb(imp_is, p, &ic);
        if (imp_idx >= ic) return true;
        let ii: u32 = 0;
        while (ii <= imp_idx && p < imp_is.len) : (ii += 1) {
            let mlen: u32 = 0; p = wtgWasmReadUleb(imp_is, p, &mlen); p += @as(usize, mlen);
            let nlen: u32 = 0; p = wtgWasmReadUleb(imp_is, p, &nlen); p += @as(usize, nlen);
            if (p >= imp_is.len) return true;
            const kind = imp_is[p]; p += 1;
            if (kind == 0) {
                let tid: u32 = 0;
                p = wtgWasmReadUleb(imp_is, p, &tid);
                if (ii == imp_idx) { imp_tidx = tid; found_imp_t = true; break; }
            } else if (kind == 1) {
                p = wtgWasmSkipTsValType(imp_is, p);
                if (p >= imp_is.len) return true;
                const fl = imp_is[p]; p += 1;
                let lim: u32 = 0; p = wtgWasmReadUleb(imp_is, p, &lim);
                if ((fl & 1) != 0) p = wtgWasmReadUleb(imp_is, p, &lim);
            } else if (kind == 2) {
                if (p >= imp_is.len) return true;
                const fl = imp_is[p]; p += 1;
                let lim: u32 = 0; p = wtgWasmReadUleb(imp_is, p, &lim);
                if ((fl & 1) != 0) p = wtgWasmReadUleb(imp_is, p, &lim);
            } else if (kind == 3) {
                p = wtgWasmSkipTsValType(imp_is, p);
                if (p < imp_is.len) p += 1;
            } else if (kind == 4) {
                if (p < imp_is.len) p += 1;
                let tid: u32 = 0; p = wtgWasmReadUleb(imp_is, p, &tid);
            } else {
                return true;
            }
        }
    }
    if (!found_imp_t) return true;

    let src_tbl = wtgWasmTsParseTable(alloc, src_ts);
    if (!src_tbl.valid) return true;
    defer wtgWasmTsFreeTable(alloc, &src_tbl);

    let imp_tbl = wtgWasmTsParseTable(alloc, imp_ts);
    if (!imp_tbl.valid) return true;
    defer wtgWasmTsFreeTable(alloc, &imp_tbl);

    let memo: []u8 = [];
    const memo_stride: usize = imp_tbl.recs.len;
    if (src_tbl.recs.len > 0 && memo_stride > 0 && src_tbl.recs.len * memo_stride <= 4096) {
        memo = unsafe { alloc.alloc(u8, src_tbl.recs.len * memo_stride) } catch [];
        if (memo.len > 0) @memset(memo, 0);
    }
    defer {
        if (memo.len > 0) unsafe { alloc.free(memo); }
    }

    return wtgWasmTsTypeIsSubtype(&src_tbl, src_tidx, &imp_tbl, imp_tidx, memo, memo_stride, 0);
}

pub fn wtgWasmResolveTagParamsFromBytecode(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    target_tag_idx: u32,
    out_rec: *WasmTagRecOut,
): ([]u8)? {
    out_rec.rec_idx = 0;
    out_rec.rec_bytes = [];
    if (bytes.len < 8) return null;
    let ts_bytes: []const u8 = [];
    let is_bytes: []const u8 = [];
    let tag_bytes: []const u8 = [];
    let sp: usize = 8;
    while (sp < bytes.len) {
        const sid = bytes[sp];
        sp += 1;
        let slen: u32 = 0;
        sp = wtgWasmReadUleb(bytes, sp, &slen);
        if (sp + @as(usize, slen) > bytes.len) break;
        if (sid == 1) ts_bytes = bytes[sp .. sp + @as(usize, slen)];
        if (sid == 2) is_bytes = bytes[sp .. sp + @as(usize, slen)];
        if (sid == 13) tag_bytes = bytes[sp .. sp + @as(usize, slen)];
        sp += @as(usize, slen);
    }
    let found_type: bool = false;
    let tidx: u32 = 0;
    let cur_tidx: u32 = 0;
    if (is_bytes.len > 0) {
        let ip: usize = 0;
        let ic: u32 = 0;
        ip = wtgWasmReadUleb(is_bytes, ip, &ic);
        let ii: u32 = 0;
        while (ii < ic && ip < is_bytes.len) : (ii += 1) {
            let mlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &mlen); ip += @as(usize, mlen);
            let nlen: u32 = 0; ip = wtgWasmReadUleb(is_bytes, ip, &nlen); ip += @as(usize, nlen);
            if (ip >= is_bytes.len) break;
            const kind = is_bytes[ip]; ip += 1;
            if (kind == 0) {
                ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 1) {
                if (ip < is_bytes.len) ip += 1;
                let lf: u8 = 0;
                if (ip < is_bytes.len) { lf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((lf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 2) {
                let mf: u8 = 0;
                if (ip < is_bytes.len) { mf = is_bytes[ip]; ip += 1; }
                ip = wtgWasmSkipUleb(is_bytes, ip);
                if ((mf & 1) != 0) ip = wtgWasmSkipUleb(is_bytes, ip);
            } else if (kind == 3) {
                if (ip < is_bytes.len) {
                    const gvt = is_bytes[ip]; ip += 1;
                    if (gvt == 0x63 || gvt == 0x64) ip = wtgWasmSkipUleb(is_bytes, ip);
                }
                if (ip < is_bytes.len) ip += 1;
            } else if (kind == 4) {
                if (ip < is_bytes.len) ip += 1;
                let t_ref: u32 = 0;
                ip = wtgWasmReadUleb(is_bytes, ip, &t_ref);
                if (cur_tidx == target_tag_idx) {
                    tidx = t_ref;
                    found_type = true;
                    break;
                }
                cur_tidx += 1;
            }
        }
    }
    if (!found_type && tag_bytes.len > 0) {
        let tp: usize = 0;
        let tc: u32 = 0;
        tp = wtgWasmReadUleb(tag_bytes, tp, &tc);
        let ti: u32 = 0;
        while (ti < tc && tp < tag_bytes.len) : (ti += 1) {
            if (tp < tag_bytes.len) tp += 1; // attribute byte
            let t_ref: u32 = 0;
            tp = wtgWasmReadUleb(tag_bytes, tp, &t_ref);
            if (cur_tidx == target_tag_idx) {
                tidx = t_ref;
                found_type = true;
                break;
            }
            cur_tidx += 1;
        }
    }
    if (!found_type || ts_bytes.len == 0) return null;
    let fto = WasmFuncTypeOut{ rcnt: 0, rec_idx: 0, rec_slice: [] };
    if (pslice := wtgWasmFindFuncTypeInTs(ts_bytes, tidx, &fto)) {
        if (fto.rec_slice.len > 0) {
            const rc_copy = unsafe { alloc.alloc(u8, fto.rec_slice.len) } catch return null;
            @memcpy(rc_copy, fto.rec_slice);
            out_rec.rec_idx = fto.rec_idx;
            out_rec.rec_bytes = rc_copy;
        }
        if (pslice.len == 0) return [];
        let out = unsafe { alloc.alloc(u8, pslice.len) } catch {
            if (out_rec.rec_bytes.len > 0) { unsafe { alloc.free(out_rec.rec_bytes); } out_rec.rec_bytes = []; }
            return null;
        };
        let pi: usize = 0;
        while (pi < pslice.len) : (pi += 1) {
            const pb = pslice[pi];
            out[pi] = if (pb == 0x7f) WASM_VALKIND_I32
                else if (pb == 0x7e) WASM_VALKIND_I64
                else if (pb == 0x7d) WASM_VALKIND_F32
                else if (pb == 0x7c) WASM_VALKIND_F64
                else if (pb == 0x7b) WASM_GLOBAL_KIND_V128
                else if (pb == 0x70) WASM_GLOBAL_KIND_FUNCREF
                else if (pb == 0x6f) WASM_GLOBAL_KIND_EXTERNREF
                else 255;
        }
        return out;
    }
    return null;
}

pub let g_wasm_table_class_id: u32 = 0;

pub let g_wasm_global_class_id: u32 = 0;

pub const WASM_TABLE_MAX_CAP: u64 = 10000000;

pub const WASM_GLOBAL_KIND_FUNCREF: u8 = 0xFE;

pub const WASM_GLOBAL_KIND_EXTERNREF: u8 = 0xFD;

pub const WASM_GLOBAL_KIND_V128: u8 = 0xFC;

struct WasmBackingMem {
    mod_ptr: *WASMModuleCommon;
    inst_ptr: *WasmInstanceT;
    ext_ptr: *WasmExternT;
    wamr_mem: *WASMMemoryInstance;
}

struct WasmBackingTable {
    mod_ptr: *WASMModuleCommon;
    inst_ptr: *WasmInstanceT;
    ext_ptr: *WasmExternT;
}

fn wtgWasmWriteUleb32(buf: []u8, pos: *usize, val: u32) {
    let v = val;
    while (true) {
        let b: u8 = @as(u8, @intCast(v & 0x7F));
        v >>= 7;
        if (v != 0) b |= 0x80;
        buf[pos.*] = b;
        pos.* += 1;
        if (v == 0) break;
    }
}

pub fn wtgWasmCreateBackingMemory(pages: u32, max_pages: u32, has_max: bool): WasmBackingMem? {
    if (pages > 4096) return null;
    if (has_max && max_pages > WASM_MAX_PAGES) return null;
    const store = wasmRtStore() ?? return null;

    let payload: [24]u8 = @splat(0);
    let plen: usize = 0;
    payload[plen] = 0x01; // count = 1
    plen += 1;
    payload[plen] = if (has_max) 0x01 else 0x00;
    plen += 1;
    wtgWasmWriteUleb32(payload[0..24], &plen, pages);
    if (has_max) {
        wtgWasmWriteUleb32(payload[0..24], &plen, max_pages);
    }

    let wasm_buf: [96]u8 = @splat(0);
    let pos: usize = 0;
    wasm_buf[0] = 0x00; wasm_buf[1] = 0x61; wasm_buf[2] = 0x73; wasm_buf[3] = 0x6D;
    wasm_buf[4] = 0x01; wasm_buf[5] = 0x00; wasm_buf[6] = 0x00; wasm_buf[7] = 0x00;
    pos = 8;
    // Type section (1): () -> ()
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x04; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x60; pos += 1;
    wasm_buf[pos] = 0x00; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    // Function section (3): func 0 has type 0
    wasm_buf[pos] = 0x03; pos += 1; wasm_buf[pos] = 0x02; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    // Memory section (id = 5)
    wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = @as(u8, @intCast(plen)); pos += 1;
    let pi: usize = 0;
    while (pi < plen) : (pi += 1) {
        wasm_buf[pos] = payload[pi];
        pos += 1;
    }
    // Export section (id = 7): (export "m" (memory 0))
    wasm_buf[pos] = 0x07; pos += 1;
    wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x6D; pos += 1; // 'm'
    wasm_buf[pos] = 0x02; pos += 1; // memory
    wasm_buf[pos] = 0x00; pos += 1; // index 0
    // Code section (10): (memory.size 0) (drop) -> prevents WAMR from folding max_page_count to 1
    wasm_buf[pos] = 0x0A; pos += 1; wasm_buf[pos] = 0x07; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = 0x00; pos += 1;
    wasm_buf[pos] = 0x3F; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    wasm_buf[pos] = 0x1A; pos += 1; wasm_buf[pos] = 0x0B; pos += 1;

    let err_buf: [128]u8 = @splat(0);
    const mod_opt = unsafe { wasm_runtime_load(@ptrCast(&wasm_buf[0]), @as(u32, @intCast(pos)), @ptrCast(&err_buf[0]), 128) };
    if (mod_opt == null) return null;
    const mod_ptr = mod_opt.?;

    let mod_slot: (*WASMModuleCommon)? = mod_opt;
    let empty_imports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    let trap_opt: (*WasmTrapT)? = null;
    const inst_opt = unsafe { wasm_instance_new_with_args(store, &mod_slot, &empty_imports, &trap_opt, DEFAULT_WASM_STACK_SIZE, DEFAULT_WASM_HEAP_SIZE) };
    if (t := trap_opt) {
        unsafe { wasm_trap_delete(t); }
    }
    if (inst_opt == null) {
        unsafe { wasm_runtime_unload(mod_ptr); }
        return null;
    }
    const inst_ptr = inst_opt.?;
    if (inst_ptr.inst_comm_rt == null) {
        unsafe {
            wasm_instance_delete(inst_ptr);
            wasm_runtime_unload(mod_ptr);
        }
        return null;
    }
    const wm_opt = unsafe { wasm_runtime_lookup_memory(inst_ptr.inst_comm_rt.?, "m") };
    if (wm_opt == null) {
        unsafe {
            wasm_instance_delete(inst_ptr);
            wasm_runtime_unload(mod_ptr);
        }
        return null;
    }
    let exports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    unsafe { wasm_instance_exports(inst_ptr, &exports); }
    let ext_opt: (*WasmExternT)? = null;
    if (exports.num_elems >= 1 && exports.data != null) {
        const exp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(exports.data.?)) };
        if (first := unsafe { exp_data[0] }) {
            ext_opt = unsafe { wasm_extern_copy(first) };
        }
    }
    unsafe { wasm_extern_vec_delete(&exports); }
    if (ext_opt == null) {
        unsafe {
            wasm_instance_delete(inst_ptr);
            wasm_runtime_unload(mod_ptr);
        }
        return null;
    }
    return WasmBackingMem{
        mod_ptr: mod_ptr,
        inst_ptr: inst_ptr,
        ext_ptr: ext_opt.?,
        wamr_mem: wm_opt.?,
    };
}

pub fn wtgWasmCreateBackingMemoryClassic(pages: u32, max_pages: u32, has_max: bool): WasmBackingMem? {
    if (pages > 4096) return null;
    if (has_max && max_pages > WASM_MAX_PAGES) return null;
    const store = wasmRtClassicStore() ?? return null;

    let payload: [24]u8 = @splat(0);
    let plen: usize = 0;
    payload[plen] = 0x01; // count = 1
    plen += 1;
    payload[plen] = if (has_max) 0x01 else 0x00;
    plen += 1;
    wtgWasmWriteUleb32(payload[0..24], &plen, pages);
    if (has_max) {
        wtgWasmWriteUleb32(payload[0..24], &plen, max_pages);
    }

    let wasm_buf: [96]u8 = @splat(0);
    let pos: usize = 0;
    wasm_buf[0] = 0x00; wasm_buf[1] = 0x61; wasm_buf[2] = 0x73; wasm_buf[3] = 0x6D;
    wasm_buf[4] = 0x01; wasm_buf[5] = 0x00; wasm_buf[6] = 0x00; wasm_buf[7] = 0x00;
    pos = 8;
    // Type section (1): () -> ()
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x04; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x60; pos += 1;
    wasm_buf[pos] = 0x00; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    // Function section (3): func 0 has type 0
    wasm_buf[pos] = 0x03; pos += 1; wasm_buf[pos] = 0x02; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = @as(u8, @intCast(plen)); pos += 1;
    let pi: usize = 0;
    while (pi < plen) : (pi += 1) {
        wasm_buf[pos] = payload[pi];
        pos += 1;
    }
    wasm_buf[pos] = 0x07; pos += 1;
    wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x6D; pos += 1; // 'm'
    wasm_buf[pos] = 0x02; pos += 1; // memory
    wasm_buf[pos] = 0x00; pos += 1; // index 0
    // Code section (10): (memory.size 0) (drop) -> prevents WAMR from folding max_page_count to 1
    wasm_buf[pos] = 0x0A; pos += 1; wasm_buf[pos] = 0x07; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1; wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = 0x00; pos += 1;
    wasm_buf[pos] = 0x3F; pos += 1; wasm_buf[pos] = 0x00; pos += 1;
    wasm_buf[pos] = 0x1A; pos += 1; wasm_buf[pos] = 0x0B; pos += 1;

    let err_buf: [128]u8 = @splat(0);
    const mod_opt = wasmRtClassicLoad(unsafe { @ptrCast(&wasm_buf[0]) }, @as(u32, @intCast(pos)), unsafe { @ptrCast(&err_buf[0]) }, 128);
    if (mod_opt == null) return null;
    const mod_ptr = mod_opt.?;

    let mod_slot: (*WASMModuleCommon)? = mod_opt;
    let empty_imports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    let trap_opt: (*WasmTrapT)? = null;
    const inst_opt = wasmRtInstanceNewWithArgs(store, &mod_slot, &empty_imports, &trap_opt, DEFAULT_WASM_STACK_SIZE, DEFAULT_WASM_HEAP_SIZE, true);
    if (t := trap_opt) {
        wasmRtTrapDelete(t, true);
    }
    if (inst_opt == null) {
        wasmRtClassicUnload(mod_ptr);
        return null;
    }
    const inst_ptr = inst_opt.?;
    if (inst_ptr.inst_comm_rt == null) {
        wasmRtInstanceDelete(inst_ptr, true);
        wasmRtClassicUnload(mod_ptr);
        return null;
    }
    const wm_opt = wasmRtLookupMemory(inst_ptr.inst_comm_rt.?, "m", true);
    if (wm_opt == null) {
        wasmRtInstanceDelete(inst_ptr, true);
        wasmRtClassicUnload(mod_ptr);
        return null;
    }
    let exports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    wasmRtInstanceExports(inst_ptr, &exports, true);
    let ext_opt: (*WasmExternT)? = null;
    if (exports.num_elems >= 1 && exports.data != null) {
        const exp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(exports.data.?)) };
        if (first := unsafe { exp_data[0] }) {
            ext_opt = wasmRtExternCopy(first, true);
        }
    }
    wasmRtExternVecDelete(&exports, true);
    if (ext_opt == null) {
        wasmRtInstanceDelete(inst_ptr, true);
        wasmRtClassicUnload(mod_ptr);
        return null;
    }
    return WasmBackingMem{
        mod_ptr: mod_ptr,
        inst_ptr: inst_ptr,
        ext_ptr: ext_opt.?,
        wamr_mem: wm_opt.?,
    };
}

pub fn wtgWasmCreateBackingTable(init_len: u32, max_len: u32, has_max: bool, is_externref: bool): WasmBackingTable? {
    if (init_len > 65536) return null;
    const store = wasmRtStore() ?? return null;

    let payload: [24]u8 = @splat(0);
    let plen: usize = 0;
    payload[plen] = 0x01; // count = 1
    plen += 1;
    payload[plen] = if (is_externref) 0x6F else 0x70; // externref / funcref
    plen += 1;
    payload[plen] = if (has_max) 0x01 else 0x00;
    plen += 1;
    wtgWasmWriteUleb32(payload[0..24], &plen, init_len);
    if (has_max) {
        wtgWasmWriteUleb32(payload[0..24], &plen, max_len);
    }

    let wasm_buf: [64]u8 = @splat(0);
    let pos: usize = 0;
    wasm_buf[0] = 0x00; wasm_buf[1] = 0x61; wasm_buf[2] = 0x73; wasm_buf[3] = 0x6D;
    wasm_buf[4] = 0x01; wasm_buf[5] = 0x00; wasm_buf[6] = 0x00; wasm_buf[7] = 0x00;
    pos = 8;
    // Table section (id = 4)
    wasm_buf[pos] = 0x04; pos += 1;
    wasm_buf[pos] = @as(u8, @intCast(plen)); pos += 1;
    let pi: usize = 0;
    while (pi < plen) : (pi += 1) {
        wasm_buf[pos] = payload[pi];
        pos += 1;
    }
    // Export section (id = 7): (export "t" (table 0))
    wasm_buf[pos] = 0x07; pos += 1;
    wasm_buf[pos] = 0x05; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x01; pos += 1;
    wasm_buf[pos] = 0x74; pos += 1; // 't'
    wasm_buf[pos] = 0x01; pos += 1; // table
    wasm_buf[pos] = 0x00; pos += 1; // index 0

    let err_buf: [128]u8 = @splat(0);
    const mod_opt = unsafe { wasm_runtime_load(@ptrCast(&wasm_buf[0]), @as(u32, @intCast(pos)), @ptrCast(&err_buf[0]), 128) };
    if (mod_opt == null) return null;
    const mod_ptr = mod_opt.?;

    let mod_slot: (*WASMModuleCommon)? = mod_opt;
    let empty_imports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    let trap_opt: (*WasmTrapT)? = null;
    const inst_opt = unsafe { wasm_instance_new_with_args(store, &mod_slot, &empty_imports, &trap_opt, DEFAULT_WASM_STACK_SIZE, DEFAULT_WASM_HEAP_SIZE) };
    if (t := trap_opt) {
        unsafe { wasm_trap_delete(t); }
    }
    if (inst_opt == null) {
        unsafe { wasm_runtime_unload(mod_ptr); }
        return null;
    }
    const inst_ptr = inst_opt.?;
    if (inst_ptr.inst_comm_rt == null) {
        unsafe {
            wasm_instance_delete(inst_ptr);
            wasm_runtime_unload(mod_ptr);
        }
        return null;
    }
    let exports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    unsafe { wasm_instance_exports(inst_ptr, &exports); }
    let ext_opt: (*WasmExternT)? = null;
    if (exports.num_elems >= 1 && exports.data != null) {
        const exp_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(exports.data.?)) };
        if (first := unsafe { exp_data[0] }) {
            ext_opt = unsafe { wasm_extern_copy(first) };
        }
    }
    unsafe { wasm_extern_vec_delete(&exports); }
    if (ext_opt == null) {
        unsafe {
            wasm_instance_delete(inst_ptr);
            wasm_runtime_unload(mod_ptr);
        }
        return null;
    }
    return WasmBackingTable{
        mod_ptr: mod_ptr,
        inst_ptr: inst_ptr,
        ext_ptr: ext_opt.?,
    };
}

pub struct WasmTableObjData {
    elems: ([*]JSValue!)?;
    len: usize;
    cap: usize;
    max_len: u64;
    has_max: bool;
    is_i64: bool;
    is_externref: bool;
    backing_inst: (*WasmInstanceT)?;
    backing_mod: (*WASMModuleCommon)?;
    backing_ext: (*WasmExternT)?;
    use_classic: bool = false;
}

pub struct WasmGlobalBinding {
    wg: *WasmGlobalT;
    inst_val: JSValue;
}

pub struct WasmPendingMutGlobal {
    gd: *WasmGlobalObjData;
    wg: *WasmGlobalT;
    wg_copy: (*WasmGlobalT)?;
}

pub struct WasmPendingRefGlobal {
    orig_gidx: u32;
    vk: u8;
    val: JSValue;
}

pub struct WasmGlobalObjData {
    value: JSValue;
    kind: u8;
    is_mutable: bool;
    bindings: ManagedVec<WasmGlobalBinding>;
}

pub let g_wasm_tag_class_id: u32 = 0;

pub let g_wasm_exc_class_id: u32 = 0;

pub struct WasmTagObjData {
    params: []u8;
    rec_idx: u32;
    rec_bytes: []u8;
}

pub struct WasmExceptionObjData {
    tag_val: JSValue;
    args: ([*]JSValue!)?;
    args_len: usize;
    has_stack: bool;
}

pub const WASM_PAGE_SIZE: usize = 65536;

pub const WASM_MAX_PAGES: u32 = 65536;

pub let g_wasm_mem_class_id: u32 = 0;

pub struct WasmMemoryBacking {
    ptr: [*]u8!?;
    cap: usize;
    refcount: u32;
    is_external: bool;
}

pub struct WasmMemoryData {
    backing: *WasmMemoryBacking;
    pages: u32;
    max_pages: u32;
    has_max: bool;
    shared: bool;
    is_i64: bool = false;
    is_resizable: bool;
    buffer: JSValue;
    wamr_mem: (*WASMMemoryInstance)?;
    owner_inst: JSValue;
    backing_inst: (*WasmInstanceT)?;
    backing_mod: (*WASMModuleCommon)?;
    backing_ext: (*WasmExternT)?;
    use_classic: bool = false;
}

