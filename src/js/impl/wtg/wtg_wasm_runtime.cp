// src/js/impl/wtg/wtg_wasm_runtime.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObjectClass,
    JS_SetOpaque,
    JS_GetOpaque,
    JS_SetClassProto,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_Eval,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    jsBool,
    jsNewString,
    jsUndefined,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { webidlDefineMethod, webidlDefineToStringTag, webidlThrowTypeError } from "../../webidl_runtime.cp";
import { wasmValidateBytes } from "../../wasm_rt.cp";
import * as wasm_core from "./wtg_wasm_core.cp";
import {
    JS_GetClassProto,
    JS_IsInstanceOf,
    JS_ValueToAtom,
    wtgClearExc,
    wtgGetArg,
    wtgIsObj,
    wtgPromiseReject,
    wtgPromiseResolve,
    wtgSameObj,
    wtgSetGlobalNonEnum,
    wtgToSlice,
    wtgWasmDefineAccessor,
} from "./wtg_common.cp";
import {
    WASM_GLOBAL_KIND_EXTERNREF,
    WasmTagObjData,
    wtgWasmErrCtor,
    wtgWasmExtractBytes,
    wtgWasmIsExportedFunc,
} from "./wtg_wasm_core.cp";
import {
    wtgEnsureWasmExcClass,
    wtgEnsureWasmGlobalClass,
    wtgEnsureWasmMemClass,
    wtgEnsureWasmModClass,
    wtgEnsureWasmTableClass,
    wtgEnsureWasmTagClass,
    wtgWasmExcCtor,
    wtgWasmGlobalCtor,
    wtgWasmMemoryCtor,
    wtgWasmModuleCtor,
    wtgWasmModuleCustomSections,
    wtgWasmModuleExports,
    wtgWasmModuleImports,
    wtgWasmParseValueTypeList,
    wtgWasmTableCtor,
    wtgWasmTagCtor,
    wtgWasmValueTypeToStr,
} from "./wtg_wasm_module.cp";
import {
    wtgEnsureWasmInstClass,
    wtgWasmInstGetExports,
    wtgWasmInstanceCtor,
    wtgWasmSyncGlobalPair,
} from "./wtg_wasm_instance.cp";

@c fn wtgWasmValidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "WebAssembly.validate: 1 argument required");
    }
    const alloc = std.heap.c_allocator;
    const bytes_opt = wtgWasmExtractBytes(ctx, alloc, wtgGetArg(argc, argv, 0));
    if (bytes_opt == null) {
        return webidlThrowTypeError(ctx, "WebAssembly.validate: Argument 0 must be a buffer source");
    }
    const u8_bytes = bytes_opt.?;
    defer unsafe { alloc.free(u8_bytes); }
    return jsBool(wasmValidateBytes(u8_bytes));
}

@c fn wtgWasmCompile(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const mod_ctor = unsafe { JS_GetPropertyStr(ctx, wasm, "Module") };
    defer JS_FreeValue(ctx, mod_ctor);

    const args: [1]JSValue = [ wtgGetArg(argc, argv, 0) ];
    const mod = unsafe { JS_CallConstructor(ctx, mod_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(mod)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return wtgPromiseReject(ctx, global, exc);
    }
    defer JS_FreeValue(ctx, mod);
    return wtgPromiseResolve(ctx, global, mod);
}

@c fn wtgWasmInstantiateBufStep2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const mod = unsafe { func_data[0] };
    const imports = unsafe { func_data[1] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const inst_ctor = unsafe { JS_GetPropertyStr(ctx, wasm, "Instance") };
    defer JS_FreeValue(ctx, inst_ctor);

    const i_args: [2]JSValue = [ mod, imports ];
    const inst = unsafe { JS_CallConstructor(ctx, inst_ctor, 2, @ptrCast(&i_args[0])) };
    if (jsIsException(inst)) return jsException();

    const pair = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, pair, "module", JS_DupValue(ctx, mod));
        * = JS_SetPropertyStr(ctx, pair, "instance", inst);
    }
    return pair;
}

