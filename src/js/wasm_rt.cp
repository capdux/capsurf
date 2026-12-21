// src/js/wasm_rt.cp
// CapSurf WAMR (wasm-micro-runtime 2.4.3) Native C-FFI Binding & Minimal Runtime Wrapper
// Static library: vendor/wasm-micro-runtime/build-capsurf/libiwasm.a (-liwasm)
// Build flags: FAST_INTERP=1, SIMD=1, BULK_MEMORY=1, MULTI_MODULE=0, REF_TYPES=1,
//              AOT=0, JIT=0, LIBC_BUILTIN=0, LIBC_WASI=0

import { OwnedBytes, ManagedVec } from "cap:col";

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
pub const WASM_VALKIND_ANYREF: u8 = 130;
pub const WASM_VALKIND_I31REF: u8 = 131;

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
    fn wasm_instance_exports(inst: *const WasmInstanceT, out: *WasmExternVecT);
    fn wasm_extern_copy(src: *const WasmExternT): (*WasmExternT)?;
    fn wasm_extern_delete(external: *WasmExternT);
    fn wasm_trap_new(store: *WasmStoreT, msg: *const WasmByteVecT): (*WasmTrapT)?;
    fn wasm_trap_message(trap: *const WasmTrapT, out: *WasmByteVecT);
    fn wasm_trap_delete(trap: *WasmTrapT);

    fn wasm_externref_obj_new(exec_env: *WASMExecEnv, host_obj: *!?): *!?;
    fn wasm_externref_obj_get_value(externref_obj: *!?): *!?;
    fn wasm_externref_obj_to_internal_obj(externref_obj: *!?): *!?;
    fn wasm_obj_is_externref_obj(obj: *!?): bool;
    fn wasm_anyref_obj_new(exec_env: *WASMExecEnv, host_obj: *!?): *!?;
    fn wasm_anyref_obj_get_value(anyref_obj: *!?): *!?;
    fn wasm_obj_is_anyref_obj(obj: *!?): bool;
    fn wasm_obj_is_func_obj(obj: *!?): bool;
    fn wasm_obj_is_i31_obj(obj: *!?): bool;
    fn wasm_obj_is_array_obj(obj: *!?): bool;
    fn wasm_obj_is_struct_obj(obj: *!?): bool;
    fn wasm_obj_is_eq_obj(obj: *!?): bool;
    fn wasm_obj_is_internal_obj(obj: *!?): bool;
    fn wasm_obj_is_instance_of_type_idx(obj: *!?, type_idx: u32, module: *WASMModuleCommon): bool;
    fn wasm_runtime_get_module(module_inst: *WASMModuleInstanceCommon): (*WASMModuleCommon)?;
    fn wasm_i31_obj_new(i31_value: u32): usize;
    fn wasm_i31_obj_get_value(i31_obj: usize, sign_extend: bool): u32;

    fn os_thread_get_stack_boundary(): *!?;
    fn os_mprotect(addr: *!?, size: usize, prot: i32): i32;
    fn getpagesize(): i32;
    fn dlopen(filename: [*c]const u8, flags: c_int): *!?;
    fn dlsym(handle: *!, symbol: [*c]const u8): *!?;
}

// ============================================================================
// Classic WAMR (libiwasm.so) lazy dlopen fallback vtable
// Supports: MULTI_MEMORY, MEMORY64, EXCE_HANDLING, GC, REF_TYPES,
//           BULK_MEMORY, TAIL_CALL, EXTENDED_CONST_EXPR
// ============================================================================

const RTLD_NOW_LOCAL: c_int = 2; // RTLD_NOW (2) | RTLD_LOCAL (0)

type CFnRtLoad = *const fn (buf: [*c]u8, size: u32, error_buf: [*c]u8, error_buf_size: u32) callconv(.c) *!?;
type CFnRtUnload = *const fn (module: *WASMModuleCommon) callconv(.c) void;
type CFnRtInstantiate = *const fn (module: *WASMModuleCommon, stack_size: u32, heap_size: u32, error_buf: [*c]u8, error_buf_size: u32) callconv(.c) *!?;
type CFnRtDeinstantiate = *const fn (module_inst: *WASMModuleInstanceCommon) callconv(.c) void;
type CFnRtCreateExecEnv = *const fn (module_inst: *WASMModuleInstanceCommon, stack_size: u32) callconv(.c) *!?;
type CFnRtDestroyExecEnv = *const fn (exec_env: *WASMExecEnv) callconv(.c) void;
type CFnRtInitThreadEnv = *const fn () callconv(.c) bool;
type CFnRtDestroyThreadEnv = *const fn () callconv(.c) void;
type CFnRtGetImportCount = *const fn (module: *WASMModuleCommon) callconv(.c) i32;
type CFnRtGetImportType = *const fn (module: *WASMModuleCommon, import_index: i32, import_type: *WasmImportT) callconv(.c) void;
type CFnRtGetExportCount = *const fn (module: *WASMModuleCommon) callconv(.c) i32;
type CFnRtGetExportType = *const fn (module: *WASMModuleCommon, export_index: i32, export_type: *WasmExportT) callconv(.c) void;
type CFnFuncTypeGetCount = *const fn (func_type: *WASMFuncType) callconv(.c) u32;
type CFnFuncTypeGetValkind = *const fn (func_type: *WASMFuncType, idx: u32) callconv(.c) u8;
type CFnGlobalTypeGetValkind = *const fn (gt: *WASMGlobalType) callconv(.c) u8;
type CFnGlobalTypeGetMutable = *const fn (gt: *WASMGlobalType) callconv(.c) bool;
type CFnMemTypeGetBool = *const fn (mt: *WASMMemory) callconv(.c) bool;
type CFnMemTypeGetU32 = *const fn (mt: *WASMMemory) callconv(.c) u32;
type CFnTableTypeGetU32 = *const fn (tt: *WASMTableType) callconv(.c) u32;
type CFnMemGetU64 = *const fn (mi: *WASMMemoryInstance) callconv(.c) u64;
type CFnMemGetBool = *const fn (mi: *WASMMemoryInstance) callconv(.c) bool;
type CFnMemGetBase = *const fn (mi: *WASMMemoryInstance) callconv(.c) *!?;
type CFnMemEnlarge = *const fn (mi: *WASMMemoryInstance, inc: u64) callconv(.c) bool;
type CFnRtGetExportGlobalInst = *const fn (module_inst: *WASMModuleInstanceCommon, name: [*c]const u8, gi: *WasmGlobalInstT) callconv(.c) bool;
type CFnRtGetExportTableInst = *const fn (module_inst: *WASMModuleInstanceCommon, name: [*c]const u8, ti: *WasmTableInstT) callconv(.c) bool;
type CFnRtLookupFunction = *const fn (module_inst: *WASMModuleInstanceCommon, name: [*c]const u8) callconv(.c) *!?;
type CFnRtLookupMemory = *const fn (module_inst: *WASMModuleInstanceCommon, name: [*c]const u8) callconv(.c) *!?;
type CFnRtGetException = *const fn (module_inst: *WASMModuleInstanceCommon) callconv(.c) ([*:0]const u8)?;
type CFnRtClearException = *const fn (module_inst: *WASMModuleInstanceCommon) callconv(.c) void;
type CFnRtCallWasm = *const fn (exec_env: *WASMExecEnv, function: *!?, argc: u32, argv: [*c]u32) callconv(.c) bool;
type CFnRtCallWasmA = *const fn (exec_env: *WASMExecEnv, function: *!?, num_results: u32, results: [*c]WasmValT, num_args: u32, args: [*c]WasmValT) callconv(.c) bool;
type CFnEngineNew = *const fn () callconv(.c) *!?;
type CFnEngineDelete = *const fn (engine: *WasmEngineT) callconv(.c) void;
type CFnStoreNew = *const fn (engine: *WasmEngineT) callconv(.c) *!?;
type CFnStoreDelete = *const fn (store: *WasmStoreT) callconv(.c) void;
type CFnValtypeNew = *const fn (kind: u8) callconv(.c) *!?;
type CFnValtypeDelete = *const fn (vt: *WasmValtypeT) callconv(.c) void;
type CFnValtypeVecNewUninit = *const fn (out: *WasmValtypeVecT, size: usize) callconv(.c) void;
type CFnValtypeVecDelete = *const fn (vec: *WasmValtypeVecT) callconv(.c) void;
type CFnFunctypeNew = *const fn (params: *WasmValtypeVecT, results: *WasmValtypeVecT) callconv(.c) *!?;
type CFnFunctypeDelete = *const fn (ft: *WasmFunctypeT) callconv(.c) void;
type CFnGlobaltypeNew = *const fn (vt: *WasmValtypeT, mutability: u8) callconv(.c) *!?;
type CFnGlobaltypeDelete = *const fn (gt: *WasmGlobaltypeT) callconv(.c) void;
type CFnGlobalNew = *const fn (store: *WasmStoreT, gt: *const WasmGlobaltypeT, init: *const WasmValT) callconv(.c) *!?;
type CFnGlobalAsExtern = *const fn (g: *WasmGlobalT) callconv(.c) *!?;
type CFnGlobalCopy = *const fn (src: *const WasmGlobalT) callconv(.c) *!?;
type CFnGlobalDelete = *const fn (g: *WasmGlobalT) callconv(.c) void;
type CFnMemorytypeNew = *const fn (limits: *const WasmLimitsT) callconv(.c) *!?;
type CFnMemorytypeDelete = *const fn (mt: *WasmMemorytypeT) callconv(.c) void;
type CFnMemoryNew = *const fn (store: *WasmStoreT, mt: *const WasmMemorytypeT) callconv(.c) *!?;
type CFnMemoryAsExtern = *const fn (m: *WasmMemoryT) callconv(.c) *!?;
type CFnTabletypeNew = *const fn (vt: *WasmValtypeT, limits: *const WasmLimitsT) callconv(.c) *!?;
type CFnTabletypeDelete = *const fn (tt: *WasmTabletypeT) callconv(.c) void;
type CFnTableNew = *const fn (store: *WasmStoreT, tt: *const WasmTabletypeT, init: *!?) callconv(.c) *!?;
type CFnTableAsExtern = *const fn (t: *WasmTableT) callconv(.c) *!?;
type CFnFuncNewWithEnv = *const fn (store: *WasmStoreT, ft: *const WasmFunctypeT, callback: *!?, env: *!?, finalizer: *!?) callconv(.c) *!?;
type CFnFuncAsExtern = *const fn (func: *WasmFuncT) callconv(.c) *!?;
type CFnExternNewEmpty = *const fn (store: *WasmStoreT, kind: u8) callconv(.c) *!?;
type CFnExternCopy = *const fn (src: *const WasmExternT) callconv(.c) *!?;
type CFnExternDelete = *const fn (external: *WasmExternT) callconv(.c) void;
type CFnExternVecNewUninit = *const fn (out: *WasmExternVecT, size: usize) callconv(.c) void;
type CFnExternVecDelete = *const fn (vec: *WasmExternVecT) callconv(.c) void;
type CFnInstanceExports = *const fn (inst: *const WasmInstanceT, out: *WasmExternVecT) callconv(.c) void;
type CFnInstanceNewWithArgs = *const fn (store: *WasmStoreT, module: *!?, imports: *const WasmExternVecT, trap: *!?, stack_size: u32, heap_size: u32) callconv(.c) *!?;
type CFnInstanceDelete = *const fn (inst: *WasmInstanceT) callconv(.c) void;
type CFnByteVecNew = *const fn (out: *WasmByteVecT, size: usize, data: [*c]const u8) callconv(.c) void;
type CFnByteVecDelete = *const fn (vec: *WasmByteVecT) callconv(.c) void;
type CFnTrapNew = *const fn (store: *WasmStoreT, msg: *const WasmByteVecT) callconv(.c) *!?;
type CFnTrapMessage = *const fn (trap: *const WasmTrapT, out: *WasmByteVecT) callconv(.c) void;
type CFnTrapDelete = *const fn (trap: *WasmTrapT) callconv(.c) void;
type CFnExternrefObjNew = *const fn (exec_env: *WASMExecEnv, host_obj: *!?) callconv(.c) *!?;
type CFnExternrefObjGetValue = *const fn (externref_obj: *!?) callconv(.c) *!?;
type CFnObjPred = *const fn (obj: *!?) callconv(.c) bool;
type CFnObjIsInstanceOfTypeIdx = *const fn (obj: *!?, type_idx: u32, module: *WASMModuleCommon) callconv(.c) bool;
type CFnRtGetModule = *const fn (module_inst: *WASMModuleInstanceCommon) callconv(.c) (*WASMModuleCommon)?;
type CFnI31ObjNew = *const fn (i31_value: u32) callconv(.c) usize;
type CFnI31ObjGetValue = *const fn (i31_obj: usize, sign_extend: bool) callconv(.c) u32;

type CFnRtLoadOpt = CFnRtLoad?;
type CFnRtUnloadOpt = CFnRtUnload?;
type CFnRtInstantiateOpt = CFnRtInstantiate?;
type CFnRtDeinstantiateOpt = CFnRtDeinstantiate?;
type CFnRtCreateExecEnvOpt = CFnRtCreateExecEnv?;
type CFnRtDestroyExecEnvOpt = CFnRtDestroyExecEnv?;
type CFnRtInitThreadEnvOpt = CFnRtInitThreadEnv?;
type CFnRtDestroyThreadEnvOpt = CFnRtDestroyThreadEnv?;
type CFnRtGetImportCountOpt = CFnRtGetImportCount?;
type CFnRtGetImportTypeOpt = CFnRtGetImportType?;
type CFnRtGetExportCountOpt = CFnRtGetExportCount?;
type CFnRtGetExportTypeOpt = CFnRtGetExportType?;
type CFnFuncTypeGetCountOpt = CFnFuncTypeGetCount?;
type CFnFuncTypeGetValkindOpt = CFnFuncTypeGetValkind?;
type CFnGlobalTypeGetValkindOpt = CFnGlobalTypeGetValkind?;
type CFnGlobalTypeGetMutableOpt = CFnGlobalTypeGetMutable?;
type CFnMemTypeGetBoolOpt = CFnMemTypeGetBool?;
type CFnMemTypeGetU32Opt = CFnMemTypeGetU32?;
type CFnTableTypeGetU32Opt = CFnTableTypeGetU32?;
type CFnMemGetU64Opt = CFnMemGetU64?;
type CFnMemGetBoolOpt = CFnMemGetBool?;
type CFnMemGetBaseOpt = CFnMemGetBase?;
type CFnMemEnlargeOpt = CFnMemEnlarge?;
type CFnRtGetExportGlobalInstOpt = CFnRtGetExportGlobalInst?;
type CFnRtGetExportTableInstOpt = CFnRtGetExportTableInst?;
type CFnRtLookupFunctionOpt = CFnRtLookupFunction?;
type CFnRtLookupMemoryOpt = CFnRtLookupMemory?;
type CFnRtGetExceptionOpt = CFnRtGetException?;
type CFnRtClearExceptionOpt = CFnRtClearException?;
type CFnRtCallWasmOpt = CFnRtCallWasm?;
type CFnRtCallWasmAOpt = CFnRtCallWasmA?;
type CFnEngineNewOpt = CFnEngineNew?;
type CFnEngineDeleteOpt = CFnEngineDelete?;
type CFnStoreNewOpt = CFnStoreNew?;
type CFnStoreDeleteOpt = CFnStoreDelete?;
type CFnValtypeNewOpt = CFnValtypeNew?;
type CFnValtypeDeleteOpt = CFnValtypeDelete?;
type CFnValtypeVecNewUninitOpt = CFnValtypeVecNewUninit?;
type CFnValtypeVecDeleteOpt = CFnValtypeVecDelete?;
type CFnFunctypeNewOpt = CFnFunctypeNew?;
type CFnFunctypeDeleteOpt = CFnFunctypeDelete?;
type CFnGlobaltypeNewOpt = CFnGlobaltypeNew?;
type CFnGlobaltypeDeleteOpt = CFnGlobaltypeDelete?;
type CFnGlobalNewOpt = CFnGlobalNew?;
type CFnGlobalAsExternOpt = CFnGlobalAsExtern?;
type CFnGlobalCopyOpt = CFnGlobalCopy?;
type CFnGlobalDeleteOpt = CFnGlobalDelete?;
type CFnMemorytypeNewOpt = CFnMemorytypeNew?;
type CFnMemorytypeDeleteOpt = CFnMemorytypeDelete?;
type CFnMemoryNewOpt = CFnMemoryNew?;
type CFnMemoryAsExternOpt = CFnMemoryAsExtern?;
type CFnTabletypeNewOpt = CFnTabletypeNew?;
type CFnTabletypeDeleteOpt = CFnTabletypeDelete?;
type CFnTableNewOpt = CFnTableNew?;
type CFnTableAsExternOpt = CFnTableAsExtern?;
type CFnFuncNewWithEnvOpt = CFnFuncNewWithEnv?;
type CFnFuncAsExternOpt = CFnFuncAsExtern?;
type CFnExternNewEmptyOpt = CFnExternNewEmpty?;
type CFnExternCopyOpt = CFnExternCopy?;
type CFnExternDeleteOpt = CFnExternDelete?;
type CFnExternVecNewUninitOpt = CFnExternVecNewUninit?;
type CFnExternVecDeleteOpt = CFnExternVecDelete?;
type CFnInstanceExportsOpt = CFnInstanceExports?;
type CFnInstanceNewWithArgsOpt = CFnInstanceNewWithArgs?;
type CFnInstanceDeleteOpt = CFnInstanceDelete?;
type CFnByteVecNewOpt = CFnByteVecNew?;
type CFnByteVecDeleteOpt = CFnByteVecDelete?;
type CFnTrapNewOpt = CFnTrapNew?;
type CFnTrapMessageOpt = CFnTrapMessage?;
type CFnTrapDeleteOpt = CFnTrapDelete?;
type CFnExternrefObjNewOpt = CFnExternrefObjNew?;
type CFnExternrefObjGetValueOpt = CFnExternrefObjGetValue?;
type CFnObjPredOpt = CFnObjPred?;
type CFnObjIsInstanceOfTypeIdxOpt = CFnObjIsInstanceOfTypeIdx?;
type CFnRtGetModuleOpt = CFnRtGetModule?;
type CFnI31ObjNewOpt = CFnI31ObjNew?;
type CFnI31ObjGetValueOpt = CFnI31ObjGetValue?;

struct ClassicWasmVTable {
    lib_handle: *!? = null;
    loaded: bool = false;
    load_failed: bool = false;

    runtime_load: CFnRtLoadOpt = null;
    runtime_unload: CFnRtUnloadOpt = null;
    runtime_instantiate: CFnRtInstantiateOpt = null;
    runtime_deinstantiate: CFnRtDeinstantiateOpt = null;
    runtime_create_exec_env: CFnRtCreateExecEnvOpt = null;
    runtime_destroy_exec_env: CFnRtDestroyExecEnvOpt = null;
    runtime_init_thread_env: CFnRtInitThreadEnvOpt = null;
    runtime_destroy_thread_env: CFnRtDestroyThreadEnvOpt = null;
    runtime_get_import_count: CFnRtGetImportCountOpt = null;
    runtime_get_import_type: CFnRtGetImportTypeOpt = null;
    runtime_get_export_count: CFnRtGetExportCountOpt = null;
    runtime_get_export_type: CFnRtGetExportTypeOpt = null;
    func_type_get_param_count: CFnFuncTypeGetCountOpt = null;
    func_type_get_param_valkind: CFnFuncTypeGetValkindOpt = null;
    func_type_get_result_count: CFnFuncTypeGetCountOpt = null;
    func_type_get_result_valkind: CFnFuncTypeGetValkindOpt = null;
    global_type_get_valkind: CFnGlobalTypeGetValkindOpt = null;
    global_type_get_mutable: CFnGlobalTypeGetMutableOpt = null;
    memory_type_get_shared: CFnMemTypeGetBoolOpt = null;
    memory_type_get_init_page_count: CFnMemTypeGetU32Opt = null;
    memory_type_get_max_page_count: CFnMemTypeGetU32Opt = null;
    table_type_get_init_size: CFnTableTypeGetU32Opt = null;
    table_type_get_max_size: CFnTableTypeGetU32Opt = null;
    memory_get_cur_page_count: CFnMemGetU64Opt = null;
    memory_get_max_page_count: CFnMemGetU64Opt = null;
    memory_get_bytes_per_page: CFnMemGetU64Opt = null;
    memory_get_shared: CFnMemGetBoolOpt = null;
    memory_get_base_address: CFnMemGetBaseOpt = null;
    memory_enlarge: CFnMemEnlargeOpt = null;
    runtime_get_export_global_inst: CFnRtGetExportGlobalInstOpt = null;
    runtime_get_export_table_inst: CFnRtGetExportTableInstOpt = null;
    runtime_lookup_function: CFnRtLookupFunctionOpt = null;
    runtime_lookup_memory: CFnRtLookupMemoryOpt = null;
    runtime_get_exception: CFnRtGetExceptionOpt = null;
    runtime_clear_exception: CFnRtClearExceptionOpt = null;
    runtime_call_wasm: CFnRtCallWasmOpt = null;
    runtime_call_wasm_a: CFnRtCallWasmAOpt = null;
    engine_new: CFnEngineNewOpt = null;
    engine_delete: CFnEngineDeleteOpt = null;
    store_new: CFnStoreNewOpt = null;
    store_delete: CFnStoreDeleteOpt = null;
    valtype_new: CFnValtypeNewOpt = null;
    valtype_delete: CFnValtypeDeleteOpt = null;
    valtype_vec_new_uninitialized: CFnValtypeVecNewUninitOpt = null;
    valtype_vec_delete: CFnValtypeVecDeleteOpt = null;
    functype_new: CFnFunctypeNewOpt = null;
    functype_delete: CFnFunctypeDeleteOpt = null;
    globaltype_new: CFnGlobaltypeNewOpt = null;
    globaltype_delete: CFnGlobaltypeDeleteOpt = null;
    global_new: CFnGlobalNewOpt = null;
    global_as_extern: CFnGlobalAsExternOpt = null;
    global_copy: CFnGlobalCopyOpt = null;
    global_delete: CFnGlobalDeleteOpt = null;
    memorytype_new: CFnMemorytypeNewOpt = null;
    memorytype_delete: CFnMemorytypeDeleteOpt = null;
    memory_new: CFnMemoryNewOpt = null;
    memory_as_extern: CFnMemoryAsExternOpt = null;
    tabletype_new: CFnTabletypeNewOpt = null;
    tabletype_delete: CFnTabletypeDeleteOpt = null;
    table_new: CFnTableNewOpt = null;
    table_as_extern: CFnTableAsExternOpt = null;
    func_new_with_env: CFnFuncNewWithEnvOpt = null;
    func_as_extern: CFnFuncAsExternOpt = null;
    extern_new_empty: CFnExternNewEmptyOpt = null;
    extern_copy: CFnExternCopyOpt = null;
    extern_delete: CFnExternDeleteOpt = null;
    extern_vec_new_uninitialized: CFnExternVecNewUninitOpt = null;
    extern_vec_delete: CFnExternVecDeleteOpt = null;
    instance_exports: CFnInstanceExportsOpt = null;
    instance_new_with_args: CFnInstanceNewWithArgsOpt = null;
    instance_delete: CFnInstanceDeleteOpt = null;
    byte_vec_new: CFnByteVecNewOpt = null;
    byte_vec_delete: CFnByteVecDeleteOpt = null;
    trap_new: CFnTrapNewOpt = null;
    trap_message: CFnTrapMessageOpt = null;
    trap_delete: CFnTrapDeleteOpt = null;
    externref_obj_new: CFnExternrefObjNewOpt = null;
    externref_obj_get_value: CFnExternrefObjGetValueOpt = null;
    externref_obj_to_internal_obj: CFnExternrefObjGetValueOpt = null;
    obj_is_externref_obj: CFnObjPredOpt = null;
    anyref_obj_new: CFnExternrefObjNewOpt = null;
    anyref_obj_get_value: CFnExternrefObjGetValueOpt = null;
    obj_is_anyref_obj: CFnObjPredOpt = null;
    obj_is_func_obj: CFnObjPredOpt = null;
    obj_is_i31_obj: CFnObjPredOpt = null;
    obj_is_array_obj: CFnObjPredOpt = null;
    obj_is_struct_obj: CFnObjPredOpt = null;
    obj_is_eq_obj: CFnObjPredOpt = null;
    obj_is_internal_obj: CFnObjPredOpt = null;
    obj_is_instance_of_type_idx: CFnObjIsInstanceOfTypeIdxOpt = null;
    runtime_get_module: CFnRtGetModuleOpt = null;
    i31_obj_new: CFnI31ObjNewOpt = null;
    i31_obj_get_value: CFnI31ObjGetValueOpt = null;
}

let g_classic_vt: ClassicWasmVTable = ClassicWasmVTable{};
let g_classic_inited: bool = false;
let g_classic_engine: (*WasmEngineT)? = null;
let g_classic_store: (*WasmStoreT)? = null;

fn classicSym(handle: *!, name: [*:0]const u8): *!? {
    return unsafe { dlsym(handle, name) };
}

fn classicLoadVTable(): bool {
    if (g_classic_vt.loaded) return true;
    if (g_classic_vt.load_failed) return false;

    let h = unsafe { dlopen("vendor/wasm-micro-runtime/build-capsurf-classic/libiwasm.so", RTLD_NOW_LOCAL) };
    if (h == null) {
        h = unsafe { dlopen("/data/dev/capsurf/vendor/wasm-micro-runtime/build-capsurf-classic/libiwasm.so", RTLD_NOW_LOCAL) };
    }
    if (h == null) {
        g_classic_vt.load_failed = true;
        return false;
    }
    const handle = h.?;
    const s_load = classicSym(handle, "wasm_runtime_load");
    const s_unload = classicSym(handle, "wasm_runtime_unload");
    const s_inst = classicSym(handle, "wasm_runtime_instantiate");
    const s_deinst = classicSym(handle, "wasm_runtime_deinstantiate");
    const s_create_ee = classicSym(handle, "wasm_runtime_create_exec_env");
    const s_destroy_ee = classicSym(handle, "wasm_runtime_destroy_exec_env");
    const s_init_th = classicSym(handle, "wasm_runtime_init_thread_env");
    const s_destroy_th = classicSym(handle, "wasm_runtime_destroy_thread_env");
    const s_imp_cnt = classicSym(handle, "wasm_runtime_get_import_count");
    const s_imp_type = classicSym(handle, "wasm_runtime_get_import_type");
    const s_exp_cnt = classicSym(handle, "wasm_runtime_get_export_count");
    const s_exp_type = classicSym(handle, "wasm_runtime_get_export_type");
    const s_ft_pc = classicSym(handle, "wasm_func_type_get_param_count");
    const s_ft_pk = classicSym(handle, "wasm_func_type_get_param_valkind");
    const s_ft_rc = classicSym(handle, "wasm_func_type_get_result_count");
    const s_ft_rk = classicSym(handle, "wasm_func_type_get_result_valkind");
    const s_lookup_fn = classicSym(handle, "wasm_runtime_lookup_function");
    const s_lookup_mem = classicSym(handle, "wasm_runtime_lookup_memory");
    const s_get_exc = classicSym(handle, "wasm_runtime_get_exception");
    const s_clr_exc = classicSym(handle, "wasm_runtime_clear_exception");
    const s_call = classicSym(handle, "wasm_runtime_call_wasm");
    const s_call_a = classicSym(handle, "wasm_runtime_call_wasm_a");
    const s_eng_new = classicSym(handle, "wasm_engine_new");
    const s_eng_del = classicSym(handle, "wasm_engine_delete");
    const s_st_new = classicSym(handle, "wasm_store_new");
    const s_st_del = classicSym(handle, "wasm_store_delete");
    const s_inst_new = classicSym(handle, "wasm_instance_new_with_args");
    const s_inst_del = classicSym(handle, "wasm_instance_delete");
    const s_bv_new = classicSym(handle, "wasm_byte_vec_new");
    const s_bv_del = classicSym(handle, "wasm_byte_vec_delete");
    const s_trap_new = classicSym(handle, "wasm_trap_new");
    const s_trap_msg = classicSym(handle, "wasm_trap_message");
    const s_trap_del = classicSym(handle, "wasm_trap_delete");

    if (s_load == null || s_unload == null || s_inst == null || s_deinst == null ||
        s_create_ee == null || s_destroy_ee == null || s_call == null || s_call_a == null ||
        s_eng_new == null || s_eng_del == null || s_st_new == null || s_st_del == null)
    {
        g_classic_vt.load_failed = true;
        return false;
    }

    g_classic_vt.lib_handle = h;
    g_classic_vt.runtime_load = unsafe { @as(CFnRtLoad, @ptrCast(@alignCast(s_load.?))) };
    g_classic_vt.runtime_unload = unsafe { @as(CFnRtUnload, @ptrCast(@alignCast(s_unload.?))) };
    g_classic_vt.runtime_instantiate = unsafe { @as(CFnRtInstantiate, @ptrCast(@alignCast(s_inst.?))) };
    g_classic_vt.runtime_deinstantiate = unsafe { @as(CFnRtDeinstantiate, @ptrCast(@alignCast(s_deinst.?))) };
    g_classic_vt.runtime_create_exec_env = unsafe { @as(CFnRtCreateExecEnv, @ptrCast(@alignCast(s_create_ee.?))) };
    g_classic_vt.runtime_destroy_exec_env = unsafe { @as(CFnRtDestroyExecEnv, @ptrCast(@alignCast(s_destroy_ee.?))) };
    if (p := s_init_th) g_classic_vt.runtime_init_thread_env = unsafe { @as(CFnRtInitThreadEnv, @ptrCast(@alignCast(p))) };
    if (p := s_destroy_th) g_classic_vt.runtime_destroy_thread_env = unsafe { @as(CFnRtDestroyThreadEnv, @ptrCast(@alignCast(p))) };
    if (p := s_imp_cnt) g_classic_vt.runtime_get_import_count = unsafe { @as(CFnRtGetImportCount, @ptrCast(@alignCast(p))) };
    if (p := s_imp_type) g_classic_vt.runtime_get_import_type = unsafe { @as(CFnRtGetImportType, @ptrCast(@alignCast(p))) };
    if (p := s_exp_cnt) g_classic_vt.runtime_get_export_count = unsafe { @as(CFnRtGetExportCount, @ptrCast(@alignCast(p))) };
    if (p := s_exp_type) g_classic_vt.runtime_get_export_type = unsafe { @as(CFnRtGetExportType, @ptrCast(@alignCast(p))) };
    if (p := s_ft_pc) g_classic_vt.func_type_get_param_count = unsafe { @as(CFnFuncTypeGetCount, @ptrCast(@alignCast(p))) };
    if (p := s_ft_pk) g_classic_vt.func_type_get_param_valkind = unsafe { @as(CFnFuncTypeGetValkind, @ptrCast(@alignCast(p))) };
    if (p := s_ft_rc) g_classic_vt.func_type_get_result_count = unsafe { @as(CFnFuncTypeGetCount, @ptrCast(@alignCast(p))) };
    if (p := s_ft_rk) g_classic_vt.func_type_get_result_valkind = unsafe { @as(CFnFuncTypeGetValkind, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_type_get_valkind")) g_classic_vt.global_type_get_valkind = unsafe { @as(CFnGlobalTypeGetValkind, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_type_get_mutable")) g_classic_vt.global_type_get_mutable = unsafe { @as(CFnGlobalTypeGetMutable, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_type_get_shared")) g_classic_vt.memory_type_get_shared = unsafe { @as(CFnMemTypeGetBool, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_type_get_init_page_count")) g_classic_vt.memory_type_get_init_page_count = unsafe { @as(CFnMemTypeGetU32, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_type_get_max_page_count")) g_classic_vt.memory_type_get_max_page_count = unsafe { @as(CFnMemTypeGetU32, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_table_type_get_init_size")) g_classic_vt.table_type_get_init_size = unsafe { @as(CFnTableTypeGetU32, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_table_type_get_max_size")) g_classic_vt.table_type_get_max_size = unsafe { @as(CFnTableTypeGetU32, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_get_cur_page_count")) g_classic_vt.memory_get_cur_page_count = unsafe { @as(CFnMemGetU64, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_get_max_page_count")) g_classic_vt.memory_get_max_page_count = unsafe { @as(CFnMemGetU64, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_get_bytes_per_page")) g_classic_vt.memory_get_bytes_per_page = unsafe { @as(CFnMemGetU64, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_get_shared")) g_classic_vt.memory_get_shared = unsafe { @as(CFnMemGetBool, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_get_base_address")) g_classic_vt.memory_get_base_address = unsafe { @as(CFnMemGetBase, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_enlarge")) g_classic_vt.memory_enlarge = unsafe { @as(CFnMemEnlarge, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_runtime_get_export_global_inst")) g_classic_vt.runtime_get_export_global_inst = unsafe { @as(CFnRtGetExportGlobalInst, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_runtime_get_export_table_inst")) g_classic_vt.runtime_get_export_table_inst = unsafe { @as(CFnRtGetExportTableInst, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_valtype_new")) g_classic_vt.valtype_new = unsafe { @as(CFnValtypeNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_valtype_delete")) g_classic_vt.valtype_delete = unsafe { @as(CFnValtypeDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_valtype_vec_new_uninitialized")) g_classic_vt.valtype_vec_new_uninitialized = unsafe { @as(CFnValtypeVecNewUninit, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_valtype_vec_delete")) g_classic_vt.valtype_vec_delete = unsafe { @as(CFnValtypeVecDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_functype_new")) g_classic_vt.functype_new = unsafe { @as(CFnFunctypeNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_functype_delete")) g_classic_vt.functype_delete = unsafe { @as(CFnFunctypeDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_globaltype_new")) g_classic_vt.globaltype_new = unsafe { @as(CFnGlobaltypeNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_globaltype_delete")) g_classic_vt.globaltype_delete = unsafe { @as(CFnGlobaltypeDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_new")) g_classic_vt.global_new = unsafe { @as(CFnGlobalNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_as_extern")) g_classic_vt.global_as_extern = unsafe { @as(CFnGlobalAsExtern, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_copy")) g_classic_vt.global_copy = unsafe { @as(CFnGlobalCopy, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_global_delete")) g_classic_vt.global_delete = unsafe { @as(CFnGlobalDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memorytype_new")) g_classic_vt.memorytype_new = unsafe { @as(CFnMemorytypeNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memorytype_delete")) g_classic_vt.memorytype_delete = unsafe { @as(CFnMemorytypeDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_new")) g_classic_vt.memory_new = unsafe { @as(CFnMemoryNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_memory_as_extern")) g_classic_vt.memory_as_extern = unsafe { @as(CFnMemoryAsExtern, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_tabletype_new")) g_classic_vt.tabletype_new = unsafe { @as(CFnTabletypeNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_tabletype_delete")) g_classic_vt.tabletype_delete = unsafe { @as(CFnTabletypeDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_table_new")) g_classic_vt.table_new = unsafe { @as(CFnTableNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_table_as_extern")) g_classic_vt.table_as_extern = unsafe { @as(CFnTableAsExtern, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_func_new_with_env")) g_classic_vt.func_new_with_env = unsafe { @as(CFnFuncNewWithEnv, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_func_as_extern")) g_classic_vt.func_as_extern = unsafe { @as(CFnFuncAsExtern, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_extern_new_empty")) g_classic_vt.extern_new_empty = unsafe { @as(CFnExternNewEmpty, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_extern_copy")) g_classic_vt.extern_copy = unsafe { @as(CFnExternCopy, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_extern_delete")) g_classic_vt.extern_delete = unsafe { @as(CFnExternDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_extern_vec_new_uninitialized")) g_classic_vt.extern_vec_new_uninitialized = unsafe { @as(CFnExternVecNewUninit, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_extern_vec_delete")) g_classic_vt.extern_vec_delete = unsafe { @as(CFnExternVecDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_instance_exports")) g_classic_vt.instance_exports = unsafe { @as(CFnInstanceExports, @ptrCast(@alignCast(p))) };
    if (p := s_lookup_fn) g_classic_vt.runtime_lookup_function = unsafe { @as(CFnRtLookupFunction, @ptrCast(@alignCast(p))) };
    if (p := s_lookup_mem) g_classic_vt.runtime_lookup_memory = unsafe { @as(CFnRtLookupMemory, @ptrCast(@alignCast(p))) };
    if (p := s_get_exc) g_classic_vt.runtime_get_exception = unsafe { @as(CFnRtGetException, @ptrCast(@alignCast(p))) };
    if (p := s_clr_exc) g_classic_vt.runtime_clear_exception = unsafe { @as(CFnRtClearException, @ptrCast(@alignCast(p))) };
    g_classic_vt.runtime_call_wasm = unsafe { @as(CFnRtCallWasm, @ptrCast(@alignCast(s_call.?))) };
    g_classic_vt.runtime_call_wasm_a = unsafe { @as(CFnRtCallWasmA, @ptrCast(@alignCast(s_call_a.?))) };
    g_classic_vt.engine_new = unsafe { @as(CFnEngineNew, @ptrCast(@alignCast(s_eng_new.?))) };
    g_classic_vt.engine_delete = unsafe { @as(CFnEngineDelete, @ptrCast(@alignCast(s_eng_del.?))) };
    g_classic_vt.store_new = unsafe { @as(CFnStoreNew, @ptrCast(@alignCast(s_st_new.?))) };
    g_classic_vt.store_delete = unsafe { @as(CFnStoreDelete, @ptrCast(@alignCast(s_st_del.?))) };
    if (p := s_inst_new) g_classic_vt.instance_new_with_args = unsafe { @as(CFnInstanceNewWithArgs, @ptrCast(@alignCast(p))) };
    if (p := s_inst_del) g_classic_vt.instance_delete = unsafe { @as(CFnInstanceDelete, @ptrCast(@alignCast(p))) };
    if (p := s_bv_new) g_classic_vt.byte_vec_new = unsafe { @as(CFnByteVecNew, @ptrCast(@alignCast(p))) };
    if (p := s_bv_del) g_classic_vt.byte_vec_delete = unsafe { @as(CFnByteVecDelete, @ptrCast(@alignCast(p))) };
    if (p := s_trap_new) g_classic_vt.trap_new = unsafe { @as(CFnTrapNew, @ptrCast(@alignCast(p))) };
    if (p := s_trap_msg) g_classic_vt.trap_message = unsafe { @as(CFnTrapMessage, @ptrCast(@alignCast(p))) };
    if (p := s_trap_del) g_classic_vt.trap_delete = unsafe { @as(CFnTrapDelete, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_externref_obj_new")) g_classic_vt.externref_obj_new = unsafe { @as(CFnExternrefObjNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_externref_obj_get_value")) g_classic_vt.externref_obj_get_value = unsafe { @as(CFnExternrefObjGetValue, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_externref_obj_to_internal_obj")) g_classic_vt.externref_obj_to_internal_obj = unsafe { @as(CFnExternrefObjGetValue, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_externref_obj")) g_classic_vt.obj_is_externref_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_anyref_obj_new")) g_classic_vt.anyref_obj_new = unsafe { @as(CFnExternrefObjNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_anyref_obj_get_value")) g_classic_vt.anyref_obj_get_value = unsafe { @as(CFnExternrefObjGetValue, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_anyref_obj")) g_classic_vt.obj_is_anyref_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_func_obj")) g_classic_vt.obj_is_func_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_i31_obj")) g_classic_vt.obj_is_i31_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_array_obj")) g_classic_vt.obj_is_array_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_struct_obj")) g_classic_vt.obj_is_struct_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_eq_obj")) g_classic_vt.obj_is_eq_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_internal_obj")) g_classic_vt.obj_is_internal_obj = unsafe { @as(CFnObjPred, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_obj_is_instance_of_type_idx")) g_classic_vt.obj_is_instance_of_type_idx = unsafe { @as(CFnObjIsInstanceOfTypeIdx, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_runtime_get_module")) g_classic_vt.runtime_get_module = unsafe { @as(CFnRtGetModule, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_i31_obj_new")) g_classic_vt.i31_obj_new = unsafe { @as(CFnI31ObjNew, @ptrCast(@alignCast(p))) };
    if (p := classicSym(handle, "wasm_i31_obj_get_value")) g_classic_vt.i31_obj_get_value = unsafe { @as(CFnI31ObjGetValue, @ptrCast(@alignCast(p))) };
    g_classic_vt.loaded = true;
    return true;
}

