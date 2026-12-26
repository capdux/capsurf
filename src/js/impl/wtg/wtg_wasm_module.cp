// src/js/impl/wtg/wtg_wasm_module.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JSClassDef,
    JSGCObjectHeader,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObjectClass,
    JS_SetOpaque,
    JS_GetOpaque,
    JS_SetClassProto,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_SetPrototype,
    JS_Call,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_Throw,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import {
    webidlDefineMethod,
    webidlDefineToStringTag,
    webidlThrowTypeError,
    webidlThrowRangeError,
} from "../../webidl_runtime.cp";
import { ManagedVec } from "cap:col";
import {
    WASM_KIND_FUNC,
    WASM_KIND_TABLE,
    WASM_KIND_MEMORY,
    WASM_KIND_GLOBAL,
    WASM_VALKIND_I32,
    WASM_VALKIND_I64,
    WASM_VALKIND_F32,
    WASM_VALKIND_F64,
    WASMMemoryInstance,
    WASMModuleCommon,
    WasmInstanceT,
    WasmExportT,
    WasmImportT,
    WasmTableInstT,
    WasmExternT,
    WasmModuleHandle,
    wasmRtGetImportCount,
    wasmRtGetImportType,
    wasmRtGetExportCount,
    wasmRtGetExportType,
    wasmRtMemoryGetMaxPageCount,
    wasmRtMemoryGetBytesPerPage,
    wasmRtMemoryGetShared,
    wasmRtMemoryGetBaseAddress,
    wasmRtMemoryEnlarge,
    wasmRtGetExportTableInst,
    wasmRtExternDelete,
    wasmValI32,
    wasmLoadModule,
    wasmRtClassicLoad,
    wasmReadUleb32,
    wasmParseBinaryImports,
    wasmParseBinaryExports,
    wasm_runtime_unload,
    wasm_instance_delete,
    wasm_extern_delete,
} from "../../wasm_rt.cp";
import * as wasm_core from "./wtg_wasm_core.cp";
import {
    JS_DetachArrayBuffer,
    JS_GetClassProto,
    JS_GetOpaque2,
    JS_GetRuntime,
    JS_NewArrayBuffer,
    JS_NewArrayBufferCopy,
    JS_NewBigInt64,
    JS_ToBigInt64,
    wtgClearExc,
    wtgDupeZ,
    wtgGetArg,
    wtgIsObj,
    wtgSameObj,
    wtgToSlice,
    wtgWasmDefineAccessor,
} from "./wtg_common.cp";
import {
    WASM_GLOBAL_KIND_EXTERNREF,
    WASM_GLOBAL_KIND_FUNCREF,
    WASM_GLOBAL_KIND_V128,
    WASM_MAX_PAGES,
    WASM_PAGE_SIZE,
    WASM_TABLE_MAX_CAP,
    WasmExceptionObjData,
    WasmGlobalBinding,
    WasmGlobalObjData,
    WasmInstObjData,
    WasmMemoryBacking,
    WasmMemoryData,
    WasmModObjData,
    WasmTableObjData,
    WasmTagObjData,
    wasm_global_delete,
    wasm_global_get,
    wasm_global_set,
    wtgJsToWasmVal,
    wtgWasmCreateBackingMemory,
    wtgWasmCreateBackingTable,
    wtgWasmErrBufSlice,
    wtgWasmExtractBytes,
    wtgWasmGetGcPtr,
    wtgWasmIsExportedFunc,
    wtgWasmMemCurPages,
    wtgWasmModRelease,
    wtgWasmThrowCompileError,
    wtgWasmThrowRuntimeError,
    wtgWasmValToJs,
} from "./wtg_wasm_core.cp";

@c {
    fn wasm_obj_is_array_obj(obj: *!?): bool;
    fn wasm_array_obj_length(array_obj: *!?): u32;
    fn wasm_array_obj_get_elem(array_obj: *!?, elem_idx: u32, sign_extend: bool, value: *!?);
    fn wasm_array_obj_set_elem(array_obj: *!?, elem_idx: u32, value: *!?);
}

const MAX_WASM_MOD_CLONES: usize = 64;

struct WasmModCloneEntry {
    id: u32 = 0;
    data: (*WasmModObjData)? = null;
}

@tls let g_wasm_mod_clones: [MAX_WASM_MOD_CLONES]WasmModCloneEntry = [WasmModCloneEntry{}; MAX_WASM_MOD_CLONES];

@tls let g_wasm_mod_next_clone_id: u32 = 1;

pub fn wasmModuleCloneId(ctx: *JSContext, val: JSValue): u32 {
    * = ctx;
    if (wasm_core.g_wasm_mod_class_id == 0) return 0;
    if (!wtgIsObj(val)) return 0;
    const mod_ptr = JS_GetOpaque(val, wasm_core.g_wasm_mod_class_id);
    if (mod_ptr == null) return 0;
    let mod_data = unsafe { @as(*WasmModObjData, @ptrCast(mod_ptr.?)) };
    let slot_idx: usize = MAX_WASM_MOD_CLONES;
    let i: usize = 0;
    while (i < MAX_WASM_MOD_CLONES) : (i += 1) {
        if (g_wasm_mod_clones[i].id == 0) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx >= MAX_WASM_MOD_CLONES) {
        return 0;
    }
    const id = g_wasm_mod_next_clone_id;
    g_wasm_mod_next_clone_id +%= 1;
    if (g_wasm_mod_next_clone_id == 0 || g_wasm_mod_next_clone_id > 0x7fff_ffff) {
        g_wasm_mod_next_clone_id = 1;
    }
    mod_data.ref_count += 1;
    g_wasm_mod_clones[slot_idx] = WasmModCloneEntry{
        id: id,
        data: mod_data,
    };
    return id;
}

pub fn wasmModuleFromCloneId(ctx: *JSContext, id: u32): JSValue {
    if (id == 0) return jsUndefined();
    wtgEnsureWasmModClass(ctx);
    let i: usize = 0;
    while (i < MAX_WASM_MOD_CLONES) : (i += 1) {
        if (g_wasm_mod_clones[i].id == id) {
            if (mod_data := g_wasm_mod_clones[i].data) {
                g_wasm_mod_clones[i].id = 0;
                g_wasm_mod_clones[i].data = null;
                const mod_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_mod_class_id);
                if (jsIsException(mod_obj)) {
                    wtgWasmModRelease(mod_data);
                    return mod_obj;
                }
                const global = JS_GetGlobalObject(ctx);
                const wa = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
                const mod_ctor = unsafe { JS_GetPropertyStr(ctx, wa, "Module") };
                const proto = unsafe { JS_GetPropertyStr(ctx, mod_ctor, "prototype") };
                if (wtgIsObj(proto)) {
                    * = JS_SetPrototype(ctx, mod_obj, proto);
                }
                JS_FreeValue(ctx, proto);
                JS_FreeValue(ctx, mod_ctor);
                JS_FreeValue(ctx, wa);
                JS_FreeValue(ctx, global);
                * = JS_SetOpaque(mod_obj, mod_data);
                return mod_obj;
            }
            g_wasm_mod_clones[i].id = 0;
            return jsUndefined();
        }
    }
    return jsUndefined();
}

@c fn wtgWasmModFinalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_mod_class_id)) {
        let data = unsafe { @as(*WasmModObjData, @ptrCast(ptr)) };
        wtgWasmModRelease(data);
    }
}

pub fn wtgWasmThrowUncaughtException(ctx: *JSContext): JSValue {
    const alloc = std.heap.c_allocator;
    let exc_data = unsafe { alloc.create(WasmExceptionObjData) } catch {
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    exc_data.* = WasmExceptionObjData{
        tag_val: jsUndefined(),
        args: null,
        args_len: 0,
        has_stack: false,
    };
    wtgEnsureWasmExcClass(ctx);
    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_exc_class_id);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(exc_data); }
        return obj;
    }
    * = JS_SetOpaque(obj, exc_data);
    return JS_Throw(ctx, obj);
}

fn wtgWasmSkipSleb(bytes: []const u8, start: usize): usize? {
    let pos = start;
    let i: usize = 0;
    while (i < 10) : (i += 1) {
        if (pos >= bytes.len) return null;
        const b = bytes[pos];
        pos += 1;
        if ((b & 0x80) == 0) return pos;
    }
    return null;
}

fn wtgWasmSkipValType(bytes: []const u8, start: usize): usize? {
    if (start >= bytes.len) return null;
    const b = bytes[start];
    if (b == 0x63 || b == 0x64) {
        return wtgWasmSkipSleb(bytes, start + 1);
    }
    return start + 1;
}

fn wtgWasmSkipMemArg(bytes: []const u8, start: usize): usize? {
    const al = wasmReadUleb32(bytes, start);
    if (!al.ok) return null;
    let p = al.next;
    if ((al.val & 0x40) != 0) {
        const mem_r = wasmReadUleb32(bytes, p);
        if (!mem_r.ok) return null;
        p = mem_r.next;
    }
    const off = wasmReadUleb32(bytes, p);
    if (!off.ok) return null;
    return off.next;
}

fn wtgWasmStepInstr(body: []const u8, start: usize): usize? {
    if (start >= body.len) return null;
    const op = body[start];
    let pos = start + 1;

    if (op == 0x00 || op == 0x01 || op == 0x05 || op == 0x0a || op == 0x0b || op == 0x0f ||
        op == 0x19 || op == 0x1a || op == 0x1b || op == 0xd1 || op == 0xd3 || op == 0xd4 ||
        (op >= 0x45 && op <= 0xc4)) {
        return pos;
    } else if (op == 0x02 || op == 0x03 || op == 0x04 || op == 0x06) {
        return wtgWasmSkipSleb(body, pos);
    } else if (op == 0x07 || op == 0x08 || op == 0x09 || op == 0x0c || op == 0x0d ||
               op == 0x10 || op == 0x12 || op == 0x14 || op == 0x15 || op == 0x18 ||
               (op >= 0x20 && op <= 0x26) || op == 0x3f || op == 0x40 ||
               op == 0xd2 || op == 0xd5 || op == 0xd6) {
        const r = wasmReadUleb32(body, pos);
        if (!r.ok) return null;
        return r.next;
    } else if (op == 0x0e) {
        const cnt = wasmReadUleb32(body, pos);
        if (!cnt.ok) return null;
        pos = cnt.next;
        let i: u32 = 0;
        while (i <= cnt.val) : (i += 1) {
            const r = wasmReadUleb32(body, pos);
            if (!r.ok) return null;
            pos = r.next;
        }
        return pos;
    } else if (op == 0x11 || op == 0x13) {
        const r1 = wasmReadUleb32(body, pos);
        if (!r1.ok) return null;
        const r2 = wasmReadUleb32(body, r1.next);
        if (!r2.ok) return null;
        return r2.next;
    } else if (op == 0x1c) {
        const cnt = wasmReadUleb32(body, pos);
        if (!cnt.ok) return null;
        pos = cnt.next;
        let i: u32 = 0;
        while (i < cnt.val) : (i += 1) {
            const nxt = wtgWasmSkipValType(body, pos);
            if (nxt == null) return null;
            pos = nxt.?;
        }
        return pos;
    } else if (op == 0x1f) {
        const bt = wtgWasmSkipSleb(body, pos);
        if (bt == null) return null;
        const cnt = wasmReadUleb32(body, bt.?);
        if (!cnt.ok) return null;
        pos = cnt.next;
        let i: u32 = 0;
        while (i < cnt.val) : (i += 1) {
            if (pos >= body.len) return null;
            const kind = body[pos];
            pos += 1;
            if (kind == 0 || kind == 1) {
                const tr = wasmReadUleb32(body, pos);
                if (!tr.ok) return null;
                pos = tr.next;
            }
            const lr = wasmReadUleb32(body, pos);
            if (!lr.ok) return null;
            pos = lr.next;
        }
        return pos;
    } else if (op >= 0x28 && op <= 0x3e) {
        return wtgWasmSkipMemArg(body, pos);
    } else if (op == 0x41 || op == 0x42 || op == 0xd0) {
        return wtgWasmSkipSleb(body, pos);
    } else if (op == 0x43) {
        if (pos + 4 > body.len) return null;
        return pos + 4;
    } else if (op == 0x44) {
        if (pos + 8 > body.len) return null;
        return pos + 8;
    } else if (op == 0xfb) {
        const sub_r = wasmReadUleb32(body, pos);
        if (!sub_r.ok) return null;
        pos = sub_r.next;
        const sub = sub_r.val;
        if (sub == 0x0f || (sub >= 0x1a && sub <= 0x1e)) {
            return pos;
        } else if (sub == 0x00 || sub == 0x01 || sub == 0x06 || sub == 0x07 ||
                   sub == 0x0b || sub == 0x0c || sub == 0x0d || sub == 0x0e || sub == 0x10) {
            const r1 = wasmReadUleb32(body, pos);
            if (!r1.ok) return null;
            return r1.next;
        } else if ((sub >= 0x02 && sub <= 0x05) || sub == 0x08 || sub == 0x09 ||
                   sub == 0x0a || sub == 0x11 || sub == 0x12 || sub == 0x13) {
            const r1 = wasmReadUleb32(body, pos);
            if (!r1.ok) return null;
            const r2 = wasmReadUleb32(body, r1.next);
            if (!r2.ok) return null;
            return r2.next;
        } else if (sub >= 0x14 && sub <= 0x17) {
            return wtgWasmSkipSleb(body, pos);
        } else if (sub == 0x18 || sub == 0x19) {
            if (pos >= body.len) return null;
            pos += 1;
            const lr = wasmReadUleb32(body, pos);
            if (!lr.ok) return null;
            const rt1 = wtgWasmSkipSleb(body, lr.next);
            if (rt1 == null) return null;
            return wtgWasmSkipSleb(body, rt1.?);
        }
        return null;
    } else if (op == 0xfc) {
        const sub_r = wasmReadUleb32(body, pos);
        if (!sub_r.ok) return null;
        pos = sub_r.next;
        const sub = sub_r.val;
        if (sub <= 7) {
            return pos;
        } else if (sub == 8) {
            const r1 = wasmReadUleb32(body, pos);
            if (!r1.ok || r1.next >= body.len) return null;
            return r1.next + 1;
        } else if (sub == 9 || sub == 11 || sub == 13 || sub == 15 || sub == 16 || sub == 17) {
            const r1 = wasmReadUleb32(body, pos);
            if (!r1.ok) return null;
            return r1.next;
        } else if (sub == 10 || sub == 12 || sub == 14) {
            const r1 = wasmReadUleb32(body, pos);
            if (!r1.ok) return null;
            const r2 = wasmReadUleb32(body, r1.next);
            if (!r2.ok) return null;
            return r2.next;
        }
        return null;
    } else if (op == 0xfd) {
        const sub_r = wasmReadUleb32(body, pos);
        if (!sub_r.ok) return null;
        pos = sub_r.next;
        const sub = sub_r.val;
        if (sub == 0x0c || sub == 0x0d) {
            if (pos + 16 > body.len) return null;
            return pos + 16;
        } else if (sub >= 0x15 && sub <= 0x22) {
            if (pos + 1 > body.len) return null;
            return pos + 1;
        } else if (sub <= 0x0b || sub == 0x5c || sub == 0x5d) {
            return wtgWasmSkipMemArg(body, pos);
        } else if (sub >= 0x54 && sub <= 0x5b) {
            const ma = wtgWasmSkipMemArg(body, pos);
            if (ma == null || ma.? + 1 > body.len) return null;
            return ma.? + 1;
        }
        return pos;
    } else if (op == 0xfe) {
        const sub_r = wasmReadUleb32(body, pos);
        if (!sub_r.ok) return null;
        pos = sub_r.next;
        if (sub_r.val == 0x03) {
            if (pos + 1 > body.len) return null;
            return pos + 1;
        }
        return wtgWasmSkipMemArg(body, pos);
    }
    return null;
}