@c fn wtgWasmInstantiate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const mod_ctor = unsafe { JS_GetPropertyStr(ctx, wasm, "Module") };
    defer JS_FreeValue(ctx, mod_ctor);
    const inst_ctor = unsafe { JS_GetPropertyStr(ctx, wasm, "Instance") };
    defer JS_FreeValue(ctx, inst_ctor);

    const arg0 = wtgGetArg(argc, argv, 0);
    const imports = wtgGetArg(argc, argv, 1);
    if (wtgIsObj(arg0) && JS_IsFunction(ctx, mod_ctor) && unsafe { JS_IsInstanceOf(ctx, arg0, mod_ctor) } > 0) {
        const i_args: [2]JSValue = [ arg0, imports ];
        const inst = unsafe { JS_CallConstructor(ctx, inst_ctor, 2, @ptrCast(&i_args[0])) };
        if (jsIsException(inst)) {
            const exc = JS_GetException(ctx);
            defer JS_FreeValue(ctx, exc);
            return wtgPromiseReject(ctx, global, exc);
        }
        defer JS_FreeValue(ctx, inst);
        return wtgPromiseResolve(ctx, global, inst);
    }

    const m_args: [1]JSValue = [ arg0 ];
    const mod = unsafe { JS_CallConstructor(ctx, mod_ctor, 1, @ptrCast(&m_args[0])) };
    if (jsIsException(mod)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return wtgPromiseReject(ctx, global, exc);
    }
    defer JS_FreeValue(ctx, mod);

    const base_p = wtgPromiseResolve(ctx, global, mod);
    if (jsIsException(base_p)) return base_p;
    const then_fn = unsafe { JS_GetPropertyStr(ctx, base_p, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        return base_p;
    }
    let fdata: [2]JSValue = [ mod, imports ];
    const step2 = unsafe { JS_NewCFunctionData2(ctx, wtgWasmInstantiateBufStep2, "", 1, 0, 2, @ptrCast(&fdata[0])) };
    const t_args: [1]JSValue = [ step2 ];
    const out_p = unsafe { JS_Call(ctx, then_fn, base_p, 1, @ptrCast(&t_args[0])) };
    JS_FreeValue(ctx, step2);
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, base_p);
    return out_p;
}

fn wtgWasmIsValidMimeType(s: []const u8): bool {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return std.ascii.eqlIgnoreCase(s[start..end], "application/wasm");
}