pub fn wasmRtClassicEnsureInit(): bool {
    if (g_classic_inited) return true;
    if (!classicLoadVTable()) return false;
    if (eng_fn := g_classic_vt.engine_new) {
        if (st_fn := g_classic_vt.store_new) {
            if (eng_del_fn := g_classic_vt.engine_delete) {
                const eng = eng_fn();
                if (eng == null) return false;
                const eng_p = unsafe { @as(*WasmEngineT, @ptrCast(eng.?)) };
                const st = st_fn(eng_p);
                if (st == null) {
                    eng_del_fn(eng_p);
                    return false;
                }
                g_classic_engine = eng_p;
                g_classic_store = unsafe { @as(*WasmStoreT, @ptrCast(st.?)) };
                g_classic_inited = true;
                return true;
            }
        }
    }
    return false;
}

pub fn wasmRtClassicStore(): (*WasmStoreT)? {
    if (!wasmRtClassicEnsureInit()) return null;
    return g_classic_store;
}

pub fn wasmRtErrorNeedsClassicFallback(err_bytes: []const u8): bool {
    let n: usize = 0;
    while (n < err_bytes.len && err_bytes[n] != 0) : (n += 1) {}
    if (n == 0) return false;
    const msg = err_bytes[0..n];
    return std.mem.indexOf(u8, msg, "multiple memories") != null ||
        std.mem.indexOf(u8, msg, "invalid limits flags") != null ||
        std.mem.indexOf(u8, msg, "table64") != null ||
        std.mem.indexOf(u8, msg, "exception") != null ||
        std.mem.indexOf(u8, msg, "memory64") != null ||
        std.mem.indexOf(u8, msg, "unsupported limits") != null ||
        std.mem.indexOf(u8, msg, "invalid section id") != null ||
        std.mem.indexOf(u8, msg, "invalid import kind") != null;
}

pub fn wasmRtClassicLoad(buf: [*]u8!, size: u32, error_buf: [*]u8!, error_buf_size: u32): (*WASMModuleCommon)? {
    if (!wasmRtClassicEnsureInit()) return null;
    if (f := g_classic_vt.runtime_load) {
        const res = f(buf, size, error_buf, error_buf_size);
        if (p := res) return unsafe { @as(*WASMModuleCommon, @ptrCast(p)) };
    }
    return null;
}

pub fn wasmRtClassicUnload(module: *WASMModuleCommon) {
    if (f := g_classic_vt.runtime_unload) f(module);
}

pub fn wasmRtClassicGetImportCount(module: *WASMModuleCommon): i32 {
    if (f := g_classic_vt.runtime_get_import_count) return f(module);
    return 0;
}

pub fn wasmRtClassicGetImportType(module: *WASMModuleCommon, import_index: i32, import_type: *WasmImportT) {
    if (f := g_classic_vt.runtime_get_import_type) f(module, import_index, import_type);
}

pub fn wasmRtClassicGetExportCount(module: *WASMModuleCommon): i32 {
    if (f := g_classic_vt.runtime_get_export_count) return f(module);
    return 0;
}

pub fn wasmRtClassicGetExportType(module: *WASMModuleCommon, export_index: i32, export_type: *WasmExportT) {
    if (f := g_classic_vt.runtime_get_export_type) f(module, export_index, export_type);
}

fn wasmRtUnloadMod(module: *WASMModuleCommon, use_classic: bool) {
    if (use_classic) {
        wasmRtClassicUnload(module);
    } else {
        unsafe { wasm_runtime_unload(module); }
    }
}

fn wasmRtLoadMod(buf: [*]u8!, size: u32, error_buf: [*]u8!, error_buf_size: u32, use_classic: bool): (*WASMModuleCommon)? {
    if (use_classic) {
        return wasmRtClassicLoad(buf, size, error_buf, error_buf_size);
    }
    return unsafe { wasm_runtime_load(buf, size, error_buf, error_buf_size) };
}

pub fn wasmRtGetImportCount(module: *WASMModuleCommon, use_classic: bool): i32 {
    if (use_classic) {
        return wasmRtClassicGetImportCount(module);
    }
    return unsafe { wasm_runtime_get_import_count(module) };
}

pub fn wasmRtGetImportType(module: *WASMModuleCommon, import_index: i32, import_type: *WasmImportT, use_classic: bool) {
    if (use_classic) {
        wasmRtClassicGetImportType(module, import_index, import_type);
    } else {
        unsafe { wasm_runtime_get_import_type(module, import_index, import_type); }
    }
}

pub fn wasmRtGetExportCount(module: *WASMModuleCommon, use_classic: bool): i32 {
    if (use_classic) {
        return wasmRtClassicGetExportCount(module);
    }
    return unsafe { wasm_runtime_get_export_count(module) };
}

pub fn wasmRtGetExportType(module: *WASMModuleCommon, export_index: i32, export_type: *WasmExportT, use_classic: bool) {
    if (use_classic) {
        wasmRtClassicGetExportType(module, export_index, export_type);
    } else {
        unsafe { wasm_runtime_get_export_type(module, export_index, export_type); }
    }
}

pub fn wasmRtFuncTypeGetParamCount(ft: *WASMFuncType, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.func_type_get_param_count) return f(ft);
        return 0;
    }
    return unsafe { wasm_func_type_get_param_count(ft) };
}

pub fn wasmRtFuncTypeGetParamValkind(ft: *WASMFuncType, idx: u32, use_classic: bool): u8 {
    if (use_classic) {
        if (f := g_classic_vt.func_type_get_param_valkind) return f(ft, idx);
        return 255;
    }
    return unsafe { wasm_func_type_get_param_valkind(ft, idx) };
}

pub fn wasmRtFuncTypeGetResultCount(ft: *WASMFuncType, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.func_type_get_result_count) return f(ft);
        return 0;
    }
    return unsafe { wasm_func_type_get_result_count(ft) };
}

pub fn wasmRtFuncTypeGetResultValkind(ft: *WASMFuncType, idx: u32, use_classic: bool): u8 {
    if (use_classic) {
        if (f := g_classic_vt.func_type_get_result_valkind) return f(ft, idx);
        return 255;
    }
    return unsafe { wasm_func_type_get_result_valkind(ft, idx) };
}

pub fn wasmRtGlobalTypeGetValkind(gt: *WASMGlobalType, use_classic: bool): u8 {
    if (use_classic) {
        if (f := g_classic_vt.global_type_get_valkind) return f(gt);
        return 255;
    }
    return unsafe { wasm_global_type_get_valkind(gt) };
}

pub fn wasmRtGlobalTypeGetMutable(gt: *WASMGlobalType, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.global_type_get_mutable) return f(gt);
        return false;
    }
    return unsafe { wasm_global_type_get_mutable(gt) };
}

pub fn wasmRtMemoryTypeGetShared(mt: *WASMMemory, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.memory_type_get_shared) return f(mt);
        return false;
    }
    return unsafe { wasm_memory_type_get_shared(mt) };
}

pub fn wasmRtMemoryTypeGetInitPageCount(mt: *WASMMemory, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.memory_type_get_init_page_count) return f(mt);
        return 0;
    }
    return unsafe { wasm_memory_type_get_init_page_count(mt) };
}

pub fn wasmRtMemoryTypeGetMaxPageCount(mt: *WASMMemory, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.memory_type_get_max_page_count) return f(mt);
        return 0;
    }
    return unsafe { wasm_memory_type_get_max_page_count(mt) };
}

pub fn wasmRtTableTypeGetInitSize(tt: *WASMTableType, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.table_type_get_init_size) return f(tt);
        return 0;
    }
    return unsafe { wasm_table_type_get_init_size(tt) };
}

pub fn wasmRtTableTypeGetMaxSize(tt: *WASMTableType, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.table_type_get_max_size) return f(tt);
        return 0;
    }
    return unsafe { wasm_table_type_get_max_size(tt) };
}

pub fn wasmRtMemoryGetCurPageCount(mi: *WASMMemoryInstance, use_classic: bool): u64 {
    if (use_classic) {
        if (f := g_classic_vt.memory_get_cur_page_count) return f(mi);
        return 0;
    }
    return unsafe { wasm_memory_get_cur_page_count(mi) };
}

pub fn wasmRtMemoryGetMaxPageCount(mi: *WASMMemoryInstance, use_classic: bool): u64 {
    if (use_classic) {
        if (f := g_classic_vt.memory_get_max_page_count) return f(mi);
        return 0;
    }
    return unsafe { wasm_memory_get_max_page_count(mi) };
}

pub fn wasmRtMemoryGetBytesPerPage(mi: *WASMMemoryInstance, use_classic: bool): u64 {
    if (use_classic) {
        if (f := g_classic_vt.memory_get_bytes_per_page) return f(mi);
        return 65536;
    }
    return unsafe { wasm_memory_get_bytes_per_page(mi) };
}

pub fn wasmRtMemoryGetShared(mi: *WASMMemoryInstance, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.memory_get_shared) return f(mi);
        return false;
    }
    return unsafe { wasm_memory_get_shared(mi) };
}

pub fn wasmRtMemoryGetBaseAddress(mi: *WASMMemoryInstance, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.memory_get_base_address) return f(mi);
        return null;
    }
    return unsafe { wasm_memory_get_base_address(mi) };
}

pub fn wasmRtMemoryEnlarge(mi: *WASMMemoryInstance, inc: u64, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.memory_enlarge) return f(mi, inc);
        return false;
    }
    return unsafe { wasm_memory_enlarge(mi, inc) };
}

pub fn wasmRtGetExportGlobalInst(inst: *WASMModuleInstanceCommon, name: [*:0]const u8, gi: *WasmGlobalInstT, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.runtime_get_export_global_inst) return f(inst, name, gi);
        return false;
    }
    return unsafe { wasm_runtime_get_export_global_inst(inst, name, gi) };
}

pub fn wasmRtGetExportTableInst(inst: *WASMModuleInstanceCommon, name: [*:0]const u8, ti: *WasmTableInstT, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.runtime_get_export_table_inst) return f(inst, name, ti);
        return false;
    }
    return unsafe { wasm_runtime_get_export_table_inst(inst, name, ti) };
}

pub fn wasmRtValtypeNew(kind: u8, use_classic: bool): (*WasmValtypeT)? {
    if (use_classic) {
        if (f := g_classic_vt.valtype_new) {
            if (p := f(kind)) return unsafe { @as(*WasmValtypeT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_valtype_new(kind) };
}

pub fn wasmRtValtypeDelete(vt: *WasmValtypeT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.valtype_delete) f(vt);
    } else {
        unsafe { wasm_valtype_delete(vt); }
    }
}

pub fn wasmRtValtypeVecNewUninitialized(out: *WasmValtypeVecT, size: usize, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.valtype_vec_new_uninitialized) f(out, size);
    } else {
        unsafe { wasm_valtype_vec_new_uninitialized(out, size); }
    }
}

pub fn wasmRtValtypeVecDelete(vec: *WasmValtypeVecT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.valtype_vec_delete) f(vec);
    } else {
        unsafe { wasm_valtype_vec_delete(vec); }
    }
}

pub fn wasmRtFunctypeNew(params: *WasmValtypeVecT, results: *WasmValtypeVecT, use_classic: bool): (*WasmFunctypeT)? {
    if (use_classic) {
        if (f := g_classic_vt.functype_new) {
            if (p := f(params, results)) return unsafe { @as(*WasmFunctypeT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_functype_new(params, results) };
}

pub fn wasmRtFunctypeDelete(ft: *WasmFunctypeT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.functype_delete) f(ft);
    } else {
        unsafe { wasm_functype_delete(ft); }
    }
}

pub fn wasmRtGlobaltypeNew(vt: *WasmValtypeT, mutability: u8, use_classic: bool): (*WasmGlobaltypeT)? {
    if (use_classic) {
        if (f := g_classic_vt.globaltype_new) {
            if (p := f(vt, mutability)) return unsafe { @as(*WasmGlobaltypeT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_globaltype_new(vt, mutability) };
}

pub fn wasmRtGlobaltypeDelete(gt: *WasmGlobaltypeT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.globaltype_delete) f(gt);
    } else {
        unsafe { wasm_globaltype_delete(gt); }
    }
}

pub fn wasmRtGlobalNew(store: *WasmStoreT, gt: *const WasmGlobaltypeT, init: *const WasmValT, use_classic: bool): (*WasmGlobalT)? {
    if (use_classic) {
        if (f := g_classic_vt.global_new) {
            if (p := f(store, gt, init)) return unsafe { @as(*WasmGlobalT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_global_new(store, gt, init) };
}

pub fn wasmRtGlobalAsExtern(g: *WasmGlobalT, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.global_as_extern) {
            if (p := f(g)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_global_as_extern(g) };
}

pub fn wasmRtGlobalCopy(src: *const WasmGlobalT, use_classic: bool): (*WasmGlobalT)? {
    if (use_classic) {
        if (f := g_classic_vt.global_copy) {
            if (p := f(src)) return unsafe { @as(*WasmGlobalT, @ptrCast(p)) };
        }
        return null;
    }
    return null;
}

pub fn wasmRtGlobalDelete(g: *WasmGlobalT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.global_delete) f(g);
    }
}

pub fn wasmRtMemorytypeNew(limits: *const WasmLimitsT, use_classic: bool): (*WasmMemorytypeT)? {
    if (use_classic) {
        if (f := g_classic_vt.memorytype_new) {
            if (p := f(limits)) return unsafe { @as(*WasmMemorytypeT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_memorytype_new(limits) };
}

pub fn wasmRtMemorytypeDelete(mt: *WasmMemorytypeT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.memorytype_delete) f(mt);
    } else {
        unsafe { wasm_memorytype_delete(mt); }
    }
}

pub fn wasmRtMemoryNew(store: *WasmStoreT, mt: *const WasmMemorytypeT, use_classic: bool): (*WasmMemoryT)? {
    if (use_classic) {
        if (f := g_classic_vt.memory_new) {
            if (p := f(store, mt)) return unsafe { @as(*WasmMemoryT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_memory_new(store, mt) };
}

pub fn wasmRtMemoryAsExtern(m: *WasmMemoryT, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.memory_as_extern) {
            if (p := f(m)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_memory_as_extern(m) };
}

pub fn wasmRtTabletypeNew(vt: *WasmValtypeT, limits: *const WasmLimitsT, use_classic: bool): (*WasmTabletypeT)? {
    if (use_classic) {
        if (f := g_classic_vt.tabletype_new) {
            if (p := f(vt, limits)) return unsafe { @as(*WasmTabletypeT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_tabletype_new(vt, limits) };
}

pub fn wasmRtTabletypeDelete(tt: *WasmTabletypeT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.tabletype_delete) f(tt);
    } else {
        unsafe { wasm_tabletype_delete(tt); }
    }
}

pub fn wasmRtTableNew(store: *WasmStoreT, tt: *const WasmTabletypeT, init: *!?, use_classic: bool): (*WasmTableT)? {
    if (use_classic) {
        if (f := g_classic_vt.table_new) {
            if (p := f(store, tt, init)) return unsafe { @as(*WasmTableT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_table_new(store, tt, init) };
}

pub fn wasmRtTableAsExtern(t: *WasmTableT, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.table_as_extern) {
            if (p := f(t)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_table_as_extern(t) };
}

pub fn wasmRtFuncNewWithEnv(store: *WasmStoreT, ft: *const WasmFunctypeT, callback: *!?, env: *!?, finalizer: *!?, use_classic: bool): (*WasmFuncT)? {
    if (use_classic) {
        if (f := g_classic_vt.func_new_with_env) {
            if (p := f(store, ft, callback, env, finalizer)) return unsafe { @as(*WasmFuncT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_func_new_with_env(store, ft, callback, env, finalizer) };
}

pub fn wasmRtFuncAsExtern(func: *WasmFuncT, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.func_as_extern) {
            if (p := f(func)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_func_as_extern(func) };
}

pub fn wasmRtExternNewEmpty(store: *WasmStoreT, kind: u8, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.extern_new_empty) {
            if (p := f(store, kind)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_extern_new_empty(store, kind) };
}

pub fn wasmRtExternCopy(src: *const WasmExternT, use_classic: bool): (*WasmExternT)? {
    if (use_classic) {
        if (f := g_classic_vt.extern_copy) {
            if (p := f(src)) return unsafe { @as(*WasmExternT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_extern_copy(src) };
}

pub fn wasmRtExternDelete(external: *WasmExternT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.extern_delete) f(external);
    } else {
        unsafe { wasm_extern_delete(external); }
    }
}

pub fn wasmRtExternVecNewUninitialized(out: *WasmExternVecT, size: usize, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.extern_vec_new_uninitialized) f(out, size);
    } else {
        unsafe { wasm_extern_vec_new_uninitialized(out, size); }
    }
}

pub fn wasmRtExternVecDelete(vec: *WasmExternVecT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.extern_vec_delete) f(vec);
    } else {
        unsafe { wasm_extern_vec_delete(vec); }
    }
}

pub fn wasmRtInstanceExports(inst: *const WasmInstanceT, out: *WasmExternVecT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.instance_exports) f(inst, out);
    } else {
        unsafe { wasm_instance_exports(inst, out); }
    }
}

pub fn wasmRtExternrefObjNew(exec_env: *WASMExecEnv, host_obj: *!?, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.externref_obj_new) return f(exec_env, host_obj);
        return null;
    }
    return unsafe { wasm_externref_obj_new(exec_env, host_obj) };
}

pub fn wasmRtExternrefObjGetValue(externref_obj: *!?, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.externref_obj_get_value) return f(externref_obj);
        return null;
    }
    return unsafe { wasm_externref_obj_get_value(externref_obj) };
}

pub fn wasmRtExternrefObjToInternalObj(externref_obj: *!?, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.externref_obj_to_internal_obj) return f(externref_obj);
        return null;
    }
    return unsafe { wasm_externref_obj_to_internal_obj(externref_obj) };
}

pub fn wasmRtObjIsExternrefObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_externref_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_externref_obj(obj) };
}

pub fn wasmRtAnyrefObjNew(exec_env: *WASMExecEnv, host_obj: *!?, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.anyref_obj_new) return f(exec_env, host_obj);
        return null;
    }
    return unsafe { wasm_anyref_obj_new(exec_env, host_obj) };
}

pub fn wasmRtAnyrefObjGetValue(anyref_obj: *!?, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.anyref_obj_get_value) return f(anyref_obj);
        return null;
    }
    return unsafe { wasm_anyref_obj_get_value(anyref_obj) };
}

pub fn wasmRtObjIsAnyrefObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_anyref_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_anyref_obj(obj) };
}

pub fn wasmRtObjIsFuncObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_func_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_func_obj(obj) };
}

pub fn wasmRtObjIsI31Obj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_i31_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_i31_obj(obj) };
}

pub fn wasmRtObjIsArrayObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_array_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_array_obj(obj) };
}

pub fn wasmRtObjIsStructObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_struct_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_struct_obj(obj) };
}

pub fn wasmRtObjIsEqObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_eq_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_eq_obj(obj) };
}

pub fn wasmRtObjIsInternalObj(obj: *!?, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_internal_obj) return f(obj);
        return false;
    }
    return unsafe { wasm_obj_is_internal_obj(obj) };
}

pub fn wasmRtObjIsInstanceOfTypeIdx(obj: *!?, type_idx: u32, module: *WASMModuleCommon, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.obj_is_instance_of_type_idx) return f(obj, type_idx, module);
        return false;
    }
    return unsafe { wasm_obj_is_instance_of_type_idx(obj, type_idx, module) };
}

pub fn wasmRtGetModuleFromInst(inst: *WASMModuleInstanceCommon, use_classic: bool): (*WASMModuleCommon)? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_get_module) return f(inst);
        return null;
    }
    return unsafe { wasm_runtime_get_module(inst) };
}

pub fn wasmRtI31ObjNew(i31_value: u32, use_classic: bool): usize {
    if (use_classic) {
        if (f := g_classic_vt.i31_obj_new) return f(i31_value);
        return 0;
    }
    return unsafe { wasm_i31_obj_new(i31_value) };
}

pub fn wasmRtI31ObjGetValue(i31_obj: usize, sign_extend: bool, use_classic: bool): u32 {
    if (use_classic) {
        if (f := g_classic_vt.i31_obj_get_value) return f(i31_obj, sign_extend);
        return 0;
    }
    return unsafe { wasm_i31_obj_get_value(i31_obj, sign_extend) };
}

fn wasmRtCreateExecEnv(inst: *WASMModuleInstanceCommon, stack_size: u32, use_classic: bool): (*WASMExecEnv)? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_create_exec_env) {
            const res = f(inst, stack_size);
            if (p := res) return unsafe { @as(*WASMExecEnv, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_runtime_create_exec_env(inst, stack_size) };
}

fn wasmRtDestroyExecEnv(ee: *WASMExecEnv, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.runtime_destroy_exec_env) f(ee);
    } else {
        unsafe { wasm_runtime_destroy_exec_env(ee); }
    }
}

fn wasmRtInstantiateRaw(mod: *WASMModuleCommon, stack_size: u32, heap_size: u32, error_buf: [*]u8!, error_buf_size: u32, use_classic: bool): (*WASMModuleInstanceCommon)? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_instantiate) {
            const res = f(mod, stack_size, heap_size, error_buf, error_buf_size);
            if (p := res) return unsafe { @as(*WASMModuleInstanceCommon, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_runtime_instantiate(mod, stack_size, heap_size, error_buf, error_buf_size) };
}

fn wasmRtDeinstantiate(inst: *WASMModuleInstanceCommon, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.runtime_deinstantiate) f(inst);
    } else {
        unsafe { wasm_runtime_deinstantiate(inst); }
    }
}

pub fn wasmRtInstanceNewWithArgs(
    store: *WasmStoreT,
    module: *const (*WASMModuleCommon)?,
    imports: *const WasmExternVecT,
    trap: *((*WasmTrapT)?),
    stack_size: u32,
    heap_size: u32,
    use_classic: bool,
): (*WasmInstanceT)? {
    if (use_classic) {
        if (f := g_classic_vt.instance_new_with_args) {
            const res = f(store, unsafe { @as(*!?, @ptrCast(@constCast(module))) }, imports, unsafe { @as(*!?, @ptrCast(trap)) }, stack_size, heap_size);
            if (p := res) return unsafe { @as(*WasmInstanceT, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_instance_new_with_args(store, module, imports, trap, stack_size, heap_size) };
}

pub fn wasmRtInstanceDelete(ci: *WasmInstanceT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.instance_delete) f(ci);
    } else {
        unsafe { wasm_instance_delete(ci); }
    }
}

fn wasmRtTrapMessage(trap: *const WasmTrapT, out: *WasmByteVecT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.trap_message) f(trap, out);
    } else {
        unsafe { wasm_trap_message(trap, out); }
    }
}

fn wasmRtByteVecDelete(vec: *WasmByteVecT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.byte_vec_delete) f(vec);
    } else {
        unsafe { wasm_byte_vec_delete(vec); }
    }
}

pub fn wasmRtTrapDelete(trap: *WasmTrapT, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.trap_delete) f(trap);
    } else {
        unsafe { wasm_trap_delete(trap); }
    }
}

fn wasmRtLookupFunction(inst: *WASMModuleInstanceCommon, name: [*:0]const u8, use_classic: bool): *!? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_lookup_function) return f(inst, name);
        return null;
    }
    return unsafe { wasm_runtime_lookup_function(inst, name) };
}

pub fn wasmRtLookupMemory(inst: *WASMModuleInstanceCommon, name: [*:0]const u8, use_classic: bool): (*WASMMemoryInstance)? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_lookup_memory) {
            const res = f(inst, name);
            if (p := res) return unsafe { @as(*WASMMemoryInstance, @ptrCast(p)) };
        }
        return null;
    }
    return unsafe { wasm_runtime_lookup_memory(inst, name) };
}

fn wasmRtGetException(inst: *WASMModuleInstanceCommon, use_classic: bool): ([*:0]const u8)? {
    if (use_classic) {
        if (f := g_classic_vt.runtime_get_exception) return f(inst);
        return null;
    }
    return unsafe { wasm_runtime_get_exception(inst) };
}

fn wasmRtClearException(inst: *WASMModuleInstanceCommon, use_classic: bool) {
    if (use_classic) {
        if (f := g_classic_vt.runtime_clear_exception) f(inst);
    } else {
        unsafe { wasm_runtime_clear_exception(inst); }
    }
}

fn wasmRtCallWasmA(ee: *WASMExecEnv, func_inst: *!?, num_results: u32, results: [*]WasmValT!, num_args: u32, args: [*]WasmValT!, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.runtime_call_wasm_a) return f(ee, func_inst, num_results, results, num_args, args);
        return false;
    }
    return unsafe { wasm_runtime_call_wasm_a(ee, func_inst, num_results, results, num_args, args) };
}

fn wasmRtCallWasm(ee: *WASMExecEnv, func_inst: *!?, argc: u32, argv: [*]u32!, use_classic: bool): bool {
    if (use_classic) {
        if (f := g_classic_vt.runtime_call_wasm) return f(ee, func_inst, argc, argv);
        return false;
    }
    return unsafe { wasm_runtime_call_wasm(ee, func_inst, argc, argv) };
}