fn wtgWasmSkipBodyLocals(body: []const u8): usize? {
    const lc_res = wasmReadUleb32(body, 0);
    if (!lc_res.ok) return null;
    let pos = lc_res.next;
    let li: u32 = 0;
    while (li < lc_res.val) : (li += 1) {
        const cnt_res = wasmReadUleb32(body, pos);
        if (!cnt_res.ok) return null;
        const vt_nxt = wtgWasmSkipValType(body, cnt_res.next);
        if (vt_nxt == null) return null;
        pos = vt_nxt.?;
    }
    return pos;
}

fn wtgWasmNeedsClassicLegacyEH(bytes: []const u8): bool {
    if (bytes.len < 8) return false;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return false;
    if (bytes[4] != 0x01 || bytes[5] != 0x00 || bytes[6] != 0x00 || bytes[7] != 0x00) return false;
    let pos: usize = 8;
    let has_legacy_eh: bool = false;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return false;
        const sec_start = slen_res.next;
        const sec_end = sec_start + @as(usize, slen_res.val);
        if (sec_end < sec_start || sec_end > bytes.len) return false;
        if (sid == 10) {
            const sec = bytes[sec_start..sec_end];
            const fc_res = wasmReadUleb32(sec, 0);
            if (!fc_res.ok) return false;
            let bp = fc_res.next;
            let fi: u32 = 0;
            while (fi < fc_res.val) : (fi += 1) {
                const bsz_res = wasmReadUleb32(sec, bp);
                if (!bsz_res.ok) return false;
                const b_start = bsz_res.next;
                const b_end = b_start + @as(usize, bsz_res.val);
                if (b_end < b_start || b_end > sec.len) return false;
                const body = sec[b_start..b_end];
                const code_start_opt = wtgWasmSkipBodyLocals(body);
                if (code_start_opt == null) return false;
                let ip = code_start_opt.?;
                while (ip < body.len) {
                    const op = body[ip];
                    if (op == 0x1f || op == 0x0a) return false;
                    if (op == 0x06 || op == 0x07 || op == 0x08 || op == 0x09 || op == 0x18 || op == 0x19) {
                        has_legacy_eh = true;
                    }
                    const nxt = wtgWasmStepInstr(body, ip);
                    if (nxt == null) return false;
                    ip = nxt.?;
                }
                bp = b_end;
            }
        }
        pos = sec_end;
    }
    return has_legacy_eh;
}

pub @c fn wtgWasmModuleCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Module: must be invoked with 'new'");
    }
    const alloc = std.heap.c_allocator;
    const bytes_opt = wtgWasmExtractBytes(ctx, alloc, wtgGetArg(argc, argv, 0));
    if (bytes_opt == null) {
        return webidlThrowTypeError(ctx, "WebAssembly: Argument 0 must be a buffer source");
    }
    const u8_bytes = bytes_opt.?;
    defer unsafe { alloc.free(u8_bytes); }

    let err_buf: [256]u8 = @splat(0);
    let handle = WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [], use_classic: false };
    if (wtgWasmNeedsClassicLegacyEH(u8_bytes)) {
        if (c_copy := unsafe { alloc.alloc(u8, u8_bytes.len) } catch null) {
            @memcpy(c_copy, u8_bytes);
            if (c_raw := wasmRtClassicLoad(c_copy.ptr, @as(u32, @intCast(c_copy.len)), unsafe { @ptrCast(&err_buf[0]) }, 256)) {
                if (c_orig := unsafe { alloc.alloc(u8, u8_bytes.len) } catch null) {
                    @memcpy(c_orig, u8_bytes);
                    handle = WasmModuleHandle{ raw: c_raw, bytecode: c_copy, orig_bytecode: c_orig, use_classic: true };
                } else {
                    handle = WasmModuleHandle{ raw: c_raw, bytecode: c_copy, orig_bytecode: [], use_classic: true };
                }
            } else {
                unsafe { alloc.free(c_copy); }
            }
        }
    }
    if (!handle.isValid()) {
        handle = wasmLoadModule(alloc, u8_bytes, err_buf[0..256]);
    }
    if (!handle.isValid()) {
        const msg = wtgWasmErrBufSlice(err_buf[0..256]);
        return wtgWasmThrowCompileError(ctx, if (msg.len > 0) msg else "Failed to compile WebAssembly module");
    }

    let builtin_js_string: bool = false;
    let has_imported_string_constants: bool = false;
    let imported_string_constants: []u8 = [];
    if (argc >= 2) {
        const opts = wtgGetArg(argc, argv, 1);
        if (wtgIsObj(opts)) {
            const b_val = unsafe { JS_GetPropertyStr(ctx, opts, "builtins") };
            if (!jsIsException(b_val) && JS_IsArray(b_val)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, b_val, "length") };
                let blen: i32 = 0;
                * = JS_ToInt32(ctx, &blen, len_v);
                JS_FreeValue(ctx, len_v);
                let bi: i32 = 0;
                while (bi < blen) : (bi += 1) {
                    const elem = JS_GetPropertyUint32(ctx, b_val, @as(u32, @intCast(bi)));
                    if (!jsIsException(elem)) {
                        const es = wtgToSlice(ctx, alloc, elem);
                        if (std.mem.eql(u8, es, "js-string")) builtin_js_string = true;
                        unsafe { alloc.free(es); }
                        JS_FreeValue(ctx, elem);
                    } else {
                        wtgClearExc(ctx);
                    }
                }
            } else if (jsIsException(b_val)) {
                wtgClearExc(ctx);
            }
            if (!jsIsException(b_val)) JS_FreeValue(ctx, b_val);

            const isc_val = unsafe { JS_GetPropertyStr(ctx, opts, "importedStringConstants") };
            if (!jsIsException(isc_val) && !jsIsUndefined(isc_val) && !jsIsNull(isc_val)) {
                has_imported_string_constants = true;
                imported_string_constants = wtgToSlice(ctx, alloc, isc_val);
            } else if (jsIsException(isc_val)) {
                wtgClearExc(ctx);
            }
            if (!jsIsException(isc_val)) JS_FreeValue(ctx, isc_val);
        }
    }

    if (has_imported_string_constants) {
        const bin_imports_v = wasmParseBinaryImports(alloc, u8_bytes);
        defer if (bin_imports_v.len > 0) unsafe { alloc.free(bin_imports_v); }
        for (bi_v of bin_imports_v) {
            if (bi_v.kind == 3 && std.mem.eql(u8, bi_v.module_name, imported_string_constants)) {
                const is_extern_type = (bi_v.val_type == 0x6f) || ((bi_v.val_type == 0x63 || bi_v.val_type == 0x64) && bi_v.heap_type == -17);
                if (!is_extern_type || bi_v.mutability != 0) {
                    if (imported_string_constants.len > 0) unsafe { alloc.free(imported_string_constants); }
                    handle.unload(alloc);
                    return wtgWasmThrowCompileError(ctx, "type mismatch");
                }
            }
        }
    }

    let data = unsafe { alloc.create(WasmModObjData) } catch {
        if (imported_string_constants.len > 0) unsafe { alloc.free(imported_string_constants); }
        handle.unload(alloc);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmModObjData{
        handle: handle,
        ref_count: 1,
        builtin_js_string: builtin_js_string,
        has_imported_string_constants: has_imported_string_constants,
        imported_string_constants: imported_string_constants,
    };

    const mod_obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_mod_class_id);
    if (jsIsException(mod_obj)) {
        data.handle.unload(alloc);
        unsafe { alloc.destroy(data); }
        return mod_obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, mod_obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(mod_obj, data);
    return mod_obj;
}

fn wtgWasmKindToStr(kind: i32): []const u8 {
    if (kind == WASM_KIND_FUNC) return "function";
    if (kind == WASM_KIND_TABLE) return "table";
    if (kind == WASM_KIND_MEMORY) return "memory";
    if (kind == WASM_KIND_GLOBAL) return "global";
    return "function";
}

pub @c fn wtgWasmModuleExports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "WebAssembly.Module.exports: 1 argument required");
    }
    const mod_ptr = JS_GetOpaque2(ctx, wtgGetArg(argc, argv, 0), wasm_core.g_wasm_mod_class_id);
    if (mod_ptr == null) return jsException();
    const mod_data = unsafe { @as(*WasmModObjData, @ptrCast(mod_ptr.?)) };
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const mod_raw = mod_data.handle.raw;
    if (mod_raw == null) return arr;
    const mod_uc = mod_data.handle.use_classic;
    const exp_count = wasmRtGetExportCount(mod_raw.?, mod_uc);
    const alloc = std.heap.c_allocator;
    const bin_exports = if (mod_data.handle.orig_bytecode.len > 0) wasmParseBinaryExports(alloc, mod_data.handle.orig_bytecode) else [];
    defer if (bin_exports.len > 0) unsafe { alloc.free(bin_exports); }
    let ei: i32 = 0;
    let out_idx: u32 = 0;
    while (ei < exp_count) : (ei += 1) {
        let exp_t = WasmExportT{ name: null, kind: 0, type_ptr: null };
        wasmRtGetExportType(mod_raw.?, ei, &exp_t, mod_uc);
        const name_s: []const u8 = if (bin_exports.len == @as(usize, @intCast(exp_count)))
            bin_exports[@as(usize, @intCast(ei))].name
        else if (exp_t.name != null)
            unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(exp_t.name))) }
        else
            "";
        const entry = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, entry, "name", jsNewString(ctx, name_s));
            * = JS_SetPropertyStr(ctx, entry, "kind", jsNewString(ctx, wtgWasmKindToStr(exp_t.kind)));
        }
        * = JS_SetPropertyUint32(ctx, arr, out_idx, entry);
        out_idx += 1;
    }
    return arr;
}