@c fn wtgWasmStreamStep1(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const resp = wtgGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // 1. Must be a Response instance
    const resp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Response") };
    defer JS_FreeValue(ctx, resp_ctor);
    if (!wtgIsObj(resp) || !JS_IsFunction(ctx, resp_ctor) || unsafe { JS_IsInstanceOf(ctx, resp, resp_ctor) } <= 0) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: argument must be a Response");
    }

    const alloc = std.heap.c_allocator;

    // 2. Check response.type is "basic", "cors", or "default"
    const type_val = unsafe { JS_GetPropertyStr(ctx, resp, "type") };
    if (jsIsException(type_val)) return type_val;
    const type_s = wtgToSlice(ctx, alloc, type_val);
    JS_FreeValue(ctx, type_val);
    defer unsafe { alloc.free(type_s); }
    if (!std.mem.eql(u8, type_s, "basic") && !std.mem.eql(u8, type_s, "cors") && !std.mem.eql(u8, type_s, "default")) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: response type must be basic, cors, or default");
    }

    // 3. Check response.ok and status in [200, 299]
    const ok_val = unsafe { JS_GetPropertyStr(ctx, resp, "ok") };
    if (jsIsException(ok_val)) return ok_val;
    const is_ok = jsToBool(ctx, ok_val);
    JS_FreeValue(ctx, ok_val);
    if (!is_ok) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: HTTP status code is not ok");
    }
    const status_val = unsafe { JS_GetPropertyStr(ctx, resp, "status") };
    if (jsIsException(status_val)) return status_val;
    let status_i: i32 = 0;
    const st_rc = JS_ToInt32(ctx, &status_i, status_val);
    JS_FreeValue(ctx, status_val);
    if (st_rc < 0) return jsException();
    if (status_i < 200 || status_i >= 300) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: HTTP status code is not 2xx");
    }

    // 4. Strict MIME type check ("application/wasm", case-insensitive, no parameters) BEFORE consuming body
    const headers_val = unsafe { JS_GetPropertyStr(ctx, resp, "headers") };
    if (jsIsException(headers_val)) return headers_val;
    defer JS_FreeValue(ctx, headers_val);
    if (!wtgIsObj(headers_val)) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: missing response headers");
    }
    const get_fn = unsafe { JS_GetPropertyStr(ctx, headers_val, "get") };
    if (jsIsException(get_fn)) return get_fn;
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: invalid response headers");
    }
    const ct_key = jsNewString(ctx, "Content-Type");
    defer JS_FreeValue(ctx, ct_key);
    let get_args: [1]JSValue = [ ct_key ];
    const ct_val = unsafe { JS_Call(ctx, get_fn, headers_val, 1, @ptrCast(&get_args[0])) };
    if (jsIsException(ct_val)) return ct_val;
    if (jsIsNull(ct_val) || jsIsUndefined(ct_val)) {
        JS_FreeValue(ctx, ct_val);
        return webidlThrowTypeError(ctx, "WebAssembly streaming: missing Content-Type header");
    }
    const ct_s = wtgToSlice(ctx, alloc, ct_val);
    JS_FreeValue(ctx, ct_val);
    defer unsafe { alloc.free(ct_s); }
    if (!wtgWasmIsValidMimeType(ct_s)) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: incorrect Content-Type MIME type");
    }

    // 5. Check bodyUsed and body.locked
    const used_val = unsafe { JS_GetPropertyStr(ctx, resp, "bodyUsed") };
    if (jsIsException(used_val)) return used_val;
    const is_used = jsToBool(ctx, used_val);
    JS_FreeValue(ctx, used_val);
    if (is_used) {
        return webidlThrowTypeError(ctx, "WebAssembly streaming: response body already used");
    }
    const body_val = unsafe { JS_GetPropertyStr(ctx, resp, "body") };
    if (jsIsException(body_val)) return body_val;
    if (wtgIsObj(body_val)) {
        const locked_val = unsafe { JS_GetPropertyStr(ctx, body_val, "locked") };
        JS_FreeValue(ctx, body_val);
        if (jsIsException(locked_val)) return locked_val;
        const is_locked = jsToBool(ctx, locked_val);
        JS_FreeValue(ctx, locked_val);
        if (is_locked) {
            return webidlThrowTypeError(ctx, "WebAssembly streaming: response body is locked");
        }
    } else {
        JS_FreeValue(ctx, body_val);
    }

    // 6. Consume body via arrayBuffer()
    const ab_fn = unsafe { JS_GetPropertyStr(ctx, resp, "arrayBuffer") };
    defer JS_FreeValue(ctx, ab_fn);
    if (!JS_IsFunction(ctx, ab_fn)) return webidlThrowTypeError(ctx, "resp.arrayBuffer is not a function");
    return unsafe { JS_Call(ctx, ab_fn, resp, 0, @ptrCast(&ab_fn)) };
}

@c fn wtgWasmCompileStep2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const comp_fn = unsafe { JS_GetPropertyStr(ctx, wasm, "compile") };
    defer JS_FreeValue(ctx, comp_fn);
    const buf = wtgGetArg(argc, argv, 0);
    const args: [1]JSValue = [ buf ];
    return unsafe { JS_Call(ctx, comp_fn, wasm, 1, @ptrCast(&args[0])) };
}

@c fn wtgWasmCompileStreaming(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const p1 = wtgPromiseResolve(ctx, global, wtgGetArg(argc, argv, 0));
    if (jsIsException(p1)) return p1;
    defer JS_FreeValue(ctx, p1);

    const t1_fn = unsafe { JS_GetPropertyStr(ctx, p1, "then") };
    defer JS_FreeValue(ctx, t1_fn);
    const step1 = JS_NewCFunction2(ctx, wtgWasmStreamStep1, "wasmStreamStep1", 1, JS_CFUNC_generic, 0);
    defer JS_FreeValue(ctx, step1);
    const t1_args: [1]JSValue = [ step1 ];
    const p2 = unsafe { JS_Call(ctx, t1_fn, p1, 1, @ptrCast(&t1_args[0])) };
    if (jsIsException(p2)) return p2;
    defer JS_FreeValue(ctx, p2);

    const t2_fn = unsafe { JS_GetPropertyStr(ctx, p2, "then") };
    defer JS_FreeValue(ctx, t2_fn);
    const step2 = JS_NewCFunction2(ctx, wtgWasmCompileStep2, "wasmCompileStep2", 1, JS_CFUNC_generic, 0);
    defer JS_FreeValue(ctx, step2);
    const t2_args: [1]JSValue = [ step2 ];
    return unsafe { JS_Call(ctx, t2_fn, p2, 1, @ptrCast(&t2_args[0])) };
}