pub fn wasmRtClassicCreateTrap(msg: []const u8): (*WasmTrapT)? {
    const store_opt = wasmRtClassicStore();
    if (store_opt == null) return null;
    if (bv_new := g_classic_vt.byte_vec_new) {
        if (bv_del := g_classic_vt.byte_vec_delete) {
            if (trap_new := g_classic_vt.trap_new) {
                let bv = WasmByteVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                if (msg.len > 0) {
                    bv_new(&bv, msg.len, msg.ptr);
                } else {
                    const fallback = "Wasm trap";
                    bv_new(&bv, fallback.len, fallback.ptr);
                }
                const t = trap_new(store_opt.?, &bv);
                bv_del(&bv);
                if (p := t) return unsafe { @as(*WasmTrapT, @ptrCast(p)) };
                return null;
            }
        }
    }
    return null;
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
    if (g_classic_inited) {
        if (s := g_classic_store) {
            if (f := g_classic_vt.store_delete) f(s);
            g_classic_store = null;
        }
        if (e := g_classic_engine) {
            if (f := g_classic_vt.engine_delete) f(e);
            g_classic_engine = null;
        }
        g_classic_inited = false;
    }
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
    if (g_classic_inited) {
        if (f := g_classic_vt.runtime_destroy_thread_env) * = f();
    }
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
    use_classic: bool = false;

    fn isValid(): bool {
        return _.raw != null;
    }

    fn exportCount(): i32 {
        if (m := _.raw) {
            return wasmRtGetExportCount(m, _.use_classic);
        }
        return 0;
    }

    fn importCount(): i32 {
        if (m := _.raw) {
            if (_.use_classic) {
                return wasmRtClassicGetImportCount(m);
            }
            return unsafe { wasm_runtime_get_import_count(m) };
        }
        return 0;
    }

    fn unload(*_, alloc: std.mem.Allocator) {
        if (m := _.raw) {
            wasmRtUnloadMod(m, _.use_classic);
            _.raw = null;
            _.use_classic = false;
        }
        if (_.bytecode.len > 0) {
            // Bytecode ownership is held by WasmModuleHandle for WAMR C runtime lifetime.
            unsafe { alloc.free(_.bytecode); }
            _.bytecode = [];
        }
        if (_.orig_bytecode.len > 0) {
            unsafe { alloc.free(_.orig_bytecode); }
            _.orig_bytecode = [];
        }
    }
}

pub struct WasmInstanceHandle {
    raw: (*WASMModuleInstanceCommon)?;
    exec_env: (*WASMExecEnv)?;
    c_inst: (*WasmInstanceT)?;
    use_classic: bool = false;

    fn isValid(): bool {
        return _.raw != null && _.exec_env != null;
    }

    fn lookupFunction(name: [*:0]const u8): *!? {
        if (inst := _.raw) {
            return wasmRtLookupFunction(inst, name, _.use_classic);
        }
        return null;
    }

    fn lookupMemory(name: [*:0]const u8): (*WASMMemoryInstance)? {
        if (inst := _.raw) {
            return wasmRtLookupMemory(inst, name, _.use_classic);
        }
        return null;
    }

    fn getException(): ([*:0]const u8)? {
        if (inst := _.raw) {
            return wasmRtGetException(inst, _.use_classic);
        }
        return null;
    }

    fn clearException() {
        if (inst := _.raw) {
            wasmRtClearException(inst, _.use_classic);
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
            if (_.use_classic) {
                return wasmRtCallWasmA(ee, func_inst, num_results, results, num_args, args, true);
            }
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
            if (_.use_classic) {
                return wasmRtCallWasm(ee, func_inst, argc_cells, argv_cells, true);
            }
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
        const raw_key = _.raw;
        const uc = _.use_classic;
        if (ee := _.exec_env) {
            wasmRtDestroyExecEnv(ee, uc);
            _.exec_env = null;
        }
        if (ci := _.c_inst) {
            wasmRtInstanceDelete(ci, uc);
            _.c_inst = null;
            _.raw = null;
        } else if (inst := _.raw) {
            wasmRtDeinstantiate(inst, uc);
            _.raw = null;
        }
        _.use_classic = false;
        if (rk := raw_key) {
            wasmRtReleaseAuxModule(rk);
        }
    }
}

// Low-level allocator helpers for WAMR C runtime bytecode & binary section buffers.
fn wasmFreeBytes(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) {
        unsafe { alloc.free(s); }
    }
}

fn wasmAllocBytes(alloc: std.mem.Allocator, n: usize): ([]u8)? {
    return unsafe { alloc.alloc(u8, n) } catch return null;
}

struct WasmOwnedAuxModule {
    inst_raw: *WASMModuleInstanceCommon;
    mod_raw: *WASMModuleCommon;
    bytecode: []u8;
    use_classic: bool;
}

let g_wasm_aux_modules: (ManagedVec<WasmOwnedAuxModule>)? = null;

fn wasmRtRegisterAuxModule(inst_raw: *WASMModuleInstanceCommon, mod_raw: *WASMModuleCommon, bytecode: []u8, use_classic: bool) {
    if (g_wasm_aux_modules == null) {
        g_wasm_aux_modules = ManagedVec<WasmOwnedAuxModule>.init(std.heap.c_allocator);
    }
    if (*mods := g_wasm_aux_modules) {
        mods.push(WasmOwnedAuxModule{
            inst_raw: inst_raw,
            mod_raw: mod_raw,
            bytecode: bytecode,
            use_classic: use_classic,
        }) catch {};
    }
}

fn wasmRtReleaseAuxModule(inst_raw: *WASMModuleInstanceCommon) {
    if (*mods := g_wasm_aux_modules) {
        let i: usize = 0;
        while (i < mods.items.len) : (i += 1) {
            if (mods.items[i].inst_raw == inst_raw) {
                if (entry := mods.swapRemove(i)) {
                    wasmRtUnloadMod(entry.mod_raw, entry.use_classic);
                    if (entry.bytecode.len > 0) {
                        // Auxiliary module bytecode owned for WAMR instance lifetime.
                        unsafe { std.heap.c_allocator.free(entry.bytecode); }
                    }
                }
                return;
            }
        }
    }
}

fn wasmIsValidUtf8(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const b0 = s[i];
        if (b0 < 0x80) {
            i += 1;
        } else if (b0 >= 0xC2 && b0 <= 0xDF) {
            if (i + 1 >= s.len) return false;
            const b1 = s[i + 1];
            if (b1 < 0x80 || b1 > 0xBF) return false;
            i += 2;
        } else if (b0 >= 0xE0 && b0 <= 0xEF) {
            if (i + 2 >= s.len) return false;
            const b1 = s[i + 1];
            const b2 = s[i + 2];
            if (b0 == 0xE0) {
                if (b1 < 0xA0 || b1 > 0xBF || b2 < 0x80 || b2 > 0xBF) return false;
            } else if (b0 == 0xED) {
                if (b1 < 0x80 || b1 > 0x9F || b2 < 0x80 || b2 > 0xBF) return false;
            } else {
                if (b1 < 0x80 || b1 > 0xBF || b2 < 0x80 || b2 > 0xBF) return false;
            }
            i += 3;
        } else if (b0 >= 0xF0 && b0 <= 0xF4) {
            if (i + 3 >= s.len) return false;
            const b1 = s[i + 1];
            const b2 = s[i + 2];
            const b3 = s[i + 3];
            if (b0 == 0xF0) {
                if (b1 < 0x90 || b1 > 0xBF || b2 < 0x80 || b2 > 0xBF || b3 < 0x80 || b3 > 0xBF) return false;
            } else if (b0 <= 0xF3) {
                if (b1 < 0x80 || b1 > 0xBF || b2 < 0x80 || b2 > 0xBF || b3 < 0x80 || b3 > 0xBF) return false;
            } else {
                if (b1 < 0x80 || b1 > 0x8F || b2 < 0x80 || b2 > 0xBF || b3 < 0x80 || b3 > 0xBF) return false;
            }
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

// WAMR rejects embedded NUL bytes (0x00) in custom section names and export names even though U+0000 is valid UTF-8.
// Validate every custom section and export name strictly per Wasm UTF-8 rules. If any custom section name
// contains 0x00, strip those custom sections for WAMR; if any export name contains 0x00, replace it with a
// collision-free placeholder name while callers restore the original name from orig_bytecode.
fn wasmSanitizeCustomSections(alloc: std.mem.Allocator, bytes: []const u8): ([]u8)? {
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;

    let has_nul_custom: bool = false;
    let has_nul_import: bool = false;
    let has_nul_export: bool = false;
    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return null;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return null;
        const sec_end = pos + slen;
        if (sid == 0) {
            const nlen_res = wasmReadUleb32(bytes, pos);
            if (!nlen_res.ok) return null;
            const n_start = nlen_res.next;
            const n_end = n_start + @as(usize, nlen_res.val);
            if (n_end > sec_end) return null;
            const name_s = bytes[n_start..n_end];
            if (!wasmIsValidUtf8(name_s)) return null;
            for (ch of name_s) {
                if (ch == 0) {
                    has_nul_custom = true;
                    break;
                }
            }
        } else if (sid == 2) {
            const ic_res = wasmReadUleb32(bytes, pos);
            if (!ic_res.ok) return null;
            let ip: usize = ic_res.next;
            let ii: u32 = 0;
            while (ii < ic_res.val) : (ii += 1) {
                const ml_res = wasmReadUleb32(bytes, ip);
                if (!ml_res.ok) return null;
                const m_start = ml_res.next;
                const m_end = m_start + @as(usize, ml_res.val);
                if (m_end > sec_end) return null;
                const mod_s = bytes[m_start..m_end];
                if (!wasmIsValidUtf8(mod_s)) return null;
                for (ch of mod_s) {
                    if (ch == 0) {
                        has_nul_import = true;
                        break;
                    }
                }
                const fl_res = wasmReadUleb32(bytes, m_end);
                if (!fl_res.ok) return null;
                const f_start = fl_res.next;
                const f_end = f_start + @as(usize, fl_res.val);
                if (f_end >= sec_end) return null;
                const field_s = bytes[f_start..f_end];
                if (!wasmIsValidUtf8(field_s)) return null;
                for (ch of field_s) {
                    if (ch == 0) {
                        has_nul_import = true;
                        break;
                    }
                }
                const kind = bytes[f_end];
                ip = f_end + 1;
                if (kind == 0) {
                    const tr = wasmReadUleb32(bytes, ip);
                    if (!tr.ok || tr.next > sec_end) return null;
                    ip = tr.next;
                } else if (kind == 1) {
                    if (ip >= sec_end) return null;
                    const et = bytes[ip];
                    ip += 1;
                    if (et == 0x63 || et == 0x64) {
                        const nxt = wasmSkipSleb(bytes, ip);
                        if (nxt == null || nxt.? > sec_end) return null;
                        ip = nxt.?;
                    }
                    const fl = wasmReadUleb32(bytes, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(bytes, ip);
                    if (!mn.ok || mn.next > sec_end) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(bytes, ip);
                        if (!mx.ok || mx.next > sec_end) return null;
                        ip = mx.next;
                    }
                } else if (kind == 2) {
                    const fl = wasmReadUleb32(bytes, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(bytes, ip);
                    if (!mn.ok || mn.next > sec_end) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(bytes, ip);
                        if (!mx.ok || mx.next > sec_end) return null;
                        ip = mx.next;
                    }
                } else if (kind == 3) {
                    if (ip >= sec_end) return null;
                    const vt = bytes[ip];
                    ip += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(bytes, ip);
                        if (nxt == null || nxt.? > sec_end) return null;
                        ip = nxt.?;
                    }
                    if (ip >= sec_end) return null;
                    ip += 1;
                } else if (kind == 4) {
                    if (ip >= sec_end) return null;
                    ip += 1;
                    const tr = wasmReadUleb32(bytes, ip);
                    if (!tr.ok || tr.next > sec_end) return null;
                    ip = tr.next;
                } else {
                    return null;
                }
            }
        } else if (sid == 7) {
            const ec_res = wasmReadUleb32(bytes, pos);
            if (!ec_res.ok) return null;
            let ep: usize = ec_res.next;
            let ei: u32 = 0;
            while (ei < ec_res.val) : (ei += 1) {
                const nl_res = wasmReadUleb32(bytes, ep);
                if (!nl_res.ok) return null;
                const n_start = nl_res.next;
                const n_end = n_start + @as(usize, nl_res.val);
                if (n_end >= sec_end) return null;
                const name_s = bytes[n_start..n_end];
                if (!wasmIsValidUtf8(name_s)) return null;
                for (ch of name_s) {
                    if (ch == 0) {
                        has_nul_export = true;
                        break;
                    }
                }
                const idx_res = wasmReadUleb32(bytes, n_end + 1);
                if (!idx_res.ok || idx_res.next > sec_end) return null;
                ep = idx_res.next;
            }
        }
        pos += slen;
    }

    if (!has_nul_custom && !has_nul_import && !has_nul_export) return null;

    let out = OwnedBytes.init(alloc);
    let out_owned: bool = false;
    defer if (!out_owned) out.deinit();
    out.appendSlice(bytes[0..8]) catch return null;

    pos = 8;
    while (pos < bytes.len) {
        const sec_start = pos;
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return null;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        const sec_end = pos + slen;
        let skip_sec: bool = false;
        if (sid == 0) {
            const nlen_res = wasmReadUleb32(bytes, pos);
            if (nlen_res.ok) {
                const n_start = nlen_res.next;
                const n_end = n_start + @as(usize, nlen_res.val);
                if (n_end <= sec_end) {
                    for (ch of bytes[n_start..n_end]) {
                        if (ch == 0) {
                            skip_sec = true;
                            break;
                        }
                    }
                }
            }
        } else if (sid == 2 && has_nul_import) {
            const ic_res = wasmReadUleb32(bytes, pos);
            if (!ic_res.ok) return null;
            let imp_out = OwnedBytes.init(alloc);
            defer imp_out.deinit();
            if (!wasmWriteUleb32(alloc, &imp_out, ic_res.val)) return null;
            let ip: usize = ic_res.next;
            let ii: u32 = 0;
            while (ii < ic_res.val) : (ii += 1) {
                const ml_res = wasmReadUleb32(bytes, ip);
                if (!ml_res.ok) return null;
                const m_start = ml_res.next;
                const m_end = m_start + @as(usize, ml_res.val);
                if (m_end > sec_end) return null;
                let mod_has_nul: bool = false;
                for (ch of bytes[m_start..m_end]) {
                    if (ch == 0) {
                        mod_has_nul = true;
                        break;
                    }
                }
                if (mod_has_nul) {
                    let mbuf: [48]u8 = @splat(0);
                    const ph = std.fmt.bufPrint(mbuf[0..], "__cap_wasm_nul_mod_{d}", .{ ii }) catch return null;
                    if (!wasmWriteUleb32(alloc, &imp_out, @as(u32, @intCast(ph.len)))) return null;
                    imp_out.appendSlice(ph) catch return null;
                } else {
                    imp_out.appendSlice(bytes[ip..m_end]) catch return null;
                }
                const fl_res = wasmReadUleb32(bytes, m_end);
                if (!fl_res.ok) return null;
                const f_start = fl_res.next;
                const f_end = f_start + @as(usize, fl_res.val);
                if (f_end >= sec_end) return null;
                let field_has_nul: bool = false;
                for (ch of bytes[f_start..f_end]) {
                    if (ch == 0) {
                        field_has_nul = true;
                        break;
                    }
                }
                if (field_has_nul) {
                    let fbuf: [48]u8 = @splat(0);
                    const ph = std.fmt.bufPrint(fbuf[0..], "__cap_wasm_nul_imp_{d}", .{ ii }) catch return null;
                    if (!wasmWriteUleb32(alloc, &imp_out, @as(u32, @intCast(ph.len)))) return null;
                    imp_out.appendSlice(ph) catch return null;
                } else {
                    imp_out.appendSlice(bytes[m_end..f_end]) catch return null;
                }
                const desc_start = f_end;
                const kind = bytes[f_end];
                ip = f_end + 1;
                if (kind == 0) {
                    const tr = wasmReadUleb32(bytes, ip);
                    if (!tr.ok || tr.next > sec_end) return null;
                    ip = tr.next;
                } else if (kind == 1) {
                    if (ip >= sec_end) return null;
                    const et = bytes[ip];
                    ip += 1;
                    if (et == 0x63 || et == 0x64) {
                        const nxt = wasmSkipSleb(bytes, ip);
                        if (nxt == null || nxt.? > sec_end) return null;
                        ip = nxt.?;
                    }
                    const fl = wasmReadUleb32(bytes, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(bytes, ip);
                    if (!mn.ok || mn.next > sec_end) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(bytes, ip);
                        if (!mx.ok || mx.next > sec_end) return null;
                        ip = mx.next;
                    }
                } else if (kind == 2) {
                    const fl = wasmReadUleb32(bytes, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(bytes, ip);
                    if (!mn.ok || mn.next > sec_end) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(bytes, ip);
                        if (!mx.ok || mx.next > sec_end) return null;
                        ip = mx.next;
                    }
                } else if (kind == 3) {
                    if (ip >= sec_end) return null;
                    const vt = bytes[ip];
                    ip += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(bytes, ip);
                        if (nxt == null || nxt.? > sec_end) return null;
                        ip = nxt.?;
                    }
                    if (ip >= sec_end) return null;
                    ip += 1;
                } else if (kind == 4) {
                    if (ip >= sec_end) return null;
                    ip += 1;
                    const tr = wasmReadUleb32(bytes, ip);
                    if (!tr.ok || tr.next > sec_end) return null;
                    ip = tr.next;
                } else {
                    return null;
                }
                imp_out.appendSlice(bytes[desc_start..ip]) catch return null;
            }
            out.appendByte(2) catch return null;
            if (!wasmWriteUleb32(alloc, &out, @as(u32, @intCast(imp_out.items.len)))) return null;
            out.appendSlice(imp_out.items) catch return null;
            pos = sec_end;
            continue;
        } else if (sid == 7 && has_nul_export) {
            const ec_res = wasmReadUleb32(bytes, pos);
            if (!ec_res.ok) return null;
            let exp_out = OwnedBytes.init(alloc);
            defer exp_out.deinit();
            if (!wasmWriteUleb32(alloc, &exp_out, ec_res.val)) return null;
            let ep: usize = ec_res.next;
            let ei: u32 = 0;
            while (ei < ec_res.val) : (ei += 1) {
                const nl_res = wasmReadUleb32(bytes, ep);
                if (!nl_res.ok) return null;
                const n_start = nl_res.next;
                const n_end = n_start + @as(usize, nl_res.val);
                if (n_end >= sec_end) return null;
                const name_s = bytes[n_start..n_end];
                let name_has_nul: bool = false;
                for (ch of name_s) {
                    if (ch == 0) {
                        name_has_nul = true;
                        break;
                    }
                }
                const idx_res = wasmReadUleb32(bytes, n_end + 1);
                if (!idx_res.ok || idx_res.next > sec_end) return null;
                if (name_has_nul) {
                    let pbuf: [48]u8 = @splat(0);
                    const ph = std.fmt.bufPrint(pbuf[0..], "__cap_wasm_nul_exp_{d}", .{ ei }) catch return null;
                    if (!wasmWriteUleb32(alloc, &exp_out, @as(u32, @intCast(ph.len)))) return null;
                    exp_out.appendSlice(ph) catch return null;
                } else {
                    exp_out.appendSlice(bytes[ep..n_end]) catch return null;
                }
                exp_out.appendSlice(bytes[n_end..idx_res.next]) catch return null;
                ep = idx_res.next;
            }
            out.appendByte(7) catch return null;
            if (!wasmWriteUleb32(alloc, &out, @as(u32, @intCast(exp_out.items.len)))) return null;
            out.appendSlice(exp_out.items) catch return null;
            pos = sec_end;
            continue;
        }
        if (!skip_sec) {
            out.appendSlice(bytes[sec_start..sec_end]) catch return null;
        }
        pos = sec_end;
    }

    const res = out.toOwnedSlice() catch return null;
    out_owned = true;
    return res;
}

pub fn wasmValidateBytes(bytes: []const u8): bool {
    if (bytes.len < 8) return false;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return false;
    if (!wasmRtEnsureInit()) return false;
    const alloc = std.heap.c_allocator;
    const san_opt = wasmSanitizeCustomSections(alloc, bytes);
    let copy: []u8 = [];
    if (s := san_opt) {
        copy = s;
    } else {
        copy = unsafe { alloc.alloc(u8, bytes.len) } catch return false;
        @memcpy(copy, bytes);
    }
    defer unsafe { alloc.free(copy); }
    if (stripped := wasmStripEmptyRecGroups(alloc, copy)) {
        unsafe { alloc.free(copy); }
        copy = stripped;
    }
    wasmDowngradeRelaxedSimdInPlace(copy);
    let err_buf: [128]u8 = @splat(0);
    const mod_opt = unsafe { wasm_runtime_load(copy.ptr, @as(u32, @intCast(copy.len)), @ptrCast(&err_buf[0]), 128) };
    if (mod := mod_opt) {
        unsafe { wasm_runtime_unload(mod); }
        return wasmValidateBranchLabelTypes(alloc, copy);
    }
    if (wasmRtErrorNeedsClassicFallback(err_buf[0..128])) {
        let c_copy = unsafe { alloc.alloc(u8, bytes.len) } catch return false;
        defer unsafe { alloc.free(c_copy); }
        if (s := san_opt) {
            if (c_copy.len == s.len) @memcpy(c_copy, s) else @memcpy(c_copy, bytes);
        } else {
            @memcpy(c_copy, bytes);
        }
        if (c_stripped := wasmStripEmptyRecGroups(alloc, c_copy)) {
            unsafe { alloc.free(c_copy); }
            c_copy = c_stripped;
        }
        wasmDowngradeRelaxedSimdInPlace(c_copy);
        let c_err: [128]u8 = @splat(0);
        const c_mod_opt = wasmRtClassicLoad(c_copy.ptr, @as(u32, @intCast(c_copy.len)), unsafe { @ptrCast(&c_err[0]) }, 128);
        if (cm := c_mod_opt) {
            wasmRtClassicUnload(cm);
            return wasmValidateBranchLabelTypes(alloc, c_copy);
        }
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

fn wasmStripEmptyRecGroups(alloc: std.mem.Allocator, bytes: []const u8): ([]u8)? {
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;
    // Fast scan: locate section 1 (Type)
    let pos: usize = 8;
    let type_sec_hdr: usize = 0;
    let type_sec_pay: usize = 0;
    let type_sec_end: usize = 0;
    let found_type: bool = false;
    while (pos < bytes.len) {
        const hdr = pos;
        const sid = bytes[pos];
        pos += 1;
        const slen = wasmReadUleb32(bytes, pos);
        if (!slen.ok || slen.next + @as(usize, slen.val) > bytes.len) return null;
        if (sid == 1) {
            type_sec_hdr = hdr;
            type_sec_pay = slen.next;
            type_sec_end = slen.next + @as(usize, slen.val);
            found_type = true;
            break;
        }
        pos = slen.next + @as(usize, slen.val);
    }
    if (!found_type) return null;
    const sec_type = bytes[type_sec_pay..type_sec_end];
    // Quick bail-out if no 0x4e 0x00 sequence exists
    let maybe_empty: bool = false;
    let q: usize = 0;
    while (q + 1 < sec_type.len) : (q += 1) {
        if (sec_type[q] == 0x4e && sec_type[q + 1] == 0x00) {
            maybe_empty = true;
            break;
        }
    }
    if (!maybe_empty) return null;

    const tc_r = wasmReadUleb32(sec_type, 0);
    if (!tc_r.ok) return null;
    let new_body = OwnedBytes.init(alloc);
    defer new_body.deinit();
    let tp = tc_r.next;
    let new_count: u32 = 0;
    let dropped: u32 = 0;
    let ti: u32 = 0;
    while (ti < tc_r.val) : (ti += 1) {
        if (tp >= sec_type.len) return null;
        const entry_start = tp;
        let sub_cnt: u32 = 1;
        if (sec_type[tp] == 0x4e) {
            const rc = wasmReadUleb32(sec_type, tp + 1);
            if (!rc.ok) return null;
            sub_cnt = rc.val;
            tp = rc.next;
            if (sub_cnt == 0) {
                dropped += 1;
                continue;
            }
        }
        let si: u32 = 0;
        while (si < sub_cnt) : (si += 1) {
            if (tp >= sec_type.len) return null;
            if (sec_type[tp] == 0x50 || sec_type[tp] == 0x4f) {
                tp += 1;
                const sc = wasmReadUleb32(sec_type, tp);
                if (!sc.ok) return null;
                tp = sc.next;
                let k: u32 = 0;
                while (k < sc.val) : (k += 1) {
                    const sr = wasmReadUleb32(sec_type, tp);
                    if (!sr.ok) return null;
                    tp = sr.next;
                }
            }
            if (tp >= sec_type.len) return null;
            const form = sec_type[tp];
            tp += 1;
            if (form == 0x60) {
                const pc_r = wasmReadUleb32(sec_type, tp);
                if (!pc_r.ok) return null;
                tp = pc_r.next;
                let dummy = WasmVt{ kind: 0, idx: 0 };
                let pi: u32 = 0;
                while (pi < pc_r.val) : (pi += 1) {
                    const nxt = wasmReadVt(sec_type, tp, &dummy);
                    if (nxt == null) return null;
                    tp = nxt.?;
                }
                const rc_r = wasmReadUleb32(sec_type, tp);
                if (!rc_r.ok) return null;
                tp = rc_r.next;
                let ri: u32 = 0;
                while (ri < rc_r.val) : (ri += 1) {
                    const nxt = wasmReadVt(sec_type, tp, &dummy);
                    if (nxt == null) return null;
                    tp = nxt.?;
                }
            } else if (form == 0x5f) {
                const fc_r = wasmReadUleb32(sec_type, tp);
                if (!fc_r.ok) return null;
                tp = fc_r.next;
                let dummy = WasmVt{ kind: 0, idx: 0 };
                let fi: u32 = 0;
                while (fi < fc_r.val) : (fi += 1) {
                    const nxt = wasmReadVt(sec_type, tp, &dummy);
                    if (nxt == null) return null;
                    tp = nxt.? + 1; // mutability byte
                    if (tp > sec_type.len) return null;
                }
            } else if (form == 0x5e) {
                let dummy = WasmVt{ kind: 0, idx: 0 };
                const nxt = wasmReadVt(sec_type, tp, &dummy);
                if (nxt == null) return null;
                tp = nxt.? + 1; // mutability byte
                if (tp > sec_type.len) return null;
            } else {
                return null;
            }
        }
        new_body.appendSlice(sec_type[entry_start..tp]) catch return null;
        new_count += 1;
    }
    if (dropped == 0 || tp != sec_type.len) return null;

    let new_sec = OwnedBytes.init(alloc);
    defer new_sec.deinit();
    if (!wasmWriteUleb32(alloc, &new_sec, new_count)) return null;
    new_sec.appendSlice(new_body.items) catch return null;

    let out = OwnedBytes.init(alloc);
    out.appendSlice(bytes[0..type_sec_hdr]) catch {
        out.deinit();
        return null;
    };
    if (!wasmAppendSection(alloc, &out, 1, new_sec.items)) {
        out.deinit();
        return null;
    }
    out.appendSlice(bytes[type_sec_end..]) catch {
        out.deinit();
        return null;
    };
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

pub fn wasmLoadModule(alloc: std.mem.Allocator, bytes: []const u8, err_out: []u8): WasmModuleHandle {
    if (!wasmRtEnsureInit()) {
        const msg = "WAMR runtime initialization failed";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [] };
    }
    const san_opt = wasmSanitizeCustomSections(alloc, bytes);
    let owned: []u8 = [];
    if (s := san_opt) {
        owned = s;
    } else {
        owned = unsafe { alloc.alloc(u8, bytes.len) } catch {
            return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [] };
        };
        if (bytes.len > 0) @memcpy(owned, bytes);
    }
    if (stripped := wasmStripEmptyRecGroups(alloc, owned)) {
        unsafe { alloc.free(owned); }
        owned = stripped;
    }
    wasmDowngradeRelaxedSimdInPlace(owned);
    const err_len: u32 = @as(u32, @intCast(err_out.len));
    let mod_opt = unsafe { wasm_runtime_load(owned.ptr, @as(u32, @intCast(owned.len)), err_out.ptr, err_len) };
    let used_classic: bool = false;
    if (mod_opt == null && wasmRtErrorNeedsClassicFallback(err_out)) {
        const c_san_opt = wasmSanitizeCustomSections(alloc, bytes);
        let c_owned: []u8 = [];
        if (cs := c_san_opt) {
            c_owned = cs;
        } else {
            c_owned = unsafe { alloc.alloc(u8, bytes.len) } catch [];
            if (c_owned.len == bytes.len && bytes.len > 0) @memcpy(c_owned, bytes);
        }
        if (c_owned.len > 0) {
            if (c_stripped := wasmStripEmptyRecGroups(alloc, c_owned)) {
                unsafe { alloc.free(c_owned); }
                c_owned = c_stripped;
            }
            wasmDowngradeRelaxedSimdInPlace(c_owned);
            const c_mod_opt = wasmRtClassicLoad(c_owned.ptr, @as(u32, @intCast(c_owned.len)), err_out.ptr, err_len);
            if (c_mod_opt != null) {
                unsafe { alloc.free(owned); }
                owned = c_owned;
                mod_opt = c_mod_opt;
                used_classic = true;
            } else {
                unsafe { alloc.free(c_owned); }
            }
        }
    }
    if (mod_opt != null && !used_classic) {
        let has_exp_mem_or_tbl: bool = false;
        const ec_m = unsafe { wasm_runtime_get_export_count(mod_opt.?) };
        let ei_m: i32 = 0;
        while (ei_m < ec_m) : (ei_m += 1) {
            let et_m = WasmExportT{ name: null, kind: 0, type_ptr: null };
            unsafe { wasm_runtime_get_export_type(mod_opt.?, ei_m, &et_m); }
            if (et_m.kind == WASM_KIND_MEMORY || et_m.kind == WASM_KIND_TABLE) { has_exp_mem_or_tbl = true; break; }
        }
        if (has_exp_mem_or_tbl) {
            const c_san_opt = wasmSanitizeCustomSections(alloc, bytes);
            let c_owned: []u8 = [];
            if (cs := c_san_opt) { c_owned = cs; } else {
                c_owned = unsafe { alloc.alloc(u8, bytes.len) } catch [];
                if (c_owned.len == bytes.len && bytes.len > 0) @memcpy(c_owned, bytes);
            }
            if (c_owned.len > 0) {
                wasmDowngradeRelaxedSimdInPlace(c_owned);
                let c_err: [128]u8 = @splat(0);
                if (c_mod := wasmRtClassicLoad(c_owned.ptr, @as(u32, @intCast(c_owned.len)), unsafe { @ptrCast(&c_err[0]) }, 128)) {
                    unsafe { wasm_runtime_unload(mod_opt.?); }
                    unsafe { alloc.free(owned); }
                    owned = c_owned;
                    mod_opt = c_mod;
                    used_classic = true;
                } else {
                    unsafe { alloc.free(c_owned); }
                }
            }
        }
    }
    if (mod_opt == null) {
        unsafe { alloc.free(owned); }
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [], use_classic: false };
    }
    if (!wasmValidateBranchLabelTypes(alloc, owned)) {
        wasmRtUnloadMod(mod_opt.?, used_classic);
        unsafe { alloc.free(owned); }
        const msg = "ValidationError: branch target type mismatch";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmModuleHandle{ raw: null, bytecode: [], orig_bytecode: [], use_classic: false };
    }
    let orig_copy: []u8 = [];
    if (bytes.len > 0) {
        const copy_opt = unsafe { alloc.alloc(u8, bytes.len) } catch null;
        if (c := copy_opt) {
            @memcpy(c, bytes);
            orig_copy = c;
        }
    }
    return WasmModuleHandle{ raw: mod_opt, bytecode: owned, orig_bytecode: orig_copy, use_classic: used_classic };
}

fn wasmIsWamrBuiltinModName(name: []const u8): bool {
    return name.len == 0 ||
        std.mem.eql(u8, name, "env") ||
        std.mem.eql(u8, name, "wasi_unstable") ||
        std.mem.eql(u8, name, "wasi_snapshot_preview1");
}

struct WasmMovedImpGlobal {
    orig_imp_idx: u32;
    orig_gidx: u32;
    vt: u8;
    heap_idx: i32;
    mutability: u8;
}

struct WasmInstRewriteRes {
    bytes: []u8;
    deferred_start: bool;
    removed_imp_slots: []const u32;
}

