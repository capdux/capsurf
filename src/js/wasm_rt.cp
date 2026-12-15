// src/js/wasm_rt.cp
// CapSurf WAMR (wasm-micro-runtime 2.4.3) Native C-FFI Binding & Minimal Runtime Wrapper
// Static library: vendor/wasm-micro-runtime/build-capsurf/libiwasm.a (-liwasm)
// Build flags: FAST_INTERP=1, SIMD=1, BULK_MEMORY=1, MULTI_MODULE=0, REF_TYPES=1,
//              AOT=0, JIT=0, LIBC_BUILTIN=0, LIBC_WASI=0

pub const WASM_KIND_FUNC: i32 = 0;
pub const WASM_KIND_TABLE: i32 = 1;
pub const WASM_KIND_MEMORY: i32 = 2;
pub const WASM_KIND_GLOBAL: i32 = 3;

pub const WASM_VALKIND_I32: u8 = 0;
pub const WASM_VALKIND_I64: u8 = 1;
pub const WASM_VALKIND_F32: u8 = 2;
pub const WASM_VALKIND_F64: u8 = 3;
pub const WASM_VALKIND_V128: u8 = 4;
pub const WASM_VALKIND_EXTERNREF: u8 = 128;
pub const WASM_VALKIND_FUNCREF: u8 = 129;

pub const WASM_EXTERN_FUNC: u8 = 0;
pub const WASM_EXTERN_GLOBAL: u8 = 1;
pub const WASM_EXTERN_TABLE: u8 = 2;
pub const WASM_EXTERN_MEMORY: u8 = 3;

