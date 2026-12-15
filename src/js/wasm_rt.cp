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
    @opaque struct WasmFuncT {}
    @opaque struct WasmGlobalT {}
    @opaque struct WasmExternT {}
    @opaque struct WasmTrapT {}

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

    fn wasm_runtime_call_wasm_a(
        exec_env: *WASMExecEnv,
        function: *!?,
        num_results: u32,
        results: [*]WasmValT!,
        num_args: u32,
        args: [*]WasmValT!,
    ): bool;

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
pub const DEFAULT_WASM_HEAP_SIZE: u32 = 64 * 1024;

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
    bytecode: []u8;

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
            return unsafe { wasm_runtime_call_wasm_a(ee, func_inst, num_results, results, num_args, args) };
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

pub fn wasmLoadModule(alloc: std.mem.Allocator, bytes: []const u8, err_out: []u8): WasmModuleHandle {
    if (!wasmRtEnsureInit()) {
        const msg = "WAMR runtime initialization failed";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmModuleHandle{ raw: null, bytecode: [] };
    }
    const owned = alloc.alloc(u8, bytes.len) catch {
        return WasmModuleHandle{ raw: null, bytecode: [] };
    };
    if (bytes.len > 0) @memcpy(owned, bytes);
    const err_len: u32 = @as(u32, @intCast(err_out.len));
    const mod_opt = unsafe { wasm_runtime_load(owned.ptr, @as(u32, @intCast(owned.len)), err_out.ptr, err_len) };
    if (mod_opt == null) {
        alloc.free(owned);
        return WasmModuleHandle{ raw: null, bytecode: [] };
    }
    return WasmModuleHandle{ raw: mod_opt, bytecode: owned };
}

pub fn wasmInstantiateModule(mod: WasmModuleHandle, stack_size: u32, heap_size: u32, err_out: []u8): WasmInstanceHandle {
    const m = mod.raw;
    if (m == null) return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null };
    const err_len: u32 = @as(u32, @intCast(err_out.len));
    const inst_opt = unsafe { wasm_runtime_instantiate(m.?, stack_size, heap_size, err_out.ptr, err_len) };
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
    const ci_opt = unsafe { wasm_instance_new_with_args(store_opt.?, &mod_raw, imports, &trap, stack_size, heap_size) };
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
    }
    return false;
}