fn wasmRewriteInitExprGlobals(
    alloc: std.mem.Allocator,
    data: []const u8,
    start: usize,
    g_map: []const u32,
    out: *OwnedBytes,
): usize? {
    let ip = start;
    let depth: u32 = 1;
    while (ip < data.len && depth > 0) {
        const nxt_opt = wasmStepInstr(data, ip);
        if (nxt_opt == null) return null;
        const nxt = nxt_opt.?;
        const op = data[ip];
        if (op == 0x0b) {
            depth -= 1;
            out.appendSlice(data[ip..nxt]) catch return null;
        } else if (op == 0x23) {
            const gr = wasmReadUleb32(data, ip + 1);
            if (!gr.ok) return null;
            const new_g = if (@as(usize, gr.val) < g_map.len) g_map[gr.val] else gr.val;
            out.appendByte(0x23) catch return null;
            if (!wasmWriteUleb32(alloc, out, new_g)) return null;
        } else {
            out.appendSlice(data[ip..nxt]) catch return null;
        }
        ip = nxt;
    }
    return ip;
}

struct WasmArrayCopyPair {
    dst_type: u32;
    src_type: u32;
}

fn wasmWriteNonNegSleb32(alloc: std.mem.Allocator, out: *OwnedBytes, value: u32): bool {
    let v = value;
    while (true) {
        const byte: u8 = @as(u8, @intCast(v & 0x7f));
        v >>= 7;
        if (v == 0 && (byte & 0x40) == 0) {
            out.appendByte(byte) catch return false;
            return true;
        }
        out.appendByte(byte | 0x80) catch return false;
    }
    return true;
}

// Instantiation-time binary adapter for 3 WAMR 2.4.3 limitations:
// 1. WAMR's check_linked_symbol rejects imported tables/memories whose module_name is not a built-in
//    module ("env", "", "wasi_*"). Rewrite their module_name to "env" after JS import validation.
// 2. WAMR's wasm_instance_new_with_args executes the start function BEFORE populating c_api_func_imports.
//    When a module has both a start section and function imports, defer start via an internal export.
// 3. WAMR's loader shrinks memory to __heap_base (WASM_ENABLE_SHRUNK_MEMORY) and folds multi-page
//    memories into 1 big page when !possible_memory_grow. Inject a 5-byte unexported dummy function
//    containing `memory.size 0; drop` so WAMR sets possible_memory_grow = true and preserves 64KiB pages.
fn wasmRewriteForInstantiate(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    allow_defer_start: bool,
): WasmInstRewriteRes? {
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;

    let sec_type: []const u8 = [];
    let sec_import: []const u8 = [];
    let sec_func: []const u8 = [];
    let sec_table: []const u8 = [];
    let sec_mem: []const u8 = [];
    let sec_tag: []const u8 = [];
    let sec_global: []const u8 = [];
    let sec_export: []const u8 = [];
    let sec_start: []const u8 = [];
    let sec_elem: []const u8 = [];
    let sec_datacount: []const u8 = [];
    let sec_code: []const u8 = [];
    let sec_data: []const u8 = [];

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
            // skip custom sections in internal execution copy
        } else if (sid == 1) {
            sec_type = payload;
        } else if (sid == 2) {
            sec_import = payload;
        } else if (sid == 3) {
            sec_func = payload;
        } else if (sid == 4) {
            sec_table = payload;
        } else if (sid == 5) {
            sec_mem = payload;
        } else if (sid == 6) {
            sec_global = payload;
        } else if (sid == 7) {
            sec_export = payload;
        } else if (sid == 8) {
            sec_start = payload;
        } else if (sid == 9) {
            sec_elem = payload;
        } else if (sid == 10) {
            sec_code = payload;
        } else if (sid == 11) {
            sec_data = payload;
        } else if (sid == 12) {
            sec_datacount = payload;
        } else if (sid == 13) {
            sec_tag = payload;
        } else {
            return null;
        }
    }

    // Inspect Section 2 (Import) for function imports, memory imports, non-builtin table/memory module names,
    // and non-numeric global imports (externref 0x6f, funcref 0x70, v128 0x7b) which WAMR's wasm-c-api
    // interp_link_global does not support.
    let has_func_import: bool = false;
    let imp_func_count: u32 = 0;
    let imp_global_count: u32 = 0;
    let has_mem_import: bool = false;
    let need_builtin_imp_mod: bool = false;
    let moved_globals = ManagedVec<WasmMovedImpGlobal>.init(alloc);
    defer moved_globals.deinit();
    if (sec_import.len > 0) {
        const ic_res = wasmReadUleb32(sec_import, 0);
        if (!ic_res.ok) return null;
        let ip = ic_res.next;
        let ii: u32 = 0;
        while (ii < ic_res.val) : (ii += 1) {
            const ml_res = wasmReadUleb32(sec_import, ip);
            if (!ml_res.ok) return null;
            const m_start = ml_res.next;
            const m_end = m_start + @as(usize, ml_res.val);
            if (m_end > sec_import.len) return null;
            const mod_name = sec_import[m_start..m_end];

            const fl_res = wasmReadUleb32(sec_import, m_end);
            if (!fl_res.ok) return null;
            const f_start = fl_res.next;
            const f_end = f_start + @as(usize, fl_res.val);
            if (f_end >= sec_import.len) return null;

            const kind = sec_import[f_end];
            ip = f_end + 1;

            if (kind == 0) {
                has_func_import = true;
                imp_func_count += 1;
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return null;
                ip = tr.next;
            } else if (kind == 1) {
                if (!wasmIsWamrBuiltinModName(mod_name)) need_builtin_imp_mod = true;
                if (ip >= sec_import.len) return null;
                const et = sec_import[ip];
                ip += 1;
                if (et == 0x63 || et == 0x64) {
                    const nxt = wasmSkipSleb(sec_import, ip);
                    if (nxt == null) return null;
                    ip = nxt.?;
                }
                const fl = wasmReadUleb32(sec_import, ip);
                if (!fl.ok) return null;
                ip = fl.next;
                const mn = wasmReadUleb32(sec_import, ip);
                if (!mn.ok) return null;
                ip = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(sec_import, ip);
                    if (!mx.ok) return null;
                    ip = mx.next;
                }
            } else if (kind == 2) {
                has_mem_import = true;
                if (!wasmIsWamrBuiltinModName(mod_name)) need_builtin_imp_mod = true;
                const fl = wasmReadUleb32(sec_import, ip);
                if (!fl.ok) return null;
                ip = fl.next;
                const mn = wasmReadUleb32(sec_import, ip);
                if (!mn.ok) return null;
                ip = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(sec_import, ip);
                    if (!mx.ok) return null;
                    ip = mx.next;
                }
            } else if (kind == 3) {
                if (ip >= sec_import.len) return null;
                const vt = sec_import[ip];
                let eff_vt: u8 = vt;
                ip += 1;
                let g_heap_idx: i32 = -1;
                if (vt == 0x63 || vt == 0x64) {
                    let gvt = WasmVt{ kind: 0, idx: 0 };
                    const nxt = wasmReadVt(sec_import, ip - 1, &gvt);
                    if (nxt == null) return null;
                    ip = nxt.?;
                    if (gvt.idx == -17 || gvt.idx == -14) {
                        eff_vt = 0x6f;
                    } else if (gvt.idx == -16) {
                        if (vt == 0x63 || (sec_code.len == 0 && sec_global.len == 0 && sec_table.len == 0 && sec_elem.len == 0)) {
                            eff_vt = 0x70;
                        }
                    } else if (gvt.idx >= 0) {
                        g_heap_idx = gvt.idx;
                    }
                }
                if (ip >= sec_import.len) return null;
                const mut_b = sec_import[ip];
                ip += 1;
                let can_move_nonnull_ref: bool = false;
                if (eff_vt == 0x64 && g_heap_idx >= 0 && sec_func.len > 0) {
                    const fcr_check = wasmReadUleb32(sec_func, 0);
                    if (fcr_check.ok) {
                        let fp_check = fcr_check.next;
                        let fi_check: u32 = 0;
                        while (fi_check < fcr_check.val) : (fi_check += 1) {
                            const ftr = wasmReadUleb32(sec_func, fp_check);
                            if (!ftr.ok) break;
                            if (ftr.val == @as(u32, @intCast(g_heap_idx))) {
                                can_move_nonnull_ref = true;
                                break;
                            }
                            fp_check = ftr.next;
                        }
                    }
                }
                if (eff_vt == 0x64 && g_heap_idx >= 0 && !can_move_nonnull_ref && sec_code.len == 0 && sec_global.len == 0 && sec_table.len == 0 && sec_elem.len == 0) {
                    eff_vt = 0x63;
                }
                if (eff_vt == 0x6f || eff_vt == 0x70 || eff_vt == 0x7b || (eff_vt == 0x63 && g_heap_idx >= 0) || can_move_nonnull_ref) {
                    moved_globals.push(WasmMovedImpGlobal{
                        orig_imp_idx: ii,
                        orig_gidx: imp_global_count,
                        vt: eff_vt,
                        heap_idx: g_heap_idx,
                        mutability: mut_b,
                    }) catch return null;
                }
                imp_global_count += 1;
            } else if (kind == 4) {
                if (ip >= sec_import.len) return null;
                ip += 1;
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return null;
                ip = tr.next;
            } else {
                return null;
            }
        }
    }

    let has_defined_mem: bool = false;
    if (sec_mem.len > 0) {
        const mc_res = wasmReadUleb32(sec_mem, 0);
        if (mc_res.ok && mc_res.val > 0) has_defined_mem = true;
    }

    // Check if Section 1 contains only standard 0x60 func types (safe to append a void->void type)
    let type_sec_standard: bool = true;
    let orig_type_count: u32 = 0;
    let type_body_start: usize = 0;
    if (sec_type.len > 0) {
        const tc_res = wasmReadUleb32(sec_type, 0);
        if (!tc_res.ok) {
            type_sec_standard = false;
        } else {
            orig_type_count = tc_res.val;
            type_body_start = tc_res.next;
            let tp = tc_res.next;
            let ti: u32 = 0;
            while (ti < orig_type_count) : (ti += 1) {
                if (tp >= sec_type.len || sec_type[tp] != 0x60) {
                    type_sec_standard = false;
                    break;
                }
                tp += 1;
                const pc = wasmReadUleb32(sec_type, tp);
                if (!pc.ok) { type_sec_standard = false; break; }
                tp = pc.next;
                let pi: u32 = 0;
                while (pi < pc.val) : (pi += 1) {
                    if (tp >= sec_type.len) { type_sec_standard = false; break; }
                    const vt = sec_type[tp];
                    tp += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(sec_type, tp);
                        if (nxt == null) { type_sec_standard = false; break; }
                        tp = nxt.?;
                    }
                }
                if (!type_sec_standard) break;
                const rc = wasmReadUleb32(sec_type, tp);
                if (!rc.ok) { type_sec_standard = false; break; }
                tp = rc.next;
                let ri: u32 = 0;
                while (ri < rc.val) : (ri += 1) {
                    if (tp >= sec_type.len) { type_sec_standard = false; break; }
                    const vt = sec_type[tp];
                    tp += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(sec_type, tp);
                        if (nxt == null) { type_sec_standard = false; break; }
                        tp = nxt.?;
                    }
                }
                if (!type_sec_standard) break;
            }
        }
    }

    // Scan Section 10 (Code) for array.copy (0xfb 0x11)
    let ac_pairs: [16]WasmArrayCopyPair = [ WasmArrayCopyPair{ dst_type: 0, src_type: 0 }; 16 ];
    let ac_count: usize = 0;
    if (sec_code.len > 0) {
        const cc_scan = wasmReadUleb32(sec_code, 0);
        if (cc_scan.ok) {
            let sp = cc_scan.next;
            let si: u32 = 0;
            while (si < cc_scan.val && sp < sec_code.len) : (si += 1) {
                const bl_r = wasmReadUleb32(sec_code, sp);
                if (!bl_r.ok) break;
                const bs = bl_r.next;
                const be = bs + @as(usize, bl_r.val);
                if (be > sec_code.len) break;
                const cs_opt = wasmSkipBodyLocals(sec_code[bs..be]);
                if (cs := cs_opt) {
                    let ip = bs + cs;
                    while (ip < be) {
                        const nxt_opt = wasmStepInstr(sec_code[0..be], ip);
                        if (nxt_opt == null) break;
                        if (sec_code[ip] == 0xfb) {
                            const sr = wasmReadUleb32(sec_code[0..be], ip + 1);
                            if (sr.ok && sr.val == 0x11) {
                                const r1 = wasmReadUleb32(sec_code[0..be], sr.next);
                                if (r1.ok) {
                                    const r2 = wasmReadUleb32(sec_code[0..be], r1.next);
                                    if (r2.ok) {
                                        let found_p: bool = false;
                                        let pi: usize = 0;
                                        while (pi < ac_count) : (pi += 1) {
                                            if (ac_pairs[pi].dst_type == r1.val && ac_pairs[pi].src_type == r2.val) {
                                                found_p = true;
                                                break;
                                            }
                                        }
                                        if (!found_p && ac_count < 16) {
                                            ac_pairs[ac_count] = WasmArrayCopyPair{ dst_type: r1.val, src_type: r2.val };
                                            ac_count += 1;
                                        }
                                    }
                                }
                            }
                        }
                        ip = nxt_opt.?;
                    }
                }
                sp = be;
            }
        }
    }

    const tc_any = if (sec_type.len > 0) wasmReadUleb32(sec_type, 0) else WasmUlebRes{ ok: false, val: 0, next: 0 };
    const need_defer_start: bool = allow_defer_start && sec_start.len > 0 && has_func_import;
    const need_mem_size_guard: bool = (has_defined_mem || has_mem_import) && type_sec_standard;
    const need_array_copy_guard: bool = ac_count > 0 && tc_any.ok;
    const need_moved_globals: bool = moved_globals.items.len > 0;

    if (!need_builtin_imp_mod && !need_defer_start && !need_mem_size_guard && !need_array_copy_guard && !need_moved_globals) {
        return null;
    }

    let g_map = ManagedVec<u32>.init(alloc);
    defer g_map.deinit();
    let is_moved_g = ManagedVec<bool>.init(alloc);
    defer is_moved_g.deinit();
    let removed_imp_slots_list = ManagedVec<u32>.init(alloc);
    let removed_owned: bool = false;
    defer if (!removed_owned) removed_imp_slots_list.deinit();
    if (need_moved_globals) {
        let ig_i: usize = 0;
        while (ig_i < @as(usize, imp_global_count)) : (ig_i += 1) {
            g_map.push(0) catch return null;
            is_moved_g.push(false) catch return null;
        }
        for (mg of moved_globals.items) {
            is_moved_g.items[@as(usize, mg.orig_gidx)] = true;
            removed_imp_slots_list.push(mg.orig_imp_idx) catch return null;
        }
        let rem_gi: u32 = 0;
        let gi_i: u32 = 0;
        while (gi_i < imp_global_count) : (gi_i += 1) {
            if (!is_moved_g.items[@as(usize, gi_i)]) {
                g_map.items[@as(usize, gi_i)] = rem_gi;
                rem_gi += 1;
            }
        }
        for (mg of moved_globals.items) {
            g_map.items[@as(usize, mg.orig_gidx)] = rem_gi;
            rem_gi += 1;
        }
    }

    const base_type_count: u32 = if (tc_any.ok) tc_any.val else orig_type_count;
    const base_type_body_start: usize = if (tc_any.ok) tc_any.next else type_body_start;
    let orig_fc_total: u32 = 0;
    if (sec_func.len > 0) {
        const fcr0 = wasmReadUleb32(sec_func, 0);
        if (fcr0.ok) orig_fc_total = fcr0.val;
    }
    const extra_mem_fn: u32 = if (need_mem_size_guard) 1 else 0;
    const extra_ac_fn: u32 = if (need_array_copy_guard) @as(u32, @intCast(ac_count)) else 0;
    const first_ac_type_idx: u32 = base_type_count + extra_mem_fn;
    const first_ac_func_idx: u32 = imp_func_count + orig_fc_total + extra_mem_fn;

    let p_elem = OwnedBytes.init(alloc);
    defer p_elem.deinit();
    let deferred_elem_body = OwnedBytes.init(alloc);
    defer deferred_elem_body.deinit();
    let need_elem_init_fn: bool = false;
    if (need_moved_globals && sec_elem.len > 0 && tc_any.ok) {
        const ecr = wasmReadUleb32(sec_elem, 0);
        if (ecr.ok) {
            let elem_ok: bool = true;
            if (!wasmWriteUleb32(alloc, &p_elem, ecr.val)) return null;
            let ep_s = ecr.next;
            let esi: u32 = 0;
            while (esi < ecr.val && ep_s < sec_elem.len) : (esi += 1) {
                const seg_start = ep_s;
                const flr = wasmReadUleb32(sec_elem, ep_s);
                if (!flr.ok) { elem_ok = false; break; }
                const sflags = flr.val;
                ep_s = flr.next;
                const is_active = (sflags & 1) == 0;
                const uses_expr = (sflags & 4) != 0;
                let tbl_idx: u32 = 0;
                if (is_active && (sflags & 2) != 0) {
                    const tr = wasmReadUleb32(sec_elem, ep_s);
                    if (!tr.ok) { elem_ok = false; break; }
                    tbl_idx = tr.val;
                    ep_s = tr.next;
                }
                let off_start: usize = ep_s;
                let off_end: usize = ep_s;
                if (is_active) {
                    while (ep_s < sec_elem.len && sec_elem[ep_s] != 0x0b) {
                        const nxt_i = wasmStepInstr(sec_elem, ep_s);
                        if (nxt_i == null) { elem_ok = false; break; }
                        ep_s = nxt_i.?;
                    }
                    if (!elem_ok || ep_s >= sec_elem.len) { elem_ok = false; break; }
                    off_end = ep_s;
                    ep_s += 1;
                }
                if ((sflags & 3) != 0) {
                    if (uses_expr) {
                        if (ep_s >= sec_elem.len) { elem_ok = false; break; }
                        const rt_b = sec_elem[ep_s];
                        ep_s += 1;
                        if (rt_b == 0x63 || rt_b == 0x64) {
                            const nxt_r = wasmSkipSleb(sec_elem, ep_s);
                            if (nxt_r == null) { elem_ok = false; break; }
                            ep_s = nxt_r.?;
                        }
                    } else {
                        if (ep_s >= sec_elem.len) { elem_ok = false; break; }
                        ep_s += 1;
                    }
                }
                const cnt_r = wasmReadUleb32(sec_elem, ep_s);
                if (!cnt_r.ok) { elem_ok = false; break; }
                ep_s = cnt_r.next;
                if (uses_expr) {
                    p_elem.appendSlice(sec_elem[seg_start..ep_s]) catch return null;
                    let ki: u32 = 0;
                    while (ki < cnt_r.val) : (ki += 1) {
                        const el_start = ep_s;
                        let rewrote_el: bool = false;
                        if (is_active && ep_s < sec_elem.len && sec_elem[ep_s] == 0x23) {
                            const gr = wasmReadUleb32(sec_elem, ep_s + 1);
                            if (gr.ok && gr.next < sec_elem.len && sec_elem[gr.next] == 0x0b) {
                                if (@as(usize, gr.val) < is_moved_g.items.len && is_moved_g.items[@as(usize, gr.val)]) {
                                    for (mg of moved_globals.items) {
                                        if (mg.orig_gidx == gr.val && (mg.vt == 0x6f || mg.vt == 0x70 || (mg.vt == 0x63 && mg.heap_idx >= 0))) {
                                            if (mg.vt == 0x6f) {
                                                const ie: [3]u8 = [ 0xd0, 0x6f, 0x0b ];
                                                p_elem.appendSlice(ie[0..3]) catch return null;
                                            } else if (mg.vt == 0x70) {
                                                const ie: [3]u8 = [ 0xd0, 0x70, 0x0b ];
                                                p_elem.appendSlice(ie[0..3]) catch return null;
                                            } else {
                                                p_elem.appendByte(0xd0) catch return null;
                                                if (!wasmWriteUleb32(alloc, &p_elem, @as(u32, @intCast(mg.heap_idx)))) return null;
                                                p_elem.appendByte(0x0b) catch return null;
                                            }
                                            deferred_elem_body.appendSlice(sec_elem[off_start..off_end]) catch return null;
                                            if (ki > 0) {
                                                deferred_elem_body.appendByte(0x41) catch return null;
                                                if (!wasmWriteSleb32(alloc, &deferred_elem_body, @as(i32, @intCast(ki)))) return null;
                                                deferred_elem_body.appendByte(0x6a) catch return null;
                                            }
                                            deferred_elem_body.appendByte(0x23) catch return null;
                                            if (!wasmWriteUleb32(alloc, &deferred_elem_body, g_map.items[@as(usize, gr.val)])) return null;
                                            deferred_elem_body.appendByte(0x26) catch return null;
                                            if (!wasmWriteUleb32(alloc, &deferred_elem_body, tbl_idx)) return null;
                                            ep_s = gr.next + 1;
                                            rewrote_el = true;
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                        if (!rewrote_el) {
                            while (ep_s < sec_elem.len && sec_elem[ep_s] != 0x0b) {
                                const nxt_i = wasmStepInstr(sec_elem, ep_s);
                                if (nxt_i == null) { elem_ok = false; break; }
                                ep_s = nxt_i.?;
                            }
                            if (!elem_ok || ep_s >= sec_elem.len) { elem_ok = false; break; }
                            ep_s += 1;
                            p_elem.appendSlice(sec_elem[el_start..ep_s]) catch return null;
                        }
                    }
                    if (!elem_ok) break;
                } else {
                    let ki: u32 = 0;
                    while (ki < cnt_r.val) : (ki += 1) {
                        const fr = wasmReadUleb32(sec_elem, ep_s);
                        if (!fr.ok) { elem_ok = false; break; }
                        ep_s = fr.next;
                    }
                    if (!elem_ok) break;
                    p_elem.appendSlice(sec_elem[seg_start..ep_s]) catch return null;
                }
            }
            if (elem_ok && deferred_elem_body.items.len > 0) {
                need_elem_init_fn = true;
            } else {
                p_elem.clearRetainingCapacity();
                deferred_elem_body.clearRetainingCapacity();
            }
        }
    }
    const extra_ei_fn: u32 = if (need_elem_init_fn) 1 else 0;
    const elem_init_type_idx: u32 = base_type_count + extra_mem_fn + extra_ac_fn;
    const elem_init_func_idx: u32 = imp_func_count + orig_fc_total + extra_mem_fn + extra_ac_fn;

    let start_func_idx: u32 = 0;
    if (need_defer_start) {
        const sr = wasmReadUleb32(sec_start, 0);
        if (!sr.ok) return null;
        start_func_idx = sr.val;
    }

    let out = OwnedBytes.init(alloc);
    let out_owned: bool = false;
    defer if (!out_owned) out.deinit();
    out.appendSlice(bytes[0..8]) catch return null;

    // 1. Section 1 (Type)
    if (need_mem_size_guard || need_array_copy_guard || need_elem_init_fn) {
        let p_type = OwnedBytes.init(alloc);
        defer p_type.deinit();
        const add_tc: u32 = extra_mem_fn + extra_ac_fn + extra_ei_fn;
        if (!wasmWriteUleb32(alloc, &p_type, base_type_count + add_tc)) return null;
        if (sec_type.len > base_type_body_start) {
            p_type.appendSlice(sec_type[base_type_body_start..]) catch return null;
        }
        if (need_mem_size_guard) {
            p_type.appendByte(0x60) catch return null;
            p_type.appendByte(0x00) catch return null;
            p_type.appendByte(0x00) catch return null;
        }
        if (need_array_copy_guard) {
            let ai: usize = 0;
            while (ai < ac_count) : (ai += 1) {
                p_type.appendByte(0x60) catch return null;
                p_type.appendByte(0x05) catch return null;
                p_type.appendByte(0x63) catch return null;
                if (!wasmWriteNonNegSleb32(alloc, &p_type, ac_pairs[ai].dst_type)) return null;
                p_type.appendByte(0x7f) catch return null;
                p_type.appendByte(0x63) catch return null;
                if (!wasmWriteNonNegSleb32(alloc, &p_type, ac_pairs[ai].src_type)) return null;
                p_type.appendByte(0x7f) catch return null;
                p_type.appendByte(0x7f) catch return null;
                p_type.appendByte(0x00) catch return null;
            }
        }
        if (need_elem_init_fn) {
            p_type.appendByte(0x60) catch return null;
            p_type.appendByte(0x00) catch return null;
            p_type.appendByte(0x00) catch return null;
        }
        if (!wasmAppendSection(alloc, &out, 1, p_type.items)) return null;
    } else if (sec_type.len > 0) {
        if (!wasmAppendSection(alloc, &out, 1, sec_type)) return null;
    }

    // 2. Section 2 (Import)
    if ((need_builtin_imp_mod || need_moved_globals) && sec_import.len > 0) {
        let p_imp = OwnedBytes.init(alloc);
        defer p_imp.deinit();
        const ic_res = wasmReadUleb32(sec_import, 0);
        if (!ic_res.ok) return null;
        const new_ic: u32 = ic_res.val - @as(u32, @intCast(moved_globals.items.len));
        if (!wasmWriteUleb32(alloc, &p_imp, new_ic)) return null;
        let ip = ic_res.next;
        let ii: u32 = 0;
        let cur_gidx: u32 = 0;
        while (ii < ic_res.val) : (ii += 1) {
            const entry_start = ip;
            const ml_res = wasmReadUleb32(sec_import, ip);
            if (!ml_res.ok) return null;
            const m_start = ml_res.next;
            const m_end = m_start + @as(usize, ml_res.val);
            if (m_end > sec_import.len) return null;
            const mod_name = sec_import[m_start..m_end];

            const fl_res = wasmReadUleb32(sec_import, m_end);
            if (!fl_res.ok) return null;
            const f_start = fl_res.next;
            const f_end = f_start + @as(usize, fl_res.val);
            if (f_end >= sec_import.len) return null;
            const kind = sec_import[f_end];
            ip = f_end + 1;

            let skip_moved_global: bool = false;
            if (kind == 0) {
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return null;
                ip = tr.next;
            } else if (kind == 1) {
                if (ip >= sec_import.len) return null;
                const et = sec_import[ip];
                ip += 1;
                if (et == 0x63 || et == 0x64) {
                    const nxt = wasmSkipSleb(sec_import, ip);
                    if (nxt == null) return null;
                    ip = nxt.?;
                }
                const fl = wasmReadUleb32(sec_import, ip);
                if (!fl.ok) return null;
                ip = fl.next;
                const mn = wasmReadUleb32(sec_import, ip);
                if (!mn.ok) return null;
                ip = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(sec_import, ip);
                    if (!mx.ok) return null;
                    ip = mx.next;
                }
            } else if (kind == 2) {
                const fl = wasmReadUleb32(sec_import, ip);
                if (!fl.ok) return null;
                ip = fl.next;
                const mn = wasmReadUleb32(sec_import, ip);
                if (!mn.ok) return null;
                ip = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(sec_import, ip);
                    if (!mx.ok) return null;
                    ip = mx.next;
                }
            } else if (kind == 3) {
                if (ip >= sec_import.len) return null;
                const vt = sec_import[ip];
                ip += 1;
                if (vt == 0x63 || vt == 0x64) {
                    const nxt = wasmSkipSleb(sec_import, ip);
                    if (nxt == null) return null;
                    ip = nxt.?;
                }
                if (ip >= sec_import.len) return null;
                ip += 1;
                if (need_moved_globals && @as(usize, cur_gidx) < is_moved_g.items.len && is_moved_g.items[@as(usize, cur_gidx)]) {
                    skip_moved_global = true;
                }
                cur_gidx += 1;
            } else if (kind == 4) {
                if (ip >= sec_import.len) return null;
                ip += 1;
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return null;
                ip = tr.next;
            } else {
                return null;
            }

            if (skip_moved_global) continue;
            if ((kind == 1 || kind == 2) && !wasmIsWamrBuiltinModName(mod_name)) {
                const env_s = "env";
                if (!wasmWriteUleb32(alloc, &p_imp, 3)) return null;
                p_imp.appendSlice(env_s) catch return null;
                p_imp.appendSlice(sec_import[m_end..ip]) catch return null;
            } else {
                p_imp.appendSlice(sec_import[entry_start..ip]) catch return null;
            }
        }
        if (!wasmAppendSection(alloc, &out, 2, p_imp.items)) return null;
    } else if (sec_import.len > 0) {
        if (!wasmAppendSection(alloc, &out, 2, sec_import)) return null;
    }

    // 3. Section 3 (Function)
    if (need_mem_size_guard || need_array_copy_guard || need_elem_init_fn) {
        let p_func = OwnedBytes.init(alloc);
        defer p_func.deinit();
        let orig_fc: u32 = 0;
        let f_start: usize = 0;
        if (sec_func.len > 0) {
            const fcr = wasmReadUleb32(sec_func, 0);
            if (!fcr.ok) return null;
            orig_fc = fcr.val;
            f_start = fcr.next;
        }
        const add_fc: u32 = extra_mem_fn + extra_ac_fn + extra_ei_fn;
        if (!wasmWriteUleb32(alloc, &p_func, orig_fc + add_fc)) return null;
        if (sec_func.len > f_start) {
            p_func.appendSlice(sec_func[f_start..]) catch return null;
        }
        if (need_mem_size_guard) {
            if (!wasmWriteUleb32(alloc, &p_func, base_type_count)) return null;
        }
        if (need_array_copy_guard) {
            let ai: u32 = 0;
            while (ai < @as(u32, @intCast(ac_count))) : (ai += 1) {
                if (!wasmWriteUleb32(alloc, &p_func, first_ac_type_idx + ai)) return null;
            }
        }
        if (need_elem_init_fn) {
            if (!wasmWriteUleb32(alloc, &p_func, elem_init_type_idx)) return null;
        }
        if (!wasmAppendSection(alloc, &out, 3, p_func.items)) return null;
    } else if (sec_func.len > 0) {
        if (!wasmAppendSection(alloc, &out, 3, sec_func)) return null;
    }

    // 4. Section 4 (Table)
    if (need_moved_globals && sec_table.len > 0) {
        let p_tbl = OwnedBytes.init(alloc);
        defer p_tbl.deinit();
        let tbl_ok: bool = true;
        const tcr = wasmReadUleb32(sec_table, 0);
        if (!tcr.ok) {
            tbl_ok = false;
        } else {
            if (!wasmWriteUleb32(alloc, &p_tbl, tcr.val)) return null;
            let tp = tcr.next;
            let ti: u32 = 0;
            while (ti < tcr.val && tp < sec_table.len) : (ti += 1) {
                const entry_start = tp;
                let has_init: bool = false;
                if (tp + 1 < sec_table.len && sec_table[tp] == 0x40 && sec_table[tp + 1] == 0x00) {
                    has_init = true;
                    tp += 2;
                }
                if (tp >= sec_table.len) { tbl_ok = false; break; }
                const et = sec_table[tp];
                tp += 1;
                if (et == 0x63 || et == 0x64) {
                    const nxt = wasmSkipSleb(sec_table, tp);
                    if (nxt == null) { tbl_ok = false; break; }
                    tp = nxt.?;
                }
                const fl = wasmReadUleb32(sec_table, tp);
                if (!fl.ok) { tbl_ok = false; break; }
                tp = fl.next;
                const mn = wasmReadUleb32(sec_table, tp);
                if (!mn.ok) { tbl_ok = false; break; }
                tp = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(sec_table, tp);
                    if (!mx.ok) { tbl_ok = false; break; }
                    tp = mx.next;
                }
                p_tbl.appendSlice(sec_table[entry_start..tp]) catch return null;
                if (has_init) {
                    const init_start = tp;
                    let rewrote_init: bool = false;
                    if (tp < sec_table.len && sec_table[tp] == 0x23) {
                        const gr = wasmReadUleb32(sec_table, tp + 1);
                        if (gr.ok && gr.next < sec_table.len && sec_table[gr.next] == 0x0b) {
                            if (@as(usize, gr.val) < is_moved_g.items.len && is_moved_g.items[@as(usize, gr.val)]) {
                                for (mg of moved_globals.items) {
                                    if (mg.orig_gidx == gr.val) {
                                        if (mg.vt == 0x6f) {
                                            const ie: [3]u8 = [ 0xd0, 0x6f, 0x0b ];
                                            p_tbl.appendSlice(ie[0..3]) catch return null;
                                            rewrote_init = true;
                                        } else if (mg.vt == 0x70) {
                                            const ie: [3]u8 = [ 0xd0, 0x70, 0x0b ];
                                            p_tbl.appendSlice(ie[0..3]) catch return null;
                                            rewrote_init = true;
                                        } else if (mg.vt == 0x63 && mg.heap_idx >= 0) {
                                            p_tbl.appendByte(0xd0) catch return null;
                                            if (!wasmWriteUleb32(alloc, &p_tbl, @as(u32, @intCast(mg.heap_idx)))) return null;
                                            p_tbl.appendByte(0x0b) catch return null;
                                            rewrote_init = true;
                                        } else if (mg.vt == 0x64 && mg.heap_idx >= 0) {
                                            let target_fidx: u32 = imp_func_count;
                                            if (sec_func.len > 0) {
                                                const fcr_t = wasmReadUleb32(sec_func, 0);
                                                if (fcr_t.ok) {
                                                    let fp_t = fcr_t.next;
                                                    let fi_t: u32 = 0;
                                                    while (fi_t < fcr_t.val) : (fi_t += 1) {
                                                        const ftr_t = wasmReadUleb32(sec_func, fp_t);
                                                        if (!ftr_t.ok) break;
                                                        if (ftr_t.val == @as(u32, @intCast(mg.heap_idx))) {
                                                            target_fidx = imp_func_count + fi_t;
                                                            break;
                                                        }
                                                        fp_t = ftr_t.next;
                                                    }
                                                }
                                            }
                                            p_tbl.appendByte(0xd2) catch return null;
                                            if (!wasmWriteUleb32(alloc, &p_tbl, target_fidx)) return null;
                                            p_tbl.appendByte(0x0b) catch return null;
                                            rewrote_init = true;
                                        }
                                        break;
                                    }
                                }
                                if (rewrote_init) {
                                    tp = gr.next + 1;
                                }
                            }
                        }
                    }
                    if (!rewrote_init) {
                        while (tp < sec_table.len) {
                            if (sec_table[tp] == 0x0b) {
                                tp += 1;
                                break;
                            }
                            const nxt_i = wasmStepInstr(sec_table, tp);
                            if (nxt_i == null) { tbl_ok = false; break; }
                            tp = nxt_i.?;
                        }
                        if (!tbl_ok) break;
                        p_tbl.appendSlice(sec_table[init_start..tp]) catch return null;
                    }
                }
            }
            if (ti != tcr.val) tbl_ok = false;
        }
        if (tbl_ok) {
            if (!wasmAppendSection(alloc, &out, 4, p_tbl.items)) return null;
        } else {
            if (!wasmAppendSection(alloc, &out, 4, sec_table)) return null;
        }
    } else if (sec_table.len > 0) {
        if (!wasmAppendSection(alloc, &out, 4, sec_table)) return null;
    }

    // 5. Section 5 (Memory)
    if (sec_mem.len > 0) {
        if (!wasmAppendSection(alloc, &out, 5, sec_mem)) return null;
    }

    // 13. Section 13 (Tag - Exception Handling, sits between Memory and Global)
    if (sec_tag.len > 0) {
        if (!wasmAppendSection(alloc, &out, 13, sec_tag)) return null;
    }

    // 6. Section 6 (Global)
    if (need_moved_globals) {
        let p_glob = OwnedBytes.init(alloc);
        defer p_glob.deinit();
        let orig_gc: u32 = 0;
        let g_start: usize = 0;
        if (sec_global.len > 0) {
            const gcr = wasmReadUleb32(sec_global, 0);
            if (!gcr.ok) return null;
            orig_gc = gcr.val;
            g_start = gcr.next;
        }
        if (!wasmWriteUleb32(alloc, &p_glob, orig_gc + @as(u32, @intCast(moved_globals.items.len)))) return null;
        for (mg of moved_globals.items) {
            p_glob.appendByte(mg.vt) catch return null;
            if ((mg.vt == 0x63 || mg.vt == 0x64) && mg.heap_idx >= 0) {
                if (!wasmWriteUleb32(alloc, &p_glob, @as(u32, @intCast(mg.heap_idx)))) return null;
            }
            p_glob.appendByte(mg.mutability) catch return null;
            if (mg.vt == 0x6f) {
                const init_ext: [3]u8 = [ 0xd0, 0x6f, 0x0b ];
                p_glob.appendSlice(init_ext[0..3]) catch return null;
            } else if (mg.vt == 0x70) {
                const init_fn: [3]u8 = [ 0xd0, 0x70, 0x0b ];
                p_glob.appendSlice(init_fn[0..3]) catch return null;
            } else if (mg.vt == 0x63 && mg.heap_idx >= 0) {
                p_glob.appendByte(0xd0) catch return null;
                if (!wasmWriteUleb32(alloc, &p_glob, @as(u32, @intCast(mg.heap_idx)))) return null;
                p_glob.appendByte(0x0b) catch return null;
            } else if (mg.vt == 0x64 && mg.heap_idx >= 0) {
                let target_fidx: u32 = imp_func_count;
                if (sec_func.len > 0) {
                    const fcr_init = wasmReadUleb32(sec_func, 0);
                    if (fcr_init.ok) {
                        let fp_init = fcr_init.next;
                        let fi_init: u32 = 0;
                        while (fi_init < fcr_init.val) : (fi_init += 1) {
                            const ftr = wasmReadUleb32(sec_func, fp_init);
                            if (!ftr.ok) break;
                            if (ftr.val == @as(u32, @intCast(mg.heap_idx))) {
                                target_fidx = imp_func_count + fi_init;
                                break;
                            }
                            fp_init = ftr.next;
                        }
                    }
                }
                p_glob.appendByte(0xd2) catch return null;
                if (!wasmWriteUleb32(alloc, &p_glob, target_fidx)) return null;
                p_glob.appendByte(0x0b) catch return null;
            } else {
                const init_v128: [19]u8 = [ 0xfd, 0x0c, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x0b ];
                p_glob.appendSlice(init_v128[0..19]) catch return null;
            }
        }
        if (sec_global.len > g_start) {
            let gp = g_start;
            let gi: u32 = 0;
            while (gi < orig_gc) : (gi += 1) {
                const ts = gp;
                if (gp >= sec_global.len) return null;
                const vt = sec_global[gp];
                gp += 1;
                if (vt == 0x63 || vt == 0x64) {
                    const nxt = wasmSkipSleb(sec_global, gp);
                    if (nxt == null) return null;
                    gp = nxt.?;
                }
                if (gp >= sec_global.len) return null;
                gp += 1;
                p_glob.appendSlice(sec_global[ts..gp]) catch return null;
                const next_gp = wasmRewriteInitExprGlobals(alloc, sec_global, gp, g_map.items, &p_glob);
                if (next_gp == null) return null;
                gp = next_gp.?;
            }
        }
        if (!wasmAppendSection(alloc, &out, 6, p_glob.items)) return null;
    } else if (sec_global.len > 0) {
        if (!wasmAppendSection(alloc, &out, 6, sec_global)) return null;
    }

    // 7. Section 7 (Export)
    if (need_defer_start || need_moved_globals || need_elem_init_fn) {
        let p_exp = OwnedBytes.init(alloc);
        defer p_exp.deinit();
        let orig_ec: u32 = 0;
        let e_start: usize = 0;
        if (sec_export.len > 0) {
            const ecr = wasmReadUleb32(sec_export, 0);
            if (!ecr.ok) return null;
            orig_ec = ecr.val;
            e_start = ecr.next;
        }
        let extra_ref_exp: u32 = 0;
        if (need_moved_globals) {
            for (mg of moved_globals.items) {
                if (mg.vt == 0x6f || mg.vt == 0x70 || mg.vt == 0x7b || mg.vt == 0x63 || mg.vt == 0x64) extra_ref_exp += 1;
            }
        }
        const add_ec: u32 = (if (need_defer_start) @as(u32, 1) else @as(u32, 0)) + extra_ref_exp + extra_ei_fn;
        if (!wasmWriteUleb32(alloc, &p_exp, orig_ec + add_ec)) return null;
        if (sec_export.len > e_start) {
            if (need_moved_globals) {
                let ep = e_start;
                let ei: u32 = 0;
                while (ei < orig_ec) : (ei += 1) {
                    const nl = wasmReadUleb32(sec_export, ep);
                    if (!nl.ok) return null;
                    const ne = nl.next + @as(usize, nl.val);
                    if (ne >= sec_export.len) return null;
                    const ek = sec_export[ne];
                    const idx_r = wasmReadUleb32(sec_export, ne + 1);
                    if (!idx_r.ok) return null;
                    p_exp.appendSlice(sec_export[ep .. ne + 1]) catch return null;
                    const new_idx = if (ek == 3 && @as(usize, idx_r.val) < g_map.items.len) g_map.items[@as(usize, idx_r.val)] else idx_r.val;
                    if (!wasmWriteUleb32(alloc, &p_exp, new_idx)) return null;
                    ep = idx_r.next;
                }
            } else {
                p_exp.appendSlice(sec_export[e_start..]) catch return null;
            }
        }
        if (need_defer_start) {
            const sname = "__cap_wasm_start_fn__";
            if (!wasmWriteUleb32(alloc, &p_exp, @as(u32, @intCast(sname.len)))) return null;
            p_exp.appendSlice(sname) catch return null;
            p_exp.appendByte(0x00) catch return null;
            if (!wasmWriteUleb32(alloc, &p_exp, start_func_idx)) return null;
        }
        if (need_moved_globals) {
            for (mg of moved_globals.items) {
                if (mg.vt != 0x6f && mg.vt != 0x70 && mg.vt != 0x7b && mg.vt != 0x63 && mg.vt != 0x64) continue;
                let nbuf: [32]u8 = @splat(0);
                const ig_name = std.fmt.bufPrint(&nbuf, "__cap_ig_{d}", .{ mg.orig_gidx }) catch return null;
                if (!wasmWriteUleb32(alloc, &p_exp, @as(u32, @intCast(ig_name.len)))) return null;
                p_exp.appendSlice(ig_name) catch return null;
                p_exp.appendByte(0x03) catch return null;
                if (!wasmWriteUleb32(alloc, &p_exp, g_map.items[@as(usize, mg.orig_gidx)])) return null;
            }
        }
        if (need_elem_init_fn) {
            const einame = "__cap_wasm_elem_init__";
            if (!wasmWriteUleb32(alloc, &p_exp, @as(u32, @intCast(einame.len)))) return null;
            p_exp.appendSlice(einame) catch return null;
            p_exp.appendByte(0x00) catch return null;
            if (!wasmWriteUleb32(alloc, &p_exp, elem_init_func_idx)) return null;
        }
        if (!wasmAppendSection(alloc, &out, 7, p_exp.items)) return null;
    } else if (sec_export.len > 0) {
        if (!wasmAppendSection(alloc, &out, 7, sec_export)) return null;
    }

    // 8. Section 8 (Start) — omitted when deferred!
    if (!need_defer_start && sec_start.len > 0) {
        if (!wasmAppendSection(alloc, &out, 8, sec_start)) return null;
    }

    // 9. Section 9 (Element)
    if (need_elem_init_fn) {
        if (!wasmAppendSection(alloc, &out, 9, p_elem.items)) return null;
    } else if (sec_elem.len > 0) {
        if (!wasmAppendSection(alloc, &out, 9, sec_elem)) return null;
    }

    // 12. Section 12 (DataCount)
    if (sec_datacount.len > 0) {
        if (!wasmAppendSection(alloc, &out, 12, sec_datacount)) return null;
    }

    // 10. Section 10 (Code)
    if (need_mem_size_guard || need_array_copy_guard || need_moved_globals || need_elem_init_fn) {
        let p_code = OwnedBytes.init(alloc);
        defer p_code.deinit();
        let orig_cc: u32 = 0;
        let c_start: usize = 0;
        if (sec_code.len > 0) {
            const ccr = wasmReadUleb32(sec_code, 0);
            if (!ccr.ok) return null;
            orig_cc = ccr.val;
            c_start = ccr.next;
        }
        const add_cc: u32 = extra_mem_fn + extra_ac_fn + extra_ei_fn;
        if (!wasmWriteUleb32(alloc, &p_code, orig_cc + add_cc)) return null;
        if ((need_array_copy_guard || need_moved_globals) && sec_code.len > c_start) {
            let cp = c_start;
            let ci: u32 = 0;
            while (ci < orig_cc && cp < sec_code.len) : (ci += 1) {
                const bl_r = wasmReadUleb32(sec_code, cp);
                if (!bl_r.ok) return null;
                const bs = bl_r.next;
                const be = bs + @as(usize, bl_r.val);
                if (be > sec_code.len) return null;
                cp = be;
                const cs_opt = wasmSkipBodyLocals(sec_code[bs..be]);
                if (cs_opt == null) {
                    if (!wasmWriteUleb32(alloc, &p_code, bl_r.val)) return null;
                    p_code.appendSlice(sec_code[bs..be]) catch return null;
                    continue;
                }
                let new_body = OwnedBytes.init(alloc);
                defer new_body.deinit();
                new_body.appendSlice(sec_code[bs .. bs + cs_opt.?]) catch return null;
                let ip = bs + cs_opt.?;
                while (ip < be) {
                    const nxt_opt = wasmStepInstr(sec_code[0..be], ip);
                    if (nxt_opt == null) return null;
                    const nxt = nxt_opt.?;
                    let replaced: bool = false;
                    if (need_moved_globals && (sec_code[ip] == 0x23 || sec_code[ip] == 0x24)) {
                        const gr = wasmReadUleb32(sec_code[0..be], ip + 1);
                        if (gr.ok && @as(usize, gr.val) < g_map.items.len) {
                            new_body.appendByte(sec_code[ip]) catch return null;
                            if (!wasmWriteUleb32(alloc, &new_body, g_map.items[@as(usize, gr.val)])) return null;
                            replaced = true;
                        }
                    } else if (need_array_copy_guard && sec_code[ip] == 0xfb) {
                        const sr = wasmReadUleb32(sec_code[0..be], ip + 1);
                        if (sr.ok && sr.val == 0x11) {
                            const r1 = wasmReadUleb32(sec_code[0..be], sr.next);
                            if (r1.ok) {
                                const r2 = wasmReadUleb32(sec_code[0..be], r1.next);
                                if (r2.ok) {
                                    let pi: usize = 0;
                                    while (pi < ac_count) : (pi += 1) {
                                        if (ac_pairs[pi].dst_type == r1.val && ac_pairs[pi].src_type == r2.val) {
                                            new_body.appendByte(0x10) catch return null;
                                            if (!wasmWriteUleb32(alloc, &new_body, first_ac_func_idx + @as(u32, @intCast(pi)))) return null;
                                            replaced = true;
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (!replaced) {
                        new_body.appendSlice(sec_code[ip..nxt]) catch return null;
                    }
                    ip = nxt;
                }
                if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(new_body.items.len)))) return null;
                p_code.appendSlice(new_body.items) catch return null;
            }
        } else if (sec_code.len > c_start) {
            p_code.appendSlice(sec_code[c_start..]) catch return null;
        }
        if (need_mem_size_guard) {
            // Body: len=5, 0 locals, memory.size 0 (0x3f 0x00), drop (0x1a), end (0x0b)
            const dummy_body: [6]u8 = [ 0x05, 0x00, 0x3f, 0x00, 0x1a, 0x0b ];
            p_code.appendSlice(dummy_body[0..6]) catch return null;
        }
        if (need_array_copy_guard) {
            let ai: usize = 0;
            while (ai < ac_count) : (ai += 1) {
                let h_body = OwnedBytes.init(alloc);
                defer h_body.deinit();
                // 0 locals
                h_body.appendByte(0x00) catch return null;
                // local.get 0, array.len, local.get 1, i32.lt_u, if 0x40, unreachable, end
                const chk1: [11]u8 = [ 0x20, 0x00, 0xfb, 0x0f, 0x20, 0x01, 0x49, 0x04, 0x40, 0x00, 0x0b ];
                h_body.appendSlice(chk1[0..11]) catch return null;
                // local.get 2, array.len, local.get 3, i32.lt_u, if 0x40, unreachable, end
                const chk2: [11]u8 = [ 0x20, 0x02, 0xfb, 0x0f, 0x20, 0x03, 0x49, 0x04, 0x40, 0x00, 0x0b ];
                h_body.appendSlice(chk2[0..11]) catch return null;
                // local.get 0..4, array.copy dst src, end
                const call_ac: [12]u8 = [ 0x20, 0x00, 0x20, 0x01, 0x20, 0x02, 0x20, 0x03, 0x20, 0x04, 0xfb, 0x11 ];
                h_body.appendSlice(call_ac[0..12]) catch return null;
                if (!wasmWriteUleb32(alloc, &h_body, ac_pairs[ai].dst_type)) return null;
                if (!wasmWriteUleb32(alloc, &h_body, ac_pairs[ai].src_type)) return null;
                h_body.appendByte(0x0b) catch return null;
                if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(h_body.items.len)))) return null;
                p_code.appendSlice(h_body.items) catch return null;
            }
        }
        if (need_elem_init_fn) {
            let ei_body = OwnedBytes.init(alloc);
            defer ei_body.deinit();
            ei_body.appendByte(0x00) catch return null;
            ei_body.appendSlice(deferred_elem_body.items) catch return null;
            ei_body.appendByte(0x0b) catch return null;
            if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(ei_body.items.len)))) return null;
            p_code.appendSlice(ei_body.items) catch return null;
        }
        if (!wasmAppendSection(alloc, &out, 10, p_code.items)) return null;
    } else if (sec_code.len > 0) {
        if (!wasmAppendSection(alloc, &out, 10, sec_code)) return null;
    }

    // 11. Section 11 (Data)
    if (sec_data.len > 0) {
        if (!wasmAppendSection(alloc, &out, 11, sec_data)) return null;
    }

    const res_bytes = out.toOwnedSlice() catch return null;
    out_owned = true;
    const rem_slots = if (removed_imp_slots_list.items.len > 0) (removed_imp_slots_list.toOwnedSlice() catch return null) else [];
    removed_owned = true;
    wasmDowngradeRelaxedSimdInPlace(res_bytes);
    return WasmInstRewriteRes{
        bytes: res_bytes,
        deferred_start: need_defer_start,
        removed_imp_slots: rem_slots,
    };
}