pub @c {
    @opaque struct WASMModuleCommon {}
    @opaque struct WASMModuleInstanceCommon {}
    @opaque struct WASMMemoryInstance {}
    @opaque struct WASMExecEnv {}
    @opaque struct WASMFuncType {}
    @opaque struct WASMTableType {}
    @opaque struct WASMGlobalType {}
    @opaque struct WASMMemory {}
    @opaque struct WasmEngineT {}
    @opaque struct WasmStoreT {}
    @opaque struct WasmValtypeT {}
    @opaque struct WasmFunctypeT {}
    @opaque struct WasmGlobaltypeT {}
    @opaque struct WasmMemorytypeT {}
    @opaque struct WasmTabletypeT {}
    @opaque struct WasmFuncT {}
    @opaque struct WasmGlobalT {}
    @opaque struct WasmMemoryT {}
    @opaque struct WasmTableT {}
    @opaque struct WasmExternT {}
    @opaque struct WasmTrapT {}

    struct WasmLimitsT {
        min: u32;
        max: u32;
    }

    struct WasmByteVecT {
        size: usize;
        data: *!?;
        num_elems: usize;
        size_of_elem: usize;
        lock: *!?;
    }

    struct WasmValtypeVecT {
        size: usize;
        data: *!?;
        num_elems: usize;
        size_of_elem: usize;
        lock: *!?;
    }

    struct WasmExternVecT {
        size: usize;
        data: *!?;
        num_elems: usize;
        size_of_elem: usize;
        lock: *!?;
    }

    struct WasmValVecT {
        size: usize;
        data: *!?;
        num_elems: usize;
        size_of_elem: usize;
        lock: *!?;
    }

    struct WasmInstanceT {
        store: (*WasmStoreT)?;
        exports: *!?;
        host_info_info: *!?;
        host_info_finalizer: *!?;
        inst_comm_rt: (*WASMModuleInstanceCommon)?;
    }

    struct WasmValPayload {
        i64_val: i64;
    }

    struct WasmValT {
        kind: u8;
        paddings: [7]u8;
        of: WasmValPayload;
    }

    struct WasmExportT {
        name: [*c]const u8;
        kind: i32;
        type_ptr: *!?;
    }

    struct WasmImportT {
        module_name: [*c]const u8;
        name: [*c]const u8;
        kind: i32;
        linked: bool;
        type_ptr: *!?;
    }

    struct WasmGlobalInstT {
        kind: u8;
        is_mutable: bool;
        global_data: *!?;
    }

    struct WasmTableInstT {
        elem_kind: u8;
        cur_size: u32;
        max_size: u32;
        elems: *!?;
    }

    fn wasm_runtime_init(): bool;
    fn wasm_runtime_destroy();
    fn wasm_runtime_init_thread_env(): bool;
    fn wasm_runtime_destroy_thread_env();

    fn wasm_runtime_load(buf: [*]u8!, size: u32, error_buf: [*]u8!, error_buf_size: u32): (*WASMModuleCommon)?;
    fn wasm_runtime_unload(module: *WASMModuleCommon);

    fn wasm_runtime_instantiate(
        module: *WASMModuleCommon,
        stack_size: u32,
        heap_size: u32,
        error_buf: [*]u8!,
        error_buf_size: u32,
    ): (*WASMModuleInstanceCommon)?;
    fn wasm_runtime_deinstantiate(module_inst: *WASMModuleInstanceCommon);

    fn wasm_runtime_create_exec_env(module_inst: *WASMModuleInstanceCommon, stack_size: u32): (*WASMExecEnv)?;
    fn wasm_runtime_destroy_exec_env(exec_env: *WASMExecEnv);

    fn wasm_runtime_get_import_count(module: *WASMModuleCommon): i32;
    fn wasm_runtime_get_import_type(module: *WASMModuleCommon, import_index: i32, import_type: *WasmImportT);
    fn wasm_runtime_get_export_count(module: *WASMModuleCommon): i32;
    fn wasm_runtime_get_export_type(module: *WASMModuleCommon, export_index: i32, export_type: *WasmExportT);

    fn wasm_func_type_get_param_count(func_type: *WASMFuncType): u32;
    fn wasm_func_type_get_param_valkind(func_type: *WASMFuncType, param_index: u32): u8;
    fn wasm_func_type_get_result_count(func_type: *WASMFuncType): u32;
    fn wasm_func_type_get_result_valkind(func_type: *WASMFuncType, result_index: u32): u8;

    fn wasm_global_type_get_valkind(global_type: *WASMGlobalType): u8;
    fn wasm_global_type_get_mutable(global_type: *WASMGlobalType): bool;

    fn wasm_memory_type_get_shared(memory_type: *WASMMemory): bool;
    fn wasm_memory_type_get_init_page_count(memory_type: *WASMMemory): u32;
    fn wasm_memory_type_get_max_page_count(memory_type: *WASMMemory): u32;

    fn wasm_table_type_get_elem_kind(table_type: *WASMTableType): u8;
    fn wasm_table_type_get_shared(table_type: *WASMTableType): bool;
    fn wasm_table_type_get_init_size(table_type: *WASMTableType): u32;
    fn wasm_table_type_get_max_size(table_type: *WASMTableType): u32;

    fn wasm_runtime_lookup_function(module_inst: *WASMModuleInstanceCommon, name: [*c]const u8): *!?;
    fn wasm_runtime_lookup_memory(module_inst: *WASMModuleInstanceCommon, name: [*c]const u8): (*WASMMemoryInstance)?;

    fn wasm_memory_get_cur_page_count(memory_inst: *WASMMemoryInstance): u64;
    fn wasm_memory_get_max_page_count(memory_inst: *WASMMemoryInstance): u64;
    fn wasm_memory_get_bytes_per_page(memory_inst: *WASMMemoryInstance): u64;
    fn wasm_memory_get_shared(memory_inst: *WASMMemoryInstance): bool;
    fn wasm_memory_get_base_address(memory_inst: *WASMMemoryInstance): *!?;
    fn wasm_memory_enlarge(memory_inst: *WASMMemoryInstance, inc_page_count: u64): bool;

    fn wasm_runtime_get_export_global_inst(
        module_inst: *WASMModuleInstanceCommon,
        name: [*c]const u8,
        global_inst: *WasmGlobalInstT,
    ): bool;
    fn wasm_runtime_get_export_table_inst(
        module_inst: *WASMModuleInstanceCommon,
        name: [*c]const u8,
        table_inst: *WasmTableInstT,
    ): bool;
    fn wasm_table_get_func_inst(
        module_inst: *WASMModuleInstanceCommon,
        table_inst: *const WasmTableInstT,
        idx: u32,
    ): *!?;

    fn wasm_runtime_call_wasm(
        exec_env: *WASMExecEnv,
        function: *!?,
        argc: u32,
        argv: [*]u32!,
    ): bool;
    fn wasm_runtime_call_wasm_a(
        exec_env: *WASMExecEnv,
        function: *!?,
        num_results: u32,
        results: [*]WasmValT!,
        num_args: u32,
        args: [*]WasmValT!,
    ): bool;
    fn wasm_runtime_get_exec_env_tls(): (*WASMExecEnv)?;
    fn wasm_runtime_set_exec_env_tls(exec_env: (*WASMExecEnv)?);

    fn wasm_runtime_get_exception(module_inst: *WASMModuleInstanceCommon): ([*:0]const u8)?;
    fn wasm_runtime_clear_exception(module_inst: *WASMModuleInstanceCommon);

    fn wasm_engine_new(): (*WasmEngineT)?;
    fn wasm_engine_delete(engine: *WasmEngineT);
    fn wasm_store_new(engine: *WasmEngineT): (*WasmStoreT)?;
    fn wasm_store_delete(store: *WasmStoreT);

    fn wasm_valtype_new(kind: u8): (*WasmValtypeT)?;
    fn wasm_valtype_delete(vt: *WasmValtypeT);
    fn wasm_valtype_vec_new_uninitialized(out: *WasmValtypeVecT, size: usize);
    fn wasm_valtype_vec_delete(vec: *WasmValtypeVecT);
    fn wasm_functype_new(params: *WasmValtypeVecT, results: *WasmValtypeVecT): (*WasmFunctypeT)?;
    fn wasm_functype_delete(ft: *WasmFunctypeT);

    fn wasm_globaltype_new(vt: *WasmValtypeT, mutability: u8): (*WasmGlobaltypeT)?;
    fn wasm_globaltype_delete(gt: *WasmGlobaltypeT);
    fn wasm_global_new(store: *WasmStoreT, gt: *const WasmGlobaltypeT, init: *const WasmValT): (*WasmGlobalT)?;
    fn wasm_global_as_extern(g: *WasmGlobalT): (*WasmExternT)?;

    fn wasm_memorytype_new(limits: *const WasmLimitsT): (*WasmMemorytypeT)?;
    fn wasm_memorytype_delete(mt: *WasmMemorytypeT);
    fn wasm_memory_new(store: *WasmStoreT, mt: *const WasmMemorytypeT): (*WasmMemoryT)?;
    fn wasm_memory_as_extern(m: *WasmMemoryT): (*WasmExternT)?;

    fn wasm_tabletype_new(vt: *WasmValtypeT, limits: *const WasmLimitsT): (*WasmTabletypeT)?;
    fn wasm_tabletype_delete(tt: *WasmTabletypeT);
    fn wasm_table_new(store: *WasmStoreT, tt: *const WasmTabletypeT, init: *!?): (*WasmTableT)?;
    fn wasm_table_as_extern(t: *WasmTableT): (*WasmExternT)?;

    fn wasm_byte_vec_new(out: *WasmByteVecT, size: usize, data: [*]const u8!);
    fn wasm_byte_vec_delete(vec: *WasmByteVecT);

    fn wasm_func_new_with_env(
        store: *WasmStoreT,
        ft: *const WasmFunctypeT,
        callback: *!?,
        env: *!?,
        finalizer: *!?,
    ): (*WasmFuncT)?;
    fn wasm_func_as_extern(func: *WasmFuncT): (*WasmExternT)?;
    fn wasm_extern_new_empty(store: *WasmStoreT, kind: u8): (*WasmExternT)?;
    fn wasm_extern_vec_new_uninitialized(out: *WasmExternVecT, size: usize);
    fn wasm_extern_vec_delete(vec: *WasmExternVecT);

    fn wasm_instance_new_with_args(
        store: *WasmStoreT,
        module: *const (*WASMModuleCommon)?,
        imports: *const WasmExternVecT,
        trap: *((*WasmTrapT)?),
        stack_size: u32,
        heap_size: u32,
    ): (*WasmInstanceT)?;
    fn wasm_instance_delete(inst: *WasmInstanceT);
    fn wasm_trap_new(store: *WasmStoreT, msg: *const WasmByteVecT): (*WasmTrapT)?;
    fn wasm_trap_message(trap: *const WasmTrapT, out: *WasmByteVecT);
    fn wasm_trap_delete(trap: *WasmTrapT);

    fn wasm_externref_obj_new(exec_env: *WASMExecEnv, host_obj: *!?): *!?;
    fn wasm_externref_obj_get_value(externref_obj: *!?): *!?;
    fn wasm_obj_is_externref_obj(obj: *!?): bool;
    fn wasm_obj_is_func_obj(obj: *!?): bool;

    fn os_thread_get_stack_boundary(): *!?;
    fn os_mprotect(addr: *!?, size: usize, prot: i32): i32;
    fn getpagesize(): i32;
}

// ============================================================================
// Runtime lifecycle helpers
// ============================================================================