@c fn wtgWasmStreamStep2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    const inst_fn = unsafe { JS_GetPropertyStr(ctx, wasm, "instantiate") };
    defer JS_FreeValue(ctx, inst_fn);
    const buf = wtgGetArg(argc, argv, 0);
    const imports = unsafe { func_data[0] };
    const args: [2]JSValue = [ buf, imports ];
    return unsafe { JS_Call(ctx, inst_fn, wasm, 2, @ptrCast(&args[0])) };
}

@c fn wtgWasmInstantiateStreaming(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const p1 = wtgPromiseResolve(ctx, global, wtgGetArg(argc, argv, 0));
    if (jsIsException(p1)) return p1;
    defer JS_FreeValue(ctx, p1);

    const t1_fn = unsafe { JS_GetPropertyStr(ctx, p1, "then") };
    defer JS_FreeValue(ctx, t1_fn);
    const step1 = JS_NewCFunction2(ctx, wtgWasmStreamStep1, "wasmStreamStep1", 1, JS_CFUNC_generic, 0);
    defer JS_FreeValue(ctx, step1);
    const t1_args: [1]JSValue = [ step1 ];
    const p2 = unsafe { JS_Call(ctx, t1_fn, p1, 1, @ptrCast(&t1_args[0])) };
    if (jsIsException(p2)) return p2;
    defer JS_FreeValue(ctx, p2);

    const t2_fn = unsafe { JS_GetPropertyStr(ctx, p2, "then") };
    defer JS_FreeValue(ctx, t2_fn);
    let fd: [1]JSValue = [ wtgGetArg(argc, argv, 1) ];
    const step2 = unsafe { JS_NewCFunctionData2(ctx, wtgWasmStreamStep2, "wasmStreamStep2", 1, 0, 1, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, step2);
    const t2_args: [1]JSValue = [ step2 ];
    return unsafe { JS_Call(ctx, t2_fn, p2, 1, @ptrCast(&t2_args[0])) };
}

fn wtgMakeWasmErrorCtor(ctx: *JSContext, global: JSValue, err_proto: JSValue, name_str: []const u8): JSValue {
    * = global;
    * = err_proto;
    let buf: [256]u8 = @splat(0);
    const code = std.fmt.bufPrint(
        buf[0..255],
        "(class {s} extends Error {{ constructor(m) {{ super(m); this.name = \"{s}\"; }} }})",
        .{ name_str, name_str },
    ) catch "";
    if (code.len > 0) {
        const cls = unsafe { JS_Eval(ctx, code.ptr, code.len, "<wasm>", 0) };
        if (!jsIsException(cls) && JS_IsFunction(ctx, cls)) {
            const proto = unsafe { JS_GetPropertyStr(ctx, cls, "prototype") };
            if (wtgIsObj(proto)) {
                const nv = jsNewString(ctx, name_str);
                unsafe { * = JS_SetPropertyStr(ctx, proto, "name", nv); }
            }
            JS_FreeValue(ctx, proto);
            return cls;
        }
        wtgClearExc(ctx);
    }
    const nv = jsNewString(ctx, name_str);
    defer JS_FreeValue(ctx, nv);
    let fd: [1]JSValue = [ nv ];
    return unsafe { JS_NewCFunctionData2(ctx, wtgWasmErrCtor, "WasmError", 1, 0, 1, @ptrCast(&fd[0])) };
}

@c fn wtgWasmFuncWrapperCall(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const target_fn = unsafe { func_data[0] };
    return unsafe { JS_Call(ctx, target_fn, jsUndefined(), argc, @constCast(argv)) };
}

@c fn wtgWasmFuncProtoType(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wtgWasmIsExportedFunc(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Function.prototype.type: receiver is not a WebAssembly.Function");
    }
    const p_arr = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_func_params") };
    const r_arr = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_func_results") };
    const out = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, out, "parameters", if (JS_IsArray(p_arr)) p_arr else JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, out, "results", if (JS_IsArray(r_arr)) r_arr else JS_NewArray(ctx));
    }
    if (!JS_IsArray(p_arr)) JS_FreeValue(ctx, p_arr);
    if (!JS_IsArray(r_arr)) JS_FreeValue(ctx, r_arr);
    return out;
}