pub @c fn wtgWasmModuleImports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "WebAssembly.Module.imports: 1 argument required");
    }
    const mod_ptr = JS_GetOpaque2(ctx, wtgGetArg(argc, argv, 0), wasm_core.g_wasm_mod_class_id);
    if (mod_ptr == null) return jsException();
    const mod_data = unsafe { @as(*WasmModObjData, @ptrCast(mod_ptr.?)) };
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const mod_raw = mod_data.handle.raw;
    if (mod_raw == null) return arr;
    const alloc = std.heap.c_allocator;
    const bin_imports = if (mod_data.handle.orig_bytecode.len > 0) wasmParseBinaryImports(alloc, mod_data.handle.orig_bytecode) else [];
    defer if (bin_imports.len > 0) unsafe { alloc.free(bin_imports); }
    let out_idx: u32 = 0;
    if (bin_imports.len > 0) {
        for (bi of bin_imports) {
            if (mod_data.builtin_js_string && std.mem.eql(u8, bi.module_name, "wasm:js-string")) {
                continue;
            }
            if (mod_data.has_imported_string_constants && bi.kind == 3 && std.mem.eql(u8, bi.module_name, mod_data.imported_string_constants)) {
                continue;
            }
            const entry = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, entry, "module", jsNewString(ctx, bi.module_name));
                * = JS_SetPropertyStr(ctx, entry, "name", jsNewString(ctx, bi.name));
                * = JS_SetPropertyStr(ctx, entry, "kind", jsNewString(ctx, wtgWasmKindToStr(@as(i32, bi.kind))));
            }
            * = JS_SetPropertyUint32(ctx, arr, out_idx, entry);
            out_idx += 1;
        }
        return arr;
    }
    const mod_uc = mod_data.handle.use_classic;
    const imp_count = wasmRtGetImportCount(mod_raw.?, mod_uc);
    let ii: i32 = 0;
    while (ii < imp_count) : (ii += 1) {
        let imp_t = WasmImportT{ module_name: null, name: null, kind: 0, linked: false, type_ptr: null };
        wasmRtGetImportType(mod_raw.?, ii, &imp_t, mod_uc);
        const mod_s: []const u8 = if (imp_t.module_name != null) unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(imp_t.module_name))) } else "";
        const name_s: []const u8 = if (imp_t.name != null) unsafe { std.mem.span(@as([*:0]const u8, @ptrCast(imp_t.name))) } else "";
        if (mod_data.builtin_js_string && std.mem.eql(u8, mod_s, "wasm:js-string")) continue;
        if (mod_data.has_imported_string_constants && imp_t.kind == WASM_KIND_GLOBAL && std.mem.eql(u8, mod_s, mod_data.imported_string_constants)) continue;
        const entry = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, entry, "module", jsNewString(ctx, mod_s));
            * = JS_SetPropertyStr(ctx, entry, "name", jsNewString(ctx, name_s));
            * = JS_SetPropertyStr(ctx, entry, "kind", jsNewString(ctx, wtgWasmKindToStr(imp_t.kind)));
        }
        * = JS_SetPropertyUint32(ctx, arr, out_idx, entry);
        out_idx += 1;
    }
    return arr;
}

pub @c fn wtgWasmModuleCustomSections(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "WebAssembly.Module.customSections: 2 arguments required");
    }
    const mod_ptr = JS_GetOpaque2(ctx, wtgGetArg(argc, argv, 0), wasm_core.g_wasm_mod_class_id);
    if (mod_ptr == null) return jsException();
    const mod_data = unsafe { @as(*WasmModObjData, @ptrCast(mod_ptr.?)) };
    const alloc = std.heap.c_allocator;
    const target_name = wtgToSlice(ctx, alloc, wtgGetArg(argc, argv, 1));
    defer unsafe { alloc.free(target_name); }

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const bytes = mod_data.handle.orig_bytecode;
    if (bytes.len < 8) return arr;
    let pos: usize = 8;
    let out_idx: u32 = 0;
    while (pos < bytes.len) {
        const sec_id = bytes[pos];
        pos += 1;
        const slen = wasmReadUleb32(bytes, pos);
        if (!slen.ok) break;
        pos = slen.next;
        const sec_end = pos + @as(usize, slen.val);
        if (sec_end > bytes.len) break;
        if (sec_id == 0) {
            const nlen = wasmReadUleb32(bytes, pos);
            if (nlen.ok) {
                const name_start = nlen.next;
                const name_end = name_start + @as(usize, nlen.val);
                if (name_end <= sec_end) {
                    const sec_name = bytes[name_start..name_end];
                    if (std.mem.eql(u8, sec_name, target_name)) {
                        const payload = bytes[name_end..sec_end];
                        const src_ptr: [*]const u8! = if (payload.len > 0) payload.ptr else unsafe { @ptrCast(&g_wasm_empty_byte[0]) };
                        const ab = unsafe { JS_NewArrayBufferCopy(ctx, src_ptr, payload.len) };
                        if (!jsIsException(ab)) {
                            * = JS_SetPropertyUint32(ctx, arr, out_idx, ab);
                            out_idx += 1;
                        } else {
                            wtgClearExc(ctx);
                        }
                    }
                }
            }
        }
        pos = sec_end;
    }
    return arr;
}

fn wtgWasmGetGcArrayPtr(ctx: *JSContext, val: JSValue): *!? {
    const ptr_u = wtgWasmGetGcPtr(ctx, val);
    if (ptr_u == 0) return null;
    const p: *!? = unsafe { @ptrFromInt(ptr_u) };
    if (!unsafe { wasm_obj_is_array_obj(p) }) return null;
    return p;
}

pub @c fn wtgWasmForwardedImportCall(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const fn_val = unsafe { func_data[0] };
    const res = unsafe { JS_Call(ctx, fn_val, jsUndefined(), argc, argv) };
    if (jsIsException(res)) return res;
    if (magic == 1) {
        let i: i32 = 0;
        const ok = JS_ToInt32(ctx, &i, res) == 0;
        JS_FreeValue(ctx, res);
        if (!ok) return jsException();
        return jsInt(i);
    }
    return res;
}

pub @c fn wtgWasmJsStringBuiltinCall(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = func_data;
    const alloc = std.heap.c_allocator;
    const a = wtgGetArg(argc, argv, 0);
    const b = wtgGetArg(argc, argv, 1);
    if (magic == 0) {
        // wasm:js-string.length
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.length: argument is not a string");
        const lv = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        return lv;
    }
    if (magic == 1) {
        // wasm:js-string.concat
        if (a.tag != JS_TAG_STRING || b.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.concat: arguments must be strings");
        const sa = wtgToSlice(ctx, alloc, a);
        defer unsafe { alloc.free(sa); }
        const sb = wtgToSlice(ctx, alloc, b);
        defer unsafe { alloc.free(sb); }
        const combined = unsafe { alloc.alloc(u8, sa.len + sb.len) } catch return webidlThrowRangeError(ctx, "Out of memory");
        defer unsafe { alloc.free(combined); }
        if (sa.len > 0) @memcpy(combined[0..sa.len], sa);
        if (sb.len > 0) @memcpy(combined[sa.len .. sa.len + sb.len], sb);
        return jsNewString(ctx, combined);
    }
    if (magic == 2) {
        // wasm:js-string.equals
        if (!jsIsNull(a) && a.tag != JS_TAG_STRING) {
            return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.equals: arguments must be strings or null");
        }
        if (!jsIsNull(b) && b.tag != JS_TAG_STRING) {
            return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.equals: arguments must be strings or null");
        }
        if (jsIsNull(a) && jsIsNull(b)) return jsInt(1);
        if (jsIsNull(a) || jsIsNull(b)) return jsInt(0);
        const sa = wtgToSlice(ctx, alloc, a);
        defer unsafe { alloc.free(sa); }
        const sb = wtgToSlice(ctx, alloc, b);
        defer unsafe { alloc.free(sb); }
        return jsInt(if (std.mem.eql(u8, sa, sb)) 1 else 0);
    }
    if (magic == 3) {
        // wasm:js-string.test
        return jsInt(if (a.tag == JS_TAG_STRING) 1 else 0);
    }
    if (magic == 4) {
        // wasm:js-string.cast
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.cast: argument is not a string");
        return JS_DupValue(ctx, a);
    }
    if (magic == 5) {
        // wasm:js-string.compare (UTF-16 code unit order)
        if (a.tag != JS_TAG_STRING || b.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.compare: arguments must be strings");
        const la_v = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        const lb_v = unsafe { JS_GetPropertyStr(ctx, b, "length") };
        let la: i32 = 0;
        let lb: i32 = 0;
        * = JS_ToInt32(ctx, &la, la_v);
        * = JS_ToInt32(ctx, &lb, lb_v);
        JS_FreeValue(ctx, la_v);
        JS_FreeValue(ctx, lb_v);
        const min_l = if (la < lb) la else lb;
        const cca_fn = unsafe { JS_GetPropertyStr(ctx, a, "charCodeAt") };
        defer JS_FreeValue(ctx, cca_fn);
        const ccb_fn = unsafe { JS_GetPropertyStr(ctx, b, "charCodeAt") };
        defer JS_FreeValue(ctx, ccb_fn);
        let i: i32 = 0;
        while (i < min_l) : (i += 1) {
            let idx_arg: [1]JSValue = [ jsInt(i) ];
            const ca_v = unsafe { JS_Call(ctx, cca_fn, a, 1, @ptrCast(&idx_arg[0])) };
            const cb_v = unsafe { JS_Call(ctx, ccb_fn, b, 1, @ptrCast(&idx_arg[0])) };
            let ca: i32 = 0;
            let cb: i32 = 0;
            * = JS_ToInt32(ctx, &ca, ca_v);
            * = JS_ToInt32(ctx, &cb, cb_v);
            JS_FreeValue(ctx, ca_v);
            JS_FreeValue(ctx, cb_v);
            if (ca < cb) return jsInt(-1);
            if (ca > cb) return jsInt(1);
        }
        if (la < lb) return jsInt(-1);
        if (la > lb) return jsInt(1);
        return jsInt(0);
    }
    if (magic == 6) {
        // wasm:js-string.fromCharCode
        let code: i32 = 0;
        * = JS_ToInt32(ctx, &code, a);
        const glob = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, glob);
        const str_ctor = unsafe { JS_GetPropertyStr(ctx, glob, "String") };
        defer JS_FreeValue(ctx, str_ctor);
        const fcc_fn = unsafe { JS_GetPropertyStr(ctx, str_ctor, "fromCharCode") };
        defer JS_FreeValue(ctx, fcc_fn);
        let fargs: [1]JSValue = [ jsInt(code & 0xFFFF) ];
        return unsafe { JS_Call(ctx, fcc_fn, str_ctor, 1, @ptrCast(&fargs[0])) };
    }
    if (magic == 7) {
        // wasm:js-string.fromCodePoint
        let cp_i: i32 = 0;
        * = JS_ToInt32(ctx, &cp_i, a);
        const cp_u: u32 = @as(u32, @bitCast(cp_i));
        if (cp_u > 0x10FFFF) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.fromCodePoint: invalid code point");
        const glob = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, glob);
        const str_ctor = unsafe { JS_GetPropertyStr(ctx, glob, "String") };
        defer JS_FreeValue(ctx, str_ctor);
        const fcp_fn = unsafe { JS_GetPropertyStr(ctx, str_ctor, "fromCodePoint") };
        defer JS_FreeValue(ctx, fcp_fn);
        let fargs: [1]JSValue = [ jsInt(cp_i) ];
        return unsafe { JS_Call(ctx, fcp_fn, str_ctor, 1, @ptrCast(&fargs[0])) };
    }
    if (magic == 8) {
        // wasm:js-string.charCodeAt
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.charCodeAt: argument is not a string");
        let idx: i32 = 0;
        * = JS_ToInt32(ctx, &idx, b);
        const lv = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, lv);
        JS_FreeValue(ctx, lv);
        if (idx < 0 || idx >= len_i) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.charCodeAt: index out of bounds");
        const cca_fn = unsafe { JS_GetPropertyStr(ctx, a, "charCodeAt") };
        defer JS_FreeValue(ctx, cca_fn);
        let cargs: [1]JSValue = [ jsInt(idx) ];
        return unsafe { JS_Call(ctx, cca_fn, a, 1, @ptrCast(&cargs[0])) };
    }
    if (magic == 9) {
        // wasm:js-string.codePointAt
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.codePointAt: argument is not a string");
        let idx: i32 = 0;
        * = JS_ToInt32(ctx, &idx, b);
        const lv = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, lv);
        JS_FreeValue(ctx, lv);
        if (idx < 0 || idx >= len_i) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.codePointAt: index out of bounds");
        const cpa_fn = unsafe { JS_GetPropertyStr(ctx, a, "codePointAt") };
        defer JS_FreeValue(ctx, cpa_fn);
        let cargs: [1]JSValue = [ jsInt(idx) ];
        return unsafe { JS_Call(ctx, cpa_fn, a, 1, @ptrCast(&cargs[0])) };
    }
    if (magic == 10) {
        // wasm:js-string.substring
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.substring: argument is not a string");
        const c = wtgGetArg(argc, argv, 2);
        let start_i: i32 = 0;
        let end_i: i32 = 0;
        * = JS_ToInt32(ctx, &start_i, b);
        * = JS_ToInt32(ctx, &end_i, c);
        const start_u: u32 = @as(u32, @bitCast(start_i));
        const end_u: u32 = @as(u32, @bitCast(end_i));
        const lv = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, lv);
        JS_FreeValue(ctx, lv);
        const len_u: u32 = @as(u32, @intCast(if (len_i > 0) len_i else 0));
        if (start_u >= len_u || end_u <= start_u) return jsNewString(ctx, "");
        const eff_end_u: u32 = if (end_u > len_u) len_u else end_u;
        const sub_fn = unsafe { JS_GetPropertyStr(ctx, a, "substring") };
        defer JS_FreeValue(ctx, sub_fn);
        let sargs: [2]JSValue = [ jsInt(@as(i32, @intCast(start_u))), jsInt(@as(i32, @intCast(eff_end_u))) ];
        return unsafe { JS_Call(ctx, sub_fn, a, 2, @ptrCast(&sargs[0])) };
    }
    if (magic == 11) {
        // wasm:js-string.fromCharCodeArray
        const arr_ptr = wtgWasmGetGcArrayPtr(ctx, a);
        if (arr_ptr == null) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.fromCharCodeArray: null or invalid array");
        const c = wtgGetArg(argc, argv, 2);
        let start_i: i32 = 0;
        let count_i: i32 = 0;
        * = JS_ToInt32(ctx, &start_i, b);
        * = JS_ToInt32(ctx, &count_i, c);
        const start_u: u32 = @as(u32, @bitCast(start_i));
        const count_u: u32 = @as(u32, @bitCast(count_i));
        const len_u: u32 = unsafe { wasm_array_obj_length(arr_ptr) };
        if (@as(u64, start_u) + @as(u64, count_u) > @as(u64, len_u)) {
            return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.fromCharCodeArray: out of bounds");
        }
        const glob = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, glob);
        const str_ctor = unsafe { JS_GetPropertyStr(ctx, glob, "String") };
        defer JS_FreeValue(ctx, str_ctor);
        const fcc_fn = unsafe { JS_GetPropertyStr(ctx, str_ctor, "fromCharCode") };
        defer JS_FreeValue(ctx, fcc_fn);
        if (count_u == 0) return jsNewString(ctx, "");
        let args_list = unsafe { alloc.alloc(JSValue, @as(usize, count_u)) } catch return webidlThrowRangeError(ctx, "Out of memory");
        defer unsafe { alloc.free(args_list); }
        let k: u32 = 0;
        while (k < count_u) : (k += 1) {
            let wv: [4]u64 = @splat(0);
            unsafe { wasm_array_obj_get_elem(arr_ptr, start_u + k, false, @ptrCast(&wv[0])); }
            const cu: i32 = @as(i32, @intCast(@as(u32, @truncate(wv[0])) & 0xFFFF));
            args_list[@as(usize, k)] = jsInt(cu);
        }
        return unsafe { JS_Call(ctx, fcc_fn, str_ctor, @as(i32, @intCast(count_u)), @ptrCast(args_list.ptr)) };
    }
    if (magic == 12) {
        // wasm:js-string.intoCharCodeArray
        if (a.tag != JS_TAG_STRING) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.intoCharCodeArray: argument is not a string");
        const arr_ptr = wtgWasmGetGcArrayPtr(ctx, b);
        if (arr_ptr == null) return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.intoCharCodeArray: null or invalid array");
        const c = wtgGetArg(argc, argv, 2);
        let start_i: i32 = 0;
        * = JS_ToInt32(ctx, &start_i, c);
        const start_u: u32 = @as(u32, @bitCast(start_i));
        const arr_len_u: u32 = unsafe { wasm_array_obj_length(arr_ptr) };
        const lv = unsafe { JS_GetPropertyStr(ctx, a, "length") };
        let str_len_i: i32 = 0;
        * = JS_ToInt32(ctx, &str_len_i, lv);
        JS_FreeValue(ctx, lv);
        const str_len_u: u32 = @as(u32, @intCast(if (str_len_i > 0) str_len_i else 0));
        if (@as(u64, start_u) + @as(u64, str_len_u) > @as(u64, arr_len_u)) {
            return wtgWasmThrowRuntimeError(ctx, "wasm:js-string.intoCharCodeArray: out of bounds");
        }
        const cca_fn = unsafe { JS_GetPropertyStr(ctx, a, "charCodeAt") };
        defer JS_FreeValue(ctx, cca_fn);
        let k: u32 = 0;
        while (k < str_len_u) : (k += 1) {
            let idx_arg: [1]JSValue = [ jsInt(@as(i32, @intCast(k))) ];
            const cv = unsafe { JS_Call(ctx, cca_fn, a, 1, @ptrCast(&idx_arg[0])) };
            let code_i: i32 = 0;
            * = JS_ToInt32(ctx, &code_i, cv);
            JS_FreeValue(ctx, cv);
            let wv: [4]u64 = @splat(0);
            wv[0] = @as(u64, @as(u32, @bitCast(code_i)) & 0xFFFF);
            unsafe { wasm_array_obj_set_elem(arr_ptr, start_u + k, @ptrCast(&wv[0])); }
        }
        return jsInt(@as(i32, @intCast(str_len_u)));
    }
    return jsUndefined();
}