let g_wamr_initialized: bool = false;
let g_wamr_engine: (*WasmEngineT)? = null;
let g_wamr_store: (*WasmStoreT)? = null;

pub const DEFAULT_WASM_STACK_SIZE: u32 = 64 * 1024;
pub const DEFAULT_WASM_HEAP_SIZE: u32 = 0;

fn wasmRtUnprotectStackGuard() {
    // WAMR init_stack_guard_pages() clamps thread stack size to APP_THREAD_STACK_SIZE_MAX (8MB)
    // and mprotects 3 pages (STACK_OVERFLOW_CHECK_GUARD_PAGE_COUNT) with PROT_NONE right in the
    // middle of larger stacks (e.g. debug Cascade frames). Since we run WAMR in FAST_INTERP mode
    // (AOT=0, JIT=0), restore RW on those pages so host stack probing never hits a stray PROT_NONE.
    const stack_min = unsafe { os_thread_get_stack_boundary() };
    if (stack_min != null) {
        const ps_i32 = unsafe { getpagesize() };
        const ps: usize = if (ps_i32 > 0) @as(usize, @intCast(ps_i32)) else 4096;
        * = unsafe { os_mprotect(stack_min, ps * 3, 3) };
    }
}

pub fn wasmRtEnsureInit(): bool {
    if (g_wamr_initialized) return true;
    const eng = unsafe { wasm_engine_new() };
    if (eng == null) return false;
    wasmRtUnprotectStackGuard();
    const st = unsafe { wasm_store_new(eng.?) };
    if (st == null) {
        unsafe { wasm_engine_delete(eng.?); }
        return false;
    }
    g_wamr_engine = eng;
    g_wamr_store = st;
    g_wamr_initialized = true;
    return true;
}

pub fn wasmRtStore(): (*WasmStoreT)? {
    if (!wasmRtEnsureInit()) return null;
    return g_wamr_store;
}

pub fn wasmRtDestroy() {
    if (!g_wamr_initialized) return;
    if (s := g_wamr_store) {
        unsafe { wasm_store_delete(s); }
        g_wamr_store = null;
    }
    if (e := g_wamr_engine) {
        unsafe { wasm_engine_delete(e); }
        g_wamr_engine = null;
    }
    g_wamr_initialized = false;
}

pub fn wasmRtInitThread(): bool {
    if (!wasmRtEnsureInit()) return false;
    const ok = unsafe { wasm_runtime_init_thread_env() };
    if (ok) wasmRtUnprotectStackGuard();
    return ok;
}

pub fn wasmRtDestroyThread() {
    if (!g_wamr_initialized) return;
    unsafe { wasm_runtime_destroy_thread_env(); }
}

// ============================================================================
// Value packing / unpacking helpers
// ============================================================================

pub fn wasmValI32(v: i32): WasmValT {
    return WasmValT{
        kind: WASM_VALKIND_I32,
        paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
        of: WasmValPayload{ i64_val: @as(i64, @as(u32, @bitCast(v))) },
    };
}

pub fn wasmValI64(v: i64): WasmValT {
    return WasmValT{
        kind: WASM_VALKIND_I64,
        paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
        of: WasmValPayload{ i64_val: v },
    };
}

pub fn wasmValF32(v: f32): WasmValT {
    const bits: u32 = @bitCast(v);
    return WasmValT{
        kind: WASM_VALKIND_F32,
        paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
        of: WasmValPayload{ i64_val: @as(i64, bits) },
    };
}

pub fn wasmValF64(v: f64): WasmValT {
    const bits: i64 = @bitCast(v);
    return WasmValT{
        kind: WASM_VALKIND_F64,
        paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
        of: WasmValPayload{ i64_val: bits },
    };
}

pub fn wasmValRef(kind: u8, raw_ptr: usize): WasmValT {
    return WasmValT{
        kind: kind,
        paddings: [ 0, 0, 0, 0, 0, 0, 0 ],
        of: WasmValPayload{ i64_val: @as(i64, @bitCast(@as(u64, raw_ptr))) },
    };
}

pub fn wasmValAsI32(v: WasmValT): i32 {
    const bits: u32 = @truncate(@as(u64, @bitCast(v.of.i64_val)));
    return @bitCast(bits);
}

pub fn wasmValAsI64(v: WasmValT): i64 {
    return v.of.i64_val;
}

pub fn wasmValAsF32(v: WasmValT): f32 {
    const bits: u32 = @truncate(@as(u64, @bitCast(v.of.i64_val)));
    return @bitCast(bits);
}

pub fn wasmValAsF64(v: WasmValT): f64 {
    return @bitCast(v.of.i64_val);
}

// ============================================================================
// High-level Module / Instance wrappers
// ============================================================================

pub struct WasmModuleHandle {
    raw: (*WASMModuleCommon)?;
    // WAMR requires the bytecode buffer to remain alive until wasm_runtime_unload
    // (and wasm_runtime_load mutates this buffer in-place for fast-interpreter/string loading).
    bytecode: []u8;
    // Pristine copy of original bytecode preserved only when the module has v128 function imports
    // so wasmRewriteV128ImportModule can parse unmodified sections/LEB128 at instantiation time.
    orig_bytecode: []u8;

    fn isValid(): bool {
        return _.raw != null;
    }

    fn exportCount(): i32 {
        if (m := _.raw) {
            return unsafe { wasm_runtime_get_export_count(m) };
        }
        return 0;
    }

    fn importCount(): i32 {
        if (m := _.raw) {
            return unsafe { wasm_runtime_get_import_count(m) };
        }
        return 0;
    }

    fn unload(*_, alloc: std.mem.Allocator) {
        if (m := _.raw) {
            unsafe { wasm_runtime_unload(m); }
            _.raw = null;
        }
        if (_.bytecode.len > 0) {
            alloc.free(_.bytecode);
            _.bytecode = [];
        }
        if (_.orig_bytecode.len > 0) {
            alloc.free(_.orig_bytecode);
            _.orig_bytecode = [];
        }
    }
}

pub struct WasmInstanceHandle {
    raw: (*WASMModuleInstanceCommon)?;
    exec_env: (*WASMExecEnv)?;
    c_inst: (*WasmInstanceT)?;

    fn isValid(): bool {
        return _.raw != null && _.exec_env != null;
    }

    fn lookupFunction(name: [*:0]const u8): *!? {
        if (inst := _.raw) {
            return unsafe { wasm_runtime_lookup_function(inst, name) };
        }
        return null;
    }

    fn lookupMemory(name: [*:0]const u8): (*WASMMemoryInstance)? {
        if (inst := _.raw) {
            return unsafe { wasm_runtime_lookup_memory(inst, name) };
        }
        return null;
    }