pub fn wasmInstantiateModule(mod: WasmModuleHandle, stack_size: u32, heap_size: u32, err_out: []u8): WasmInstanceHandle {
    const m = mod.raw;
    if (m == null) return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };

    const uc = mod.use_classic;
    const alloc = std.heap.c_allocator;
    let active_mod: *WASMModuleCommon = m.?;
    let is_aux: bool = false;
    let aux_bytes: []u8 = [];

    if (mod.orig_bytecode.len > 0) {
        const rw_opt = wasmRewriteForInstantiate(alloc, mod.orig_bytecode, false);
        if (rw := rw_opt) {
            if (rw.removed_imp_slots.len > 0) unsafe { alloc.free(rw.removed_imp_slots); }
            let rw_err: [128]u8 = @splat(0);
            const loaded = wasmRtLoadMod(rw.bytes.ptr, @as(u32, @intCast(rw.bytes.len)), unsafe { @ptrCast(&rw_err[0]) }, 128, uc);
            if (lm := loaded) {
                active_mod = lm;
                is_aux = true;
                aux_bytes = rw.bytes;
            } else {
                unsafe { alloc.free(rw.bytes); }
            }
        }
    }

    let has_export_table: bool = false;
    const exp_cnt = wasmRtGetExportCount(active_mod, uc);
    let eci: i32 = 0;
    while (eci < exp_cnt) : (eci += 1) {
        let et = WasmExportT{ name: null, kind: 0, type_ptr: null };
        wasmRtGetExportType(active_mod, eci, &et, uc);
        if (et.kind == WASM_KIND_TABLE || et.kind == WASM_KIND_MEMORY) {
            has_export_table = true;
            break;
        }
    }
    if (has_export_table) {
        const store_opt = if (uc) wasmRtClassicStore() else wasmRtStore();
        if (store_ptr := store_opt) {
            let empty_imports = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
            let trap: (*WasmTrapT)? = null;
            let mod_ptr_opt: (*WASMModuleCommon)? = active_mod;
            const prev_ee_t = if (uc) null else unsafe { wasm_runtime_get_exec_env_tls() };
            if (!uc && prev_ee_t != null) {
                unsafe { wasm_runtime_set_exec_env_tls(null); }
            }
            const ci_opt = wasmRtInstanceNewWithArgs(store_ptr, &mod_ptr_opt, &empty_imports, &trap, stack_size, heap_size, uc);
            if (!uc && prev_ee_t != null) {
                unsafe { wasm_runtime_set_exec_env_tls(prev_ee_t); }
            }
            if (t := trap) {
                let msg_vec = WasmByteVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
                wasmRtTrapMessage(t, &msg_vec, uc);
                const msg_len = if (msg_vec.num_elems > 0) msg_vec.num_elems else msg_vec.size;
                if (msg_vec.data != null && msg_len > 0 && err_out.len > 0) {
                    const src = unsafe { @as([*]const u8!, @ptrCast(msg_vec.data.?)) };
                    const n = @min(msg_len, err_out.len - 1);
                    if (n > 0) {
                        unsafe { @memcpy(err_out[0..n], src[0..n]); }
                        err_out[n] = 0;
                    }
                }
                wasmRtByteVecDelete(&msg_vec, uc);
                wasmRtTrapDelete(t, uc);
            }
            if (ci := ci_opt) {
                if (inst := ci.inst_comm_rt) {
                    const ee_opt = wasmRtCreateExecEnv(inst, stack_size, uc);
                    if (ee_opt != null) {
                        if (is_aux) {
                            wasmRtRegisterAuxModule(inst, active_mod, aux_bytes, uc);
                        }
                        return WasmInstanceHandle{ raw: inst, exec_env: ee_opt, c_inst: ci, use_classic: uc };
                    }
                }
                wasmRtInstanceDelete(ci, uc);
            }
            if (is_aux) {
                wasmRtUnloadMod(active_mod, uc);
                if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
            }
            return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
        }
    }

    const err_len: u32 = @as(u32, @intCast(err_out.len));
    const prev_ee = if (uc) null else unsafe { wasm_runtime_get_exec_env_tls() };
    if (!uc && prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(null); }
    }
    const inst_opt = wasmRtInstantiateRaw(active_mod, stack_size, heap_size, err_out.ptr, err_len, uc);
    if (!uc && prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
    }
    if (inst := inst_opt) {
        const ee_opt = wasmRtCreateExecEnv(inst, stack_size, uc);
        if (ee_opt == null) {
            wasmRtDeinstantiate(inst, uc);
            if (is_aux) {
                wasmRtUnloadMod(active_mod, uc);
                if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
            }
            return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
        }
        if (is_aux) {
            wasmRtRegisterAuxModule(inst, active_mod, aux_bytes, uc);
        }
        return WasmInstanceHandle{ raw: inst, exec_env: ee_opt, c_inst: null, use_classic: uc };
    }
    if (is_aux) {
        wasmRtUnloadMod(active_mod, uc);
        if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
    }
    return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
}

pub fn wasmInstantiateModuleWithImports(
    mod: WasmModuleHandle,
    imports: *const WasmExternVecT,
    stack_size: u32,
    heap_size: u32,
    err_out: []u8,
): WasmInstanceHandle {
    const uc = mod.use_classic;
    const store_opt = if (uc) wasmRtClassicStore() else wasmRtStore();
    if (store_opt == null || mod.raw == null) {
        const msg = "WAMR store not initialized";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
        return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
    }

    const alloc = std.heap.c_allocator;
    let mod_raw: (*WASMModuleCommon)? = mod.raw;
    let is_aux: bool = false;
    let aux_bytes: []u8 = [];
    let deferred_start: bool = false;
    let removed_imp_slots: []const u32 = [];
    defer if (removed_imp_slots.len > 0) unsafe { alloc.free(removed_imp_slots); }

    if (mod.orig_bytecode.len > 0) {
        const san_opt = wasmSanitizeCustomSections(alloc, mod.orig_bytecode);
        defer {
            if (sb := san_opt) {
                unsafe { alloc.free(sb); }
            }
        }
        let src_bytes: []const u8 = mod.orig_bytecode;
        if (sb := san_opt) {
            src_bytes = sb;
        }
        const rw_opt = wasmRewriteForInstantiate(alloc, src_bytes, true);
        if (rw := rw_opt) {
            let rw_err: [128]u8 = @splat(0);
            const loaded = wasmRtLoadMod(rw.bytes.ptr, @as(u32, @intCast(rw.bytes.len)), unsafe { @ptrCast(&rw_err[0]) }, 128, uc);
            if (loaded != null) {
                mod_raw = loaded;
                is_aux = true;
                aux_bytes = rw.bytes;
                deferred_start = rw.deferred_start;
                removed_imp_slots = rw.removed_imp_slots;
            } else {
                unsafe { alloc.free(rw.bytes); }
                if (rw.removed_imp_slots.len > 0) unsafe { alloc.free(rw.removed_imp_slots); }
            }
        }
    }

    let compacted_vec = WasmExternVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
    let compacted_buf: [](*WasmExternT)? = [];
    defer if (compacted_buf.len > 0) unsafe { alloc.free(compacted_buf); }
    let active_imports: *const WasmExternVecT = imports;
    if (removed_imp_slots.len > 0 && imports.data != null) {
        const total_n = imports.num_elems;
        if (total_n > removed_imp_slots.len) {
            const new_n = total_n - removed_imp_slots.len;
            const src_data = unsafe { @as([*](*WasmExternT)?!, @ptrCast(imports.data.?)) };
            compacted_buf = unsafe { alloc.alloc((*WasmExternT)?, new_n) } catch [];
            if (compacted_buf.len == new_n) {
                let dst_i: usize = 0;
                let rem_i: usize = 0;
                let src_i: usize = 0;
                while (src_i < total_n) : (src_i += 1) {
                    if (rem_i < removed_imp_slots.len && @as(usize, removed_imp_slots[rem_i]) == src_i) {
                        rem_i += 1;
                        continue;
                    }
                    if (dst_i < new_n) {
                        compacted_buf[dst_i] = unsafe { src_data[src_i] };
                        dst_i += 1;
                    }
                }
                compacted_vec = WasmExternVecT{
                    size: new_n,
                    data: unsafe { @ptrCast(compacted_buf.ptr) },
                    num_elems: dst_i,
                    size_of_elem: imports.size_of_elem,
                    lock: null,
                };
                active_imports = &compacted_vec;
            }
        } else {
            compacted_vec = WasmExternVecT{
                size: 0,
                data: null,
                num_elems: 0,
                size_of_elem: imports.size_of_elem,
                lock: null,
            };
            active_imports = &compacted_vec;
        }
    }

    let trap: (*WasmTrapT)? = null;
    const prev_ee = if (uc) null else unsafe { wasm_runtime_get_exec_env_tls() };
    if (!uc && prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(null); }
    }
    const ci_opt = wasmRtInstanceNewWithArgs(store_opt.?, &mod_raw, active_imports, &trap, stack_size, heap_size, uc);
    if (!uc && prev_ee != null) {
        unsafe { wasm_runtime_set_exec_env_tls(prev_ee); }
    }
    let copied_err: bool = false;
    if (t := trap) {
        let msg_vec = WasmByteVecT{ size: 0, data: null, num_elems: 0, size_of_elem: 0, lock: null };
        wasmRtTrapMessage(t, &msg_vec, uc);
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
        wasmRtByteVecDelete(&msg_vec, uc);
        wasmRtTrapDelete(t, uc);
    }
    if (ci := ci_opt) {
        const inst_opt = ci.inst_comm_rt;
        if (inst := inst_opt) {
            const ee_opt = wasmRtCreateExecEnv(inst, stack_size, uc);
            if (ee_opt == null) {
                wasmRtInstanceDelete(ci, uc);
                if (is_aux && mod_raw != null) {
                    wasmRtUnloadMod(mod_raw.?, uc);
                    if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
                }
                return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
            }
            if (deferred_start) {
                const start_fn = wasmRtLookupFunction(inst, "__cap_wasm_start_fn__", uc);
                if (start_fn != null) {
                    let dummy_a: [1]WasmValT = [ wasmValI32(0) ];
                    let dummy_r: [1]WasmValT = [ wasmValI32(0) ];
                    const a_ptr: [*]WasmValT! = unsafe { @ptrCast(&dummy_a[0]) };
                    const r_ptr: [*]WasmValT! = unsafe { @ptrCast(&dummy_r[0]) };
                    const prev_ee2 = if (uc) null else unsafe { wasm_runtime_get_exec_env_tls() };
                    const switched2 = !uc && prev_ee2 != null && prev_ee2 != ee_opt.?;
                    if (switched2) {
                        unsafe { wasm_runtime_set_exec_env_tls(null); }
                    }
                    const start_ok = wasmRtCallWasmA(ee_opt.?, start_fn, 0, r_ptr, 0, a_ptr, uc);
                    if (switched2) {
                        unsafe { wasm_runtime_set_exec_env_tls(prev_ee2); }
                    }
                    if (!start_ok) {
                        const exc_opt = wasmRtGetException(inst, uc);
                        if (exc_p := exc_opt) {
                            const exc_s = unsafe { std.mem.span(exc_p) };
                            if (err_out.len > 0 && exc_s.len > 0) {
                                const n = @min(exc_s.len, err_out.len - 1);
                                @memcpy(err_out[0..n], exc_s[0..n]);
                                err_out[n] = 0;
                            }
                        } else if (err_out.len > 0) {
                            const msg = "Exception: start function trapped";
                            const n = @min(msg.len, err_out.len - 1);
                            @memcpy(err_out[0..n], msg[0..n]);
                            err_out[n] = 0;
                        }
                        wasmRtDestroyExecEnv(ee_opt.?, uc);
                        wasmRtInstanceDelete(ci, uc);
                        if (is_aux && mod_raw != null) {
                            wasmRtUnloadMod(mod_raw.?, uc);
                            if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
                        }
                        return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
                    }
                }
            }
            if (is_aux && mod_raw != null) {
                wasmRtRegisterAuxModule(inst, mod_raw.?, aux_bytes, uc);
            }
            return WasmInstanceHandle{ raw: inst, exec_env: ee_opt, c_inst: ci, use_classic: uc };
        }
        wasmRtInstanceDelete(ci, uc);
    }
    if (is_aux && mod_raw != null) {
        wasmRtUnloadMod(mod_raw.?, uc);
        if (aux_bytes.len > 0) unsafe { alloc.free(aux_bytes); }
    }
    if (!copied_err) {
        const msg = "Failed to instantiate WebAssembly module with imports";
        const n = @min(msg.len, err_out.len);
        if (n > 0) @memcpy(err_out[0..n], msg[0..n]);
    }
    return WasmInstanceHandle{ raw: null, exec_env: null, c_inst: null, use_classic: false };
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
    const bytes = unsafe { @as([*]const u8!, @ptrCast(ptr.?)) };
    if (gi.kind == WASM_VALKIND_I32) {
        let b: [4]u8 = [0; 4];
        unsafe { @memcpy(b[0..4], bytes[0..4]); }
        return wasmValI32(std.mem.readInt(i32, &b, .little));
    } else if (gi.kind == WASM_VALKIND_I64) {
        let b: [8]u8 = [0; 8];
        unsafe { @memcpy(b[0..8], bytes[0..8]); }
        return wasmValI64(std.mem.readInt(i64, &b, .little));
    } else if (gi.kind == WASM_VALKIND_F32) {
        let b: [4]u8 = [0; 4];
        unsafe { @memcpy(b[0..4], bytes[0..4]); }
        return wasmValF32(@as(f32, @bitCast(std.mem.readInt(u32, &b, .little))));
    } else if (gi.kind == WASM_VALKIND_F64) {
        let b: [8]u8 = [0; 8];
        unsafe { @memcpy(b[0..8], bytes[0..8]); }
        return wasmValF64(@as(f64, @bitCast(std.mem.readInt(u64, &b, .little))));
    } else if (gi.kind == WASM_VALKIND_EXTERNREF || gi.kind == WASM_VALKIND_FUNCREF || gi.kind == WASM_VALKIND_ANYREF || gi.kind == WASM_VALKIND_I31REF) {
        let b: [8]u8 = [0; 8];
        unsafe { @memcpy(b[0..8], bytes[0..8]); }
        return wasmValRef(gi.kind, @as(usize, @intCast(std.mem.readInt(u64, &b, .little))));
    }
    return wasmValI32(0);
}

pub fn wasmInitGlobalValue(gi: WasmGlobalInstT, val: WasmValT): bool {
    const ptr = gi.global_data;
    if (ptr == null) return false;
    const bytes = unsafe { @as([*]u8!, @ptrCast(ptr.?)) };
    if (gi.kind == WASM_VALKIND_EXTERNREF || gi.kind == WASM_VALKIND_FUNCREF || gi.kind == WASM_VALKIND_ANYREF || gi.kind == WASM_VALKIND_I31REF) {
        let b: [8]u8 = [0; 8];
        std.mem.writeInt(u64, &b, @as(u64, @bitCast(val.of.i64_val)), .little);
        unsafe { @memcpy(bytes[0..8], b[0..8]); }
        return true;
    }
    return wasmWriteGlobalValue(gi, val);
}