@c fn wtgWasmFunctionCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Function: must be invoked with 'new'");
    }
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "WebAssembly.Function: 2 arguments required");
    }
    const desc = wtgGetArg(argc, argv, 0);
    const fn_arg = wtgGetArg(argc, argv, 1);
    if (!wtgIsObj(desc)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Function: descriptor must be an object");
    }
    const p_val = unsafe { JS_GetPropertyStr(ctx, desc, "parameters") };
    if (jsIsException(p_val)) return p_val;
    if (jsIsUndefined(p_val)) {
        JS_FreeValue(ctx, p_val);
        return webidlThrowTypeError(ctx, "WebAssembly.Function: 'parameters' is required");
    }
    const alloc = std.heap.c_allocator;
    const p_kinds_opt = wtgWasmParseValueTypeList(ctx, alloc, p_val, true);
    JS_FreeValue(ctx, p_val);
    if (p_kinds_opt == null) return jsException();
    const p_kinds = p_kinds_opt.?;
    defer if (p_kinds.len > 0) unsafe { alloc.free(p_kinds); }

    const r_val = unsafe { JS_GetPropertyStr(ctx, desc, "results") };
    if (jsIsException(r_val)) return r_val;
    if (jsIsUndefined(r_val)) {
        JS_FreeValue(ctx, r_val);
        return webidlThrowTypeError(ctx, "WebAssembly.Function: 'results' is required");
    }
    const r_kinds_opt = wtgWasmParseValueTypeList(ctx, alloc, r_val, true);
    JS_FreeValue(ctx, r_val);
    if (r_kinds_opt == null) return jsException();
    const r_kinds = r_kinds_opt.?;
    defer if (r_kinds.len > 0) unsafe { alloc.free(r_kinds); }

    if (!JS_IsFunction(ctx, fn_arg)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Function: argument 1 must be a function");
    }

    let fdata: [1]JSValue = [ fn_arg ];
    const wrapped = unsafe { JS_NewCFunctionData2(ctx, wtgWasmFuncWrapperCall, "", @as(i32, @intCast(p_kinds.len)), 0, 1, @ptrCast(&fdata[0])) };
    if (jsIsException(wrapped)) return wrapped;

    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, wrapped, proto);
    }
    JS_FreeValue(ctx, proto);

    const p_out = JS_NewArray(ctx);
    let pi: u32 = 0;
    while (pi < @as(u32, @intCast(p_kinds.len))) : (pi += 1) {
        * = JS_SetPropertyUint32(ctx, p_out, pi, jsNewString(ctx, wtgWasmValueTypeToStr(p_kinds[pi])));
    }
    const r_out = JS_NewArray(ctx);
    let ri: u32 = 0;
    while (ri < @as(u32, @intCast(r_kinds.len))) : (ri += 1) {
        * = JS_SetPropertyUint32(ctx, r_out, ri, jsNewString(ctx, wtgWasmValueTypeToStr(r_kinds[ri])));
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, wrapped, "__cap_wasm_is_func", jsBool(true), 0);
        * = JS_DefinePropertyValueStr(ctx, wrapped, "__cap_wasm_func_params", p_out, 0);
        * = JS_DefinePropertyValueStr(ctx, wrapped, "__cap_wasm_func_results", r_out, 0);
    }
    return wrapped;
}

@c fn wtgWasmAbsModSrcCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "AbstractModuleSource is not a constructor");
}

@c fn wtgWasmAbsModSrcToStringTag(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wtgIsObj(this_val)) return jsUndefined();
    if (JS_GetOpaque(this_val, wasm_core.g_wasm_mod_class_id) != null) {
        return jsNewString(ctx, "WebAssembly.Module");
    }
    return jsUndefined();
}