    fn getException(): ([*:0]const u8)? {
        if (inst := _.raw) {
            return unsafe { wasm_runtime_get_exception(inst) };
        }
        return null;
    }

    fn clearException() {
        if (inst := _.raw) {
            unsafe { wasm_runtime_clear_exception(inst); }
        }
    }

    fn call(
        func_inst: *!?,
        num_results: u32,
        results: [*]WasmValT!,
        num_args: u32,
        args: [*]WasmValT!,
    ): bool {
        if (ee := _.exec_env) {
            if (func_inst == null) return false;
            const prev_ee = unsafe { wasm_runtime_get_exec_env_tls() };
            const switched = prev_ee != null && prev_ee != ee;
            if (switched) {
                unsafe { wasm_runtime_set_exec_env_tls(null); }
            }
            defer if (switched) {
                unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
            }
            return unsafe { wasm_runtime_call_wasm_a(ee, func_inst, num_results, results, num_args, args) };
        }
        return false;
    }

    fn callRaw(
        func_inst: *!?,
        argc_cells: u32,
        argv_cells: [*]u32!,
    ): bool {
        if (ee := _.exec_env) {
            if (func_inst == null) return false;
            const prev_ee = unsafe { wasm_runtime_get_exec_env_tls() };
            const switched = prev_ee != null && prev_ee != ee;
            if (switched) {
                unsafe { wasm_runtime_set_exec_env_tls(null); }
            }
            defer if (switched) {
                unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
            }
            return unsafe { wasm_runtime_call_wasm(ee, func_inst, argc_cells, argv_cells) };
        }
        return false;
    }

    fn destroy(*_) {
        if (ee := _.exec_env) {
            unsafe { wasm_runtime_destroy_exec_env(ee); }
            _.exec_env = null;
        }
        if (ci := _.c_inst) {
            unsafe { wasm_instance_delete(ci); }
            _.c_inst = null;
            _.raw = null;
        } else if (inst := _.raw) {
            unsafe { wasm_runtime_deinstantiate(inst); }
            _.raw = null;
        }
    }
}

pub fn wasmValidateBytes(bytes: []const u8): bool {
    if (bytes.len < 8) return false;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return false;
    if (!wasmRtEnsureInit()) return false;
    const alloc = std.heap.c_allocator;
    const copy = alloc.alloc(u8, bytes.len) catch return false;
    defer alloc.free(copy);
    @memcpy(copy, bytes);
    let err_buf: [128]u8 = @splat(0);
    const mod_opt = unsafe { wasm_runtime_load(copy.ptr, @as(u32, @intCast(copy.len)), @ptrCast(&err_buf[0]), 128) };
    if (mod := mod_opt) {
        unsafe { wasm_runtime_unload(mod); }
        return true;
    }
    return false;
}

fn wasmModuleHasV128Import(mod_raw: *WASMModuleCommon): bool {
    const imp_count = unsafe { wasm_runtime_get_import_count(mod_raw) };
    let vi: i32 = 0;
    while (vi < imp_count) : (vi += 1) {
        let v_imp = WasmImportT{ module_name: null, name: null, kind: 0, linked: false, type_ptr: null };
        unsafe { wasm_runtime_get_import_type(mod_raw, vi, &v_imp); }
        if (v_imp.kind == WASM_KIND_FUNC && v_imp.type_ptr != null) {
            const vft = unsafe { @as(*WASMFuncType, @ptrCast(v_imp.type_ptr.?)) };
            const vpc = unsafe { wasm_func_type_get_param_count(vft) };
            const vrc = unsafe { wasm_func_type_get_result_count(vft) };
            let vp: u32 = 0;
            while (vp < vpc) : (vp += 1) {
                if (unsafe { wasm_func_type_get_param_valkind(vft, vp) } == WASM_VALKIND_V128) return true;
            }
            let vr: u32 = 0;
            while (vr < vrc) : (vr += 1) {
                if (unsafe { wasm_func_type_get_result_valkind(vft, vr) } == WASM_VALKIND_V128) return true;
            }
        }
    }
    return false;
}

pub fn wasmLoadModule(alloc: std.mem.Allocator, bytes: []const u8, err_out: []u8): WasmModuleHandle {
    if (!wasmRtEnsureInit()) {
        const msg = "WAMR runtime initialization failed";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [] };
    }
    const owned = alloc.alloc(u8, bytes.len) catch {
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [] };
    };
    if (bytes.len > 0) @memcpy(owned, bytes);
    const err_len: u32 = @as(u32, @intCast(err_out.len));
    const mod_opt = unsafe { wasm_runtime_load(owned.ptr, @as(u32, @intCast(owned.len)), err_out.ptr, err_len) };
    if (mod_opt == null) {
        alloc.free(owned);
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [] };
    }
    let orig_copy: []u8 = [];
    if (bytes.len > 0) {
        const copy_opt = alloc.alloc(u8, bytes.len) catch null;
        if (c := copy_opt) {
            @memcpy(c, bytes);
            orig_copy = c;
        }
    }
    return WasmModuleHandle{ raw: mod_opt, bytecode: owned, orig_bytecode: orig_copy };
}

pub fn wasmInstantiateModule(mod: WasmModuleHandle, stack_size: u32, heap_size: u32, err_out: []u8): WasmInstanceHandle {
    const m = mod.raw;
    if (m == null) return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
    const err_len: u32 = @as(u32, @intCast(err_out.len));
    const prev_ee = unsafe { wasm_runtime_get_exec_env_tls() };
    if (prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(null); }
    }
    const inst_opt = unsafe { wasm_runtime_instantiate(m.?, stack_size, heap_size, err_out.ptr, err_len) };
    if (prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
    }
    if (inst := inst_opt) {
        const ee_opt = unsafe { wasm_runtime_create_exec_env(inst, stack_size) };
        if (ee_opt == null) {
            unsafe { wasm_runtime_deinstantiate(inst); }
            return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
        }
        return WasmInstanceHandle{ raw: inst, exec_env: ee_opt, c_inst: null };
    }
    return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
}