pub fn wasmWriteGlobalValue(gi: WasmGlobalInstT, val: WasmValT): bool {
    if (!gi.is_mutable) return false;
    const ptr = gi.global_data;
    if (ptr == null) return false;
    const bytes = unsafe { @as([*]u8!, @ptrCast(ptr.?)) };
    if (gi.kind == WASM_VALKIND_I32) {
        let b: [4]u8 = [0; 4];
        std.mem.writeInt(i32, &b, wasmValAsI32(val), .little);
        unsafe { @memcpy(bytes[0..4], b[0..4]); }
        return true;
    } else if (gi.kind == WASM_VALKIND_I64) {
        let b: [8]u8 = [0; 8];
        std.mem.writeInt(i64, &b, wasmValAsI64(val), .little);
        unsafe { @memcpy(bytes[0..8], b[0..8]); }
        return true;
    } else if (gi.kind == WASM_VALKIND_F32) {
        let b: [4]u8 = [0; 4];
        std.mem.writeInt(u32, &b, @as(u32, @bitCast(wasmValAsF32(val))), .little);
        unsafe { @memcpy(bytes[0..4], b[0..4]); }
        return true;
    } else if (gi.kind == WASM_VALKIND_F64) {
        let b: [8]u8 = [0; 8];
        std.mem.writeInt(u64, &b, @as(u64, @bitCast(wasmValAsF64(val))), .little);
        unsafe { @memcpy(bytes[0..8], b[0..8]); }
        return true;
    } else if (gi.kind == WASM_VALKIND_EXTERNREF || gi.kind == WASM_VALKIND_FUNCREF || gi.kind == WASM_VALKIND_ANYREF || gi.kind == WASM_VALKIND_I31REF) {
        let b: [8]u8 = [0; 8];
        std.mem.writeInt(u64, &b, @as(u64, @bitCast(val.of.i64_val)), .little);
        unsafe { @memcpy(bytes[0..8], b[0..8]); }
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
    is_multi_ret: bool;
    flat_type_idx: u32;
    shim_func_idx: u32;
}

pub struct WasmUleb64Res {
    val: u64;
    next: usize;
    ok: bool;
}

pub fn wasmReadUleb64(bytes: []const u8, start: usize): WasmUleb64Res {
    let val: u64 = 0;
    let shift: u6 = 0;
    let pos = start;
    while (pos < bytes.len) {
        const b = bytes[pos];
        pos += 1;
        val |= @as(u64, b & 0x7f) << shift;
        if ((b & 0x80) == 0) {
            return WasmUleb64Res{ val: val, next: pos, ok: true };
        }
        if (shift >= 63) {
            return WasmUleb64Res{ val: 0, next: pos, ok: false };
        }
        shift += 7;
    }
    return WasmUleb64Res{ val: 0, next: pos, ok: false };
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

fn wasmWriteUleb32(alloc: std.mem.Allocator, out: *OwnedBytes, value: u32): bool {
    let v = value;
    while (true) {
        let b: u8 = @as(u8, @truncate(v & 0x7f));
        v >>= 7;
        if (v != 0) b |= 0x80;
        out.appendByte(b) catch return false;
        if (v == 0) return true;
    }
}

fn wasmAppendSection(alloc: std.mem.Allocator, out: *OwnedBytes, sec_id: u8, payload: []const u8): bool {
    out.appendByte(sec_id) catch return false;
    if (!wasmWriteUleb32(alloc, out, @as(u32, @intCast(payload.len)))) return false;
    out.appendSlice(payload) catch return false;
    return true;
}

fn wasmRewriteCodeBody(
    alloc: std.mem.Allocator,
    body: []const u8,
    imports: []const WasmBinFuncImport,
    extra_imports: u32,
    out_body: *OwnedBytes,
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
    out_body.appendSlice(body[0..pos]) catch return false;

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
                if (imports[idx_res.val].is_v128 || imports[idx_res.val].is_multi_ret) {
                    new_idx = imports[idx_res.val].shim_func_idx;
                }
            } else {
                new_idx = idx_res.val + extra_imports;
            }
            out_body.appendByte(0x10) catch return false;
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
        out_body.appendSlice(body[op_start..pos]) catch return false;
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
    let types = unsafe { alloc.alloc(WasmBinFuncType, orig_type_count) } catch return null;
    defer unsafe { alloc.free(types); }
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
    let imports = unsafe { alloc.alloc(WasmBinFuncImport, num_func_imports) } catch return null;
    defer unsafe { alloc.free(imports); }
    let ip = ic_res.next;
    let ii: u32 = 0;
    let v128_import_count: u32 = 0;
    let mv_import_count: u32 = 0;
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
        let is_mv: bool = false;
        if (has_v) {
            if (ft.results.len > 1) return null;
            if (ft.results.len == 1 && ft.results[0] == 0x7b) {
                need_get_hi = true;
            }
            v128_import_count += 1;
        } else if (ft.results.len > 1 && ft.results.len <= 32) {
            let all_scalar: bool = true;
            for (rt of ft.results) {
                if (rt != 0x7f && rt != 0x7e && rt != 0x7d && rt != 0x7c) {
                    all_scalar = false;
                }
            }
            if (all_scalar) {
                is_mv = true;
                mv_import_count += 1;
            }
        }
        imports[ii] = WasmBinFuncImport{
            mod_name: sec_import[m_start..m_end],
            field_name: sec_import[f_start..f_end],
            type_idx: tidx_res.val,
            is_v128: has_v,
            is_multi_ret: is_mv,
            flat_type_idx: 0,
            shim_func_idx: 0,
        };
    }

    const total_rewritten_imports: u32 = v128_import_count + mv_import_count;
    if (total_rewritten_imports == 0) return null;

    // Parse Section 3 (Function) count
    let orig_defined_count: u32 = 0;
    let func_body_pos: usize = 0;
    if (sec_func.len > 0) {
        const fc_res = wasmReadUleb32(sec_func, 0);
        if (!fc_res.ok) return null;
        orig_defined_count = fc_res.val;
        func_body_pos = fc_res.next;
    }

    const need_mv_helpers: bool = mv_import_count > 0;
    const extra_v128: u32 = if (need_get_hi) @as(u32, 1) else @as(u32, 0);
    const extra_mv: u32 = if (need_mv_helpers) @as(u32, 4) else @as(u32, 0);
    const extra_imports: u32 = extra_v128 + extra_mv;
    const get_hi_func_idx: u32 = num_func_imports;
    const mv_base_func_idx: u32 = num_func_imports + extra_v128;
    const new_defined_base: u32 = num_func_imports + extra_imports;

    // Assign new type indices and shim function indices
    let next_type_idx: u32 = orig_type_count;
    let next_shim_idx: u32 = new_defined_base + orig_defined_count;
    let ki: u32 = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (imports[ki].is_v128 || imports[ki].is_multi_ret) {
            imports[ki].flat_type_idx = next_type_idx;
            next_type_idx += 1;
            imports[ki].shim_func_idx = next_shim_idx;
            next_shim_idx += 1;
        }
    }
    const get_hi_type_idx: u32 = next_type_idx;
    const mv_base_type_idx: u32 = next_type_idx + extra_v128;
    const total_types: u32 = next_type_idx + extra_imports;

    let out = OwnedBytes.init(alloc);
    let out_owned: bool = false;
    defer if (!out_owned) out.deinit();
    out.appendSlice(bytes[0..8]) catch return null;

    // 1. Emit Section 1 (Type)
    let p_type = OwnedBytes.init(alloc);
    defer p_type.deinit();
    if (!wasmWriteUleb32(alloc, &p_type, total_types)) return null;
    p_type.appendSlice(sec_type[tc_res.next..]) catch return null;
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (imports[ki].is_v128) {
            const ft = types[imports[ki].type_idx];
            let flat_pc: u32 = 0;
            for (pt of ft.params) {
                flat_pc += if (pt == 0x7b) @as(u32, 2) else @as(u32, 1);
            }
            p_type.appendByte(0x60) catch return null;
            if (!wasmWriteUleb32(alloc, &p_type, flat_pc)) return null;
            for (pt of ft.params) {
                if (pt == 0x7b) {
                    p_type.appendByte(0x7e) catch return null;
                    p_type.appendByte(0x7e) catch return null;
                } else {
                    p_type.appendByte(pt) catch return null;
                }
            }
            if (ft.results.len == 0) {
                p_type.appendByte(0x00) catch return null;
            } else if (ft.results[0] == 0x7b) {
                p_type.appendByte(0x01) catch return null;
                p_type.appendByte(0x7e) catch return null;
            } else {
                p_type.appendByte(0x01) catch return null;
                p_type.appendByte(ft.results[0]) catch return null;
            }
        } else if (imports[ki].is_multi_ret) {
            const ft = types[imports[ki].type_idx];
            p_type.appendByte(0x60) catch return null;
            if (!wasmWriteUleb32(alloc, &p_type, @as(u32, @intCast(ft.params.len)))) return null;
            p_type.appendSlice(ft.params) catch return null;
            p_type.appendByte(0x00) catch return null; // 0 results
        }
    }
    if (need_get_hi) {
        p_type.appendByte(0x60) catch return null;
        p_type.appendByte(0x00) catch return null;
        p_type.appendByte(0x01) catch return null;
        p_type.appendByte(0x7e) catch return null;
    }
    if (need_mv_helpers) {
        const mv_types: [4]u8 = [ 0x7f, 0x7e, 0x7d, 0x7c ];
        for (mvt of mv_types) {
            p_type.appendByte(0x60) catch return null;
            p_type.appendByte(0x00) catch return null;
            p_type.appendByte(0x01) catch return null;
            p_type.appendByte(mvt) catch return null;
        }
    }
    if (!wasmAppendSection(alloc, &out, 1, p_type.items)) return null;

    // 2. Emit Section 2 (Import)
    let p_imp = OwnedBytes.init(alloc);
    defer p_imp.deinit();
    if (!wasmWriteUleb32(alloc, &p_imp, num_func_imports + extra_imports)) return null;
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        const imp = imports[ki];
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(imp.mod_name.len)))) return null;
        p_imp.appendSlice(imp.mod_name) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(imp.field_name.len)))) return null;
        p_imp.appendSlice(imp.field_name) catch return null;
        p_imp.appendByte(0x00) catch return null;
        const tid = if (imp.is_v128 || imp.is_multi_ret) imp.flat_type_idx else imp.type_idx;
        if (!wasmWriteUleb32(alloc, &p_imp, tid)) return null;
    }
    if (need_get_hi) {
        const mname = "__cap_v128";
        const fname = "get_hi";
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(mname.len)))) return null;
        p_imp.appendSlice(mname) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(fname.len)))) return null;
        p_imp.appendSlice(fname) catch return null;
        p_imp.appendByte(0x00) catch return null;
        if (!wasmWriteUleb32(alloc, &p_imp, get_hi_type_idx)) return null;
    }
    if (need_mv_helpers) {
        const mv_mod = "__cap_mv";
        const mv_names: [4][]const u8 = [ "get_i32", "get_i64", "get_f32", "get_f64" ];
        let mi: u32 = 0;
        while (mi < 4) : (mi += 1) {
            if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(mv_mod.len)))) return null;
            p_imp.appendSlice(mv_mod) catch return null;
            if (!wasmWriteUleb32(alloc, &p_imp, @as(u32, @intCast(mv_names[mi].len)))) return null;
            p_imp.appendSlice(mv_names[mi]) catch return null;
            p_imp.appendByte(0x00) catch return null;
            if (!wasmWriteUleb32(alloc, &p_imp, mv_base_type_idx + mi)) return null;
        }
    }
    if (!wasmAppendSection(alloc, &out, 2, p_imp.items)) return null;

    // 3. Emit Section 3 (Function)
    let p_func = OwnedBytes.init(alloc);
    defer p_func.deinit();
    if (!wasmWriteUleb32(alloc, &p_func, orig_defined_count + total_rewritten_imports)) return null;
    if (sec_func.len > func_body_pos) {
        p_func.appendSlice(sec_func[func_body_pos..]) catch return null;
    }
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (imports[ki].is_v128 || imports[ki].is_multi_ret) {
            if (!wasmWriteUleb32(alloc, &p_func, imports[ki].type_idx)) return null;
        }
    }
    if (!wasmAppendSection(alloc, &out, 3, p_func.items)) return null;

    // 4. Emit Section 7 (Export)
    if (sec_export.len > 0) {
        let p_exp = OwnedBytes.init(alloc);
        defer p_exp.deinit();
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
            p_exp.appendSlice(sec_export[n_start..n_end]) catch return null;
            p_exp.appendByte(ekind) catch return null;
            let new_eidx = eidx_res.val;
            if (ekind == 0x00) {
                if (eidx_res.val >= num_func_imports) {
                    new_eidx = eidx_res.val + extra_imports;
                } else if (imports[eidx_res.val].is_v128 || imports[eidx_res.val].is_multi_ret) {
                    new_eidx = imports[eidx_res.val].shim_func_idx;
                }
            }
            if (!wasmWriteUleb32(alloc, &p_exp, new_eidx)) return null;
        }
        if (!wasmAppendSection(alloc, &out, 7, p_exp.items)) return null;
    }

    // 5. Emit Section 10 (Code)
    let p_code = OwnedBytes.init(alloc);
    defer p_code.deinit();
    if (!wasmWriteUleb32(alloc, &p_code, orig_defined_count + total_rewritten_imports)) return null;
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

            let rw_body = OwnedBytes.init(alloc);
            defer rw_body.deinit();
            if (!wasmRewriteCodeBody(alloc, sec_code[b_start..b_end], imports, extra_imports, &rw_body)) {
                return null;
            }
            if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(rw_body.items.len)))) return null;
            p_code.appendSlice(rw_body.items) catch return null;
        }
    }

    // Append shim function bodies for each v128 or multi-value import
    ki = 0;
    while (ki < num_func_imports) : (ki += 1) {
        if (!imports[ki].is_v128 && !imports[ki].is_multi_ret) continue;
        const ft = types[imports[ki].type_idx];
        let shim = OwnedBytes.init(alloc);
        defer shim.deinit();
        shim.appendByte(0x00) catch return null; // 0 locals
        let pi: u32 = 0;
        while (pi < @as(u32, @intCast(ft.params.len))) : (pi += 1) {
            if (imports[ki].is_v128 && ft.params[pi] == 0x7b) {
                // local.get pi; i64x2.extract_lane 0
                shim.appendByte(0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
                shim.appendByte(0xfd) catch return null;
                shim.appendByte(0x1d) catch return null;
                shim.appendByte(0x00) catch return null;
                // local.get pi; i64x2.extract_lane 1
                shim.appendByte(0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
                shim.appendByte(0xfd) catch return null;
                shim.appendByte(0x1d) catch return null;
                shim.appendByte(0x01) catch return null;
            } else {
                shim.appendByte(0x20) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, pi)) return null;
            }
        }
        // call ki (rewritten host import)
        shim.appendByte(0x10) catch return null;
        if (!wasmWriteUleb32(alloc, &shim, ki)) return null;
        if (imports[ki].is_v128) {
            if (ft.results.len == 1 && ft.results[0] == 0x7b) {
                // i64x2.splat; call get_hi_func_idx; i64x2.replace_lane 1
                shim.appendByte(0xfd) catch return null;
                shim.appendByte(0x12) catch return null;
                shim.appendByte(0x10) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, get_hi_func_idx)) return null;
                shim.appendByte(0xfd) catch return null;
                shim.appendByte(0x1e) catch return null;
                shim.appendByte(0x01) catch return null;
            }
        } else if (imports[ki].is_multi_ret) {
            for (rt of ft.results) {
                const helper_off: u32 = if (rt == 0x7f) @as(u32, 0)
                    else if (rt == 0x7e) @as(u32, 1)
                    else if (rt == 0x7d) @as(u32, 2)
                    else @as(u32, 3);
                shim.appendByte(0x10) catch return null;
                if (!wasmWriteUleb32(alloc, &shim, mv_base_func_idx + helper_off)) return null;
            }
        }
        shim.appendByte(0x0b) catch return null; // end

        if (!wasmWriteUleb32(alloc, &p_code, @as(u32, @intCast(shim.items.len)))) return null;
        p_code.appendSlice(shim.items) catch return null;
    }
    if (!wasmAppendSection(alloc, &out, 10, p_code.items)) return null;

    const result = out.toOwnedSlice() catch return null;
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

pub struct WasmBinaryImport {
    module_name: []const u8;
    name: []const u8;
    kind: u8;
    wamr_index: usize;
    has_max: bool;
    shared: bool;
    is_i64: bool;
    min: u32;
    max: u32;
    val_type: u8;
    heap_type: i32;
    mutability: u8;
}

pub fn wasmParseBinaryImports(alloc: std.mem.Allocator, bytes: []const u8): []WasmBinaryImport {
    if (bytes.len < 8) return [];
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return [];
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return [];
        const payload = bytes[pos .. pos + slen];
        pos += slen;

        if (sid != 2) continue;

        const ic_res = wasmReadUleb32(payload, 0);
        if (!ic_res.ok) return [];
        const count: usize = @as(usize, ic_res.val);
        if (count == 0) return [];
        let list = unsafe { alloc.alloc(WasmBinaryImport, count) } catch return [];
        let ip: usize = ic_res.next;
        let n_func: usize = 0;
        let n_table: usize = 0;
        let n_mem: usize = 0;
        let n_tag: usize = 0;
        let i: usize = 0;
        while (i < count) : (i += 1) {
            const ml_res = wasmReadUleb32(payload, ip);
            if (!ml_res.ok) { unsafe { alloc.free(list); } return []; }
            const m_start = ml_res.next;
            const m_end = m_start + @as(usize, ml_res.val);
            if (m_end > payload.len) { unsafe { alloc.free(list); } return []; }

            const nl_res = wasmReadUleb32(payload, m_end);
            if (!nl_res.ok) { unsafe { alloc.free(list); } return []; }
            const n_start = nl_res.next;
            const n_end = n_start + @as(usize, nl_res.val);
            if (n_end >= payload.len) { unsafe { alloc.free(list); } return []; }

            const kind = payload[n_end];
            ip = n_end + 1;

            let has_max: bool = false;
            let shared: bool = false;
            let is_i64: bool = false;
            let lim_min: u32 = 0;
            let lim_max: u32 = 0;
            let imp_vt: u8 = 0;
            let imp_ht: i32 = 0;
            let imp_mut: u8 = 0;

            if (kind == 0) {
                // func: type_idx
                const t_res = wasmReadUleb32(payload, ip);
                if (!t_res.ok) { unsafe { alloc.free(list); } return []; }
                ip = t_res.next;
                n_func += 1;
            } else if (kind == 1) {
                // table: elem_type, limits
                if (ip >= payload.len) { unsafe { alloc.free(list); } return []; }
                const et = payload[ip];
                ip += 1;
                if (et == 0x63 || et == 0x64) {
                    const nxt = wasmSkipSleb(payload, ip);
                    if (nxt == null) { unsafe { alloc.free(list); } return []; }
                    ip = nxt.?;
                }
                const fl_res = wasmReadUleb32(payload, ip);
                if (!fl_res.ok) { unsafe { alloc.free(list); } return []; }
                ip = fl_res.next;
                has_max = (fl_res.val & 1) != 0;
                is_i64 = (fl_res.val & 4) != 0;
                if (is_i64) {
                    const min64 = wasmReadUleb64(payload, ip);
                    if (!min64.ok) { unsafe { alloc.free(list); } return []; }
                    lim_min = if (min64.val > @as(u64, 0xFFFFFFFF)) @as(u32, 0xFFFFFFFF) else @as(u32, @intCast(min64.val));
                    ip = min64.next;
                    if (has_max) {
                        const max64 = wasmReadUleb64(payload, ip);
                        if (!max64.ok) { unsafe { alloc.free(list); } return []; }
                        lim_max = if (max64.val > @as(u64, 0xFFFFFFFF)) @as(u32, 0xFFFFFFFF) else @as(u32, @intCast(max64.val));
                        ip = max64.next;
                    }
                } else {
                    const min_res = wasmReadUleb32(payload, ip);
                    if (!min_res.ok) { unsafe { alloc.free(list); } return []; }
                    lim_min = min_res.val;
                    ip = min_res.next;
                    if (has_max) {
                        const max_res = wasmReadUleb32(payload, ip);
                        if (!max_res.ok) { unsafe { alloc.free(list); } return []; }
                        lim_max = max_res.val;
                        ip = max_res.next;
                    }
                }
                n_table += 1;
            } else if (kind == 2) {
                // memory: limits
                const fl_res = wasmReadUleb32(payload, ip);
                if (!fl_res.ok) { unsafe { alloc.free(list); } return []; }
                ip = fl_res.next;
                has_max = (fl_res.val & 1) != 0;
                shared = (fl_res.val & 2) != 0;
                is_i64 = (fl_res.val & 4) != 0;
                if (is_i64) {
                    const min64 = wasmReadUleb64(payload, ip);
                    if (!min64.ok) { unsafe { alloc.free(list); } return []; }
                    lim_min = if (min64.val > @as(u64, 0xFFFFFFFF)) @as(u32, 0xFFFFFFFF) else @as(u32, @intCast(min64.val));
                    ip = min64.next;
                    if (has_max) {
                        const max64 = wasmReadUleb64(payload, ip);
                        if (!max64.ok) { unsafe { alloc.free(list); } return []; }
                        lim_max = if (max64.val > @as(u64, 0xFFFFFFFF)) @as(u32, 0xFFFFFFFF) else @as(u32, @intCast(max64.val));
                        ip = max64.next;
                    }
                } else {
                    const min_res = wasmReadUleb32(payload, ip);
                    if (!min_res.ok) { unsafe { alloc.free(list); } return []; }
                    lim_min = min_res.val;
                    ip = min_res.next;
                    if (has_max) {
                        const max_res = wasmReadUleb32(payload, ip);
                        if (!max_res.ok) { unsafe { alloc.free(list); } return []; }
                        lim_max = max_res.val;
                        ip = max_res.next;
                    }
                }
                n_mem += 1;
            } else if (kind == 3) {
                // global: val_type, mutability
                if (ip >= payload.len) { unsafe { alloc.free(list); } return []; }
                const vt = payload[ip];
                imp_vt = vt;
                ip += 1;
                if (vt == 0x63 || vt == 0x64) {
                    let gvt = WasmVt{ kind: 0, idx: 0 };
                    const nxt = wasmReadVt(payload, ip - 1, &gvt);
                    if (nxt == null) { unsafe { alloc.free(list); } return []; }
                    imp_ht = gvt.idx;
                    ip = nxt.?;
                }
                if (ip >= payload.len) { unsafe { alloc.free(list); } return []; }
                imp_mut = payload[ip];
                ip += 1; // mutability
            } else if (kind == 4) {
                // tag: attr, type_idx
                if (ip >= payload.len) { unsafe { alloc.free(list); } return []; }
                ip += 1;
                const t_res = wasmReadUleb32(payload, ip);
                if (!t_res.ok) { unsafe { alloc.free(list); } return []; }
                ip = t_res.next;
                n_tag += 1;
            } else {
                unsafe { alloc.free(list); }
                return [];
            }

            list[i] = WasmBinaryImport{
                module_name: payload[m_start..m_end],
                name: payload[n_start..n_end],
                kind: kind,
                wamr_index: 0,
                has_max: has_max,
                shared: shared,
                is_i64: is_i64,
                min: lim_min,
                max: lim_max,
                val_type: imp_vt,
                heap_type: imp_ht,
                mutability: imp_mut,
            };
        }

        // Compute WAMR reordered index: [funcs, tables, memories, tags, globals]
        let cur_func: usize = 0;
        let cur_table: usize = n_func;
        let cur_mem: usize = n_func + n_table;
        let cur_tag: usize = n_func + n_table + n_mem;
        let cur_global: usize = n_func + n_table + n_mem + n_tag;
        let j: usize = 0;
        while (j < count) : (j += 1) {
            if (list[j].kind == 0) {
                list[j].wamr_index = cur_func;
                cur_func += 1;
            } else if (list[j].kind == 1) {
                list[j].wamr_index = cur_table;
                cur_table += 1;
            } else if (list[j].kind == 2) {
                list[j].wamr_index = cur_mem;
                cur_mem += 1;
            } else if (list[j].kind == 4) {
                list[j].wamr_index = cur_tag;
                cur_tag += 1;
            } else {
                list[j].wamr_index = cur_global;
                cur_global += 1;
            }
        }
        return list;
    }
    return [];
}

pub struct WasmExportLimits {
    is_i64: bool;
    has_max: bool;
    shared: bool;
    min: u64;
    max: u64;
}

pub fn wasmFindExportLimits(bytes: []const u8, export_name: []const u8, expected_kind: u8): WasmExportLimits? {
    if (expected_kind != 1 && expected_kind != 2) return null;
    if (bytes.len < 8) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;

    let imp_count: u32 = 0;
    let sec_table: []const u8 = "";
    let sec_mem: []const u8 = "";
    let found_idx: u32? = null;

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

        if (sid == 2) {
            const ic_res = wasmReadUleb32(payload, 0);
            if (!ic_res.ok) return null;
            let ip: usize = ic_res.next;
            let i: u32 = 0;
            while (i < ic_res.val) : (i += 1) {
                const ml = wasmReadUleb32(payload, ip);
                if (!ml.ok) return null;
                const m_end = ml.next + @as(usize, ml.val);
                if (m_end > payload.len) return null;
                const nl = wasmReadUleb32(payload, m_end);
                if (!nl.ok) return null;
                const n_end = nl.next + @as(usize, nl.val);
                if (n_end >= payload.len) return null;
                const kind = payload[n_end];
                ip = n_end + 1;
                if (kind == expected_kind) imp_count += 1;
                if (kind == 0) {
                    const tr = wasmReadUleb32(payload, ip);
                    if (!tr.ok) return null;
                    ip = tr.next;
                } else if (kind == 1) {
                    if (ip >= payload.len) return null;
                    const et = payload[ip];
                    ip += 1;
                    if (et == 0x63 || et == 0x64) {
                        const nxt = wasmSkipSleb(payload, ip);
                        if (nxt == null) return null;
                        ip = nxt.?;
                    }
                    const fl = wasmReadUleb32(payload, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const has_max = (fl.val & 1) != 0;
                    const is_i64 = (fl.val & 4) != 0;
                    if (is_i64) {
                        const mn = wasmReadUleb64(payload, ip);
                        if (!mn.ok) return null;
                        ip = mn.next;
                        if (has_max) {
                            const mx = wasmReadUleb64(payload, ip);
                            if (!mx.ok) return null;
                            ip = mx.next;
                        }
                    } else {
                        const mn = wasmReadUleb32(payload, ip);
                        if (!mn.ok) return null;
                        ip = mn.next;
                        if (has_max) {
                            const mx = wasmReadUleb32(payload, ip);
                            if (!mx.ok) return null;
                            ip = mx.next;
                        }
                    }
                } else if (kind == 2) {
                    const fl = wasmReadUleb32(payload, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const has_max = (fl.val & 1) != 0;
                    const is_i64 = (fl.val & 4) != 0;
                    if (is_i64) {
                        const mn = wasmReadUleb64(payload, ip);
                        if (!mn.ok) return null;
                        ip = mn.next;
                        if (has_max) {
                            const mx = wasmReadUleb64(payload, ip);
                            if (!mx.ok) return null;
                            ip = mx.next;
                        }
                    } else {
                        const mn = wasmReadUleb32(payload, ip);
                        if (!mn.ok) return null;
                        ip = mn.next;
                        if (has_max) {
                            const mx = wasmReadUleb32(payload, ip);
                            if (!mx.ok) return null;
                            ip = mx.next;
                        }
                    }
                } else if (kind == 3) {
                    if (ip >= payload.len) return null;
                    const vt = payload[ip];
                    ip += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(payload, ip);
                        if (nxt == null) return null;
                        ip = nxt.?;
                    }
                    if (ip >= payload.len) return null;
                    ip += 1;
                } else if (kind == 4) {
                    if (ip >= payload.len) return null;
                    ip += 1;
                    const tr = wasmReadUleb32(payload, ip);
                    if (!tr.ok) return null;
                    ip = tr.next;
                } else {
                    return null;
                }
            }
        } else if (sid == 4) {
            sec_table = payload;
        } else if (sid == 5) {
            sec_mem = payload;
        } else if (sid == 7) {
            const ec = wasmReadUleb32(payload, 0);
            if (!ec.ok) return null;
            let ep: usize = ec.next;
            let i: u32 = 0;
            while (i < ec.val) : (i += 1) {
                const nl = wasmReadUleb32(payload, ep);
                if (!nl.ok) return null;
                const n_start = nl.next;
                const n_end = n_start + @as(usize, nl.val);
                if (n_end >= payload.len) return null;
                const kind = payload[n_end];
                const idx_res = wasmReadUleb32(payload, n_end + 1);
                if (!idx_res.ok) return null;
                ep = idx_res.next;
                if (kind == expected_kind && std.mem.eql(u8, payload[n_start..n_end], export_name)) {
                    found_idx = idx_res.val;
                    break;
                }
            }
        }
    }

    if (found_idx == null) return null;
    const target_idx = found_idx.?;
    if (target_idx < imp_count) return null;
    const def_idx = target_idx - imp_count;

    if (expected_kind == 1) {
        if (sec_table.len == 0) return null;
        const tc = wasmReadUleb32(sec_table, 0);
        if (!tc.ok || def_idx >= tc.val) return null;
        let tp: usize = tc.next;
        let i: u32 = 0;
        while (i <= def_idx) : (i += 1) {
            let has_init_expr = false;
            if (tp + 1 < sec_table.len && sec_table[tp] == 0x40 && sec_table[tp + 1] == 0x00) {
                has_init_expr = true;
                tp += 2;
            }
            if (tp >= sec_table.len) return null;
            const et = sec_table[tp];
            tp += 1;
            if (et == 0x63 || et == 0x64) {
                const nxt = wasmSkipSleb(sec_table, tp);
                if (nxt == null) return null;
                tp = nxt.?;
            }
            const fl = wasmReadUleb32(sec_table, tp);
            if (!fl.ok) return null;
            tp = fl.next;
            const has_max = (fl.val & 1) != 0;
            const shared = (fl.val & 2) != 0;
            const is_i64 = (fl.val & 4) != 0;
            let lim_min: u64 = 0;
            let lim_max: u64 = 0;
            if (is_i64) {
                const mn = wasmReadUleb64(sec_table, tp);
                if (!mn.ok) return null;
                lim_min = mn.val;
                tp = mn.next;
                if (has_max) {
                    const mx = wasmReadUleb64(sec_table, tp);
                    if (!mx.ok) return null;
                    lim_max = mx.val;
                    tp = mx.next;
                }
            } else {
                const mn = wasmReadUleb32(sec_table, tp);
                if (!mn.ok) return null;
                lim_min = @as(u64, mn.val);
                tp = mn.next;
                if (has_max) {
                    const mx = wasmReadUleb32(sec_table, tp);
                    if (!mx.ok) return null;
                    lim_max = @as(u64, mx.val);
                    tp = mx.next;
                }
            }
            if (i == def_idx) {
                return WasmExportLimits{
                    is_i64: is_i64,
                    has_max: has_max,
                    shared: shared,
                    min: lim_min,
                    max: lim_max,
                };
            }
            if (has_init_expr) {
                while (tp < sec_table.len && sec_table[tp] != 0x0b) : (tp += 1) {}
                if (tp >= sec_table.len) return null;
                tp += 1;
            }
        }
        return null;
    }

    if (sec_mem.len == 0) return null;
    const mc = wasmReadUleb32(sec_mem, 0);
    if (!mc.ok || def_idx >= mc.val) return null;
    let mp: usize = mc.next;
    let i: u32 = 0;
    while (i <= def_idx) : (i += 1) {
        const fl = wasmReadUleb32(sec_mem, mp);
        if (!fl.ok) return null;
        mp = fl.next;
        const has_max = (fl.val & 1) != 0;
        const shared = (fl.val & 2) != 0;
        const is_i64 = (fl.val & 4) != 0;
        let lim_min: u64 = 0;
        let lim_max: u64 = 0;
        if (is_i64) {
            const mn = wasmReadUleb64(sec_mem, mp);
            if (!mn.ok) return null;
            lim_min = mn.val;
            mp = mn.next;
            if (has_max) {
                const mx = wasmReadUleb64(sec_mem, mp);
                if (!mx.ok) return null;
                lim_max = mx.val;
                mp = mx.next;
            }
        } else {
            const mn = wasmReadUleb32(sec_mem, mp);
            if (!mn.ok) return null;
            lim_min = @as(u64, mn.val);
            mp = mn.next;
            if (has_max) {
                const mx = wasmReadUleb32(sec_mem, mp);
                if (!mx.ok) return null;
                lim_max = @as(u64, mx.val);
                mp = mx.next;
            }
        }
        if (i == def_idx) {
            return WasmExportLimits{
                is_i64: is_i64,
                has_max: has_max,
                shared: shared,
                min: lim_min,
                max: lim_max,
            };
        }
    }
    return null;
}