@c fn wtgWasmGetJSTagData(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn wtgWasmSuspendingCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Suspending must be invoked with 'new'");
    }
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "WebAssembly.Suspending: Argument 0 must be a function");
    }
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, obj, "__cap_wasm_suspending_fn", JS_DupValue(ctx, argv[0]), 0);
    }
    return obj;
}

@c fn wtgWasmPromisingWrapperCall(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const target_fn = unsafe { func_data[0] };
    wasm_core.g_wasm_jspi_depth += 1;
    defer {
        if (wasm_core.g_wasm_jspi_depth > 0) wasm_core.g_wasm_jspi_depth -= 1;
    }
    const res = unsafe { JS_Call(ctx, target_fn, this_val, argc, @ptrCast(@constCast(argv))) };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return wtgPromiseReject(ctx, global, exc);
    }
    defer JS_FreeValue(ctx, res);
    return wtgPromiseResolve(ctx, global, res);
}

@c fn wtgWasmPromising(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "WebAssembly.promising: Argument 0 must be a function");
    }
    const target = unsafe { argv[0] };
    if (!wtgWasmIsExportedFunc(ctx, target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.promising: Argument 0 must be a WebAssembly exported function");
    }
    let fd: [1]JSValue = [ target ];
    return unsafe { JS_NewCFunctionData2(ctx, wtgWasmPromisingWrapperCall, "promising", 0, 0, 1, @ptrCast(&fd[0])) };
}