pub fn wtgEnsureWasmModClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_mod_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_mod_class_id);
    }
    let mod_def = JSClassDef{
        class_name: "WebAssembly.Module",
        finalizer: wtgWasmModFinalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_mod_class_id, &mod_def);
}

@c fn wtgWasmTableFinalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_table_class_id)) {
        let data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr)) };
        if (ep := data.elems) {
            let i: usize = 0;
            while (i < data.len) : (i += 1) {
                unsafe { JS_FreeValueRT(rt, ep[i]); }
            }
            if (data.cap > 0) {
                unsafe { std.heap.c_allocator.free(ep[0..data.cap]); }
            }
        }
        if (e := data.backing_ext) {
            wasmRtExternDelete(e, data.use_classic);
        }
        if (inst := data.backing_inst) {
            unsafe { wasm_instance_delete(inst); }
        }
        if (m := data.backing_mod) {
            unsafe { wasm_runtime_unload(m); }
        }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmTableGcMark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_table_class_id)) {
        const data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr)) };
        if (ep := data.elems) {
            let i: usize = 0;
            while (i < data.len) : (i += 1) {
                unsafe { JS_MarkValue(rt, ep[i], mark_func); }
            }
        }
    }
}

fn wtgWasmToU64(ctx: *JSContext, val: JSValue, is_i64: bool): u64? {
    if (is_i64) {
        let bi: i64 = 0;
        if (unsafe { JS_ToBigInt64(ctx, &bi, val) } < 0) return null;
        if (bi < 0) {
            * = webidlThrowTypeError(ctx, "Value must be a non-negative BigInt");
            return null;
        }
        return @as(u64, @intCast(bi));
    }
    const u_opt = wtgToEnforceRangeU32(ctx, val);
    if (u_opt == null) return null;
    return @as(u64, u_opt.?);
}

fn wtgWasmU64ToJs(ctx: *JSContext, val: u64, is_i64: bool): JSValue {
    if (is_i64) {
        return unsafe { JS_NewBigInt64(ctx, @as(i64, @intCast(val))) };
    }
    return jsFloat(@as(f64, @floatFromInt(val)));
}

pub @c fn wtgWasmTableCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Table: must be invoked with 'new'");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': 1 argument required, but only 0 present.");
    }
    const desc = wtgGetArg(argc, argv, 0);
    if (!wtgIsObj(desc)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': descriptor must be an object");
    }

    const alloc = std.heap.c_allocator;

    // 1. element
    const ev = unsafe { JS_GetPropertyStr(ctx, desc, "element") };
    if (jsIsException(ev)) return ev;
    if (jsIsUndefined(ev)) {
        JS_FreeValue(ctx, ev);
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': 'element' is required");
    }
    const elem_str = wtgToSlice(ctx, alloc, ev);
    JS_FreeValue(ctx, ev);
    defer unsafe { alloc.free(elem_str); }
    let is_externref = false;
    if (std.mem.eql(u8, elem_str, "anyfunc") || std.mem.eql(u8, elem_str, "funcref")) {
        is_externref = false;
    } else if (std.mem.eql(u8, elem_str, "externref")) {
        is_externref = true;
    } else {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': invalid element type");
    }

    // 2. address (default "i32", optional "i64")
    let is_i64 = false;
    const av = unsafe { JS_GetPropertyStr(ctx, desc, "address") };
    if (jsIsException(av)) return av;
    if (!jsIsUndefined(av)) {
        const addr_str = wtgToSlice(ctx, alloc, av);
        JS_FreeValue(ctx, av);
        defer unsafe { alloc.free(addr_str); }
        if (std.mem.eql(u8, addr_str, "i64")) {
            is_i64 = true;
        } else if (std.mem.eql(u8, addr_str, "i32")) {
            is_i64 = false;
        } else {
            return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': invalid address type");
        }
    } else {
        JS_FreeValue(ctx, av);
    }

    // 3. initial (optional if minimum is provided)
    let has_initial = false;
    let initial_val: u64 = 0;
    const iv = unsafe { JS_GetPropertyStr(ctx, desc, "initial") };
    if (jsIsException(iv)) return iv;
    if (!jsIsUndefined(iv)) {
        has_initial = true;
        const init_opt = wtgWasmToU64(ctx, iv, is_i64);
        JS_FreeValue(ctx, iv);
        if (init_opt == null) return jsException();
        initial_val = init_opt.?;
    } else {
        JS_FreeValue(ctx, iv);
    }

    // 4. maximum (optional)
    let has_max = false;
    let max_len: u64 = 0;
    const mv = unsafe { JS_GetPropertyStr(ctx, desc, "maximum") };
    if (jsIsException(mv)) return mv;
    if (!jsIsUndefined(mv)) {
        has_max = true;
        const max_opt = wtgWasmToU64(ctx, mv, is_i64);
        JS_FreeValue(ctx, mv);
        if (max_opt == null) return jsException();
        max_len = max_opt.?;
    } else {
        JS_FreeValue(ctx, mv);
    }

    // 5. minimum (optional alias for initial, mutually exclusive)
    let has_min = false;
    let min_val: u64 = 0;
    const minv = unsafe { JS_GetPropertyStr(ctx, desc, "minimum") };
    if (jsIsException(minv)) return minv;
    if (!jsIsUndefined(minv)) {
        has_min = true;
        const min_opt = wtgWasmToU64(ctx, minv, is_i64);
        JS_FreeValue(ctx, minv);
        if (min_opt == null) return jsException();
        min_val = min_opt.?;
    } else {
        JS_FreeValue(ctx, minv);
    }

    if (has_initial && has_min) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': Cannot specify both 'initial' and 'minimum'");
    }
    if (!has_initial && !has_min) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': 'initial' or 'minimum' is required");
    }
    const initial = if (has_initial) initial_val else min_val;

    if (has_max && initial > max_len) {
        return webidlThrowRangeError(ctx, "Failed to construct 'WebAssembly.Table': initial size exceeds maximum");
    }
    if (initial > WASM_TABLE_MAX_CAP) {
        return webidlThrowRangeError(ctx, "Failed to construct 'WebAssembly.Table': initial size exceeds limit");
    }

    // 6. optional initial fill value
    let init_val = if (is_externref) jsUndefined() else jsNull();
    if (argc >= 2) {
        const arg1 = wtgGetArg(argc, argv, 1);
        if (!jsIsUndefined(arg1)) {
            if (!is_externref && !jsIsNull(arg1) && !wtgWasmIsExportedFunc(ctx, arg1)) {
                return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Table': value must be a WebAssembly function or null");
            }
            init_val = arg1;
        }
    }

    const init_usize: usize = @intCast(initial);
    let elems_ptr: ([*]JSValue!)? = null;
    if (init_usize > 0) {
        let buf = unsafe { alloc.alloc(JSValue, init_usize) } catch return webidlThrowRangeError(ctx, "Out of memory");
        let i: usize = 0;
        while (i < init_usize) : (i += 1) {
            buf[i] = JS_DupValue(ctx, init_val);
        }
        elems_ptr = buf.ptr;
    }

    let bt_inst: (*WasmInstanceT)? = null;
    let bt_mod: (*WASMModuleCommon)? = null;
    let bt_ext: (*WasmExternT)? = null;
    if (!is_i64 && initial <= 65536) {
        const bt_max: u32 = if (has_max && max_len <= 0xFFFFFFFF) @as(u32, @intCast(max_len)) else 0;
        const bt_opt = wtgWasmCreateBackingTable(@as(u32, @intCast(initial)), bt_max, has_max, is_externref);
        if (bt := bt_opt) {
            bt_inst = bt.inst_ptr;
            bt_mod = bt.mod_ptr;
            bt_ext = bt.ext_ptr;
        }
    }

    let data = unsafe { alloc.create(WasmTableObjData) } catch {
        if (e := bt_ext) { unsafe { wasm_extern_delete(e); } }
        if (inst := bt_inst) { unsafe { wasm_instance_delete(inst); } }
        if (m := bt_mod) { unsafe { wasm_runtime_unload(m); } }
        if (ep := elems_ptr) {
            let i: usize = 0;
            while (i < init_usize) : (i += 1) {
                unsafe { JS_FreeValue(ctx, ep[i]); }
            }
            if (init_usize > 0) unsafe { alloc.free(ep[0..init_usize]); }
        }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmTableObjData{
        elems: elems_ptr,
        len: init_usize,
        cap: init_usize,
        max_len: max_len,
        has_max: has_max,
        is_i64: is_i64,
        is_externref: is_externref,
        backing_inst: bt_inst,
        backing_mod: bt_mod,
        backing_ext: bt_ext,
    };

    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_table_class_id);
    if (jsIsException(obj)) {
        if (e := data.backing_ext) { unsafe { wasm_extern_delete(e); } }
        if (inst := data.backing_inst) { unsafe { wasm_instance_delete(inst); } }
        if (m := data.backing_mod) { unsafe { wasm_runtime_unload(m); } }
        if (ep := data.elems) {
            let i: usize = 0;
            while (i < data.len) : (i += 1) {
                unsafe { JS_FreeValue(ctx, ep[i]); }
            }
            if (data.cap > 0) unsafe { alloc.free(ep[0..data.cap]); }
        }
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn wtgWasmTableProtoGetLength(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_table_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr.?)) };
    let best_len: u64 = @as(u64, @intCast(data.len));
    if (wtgIsObj(this_val)) {
        const live_inst = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_live_inst") };
        const live_name = unsafe { JS_GetPropertyStr(ctx, this_val, "__cap_wasm_live_name") };
        if (wtgIsObj(live_inst) && !jsIsUndefined(live_name) && !jsIsException(live_name)) {
            if (ip := JS_GetOpaque(live_inst, wasm_core.g_wasm_inst_class_id)) {
                const idata = unsafe { @as(*WasmInstObjData, @ptrCast(ip)) };
                if (ir := idata.handle.raw) {
                    const alloc = std.heap.c_allocator;
                    const ns = wtgToSlice(ctx, alloc, live_name);
                    const nz = wtgDupeZ(alloc, ns) catch "";
                    unsafe { alloc.free(ns); }
                    if (nz.len > 0) {
                        let ti = WasmTableInstT{ elem_kind: 0, cur_size: 0, max_size: 0, elems: null };
                        if (wasmRtGetExportTableInst(ir, unsafe { @as([*:0]const u8, @ptrCast(nz.ptr)) }, &ti, idata.handle.use_classic)) {
                            if (@as(u64, ti.cur_size) > best_len) best_len = @as(u64, ti.cur_size);
                        }
                        unsafe { alloc.free(nz); }
                    }
                }
            }
        }
        if (!jsIsException(live_inst)) JS_FreeValue(ctx, live_inst) else wtgClearExc(ctx);
        if (!jsIsException(live_name)) JS_FreeValue(ctx, live_name) else wtgClearExc(ctx);
    }
    return wtgWasmU64ToJs(ctx, best_len, data.is_i64);
}