pub struct WasmBinaryExport {
    name: []const u8;
    kind: u8;
    index: u32;
}

pub fn wasmParseBinaryExports(alloc: std.mem.Allocator, bytes: []const u8): []WasmBinaryExport {
    if (bytes.len < 8) return [];
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return [];
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return [];
        const payload = bytes[pos .. pos + slen];
        pos += slen;

        if (sid != 7) continue;

        const ec_res = wasmReadUleb32(payload, 0);
        if (!ec_res.ok) return [];
        const count: usize = @as(usize, ec_res.val);
        if (count == 0) return [];
        let list = unsafe { alloc.alloc(WasmBinaryExport, count) } catch return [];
        let ep: usize = ec_res.next;
        let i: usize = 0;
        while (i < count) : (i += 1) {
            const nl_res = wasmReadUleb32(payload, ep);
            if (!nl_res.ok) { unsafe { alloc.free(list); } return []; }
            const n_start = nl_res.next;
            const n_end = n_start + @as(usize, nl_res.val);
            if (n_end >= payload.len) { unsafe { alloc.free(list); } return []; }

            const kind = payload[n_end];
            const idx_res = wasmReadUleb32(payload, n_end + 1);
            if (!idx_res.ok) { unsafe { alloc.free(list); } return []; }
            ep = idx_res.next;

            list[i] = WasmBinaryExport{
                name: payload[n_start..n_end],
                kind: kind,
                index: idx_res.val,
            };
        }
        return list;
    }
    return [];
}

fn wasmSkipValType(bytes: []const u8, start: usize): usize? {
    if (start >= bytes.len) return null;
    const b = bytes[start];
    if (b == 0x63 || b == 0x64) {
        return wasmSkipSleb(bytes, start + 1);
    }
    return start + 1;
}

fn wasmSkipMemArg(bytes: []const u8, start: usize): usize? {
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

fn wasmStepInstr(body: []const u8, start: usize): usize? {
    if (start >= body.len) return null;
    const op = body[start];
    let pos = start + 1;

    if (op == 0x00 || op == 0x01 || op == 0x05 || op == 0x0a || op == 0x0b || op == 0x0f ||
        op == 0x19 || op == 0x1a || op == 0x1b || op == 0xd1 || op == 0xd3 || op == 0xd4 ||
        (op >= 0x45 && op <= 0xc4)) {
        return pos;
    } else if (op == 0x02 || op == 0x03 || op == 0x04 || op == 0x06) {
        return wasmSkipSleb(body, pos);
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
            const nxt = wasmSkipValType(body, pos);
            if (nxt == null) return null;
            pos = nxt.?;
        }
        return pos;
    } else if (op == 0x1f) {
        const bt = wasmSkipSleb(body, pos);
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
        return wasmSkipMemArg(body, pos);
    } else if (op == 0x41 || op == 0x42 || op == 0xd0) {
        return wasmSkipSleb(body, pos);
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
            return wasmSkipSleb(body, pos);
        } else if (sub == 0x18 || sub == 0x19) {
            if (pos >= body.len) return null;
            pos += 1;
            const lr = wasmReadUleb32(body, pos);
            if (!lr.ok) return null;
            const rt1 = wasmSkipSleb(body, lr.next);
            if (rt1 == null) return null;
            return wasmSkipSleb(body, rt1.?);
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
            return wasmSkipMemArg(body, pos);
        } else if (sub >= 0x54 && sub <= 0x5b) {
            const ma = wasmSkipMemArg(body, pos);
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
        return wasmSkipMemArg(body, pos);
    }
    return null;
}

fn wasmSkipBodyLocals(body: []const u8): usize? {
    const lc_res = wasmReadUleb32(body, 0);
    if (!lc_res.ok) return null;
    let pos = lc_res.next;
    let li: u32 = 0;
    while (li < lc_res.val) : (li += 1) {
        const cnt_res = wasmReadUleb32(body, pos);
        if (!cnt_res.ok) return null;
        const vt_nxt = wasmSkipValType(body, cnt_res.next);
        if (vt_nxt == null) return null;
        pos = vt_nxt.?;
    }
    return pos;
}

fn wasmDowngradeRelaxedSimdInPlace(bytes: []u8) {
    if (bytes.len < 8) return;
    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return;
        const sec_end = pos + slen;
        if (sid == 10) {
            const cc_res = wasmReadUleb32(bytes, pos);
            if (!cc_res.ok) return;
            let fp = cc_res.next;
            let fi: u32 = 0;
            while (fi < cc_res.val && fp < sec_end) : (fi += 1) {
                const bl_res = wasmReadUleb32(bytes, fp);
                if (!bl_res.ok) return;
                const b_start = bl_res.next;
                const b_end = b_start + @as(usize, bl_res.val);
                if (b_end > sec_end) return;
                const code_start_opt = wasmSkipBodyLocals(bytes[b_start..b_end]);
                if (cs := code_start_opt) {
                    let ip = b_start + cs;
                    while (ip < b_end) {
                        const nxt_opt = wasmStepInstr(bytes[0..b_end], ip);
                        if (nxt_opt == null) break;
                        const nxt = nxt_opt.?;
                        if (bytes[ip] == 0xfd && nxt == ip + 3) {
                            const sub_r = wasmReadUleb32(bytes[0..b_end], ip + 1);
                            if (sub_r.ok) {
                                const sub = sub_r.val;
                                if (sub == 0x100) {
                                    bytes[ip + 1] = 0x0e;
                                    bytes[ip + 2] = 0x01; // nop
                                } else if (sub == 0x101) {
                                    bytes[ip + 1] = 0xf8;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x102) {
                                    bytes[ip + 1] = 0xf9;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x103) {
                                    bytes[ip + 1] = 0xfc;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x104) {
                                    bytes[ip + 1] = 0xfd;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub >= 0x109 && sub <= 0x10c) {
                                    bytes[ip + 1] = 0x52;
                                    bytes[ip + 2] = 0x01; // nop
                                } else if (sub == 0x10d) {
                                    bytes[ip + 1] = 0xe8;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x10e) {
                                    bytes[ip + 1] = 0xe9;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x10f) {
                                    bytes[ip + 1] = 0xf4;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x110) {
                                    bytes[ip + 1] = 0xf5;
                                    bytes[ip + 2] = 0x01;
                                } else if (sub == 0x111) {
                                    bytes[ip + 1] = 0x82;
                                    bytes[ip + 2] = 0x01;
                                }
                            }
                        }
                        ip = nxt;
                    }
                }
                fp = b_end;
            }
            return;
        }
        pos = sec_end;
    }
}

struct WasmVt {
    kind: u8; // 0 = unknown/any
    idx: i32;
}

struct WasmParsedFuncType {
    is_func: bool;
    params: []WasmVt;
    results: []WasmVt;
}

struct WasmCtrlFrame {
    opcode: u8;
    stack_height: usize;
    unreachable: bool;
    params: []WasmVt;
    results: []WasmVt;
}

fn wasmReadHeapType(bytes: []const u8, pos: usize, nullable: bool, out_vt: *WasmVt): usize? {
    if (pos >= bytes.len) return null;
    let p = pos;
    let result: i64 = 0;
    let shift: u6 = 0;
    while (p < bytes.len) {
        const byte = bytes[p];
        p += 1;
        result |= @as(i64, byte & 0x7f) << shift;
        shift += 7;
        if ((byte & 0x80) == 0) {
            if (shift < 64 && (byte & 0x40) != 0) {
                result |= @as(i64, -1) << shift;
            }
            if (result >= 0) {
                out_vt.* = WasmVt{
                    kind: if (nullable) @as(u8, 0x63) else @as(u8, 0x64),
                    idx: @as(i32, @intCast(result)),
                };
            } else {
                out_vt.* = WasmVt{ kind: bytes[pos], idx: 0 };
            }
            return p;
        }
        if (shift >= 35) return null;
    }
    return null;
}

fn wasmReadVt(bytes: []const u8, pos: usize, out_vt: *WasmVt): usize? {
    if (pos >= bytes.len) return null;
    const b = bytes[pos];
    if (b == 0x63 || b == 0x64) {
        let p = pos + 1;
        let result: i64 = 0;
        let shift: u6 = 0;
        while (p < bytes.len) {
            const byte = bytes[p];
            p += 1;
            result |= @as(i64, byte & 0x7f) << shift;
            shift += 7;
            if ((byte & 0x80) == 0) {
                if (shift < 64 && (byte & 0x40) != 0) {
                    result |= @as(i64, -1) << shift;
                }
                out_vt.* = WasmVt{ kind: b, idx: @as(i32, @intCast(result)) };
                return p;
            }
            if (shift >= 35) return null;
        }
        return null;
    }
    out_vt.* = WasmVt{ kind: b, idx: 0 };
    return pos + 1;
}

fn wasmVtCompat(actual: WasmVt, expected: WasmVt): bool {
    if (actual.kind == 0 || expected.kind == 0) return true;
    if (expected.kind == 0x63 && expected.idx >= 0) {
        // Expected (ref null $idx): reject abstract supertype (funcref 0x70, externref 0x6f, anyref 0x6e, eqref 0x6d, structref 0x6b, arrayref 0x6a)
        if (actual.kind == 0x70 || actual.kind == 0x6f || actual.kind == 0x6e ||
            actual.kind == 0x6d || actual.kind == 0x6b || actual.kind == 0x6a) {
            return false;
        }
    } else if (expected.kind == 0x64 && expected.idx >= 0) {
        // Expected (ref $idx) non-null: reject abstract supertypes and nullable (ref null $idx)
        if (actual.kind == 0x70 || actual.kind == 0x6f || actual.kind == 0x6e ||
            actual.kind == 0x6d || actual.kind == 0x6b || actual.kind == 0x6a ||
            actual.kind == 0x63) {
            return false;
        }
    }
    return true;
}

fn wasmValidateBranchLabelTypes(alloc: std.mem.Allocator, bytes: []const u8): bool {
    if (bytes.len < 8) return true;
    let sec_type: []const u8 = [];
    let sec_import: []const u8 = [];
    let sec_func: []const u8 = [];
    let sec_code: []const u8 = [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return true;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return true;
        const payload = bytes[pos .. pos + slen];
        pos += slen;
        if (sid == 1) sec_type = payload;
        else if (sid == 2) sec_import = payload;
        else if (sid == 3) sec_func = payload;
        else if (sid == 10) sec_code = payload;
    }

    if (sec_code.len == 0 || sec_type.len == 0 || sec_func.len == 0) return true;

    // Quick pre-scan: only run full stack simulation if code contains br_if (0x0d), br_on_null (0xd5), or br_on_cast* (0xfb 0x18/0x19)
    let has_cond_br: bool = false;
    const cc_pre = wasmReadUleb32(sec_code, 0);
    if (!cc_pre.ok) return true;
    let cp_pre = cc_pre.next;
    let fi_pre: u32 = 0;
    while (fi_pre < cc_pre.val && cp_pre < sec_code.len) : (fi_pre += 1) {
        const bl_r = wasmReadUleb32(sec_code, cp_pre);
        if (!bl_r.ok) return true;
        const bs = bl_r.next;
        const be = bs + @as(usize, bl_r.val);
        if (be > sec_code.len) return true;
        const cs_opt = wasmSkipBodyLocals(sec_code[bs..be]);
        if (cs := cs_opt) {
            let ip = bs + cs;
            while (ip < be) {
                const op = sec_code[ip];
                if (op == 0x0d || op == 0xd5) {
                    has_cond_br = true;
                    break;
                }
                if (op == 0xfb) {
                    const sr = wasmReadUleb32(sec_code[0..be], ip + 1);
                    if (sr.ok && (sr.val == 0x18 || sr.val == 0x19)) {
                        has_cond_br = true;
                        break;
                    }
                }
                const nxt = wasmStepInstr(sec_code[0..be], ip);
                if (nxt == null) break;
                ip = nxt.?;
            }
        }
        if (has_cond_br) break;
        cp_pre = be;
    }
    if (!has_cond_br) return true;

    // Parse Section 1 (Types)
    let types = ManagedVec<WasmParsedFuncType>.init(alloc);
    defer {
        for (t of types.items) {
            if (t.params.len > 0) unsafe { alloc.free(t.params); }
            if (t.results.len > 0) unsafe { alloc.free(t.results); }
        }
        types.deinit();
    }
    const tc_r = wasmReadUleb32(sec_type, 0);
    if (!tc_r.ok) return true;
    let tp = tc_r.next;
    let ti: u32 = 0;
    while (ti < tc_r.val && tp < sec_type.len) : (ti += 1) {
        let sub_cnt: u32 = 1;
        if (sec_type[tp] == 0x4e) {
            const rc = wasmReadUleb32(sec_type, tp + 1);
            if (!rc.ok) return true;
            sub_cnt = rc.val;
            tp = rc.next;
        }
        let si: u32 = 0;
        while (si < sub_cnt && tp < sec_type.len) : (si += 1) {
            if (sec_type[tp] == 0x50 || sec_type[tp] == 0x4f) {
                tp += 1;
                const sc = wasmReadUleb32(sec_type, tp);
                if (!sc.ok) return true;
                tp = sc.next;
                let k: u32 = 0;
                while (k < sc.val) : (k += 1) {
                    const sr = wasmReadUleb32(sec_type, tp);
                    if (!sr.ok) return true;
                    tp = sr.next;
                }
            }
            if (tp >= sec_type.len) return true;
            const form = sec_type[tp];
            tp += 1;
            if (form == 0x60) {
                const pc_r = wasmReadUleb32(sec_type, tp);
                if (!pc_r.ok) return true;
                tp = pc_r.next;
                let params: []WasmVt = [];
                if (pc_r.val > 0) {
                    params = unsafe { alloc.alloc(WasmVt, pc_r.val) } catch return true;
                    let pi: u32 = 0;
                    while (pi < pc_r.val) : (pi += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &params[pi]);
                        if (nxt == null) { unsafe { alloc.free(params); } return true; }
                        tp = nxt.?;
                    }
                }
                const rc_r = wasmReadUleb32(sec_type, tp);
                if (!rc_r.ok) { if (params.len > 0) unsafe { alloc.free(params); } return true; }
                tp = rc_r.next;
                let results: []WasmVt = [];
                if (rc_r.val > 0) {
                    results = unsafe { alloc.alloc(WasmVt, rc_r.val) } catch { if (params.len > 0) unsafe { alloc.free(params); } return true; };
                    let ri: u32 = 0;
                    while (ri < rc_r.val) : (ri += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &results[ri]);
                        if (nxt == null) { if (params.len > 0) unsafe { alloc.free(params); } unsafe { alloc.free(results); } return true; }
                        tp = nxt.?;
                    }
                }
                types.push(WasmParsedFuncType{ is_func: true, params: params, results: results }) catch {
                    if (params.len > 0) unsafe { alloc.free(params); }
                    if (results.len > 0) unsafe { alloc.free(results); }
                    return true;
                };
            } else if (form == 0x5f) {
                const fc_r = wasmReadUleb32(sec_type, tp);
                if (!fc_r.ok) return true;
                tp = fc_r.next;
                let fi: u32 = 0;
                while (fi < fc_r.val) : (fi += 1) {
                    let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                    const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                    if (nxt == null || nxt.? >= sec_type.len) return true;
                    tp = nxt.? + 1;
                }
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return true;
            } else if (form == 0x5e) {
                let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                if (nxt == null || nxt.? >= sec_type.len) return true;
                tp = nxt.? + 1;
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return true;
            } else {
                return true;
            }
        }
    }

    // Collect func_type_indices (imports + defined funcs)
    let func_types = ManagedVec<u32>.init(alloc);
    defer func_types.deinit();
    if (sec_import.len > 0) {
        const ic_r = wasmReadUleb32(sec_import, 0);
        if (!ic_r.ok) return true;
        let ip = ic_r.next;
        let ii: u32 = 0;
        while (ii < ic_r.val && ip < sec_import.len) : (ii += 1) {
            const ml = wasmReadUleb32(sec_import, ip);
            if (!ml.ok) return true;
            ip = ml.next + @as(usize, ml.val);
            const fl = wasmReadUleb32(sec_import, ip);
            if (!fl.ok) return true;
            ip = fl.next + @as(usize, fl.val);
            if (ip >= sec_import.len) return true;
            const kind = sec_import[ip];
            ip += 1;
            if (kind == 0) {
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return true;
                ip = tr.next;
                func_types.push(tr.val) catch return true;
            } else if (kind == 1) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null) return true;
                const lfl = wasmReadUleb32(sec_import, nxt.?);
                if (!lfl.ok) return true;
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return true;
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return true;
                    ip = lmx.next;
                }
            } else if (kind == 2) {
                const lfl = wasmReadUleb32(sec_import, ip);
                if (!lfl.ok) return true;
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return true;
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return true;
                    ip = lmx.next;
                }
            } else if (kind == 3) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null || nxt.? >= sec_import.len) return true;
                ip = nxt.? + 1;
            } else if (kind == 4) {
                if (ip >= sec_import.len) return true;
                const tr = wasmReadUleb32(sec_import, ip + 1);
                if (!tr.ok) return true;
                ip = tr.next;
            } else {
                return true;
            }
        }
    }
    const num_imp_funcs = func_types.items.len;
    const fc_r = wasmReadUleb32(sec_func, 0);
    if (!fc_r.ok) return true;
    let fsp = fc_r.next;
    let fsi: u32 = 0;
    while (fsi < fc_r.val) : (fsi += 1) {
        const tr = wasmReadUleb32(sec_func, fsp);
        if (!tr.ok) return true;
        fsp = tr.next;
        func_types.push(tr.val) catch return true;
    }

    // Validate each defined function body
    let cp = cc_pre.next;
    let fi: usize = 0;
    while (fi < cc_pre.val && cp < sec_code.len) : (fi += 1) {
        const bl_r = wasmReadUleb32(sec_code, cp);
        if (!bl_r.ok) return true;
        const bs = bl_r.next;
        const be = bs + @as(usize, bl_r.val);
        if (be > sec_code.len) return true;
        cp = be;

        const gfi = num_imp_funcs + fi;
        if (gfi >= func_types.items.len) continue;
        const ftype_idx = func_types.items[gfi];
        if (ftype_idx >= types.items.len || !types.items[ftype_idx].is_func) continue;
        const ftype = types.items[ftype_idx];

        const cs_opt = wasmSkipBodyLocals(sec_code[bs..be]);
        if (cs_opt == null) continue;
        let ip = bs + cs_opt.?;

        let stack = ManagedVec<WasmVt>.init(alloc);
        defer stack.deinit();
        let ctrls = ManagedVec<WasmCtrlFrame>.init(alloc);
        defer ctrls.deinit();
        ctrls.push(WasmCtrlFrame{
            opcode: 0,
            stack_height: 0,
            unreachable: false,
            params: [],
            results: ftype.results,
        }) catch return true;

        let bail: bool = false;
        while (ip < be && ctrls.items.len > 0 && !bail) {
            const nxt_opt = wasmStepInstr(sec_code[0..be], ip);
            if (nxt_opt == null) { bail = true; break; }
            const nxt = nxt_opt.?;
            const op = sec_code[ip];
            const top_idx = ctrls.items.len - 1;
            const is_unreach = ctrls.items[top_idx].unreachable;

            if (op == 0x00 || op == 0x0c || op == 0x0e || op == 0x0f || op == 0x12 || op == 0x13 || op == 0x15) {
                ctrls.items[top_idx].unreachable = true;
                stack.truncate(ctrls.items[top_idx].stack_height);
            } else if (op == 0x01) {
                // nop
            } else if (op == 0x02 || op == 0x03 || op == 0x04) {
                if (op == 0x04 && !is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                    stack.truncate(stack.items.len - 1);
                }
                let bt_val: i64 = 0;
                let bp = ip + 1;
                let bshift: u6 = 0;
                while (bp < be) {
                    const bb = sec_code[bp];
                    bp += 1;
                    bt_val |= @as(i64, bb & 0x7f) << bshift;
                    bshift += 7;
                    if ((bb & 0x80) == 0) {
                        if (bshift < 64 && (bb & 0x40) != 0) bt_val |= @as(i64, -1) << bshift;
                        break;
                    }
                }
                let b_params: []WasmVt = [];
                let b_results: []WasmVt = [];
                if (bt_val == -64) {
                    // empty 0x40
                } else if (bt_val < 0) {
                    // single valtype: approximate as unknown unless concrete
                } else if (@as(usize, @intCast(bt_val)) < types.items.len && types.items[@as(usize, @intCast(bt_val))].is_func) {
                    b_params = types.items[@as(usize, @intCast(bt_val))].params;
                    b_results = types.items[@as(usize, @intCast(bt_val))].results;
                }
                if (!is_unreach && stack.items.len >= b_params.len) {
                    stack.truncate(stack.items.len - b_params.len);
                }
                const new_h = stack.items.len;
                for (pv of b_params) {
                    stack.push(pv) catch { bail = true; break; };
                }
                ctrls.push(WasmCtrlFrame{
                    opcode: op,
                    stack_height: new_h,
                    unreachable: false,
                    params: b_params,
                    results: b_results,
                }) catch { bail = true; break; };
            } else if (op == 0x05) {
                if (ctrls.items.len > 0) {
                    const cf = ctrls.items[top_idx];
                    stack.truncate(cf.stack_height);
                    for (pv of cf.params) {
                        stack.push(pv) catch { bail = true; break; };
                    }
                    ctrls.items[top_idx].unreachable = false;
                }
            } else if (op == 0x0b) {
                const cf = ctrls.items[top_idx];
                if (!cf.unreachable && stack.items.len >= cf.stack_height + cf.results.len) {
                    const base = stack.items.len - cf.results.len;
                    let ri: usize = 0;
                    while (ri < cf.results.len) : (ri += 1) {
                        if (!wasmVtCompat(stack.items[base + ri], cf.results[ri])) return false;
                    }
                }
                ctrls.truncate(top_idx);
                stack.truncate(cf.stack_height);
                for (rv of cf.results) {
                    stack.push(rv) catch { bail = true; break; };
                }
            } else if (op == 0x0d) {
                // br_if l
                if (!is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                    stack.truncate(stack.items.len - 1);
                }
                const lr = wasmReadUleb32(sec_code[0..be], ip + 1);
                if (lr.ok && @as(usize, lr.val) < ctrls.items.len) {
                    const target = ctrls.items[ctrls.items.len - 1 - @as(usize, lr.val)];
                    const ltypes = if (target.opcode == 0x03) target.params else target.results;
                    if (!is_unreach && stack.items.len >= ctrls.items[top_idx].stack_height + ltypes.len) {
                        const base = stack.items.len - ltypes.len;
                        let li: usize = 0;
                        while (li < ltypes.len) : (li += 1) {
                            stack.items[base + li] = ltypes[li];
                        }
                    }
                }
            } else if (op == 0xd5) {
                // br_on_null l
                if (!is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                    const checked = stack.items[stack.items.len - 1];
                    stack.truncate(stack.items.len - 1);
                    const lr = wasmReadUleb32(sec_code[0..be], ip + 1);
                    if (lr.ok && @as(usize, lr.val) < ctrls.items.len) {
                        const target = ctrls.items[ctrls.items.len - 1 - @as(usize, lr.val)];
                        const ltypes = if (target.opcode == 0x03) target.params else target.results;
                        if (stack.items.len >= ctrls.items[top_idx].stack_height + ltypes.len) {
                            const base = stack.items.len - ltypes.len;
                            let li: usize = 0;
                            while (li < ltypes.len) : (li += 1) {
                                stack.items[base + li] = ltypes[li];
                            }
                        }
                    }
                    let nonnull = checked;
                    if (nonnull.kind == 0x63) nonnull.kind = 0x64;
                    stack.push(nonnull) catch { bail = true; break; };
                }
            } else if (op == 0xd6) {
                // br_on_non_null l
                if (!is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                    stack.truncate(stack.items.len - 1);
                }
            } else if (op == 0xfb) {
                const sr = wasmReadUleb32(sec_code[0..be], ip + 1);
                if (sr.ok && (sr.val == 0x18 || sr.val == 0x19)) {
                    // br_on_cast / br_on_cast_fail
                    const fp = sr.next;
                    if (fp < be) {
                        const lr = wasmReadUleb32(sec_code[0..be], fp + 1);
                        if (lr.ok && @as(usize, lr.val) < ctrls.items.len && !is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                            const flags = sec_code[fp];
                            let rt1 = WasmVt{ kind: 0, idx: 0 };
                            let rt2 = WasmVt{ kind: 0, idx: 0 };
                            const p1 = wasmReadHeapType(sec_code[0..be], lr.next, (flags & 1) != 0, &rt1);
                            if (p1 != null) * = wasmReadHeapType(sec_code[0..be], p1.?, (flags & 2) != 0, &rt2);
                            stack.truncate(stack.items.len - 1);
                            const target = ctrls.items[ctrls.items.len - 1 - @as(usize, lr.val)];
                            const ltypes = if (target.opcode == 0x03) target.params else target.results;
                            if (ltypes.len >= 1 && stack.items.len >= ctrls.items[top_idx].stack_height + (ltypes.len - 1)) {
                                const prefix_len = ltypes.len - 1;
                                const base = stack.items.len - prefix_len;
                                let li: usize = 0;
                                while (li < prefix_len) : (li += 1) {
                                    stack.items[base + li] = ltypes[li];
                                }
                            }
                            const fall_vt = if (sr.val == 0x18) rt1 else rt2;
                            stack.push(fall_vt) catch { bail = true; break; };
                        }
                    }
                } else {
                    bail = true;
                }
            } else if (op == 0x10) {
                // call func_idx
                const fr = wasmReadUleb32(sec_code[0..be], ip + 1);
                if (fr.ok && @as(usize, fr.val) < func_types.items.len) {
                    const cti = func_types.items[@as(usize, fr.val)];
                    if (@as(usize, cti) < types.items.len && types.items[@as(usize, cti)].is_func) {
                        const cft = types.items[@as(usize, cti)];
                        if (!is_unreach && stack.items.len >= ctrls.items[top_idx].stack_height + cft.params.len) {
                            const base = stack.items.len - cft.params.len;
                            let pi: usize = 0;
                            while (pi < cft.params.len) : (pi += 1) {
                                if (!wasmVtCompat(stack.items[base + pi], cft.params[pi])) return false;
                            }
                            stack.truncate(base);
                            for (rv of cft.results) {
                                stack.push(rv) catch { bail = true; break; };
                            }
                        } else {
                            bail = true;
                        }
                    } else {
                        bail = true;
                    }
                } else {
                    bail = true;
                }
            } else if (op == 0x1a) {
                // drop
                if (!is_unreach && stack.items.len > ctrls.items[top_idx].stack_height) {
                    stack.truncate(stack.items.len - 1);
                }
            } else if (op == 0x20 || op == 0x41 || op == 0x42 || op == 0x43 || op == 0x44 || op == 0xd0 || op == 0xd2) {
                // Push 1 value
                let push_vt = WasmVt{ kind: 0, idx: 0 };
                if (op == 0x41) push_vt.kind = 0x7f;
                else if (op == 0x42) push_vt.kind = 0x7e;
                else if (op == 0x43) push_vt.kind = 0x7d;
                else if (op == 0x44) push_vt.kind = 0x7c;
                else if (op == 0xd0) {
                    let ht = WasmVt{ kind: 0, idx: 0 };
                    const p_ht = wasmReadHeapType(sec_code[0..be], ip + 1, true, &ht);
                    if (p_ht != null) push_vt = ht;
                }
                stack.push(push_vt) catch { bail = true; break; };
            } else {
                // For any other instruction we don't model stack delta for, bail on this function cleanly
                bail = true;
            }
            ip = nxt;
        }
    }
    return true;
}

fn wasmVtToValKind(vt: WasmVt, types: []const WasmParsedFuncType): u8 {
    if (vt.kind == 0x7f) return WASM_VALKIND_I32;
    if (vt.kind == 0x7e) return WASM_VALKIND_I64;
    if (vt.kind == 0x7d) return WASM_VALKIND_F32;
    if (vt.kind == 0x7c) return WASM_VALKIND_F64;
    if (vt.kind == 0x7b) return WASM_VALKIND_V128;
    if (vt.kind == 0x70 || vt.kind == 0x73) return WASM_VALKIND_FUNCREF;
    if (vt.kind == 0x6f || vt.kind == 0x72) return WASM_VALKIND_EXTERNREF;
    if (vt.kind == 0x6c) return WASM_VALKIND_I31REF;
    if (vt.kind == 0x6e || vt.kind == 0x6d || vt.kind == 0x6b || vt.kind == 0x6a || vt.kind == 0x71) {
        return WASM_VALKIND_ANYREF;
    }
    if (vt.kind == 0x63 || vt.kind == 0x64) {
        if (vt.idx == -16 || vt.idx == -13) return WASM_VALKIND_FUNCREF;
        if (vt.idx == -17 || vt.idx == -14) return WASM_VALKIND_EXTERNREF;
        if (vt.idx == -20) return WASM_VALKIND_I31REF;
        if (vt.idx >= 0) {
            const ui: usize = @as(usize, @intCast(vt.idx));
            if (ui < types.len && types[ui].is_func) return WASM_VALKIND_FUNCREF;
        }
        return WASM_VALKIND_ANYREF;
    }
    return WASM_VALKIND_ANYREF;
}