pub fn wasmInstantiateModuleWithImports(
    mod: WasmModuleHandle,
    imports: *const WasmExternVecT,
    stack_size: u32,
    heap_size: u32,
    err_out: []u8,
): WasmInstanceHandle {
    const store_opt = wasmRtStore();
    if (store_opt == null || mod.raw == null) {
        const msg = "WAMR store not initialized";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
    }
    const mod_raw: (*WASMModuleCommon)? = mod.raw;
    let trap: (*WasmTrapT)? = null;
    const prev_ee = unsafe { wasm_runtime_get_exec_env_tls() };
    if (prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(null); }
    }
    const ci_opt = unsafe { wasm_instance_new_with_args(store_opt.?, &mod_raw, imports, &trap, stack_size, heap_size) };
    if (prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
    }
    let copied_err: bool = false;
    if (t := trap) {
        let msg_vec = WasmByteVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
        unsafe { wasm_trap_message(t, &msg_vec); }
        const msg_len = if (msg_vec.num_elems > 0) msg_vec.num_elems else msg_vec.size;
        if (msg_vec.data != null && msg_len > 0 && err_out.len > 0) {
            const src = unsafe { @as([*]const u8!, @ptrCast(msg_vec.data.?)) };
            const n = @min(msg_len, err_out.len - 1);
            if (n > 0) {
                unsafe { @memcpy(err_out[0..n], src[0..n]); }
                err_out[n] = 0;
                copied_err = true;
            }
        }
        unsafe { wasm_byte_vec_delete(&msg_vec); }
        unsafe { wasm_trap_delete(t); }
    }
    if (ci := ci_opt) {
        const inst_opt = ci.inst_comm_rt;
        if (inst := inst_opt) {
            const ee_opt = unsafe { wasm_runtime_create_exec_env(inst, stack_size) };
            if (ee_opt == null) {
                unsafe { wasm_instance_delete(ci); }
                return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
            }
            return WasmInstanceHandle{ raw: inst, exec_env: ee_opt, c_inst: ci };
        }
        unsafe { wasm_instance_delete(ci); }
    }
    if (!copied_err) {
        const msg = "Failed to instantiate WebAssembly module with imports";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
    }
    return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
}

pub fn wasmCreateTrap(msg: []const u8): (*WasmTrapT)? {
    const store_opt = wasmRtStore();
    if (store_opt == null) return null;
    let bv = WasmByteVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    if (msg.len > 0) {
        unsafe { wasm_byte_vec_new(&bv, msg.len, msg.ptr); }
    } else {
        const fallback = "Wasm trap";
        unsafe { wasm_byte_vec_new(&bv, fallback.len, fallback.ptr); }
    }
    const t = unsafe { wasm_trap_new(store_opt.?, &bv) };
    unsafe { wasm_byte_vec_delete(&bv); }
    return t;
}

pub fn wasmReadGlobalValue(gi: WasmGlobalInstT): WasmValT {
    const ptr = gi.global_data;
    if (ptr == null) return wasmValI32(0);
    if (gi.kind == WASM_VALKIND_I32) {
        const p = unsafe { @as(*const i32, @ptrCast(ptr.?)) };
        return wasmValI32(p.*);
    } else if (gi.kind == WASM_VALKIND_I64) {
        const p = unsafe { @as(*const i64, @ptrCast(ptr.?)) };
        return wasmValI64(p.*);
    } else if (gi.kind == WASM_VALKIND_F32) {
        const p = unsafe { @as(*const f32, @ptrCast(ptr.?)) };
        return wasmValF32(p.*);
    } else if (gi.kind == WASM_VALKIND_F64) {
        const p = unsafe { @as(*const f64, @ptrCast(ptr.?)) };
        return wasmValF64(p.*);
    } else if (gi.kind == WASM_VALKIND_EXTERNREF || gi.kind == WASM_VALKIND_FUNCREF) {
        const p = unsafe { @as(*const usize, @ptrCast(ptr.?)) };
        return wasmValRef(gi.kind, p.*);
    }
    return wasmValI32(0);
}

pub fn wasmWriteGlobalValue(gi: WasmGlobalInstT, val: WasmValT): bool {
    if (!gi.is_mutable) return false;
    const ptr = gi.global_data;
    if (ptr == null) return false;
    if (gi.kind == WASM_VALKIND_I32) {
        let p = unsafe { @as(*i32, @ptrCast(ptr.?)) };
        p.* = wasmValAsI32(val);
        return true;
    } else if (gi.kind == WASM_VALKIND_I64) {
        let p = unsafe { @as(*i64, @ptrCast(ptr.?)) };
        p.* = wasmValAsI64(val);
        return true;
    } else if (gi.kind == WASM_VALKIND_F32) {
        let p = unsafe { @as(*f32, @ptrCast(ptr.?)) };
        p.* = wasmValAsF32(val);
        return true;
    } else if (gi.kind == WASM_VALKIND_F64) {
        let p = unsafe { @as(*f64, @ptrCast(ptr.?)) };
        p.* = wasmValAsF64(val);
        return true;
    } else if (gi.kind == WASM_VALKIND_EXTERNREF || gi.kind == WASM_VALKIND_FUNCREF) {
        let p = unsafe { @as(*usize, @ptrCast(ptr.?)) };
        p.* = @as(usize, @intCast(@as(u64, @bitCast(val.of.i64_val))));
        return true;
    }
    return false;
}

// ============================================================================
// Wasm Binary v128-Import Scalarization Rewriter
// ============================================================================
// WAMR's wasm-c-api native import bridge (argv_to_params / results_to_argv)
// does not support v128 parameters or return values. When a Wasm module imports
// a function whose signature contains v128 (0x7b), we rewrite the module's
// binary at instantiation time so each v128 import becomes a scalarized host
// import (v128 param -> (i64, i64), v128 result -> i64 lo + __cap_v128.get_hi)
// wrapped by an in-module Wasm shim function with the original v128 signature.

pub struct WasmUlebRes {
    val: u32;
    next: usize;
    ok: bool;
}

struct WasmBinFuncType {
    params: []const u8;
    results: []const u8;
}

struct WasmBinFuncImport {
    mod_name: []const u8;
    field_name: []const u8;
    type_idx: u32;
    is_v128: bool;
    flat_type_idx: u32;
    shim_func_idx: u32;
}

pub fn wasmReadUleb32(bytes: []const u8, start: usize): WasmUlebRes {
    let val: u32 = 0;
    let shift: u5 = 0;
    let pos = start;
    while (pos < bytes.len) {
        const b = bytes[pos];
        pos += 1;
        val |= @as(u32, b & 0x7f) << shift;
        if ((b & 0x80) == 0) {
            return WasmUlebRes{ val: val, next: pos, ok: true };
        }
        if (shift >= 28) {
            return WasmUlebRes{ val: 0, next: pos, ok: false };
        }
        shift += 7;
    }
    return WasmUlebRes{ val: 0, next: pos, ok: false };
}

fn wasmSkipSleb(bytes: []const u8, start: usize): usize? {
    let pos = start;
    let count: u32 = 0;
    while (pos < bytes.len && count < 10) {
        const b = bytes[pos];
        pos += 1;
        count += 1;
        if ((b & 0x80) == 0) return pos;
    }
    return null;
}