@c fn wtgWasmTableProtoGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_table_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr.?)) };
    const idx_opt = wtgWasmToU64(ctx, wtgGetArg(argc, argv, 0), data.is_i64);
    if (idx_opt == null) return jsException();
    const idx = idx_opt.?;
    if (idx >= @as(u64, @intCast(data.len))) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.get(): invalid index");
    }
    if (ep := data.elems) {
        return JS_DupValue(ctx, unsafe { ep[@as(usize, @intCast(idx))] });
    }
    return if (data.is_externref) jsUndefined() else jsNull();
}

@c fn wtgWasmTableProtoSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_table_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr.?)) };
    const idx_opt = wtgWasmToU64(ctx, wtgGetArg(argc, argv, 0), data.is_i64);
    if (idx_opt == null) return jsException();
    const idx = idx_opt.?;
    if (idx >= @as(u64, @intCast(data.len))) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.set(): invalid index");
    }
    let val = if (argc >= 2) wtgGetArg(argc, argv, 1) else (if (data.is_externref) jsUndefined() else jsNull());
    if (!data.is_externref) {
        if (!jsIsNull(val) && !wtgWasmIsExportedFunc(ctx, val)) {
            return webidlThrowTypeError(ctx, "WebAssembly.Table.set(): value must be a WebAssembly function or null");
        }
    }
    if (data.elems != null) {
        let ep = data.elems.?;
        const i: usize = @intCast(idx);
        unsafe {
            JS_FreeValue(ctx, ep[i]);
            ep[i] = JS_DupValue(ctx, val);
        }
    }
    return jsUndefined();
}

@c fn wtgWasmTableProtoGrow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_table_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr.?)) };
    const delta_opt = wtgWasmToU64(ctx, wtgGetArg(argc, argv, 0), data.is_i64);
    if (delta_opt == null) return jsException();
    const delta = delta_opt.?;

    const old_len_u64: u64 = @intCast(data.len);
    if (delta > WASM_TABLE_MAX_CAP || old_len_u64 + delta > WASM_TABLE_MAX_CAP) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.grow(): failed to grow table");
    }
    const new_len_u64 = old_len_u64 + delta;
    if (data.has_max && new_len_u64 > data.max_len) {
        return webidlThrowRangeError(ctx, "WebAssembly.Table.grow(): failed to grow table");
    }

    let fill_val = if (data.is_externref) jsUndefined() else jsNull();
    if (argc >= 2) {
        const arg1 = wtgGetArg(argc, argv, 1);
        if (!jsIsUndefined(arg1)) {
            if (!data.is_externref && !jsIsNull(arg1) && !wtgWasmIsExportedFunc(ctx, arg1)) {
                return webidlThrowTypeError(ctx, "WebAssembly.Table.grow(): value must be a WebAssembly function or null");
            }
            fill_val = arg1;
        }
    }

    const old_len = data.len;
    const new_len: usize = @intCast(new_len_u64);
    if (new_len > old_len) {
        const alloc = std.heap.c_allocator;
        if (new_len > data.cap) {
            const new_cap = if (data.cap * 2 > new_len) data.cap * 2 else new_len;
            let new_buf = unsafe { alloc.alloc(JSValue, new_cap) } catch return webidlThrowRangeError(ctx, "Out of memory");
            if (old_ep := data.elems) {
                let i: usize = 0;
                while (i < old_len) : (i += 1) {
                    new_buf[i] = unsafe { old_ep[i] };
                }
                if (data.cap > 0) unsafe { alloc.free(old_ep[0..data.cap]); }
            }
            data.elems = new_buf.ptr;
            data.cap = new_cap;
        }
        if (data.elems != null) {
            let ep = data.elems.?;
            let i: usize = old_len;
            while (i < new_len) : (i += 1) {
                unsafe { ep[i] = JS_DupValue(ctx, fill_val); }
            }
        }
        data.len = new_len;
    }

    return wtgWasmU64ToJs(ctx, old_len_u64, data.is_i64);
}

@c fn wtgWasmTableProtoType(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_table_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmTableObjData, @ptrCast(ptr.?)) };
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "element", jsNewString(ctx, if (data.is_externref) "externref" else "funcref"));
        * = JS_SetPropertyStr(ctx, obj, "minimum", wtgWasmU64ToJs(ctx, @as(u64, @intCast(data.len)), data.is_i64));
        if (data.has_max) {
            * = JS_SetPropertyStr(ctx, obj, "maximum", wtgWasmU64ToJs(ctx, data.max_len, data.is_i64));
        }
    }
    return obj;
}

pub fn wtgEnsureWasmTableClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_table_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_table_class_id);
    }
    let table_def = JSClassDef{
        class_name: "WebAssembly.Table",
        finalizer: wtgWasmTableFinalizer,
        gc_mark: wtgWasmTableGcMark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_table_class_id, &table_def);

    const existing = JS_GetClassProto(ctx, wasm_core.g_wasm_table_class_id);
    const has_proto = wtgIsObj(existing);
    JS_FreeValue(ctx, existing);
    if (!has_proto) {
        const table_proto = JS_NewObject(ctx);
        wtgWasmDefineAccessor(ctx, table_proto, "length", "get length", wtgWasmTableProtoGetLength, null, null);
        webidlDefineMethod(ctx, table_proto, "get", wtgWasmTableProtoGet, 1);
        webidlDefineMethod(ctx, table_proto, "set", wtgWasmTableProtoSet, 1);
        webidlDefineMethod(ctx, table_proto, "grow", wtgWasmTableProtoGrow, 1);
        webidlDefineMethod(ctx, table_proto, "type", wtgWasmTableProtoType, 0);
        webidlDefineToStringTag(ctx, table_proto, "WebAssembly.Table");
        JS_SetClassProto(ctx, wasm_core.g_wasm_table_class_id, table_proto);
    }
}

@c fn wtgWasmGlobalFinalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_global_class_id)) {
        let data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr)) };
        for (b of data.bindings.items) {
            unsafe { wasm_global_delete(b.wg); }
            JS_FreeValueRT(rt, b.inst_val);
        }
        data.bindings.deinit();
        JS_FreeValueRT(rt, data.value);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmGlobalGcMark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_global_class_id)) {
        const data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.value, mark_func);
        for (b of data.bindings.items) {
            JS_MarkValue(rt, b.inst_val, mark_func);
        }
    }
}

fn wtgWasmCoerceGlobalValue(ctx: *JSContext, kind: u8, raw_val: JSValue): JSValue {
    if (kind == WASM_VALKIND_I32) {
        let i: i32 = 0;
        if (JS_ToInt32(ctx, &i, raw_val) < 0) return jsException();
        return jsInt(i);
    } else if (kind == WASM_VALKIND_I64) {
        let bi: i64 = 0;
        if (unsafe { JS_ToBigInt64(ctx, &bi, raw_val) } < 0) return jsException();
        return unsafe { JS_NewBigInt64(ctx, bi) };
    } else if (kind == WASM_VALKIND_F32) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, raw_val) < 0) return jsException();
        const f: f32 = @floatCast(d);
        const f64_val: f64 = @floatCast(f);
        return jsFloat(f64_val);
    } else if (kind == WASM_VALKIND_F64) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, raw_val) < 0) return jsException();
        return jsFloat(d);
    } else if (kind == WASM_GLOBAL_KIND_FUNCREF) {
        if (!jsIsNull(raw_val) && !JS_IsFunction(ctx, raw_val)) {
            return webidlThrowTypeError(ctx, "WebAssembly.Global: value must be a function or null");
        }
        return JS_DupValue(ctx, raw_val);
    } else if (kind == WASM_GLOBAL_KIND_V128) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: v128 globals cannot be converted to/from JS");
    }
    return JS_DupValue(ctx, raw_val);
}

pub @c fn wtgWasmGlobalCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: must be invoked with 'new'");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Global': 1 argument required, but only 0 present.");
    }
    const desc = wtgGetArg(argc, argv, 0);
    if (!wtgIsObj(desc)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Global': descriptor must be an object");
    }

    const alloc = std.heap.c_allocator;
    // WebIDL dictionary order: "mutable" before "value"
    const mv = unsafe { JS_GetPropertyStr(ctx, desc, "mutable") };
    if (jsIsException(mv)) return mv;
    const is_mutable = jsToBool(ctx, mv);
    JS_FreeValue(ctx, mv);

    const vv = unsafe { JS_GetPropertyStr(ctx, desc, "value") };
    if (jsIsException(vv)) return vv;
    if (jsIsUndefined(vv)) {
        JS_FreeValue(ctx, vv);
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Global': 'value' is required");
    }
    const kind_str = wtgToSlice(ctx, alloc, vv);
    JS_FreeValue(ctx, vv);
    defer unsafe { alloc.free(kind_str); }

    let kind: u8 = WASM_VALKIND_I32;
    if (std.mem.eql(u8, kind_str, "i32")) {
        kind = WASM_VALKIND_I32;
    } else if (std.mem.eql(u8, kind_str, "i64")) {
        kind = WASM_VALKIND_I64;
    } else if (std.mem.eql(u8, kind_str, "f32")) {
        kind = WASM_VALKIND_F32;
    } else if (std.mem.eql(u8, kind_str, "f64")) {
        kind = WASM_VALKIND_F64;
    } else if (std.mem.eql(u8, kind_str, "anyfunc") || std.mem.eql(u8, kind_str, "funcref")) {
        kind = WASM_GLOBAL_KIND_FUNCREF;
    } else if (std.mem.eql(u8, kind_str, "externref")) {
        kind = WASM_GLOBAL_KIND_EXTERNREF;
    } else {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Global': invalid value type");
    }

    let init_val = jsUndefined();
    if (argc >= 2 && !jsIsUndefined(wtgGetArg(argc, argv, 1))) {
        init_val = wtgWasmCoerceGlobalValue(ctx, kind, wtgGetArg(argc, argv, 1));
        if (jsIsException(init_val)) return init_val;
    } else {
        if (kind == WASM_VALKIND_I32) {
            init_val = jsInt(0);
        } else if (kind == WASM_VALKIND_I64) {
            init_val = unsafe { JS_NewBigInt64(ctx, 0) };
        } else if (kind == WASM_VALKIND_F32 || kind == WASM_VALKIND_F64) {
            init_val = jsFloat(0.0);
        } else if (kind == WASM_GLOBAL_KIND_FUNCREF) {
            init_val = jsNull();
        } else {
            init_val = jsUndefined();
        }
    }

    let data = unsafe { alloc.create(WasmGlobalObjData) } catch {
        JS_FreeValue(ctx, init_val);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmGlobalObjData{
        value: init_val,
        kind: kind,
        is_mutable: is_mutable,
        bindings: ManagedVec<WasmGlobalBinding>.init(alloc),
    };

    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_global_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.value);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn wtgWasmGlobalProtoGetValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_global_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr.?)) };
    if (data.kind == WASM_GLOBAL_KIND_V128) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: v128 globals cannot be converted to/from JS");
    }
    if (data.is_mutable && data.bindings.items.len > 0) {
        let out_val = wasmValI32(0);
        unsafe { wasm_global_get(data.bindings.items[0].wg, &out_val); }
        return wtgWasmValToJs(ctx, out_val, data.kind, false);
    }
    return JS_DupValue(ctx, data.value);
}

@c fn wtgWasmGlobalProtoSetValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_global_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr.?)) };
    if (!data.is_mutable) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: cannot set immutable global");
    }
    const coerced = wtgWasmCoerceGlobalValue(ctx, data.kind, wtgGetArg(argc, argv, 0));
    if (jsIsException(coerced)) return coerced;
    JS_FreeValue(ctx, data.value);
    data.value = coerced;
    if (data.bindings.items.len > 0) {
        if (wv := wtgJsToWasmVal(ctx, null, data.kind, coerced, false)) {
            let wv_mut = wv;
            for (b of data.bindings.items) {
                unsafe { wasm_global_set(b.wg, &wv_mut); }
            }
        } else {
            wtgClearExc(ctx);
        }
    }
    return jsUndefined();
}

@c fn wtgWasmGlobalProtoValueOf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_global_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr.?)) };
    if (data.kind == WASM_GLOBAL_KIND_V128) {
        return webidlThrowTypeError(ctx, "WebAssembly.Global: v128 globals cannot be converted to/from JS");
    }
    if (data.is_mutable && data.bindings.items.len > 0) {
        let out_val = wasmValI32(0);
        unsafe { wasm_global_get(data.bindings.items[0].wg, &out_val); }
        return wtgWasmValToJs(ctx, out_val, data.kind, false);
    }
    return JS_DupValue(ctx, data.value);
}

pub fn wtgWasmValueTypeToStr(kind: u8): []const u8 {
    if (kind == WASM_VALKIND_I32) return "i32";
    if (kind == WASM_VALKIND_I64) return "i64";
    if (kind == WASM_VALKIND_F32) return "f32";
    if (kind == WASM_VALKIND_F64) return "f64";
    if (kind == WASM_GLOBAL_KIND_FUNCREF) return "funcref";
    if (kind == WASM_GLOBAL_KIND_EXTERNREF) return "externref";
    if (kind == WASM_GLOBAL_KIND_V128) return "v128";
    return "i32";
}

fn wtgWasmParseValueType(s: []const u8): u8? {
    if (std.mem.eql(u8, s, "i32")) return WASM_VALKIND_I32;
    if (std.mem.eql(u8, s, "i64")) return WASM_VALKIND_I64;
    if (std.mem.eql(u8, s, "f32")) return WASM_VALKIND_F32;
    if (std.mem.eql(u8, s, "f64")) return WASM_VALKIND_F64;
    if (std.mem.eql(u8, s, "v128")) return WASM_GLOBAL_KIND_V128;
    if (std.mem.eql(u8, s, "anyfunc") || std.mem.eql(u8, s, "funcref")) return WASM_GLOBAL_KIND_FUNCREF;
    if (std.mem.eql(u8, s, "externref")) return WASM_GLOBAL_KIND_EXTERNREF;
    return null;
}

@c fn wtgWasmGlobalProtoType(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_global_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmGlobalObjData, @ptrCast(ptr.?)) };
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "mutable", jsBool(data.is_mutable));
        * = JS_SetPropertyStr(ctx, obj, "value", jsNewString(ctx, wtgWasmValueTypeToStr(data.kind)));
    }
    return obj;
}

pub fn wtgEnsureWasmGlobalClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_global_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_global_class_id);
    }
    let global_def = JSClassDef{
        class_name: "WebAssembly.Global",
        finalizer: wtgWasmGlobalFinalizer,
        gc_mark: wtgWasmGlobalGcMark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_global_class_id, &global_def);

    const existing = JS_GetClassProto(ctx, wasm_core.g_wasm_global_class_id);
    const has_proto = wtgIsObj(existing);
    JS_FreeValue(ctx, existing);
    if (!has_proto) {
        const global_proto = JS_NewObject(ctx);
        wtgWasmDefineAccessor(ctx, global_proto, "value", "get value", wtgWasmGlobalProtoGetValue, "set value", wtgWasmGlobalProtoSetValue);
        webidlDefineMethod(ctx, global_proto, "valueOf", wtgWasmGlobalProtoValueOf, 0);
        webidlDefineMethod(ctx, global_proto, "type", wtgWasmGlobalProtoType, 0);
        webidlDefineToStringTag(ctx, global_proto, "WebAssembly.Global");
        JS_SetClassProto(ctx, wasm_core.g_wasm_global_class_id, global_proto);
    }
}

@c fn wtgWasmTagFinalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_tag_class_id)) {
        let data = unsafe { @as(*WasmTagObjData, @ptrCast(ptr)) };
        if (data.params.len > 0) unsafe { std.heap.c_allocator.free(data.params); }
        if (data.rec_bytes.len > 0) unsafe { std.heap.c_allocator.free(data.rec_bytes); }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmTagProtoType(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_tag_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmTagObjData, @ptrCast(ptr.?)) };
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(data.params.len))) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsNewString(ctx, wtgWasmValueTypeToStr(data.params[i])));
    }
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "parameters", arr); }
    return obj;
}

pub fn wtgEnsureWasmTagClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_tag_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_tag_class_id);
    }
    let tag_def = JSClassDef{
        class_name: "WebAssembly.Tag",
        finalizer: wtgWasmTagFinalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_tag_class_id, &tag_def);
    const existing = JS_GetClassProto(ctx, wasm_core.g_wasm_tag_class_id);
    const has_proto = wtgIsObj(existing);
    JS_FreeValue(ctx, existing);
    if (!has_proto) {
        const tag_proto = JS_NewObject(ctx);
        webidlDefineMethod(ctx, tag_proto, "type", wtgWasmTagProtoType, 0);
        webidlDefineToStringTag(ctx, tag_proto, "WebAssembly.Tag");
        JS_SetClassProto(ctx, wasm_core.g_wasm_tag_class_id, tag_proto);
    }
}

pub fn wtgWasmParseValueTypeList(ctx: *JSContext, alloc: std.mem.Allocator, list_val: JSValue, require_string: bool): ([]u8)? {
    if (!wtgIsObj(list_val)) {
        * = webidlThrowTypeError(ctx, "Expected sequence of WebAssembly value types");
        return null;
    }
    const len_v = unsafe { JS_GetPropertyStr(ctx, list_val, "length") };
    if (jsIsException(len_v)) return null;
    if (jsIsUndefined(len_v) && !JS_IsArray(list_val)) {
        JS_FreeValue(ctx, len_v);
        * = webidlThrowTypeError(ctx, "Expected sequence of WebAssembly value types");
        return null;
    }
    let len_i: i32 = 0;
    if (JS_ToInt32(ctx, &len_i, len_v) < 0) {
        JS_FreeValue(ctx, len_v);
        return null;
    }
    JS_FreeValue(ctx, len_v);
    if (len_i < 0) {
        * = webidlThrowTypeError(ctx, "Invalid sequence length");
        return null;
    }
    const n: usize = @intCast(len_i);
    if (n == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    let out = unsafe { alloc.alloc(u8, n) } catch {
        * = webidlThrowRangeError(ctx, "Out of memory");
        return null;
    };
    let i: u32 = 0;
    while (i < @as(u32, @intCast(n))) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, list_val, i);
        if (jsIsException(item)) {
            unsafe { alloc.free(out); }
            return null;
        }
        if (require_string && item.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, item);
            unsafe { alloc.free(out); }
            * = webidlThrowTypeError(ctx, "WebAssembly value type must be a string");
            return null;
        }
        const s = wtgToSlice(ctx, alloc, item);
        JS_FreeValue(ctx, item);
        const vt_opt = wtgWasmParseValueType(s);
        unsafe { alloc.free(s); }
        if (vt := vt_opt) {
            out[i] = vt;
        } else {
            unsafe { alloc.free(out); }
            * = webidlThrowTypeError(ctx, "Invalid WebAssembly value type");
            return null;
        }
    }
    return out;
}

pub @c fn wtgWasmTagCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Tag: must be invoked with 'new'");
    }
    if (argc < 1 || !wtgIsObj(wtgGetArg(argc, argv, 0))) {
        return webidlThrowTypeError(ctx, "WebAssembly.Tag: descriptor must be an object");
    }
    const desc = wtgGetArg(argc, argv, 0);
    const params_val = unsafe { JS_GetPropertyStr(ctx, desc, "parameters") };
    if (jsIsException(params_val)) return params_val;
    if (jsIsUndefined(params_val)) {
        JS_FreeValue(ctx, params_val);
        return webidlThrowTypeError(ctx, "WebAssembly.Tag: 'parameters' is required");
    }
    const alloc = std.heap.c_allocator;
    const params_opt = wtgWasmParseValueTypeList(ctx, alloc, params_val, false);
    JS_FreeValue(ctx, params_val);
    if (params_opt == null) return jsException();
    const params = params_opt.?;

    let data = unsafe { alloc.create(WasmTagObjData) } catch {
        if (params.len > 0) unsafe { alloc.free(params); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmTagObjData{ params: params, rec_idx: 0, rec_bytes: [] };

    wtgEnsureWasmTagClass(ctx);
    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_tag_class_id);
    if (jsIsException(obj)) {
        if (data.params.len > 0) unsafe { alloc.free(data.params); }
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn wtgWasmExcFinalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_exc_class_id)) {
        let data = unsafe { @as(*WasmExceptionObjData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.tag_val);
        if (ap := data.args) {
            let i: usize = 0;
            while (i < data.args_len) : (i += 1) {
                unsafe { JS_FreeValueRT(rt, ap[i]); }
            }
            if (data.args_len > 0) unsafe { std.heap.c_allocator.free(ap[0..data.args_len]); }
        }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmExcGcMark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_exc_class_id)) {
        const data = unsafe { @as(*WasmExceptionObjData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.tag_val, mark_func);
        if (ap := data.args) {
            let i: usize = 0;
            while (i < data.args_len) : (i += 1) {
                unsafe { JS_MarkValue(rt, ap[i], mark_func); }
            }
        }
    }
}

pub @c fn wtgWasmExcCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception: must be invoked with 'new'");
    }
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception: 2 arguments required");
    }
    const tag_val = wtgGetArg(argc, argv, 0);
    const tag_ptr = JS_GetOpaque2(ctx, tag_val, wasm_core.g_wasm_tag_class_id);
    if (tag_ptr == null) return jsException();
    const tag_data = unsafe { @as(*WasmTagObjData, @ptrCast(tag_ptr.?)) };

    const payload = wtgGetArg(argc, argv, 1);
    if (!wtgIsObj(payload)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception: payload must be iterable");
    }
    const plen_v = unsafe { JS_GetPropertyStr(ctx, payload, "length") };
    if (jsIsException(plen_v)) return plen_v;
    if (jsIsUndefined(plen_v) && !JS_IsArray(payload)) {
        JS_FreeValue(ctx, plen_v);
        return webidlThrowTypeError(ctx, "WebAssembly.Exception: payload must be iterable");
    }
    let plen_i: i32 = 0;
    if (JS_ToInt32(ctx, &plen_i, plen_v) < 0) {
        JS_FreeValue(ctx, plen_v);
        return jsException();
    }
    JS_FreeValue(ctx, plen_v);
    if (plen_i < 0 || @as(usize, @intCast(plen_i)) != tag_data.params.len) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception: payload length mismatch");
    }

    const alloc = std.heap.c_allocator;
    const n = tag_data.params.len;
    let args_ptr: ([*]JSValue!)? = null;
    if (n > 0) {
        let buf = unsafe { alloc.alloc(JSValue, n) } catch return webidlThrowRangeError(ctx, "Out of memory");
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const raw = JS_GetPropertyUint32(ctx, payload, @as(u32, @intCast(i)));
            if (jsIsException(raw)) {
                let k: usize = 0;
                while (k < i) : (k += 1) JS_FreeValue(ctx, buf[k]);
                unsafe { alloc.free(buf); }
                return jsException();
            }
            const coerced = wtgWasmCoerceGlobalValue(ctx, tag_data.params[i], raw);
            JS_FreeValue(ctx, raw);
            if (jsIsException(coerced)) {
                let k: usize = 0;
                while (k < i) : (k += 1) JS_FreeValue(ctx, buf[k]);
                unsafe { alloc.free(buf); }
                return jsException();
            }
            buf[i] = coerced;
        }
        args_ptr = buf.ptr;
    }

    let has_stack = false;
    if (argc >= 3 && wtgIsObj(wtgGetArg(argc, argv, 2))) {
        const ts = unsafe { JS_GetPropertyStr(ctx, wtgGetArg(argc, argv, 2), "traceStack") };
        if (!jsIsException(ts)) {
            has_stack = jsToBool(ctx, ts);
            JS_FreeValue(ctx, ts);
        } else {
            wtgClearExc(ctx);
        }
    }

    let data = unsafe { alloc.create(WasmExceptionObjData) } catch {
        if (ap := args_ptr) {
            let k: usize = 0;
            while (k < n) : (k += 1) unsafe { JS_FreeValue(ctx, ap[k]); }
            if (n > 0) unsafe { alloc.free(ap[0..n]); }
        }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmExceptionObjData{
        tag_val: JS_DupValue(ctx, tag_val),
        args: args_ptr,
        args_len: n,
        has_stack: has_stack,
    };

    wtgEnsureWasmExcClass(ctx);
    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_exc_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.tag_val);
        if (ap := data.args) {
            let k: usize = 0;
            while (k < data.args_len) : (k += 1) unsafe { JS_FreeValue(ctx, ap[k]); }
            if (data.args_len > 0) unsafe { alloc.free(ap[0..data.args_len]); }
        }
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn wtgWasmExcProtoIs(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_exc_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmExceptionObjData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception.prototype.is: 1 argument required");
    }
    const tag_arg = wtgGetArg(argc, argv, 0);
    if (JS_GetOpaque2(ctx, tag_arg, wasm_core.g_wasm_tag_class_id) == null) return jsException();
    return jsBool(wtgSameObj(data.tag_val, tag_arg));
}