pub fn installWebAssemblyFallback(ctx: *JSContext, global: JSValue) {
    const cur = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    const is_undef = jsIsUndefined(cur);
    JS_FreeValue(ctx, cur);
    if (!is_undef) return;

    const err_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Error") };
    const err_proto = unsafe { JS_GetPropertyStr(ctx, err_ctor, "prototype") };
    JS_FreeValue(ctx, err_ctor);
    defer JS_FreeValue(ctx, err_proto);

    const ce = wtgMakeWasmErrorCtor(ctx, global, err_proto, "CompileError");
    const le = wtgMakeWasmErrorCtor(ctx, global, err_proto, "LinkError");
    const re = wtgMakeWasmErrorCtor(ctx, global, err_proto, "RuntimeError");
    const se = wtgMakeWasmErrorCtor(ctx, global, err_proto, "SuspendError");

    wtgEnsureWasmModClass(ctx);

    const abs_mod_src_proto = JS_NewObject(ctx);
    {
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
        const tst_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "toStringTag") };
        JS_FreeValue(ctx, sym_ctor);
        if (!jsIsUndefined(tst_sym) && !jsIsException(tst_sym)) {
            const tst_atom = unsafe { JS_ValueToAtom(ctx, tst_sym) };
            const tst_getter = JS_NewCFunction2(ctx, wtgWasmAbsModSrcToStringTag, "get [Symbol.toStringTag]", 0, JS_CFUNC_generic, 0);
            * = JS_DefinePropertyGetSet(ctx, abs_mod_src_proto, tst_atom, tst_getter, jsUndefined(), JS_PROP_CONFIGURABLE);
            JS_FreeAtom(ctx, tst_atom);
        }
        JS_FreeValue(ctx, tst_sym);
    }
    const abs_mod_src_ctor = JS_NewCFunction2(ctx, wtgWasmAbsModSrcCtor, "AbstractModuleSource", 0, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, abs_mod_src_ctor, abs_mod_src_proto);

    const mod_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, mod_proto, "WebAssembly.Module");
    JS_SetClassProto(ctx, wasm_core.g_wasm_mod_class_id, JS_DupValue(ctx, mod_proto));
    const mod_ctor = JS_NewCFunction2(ctx, wtgWasmModuleCtor, "Module", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, mod_ctor, mod_proto);
    webidlDefineMethod(ctx, mod_ctor, "exports", wtgWasmModuleExports, 1);
    webidlDefineMethod(ctx, mod_ctor, "imports", wtgWasmModuleImports, 1);
    webidlDefineMethod(ctx, mod_ctor, "customSections", wtgWasmModuleCustomSections, 2);
    JS_FreeValue(ctx, mod_proto);
    JS_FreeValue(ctx, abs_mod_src_proto);
    JS_FreeValue(ctx, abs_mod_src_ctor);

    wtgEnsureWasmInstClass(ctx);

    const inst_proto = JS_NewObject(ctx);
    wtgWasmDefineAccessor(ctx, inst_proto, "exports", "get exports", wtgWasmInstGetExports, null, null);
    webidlDefineToStringTag(ctx, inst_proto, "WebAssembly.Instance");
    JS_SetClassProto(ctx, wasm_core.g_wasm_inst_class_id, JS_DupValue(ctx, inst_proto));
    const inst_ctor = JS_NewCFunction2(ctx, wtgWasmInstanceCtor, "Instance", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, inst_ctor, inst_proto);
    JS_FreeValue(ctx, inst_proto);

    wtgEnsureWasmTableClass(ctx);
    const table_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_table_class_id);
    const table_ctor = JS_NewCFunction2(ctx, wtgWasmTableCtor, "Table", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, table_ctor, table_proto);
    JS_FreeValue(ctx, table_proto);

    wtgEnsureWasmGlobalClass(ctx);
    const global_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_global_class_id);
    const global_ctor = JS_NewCFunction2(ctx, wtgWasmGlobalCtor, "Global", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, global_ctor, global_proto);
    JS_FreeValue(ctx, global_proto);

    wtgEnsureWasmTagClass(ctx);
    const tag_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_tag_class_id);
    const tag_ctor = JS_NewCFunction2(ctx, wtgWasmTagCtor, "Tag", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, tag_ctor, tag_proto);
    const jstag_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_tag_class_id);
    if (!jsIsException(jstag_obj)) {
        const jst_data_opt = unsafe { std.heap.c_allocator.create(WasmTagObjData) } catch null;
        if (jd := jst_data_opt) {
            if (jp_raw := unsafe { std.heap.c_allocator.alloc(u8, 1) } catch null) {
                let jp = jp_raw;
                jp[0] = WASM_GLOBAL_KIND_EXTERNREF;
                jd.* = WasmTagObjData{ params: jp, rec_idx: 0, rec_bytes: [] };
            } else {
                jd.* = WasmTagObjData{ params: [], rec_idx: 0, rec_bytes: [] };
            }
            * = JS_SetOpaque(jstag_obj, jd);
        }
    }
    JS_FreeValue(ctx, tag_proto);

    wtgEnsureWasmExcClass(ctx);
    const exc_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_exc_class_id);
    const exc_ctor = JS_NewCFunction2(ctx, wtgWasmExcCtor, "Exception", 2, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, exc_ctor, exc_proto);
    JS_FreeValue(ctx, exc_proto);

    const fn_global = unsafe { JS_GetPropertyStr(ctx, global, "Function") };
    const fn_global_proto = unsafe { JS_GetPropertyStr(ctx, fn_global, "prototype") };
    JS_FreeValue(ctx, fn_global);
    const wasm_fn_proto = JS_NewObject(ctx);
    if (wtgIsObj(fn_global_proto)) {
        * = JS_SetPrototype(ctx, wasm_fn_proto, fn_global_proto);
    }
    JS_FreeValue(ctx, fn_global_proto);
    webidlDefineMethod(ctx, wasm_fn_proto, "type", wtgWasmFuncProtoType, 0);
    webidlDefineToStringTag(ctx, wasm_fn_proto, "WebAssembly.Function");
    const wasm_fn_ctor = JS_NewCFunction2(ctx, wtgWasmFunctionCtor, "Function", 2, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, wasm_fn_ctor, wasm_fn_proto);
    JS_FreeValue(ctx, wasm_fn_proto);

    const susp_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, susp_proto, "WebAssembly.Suspending");
    const susp_ctor = JS_NewCFunction2(ctx, wtgWasmSuspendingCtor, "Suspending", 1, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, susp_ctor, susp_proto);
    JS_FreeValue(ctx, susp_proto);

    const wasm_ns = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, wasm_ns, "WebAssembly");
    const ne_flags: i32 = JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "CompileError", ce, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "LinkError", le, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "RuntimeError", re, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "SuspendError", se, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Module", mod_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Instance", inst_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Table", table_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Global", global_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Tag", tag_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Exception", exc_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Function", wasm_fn_ctor, ne_flags);
        * = JS_DefinePropertyValueStr(ctx, wasm_ns, "Suspending", susp_ctor, ne_flags);
    }
    {
        let jt_fd: [1]JSValue = [ jstag_obj ];
        const jt_getter = unsafe { JS_NewCFunctionData2(ctx, wtgWasmGetJSTagData, "get JSTag", 0, 0, 1, @ptrCast(&jt_fd[0])) };
        const jt_atom = JS_NewAtom(ctx, "JSTag");
        * = JS_DefinePropertyGetSet(ctx, wasm_ns, jt_atom, jt_getter, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, jt_atom);
        JS_FreeValue(ctx, jstag_obj);
    }
    webidlDefineMethod(ctx, wasm_ns, "validate", wtgWasmValidate, 1);
    webidlDefineMethod(ctx, wasm_ns, "compile", wtgWasmCompile, 1);
    webidlDefineMethod(ctx, wasm_ns, "instantiate", wtgWasmInstantiate, 1);
    webidlDefineMethod(ctx, wasm_ns, "compileStreaming", wtgWasmCompileStreaming, 1);
    webidlDefineMethod(ctx, wasm_ns, "instantiateStreaming", wtgWasmInstantiateStreaming, 1);
    webidlDefineMethod(ctx, wasm_ns, "promising", wtgWasmPromising, 1);

    wtgSetGlobalNonEnum(ctx, global, "WebAssembly", wasm_ns);
    JS_FreeValue(ctx, wasm_ns);
    webidlDefineMethod(ctx, global, "__capWasmSyncGlobalPair", wtgWasmSyncGlobalPair, 5);
}