fn wasmWriteUleb32(alloc: std.mem.Allocator, out: *std.ArrayList(u8), value: u32): bool {
    let v = value;
    while (true) {
        let b: u8 = @as(u8, @truncate(v & 0x7f));
        v >>= 7;
        if (v != 0) b |= 0x80;
        out.append(alloc, b) catch return false;
        if (v == 0) return true;
    }
}

fn wasmAppendSection(alloc: std.mem.Allocator, out: *std.ArrayList(u8), sec_id: u8, payload: []const u8): bool {
    out.append(alloc, sec_id) catch return false;
    if (!wasmWriteUleb32(alloc, out, @as(u32, @intCast(payload.len)))) return false;
    out.appendSlice(alloc, payload) catch return false;
    return true;
}

fn wasmRewriteCodeBody(
    alloc: std.mem.Allocator,
    body: []const u8,
    imports: []const WasmBinFuncImport,
    extra_imports: u32,
    out_body: *std.ArrayList(u8),
): bool {
    const num_func_imports: u32 = @as(u32, @intCast(imports.len));
    // Copy locals header verbatim
    const lc_res = wasmReadUleb32(body, 0);
    if (!lc_res.ok) return false;
    let pos = lc_res.next;
    let li: u32 = 0;
    while (li < lc_res.val) : (li += 1) {
        const cnt_res = wasmReadUleb32(body, pos);
        if (!cnt_res.ok || cnt_res.next >= body.len) return false;
        pos = cnt_res.next + 1;
    }
    out_body.appendSlice(alloc, body[0..pos]) catch return false;

    while (pos < body.len) {
        const op_start = pos;
        const op = body[pos];
        pos += 1;
        if (op == 0x10) {
            // call func_idx
            const idx_res = wasmReadUleb32(body, pos);
            if (!idx_res.ok) return false;
            pos = idx_res.next;
            let new_idx = idx_res.val;
            if (idx_res.val < num_func_imports) {
                if (imports[idx_res.val].is_v128) {
                    new_idx = imports[idx_res.val].shim_func_idx;
                }
            } else {
                new_idx = idx_res.val + extra_imports;
            }
            out_body.append(alloc, 0x10) catch return false;
            if (!wasmWriteUleb32(alloc, out_body, new_idx)) return false;
            continue;
        } else if (op == 0x00 || op == 0x01 || op == 0x05 || op == 0x0b || op == 0x0f || op == 0x1a || op == 0x1b || (op >= 0x45 && op <= 0xc4)) {
            // 0-immediate opcodes
        } else if (op == 0x02 || op == 0x03 || op == 0x04) {
            const nxt = wasmSkipSleb(body, pos);
            if (nxt == null) return false;
            pos = nxt.?;
        } else if (op == 0x0c || op == 0x0d || (op >= 0x20 && op <= 0x24)) {
            const r = wasmReadUleb32(body, pos);
            if (!r.ok) return false;
            pos = r.next;
        } else if (op == 0x41 || op == 0x42) {
            const nxt = wasmSkipSleb(body, pos);
            if (nxt == null) return false;
            pos = nxt.?;
        } else if (op == 0x43) {
            if (pos + 4 > body.len) return false;
            pos += 4;
        } else if (op == 0x44) {
            if (pos + 8 > body.len) return false;
            pos += 8;
        } else if (op == 0xfd) {
            const sub_res = wasmReadUleb32(body, pos);
            if (!sub_res.ok) return false;
            pos = sub_res.next;
            const sub = sub_res.val;
            if (sub == 0x0c || sub == 0x0d) {
                if (pos + 16 > body.len) return false;
                pos += 16;
            } else if (sub >= 0x15 && sub <= 0x22) {
                if (pos + 1 > body.len) return false;
                pos += 1;
            } else if (sub <= 0x0b || (sub >= 0x54 && sub <= 0x5d)) {
                const r1 = wasmReadUleb32(body, pos);
                if (!r1.ok) return false;
                const r2 = wasmReadUleb32(body, r1.next);
                if (!r2.ok) return false;
                pos = r2.next;
                if (sub >= 0x54 && sub <= 0x5b) {
                    if (pos + 1 > body.len) return false;
                    pos += 1;
                }
            }
        } else {
            return false;
        }
        out_body.appendSlice(alloc, body[op_start..pos]) catch return false;
    }
    return true;
}