@c fn wtgWasmExcProtoGetArg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_exc_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmExceptionObjData, @ptrCast(ptr.?)) };
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception.prototype.getArg: 2 arguments required");
    }
    const tag_arg = wtgGetArg(argc, argv, 0);
    if (JS_GetOpaque2(ctx, tag_arg, wasm_core.g_wasm_tag_class_id) == null) return jsException();
    if (!wtgSameObj(data.tag_val, tag_arg)) {
        return webidlThrowTypeError(ctx, "WebAssembly.Exception.prototype.getArg: tag does not match");
    }
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, wtgGetArg(argc, argv, 1)) < 0) return jsException();
    if (std.math.isNan(d) || !std.math.isFinite(d)) {
        return webidlThrowRangeError(ctx, "WebAssembly.Exception.prototype.getArg: index out of range");
    }
    const t = @trunc(d);
    if (t < 0.0 || t >= @as(f64, @floatFromInt(data.args_len))) {
        return webidlThrowRangeError(ctx, "WebAssembly.Exception.prototype.getArg: index out of range");
    }
    const idx: usize = @intFromFloat(t);
    if (ap := data.args) {
        return JS_DupValue(ctx, unsafe { ap[idx] });
    }
    return webidlThrowRangeError(ctx, "WebAssembly.Exception.prototype.getArg: index out of range");
}

@c fn wtgWasmExcProtoGetStack(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_exc_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmExceptionObjData, @ptrCast(ptr.?)) };
    if (data.has_stack) return jsNewString(ctx, "");
    return jsUndefined();
}

pub fn wtgEnsureWasmExcClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_exc_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_exc_class_id);
    }
    let exc_def = JSClassDef{
        class_name: "WebAssembly.Exception",
        finalizer: wtgWasmExcFinalizer,
        gc_mark: wtgWasmExcGcMark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_exc_class_id, &exc_def);
    const existing = JS_GetClassProto(ctx, wasm_core.g_wasm_exc_class_id);
    const has_proto = wtgIsObj(existing);
    JS_FreeValue(ctx, existing);
    if (!has_proto) {
        const exc_proto = JS_NewObject(ctx);
        webidlDefineMethod(ctx, exc_proto, "getArg", wtgWasmExcProtoGetArg, 2);
        webidlDefineMethod(ctx, exc_proto, "is", wtgWasmExcProtoIs, 1);
        wtgWasmDefineAccessor(ctx, exc_proto, "stack", "get stack", wtgWasmExcProtoGetStack, null, null);
        webidlDefineToStringTag(ctx, exc_proto, "WebAssembly.Exception");
        JS_SetClassProto(ctx, wasm_core.g_wasm_exc_class_id, exc_proto);
    }
}

let g_wasm_empty_byte: [1]u8 = [ 0 ];

fn wtgWasmReleaseBacking(backing: *WasmMemoryBacking) {
    if (backing.refcount > 0) {
        backing.refcount -= 1;
    }
    if (backing.refcount == 0) {
        if (!backing.is_external) {
            if (p := backing.ptr) {
                unsafe { std.heap.c_allocator.free(p[0..backing.cap]); }
                backing.ptr = null;
            }
        } else {
            backing.ptr = null;
        }
        unsafe { std.heap.c_allocator.destroy(backing); }
    }
}

@c fn wtgWasmBufRealloc(rt: *JSRuntime, opaque: *!?, ptr: *!?, size: usize): *!? {
    * = rt;
    * = ptr;
    if (opaque == null) return null;
    let backing = unsafe { @as(*WasmMemoryBacking, @ptrCast(opaque.?)) };
    if (size == 0) {
        wtgWasmReleaseBacking(backing);
        return null;
    }
    if (size > backing.cap) return null;
    if (p := backing.ptr) {
        return unsafe { @ptrCast(p) };
    }
    return null;
}

@c fn wtgWasmMemFinalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_mem_class_id)) {
        const data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.buffer);
        JS_FreeValueRT(rt, data.owner_inst);
        if (e := data.backing_ext) {
            wasmRtExternDelete(e, data.use_classic);
        }
        if (inst := data.backing_inst) {
            unsafe { wasm_instance_delete(inst); }
        }
        if (m := data.backing_mod) {
            unsafe { wasm_runtime_unload(m); }
        }
        wtgWasmReleaseBacking(data.backing);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn wtgWasmMemGcMark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, wasm_core.g_wasm_mem_class_id)) {
        const data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.buffer, mark_func);
        JS_MarkValue(rt, data.owner_inst, mark_func);
    }
}

pub fn wtgToEnforceRangeU32(ctx: *JSContext, val: JSValue): u32? {
    let d: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &d, val) } < 0) return null;
    if (std.math.isNan(d) || !std.math.isFinite(d)) {
        * = webidlThrowTypeError(ctx, "Value must be a finite number");
        return null;
    }
    const t = @trunc(d);
    if (t < 0.0 || t > 4294967295.0) {
        * = webidlThrowTypeError(ctx, "Value is outside the [0, 4294967295] range");
        return null;
    }
    return @as(u32, @intFromFloat(t));
}

fn wtgWasmEnsureBackingCap(backing: *WasmMemoryBacking, min_cap: usize): bool {
    const need = if (min_cap == 0) @as(usize, 1) else min_cap;
    if (backing.ptr != null && backing.cap >= need) return true;
    const new_slice = unsafe { std.heap.c_allocator.alloc(u8, need) } catch return false;
    @memset(new_slice, 0);
    if (old_p := backing.ptr) {
        const copy_len = if (backing.cap < need) backing.cap else need;
        if (copy_len > 0) {
            unsafe { @memcpy(new_slice[0..copy_len], old_p[0..copy_len]); }
        }
        unsafe { std.heap.c_allocator.free(old_p[0..backing.cap]); }
    }
    backing.ptr = new_slice.ptr;
    backing.cap = need;
    return true;
}

@c fn wtgWasmBufferRejectTransfer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "WebAssembly.Memory buffer cannot be transferred or detached");
}

@c fn wtgWasmBufferResizeData(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]const JSValue!,
): JSValue {
    * = magic;
    const mem_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque2(ctx, mem_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };

    const arg0 = wtgGetArg(argc, argv, 0);
    let new_len_f: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &new_len_f, arg0) } < 0) return jsException();
    if (std.math.isNan(new_len_f) || new_len_f < 0.0 || !std.math.isFinite(new_len_f)) {
        return webidlThrowRangeError(ctx, "Invalid array buffer length");
    }
    const new_len_trunc = @trunc(new_len_f);
    const cur_bytes: f64 = @as(f64, @floatFromInt(data.pages)) * @as(f64, @floatFromInt(WASM_PAGE_SIZE));
    const max_pages = if (data.has_max) data.max_pages else WASM_MAX_PAGES;
    const max_bytes: f64 = @as(f64, @floatFromInt(max_pages)) * @as(f64, @floatFromInt(WASM_PAGE_SIZE));
    if (new_len_trunc < cur_bytes || new_len_trunc > max_bytes) {
        return webidlThrowRangeError(ctx, "Invalid array buffer length");
    }
    const new_bytes_u64: u64 = @intFromFloat(new_len_trunc);
    if (new_bytes_u64 % @as(u64, WASM_PAGE_SIZE) != 0) {
        return webidlThrowRangeError(ctx, "WebAssembly.Memory buffer can only grow by page multiples");
    }
    const new_pages: u32 = @as(u32, @intCast(new_bytes_u64 / @as(u64, WASM_PAGE_SIZE)));

    if (!data.shared) {
        if (!wtgWasmEnsureBackingCap(data.backing, @as(usize, new_bytes_u64))) {
            return webidlThrowRangeError(ctx, "Out of memory");
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ab_ctor = if (data.shared)
        unsafe { JS_GetPropertyStr(ctx, global, "SharedArrayBuffer") }
    else
        unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    const ab_proto = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "prototype") };
    defer JS_FreeValue(ctx, ab_proto);
    const proto_fn = if (data.shared)
        unsafe { JS_GetPropertyStr(ctx, ab_proto, "grow") }
    else
        unsafe { JS_GetPropertyStr(ctx, ab_proto, "resize") };
    defer JS_FreeValue(ctx, proto_fn);

    let call_args: [1]JSValue = [ jsFloat(new_len_trunc) ];
    const res = unsafe { JS_Call(ctx, proto_fn, this_val, 1, @ptrCast(&call_args[0])) };
    if (jsIsException(res)) return res;
    data.pages = new_pages;
    return res;
}

fn wtgWasmCreateBuffer(ctx: *JSContext, mem_obj: JSValue, data: *WasmMemoryData): JSValue {
    if (wm := data.wamr_mem) {
        data.pages = wtgWasmMemCurPages(wm, data.use_classic);
        const base = wasmRtMemoryGetBaseAddress(wm, data.use_classic);
        if (base != null) {
            data.backing.ptr = unsafe { @ptrCast(base.?) };
            data.backing.cap = @as(usize, data.pages) * WASM_PAGE_SIZE;
        }
    }
    const byte_len: usize = @as(usize, data.pages) * WASM_PAGE_SIZE;
    const max_pages: u32 = if (data.has_max) data.max_pages else WASM_MAX_PAGES;
    const max_len: usize = if (data.is_resizable) @as(usize, max_pages) * WASM_PAGE_SIZE else 0;

    if (!data.backing.is_external) {
        if (!wtgWasmEnsureBackingCap(data.backing, if (data.shared) @as(usize, max_pages) * WASM_PAGE_SIZE else byte_len)) {
            return webidlThrowRangeError(ctx, "Out of memory");
        }
    }

    data.backing.refcount += 1;
    let raw_ptr: [*]u8! = &g_wasm_empty_byte[0];
    if (p := data.backing.ptr) {
        raw_ptr = p;
    }
    const opaque_ptr: *!? = unsafe { @ptrCast(data.backing) };
    const buf = unsafe { JS_NewArrayBuffer(ctx, raw_ptr, byte_len, max_len, wtgWasmBufRealloc, opaque_ptr, data.shared) };
    if (jsIsException(buf)) {
        wtgWasmReleaseBacking(data.backing);
        return buf;
    }

    if (data.is_resizable) {
        let fdata: [1]JSValue = [ mem_obj ];
        if (data.shared) {
            const r_fn = unsafe { JS_NewCFunctionData2(ctx, wtgWasmBufferResizeData, "grow", 1, 0, 1, @ptrCast(&fdata[0])) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, buf, "grow", r_fn, JS_PROP_CONFIGURABLE); }
        } else {
            const r_fn = unsafe { JS_NewCFunctionData2(ctx, wtgWasmBufferResizeData, "resize", 1, 0, 1, @ptrCast(&fdata[0])) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, buf, "resize", r_fn, JS_PROP_CONFIGURABLE); }
        }
    }

    if (!data.shared) {
        const t1 = JS_NewCFunction2(ctx, wtgWasmBufferRejectTransfer, "transfer", 0, JS_CFUNC_generic, 0);
        unsafe { * = JS_DefinePropertyValueStr(ctx, buf, "transfer", t1, JS_PROP_CONFIGURABLE); }
        const t2 = JS_NewCFunction2(ctx, wtgWasmBufferRejectTransfer, "transferToFixedLength", 0, JS_CFUNC_generic, 0);
        unsafe { * = JS_DefinePropertyValueStr(ctx, buf, "transferToFixedLength", t2, JS_PROP_CONFIGURABLE); }
    } else {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const freeze_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "freeze") };
        defer JS_FreeValue(ctx, freeze_fn);
        if (JS_IsFunction(ctx, freeze_fn)) {
            let f_args: [1]JSValue = [ buf ];
            const fr = unsafe { JS_Call(ctx, freeze_fn, obj_ctor, 1, @ptrCast(&f_args[0])) };
            JS_FreeValue(ctx, fr);
        }
    }

    return buf;
}