pub fn wasmGetFuncSigKindsByIndex(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    func_idx: u32,
    p_kinds: []u8,
    r_kinds: []u8,
): bool {
    if (bytes.len < 8) return false;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return false;

    let sec_type: []const u8 = [];
    let sec_import: []const u8 = [];
    let sec_func: []const u8 = [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return false;
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return false;
        const payload = bytes[pos .. pos + slen];
        pos += slen;
        if (sid == 1) sec_type = payload;
        else if (sid == 2) sec_import = payload;
        else if (sid == 3) sec_func = payload;
    }
    if (sec_type.len == 0) return false;

    let types = ManagedVec<WasmParsedFuncType>.init(alloc);
    defer {
        for (t of types.items) {
            if (t.params.len > 0) unsafe { alloc.free(t.params); }
            if (t.results.len > 0) unsafe { alloc.free(t.results); }
        }
        types.deinit();
    }

    const tc_r = wasmReadUleb32(sec_type, 0);
    if (!tc_r.ok) return false;
    let tp = tc_r.next;
    let ti: u32 = 0;
    while (ti < tc_r.val && tp < sec_type.len) : (ti += 1) {
        let sub_cnt: u32 = 1;
        if (sec_type[tp] == 0x4e) {
            const rc = wasmReadUleb32(sec_type, tp + 1);
            if (!rc.ok) return false;
            sub_cnt = rc.val;
            tp = rc.next;
        }
        let si: u32 = 0;
        while (si < sub_cnt && tp < sec_type.len) : (si += 1) {
            if (sec_type[tp] == 0x50 || sec_type[tp] == 0x4f) {
                tp += 1;
                const sc = wasmReadUleb32(sec_type, tp);
                if (!sc.ok) return false;
                tp = sc.next;
                let k: u32 = 0;
                while (k < sc.val) : (k += 1) {
                    const sr = wasmReadUleb32(sec_type, tp);
                    if (!sr.ok) return false;
                    tp = sr.next;
                }
            }
            if (tp >= sec_type.len) return false;
            const form = sec_type[tp];
            tp += 1;
            if (form == 0x60) {
                const pc_r = wasmReadUleb32(sec_type, tp);
                if (!pc_r.ok) return false;
                tp = pc_r.next;
                let params: []WasmVt = [];
                if (pc_r.val > 0) {
                    params = unsafe { alloc.alloc(WasmVt, pc_r.val) } catch return false;
                    let pi: u32 = 0;
                    while (pi < pc_r.val) : (pi += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &params[pi]);
                        if (nxt == null) { unsafe { alloc.free(params); } return false; }
                        tp = nxt.?;
                    }
                }
                const rc_r = wasmReadUleb32(sec_type, tp);
                if (!rc_r.ok) { if (params.len > 0) unsafe { alloc.free(params); } return false; }
                tp = rc_r.next;
                let results: []WasmVt = [];
                if (rc_r.val > 0) {
                    results = unsafe { alloc.alloc(WasmVt, rc_r.val) } catch { if (params.len > 0) unsafe { alloc.free(params); } return false; };
                    let ri: u32 = 0;
                    while (ri < rc_r.val) : (ri += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &results[ri]);
                        if (nxt == null) { if (params.len > 0) unsafe { alloc.free(params); } unsafe { alloc.free(results); } return false; }
                        tp = nxt.?;
                    }
                }
                types.push(WasmParsedFuncType{ is_func: true, params: params, results: results }) catch {
                    if (params.len > 0) unsafe { alloc.free(params); }
                    if (results.len > 0) unsafe { alloc.free(results); }
                    return false;
                };
            } else if (form == 0x5f) {
                const fc_r = wasmReadUleb32(sec_type, tp);
                if (!fc_r.ok) return false;
                tp = fc_r.next;
                let fi: u32 = 0;
                while (fi < fc_r.val) : (fi += 1) {
                    let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                    const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                    if (nxt == null || nxt.? >= sec_type.len) return false;
                    tp = nxt.? + 1;
                }
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return false;
            } else if (form == 0x5e) {
                let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                if (nxt == null || nxt.? >= sec_type.len) return false;
                tp = nxt.? + 1;
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return false;
            } else {
                return false;
            }
        }
    }

    let func_types = ManagedVec<u32>.init(alloc);
    defer func_types.deinit();
    if (sec_import.len > 0) {
        const ic_r = wasmReadUleb32(sec_import, 0);
        if (!ic_r.ok) return false;
        let ip = ic_r.next;
        let ii: u32 = 0;
        while (ii < ic_r.val && ip < sec_import.len) : (ii += 1) {
            const ml = wasmReadUleb32(sec_import, ip);
            if (!ml.ok) return false;
            ip = ml.next + @as(usize, ml.val);
            const fl = wasmReadUleb32(sec_import, ip);
            if (!fl.ok) return false;
            ip = fl.next + @as(usize, fl.val);
            if (ip >= sec_import.len) return false;
            const kind = sec_import[ip];
            ip += 1;
            if (kind == 0) {
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return false;
                ip = tr.next;
                func_types.push(tr.val) catch return false;
            } else if (kind == 1) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null) return false;
                const lfl = wasmReadUleb32(sec_import, nxt.?);
                if (!lfl.ok) return false;
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return false;
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return false;
                    ip = lmx.next;
                }
            } else if (kind == 2) {
                const lfl = wasmReadUleb32(sec_import, ip);
                if (!lfl.ok) return false;
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return false;
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return false;
                    ip = lmx.next;
                }
            } else if (kind == 3) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null || nxt.? >= sec_import.len) return false;
                ip = nxt.? + 1;
            } else if (kind == 4) {
                if (ip >= sec_import.len) return false;
                const tr = wasmReadUleb32(sec_import, ip + 1);
                if (!tr.ok) return false;
                ip = tr.next;
            } else {
                return false;
            }
        }
    }
    if (sec_func.len > 0) {
        const fc_r = wasmReadUleb32(sec_func, 0);
        if (!fc_r.ok) return false;
        let fsp = fc_r.next;
        let fsi: u32 = 0;
        while (fsi < fc_r.val) : (fsi += 1) {
            const tr = wasmReadUleb32(sec_func, fsp);
            if (!tr.ok) return false;
            fsp = tr.next;
            func_types.push(tr.val) catch return false;
        }
    }

    const fi_u: usize = @as(usize, func_idx);
    if (fi_u >= func_types.items.len) return false;
    const ti_u: usize = @as(usize, func_types.items[fi_u]);
    if (ti_u >= types.items.len || !types.items[ti_u].is_func) return false;
    const ft = types.items[ti_u];
    if (ft.params.len != p_kinds.len || ft.results.len != r_kinds.len) return false;
    let pi: usize = 0;
    while (pi < p_kinds.len) : (pi += 1) {
        p_kinds[pi] = wasmVtToValKind(ft.params[pi], types.items);
    }
    let ri: usize = 0;
    while (ri < r_kinds.len) : (ri += 1) {
        r_kinds[ri] = wasmVtToValKind(ft.results[ri], types.items);
    }
    return true;
}

fn wasmAppendRefVkAscii(alloc: std.mem.Allocator, out: *OwnedBytes, vt: WasmVt, types: []const WasmParsedFuncType): bool {
    const vk = wasmVtToValKind(vt, types);
    const ch: u8 = if (vk == WASM_VALKIND_I32) 'i'
        else if (vk == WASM_VALKIND_I64) 'I'
        else if (vk == WASM_VALKIND_F32) 'f'
        else if (vk == WASM_VALKIND_F64) 'F'
        else if (vk == WASM_VALKIND_V128) 'v'
        else if (vk == WASM_VALKIND_EXTERNREF) 'e'
        else if (vk == WASM_VALKIND_FUNCREF) 'r'
        else if (vk == WASM_VALKIND_I31REF) 'j'
        else 'a';
    out.appendByte(ch) catch return false;
    return true;
}

pub fn wasmGetFuncRefSpecByIndex(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    func_idx: u32,
): []u8 {
    if (bytes.len < 8) return [];
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return [];

    let sec_type: []const u8 = [];
    let sec_import: []const u8 = [];
    let sec_func: []const u8 = [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_res = wasmReadUleb32(bytes, pos);
        if (!slen_res.ok) return [];
        pos = slen_res.next;
        const slen: usize = @as(usize, slen_res.val);
        if (pos + slen > bytes.len) return [];
        const payload = bytes[pos .. pos + slen];
        pos += slen;
        if (sid == 1) sec_type = payload;
        else if (sid == 2) sec_import = payload;
        else if (sid == 3) sec_func = payload;
    }
    if (sec_type.len == 0) return [];

    let types = ManagedVec<WasmParsedFuncType>.init(alloc);
    let type_kinds = OwnedBytes.init(alloc); // 0=func, 1=struct, 2=array
    defer {
        for (t of types.items) {
            if (t.params.len > 0) unsafe { alloc.free(t.params); }
            if (t.results.len > 0) unsafe { alloc.free(t.results); }
        }
        types.deinit();
        type_kinds.deinit();
    }

    const tc_r = wasmReadUleb32(sec_type, 0);
    if (!tc_r.ok) return [];
    let tp = tc_r.next;
    let ti: u32 = 0;
    while (ti < tc_r.val && tp < sec_type.len) : (ti += 1) {
        let sub_cnt: u32 = 1;
        if (sec_type[tp] == 0x4e) {
            const rc = wasmReadUleb32(sec_type, tp + 1);
            if (!rc.ok) return [];
            sub_cnt = rc.val;
            tp = rc.next;
        }
        let si: u32 = 0;
        while (si < sub_cnt && tp < sec_type.len) : (si += 1) {
            if (sec_type[tp] == 0x50 || sec_type[tp] == 0x4f) {
                tp += 1;
                const sc = wasmReadUleb32(sec_type, tp);
                if (!sc.ok) return [];
                tp = sc.next;
                let k: u32 = 0;
                while (k < sc.val) : (k += 1) {
                    const sr = wasmReadUleb32(sec_type, tp);
                    if (!sr.ok) return [];
                    tp = sr.next;
                }
            }
            if (tp >= sec_type.len) return [];
            const form = sec_type[tp];
            tp += 1;
            if (form == 0x60) {
                const pc_r = wasmReadUleb32(sec_type, tp);
                if (!pc_r.ok) return [];
                tp = pc_r.next;
                let params: []WasmVt = [];
                if (pc_r.val > 0) {
                    params = unsafe { alloc.alloc(WasmVt, pc_r.val) } catch return [];
                    let pi: u32 = 0;
                    while (pi < pc_r.val) : (pi += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &params[pi]);
                        if (nxt == null) { unsafe { alloc.free(params); } return []; }
                        tp = nxt.?;
                    }
                }
                const rc_r = wasmReadUleb32(sec_type, tp);
                if (!rc_r.ok) { if (params.len > 0) unsafe { alloc.free(params); } return []; }
                tp = rc_r.next;
                let results: []WasmVt = [];
                if (rc_r.val > 0) {
                    results = unsafe { alloc.alloc(WasmVt, rc_r.val) } catch { if (params.len > 0) unsafe { alloc.free(params); } return []; };
                    let ri: u32 = 0;
                    while (ri < rc_r.val) : (ri += 1) {
                        const nxt = wasmReadVt(sec_type, tp, &results[ri]);
                        if (nxt == null) { if (params.len > 0) unsafe { alloc.free(params); } unsafe { alloc.free(results); } return []; }
                        tp = nxt.?;
                    }
                }
                types.push(WasmParsedFuncType{ is_func: true, params: params, results: results }) catch {
                    if (params.len > 0) unsafe { alloc.free(params); }
                    if (results.len > 0) unsafe { alloc.free(results); }
                    return [];
                };
                type_kinds.appendByte(0) catch return [];
            } else if (form == 0x5f) {
                const fc_r = wasmReadUleb32(sec_type, tp);
                if (!fc_r.ok) return [];
                tp = fc_r.next;
                let fi: u32 = 0;
                while (fi < fc_r.val) : (fi += 1) {
                    let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                    const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                    if (nxt == null || nxt.? >= sec_type.len) return [];
                    tp = nxt.? + 1;
                }
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return [];
                type_kinds.appendByte(1) catch return [];
            } else if (form == 0x5e) {
                let vt_tmp = WasmVt{ kind: 0, idx: 0 };
                const nxt = wasmReadVt(sec_type, tp, &vt_tmp);
                if (nxt == null || nxt.? >= sec_type.len) return [];
                tp = nxt.? + 1;
                types.push(WasmParsedFuncType{ is_func: false, params: [], results: [] }) catch return [];
                type_kinds.appendByte(2) catch return [];
            } else {
                return [];
            }
        }
    }

    let func_types = ManagedVec<u32>.init(alloc);
    defer func_types.deinit();
    if (sec_import.len > 0) {
        const ic_r = wasmReadUleb32(sec_import, 0);
        if (!ic_r.ok) return [];
        let ip = ic_r.next;
        let ii: u32 = 0;
        while (ii < ic_r.val && ip < sec_import.len) : (ii += 1) {
            const ml = wasmReadUleb32(sec_import, ip);
            if (!ml.ok) return [];
            ip = ml.next + @as(usize, ml.val);
            const fl = wasmReadUleb32(sec_import, ip);
            if (!fl.ok) return [];
            ip = fl.next + @as(usize, fl.val);
            if (ip >= sec_import.len) return [];
            const kind = sec_import[ip];
            ip += 1;
            if (kind == 0) {
                const tr = wasmReadUleb32(sec_import, ip);
                if (!tr.ok) return [];
                ip = tr.next;
                func_types.push(tr.val) catch return [];
            } else if (kind == 1) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null) return [];
                const lfl = wasmReadUleb32(sec_import, nxt.?);
                if (!lfl.ok) return [];
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return [];
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return [];
                    ip = lmx.next;
                }
            } else if (kind == 2) {
                const lfl = wasmReadUleb32(sec_import, ip);
                if (!lfl.ok) return [];
                const lmn = wasmReadUleb32(sec_import, lfl.next);
                if (!lmn.ok) return [];
                ip = lmn.next;
                if ((lfl.val & 1) != 0) {
                    const lmx = wasmReadUleb32(sec_import, ip);
                    if (!lmx.ok) return [];
                    ip = lmx.next;
                }
            } else if (kind == 3) {
                const nxt = wasmSkipValType(sec_import, ip);
                if (nxt == null || nxt.? >= sec_import.len) return [];
                ip = nxt.? + 1;
            } else if (kind == 4) {
                if (ip >= sec_import.len) return [];
                const tr = wasmReadUleb32(sec_import, ip + 1);
                if (!tr.ok) return [];
                ip = tr.next;
            } else {
                return [];
            }
        }
    }
    if (sec_func.len > 0) {
        const fc_r = wasmReadUleb32(sec_func, 0);
        if (!fc_r.ok) return [];
        let fsp = fc_r.next;
        let fsi: u32 = 0;
        while (fsi < fc_r.val) : (fsi += 1) {
            const tr = wasmReadUleb32(sec_func, fsp);
            if (!tr.ok) return [];
            fsp = tr.next;
            func_types.push(tr.val) catch return [];
        }
    }

    const fi_u: usize = @as(usize, func_idx);
    if (fi_u >= func_types.items.len) return [];
    const ti_u: usize = @as(usize, func_types.items[fi_u]);
    if (ti_u >= types.items.len || !types.items[ti_u].is_func) return [];
    const ft = types.items[ti_u];

    let has_ref = false;
    for (p of ft.params) {
        if (p.kind == 0x63 || p.kind == 0x64 || p.kind == 0x6e || p.kind == 0x6d || p.kind == 0x6b
            || p.kind == 0x6a || p.kind == 0x6c || p.kind == 0x70 || p.kind == 0x6f
            || p.kind == 0x71 || p.kind == 0x72 || p.kind == 0x73)
        {
            has_ref = true;
            break;
        }
    }
    if (!has_ref) return [];

    let out = OwnedBytes.init(alloc);
    let pi: usize = 0;
    while (pi < ft.params.len) : (pi += 1) {
        if (pi > 0) out.appendByte(',') catch { out.deinit(); return []; };
        const p = ft.params[pi];
        let nullable = true;
        let code: u8 = '-';
        let cidx: i32 = -1;
        if (p.kind == 0x64 || p.kind == 0x63) {
            nullable = p.kind == 0x63;
            if (p.idx == -18) code = 'a';
            else if (p.idx == -19) code = 'q';
            else if (p.idx == -21) code = 's';
            else if (p.idx == -22) code = 'y';
            else if (p.idx == -20) code = 'j';
            else if (p.idx == -16) code = 'r';
            else if (p.idx == -17) code = 'e';
            else if (p.idx == -15) code = 'n';
            else if (p.idx == -13) code = 'o';
            else if (p.idx == -14) code = 'x';
            else if (p.idx >= 0) {
                const ui: usize = @as(usize, @intCast(p.idx));
                if (ui < type_kinds.items.len) {
                    cidx = p.idx;
                    if (type_kinds.items[ui] == 1) code = 'S';
                    else if (type_kinds.items[ui] == 2) code = 'Y';
                    else code = 'R';
                }
            }
        } else if (p.kind == 0x6e) { code = 'a'; }
        else if (p.kind == 0x6d) { code = 'q'; }
        else if (p.kind == 0x6b) { code = 's'; }
        else if (p.kind == 0x6a) { code = 'y'; }
        else if (p.kind == 0x6c) { code = 'j'; }
        else if (p.kind == 0x70) { code = 'r'; }
        else if (p.kind == 0x6f) { code = 'e'; }
        else if (p.kind == 0x71) { code = 'n'; }
        else if (p.kind == 0x73) { code = 'o'; }
        else if (p.kind == 0x72) { code = 'x'; }

        if (code == '-') {
            out.appendByte('-') catch { out.deinit(); return []; };
        } else {
            out.appendByte(if (nullable) '?' else '!') catch { out.deinit(); return []; };
            out.appendByte(code) catch { out.deinit(); return []; };
            if (cidx >= 0) {
                let num_buf: [16]u8 = @splat(0);
                const ns = std.fmt.bufPrint(num_buf[0..], "{d}", .{ cidx }) catch "";
                out.appendSlice(ns) catch { out.deinit(); return []; };
                if (code == 'R') {
                    const ui: usize = @as(usize, @intCast(cidx));
                    out.appendByte(':') catch { out.deinit(); return []; };
                    for (cp of types.items[ui].params) {
                        if (!wasmAppendRefVkAscii(alloc, &out, cp, types.items)) { out.deinit(); return []; }
                    }
                    out.appendByte(':') catch { out.deinit(); return []; };
                    for (cr of types.items[ui].results) {
                        if (!wasmAppendRefVkAscii(alloc, &out, cr, types.items)) { out.deinit(); return []; }
                    }
                }
            }
        }
    }
    return out.toOwnedSlice() catch { out.deinit(); return []; };
}

fn wasmWriteSleb32(alloc: std.mem.Allocator, out: *OwnedBytes, value: i32): bool {
    let v: i32 = value;
    while (true) {
        const byte: u8 = @as(u8, @intCast(v & 0x7f));
        v >>= 7;
        const done: bool = (v == 0 && (byte & 0x40) == 0) || (v == -1 && (byte & 0x40) != 0);
        if (done) {
            out.appendByte(byte) catch return false;
            return true;
        }
        out.appendByte(byte | 0x80) catch return false;
    }
    return true;
}

struct WasmI31MatchRes {
    ok: bool;
    gidx: u32;
    end_pos: usize;
}

fn wasmMatchI31GlobalGetInit(data: []const u8, start: usize): WasmI31MatchRes {
    if (start >= data.len || data[start] != 0x23) {
        return WasmI31MatchRes{ ok: false, gidx: 0, end_pos: start };
    }
    const gr = wasmReadUleb32(data, start + 1);
    if (!gr.ok) return WasmI31MatchRes{ ok: false, gidx: 0, end_pos: start };
    const p = gr.next;
    if (p + 2 < data.len && data[p] == 0xfb && data[p + 1] == 0x1c && data[p + 2] == 0x0b) {
        return WasmI31MatchRes{ ok: true, gidx: gr.val, end_pos: p + 3 };
    }
    return WasmI31MatchRes{ ok: false, gidx: 0, end_pos: start };
}

struct WasmI31TableInitElem {
    table_idx: u32;
    count: u32;
    type_bytes: []const u8;
    val: i32;
}

pub fn wasmHasI31GlobalInitExpr(bytes: []const u8): bool {
    if (bytes.len < 8) return false;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return false;
    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_r = wasmReadUleb32(bytes, pos);
        if (!slen_r.ok) return false;
        pos = slen_r.next;
        const slen = @as(usize, slen_r.val);
        if (pos + slen > bytes.len) return false;
        const pay = bytes[pos .. pos + slen];
        pos += slen;

        if (sid == 4) {
            const tcr = wasmReadUleb32(pay, 0);
            if (!tcr.ok) continue;
            let tp = tcr.next;
            let ti: u32 = 0;
            while (ti < tcr.val && tp < pay.len) : (ti += 1) {
                let has_init: bool = false;
                if (tp + 1 < pay.len && pay[tp] == 0x40 && pay[tp + 1] == 0x00) {
                    has_init = true;
                    tp += 2;
                }
                if (tp >= pay.len) break;
                const et = pay[tp];
                tp += 1;
                if (et == 0x63 || et == 0x64) {
                    const nxt = wasmSkipSleb(pay, tp);
                    if (nxt == null) break;
                    tp = nxt.?;
                }
                const fl = wasmReadUleb32(pay, tp);
                if (!fl.ok) break;
                tp = fl.next;
                const mn = wasmReadUleb32(pay, tp);
                if (!mn.ok) break;
                tp = mn.next;
                if ((fl.val & 1) != 0) {
                    const mx = wasmReadUleb32(pay, tp);
                    if (!mx.ok) break;
                    tp = mx.next;
                }
                if (has_init) {
                    const m = wasmMatchI31GlobalGetInit(pay, tp);
                    if (m.ok) return true;
                    while (tp < pay.len && pay[tp] != 0x0b) {
                        const nxt_i = wasmStepInstr(pay, tp);
                        if (nxt_i == null) break;
                        tp = nxt_i.?;
                    }
                    if (tp < pay.len && pay[tp] == 0x0b) tp += 1;
                }
            }
        } else if (sid == 6) {
            const gcr = wasmReadUleb32(pay, 0);
            if (!gcr.ok) continue;
            let gp = gcr.next;
            let gi: u32 = 0;
            while (gi < gcr.val && gp < pay.len) : (gi += 1) {
                const vt = pay[gp];
                gp += 1;
                if (vt == 0x63 || vt == 0x64) {
                    const nxt = wasmSkipSleb(pay, gp);
                    if (nxt == null) break;
                    gp = nxt.?;
                }
                if (gp >= pay.len) break;
                gp += 1;
                const m = wasmMatchI31GlobalGetInit(pay, gp);
                if (m.ok) return true;
                while (gp < pay.len && pay[gp] != 0x0b) {
                    const nxt_i = wasmStepInstr(pay, gp);
                    if (nxt_i == null) break;
                    gp = nxt_i.?;
                }
                if (gp < pay.len && pay[gp] == 0x0b) gp += 1;
            }
        }
    }
    return false;
}

pub fn wasmRewriteI31GlobalInitExprs(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    imp_i32_vals: []const i32,
    imp_i32_valid: []const bool,
): ([]u8)? {
    if (bytes.len < 8 || imp_i32_vals.len == 0) return null;
    if (bytes[0] != 0x00 || bytes[1] != 0x61 || bytes[2] != 0x73 || bytes[3] != 0x6d) return null;

    let imp_table_count: u32 = 0;
    let sec_table_pay: []const u8 = [];
    let sec_global_pay: []const u8 = [];
    let sec_elem_pay: []const u8 = [];

    let pos: usize = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_r = wasmReadUleb32(bytes, pos);
        if (!slen_r.ok) return null;
        pos = slen_r.next;
        const slen = @as(usize, slen_r.val);
        if (pos + slen > bytes.len) return null;
        const pay = bytes[pos .. pos + slen];
        pos += slen;

        if (sid == 2) {
            const icr = wasmReadUleb32(pay, 0);
            if (!icr.ok) return null;
            let ip = icr.next;
            let ii: u32 = 0;
            while (ii < icr.val && ip < pay.len) : (ii += 1) {
                const ml = wasmReadUleb32(pay, ip);
                if (!ml.ok) return null;
                ip = ml.next + @as(usize, ml.val);
                const nl = wasmReadUleb32(pay, ip);
                if (!nl.ok) return null;
                ip = nl.next + @as(usize, nl.val);
                if (ip >= pay.len) return null;
                const kind = pay[ip];
                ip += 1;
                if (kind == 0) {
                    const tr = wasmReadUleb32(pay, ip);
                    if (!tr.ok) return null;
                    ip = tr.next;
                } else if (kind == 1) {
                    if (ip >= pay.len) return null;
                    const et = pay[ip];
                    ip += 1;
                    if (et == 0x63 || et == 0x64) {
                        const nxt = wasmSkipSleb(pay, ip);
                        if (nxt == null) return null;
                        ip = nxt.?;
                    }
                    const fl = wasmReadUleb32(pay, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(pay, ip);
                    if (!mn.ok) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(pay, ip);
                        if (!mx.ok) return null;
                        ip = mx.next;
                    }
                    imp_table_count += 1;
                } else if (kind == 2) {
                    const fl = wasmReadUleb32(pay, ip);
                    if (!fl.ok) return null;
                    ip = fl.next;
                    const mn = wasmReadUleb32(pay, ip);
                    if (!mn.ok) return null;
                    ip = mn.next;
                    if ((fl.val & 1) != 0) {
                        const mx = wasmReadUleb32(pay, ip);
                        if (!mx.ok) return null;
                        ip = mx.next;
                    }
                } else if (kind == 3) {
                    if (ip >= pay.len) return null;
                    const vt = pay[ip];
                    ip += 1;
                    if (vt == 0x63 || vt == 0x64) {
                        const nxt = wasmSkipSleb(pay, ip);
                        if (nxt == null) return null;
                        ip = nxt.?;
                    }
                    if (ip >= pay.len) return null;
                    ip += 1;
                } else if (kind == 4) {
                    if (ip >= pay.len) return null;
                    ip += 1;
                    const tr = wasmReadUleb32(pay, ip);
                    if (!tr.ok) return null;
                    ip = tr.next;
                } else {
                    return null;
                }
            }
        } else if (sid == 4) {
            sec_table_pay = pay;
        } else if (sid == 6) {
            sec_global_pay = pay;
        } else if (sid == 9) {
            sec_elem_pay = pay;
        }
    }

    let table_inits = ManagedVec<WasmI31TableInitElem>.init(alloc);
    defer table_inits.deinit();
    let new_table_pay = OwnedBytes.init(alloc);
    defer new_table_pay.deinit();
    let table_changed: bool = false;

    if (sec_table_pay.len > 0) {
        const tcr = wasmReadUleb32(sec_table_pay, 0);
        if (!tcr.ok) return null;
        if (!wasmWriteUleb32(alloc, &new_table_pay, tcr.val)) return null;
        let tp = tcr.next;
        let ti: u32 = 0;
        while (ti < tcr.val && tp < sec_table_pay.len) : (ti += 1) {
            const entry_start = tp;
            let has_init: bool = false;
            if (tp + 1 < sec_table_pay.len && sec_table_pay[tp] == 0x40 && sec_table_pay[tp + 1] == 0x00) {
                has_init = true;
                tp += 2;
            }
            const et_start = tp;
            if (tp >= sec_table_pay.len) return null;
            const et = sec_table_pay[tp];
            tp += 1;
            if (et == 0x63 || et == 0x64) {
                const nxt = wasmSkipSleb(sec_table_pay, tp);
                if (nxt == null) return null;
                tp = nxt.?;
            }
            const et_end = tp;
            const fl = wasmReadUleb32(sec_table_pay, tp);
            if (!fl.ok) return null;
            tp = fl.next;
            const mn = wasmReadUleb32(sec_table_pay, tp);
            if (!mn.ok) return null;
            tp = mn.next;
            if ((fl.val & 1) != 0) {
                const mx = wasmReadUleb32(sec_table_pay, tp);
                if (!mx.ok) return null;
                tp = mx.next;
            }
            if (has_init) {
                const m = wasmMatchI31GlobalGetInit(sec_table_pay, tp);
                const g_u = @as(usize, m.gidx);
                if (m.ok && g_u < imp_i32_vals.len && g_u < imp_i32_valid.len && imp_i32_valid[g_u] && mn.val <= 1024) {
                    // WAMR validates table init global.get before section 6 is loaded; drop the
                    // init expr (widening non-null ref to nullable) and materialize via active elem.
                    if (sec_table_pay[et_start] == 0x64) {
                        new_table_pay.appendByte(0x63) catch return null;
                        new_table_pay.appendSlice(sec_table_pay[et_start + 1 .. et_end]) catch return null;
                    } else {
                        new_table_pay.appendSlice(sec_table_pay[et_start..et_end]) catch return null;
                    }
                    new_table_pay.appendSlice(sec_table_pay[et_end..tp]) catch return null;
                    if (mn.val > 0) {
                        table_inits.push(WasmI31TableInitElem{
                            table_idx: imp_table_count + ti,
                            count: mn.val,
                            type_bytes: sec_table_pay[et_start..et_end],
                            val: imp_i32_vals[g_u],
                        }) catch return null;
                    }
                    tp = m.end_pos;
                    table_changed = true;
                } else {
                    new_table_pay.appendSlice(sec_table_pay[entry_start..tp]) catch return null;
                    const init_start = tp;
                    while (tp < sec_table_pay.len && sec_table_pay[tp] != 0x0b) {
                        const nxt_i = wasmStepInstr(sec_table_pay, tp);
                        if (nxt_i == null) return null;
                        tp = nxt_i.?;
                    }
                    if (tp >= sec_table_pay.len) return null;
                    tp += 1;
                    new_table_pay.appendSlice(sec_table_pay[init_start..tp]) catch return null;
                }
            } else {
                new_table_pay.appendSlice(sec_table_pay[entry_start..tp]) catch return null;
            }
        }
    }

    let new_global_pay = OwnedBytes.init(alloc);
    defer new_global_pay.deinit();
    let global_changed: bool = false;
    if (sec_global_pay.len > 0) {
        const gcr = wasmReadUleb32(sec_global_pay, 0);
        if (!gcr.ok) return null;
        if (!wasmWriteUleb32(alloc, &new_global_pay, gcr.val)) return null;
        let gp = gcr.next;
        let gi: u32 = 0;
        while (gi < gcr.val && gp < sec_global_pay.len) : (gi += 1) {
            const ts = gp;
            const vt = sec_global_pay[gp];
            gp += 1;
            if (vt == 0x63 || vt == 0x64) {
                const nxt = wasmSkipSleb(sec_global_pay, gp);
                if (nxt == null) return null;
                gp = nxt.?;
            }
            if (gp >= sec_global_pay.len) return null;
            gp += 1;
            new_global_pay.appendSlice(sec_global_pay[ts..gp]) catch return null;
            const m = wasmMatchI31GlobalGetInit(sec_global_pay, gp);
            const g_u = @as(usize, m.gidx);
            if (m.ok && g_u < imp_i32_vals.len && g_u < imp_i32_valid.len && imp_i32_valid[g_u]) {
                new_global_pay.appendByte(0x41) catch return null;
                if (!wasmWriteSleb32(alloc, &new_global_pay, imp_i32_vals[g_u])) return null;
                new_global_pay.appendByte(0xfb) catch return null;
                new_global_pay.appendByte(0x1c) catch return null;
                new_global_pay.appendByte(0x0b) catch return null;
                gp = m.end_pos;
                global_changed = true;
            } else {
                const init_start = gp;
                while (gp < sec_global_pay.len && sec_global_pay[gp] != 0x0b) {
                    const nxt_i = wasmStepInstr(sec_global_pay, gp);
                    if (nxt_i == null) return null;
                    gp = nxt_i.?;
                }
                if (gp >= sec_global_pay.len) return null;
                gp += 1;
                new_global_pay.appendSlice(sec_global_pay[init_start..gp]) catch return null;
            }
        }
    }

    if (!table_changed && !global_changed) return null;

    let new_elem_pay = OwnedBytes.init(alloc);
    defer new_elem_pay.deinit();
    if (table_inits.items.len > 0) {
        let orig_elem_count: u32 = 0;
        let orig_elem_next: usize = 0;
        if (sec_elem_pay.len > 0) {
            const ecr = wasmReadUleb32(sec_elem_pay, 0);
            if (!ecr.ok) return null;
            orig_elem_count = ecr.val;
            orig_elem_next = ecr.next;
        }
        const total_ec: u32 = orig_elem_count + @as(u32, @intCast(table_inits.items.len));
        if (!wasmWriteUleb32(alloc, &new_elem_pay, total_ec)) return null;
        for (ti_elem of table_inits.items) {
            new_elem_pay.appendByte(0x06) catch return null;
            if (!wasmWriteUleb32(alloc, &new_elem_pay, ti_elem.table_idx)) return null;
            new_elem_pay.appendByte(0x41) catch return null;
            new_elem_pay.appendByte(0x00) catch return null;
            new_elem_pay.appendByte(0x0b) catch return null;
            // Widen non-null (ref ht) to nullable (ref null ht) to match the rewritten table
            // declaration: WAMR collapses (ref null i31/eq/any/func) to single-byte types, and
            // check_table_elem_type rejects non-null 0x64 against single-byte 0x6c (i31ref).
            if (ti_elem.type_bytes.len > 0 && ti_elem.type_bytes[0] == 0x64) {
                new_elem_pay.appendByte(0x63) catch return null;
                new_elem_pay.appendSlice(ti_elem.type_bytes[1..]) catch return null;
            } else {
                new_elem_pay.appendSlice(ti_elem.type_bytes) catch return null;
            }
            if (!wasmWriteUleb32(alloc, &new_elem_pay, ti_elem.count)) return null;
            let ei: u32 = 0;
            while (ei < ti_elem.count) : (ei += 1) {
                new_elem_pay.appendByte(0x41) catch return null;
                if (!wasmWriteSleb32(alloc, &new_elem_pay, ti_elem.val)) return null;
                new_elem_pay.appendByte(0xfb) catch return null;
                new_elem_pay.appendByte(0x1c) catch return null;
                new_elem_pay.appendByte(0x0b) catch return null;
            }
        }
        if (sec_elem_pay.len > orig_elem_next) {
            new_elem_pay.appendSlice(sec_elem_pay[orig_elem_next..]) catch return null;
        }
    }

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    out.appendSlice(bytes[0..8]) catch return null;

    let emitted_elem: bool = false;
    pos = 8;
    while (pos < bytes.len) {
        const sid = bytes[pos];
        pos += 1;
        const slen_r = wasmReadUleb32(bytes, pos);
        if (!slen_r.ok) return null;
        pos = slen_r.next;
        const slen = @as(usize, slen_r.val);
        if (pos + slen > bytes.len) return null;
        const pay = bytes[pos .. pos + slen];
        pos += slen;

        if (!emitted_elem && new_elem_pay.items.len > 0 && sid != 0 && sid != 13 && sid > 9) {
            if (!wasmAppendSection(alloc, &out, 9, new_elem_pay.items)) return null;
            emitted_elem = true;
        }
        if (sid == 4 && table_changed) {
            if (!wasmAppendSection(alloc, &out, 4, new_table_pay.items)) return null;
        } else if (sid == 6 && global_changed) {
            if (!wasmAppendSection(alloc, &out, 6, new_global_pay.items)) return null;
        } else if (sid == 9 && new_elem_pay.items.len > 0) {
            if (!wasmAppendSection(alloc, &out, 9, new_elem_pay.items)) return null;
            emitted_elem = true;
        } else {
            if (!wasmAppendSection(alloc, &out, sid, pay)) return null;
        }
    }
    if (!emitted_elem && new_elem_pay.items.len > 0) {
        if (!wasmAppendSection(alloc, &out, 9, new_elem_pay.items)) return null;
    }

    const res = unsafe { alloc.alloc(u8, out.items.len) } catch return null;
    @memcpy(res, out.items);
    return res;
}