pub fn wasmRewriteV128ImportModule(alloc: std.mem.Allocator, bytes: []const u8): ([]u8)? {
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;

    let sec_type: []const u8 = [];
    let sec_import: []const u8 = [];
    let sec_func: []const u8 = [];
    let sec_export: []const u8 = [];
    let sec_code: []const u8 = [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return null;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return null;
        const payload = bytes[pos .. pos + slen];
        pos += slen;

        if (sid == 0) {
            // skip custom section
        } else if (sid == 1) {
            sec_type = payload;
        } else if (sid == 2) {
            sec_import = payload;
        } else if (sid == 3) {
            sec_func = payload;
        } else if (sid == 7) {
            sec_export = payload;
        } else if (sid == 10) {
            sec_code = payload;
        } else {
            // Contains Table/Memory/Global/Start/Elem/Data — bail out cleanly
            return null;
        }
    }

    if (sec_type.len == 0 || sec_import.len == 0) return null;

    // Parse Section 1 (Type)
    const tc_res = wasmReadUleb32(sec_type, 0);
    if (!tc_res.ok) return null;
    const orig_type_count = tc_res.val;
    let types = alloc.alloc(WasmBinFuncType, orig_type_count) catch return null;
    defer alloc.free(types);
    let tp = tc_res.next;
    let ti: u32 = 0;
    while (ti < orig_type_count) : (ti += 1) {
        if (tp >= sec_type.len || sec_type[tp] != 0x60) return null;
        tp += 1;
        const pc_res = wasmReadUleb32(sec_type, tp);
        if (!pc_res.ok) return null;
        const p_start = pc_res.next;
        const p_end = p_start + @as(usize, pc_res.val);
        if (p_end > sec_type.len) return null;
        const rc_res = wasmReadUleb32(sec_type, p_end);
        if (!rc_res.ok) return null;
        const r_start = rc_res.next;
        const r_end = r_start + @as(usize, rc_res.val);
        if (r_end > sec_type.len) return null;
        types[ti] = WasmBinFuncType{
            params: sec_type[p_start..p_end],
            results: sec_type[r_start..r_end],
        };
        tp = r_end;
    }

    // Parse Section 2 (Import)
    const ic_res = wasmReadUleb32(sec_import, 0);
    if (!ic_res.ok) return null;
    const num_func_imports = ic_res.val;
    let imports = alloc.alloc(WasmBinFuncImport, num_func_imports) catch return null;
    defer alloc.free(imports);
    let ip = ic_res.next;
    let ii: u32 = 0;
    let v128_import_count: u32 = 0;
    let need_get_hi: bool = false;
    while (ii < num_func_imports) : (ii += 1) {
        const ml_res = wasmReadUleb32(sec_import, ip);
        if (!ml_res.ok) return null;
        const m_start = ml_res.next;
        const m_end = m_start + @as(usize, ml_res.val);
        if (m_end > sec_import.len) return null;
        const fl_res = wasmReadUleb32(sec_import, m_end);
        if (!fl_res.ok) return null;
        const f_start = fl_res.next;
        const f_end = f_start + @as(usize, fl_res.val);
        if (f_end >= sec_import.len) return null;
        const kind = sec_import[f_end];
        if (kind != 0x00) return null; // Only function imports supported in this fast rewriter
        const tidx_res = wasmReadUleb32(sec_import, f_end + 1);
        if (!tidx_res.ok || tidx_res.val >= orig_type_count) return null;
        ip = tidx_res.next;

        const ft = types[tidx_res.val];
        let has_v: bool = false;
        for (pt of ft.params) {
            if (pt == 0x7b) has_v = true;
        }
        for (rt of ft.results) {
            if (rt == 0x7b) has_v = true;
        }
        if (has_v) {
            if (ft.results.len > 1) return null;
            if (ft.results.len == 1 && ft.results[0] == 0x7b) {
                need_get_hi = true;
            }
            v128_import_count += 1;
        }
        imports[ii] = WasmBinFuncImport{
            mod_name: sec_import[m_start..m_end],
            field_name: sec_import[f_start..f_end],
            type_idx: tidx_res.val,
            is_v128: has_v,
            flat_type_idx: 0,
            shim_func_idx: 0,
        };
    }

    if (v128_import_count == 0) return null;

    // Parse Section 3 (Function) count
    let orig_defined_count: u32 = 0;
    let func_body_pos: usize = 0;
    if (sec_func.len > 0) {
        const fc_res = wasmReadUleb32(sec_func, 0);
        if (!fc_res.ok) return null;
        orig_defined_count = fc_res.val;
        func_body_pos = fc_res.next;
    }

    const extra_imports: u32 = if (need_get_hi) 1 else 0;
    const get_hi_func_idx: u32 = num_func_imports;
    const new_defined_base: u32 = num_func_imports + extra_imports;

    // Assign new type indices and shim function indices
    let next_type_idx: u32 = orig_type_count;
    let next_shim_idx: u32 = new_defined_base + orig_defined_count;
    let ki: u32 = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (imports[ki].is_v128) {
            imports[ki].flat_type_idx = next_type_idx;
            next_type_idx += 1;
            imports[ki].shim_func_idx = next_shim_idx;
            next_shim_idx += 1;
        }
    }
    const get_hi_type_idx: u32 = next_type_idx;
    const total_types: u32 = next_type_idx + extra_imports;

    let out: std.ArrayList(u8) = .empty;
    let out_owned: bool = false;
    defer if (!out_owned) out.deinit(alloc);
    out.appendSlice(alloc, bytes[0..8]) catch return null;

    // 1. Emit Section 1 (Type)
    let p_type: std.ArrayList(u8) = .empty;
    defer p_type.deinit(alloc);
    if (!wasmWriteUleb32(alloc, &p_type, total_types)) return null;
    p_type.appendSlice(alloc, sec_type[tc_res.next..]) catch return null;
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (!imports[ki].is_v128) continue;
        const ft = types[imports[ki].type_idx];
        let flat_pc: u32 = 0;
        for (pt of ft.params) {
            flat_pc += if (pt == 0x7b) @as(u32, 2) else @as(u32, 1);
        }
        p_type.append(alloc, 0x60) catch return null;
        if (!wasmWriteUleb32(alloc, &p_type, flat_pc)) return null;
        for (pt of ft.params) {
            if (pt == 0x7b) {
                p_type.append(alloc, 0x7e) catch return null;
                p_type.append(alloc, 0x7e) catch return null;
            } else {
                p_type.append(alloc, pt) catch return null;
            }
        }
        if (ft.results.len == 0) {
            p_type.append(alloc, 0x00) catch return null;
        } else if (ft.results[0] == 0x7b) {
            p_type.append(alloc, 0x01) catch return null;
            p_type.append(alloc, 0x7e) catch return null;
        } else {
            p_type.append(alloc, 0x01) catch return null;
            p_type.append(alloc, ft.results[0]) catch return null;
        }
    }
    if (need_get_hi) {
        p_type.append(alloc, 0x60) catch return null;
        p_type.append(alloc, 0x00) catch return null;
        p_type.append(alloc, 0x01) catch return null;
        p_type.append(alloc, 0x7e) catch return null;
    }
    if (!wasmAppendSection(alloc, &out, 1, p_type.items)) return null;

    // 2. Emit Section 2 (Import)
    let p_imp: std.ArrayList(u8) = .empty;
    defer p_imp.deinit(alloc);
    if (!wasmWriteUleb32(alloc, &p_imp, num_func_imports + extra_imports)) return null;
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        const imp = imports[ki];
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(imp.mod_name.len)))) return null;
        p_imp.appendSlice(alloc, imp.mod_name) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(imp.field_name.len)))) return null;
        p_imp.appendSlice(alloc, imp.field_name) catch return null;
        p_imp.append(alloc, 0x00) catch return null;
        const tid = if (imp.is_v128) imp.flat_type_idx else imp.type_idx;
        if (!wasmWriteUleb32(alloc, &p_imp, tid)) return null;
    }
    if (need_get_hi) {
        const mname = "__cap_v128";
        const fname = "get_hi";
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(mname.len)))) return null;
        p_imp.appendSlice(alloc, mname) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(fname.len)))) return null;
        p_imp.appendSlice(alloc, fname) catch return null;
        p_imp.append(alloc, 0x00) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, get_hi_type_idx)) return null;
    }
    if (!wasmAppendSection(alloc, &out, 2, p_imp.items)) return null;

    // 3. Emit Section 3 (Function)
    let p_func: std.ArrayList(u8) = .empty;
    defer p_func.deinit(alloc);
    if (!wasmWriteUleb32(alloc, &p_func, orig_defined_count + v128_import_count)) return null;
    if (sec_func.len > func_body_pos) {
        p_func.appendSlice(alloc, sec_func[func_body_pos..]) catch return null;
    }
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (imports[ki].is_v128) {
            if (!wasmWriteUleb32(alloc, &p_func, imports[ki].type_idx)) return null;
        }
    }
    if (!wasmAppendSection(alloc, &out, 3, p_func.items)) return null;

    // 4. Emit Section 7 (Export)
    if (sec_export.len > 0) {
        let p_exp: std.ArrayList(u8) = .empty;
        defer p_exp.deinit(alloc);
        const ec_res = wasmReadUleb32(sec_export, 0);
        if (!ec_res.ok) return null;
        if (!wasmWriteUleb32(alloc, &p_exp, ec_res.val)) return null;
        let ep = ec_res.next;
        let ei: u32 = 0;
        while (ei < ec_res.val) : (ei += 1) {
            const nl_res = wasmReadUleb32(sec_export, ep);
            if (!nl_res.ok) return null;
            const n_start = nl_res.next;
            const n_end = n_start + @as(usize, nl_res.val);
            if (n_end >= sec_export.len) return null;
            const ekind = sec_export[n_end];
            const eidx_res = wasmReadUleb32(sec_export, n_end + 1);
            if (!eidx_res.ok) return null;
            ep = eidx_res.next;

            if (!wasmWriteUleb32(alloc, &p_exp, nl_res.val)) return null;
            p_exp.appendSlice(alloc, sec_export[n_start..n_end]) catch return null;
            p_exp.append(alloc, ekind) catch return null;
            let new_eidx = eidx_res.val;
            if (ekind == 0x00) {
                if (eidx_res.val >= num_func_imports) {
                    new_eidx = eidx_res.val + extra_imports;
                } else if (imports[eidx_res.val].is_v128) {
                    new_eidx = imports[eidx_res.val].shim_func_idx;
                }
            }
            if (!wasmWriteUleb32(alloc, &p_exp, new_eidx)) return null;
        }
        if (!wasmAppendSection(alloc, &out, 7, p_exp.items)) return null;
    }

    // 5. Emit Section 10 (Code)
    let p_code: std.ArrayList(u8) = .empty;
    defer p_code.deinit(alloc);
    if (!wasmWriteUleb32(alloc, &p_code, orig_defined_count + v128_import_count)) return null;
    if (sec_code.len > 0) {
        const cc_res = wasmReadUleb32(sec_code, 0);
        if (!cc_res.ok || cc_res.val != orig_defined_count) return null;
        let cp = cc_res.next;
        let ci: u32 = 0;
        while (ci < orig_defined_count) : (ci += 1) {
            const bsz_res = wasmReadUleb32(sec_code, cp);
            if (!bsz_res.ok) return null;
            const b_start = bsz_res.next;
            const b_end = b_start + @as(usize, bsz_res.val);
            if (b_end > sec_code.len) return null;
            cp = b_end;

            let rw_body: std.ArrayList(u8) = .empty;
            defer rw_body.deinit(alloc);
            if (!wasmRewriteCodeBody(alloc, sec_code[b_start..b_end], imports, extra_imports, &rw_body)) {
                return null;
            }
            if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(rw_body.items.len)))) return null;
            p_code.appendSlice(alloc, rw_body.items) catch return null;
        }
    }

    // Append shim function bodies for each v128 import
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (!imports[ki].is_v128) continue;
        const ft = types[imports[ki].type_idx];
        let shim: std.ArrayList(u8) = .empty;
        defer shim.deinit(alloc);
        shim.append(alloc, 0x00) catch return null; // 0 locals
        let pi: u32 = 0;
        while (pi < @as(u32, @intCast(ft.params.len))) : (pi += 1) {
            if (ft.params[pi] == 0x7b) {
                // local.get pi; i64x2.extract_lane 0
                shim.append(alloc, 0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
                shim.append(alloc, 0xfd) catch return null;
                shim.append(alloc, 0x1d) catch return null;
                shim.append(alloc, 0x00) catch return null;
                // local.get pi; i64x2.extract_lane 1
                shim.append(alloc, 0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
                shim.append(alloc, 0xfd) catch return null;
                shim.append(alloc, 0x1d) catch return null;
                shim.append(alloc, 0x01) catch return null;
            } else {
                shim.append(alloc, 0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
            }
        }
        // call ki (scalarized host import)
        shim.append(alloc, 0x10) catch return null;
        if (!wasmWriteUleb32(alloc, &shim, ki)) return null;
        if (ft.results.len == 1 && ft.results[0] == 0x7b) {
            // i64x2.splat; call get_hi_func_idx; i64x2.replace_lane 1
            shim.append(alloc, 0xfd) catch return null;
            shim.append(alloc, 0x12) catch return null;
            shim.append(alloc, 0x10) catch return null;
            if (!wasmWriteUleb32(alloc, &shim, get_hi_func_idx)) return null;
            shim.append(alloc, 0xfd) catch return null;
            shim.append(alloc, 0x1e) catch return null;
            shim.append(alloc, 0x01) catch return null;
        }
        shim.append(alloc, 0x0b) catch return null; // end

        if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(shim.items.len)))) return null;
        p_code.appendSlice(alloc, shim.items) catch return null;
    }
    if (!wasmAppendSection(alloc, &out, 10, p_code.items)) return null;

    const result = out.toOwnedSlice(alloc) catch return null;
    out_owned = true;
    return result;
}