pub @c fn wtgWasmMemoryCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': 1 argument required, but only 0 present.");
    }
    const desc = wtgGetArg(argc, argv, 0);
    if (!wtgIsObj(desc)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': descriptor must be an object");
    }

    // 1. initial
    let has_initial = false;
    let initial_pages: u32 = 0;
    const iv = unsafe { JS_GetPropertyStr(ctx, desc, "initial") };
    if (jsIsException(iv)) return iv;
    if (!jsIsUndefined(iv)) {
        has_initial = true;
        const parsed = wtgToEnforceRangeU32(ctx, iv);
        JS_FreeValue(ctx, iv);
        if (parsed == null) return jsException();
        initial_pages = parsed.?;
    } else {
        JS_FreeValue(ctx, iv);
    }

    // 2. maximum
    let has_max = false;
    let max_pages: u32 = 0;
    const mv = unsafe { JS_GetPropertyStr(ctx, desc, "maximum") };
    if (jsIsException(mv)) return mv;
    if (!jsIsUndefined(mv)) {
        has_max = true;
        const parsed = wtgToEnforceRangeU32(ctx, mv);
        JS_FreeValue(ctx, mv);
        if (parsed == null) return jsException();
        max_pages = parsed.?;
    } else {
        JS_FreeValue(ctx, mv);
    }

    // 3. minimum
    let has_min = false;
    let min_pages: u32 = 0;
    const minv = unsafe { JS_GetPropertyStr(ctx, desc, "minimum") };
    if (jsIsException(minv)) return minv;
    if (!jsIsUndefined(minv)) {
        has_min = true;
        const parsed = wtgToEnforceRangeU32(ctx, minv);
        JS_FreeValue(ctx, minv);
        if (parsed == null) return jsException();
        min_pages = parsed.?;
    } else {
        JS_FreeValue(ctx, minv);
    }

    // 4. shared
    const sv = unsafe { JS_GetPropertyStr(ctx, desc, "shared") };
    if (jsIsException(sv)) return sv;
    const is_shared = jsToBool(ctx, sv);
    JS_FreeValue(ctx, sv);

    // 5. address / index (default "i32", optional "i64")
    const alloc = std.heap.c_allocator;
    let is_i64 = false;
    let av = unsafe { JS_GetPropertyStr(ctx, desc, "address") };
    if (jsIsException(av)) return av;
    if (jsIsUndefined(av)) {
        JS_FreeValue(ctx, av);
        av = unsafe { JS_GetPropertyStr(ctx, desc, "index") };
        if (jsIsException(av)) return av;
    }
    if (!jsIsUndefined(av)) {
        const addr_str = wtgToSlice(ctx, alloc, av);
        JS_FreeValue(ctx, av);
        defer unsafe { alloc.free(addr_str); }
        if (std.mem.eql(u8, addr_str, "i64")) {
            is_i64 = true;
        } else if (std.mem.eql(u8, addr_str, "i32")) {
            is_i64 = false;
        } else {
            return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': invalid address type");
        }
    } else {
        JS_FreeValue(ctx, av);
    }

    if (has_initial && has_min) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': Cannot specify both 'initial' and 'minimum'");
    }
    if (!has_initial && !has_min) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': 'initial' or 'minimum' is required");
    }

    const pages = if (has_initial) initial_pages else min_pages;
    if (is_shared && !has_max) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebAssembly.Memory': 'maximum' is required for shared memory");
    }
    if (has_max && pages > max_pages) {
        return webidlThrowRangeError(ctx, "Failed to construct 'WebAssembly.Memory': initial size exceeds maximum");
    }
    if (pages > WASM_MAX_PAGES || (has_max && max_pages > WASM_MAX_PAGES)) {
        return webidlThrowRangeError(ctx, "Failed to construct 'WebAssembly.Memory': size exceeds maximum");
    }

    let bm_wamr: (*WASMMemoryInstance)? = null;
    let bm_inst: (*WasmInstanceT)? = null;
    let bm_mod: (*WASMModuleCommon)? = null;
    let bm_ext: (*WasmExternT)? = null;
    let is_ext_backing = false;
    if (!is_shared && pages <= 4096) {
        const bm_opt = wtgWasmCreateBackingMemory(pages, max_pages, has_max);
        if (bm := bm_opt) {
            bm_wamr = bm.wamr_mem;
            bm_inst = bm.inst_ptr;
            bm_mod = bm.mod_ptr;
            bm_ext = bm.ext_ptr;
            is_ext_backing = true;
        }
    }

    let backing = unsafe { alloc.create(WasmMemoryBacking) } catch {
        if (e := bm_ext) { unsafe { wasm_extern_delete(e); } }
        if (inst := bm_inst) { unsafe { wasm_instance_delete(inst); } }
        if (m := bm_mod) { unsafe { wasm_runtime_unload(m); } }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    backing.* = WasmMemoryBacking{ ptr: null, cap: 0, refcount: 1, is_external: is_ext_backing };

    let data = unsafe { alloc.create(WasmMemoryData) } catch {
        if (e := bm_ext) { unsafe { wasm_extern_delete(e); } }
        if (inst := bm_inst) { unsafe { wasm_instance_delete(inst); } }
        if (m := bm_mod) { unsafe { wasm_runtime_unload(m); } }
        wtgWasmReleaseBacking(backing);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmMemoryData{
        backing: backing,
        pages: pages,
        max_pages: max_pages,
        has_max: has_max,
        shared: is_shared,
        is_i64: is_i64,
        is_resizable: false,
        buffer: jsUndefined(),
        wamr_mem: bm_wamr,
        owner_inst: jsUndefined(),
        backing_inst: bm_inst,
        backing_mod: bm_mod,
        backing_ext: bm_ext,
    };

    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_mem_class_id);
    if (jsIsException(obj)) {
        if (e := data.backing_ext) { unsafe { wasm_extern_delete(e); } }
        if (inst := data.backing_inst) { unsafe { wasm_instance_delete(inst); } }
        if (m := data.backing_mod) { unsafe { wasm_runtime_unload(m); } }
        wtgWasmReleaseBacking(backing);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (wtgIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const buf = wtgWasmCreateBuffer(ctx, obj, data);
    if (jsIsException(buf)) {
        wtgWasmReleaseBacking(backing);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return buf;
    }
    data.buffer = buf;
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn wtgWasmMemoryGetBuffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.buffer);
}

@c fn wtgWasmMemoryGrow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'grow' on 'WebAssembly.Memory': 1 argument required");
    }
    const delta_opt = wtgToEnforceRangeU32(ctx, wtgGetArg(argc, argv, 0));
    if (delta_opt == null) return jsException();
    const delta = delta_opt.?;

    const old_pages = data.pages;
    const max_limit = if (data.has_max) data.max_pages else WASM_MAX_PAGES;
    if (delta > max_limit || old_pages > max_limit - delta) {
        return webidlThrowRangeError(ctx, "WebAssembly.Memory.grow(): Maximum memory size exceeded");
    }
    const new_pages = old_pages + delta;

    if (wm := data.wamr_mem) {
        if (!wasmRtMemoryEnlarge(wm, @as(u64, delta), data.use_classic)) {
            return webidlThrowRangeError(ctx, "WebAssembly.Memory.grow(): Maximum memory size exceeded");
        }
    }

    if (!data.shared) {
        JS_DetachArrayBuffer(ctx, data.buffer);
        JS_FreeValue(ctx, data.buffer);
        data.buffer = jsUndefined();
    } else {
        JS_FreeValue(ctx, data.buffer);
        data.buffer = jsUndefined();
    }

    data.pages = new_pages;
    const new_buf = wtgWasmCreateBuffer(ctx, this_val, data);
    if (jsIsException(new_buf)) return new_buf;
    data.buffer = new_buf;
    return jsFloat(@as(f64, @floatFromInt(old_pages)));
}

@c fn wtgWasmMemoryType(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };

    const out = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, out, "minimum", jsFloat(@as(f64, @floatFromInt(data.pages)))); }
    if (data.has_max) {
        unsafe { * = JS_SetPropertyStr(ctx, out, "maximum", jsFloat(@as(f64, @floatFromInt(data.max_pages)))); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, out, "shared", jsBool(data.shared)); }
    return out;
}

@c fn wtgWasmMemoryToFixedLengthBuffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };
    if (!data.is_resizable) {
        return JS_DupValue(ctx, data.buffer);
    }
    data.is_resizable = false;
    if (!data.shared) {
        JS_DetachArrayBuffer(ctx, data.buffer);
    }
    JS_FreeValue(ctx, data.buffer);
    data.buffer = jsUndefined();
    const new_buf = wtgWasmCreateBuffer(ctx, this_val, data);
    if (jsIsException(new_buf)) return new_buf;
    data.buffer = new_buf;
    return JS_DupValue(ctx, data.buffer);
}

@c fn wtgWasmMemoryToResizableBuffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque2(ctx, this_val, wasm_core.g_wasm_mem_class_id);
    if (ptr == null) return jsException();
    let data = unsafe { @as(*WasmMemoryData, @ptrCast(ptr.?)) };
    if (data.is_resizable) {
        return JS_DupValue(ctx, data.buffer);
    }
    data.is_resizable = true;
    if (!data.shared) {
        JS_DetachArrayBuffer(ctx, data.buffer);
    }
    JS_FreeValue(ctx, data.buffer);
    data.buffer = jsUndefined();
    const new_buf = wtgWasmCreateBuffer(ctx, this_val, data);
    if (jsIsException(new_buf)) return new_buf;
    data.buffer = new_buf;
    return JS_DupValue(ctx, data.buffer);
}

pub fn wtgEnsureWasmMemClass(ctx: *JSContext) {
    const rt = JS_GetRuntime(ctx);
    if (wasm_core.g_wasm_mem_class_id == 0) {
        * = JS_NewClassID(rt, &wasm_core.g_wasm_mem_class_id);
    }
    let mem_def = JSClassDef{
        class_name: "WebAssembly.Memory",
        finalizer: wtgWasmMemFinalizer,
        gc_mark: wtgWasmMemGcMark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, wasm_core.g_wasm_mem_class_id, &mem_def);

    const existing = JS_GetClassProto(ctx, wasm_core.g_wasm_mem_class_id);
    const has_proto = wtgIsObj(existing);
    JS_FreeValue(ctx, existing);
    if (!has_proto) {
        const mem_proto = JS_NewObject(ctx);
        wtgWasmDefineAccessor(ctx, mem_proto, "buffer", "get buffer", wtgWasmMemoryGetBuffer, null, null);
        webidlDefineMethod(ctx, mem_proto, "grow", wtgWasmMemoryGrow, 1);
        webidlDefineMethod(ctx, mem_proto, "type", wtgWasmMemoryType, 0);
        webidlDefineMethod(ctx, mem_proto, "toFixedLengthBuffer", wtgWasmMemoryToFixedLengthBuffer, 0);
        webidlDefineMethod(ctx, mem_proto, "toResizableBuffer", wtgWasmMemoryToResizableBuffer, 0);
        webidlDefineToStringTag(ctx, mem_proto, "WebAssembly.Memory");
        JS_SetClassProto(ctx, wasm_core.g_wasm_mem_class_id, mem_proto);
    }
}

pub fn wtgWasmWrapMemory(ctx: *JSContext, inst_obj: JSValue, wm: *WASMMemoryInstance, use_classic: bool, backing_ext: (*WasmExternT)?, is_i64: bool): JSValue {
    wtgEnsureWasmMemClass(ctx);
    const pages: u32 = wtgWasmMemCurPages(wm, use_classic);
    const raw_max_pages = wasmRtMemoryGetMaxPageCount(wm, use_classic);
    const raw_bpp = wasmRtMemoryGetBytesPerPage(wm, use_classic);
    const bpp: u64 = if (raw_bpp > 0) raw_bpp else @as(u64, WASM_PAGE_SIZE);
    const max_pages_u64: u64 = if (raw_max_pages > @as(u64, WASM_MAX_PAGES)) raw_max_pages else (raw_max_pages * bpp) / @as(u64, WASM_PAGE_SIZE);
    const is_shared = wasmRtMemoryGetShared(wm, use_classic);
    const base = wasmRtMemoryGetBaseAddress(wm, use_classic);
    const max_pages: u32 = if (max_pages_u64 > @as(u64, WASM_MAX_PAGES)) WASM_MAX_PAGES else @as(u32, @intCast(max_pages_u64));
    const has_max = max_pages_u64 <= @as(u64, WASM_MAX_PAGES);

    const alloc = std.heap.c_allocator;
    let backing = unsafe { alloc.create(WasmMemoryBacking) } catch return webidlThrowRangeError(ctx, "Out of memory");
    backing.* = WasmMemoryBacking{
        ptr: if (base != null) unsafe { @ptrCast(base.?) } else null,
        cap: @as(usize, pages) * WASM_PAGE_SIZE,
        refcount: 1,
        is_external: true,
    };

    let data = unsafe { alloc.create(WasmMemoryData) } catch {
        wtgWasmReleaseBacking(backing);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    data.* = WasmMemoryData{
        backing: backing,
        pages: pages,
        max_pages: max_pages,
        has_max: has_max,
        shared: is_shared,
        is_i64: is_i64,
        is_resizable: false,
        buffer: jsUndefined(),
        wamr_mem: wm,
        owner_inst: JS_DupValue(ctx, inst_obj),
        backing_inst: null,
        backing_mod: null,
        backing_ext: backing_ext,
        use_classic: use_classic,
    };

    const obj = JS_NewObjectClass(ctx, wasm_core.g_wasm_mem_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, data.owner_inst);
        wtgWasmReleaseBacking(backing);
        unsafe { alloc.destroy(data); }
        return obj;
    }

    const buf = wtgWasmCreateBuffer(ctx, obj, data);
    if (jsIsException(buf)) {
        JS_FreeValue(ctx, data.owner_inst);
        wtgWasmReleaseBacking(backing);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return buf;
    }
    data.buffer = buf;
    * = JS_SetOpaque(obj, data);
    return obj;
}