pub fn installWasmMemoryFallbacks(ctx: *JSContext, global: JSValue) {
    let wasm_obj = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    if (!wtgIsObj(wasm_obj)) {
        JS_FreeValue(ctx, wasm_obj);
        wasm_obj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, global, "WebAssembly", JS_DupValue(ctx, wasm_obj)); }
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        if (wtgIsObj(gt) && !wtgSameObj(gt, global)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, "WebAssembly", JS_DupValue(ctx, wasm_obj)); }
        }
        JS_FreeValue(ctx, gt);
    }
    defer JS_FreeValue(ctx, wasm_obj);

    const ne_flags: i32 = JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE;
    const cur_mem = unsafe { JS_GetPropertyStr(ctx, wasm_obj, "Memory") };
    const has_mem = JS_IsFunction(ctx, cur_mem);
    JS_FreeValue(ctx, cur_mem);
    if (!has_mem) {
        wtgEnsureWasmMemClass(ctx);
        const mem_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_mem_class_id);
        const mem_ctor = JS_NewCFunction2(ctx, wtgWasmMemoryCtor, "Memory", 1, JS_CFUNC_constructor, 0);
        JS_SetConstructor(ctx, mem_ctor, mem_proto);
        JS_FreeValue(ctx, mem_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, wasm_obj, "Memory", mem_ctor, ne_flags); }
    }

    const cur_table = unsafe { JS_GetPropertyStr(ctx, wasm_obj, "Table") };
    const has_table = JS_IsFunction(ctx, cur_table);
    JS_FreeValue(ctx, cur_table);
    if (!has_table) {
        wtgEnsureWasmTableClass(ctx);
        const table_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_table_class_id);
        const table_ctor = JS_NewCFunction2(ctx, wtgWasmTableCtor, "Table", 1, JS_CFUNC_constructor, 0);
        JS_SetConstructor(ctx, table_ctor, table_proto);
        JS_FreeValue(ctx, table_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, wasm_obj, "Table", table_ctor, ne_flags); }
    }

    const cur_global = unsafe { JS_GetPropertyStr(ctx, wasm_obj, "Global") };
    const has_global = JS_IsFunction(ctx, cur_global);
    JS_FreeValue(ctx, cur_global);
    if (!has_global) {
        wtgEnsureWasmGlobalClass(ctx);
        const global_proto = JS_GetClassProto(ctx, wasm_core.g_wasm_global_class_id);
        const global_ctor = JS_NewCFunction2(ctx, wtgWasmGlobalCtor, "Global", 1, JS_CFUNC_constructor, 0);
        JS_SetConstructor(ctx, global_ctor, global_proto);
        JS_FreeValue(ctx, global_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, wasm_obj, "Global", global_ctor, ne_flags); }
    }
}