pub fn wasmFindExportIndex(bytes: []const u8, export_name: []const u8, expected_kind: u8): u32? {
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;
    let pos: usize = 8;
    while (pos < bytes.len) {
        const sec_id = bytes[pos];
        pos += 1;
        const slen = wasmReadUleb32(bytes, pos);
        if (!slen.ok) return null;
        pos = slen.next;
        const sec_end = pos + @as(usize, slen.val);
        if (sec_end > bytes.len) return null;
        if (sec_id == 7) {
            const cnt = wasmReadUleb32(bytes, pos);
            if (!cnt.ok) return null;
            let p = cnt.next;
            let i: u32 = 0;
            while (i < cnt.val) : (i += 1) {
                const nlen = wasmReadUleb32(bytes, p);
                if (!nlen.ok) return null;
                p = nlen.next;
                const nend = p + @as(usize, nlen.val);
                if (nend + 1 > sec_end) return null;
                const name_s = bytes[p..nend];
                const kind = bytes[nend];
                const idx = wasmReadUleb32(bytes, nend + 1);
                if (!idx.ok) return null;
                p = idx.next;
                if (kind == expected_kind && std.mem.eql(u8, name_s, export_name)) {
                    return idx.val;
                }
            }
            return null;
        }
        pos = sec_end;
    }
    return null;
}

pub fn wasmFindExportFuncIndex(bytes: []const u8, export_name: []const u8): u32? {
    return wasmFindExportIndex(bytes, export_name, 0);
}
