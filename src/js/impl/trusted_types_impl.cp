// src/js/impl/trusted_types_impl.cp
// W3C Trusted Types native CP implementation:
// - TrustedHTML, TrustedScript, TrustedScriptURL
// - TrustedTypePolicy
// - TrustedTypePolicyFactory (+ global.trustedTypes)
// - Sink helpers: ttIsHtml, ttExtractHtmlValue

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewError,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Eval,
    JS_GetException,
    JS_Call,
    JS_CallConstructor,
    JS_Throw,
    JS_SetPropertyStr,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    jsBool,
    jsToBool,
    jsInt,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";

import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowError,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_ToString(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_GetRuntime(ctx: *JSContext): *JSRuntime;
    fn JS_SetEvalPrepHook(rt: *JSRuntime, cb: (@c fn (ctx: *JSContext, val: JSValue, is_direct: bool, opaque: (*void)?): JSValue)?, opaque: (*void)?);
}

const HTML_NAMESPACE: []const u8 = "http://www.w3.org/1999/xhtml";
const SVG_NAMESPACE: []const u8 = "http://www.w3.org/2000/svg";
const MATHML_NAMESPACE: []const u8 = "http://www.w3.org/1998/Math/MathML";
const XLINK_NAMESPACE: []const u8 = "http://www.w3.org/1999/xlink";

let g_trusted_html_class_id: u32 = 0;
let g_trusted_script_class_id: u32 = 0;
let g_trusted_script_url_class_id: u32 = 0;
let g_trusted_type_policy_class_id: u32 = 0;
let g_trusted_type_policy_factory_class_id: u32 = 0;
@tls let g_tt_bypass_mode: i32 = 0;
@tls let g_tt_bypass_domparser: bool = false;
@tls let g_tt_bypass_next_attr_check: bool = false;
@tls let g_tt_bypass_inner_html_check: bool = false;
@tls let g_tt_bypass_doc_write_check: bool = false;
@tls let g_tt_eval_source_url_buf: [2048]u8 = [0; 2048];
@tls let g_tt_eval_source_url_len: usize = 0;

pub fn ttSetBypassDomParser(active: bool): bool {
    const prev = g_tt_bypass_domparser;
    g_tt_bypass_domparser = active;
    return prev;
}

pub fn ttSetBypassNextAttrCheck(active: bool) {
    g_tt_bypass_next_attr_check = active;
}

pub fn ttSetBypassInnerHtmlCheck(active: bool): bool {
    const prev = g_tt_bypass_inner_html_check;
    g_tt_bypass_inner_html_check = active;
    return prev;
}

pub fn ttSetBypassDocWriteCheck(active: bool): bool {
    const prev = g_tt_bypass_doc_write_check;
    g_tt_bypass_doc_write_check = active;
    return prev;
}

struct TrustedValueData {
    value: JSValue;
}

struct TrustedTypePolicyData {
    name: JSValue;
    create_html: JSValue;
    create_script: JSValue;
    create_script_url: JSValue;
}

struct TrustedTypesCspPolicy {
    require_tt_for_script: bool;
    has_tt_directive: bool;
    allow_duplicates: bool;
    allow_none: bool;
    allow_wildcard: bool;
    report_only: bool;
    blocks_eval: bool;
    allowed_policies: ManagedVec<OwnedBytes>;
    original_policy: OwnedBytes;
}

struct TrustedTypesCspState {
    policies: ManagedVec<TrustedTypesCspPolicy>;
}

struct IframeCspEntry {
    win_key: u64;
    csp_state: TrustedTypesCspState;
    created_policy_names: ManagedVec<OwnedBytes>;
}

struct TrustedTypePolicyFactoryData {
    empty_html: JSValue;
    empty_script: JSValue;
    default_policy: JSValue;
    created_policy_names: ManagedVec<OwnedBytes>;
    csp_state: TrustedTypesCspState;
    iframe_csp_states: ManagedVec<IframeCspEntry>;
}

// ============================================================================
// Shared internal helpers
// ============================================================================

fn ttIllegalCtor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn ttCreateValueObject(ctx: *JSContext, class_id: u32, str_val: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, class_id);
    if (jsIsException(obj)) return obj;
    let data = unsafe { std.heap.c_allocator.create(TrustedValueData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TrustedValueData{ value: JS_DupValue(ctx, str_val) };
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn ttValueFinalizer(rt: *JSRuntime, val: JSValue, class_id: u32) {
    if (ptr := JS_GetOpaque(val, class_id)) {
        const d = unsafe { @as(*TrustedValueData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.value);
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

fn ttValueGcMark(
    rt: *JSRuntime,
    val: JSValue,
    class_id: u32,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, class_id)) {
        const d = unsafe { @as(*TrustedValueData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.value, mark_func);
    }
}

fn ttValueToString(ctx: *JSContext, this_val: JSValue, class_id: u32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedValueData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.value);
}

fn ttIsClassInstance(val: JSValue, class_id: u32): bool {
    if (class_id == 0 || val.tag != JS_TAG_OBJECT) return false;
    return JS_GetOpaque(val, class_id) != null;
}

fn ttToAsciiLowerSlice(ctx: *JSContext, val: JSValue, buf: *([256]u8)): []const u8 {
    let slen: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &slen, val, 0) };
    if (cstr == null) return "";
    defer unsafe { JS_FreeCString(ctx, cstr); }
    const copy_len = @min(slen, buf.len);
    let i: usize = 0;
    while (i < copy_len) : (i += 1) {
        const ch = unsafe { cstr.?[i] };
        if (ch >= 'A' && ch <= 'Z') {
            buf[i] = ch + 32;
        } else {
            buf[i] = ch;
        }
    }
    return buf[0..copy_len];
}

fn ttReadExactSlice(ctx: *JSContext, val: JSValue, buf: *([256]u8)): ([]const u8)? {
    let slen: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &slen, val, 0) };
    if (cstr == null) return null;
    defer unsafe { JS_FreeCString(ctx, cstr); }
    if (slen > buf.len) return null;
    let i: usize = 0;
    while (i < slen) : (i += 1) {
        buf[i] = unsafe { cstr.?[i] };
    }
    return buf[0..slen];
}

fn ttHasPrefix(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn ttEql(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn ttAsciiLower(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') return b + 32;
    return b;
}

fn ttEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (ttAsciiLower(a[i]) != ttAsciiLower(b[i])) return false;
    }
    return true;
}

fn ttIsAsciiWhitespace(b: u8): bool {
    return b == ' ' || b == '\t' || b == '\r' || b == '\n' || b == 0x0C;
}

fn ttTrimAsciiWhitespace(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && ttIsAsciiWhitespace(s[start])) : (start += 1) {}
    while (end > start && ttIsAsciiWhitespace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn ttIsValidPolicyNameChar(b: u8): bool {
    return (b >= 'a' && b <= 'z') ||
        (b >= 'A' && b <= 'Z') ||
        (b >= '0' && b <= '9') ||
        b == '-' || b == '#' || b == '=' || b == '_' ||
        b == '/' || b == '@' || b == '.' || b == '%';
}

fn ttIsValidPolicyName(name: []const u8): bool {
    if (name.len == 0) return false;
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        if (!ttIsValidPolicyNameChar(name[i])) return false;
    }
    return true;
}

fn ttFreeOwnedBytesVec(vec: *ManagedVec<OwnedBytes>) {
    for (*ob of vec.items) {
        ob.deinit();
    }
    vec.deinit();
}

fn ttFreeCspStatePolicies(csp: *TrustedTypesCspState) {
    for (*pol of csp.policies.items) {
        ttFreeOwnedBytesVec(&pol.allowed_policies);
        pol.original_policy.deinit();
    }
    csp.policies.items.len = 0;
}

fn ttFreeCspState(csp: *TrustedTypesCspState) {
    ttFreeCspStatePolicies(csp);
    csp.policies.deinit();
}

fn ttGetActiveIframeWin(ctx: *JSContext, global_obj: JSValue): JSValue {
    const win_stk = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_active_window_stack") };
    if (!jsIsException(win_stk) && JS_IsArray(win_stk)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, win_stk, "length") };
        let stk_len: i32 = 0;
        if (!jsIsException(len_v)) {
            * = unsafe { JS_ToInt32(ctx, &stk_len, len_v) };
            JS_FreeValue(ctx, len_v);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        if (stk_len > 0) {
            const top_win = unsafe { JS_GetPropertyUint32(ctx, win_stk, @as(u32, @intCast(stk_len - 1))) };
            if (!jsIsException(top_win) && top_win.tag == JS_TAG_OBJECT && top_win.u.uint64 != global_obj.u.uint64) {
                JS_FreeValue(ctx, win_stk);
                return top_win;
            }
            if (jsIsException(top_win)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, top_win);
            }
        }
    } else if (jsIsException(win_stk)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, win_stk);

    const self_v = unsafe { JS_GetPropertyStr(ctx, global_obj, "self") };
    if (!jsIsException(self_v) && self_v.tag == JS_TAG_OBJECT && self_v.u.uint64 != global_obj.u.uint64) {
        return self_v;
    }
    if (jsIsException(self_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, self_v);
    }
    return jsUndefined();
}

fn ttFindIframeCspIndex(factory: *TrustedTypePolicyFactoryData, win_key: u64): usize? {
    let i: usize = 0;
    while (i < factory.iframe_csp_states.items.len) : (i += 1) {
        if (factory.iframe_csp_states.items[i].win_key == win_key) {
            return i;
        }
    }
    return null;
}

fn ttGetActiveCspState(ctx: *JSContext, global_obj: JSValue, factory: *TrustedTypePolicyFactoryData): *TrustedTypesCspState {
    const iframe_win = ttGetActiveIframeWin(ctx, global_obj);
    if (iframe_win.tag == JS_TAG_OBJECT) {
        const win_key = iframe_win.u.uint64;
        JS_FreeValue(ctx, iframe_win);
        if (idx := ttFindIframeCspIndex(factory, win_key)) {
            return &factory.iframe_csp_states.items[idx].csp_state;
        }
    } else {
        JS_FreeValue(ctx, iframe_win);
    }
    return &factory.csp_state;
}

fn ttGetCspStateForElement(ctx: *JSContext, global_obj: JSValue, factory: *TrustedTypePolicyFactoryData, elem: JSValue): (*TrustedTypesCspState)? {
    if (elem.tag == JS_TAG_OBJECT && !jsIsNull(elem)) {
        const od = unsafe { JS_GetPropertyStr(ctx, elem, "ownerDocument") };
        if (jsIsException(od)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (od.tag == JS_TAG_OBJECT && !jsIsNull(od)) {
                const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
                if (jsIsException(dv)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (dv.tag == JS_TAG_OBJECT && !jsIsNull(dv)) {
                        const win_key = dv.u.uint64;
                        const is_top = (win_key == global_obj.u.uint64);
                        JS_FreeValue(ctx, dv);
                        JS_FreeValue(ctx, od);
                        if (idx := ttFindIframeCspIndex(factory, win_key)) {
                            return &factory.iframe_csp_states.items[idx].csp_state;
                        }
                        if (!is_top) return null;
                        return &factory.csp_state;
                    }
                    JS_FreeValue(ctx, dv);
                }
            }
            JS_FreeValue(ctx, od);
        }
    }
    return ttGetActiveCspState(ctx, global_obj, factory);
}

fn ttVecContainsBytes(vec: *ManagedVec<OwnedBytes>, needle: []const u8): bool {
    for (ob of vec.items) {
        if (ttEql(ob.asSlice(), needle)) return true;
    }
    return false;
}

fn ttClipSampleByteLen(s: []const u8, max_utf16_units: usize): usize {
    let i: usize = 0;
    let units: usize = 0;
    while (i < s.len) {
        const b = s[i];
        let seq_len: usize = 1;
        let seq_units: usize = 1;
        if (b < 0x80) {
            seq_len = 1;
            seq_units = 1;
        } else if (b < 0xC0) {
            seq_len = 1;
            seq_units = 1;
        } else if (b < 0xE0) {
            seq_len = 2;
            seq_units = 1;
        } else if (b < 0xF0) {
            seq_len = 3;
            seq_units = 1;
        } else {
            seq_len = 4;
            seq_units = 2;
        }
        if (i + seq_len > s.len) break;
        if (units + seq_units > max_utf16_units) break;
        i += seq_len;
        units += seq_units;
    }
    return i;
}

fn ttFormatSample(ctx: *JSContext, sink_name: []const u8, input_val: JSValue, buf: *([512]u8)): []const u8 {
    let pos: usize = 0;
    const prefix_len = @min(sink_name.len, buf.len);
    let i: usize = 0;
    while (i < prefix_len) : (i += 1) {
        buf[pos] = sink_name[i];
        pos += 1;
    }
    if (pos < buf.len) {
        buf[pos] = '|';
        pos += 1;
    }
    let slen: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &slen, input_val, 0) };
    if (cstr != null) {
        let raw_slice = unsafe { cstr.?[0..slen] };
        if (ttEql(sink_name, "Function")) {
            if (ttHasPrefix(raw_slice, "function anonymous(")) {
                raw_slice = raw_slice[18..];
            } else if (ttHasPrefix(raw_slice, "async function anonymous(")) {
                raw_slice = raw_slice[24..];
            } else if (ttHasPrefix(raw_slice, "function* anonymous(")) {
                raw_slice = raw_slice[19..];
            } else if (ttHasPrefix(raw_slice, "async function* anonymous(")) {
                raw_slice = raw_slice[25..];
            }
        }
        const take = @min(ttClipSampleByteLen(raw_slice, 40), buf.len - pos);
        let j: usize = 0;
        while (j < take) : (j += 1) {
            buf[pos] = raw_slice[j];
            pos += 1;
        }
        unsafe { JS_FreeCString(ctx, cstr); }
    }
    return buf[0..pos];
}

struct TtStackLoc {
    file: []const u8;
    line: i32;
    col: i32;
    found: bool;
}

fn ttToLowerAscii(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') return b + 32;
    return b;
}

fn ttIsSchemeStart(b: u8): bool {
    return (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z');
}

fn ttIsSchemeChar(b: u8): bool {
    return (b >= 'a' && b <= 'z') ||
        (b >= 'A' && b <= 'Z') ||
        (b >= '0' && b <= '9') ||
        b == '+' || b == '-' || b == '.';
}

fn ttEqlAsciiIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (ttToLowerAscii(a[i]) != ttToLowerAscii(b[i])) return false;
    }
    return true;
}

fn ttExtractSourceUrl(src: []const u8): []const u8 {
    let last: []const u8 = "";
    let it = std.mem.splitScalar(u8, src, '\n');
    while (line_raw := it.next()) {
        const line = ttTrimAsciiWhitespace(line_raw);
        if (line.len < 14) continue;
        if (line[0] != '/' || line[1] != '/') continue;
        if (line[2] != '#' && line[2] != '@') continue;
        let idx: usize = 3;
        if (idx >= line.len || (line[idx] != ' ' && line[idx] != '\t')) continue;
        while (idx < line.len && (line[idx] == ' ' || line[idx] == '\t')) : (idx += 1) {}
        const directive = "sourceURL=";
        if (line.len - idx < directive.len) continue;
        if (!ttEql(line[idx .. idx + directive.len], directive)) continue;
        const val = ttTrimAsciiWhitespace(line[idx + directive.len ..]);
        if (val.len > 0) {
            last = val;
        }
    }
    return last;
}

fn ttNormalizeSourceFile(raw_in: []const u8, out: *[2048]u8): []const u8 {
    const raw = ttTrimAsciiWhitespace(raw_in);
    if (raw.len == 0) return "";
    const colon = std.mem.indexOfScalar(u8, raw, ':') ?? return "";
    if (colon == 0) return "";
    const scheme = raw[0..colon];
    if (!ttIsSchemeStart(scheme[0])) return "";
    let si: usize = 1;
    while (si < scheme.len) : (si += 1) {
        if (!ttIsSchemeChar(scheme[si])) return "";
    }

    const is_network =
        ttEqlAsciiIgnoreCase(scheme, "http") ||
        ttEqlAsciiIgnoreCase(scheme, "https") ||
        ttEqlAsciiIgnoreCase(scheme, "ws") ||
        ttEqlAsciiIgnoreCase(scheme, "wss");

    let pos: usize = 0;
    const scheme_copy = @min(scheme.len, out.len);
    let i: usize = 0;
    while (i < scheme_copy) : (i += 1) {
        out[pos] = ttToLowerAscii(scheme[i]);
        pos += 1;
    }
    if (!is_network) {
        return out[0..pos];
    }

    if (raw.len < colon + 3 || raw[colon + 1] != '/' || raw[colon + 2] != '/') {
        return "";
    }
    if (pos + 3 > out.len) return "";
    out[pos] = ':';
    out[pos + 1] = '/';
    out[pos + 2] = '/';
    pos += 3;

    const after_slashes = raw[colon + 3 ..];
    let end_idx: usize = after_slashes.len;
    if (qpos := std.mem.indexOfScalar(u8, after_slashes, '?')) {
        if (qpos < end_idx) end_idx = qpos;
    }
    if (hpos := std.mem.indexOfScalar(u8, after_slashes, '#')) {
        if (hpos < end_idx) end_idx = hpos;
    }
    const no_qf = after_slashes[0..end_idx];

    let authority = no_qf;
    let path: []const u8 = "";
    if (spos := std.mem.indexOfScalar(u8, no_qf, '/')) {
        authority = no_qf[0..spos];
        path = no_qf[spos..];
    }
    if (at_pos := std.mem.lastIndexOfScalar(u8, authority, '@')) {
        authority = authority[at_pos + 1 ..];
    }
    if (authority.len == 0) return "";

    let ai: usize = 0;
    while (ai < authority.len && pos < out.len) : (ai += 1) {
        out[pos] = authority[ai];
        pos += 1;
    }
    let pi: usize = 0;
    while (pi < path.len && pos < out.len) : (pi += 1) {
        out[pos] = path[pi];
        pos += 1;
    }
    return out[0..pos];
}

fn ttParseStackLoc(stack_s: []const u8): TtStackLoc {
    let it = std.mem.splitScalar(u8, stack_s, '\n');
    while (line_raw := it.next()) {
        const line = ttTrimAsciiWhitespace(line_raw);
        if (line.len == 0) continue;

        let body: []const u8 = "";
        if (line.len > 0 && line[line.len - 1] == ')') {
            if (lp := std.mem.lastIndexOfScalar(u8, line, '(')) {
                body = line[lp + 1 .. line.len - 1];
            }
        } else if (at_pos := std.mem.indexOf(u8, line, "at ")) {
            body = ttTrimAsciiWhitespace(line[at_pos + 3 ..]);
        }
        if (body.len == 0) continue;

        const c2 = std.mem.lastIndexOfScalar(u8, body, ':') ?? continue;
        const col_s = body[c2 + 1 ..];
        const rest1 = body[0..c2];
        const c1 = std.mem.lastIndexOfScalar(u8, rest1, ':') ?? continue;
        const line_s = rest1[c1 + 1 ..];
        const fname = rest1[0..c1];
        if (fname.len == 0 || fname[0] == '<') continue;
        // Skip internal CapSurf wrapper/hook scripts so sourceFile reports the page script URL.
        let base_name = fname;
        if (slash_pos := std.mem.lastIndexOfScalar(u8, fname, '/')) {
            base_name = fname[slash_pos + 1 ..];
        }
        if (std.mem.startsWith(u8, base_name, "capsurf_") && std.mem.endsWith(u8, base_name, ".js")) continue;

        const ln = std.fmt.parseInt(i32, line_s, 10) catch continue;
        const cn = std.fmt.parseInt(i32, col_s, 10) catch continue;
        if (ln <= 0) continue;
        return TtStackLoc{
            file: fname,
            line: ln,
            col: if (cn > 0) cn else 0,
            found: true,
        };
    }
    return TtStackLoc{ file: "", line: 0, col: 0, found: false };
}

fn ttExtractReportUri(policy_text: []const u8): []const u8 {
    let dir_start: usize = 0;
    let i: usize = 0;
    while (i <= policy_text.len) : (i += 1) {
        if (i == policy_text.len || policy_text[i] == ';') {
            const dir_raw = ttTrimAsciiWhitespace(policy_text[dir_start..i]);
            dir_start = i + 1;
            if (dir_raw.len == 0) continue;
            let name_end: usize = 0;
            while (name_end < dir_raw.len && !ttIsAsciiWhitespace(dir_raw[name_end])) : (name_end += 1) {}
            const dir_name = dir_raw[0..name_end];
            if (ttEqlIgnoreCase(dir_name, "report-uri")) {
                const dir_val = ttTrimAsciiWhitespace(dir_raw[name_end..]);
                let tok_end: usize = 0;
                while (tok_end < dir_val.len && !ttIsAsciiWhitespace(dir_val[tok_end])) : (tok_end += 1) {}
                return dir_val[0..tok_end];
            }
        }
    }
    return "";
}

fn ttSendCspReportUri(
    ctx: *JSContext,
    global_obj: JSValue,
    doc_uri_val: JSValue,
    blocked_uri: []const u8,
    effective_directive: []const u8,
    original_policy: []const u8,
    sample: []const u8,
    report_only: bool,
) {
    const report_uri = ttExtractReportUri(original_policy);
    if (report_uri.len == 0) return;
    const req_fn = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_http_request") };
    if (!JS_IsFunction(ctx, req_fn)) {
        JS_FreeValue(ctx, req_fn);
        return;
    }
    defer JS_FreeValue(ctx, req_fn);

    let resolved_uri = jsNewString(ctx, report_uri);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "URL") };
    if (JS_IsFunction(ctx, url_ctor)) {
        let uargs: [2]JSValue = [resolved_uri, doc_uri_val];
        const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
        if (!jsIsException(uobj)) {
            const href_v = unsafe { JS_GetPropertyStr(ctx, uobj, "href") };
            if (!jsIsException(href_v) && href_v.tag == JS_TAG_STRING) {
                JS_FreeValue(ctx, resolved_uri);
                resolved_uri = href_v;
            } else {
                if (jsIsException(href_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, href_v);
            }
            JS_FreeValue(ctx, uobj);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    JS_FreeValue(ctx, url_ctor);
    defer JS_FreeValue(ctx, resolved_uri);

    const inner = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, inner, "document-uri", JS_DupValue(ctx, doc_uri_val)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "referrer", jsNewString(ctx, "")) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "blocked-uri", jsNewString(ctx, blocked_uri)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "violated-directive", jsNewString(ctx, effective_directive)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "effective-directive", jsNewString(ctx, effective_directive)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "original-policy", jsNewString(ctx, original_policy)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "disposition", jsNewString(ctx, if (report_only) "report" else "enforce")) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "script-sample", jsNewString(ctx, sample)) };
    * = unsafe { JS_SetPropertyStr(ctx, inner, "status-code", jsInt(200)) };
    const outer = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, outer, "csp-report", inner) };
    defer JS_FreeValue(ctx, outer);

    const json_ns = unsafe { JS_GetPropertyStr(ctx, global_obj, "JSON") };
    defer JS_FreeValue(ctx, json_ns);
    const str_fn = unsafe { JS_GetPropertyStr(ctx, json_ns, "stringify") };
    defer JS_FreeValue(ctx, str_fn);
    if (!JS_IsFunction(ctx, str_fn)) return;
    let sargs: [1]JSValue = [outer];
    const body_js = unsafe { JS_Call(ctx, str_fn, json_ns, 1, @ptrCast(&sargs[0])) };
    if (jsIsException(body_js)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, body_js);

    const m_post = jsNewString(ctx, "POST");
    const ct_js = jsNewString(ctx, "application/csp-report");
    const empty_h = jsNewString(ctx, "{}");
    let rargs: [5]JSValue = [resolved_uri, m_post, body_js, ct_js, empty_h];
    const r = unsafe { JS_Call(ctx, req_fn, global_obj, 5, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, m_post);
    JS_FreeValue(ctx, ct_js);
    JS_FreeValue(ctx, empty_h);
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
}

fn ttDispatchViolation(
    ctx: *JSContext,
    blocked_uri: []const u8,
    effective_directive: []const u8,
    original_policy: []const u8,
    sample: []const u8,
    report_only: bool,
) {
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const active_iframe_win = ttGetActiveIframeWin(ctx, global_obj);
    defer JS_FreeValue(ctx, active_iframe_win);

    let doc_obj = jsUndefined();
    if (active_iframe_win.tag == JS_TAG_OBJECT) {
        doc_obj = unsafe { JS_GetPropertyStr(ctx, active_iframe_win, "document") };
        if (jsIsException(doc_obj)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            doc_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "document") };
        } else if (doc_obj.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, doc_obj);
            doc_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "document") };
        }
    } else {
        doc_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "document") };
    }
    defer JS_FreeValue(ctx, doc_obj);

    let doc_uri = jsUndefined();
    if (doc_obj.tag == JS_TAG_OBJECT) {
        doc_uri = unsafe { JS_GetPropertyStr(ctx, doc_obj, "documentURI") };
        if (jsIsException(doc_uri)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            doc_uri = jsUndefined();
        }
        if (jsIsUndefined(doc_uri) || jsIsNull(doc_uri)) {
            JS_FreeValue(ctx, doc_uri);
            doc_uri = unsafe { JS_GetPropertyStr(ctx, doc_obj, "URL") };
            if (jsIsException(doc_uri)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                doc_uri = jsUndefined();
            }
        }
    }
    if (jsIsUndefined(doc_uri) || jsIsNull(doc_uri)) {
        JS_FreeValue(ctx, doc_uri);
        const loc = unsafe { JS_GetPropertyStr(ctx, global_obj, "location") };
        if (!jsIsException(loc) && loc.tag == JS_TAG_OBJECT) {
            doc_uri = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (jsIsException(doc_uri)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                doc_uri = jsNewString(ctx, "");
            }
        } else {
            if (jsIsException(loc)) JS_FreeValue(ctx, JS_GetException(ctx));
            doc_uri = jsNewString(ctx, "");
        }
        JS_FreeValue(ctx, loc);
    }

    ttSendCspReportUri(ctx, global_obj, doc_uri, blocked_uri, effective_directive, original_policy, sample, report_only);

    const spv_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "SecurityPolicyViolationEvent") };
    defer JS_FreeValue(ctx, spv_ctor);
    if (!JS_IsFunction(ctx, spv_ctor) || doc_obj.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc_uri);
        return;
    }

    const init_obj = JS_NewObject(ctx);
    if (jsIsException(init_obj)) {
        JS_FreeValue(ctx, doc_uri);
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, init_obj);

    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "documentURI", doc_uri) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "blockedURI", jsNewString(ctx, blocked_uri)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "effectiveDirective", jsNewString(ctx, effective_directive)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "violatedDirective", jsNewString(ctx, effective_directive)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "originalPolicy", jsNewString(ctx, original_policy)) };
    const disp: []const u8 = if (report_only) "report" else "enforce";
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "disposition", jsNewString(ctx, disp)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "sample", jsNewString(ctx, sample)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "statusCode", jsInt(200)) };

    let loc_set = false;
    let eval_source_url: []const u8 = "";
    if (g_tt_eval_source_url_len > 0) {
        eval_source_url = g_tt_eval_source_url_buf[0..g_tt_eval_source_url_len];
    }
    let norm_buf: [2048]u8 = [0; 2048];
    const err_obj = JS_NewError(ctx);
    if (!jsIsException(err_obj)) {
        const st_v = unsafe { JS_GetPropertyStr(ctx, err_obj, "stack") };
        if (jsIsException(st_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (st_v.tag == JS_TAG_STRING) {
                let st_len: usize = 0;
                const st_cstr = unsafe { JS_ToCStringLen2(ctx, &st_len, st_v, 0) };
                if (st_cstr != null) {
                    const st_slice = unsafe { st_cstr.?[0..st_len] };
                    const loc = ttParseStackLoc(st_slice);
                    if (loc.found) {
                        let raw_src = if (eval_source_url.len > 0) eval_source_url else loc.file;
                        let abs_buf: [2048]u8 = [0; 2048];
                        if (raw_src.len > 0 && raw_src[0] != '<' && std.mem.indexOfScalar(u8, raw_src, ':') == null && doc_uri.tag == JS_TAG_STRING) {
                            let du_len: usize = 0;
                            const du_ptr = unsafe { JS_ToCStringLen2(ctx, &du_len, doc_uri, 0) };
                            if (du_ptr != null) {
                                const du = unsafe { du_ptr.?[0..du_len] };
                                if (sch_pos := std.mem.indexOf(u8, du, "://")) {
                                    let orig_end = du.len;
                                    if (sl_pos := std.mem.indexOfScalar(u8, du[sch_pos + 3 ..], '/')) {
                                        orig_end = sch_pos + 3 + sl_pos;
                                    }
                                    const need_slash: usize = if (raw_src[0] == '/') 0 else 1;
                                    const total = orig_end + need_slash + raw_src.len;
                                    if (total < abs_buf.len) {
                                        @memcpy(abs_buf[0..orig_end], du[0..orig_end]);
                                        if (need_slash == 1) abs_buf[orig_end] = '/';
                                        @memcpy(abs_buf[orig_end + need_slash .. total], raw_src);
                                        raw_src = abs_buf[0..total];
                                    }
                                }
                                unsafe { JS_FreeCString(ctx, du_ptr); }
                            }
                        }
                        const norm_src = ttNormalizeSourceFile(raw_src, &norm_buf);
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "sourceFile", jsNewString(ctx, norm_src)) };
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "lineNumber", jsInt(loc.line)) };
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "columnNumber", jsInt(loc.col)) };
                        loc_set = true;
                    }
                    unsafe { JS_FreeCString(ctx, st_cstr); }
                }
            }
            JS_FreeValue(ctx, st_v);
        }
        JS_FreeValue(ctx, err_obj);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    if (!loc_set) {
        const norm_src = if (eval_source_url.len > 0) ttNormalizeSourceFile(eval_source_url, &norm_buf) else "";
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "sourceFile", jsNewString(ctx, norm_src)) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "lineNumber", jsInt(0)) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "columnNumber", jsInt(0)) };
    }

    const ev_type = jsNewString(ctx, "securitypolicyviolation");
    let ctor_args: [2]JSValue = [ ev_type, init_obj ];
    const ev = unsafe { JS_CallConstructor(ctx, spv_ctor, 2, @ptrCast(&ctor_args)) };
    JS_FreeValue(ctx, ev_type);
    if (jsIsException(ev)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, ev);

    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, doc_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (JS_IsFunction(ctx, dispatch_fn)) {
        let dargs: [1]JSValue = [ ev ];
        const dres = JS_Call(ctx, dispatch_fn, doc_obj, 1, unsafe { @ptrCast(&dargs) });
        if (jsIsException(dres)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, dres);
        }
    }
}

fn ttPolicyNameAllowedByPolicy(pol: *TrustedTypesCspPolicy, name: []const u8): bool {
    if (!pol.has_tt_directive) return true;
    if (!ttIsValidPolicyName(name)) return false;
    if (pol.allow_wildcard) return true;
    if (pol.allowed_policies.items.len > 0) {
        return ttVecContainsBytes(&pol.allowed_policies, name);
    }
    if (pol.allow_none) return false;
    return false;
}

fn ttCspRequiresScript(csp: *TrustedTypesCspState): bool {
    for (pol of csp.policies.items) {
        if (pol.require_tt_for_script) return true;
    }
    return false;
}

fn ttDispatchRequireScriptViolations(ctx: *JSContext, csp: *TrustedTypesCspState, sample: []const u8): bool {
    let blocked = false;
    for (*pol of csp.policies.items) {
        if (!pol.require_tt_for_script) continue;
        ttDispatchViolation(
            ctx,
            "trusted-types-sink",
            "require-trusted-types-for",
            pol.original_policy.asSlice(),
            sample,
            pol.report_only,
        );
        if (!pol.report_only) {
            blocked = true;
        }
    }
    return blocked;
}

fn ttIsEventHandlerAttr(attr: []const u8): bool {
    if (!ttHasPrefix(attr, "on") || attr.len < 5) return false;
    const rest = attr[2..];
    return ttEql(rest, "abort") ||
        ttEql(rest, "afterprint") ||
        ttEql(rest, "animationcancel") ||
        ttEql(rest, "animationend") ||
        ttEql(rest, "animationiteration") ||
        ttEql(rest, "animationstart") ||
        ttEql(rest, "auxclick") ||
        ttEql(rest, "beforeinput") ||
        ttEql(rest, "beforematch") ||
        ttEql(rest, "beforeprint") ||
        ttEql(rest, "beforetoggle") ||
        ttEql(rest, "beforeunload") ||
        ttEql(rest, "begin") ||
        ttEql(rest, "blur") ||
        ttEql(rest, "cancel") ||
        ttEql(rest, "canplay") ||
        ttEql(rest, "canplaythrough") ||
        ttEql(rest, "change") ||
        ttEql(rest, "click") ||
        ttEql(rest, "close") ||
        ttEql(rest, "command") ||
        ttEql(rest, "contentvisibilityautostatechange") ||
        ttEql(rest, "contextlost") ||
        ttEql(rest, "contextmenu") ||
        ttEql(rest, "contextrestored") ||
        ttEql(rest, "copy") ||
        ttEql(rest, "cuechange") ||
        ttEql(rest, "cut") ||
        ttEql(rest, "dblclick") ||
        ttEql(rest, "drag") ||
        ttEql(rest, "dragend") ||
        ttEql(rest, "dragenter") ||
        ttEql(rest, "dragleave") ||
        ttEql(rest, "dragover") ||
        ttEql(rest, "dragstart") ||
        ttEql(rest, "drop") ||
        ttEql(rest, "durationchange") ||
        ttEql(rest, "emptied") ||
        ttEql(rest, "end") ||
        ttEql(rest, "ended") ||
        ttEql(rest, "error") ||
        ttEql(rest, "focus") ||
        ttEql(rest, "focusin") ||
        ttEql(rest, "focusout") ||
        ttEql(rest, "formdata") ||
        ttEql(rest, "fullscreenchange") ||
        ttEql(rest, "fullscreenerror") ||
        ttEql(rest, "gotpointercapture") ||
        ttEql(rest, "hashchange") ||
        ttEql(rest, "input") ||
        ttEql(rest, "invalid") ||
        ttEql(rest, "keydown") ||
        ttEql(rest, "keypress") ||
        ttEql(rest, "keyup") ||
        ttEql(rest, "languagechange") ||
        ttEql(rest, "load") ||
        ttEql(rest, "loadeddata") ||
        ttEql(rest, "loadedmetadata") ||
        ttEql(rest, "loadstart") ||
        ttEql(rest, "lostpointercapture") ||
        ttEql(rest, "message") ||
        ttEql(rest, "messageerror") ||
        ttEql(rest, "mousedown") ||
        ttEql(rest, "mouseenter") ||
        ttEql(rest, "mouseleave") ||
        ttEql(rest, "mousemove") ||
        ttEql(rest, "mouseout") ||
        ttEql(rest, "mouseover") ||
        ttEql(rest, "mouseup") ||
        ttEql(rest, "offline") ||
        ttEql(rest, "online") ||
        ttEql(rest, "pagehide") ||
        ttEql(rest, "pagereveal") ||
        ttEql(rest, "pageshow") ||
        ttEql(rest, "pageswap") ||
        ttEql(rest, "paste") ||
        ttEql(rest, "pause") ||
        ttEql(rest, "play") ||
        ttEql(rest, "playing") ||
        ttEql(rest, "pointercancel") ||
        ttEql(rest, "pointerdown") ||
        ttEql(rest, "pointerenter") ||
        ttEql(rest, "pointerleave") ||
        ttEql(rest, "pointermove") ||
        ttEql(rest, "pointerout") ||
        ttEql(rest, "pointerover") ||
        ttEql(rest, "pointerrawupdate") ||
        ttEql(rest, "pointerup") ||
        ttEql(rest, "popstate") ||
        ttEql(rest, "progress") ||
        ttEql(rest, "ratechange") ||
        ttEql(rest, "rejectionhandled") ||
        ttEql(rest, "repeat") ||
        ttEql(rest, "reset") ||
        ttEql(rest, "resize") ||
        ttEql(rest, "scroll") ||
        ttEql(rest, "scrollend") ||
        ttEql(rest, "scrollsnapchange") ||
        ttEql(rest, "scrollsnapchanging") ||
        ttEql(rest, "securitypolicyviolation") ||
        ttEql(rest, "seeked") ||
        ttEql(rest, "seeking") ||
        ttEql(rest, "select") ||
        ttEql(rest, "selectionchange") ||
        ttEql(rest, "selectstart") ||
        ttEql(rest, "slotchange") ||
        ttEql(rest, "stalled") ||
        ttEql(rest, "storage") ||
        ttEql(rest, "submit") ||
        ttEql(rest, "suspend") ||
        ttEql(rest, "timeupdate") ||
        ttEql(rest, "toggle") ||
        ttEql(rest, "touchcancel") ||
        ttEql(rest, "touchend") ||
        ttEql(rest, "touchmove") ||
        ttEql(rest, "touchstart") ||
        ttEql(rest, "transitioncancel") ||
        ttEql(rest, "transitionend") ||
        ttEql(rest, "transitionrun") ||
        ttEql(rest, "transitionstart") ||
        ttEql(rest, "unhandledrejection") ||
        ttEql(rest, "unload") ||
        ttEql(rest, "volumechange") ||
        ttEql(rest, "waiting") ||
        ttEql(rest, "webkitanimationend") ||
        ttEql(rest, "webkitanimationiteration") ||
        ttEql(rest, "webkitanimationstart") ||
        ttEql(rest, "webkittransitionend") ||
        ttEql(rest, "wheel");
}

// ============================================================================
// TrustedHTML / TrustedScript / TrustedScriptURL callbacks
// ============================================================================

@c fn qjs_trusted_html_finalizer(rt: *JSRuntime, val: JSValue) {
    ttValueFinalizer(rt, val, g_trusted_html_class_id);
}

@c fn qjs_trusted_html_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    ttValueGcMark(rt, val, g_trusted_html_class_id, mark_func);
}

@c fn qjs_trusted_html_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttIllegalCtor(ctx, new_target, argc, argv);
}

@c fn qjs_trusted_html_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ttValueToString(ctx, this_val, g_trusted_html_class_id);
}

@c fn qjs_trusted_script_finalizer(rt: *JSRuntime, val: JSValue) {
    ttValueFinalizer(rt, val, g_trusted_script_class_id);
}

@c fn qjs_trusted_script_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    ttValueGcMark(rt, val, g_trusted_script_class_id, mark_func);
}

@c fn qjs_trusted_script_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttIllegalCtor(ctx, new_target, argc, argv);
}

@c fn qjs_trusted_script_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ttValueToString(ctx, this_val, g_trusted_script_class_id);
}

@c fn qjs_trusted_script_url_finalizer(rt: *JSRuntime, val: JSValue) {
    ttValueFinalizer(rt, val, g_trusted_script_url_class_id);
}

@c fn qjs_trusted_script_url_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    ttValueGcMark(rt, val, g_trusted_script_url_class_id, mark_func);
}

@c fn qjs_trusted_script_url_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttIllegalCtor(ctx, new_target, argc, argv);
}

@c fn qjs_trusted_script_url_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ttValueToString(ctx, this_val, g_trusted_script_url_class_id);
}

// ============================================================================
// TrustedTypePolicy callbacks
// ============================================================================

@c fn qjs_tt_policy_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_trusted_type_policy_class_id)) {
        const d = unsafe { @as(*TrustedTypePolicyData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.name);
        JS_FreeValueRT(rt, d.create_html);
        JS_FreeValueRT(rt, d.create_script);
        JS_FreeValueRT(rt, d.create_script_url);
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

@c fn qjs_tt_policy_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_trusted_type_policy_class_id)) {
        const d = unsafe { @as(*TrustedTypePolicyData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.name, mark_func);
        JS_MarkValue(rt, d.create_html, mark_func);
        JS_MarkValue(rt, d.create_script, mark_func);
        JS_MarkValue(rt, d.create_script_url, mark_func);
    }
}

@c fn qjs_tt_policy_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttIllegalCtor(ctx, new_target, argc, argv);
}

@c fn qjs_tt_policy_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedTypePolicyData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.name);
}

fn ttInvokePolicyCallback(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    kind: i32,
): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedTypePolicyData, @ptrCast(ptr)) };
    let cb = d.create_html;
    let target_class_id = g_trusted_html_class_id;
    let err_msg: []const u8 = "Policy does not implement createHTML.";
    if (kind == 1) {
        cb = d.create_script;
        target_class_id = g_trusted_script_class_id;
        err_msg = "Policy does not implement createScript.";
    } else if (kind == 2) {
        cb = d.create_script_url;
        target_class_id = g_trusted_script_url_class_id;
        err_msg = "Policy does not implement createScriptURL.";
    }

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "TrustedTypePolicy creation methods require an input value.");
    }

    if (jsIsUndefined(cb) || jsIsNull(cb) || !JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, err_msg);
    }

    // Per WebIDL, the first parameter `input` is DOMString — convert via ToString before calling cb.
    const first_str = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(first_str)) return jsException();
    defer JS_FreeValue(ctx, first_str);

    // Per WebIDL callback invocation rules, TrustedTypePolicy callbacks run with `this === undefined`.
    let res = jsUndefined();
    if (argc == 1) {
        let single_arg: [1]JSValue = [first_str];
        res = JS_Call(ctx, cb, jsUndefined(), 1, unsafe { @ptrCast(&single_arg) });
    } else {
        let call_args = ManagedVec<JSValue>.init(std.heap.c_allocator);
        call_args.push(first_str) catch return jsException();
        let i: i32 = 1;
        while (i < argc) : (i += 1) {
            const idx = @as(usize, @intCast(i));
            call_args.push(unsafe { argv[idx] }) catch return jsException();
        }
        res = JS_Call(ctx, cb, jsUndefined(), argc, unsafe { @ptrCast(call_args.asSlice().ptr) });
    }
    if (jsIsException(res)) return jsException();

    let str_val = jsUndefined();
    if (jsIsNull(res) || jsIsUndefined(res)) {
        JS_FreeValue(ctx, res);
        str_val = jsNewString(ctx, "");
    } else {
        str_val = JS_ToString(ctx, res);
        JS_FreeValue(ctx, res);
    }
    if (jsIsException(str_val)) return jsException();

    const wrapped = ttCreateValueObject(ctx, target_class_id, str_val);
    JS_FreeValue(ctx, str_val);
    return wrapped;
}

@c fn qjs_tt_policy_create_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttInvokePolicyCallback(ctx, this_val, argc, argv, 0);
}

@c fn qjs_tt_policy_create_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttInvokePolicyCallback(ctx, this_val, argc, argv, 1);
}

@c fn qjs_tt_policy_create_script_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttInvokePolicyCallback(ctx, this_val, argc, argv, 2);
}

// ============================================================================
// TrustedTypePolicyFactory callbacks
// ============================================================================

@c fn qjs_tt_factory_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_trusted_type_policy_factory_class_id)) {
        const d = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.empty_html);
        JS_FreeValueRT(rt, d.empty_script);
        JS_FreeValueRT(rt, d.default_policy);
        ttFreeOwnedBytesVec(&d.created_policy_names);
        ttFreeCspState(&d.csp_state);
        for (*entry of d.iframe_csp_states.items) {
            ttFreeCspState(&entry.csp_state);
            ttFreeOwnedBytesVec(&entry.created_policy_names);
        }
        d.iframe_csp_states.deinit();
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

@c fn qjs_tt_factory_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_trusted_type_policy_factory_class_id)) {
        const d = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.empty_html, mark_func);
        JS_MarkValue(rt, d.empty_script, mark_func);
        JS_MarkValue(rt, d.default_policy, mark_func);
    }
}

@c fn qjs_tt_factory_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ttIllegalCtor(ctx, new_target, argc, argv);
}

@c fn qjs_tt_factory_get_empty_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.empty_html);
}

@c fn qjs_tt_factory_get_empty_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.empty_script);
}

@c fn qjs_tt_factory_get_default_policy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    const d = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.default_policy);
}

fn ttReadOptionalCallback(ctx: *JSContext, opts: JSValue, prop_name: [*:0]const u8, out_cb: *JSValue): bool {
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop_name) };
    if (jsIsException(val)) return false;
    if (jsIsUndefined(val) || jsIsNull(val)) {
        JS_FreeValue(ctx, val);
        out_cb.* = jsUndefined();
        return true;
    }
    if (!JS_IsFunction(ctx, val)) {
        JS_FreeValue(ctx, val);
        * = webidlThrowTypeError(ctx, "TrustedTypePolicy callback must be a function.");
        return false;
    }
    out_cb.* = val;
    return true;
}

@c fn qjs_tt_factory_create_policy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createPolicy' on 'TrustedTypePolicyFactory': 1 argument required.");
    }

    const name_val = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(name_val)) return jsException();

    let name_len: usize = 0;
    const name_cstr = unsafe { JS_ToCStringLen2(ctx, &name_len, name_val, 0) };
    if (name_cstr == null) {
        JS_FreeValue(ctx, name_val);
        return jsException();
    }
    const name_slice = unsafe { name_cstr.?[0..name_len] };
    defer unsafe { JS_FreeCString(ctx, name_cstr); }

    const is_default = (name_len == 7) && ttEql(name_slice, "default");
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let active_iframe_idx: usize? = null;
    {
        const iframe_win = ttGetActiveIframeWin(ctx, global_obj);
        if (iframe_win.tag == JS_TAG_OBJECT) {
            const win_key = iframe_win.u.uint64;
            JS_FreeValue(ctx, iframe_win);
            active_iframe_idx = ttFindIframeCspIndex(factory, win_key);
        } else {
            JS_FreeValue(ctx, iframe_win);
        }
    }

    const sample_len = ttClipSampleByteLen(name_slice, 40);
    const policy_sample = name_slice[0..sample_len];
    let blocked_by_name = false;
    let blocked_by_dup = false;
    if (idx := active_iframe_idx) {
        let entry = &factory.iframe_csp_states.items[idx];
        for (*pol of entry.csp_state.policies.items) {
            if (!pol.has_tt_directive) continue;
            if (!ttPolicyNameAllowedByPolicy(pol, name_slice)) {
                ttDispatchViolation(
                    ctx,
                    "trusted-types-policy",
                    "trusted-types",
                    pol.original_policy.asSlice(),
                    policy_sample,
                    pol.report_only,
                );
                if (!pol.report_only) {
                    blocked_by_name = true;
                }
            } else if (!pol.allow_duplicates && ttVecContainsBytes(&entry.created_policy_names, name_slice)) {
                ttDispatchViolation(
                    ctx,
                    "trusted-types-policy",
                    "trusted-types",
                    pol.original_policy.asSlice(),
                    policy_sample,
                    pol.report_only,
                );
                if (!pol.report_only) {
                    blocked_by_dup = true;
                }
            }
        }
    } else {
        for (*pol of factory.csp_state.policies.items) {
            if (!pol.has_tt_directive) continue;
            if (!ttPolicyNameAllowedByPolicy(pol, name_slice)) {
                ttDispatchViolation(
                    ctx,
                    "trusted-types-policy",
                    "trusted-types",
                    pol.original_policy.asSlice(),
                    policy_sample,
                    pol.report_only,
                );
                if (!pol.report_only) {
                    blocked_by_name = true;
                }
            } else if (!pol.allow_duplicates && ttVecContainsBytes(&factory.created_policy_names, name_slice)) {
                ttDispatchViolation(
                    ctx,
                    "trusted-types-policy",
                    "trusted-types",
                    pol.original_policy.asSlice(),
                    policy_sample,
                    pol.report_only,
                );
                if (!pol.report_only) {
                    blocked_by_dup = true;
                }
            }
        }
    }
    if (blocked_by_name) {
        JS_FreeValue(ctx, name_val);
        return webidlThrowTypeError(ctx, "Failed to execute 'createPolicy' on 'TrustedTypePolicyFactory': Content Security Policy disallows creating a policy with the given name.");
    }
    if (blocked_by_dup) {
        JS_FreeValue(ctx, name_val);
        return webidlThrowTypeError(ctx, "Failed to execute 'createPolicy' on 'TrustedTypePolicyFactory': Policy with the given name already exists.");
    }

    if (is_default) {
        if (idx := active_iframe_idx) {
            if (ttVecContainsBytes(&factory.iframe_csp_states.items[idx].created_policy_names, "default")) {
                JS_FreeValue(ctx, name_val);
                return webidlThrowTypeError(ctx, "Policy with name \"default\" already exists.");
            }
        } else if (!jsIsNull(factory.default_policy)) {
            JS_FreeValue(ctx, name_val);
            return webidlThrowTypeError(ctx, "Policy with name \"default\" already exists.");
        }
    }

    let name_owned = OwnedBytes.fromSlice(std.heap.c_allocator, name_slice) catch {
        JS_FreeValue(ctx, name_val);
        return jsException();
    };

    let create_html = jsUndefined();
    let create_script = jsUndefined();
    let create_script_url = jsUndefined();

    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (opts.tag != JS_TAG_OBJECT) {
                name_owned.deinit();
                JS_FreeValue(ctx, name_val);
                return webidlThrowTypeError(ctx, "Failed to execute 'createPolicy' on 'TrustedTypePolicyFactory': parameter 2 is not of type 'TrustedTypePolicyOptions'.");
            }
            if (!ttReadOptionalCallback(ctx, opts, "createHTML", &create_html)) {
                name_owned.deinit();
                JS_FreeValue(ctx, name_val);
                return jsException();
            }
            if (!ttReadOptionalCallback(ctx, opts, "createScript", &create_script)) {
                name_owned.deinit();
                JS_FreeValue(ctx, create_html);
                JS_FreeValue(ctx, name_val);
                return jsException();
            }
            if (!ttReadOptionalCallback(ctx, opts, "createScriptURL", &create_script_url)) {
                name_owned.deinit();
                JS_FreeValue(ctx, create_html);
                JS_FreeValue(ctx, create_script);
                JS_FreeValue(ctx, name_val);
                return jsException();
            }
        }
    }

    const policy_obj = JS_NewObjectClass(ctx, g_trusted_type_policy_class_id);
    if (jsIsException(policy_obj)) {
        name_owned.deinit();
        JS_FreeValue(ctx, create_html);
        JS_FreeValue(ctx, create_script);
        JS_FreeValue(ctx, create_script_url);
        JS_FreeValue(ctx, name_val);
        return jsException();
    }

    let pdata = unsafe { std.heap.c_allocator.create(TrustedTypePolicyData) } catch {
        name_owned.deinit();
        JS_FreeValue(ctx, policy_obj);
        JS_FreeValue(ctx, create_html);
        JS_FreeValue(ctx, create_script);
        JS_FreeValue(ctx, create_script_url);
        JS_FreeValue(ctx, name_val);
        return jsException();
    };
    pdata.* = TrustedTypePolicyData{
        name: name_val,
        create_html: create_html,
        create_script: create_script,
        create_script_url: create_script_url,
    };
    * = JS_SetOpaque(policy_obj, pdata);

    if (idx := active_iframe_idx) {
        let entry = &factory.iframe_csp_states.items[idx];
        if (!ttVecContainsBytes(&entry.created_policy_names, name_owned.asSlice())) {
            entry.created_policy_names.push(move name_owned) catch {};
        } else {
            name_owned.deinit();
        }
    } else {
        if (!ttVecContainsBytes(&factory.created_policy_names, name_owned.asSlice())) {
            factory.created_policy_names.push(move name_owned) catch {};
        } else {
            name_owned.deinit();
        }
    }

    if (is_default) {
        if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
            JS_FreeValue(ctx, factory.default_policy);
        }
        factory.default_policy = JS_DupValue(ctx, policy_obj);
    }
    return policy_obj;
}

@c fn qjs_tt_factory_is_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    if (argc < 1) return jsBool(false);
    return jsBool(ttIsClassInstance(unsafe { argv[0] }, g_trusted_html_class_id));
}

@c fn qjs_tt_factory_is_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    if (argc < 1) return jsBool(false);
    return jsBool(ttIsClassInstance(unsafe { argv[0] }, g_trusted_script_class_id));
}

@c fn qjs_tt_factory_is_script_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    if (argc < 1) return jsBool(false);
    return jsBool(ttIsClassInstance(unsafe { argv[0] }, g_trusted_script_url_class_id));
}

fn ttSliceToAsciiLower(src: []const u8, buf: *([256]u8)): []const u8 {
    const copy_len = @min(src.len, buf.len);
    let i: usize = 0;
    while (i < copy_len) : (i += 1) {
        buf[i] = ttAsciiLower(src[i]);
    }
    return buf[0..copy_len];
}

fn ttBuildSinkName(prefix: []const u8, attr: []const u8, buf: *([300]u8)): []const u8 {
    let pos: usize = 0;
    const p_len = @min(prefix.len, buf.len);
    let i: usize = 0;
    while (i < p_len) : (i += 1) {
        buf[pos] = prefix[i];
        pos += 1;
    }
    const a_len = @min(attr.len, buf.len - pos);
    let j: usize = 0;
    while (j < a_len) : (j += 1) {
        buf[pos] = attr[j];
        pos += 1;
    }
    return buf[0..pos];
}

fn ttLookupAttributeSinkName(
    tag: []const u8,
    attr: []const u8,
    is_html: bool,
    is_svg: bool,
    is_mathml: bool,
    attr_ns_is_empty: bool,
    attr_ns_is_xlink: bool,
    buf: *([300]u8),
): []const u8 {
    if (is_html) {
        if (attr_ns_is_empty && ttIsEventHandlerAttr(attr)) {
            return ttBuildSinkName("Element ", attr, buf);
        }
        if (attr_ns_is_empty && ttEql(tag, "iframe") && ttEql(attr, "srcdoc")) {
            return "HTMLIFrameElement srcdoc";
        }
        if (attr_ns_is_empty && ttEql(tag, "script") && ttEql(attr, "src")) {
            return "HTMLScriptElement src";
        }
    } else if (is_svg) {
        if (attr_ns_is_empty && ttIsEventHandlerAttr(attr)) {
            return ttBuildSinkName("Element ", attr, buf);
        }
        if ((attr_ns_is_empty || attr_ns_is_xlink) && ttEql(tag, "script") && ttEql(attr, "href")) {
            return "SVGScriptElement href";
        }
    } else if (is_mathml) {
        if (attr_ns_is_empty && ttIsEventHandlerAttr(attr)) {
            return ttBuildSinkName("Element ", attr, buf);
        }
    }
    return "Element setAttribute";
}

fn ttLookupAttributeType(
    tag: []const u8,
    attr: []const u8,
    is_html: bool,
    is_svg: bool,
    is_mathml: bool,
    attr_ns_is_empty: bool,
    attr_ns_is_xlink: bool,
): ([]const u8)? {
    if (is_html) {
        if (!attr_ns_is_empty) return null;
        if (ttIsEventHandlerAttr(attr)) return "TrustedScript";
        if (ttEql(tag, "iframe") && ttEql(attr, "srcdoc")) return "TrustedHTML";
        if (ttEql(tag, "script") && ttEql(attr, "src")) return "TrustedScriptURL";
        return null;
    }

    if (is_svg) {
        if (attr_ns_is_empty && ttIsEventHandlerAttr(attr)) return "TrustedScript";
        if ((attr_ns_is_empty || attr_ns_is_xlink) && ttEql(tag, "script") && ttEql(attr, "href")) {
            return "TrustedScriptURL";
        }
        return null;
    }

    if (is_mathml) {
        if (attr_ns_is_empty && ttIsEventHandlerAttr(attr)) return "TrustedScript";
        return null;
    }

    return null;
}

@c fn qjs_tt_factory_get_attribute_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getAttributeType' on 'TrustedTypePolicyFactory': 2 arguments required.");
    }

    let tag_buf: [256]u8 = [0; 256];
    let attr_buf: [256]u8 = [0; 256];
    let ns_buf: [256]u8 = [0; 256];
    let attr_ns_buf: [256]u8 = [0; 256];

    const tag = ttToAsciiLowerSlice(ctx, unsafe { argv[0] }, &tag_buf);
    const attr = ttToAsciiLowerSlice(ctx, unsafe { argv[1] }, &attr_buf);

    let is_html = true;
    let is_svg = false;
    let is_mathml = false;
    if (argc >= 3) {
        const ns_arg = unsafe { argv[2] };
        if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
            if (ns_slice := ttReadExactSlice(ctx, ns_arg, &ns_buf)) {
                if (ns_slice.len == 0 || ttEql(ns_slice, HTML_NAMESPACE)) {
                    is_html = true;
                } else if (ttEql(ns_slice, SVG_NAMESPACE)) {
                    is_html = false;
                    is_svg = true;
                } else if (ttEql(ns_slice, MATHML_NAMESPACE)) {
                    is_html = false;
                    is_mathml = true;
                } else {
                    is_html = false;
                }
            } else {
                is_html = false;
            }
        }
    }

    let attr_ns_is_empty = true;
    let attr_ns_is_xlink = false;
    if (argc >= 4) {
        const attr_ns_arg = unsafe { argv[3] };
        if (!jsIsUndefined(attr_ns_arg) && !jsIsNull(attr_ns_arg)) {
            if (ans := ttReadExactSlice(ctx, attr_ns_arg, &attr_ns_buf)) {
                if (ans.len == 0) {
                    attr_ns_is_empty = true;
                } else if (ttEql(ans, XLINK_NAMESPACE)) {
                    attr_ns_is_empty = false;
                    attr_ns_is_xlink = true;
                } else {
                    return jsNull();
                }
            } else {
                return jsNull();
            }
        }
    }

    if (type_name := ttLookupAttributeType(tag, attr, is_html, is_svg, is_mathml, attr_ns_is_empty, attr_ns_is_xlink)) {
        return jsNewString(ctx, type_name);
    }
    return jsNull();
}

@c fn qjs_tt_factory_get_property_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_trusted_type_policy_factory_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getPropertyType' on 'TrustedTypePolicyFactory': 2 arguments required.");
    }

    let tag_buf: [256]u8 = [0; 256];
    let prop_buf: [256]u8 = [0; 256];
    let ns_buf: [256]u8 = [0; 256];

    const tag = ttToAsciiLowerSlice(ctx, unsafe { argv[0] }, &tag_buf);
    const prop = ttReadExactSlice(ctx, unsafe { argv[1] }, &prop_buf) ?? return jsNull();

    let is_html = true;
    if (argc >= 3) {
        const ns_arg = unsafe { argv[2] };
        if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
            if (ns_slice := ttReadExactSlice(ctx, ns_arg, &ns_buf)) {
                is_html = ns_slice.len == 0 || ttEql(ns_slice, HTML_NAMESPACE);
            } else {
                is_html = false;
            }
        }
    }

    if (!is_html) return jsNull();

    if (ttEql(prop, "innerHTML") || ttEql(prop, "outerHTML")) {
        return jsNewString(ctx, "TrustedHTML");
    }
    if (ttEql(tag, "iframe") && ttEql(prop, "srcdoc")) {
        return jsNewString(ctx, "TrustedHTML");
    }
    if (ttEql(tag, "script")) {
        if (ttEql(prop, "src")) return jsNewString(ctx, "TrustedScriptURL");
        if (ttEql(prop, "text") || ttEql(prop, "textContent") || ttEql(prop, "innerText")) {
            return jsNewString(ctx, "TrustedScript");
        }
    }
    return jsNull();
}

// ============================================================================
// Registration & Sink Helpers
// ============================================================================

fn ttRegisterValueInterface(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    class_id: *u32,
    name: [*:0]const u8,
    finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?,
    gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?))?,
    ctor_fn: (@c fn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    to_string_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
) {
    if (class_id.* == 0) * = JS_NewClassID(rt, class_id);
    let def = JSClassDef{
        class_name: name,
        finalizer: finalizer,
        gc_mark: gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &def);
    const name_slice = std.mem.span(name);
    webidlRegisterDescriptor(class_id.*, 0, name_slice);

    const proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, proto, "toString", to_string_fn, 0);
    webidlDefineMethod(ctx, proto, "toJSON", to_string_fn, 0);
    webidlDefineMethod(ctx, proto, "valueOf", to_string_fn, 0);
    webidlDefineToStringTag(ctx, proto, name_slice);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name, 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, proto);
}

pub fn registerTrustedTypesClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. TrustedHTML
    ttRegisterValueInterface(
        ctx,
        rt,
        global_obj,
        &g_trusted_html_class_id,
        "TrustedHTML",
        qjs_trusted_html_finalizer,
        qjs_trusted_html_gc_mark,
        qjs_trusted_html_ctor,
        qjs_trusted_html_to_string,
    );

    // 2. TrustedScript
    ttRegisterValueInterface(
        ctx,
        rt,
        global_obj,
        &g_trusted_script_class_id,
        "TrustedScript",
        qjs_trusted_script_finalizer,
        qjs_trusted_script_gc_mark,
        qjs_trusted_script_ctor,
        qjs_trusted_script_to_string,
    );

    // 3. TrustedScriptURL
    ttRegisterValueInterface(
        ctx,
        rt,
        global_obj,
        &g_trusted_script_url_class_id,
        "TrustedScriptURL",
        qjs_trusted_script_url_finalizer,
        qjs_trusted_script_url_gc_mark,
        qjs_trusted_script_url_ctor,
        qjs_trusted_script_url_to_string,
    );

    // 4. TrustedTypePolicy
    if (g_trusted_type_policy_class_id == 0) * = JS_NewClassID(rt, &g_trusted_type_policy_class_id);
    let policy_def = JSClassDef{
        class_name: "TrustedTypePolicy",
        finalizer: qjs_tt_policy_finalizer,
        gc_mark: qjs_tt_policy_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_trusted_type_policy_class_id, &policy_def);
    webidlRegisterDescriptor(g_trusted_type_policy_class_id, 0, "TrustedTypePolicy");

    const policy_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, policy_proto, "name", qjs_tt_policy_get_name, null);
    webidlDefineMethod(ctx, policy_proto, "createHTML", qjs_tt_policy_create_html, 1);
    webidlDefineMethod(ctx, policy_proto, "createScript", qjs_tt_policy_create_script, 1);
    webidlDefineMethod(ctx, policy_proto, "createScriptURL", qjs_tt_policy_create_script_url, 1);
    webidlDefineToStringTag(ctx, policy_proto, "TrustedTypePolicy");
    JS_SetClassProto(ctx, g_trusted_type_policy_class_id, JS_DupValue(ctx, policy_proto));

    const policy_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tt_policy_ctor, "TrustedTypePolicy", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, policy_ctor, policy_proto);
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "TrustedTypePolicy", JS_DupValue(ctx, policy_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    JS_FreeValue(ctx, policy_ctor);
    JS_FreeValue(ctx, policy_proto);

    // 5. TrustedTypePolicyFactory + global.trustedTypes
    if (g_trusted_type_policy_factory_class_id == 0) * = JS_NewClassID(rt, &g_trusted_type_policy_factory_class_id);
    let factory_def = JSClassDef{
        class_name: "TrustedTypePolicyFactory",
        finalizer: qjs_tt_factory_finalizer,
        gc_mark: qjs_tt_factory_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_trusted_type_policy_factory_class_id, &factory_def);
    webidlRegisterDescriptor(g_trusted_type_policy_factory_class_id, 0, "TrustedTypePolicyFactory");

    const factory_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, factory_proto, "emptyHTML", qjs_tt_factory_get_empty_html, null);
    webidlDefineGetterSetter(ctx, factory_proto, "emptyScript", qjs_tt_factory_get_empty_script, null);
    webidlDefineGetterSetter(ctx, factory_proto, "defaultPolicy", qjs_tt_factory_get_default_policy, null);
    webidlDefineMethod(ctx, factory_proto, "createPolicy", qjs_tt_factory_create_policy, 1);
    webidlDefineMethod(ctx, factory_proto, "isHTML", qjs_tt_factory_is_html, 1);
    webidlDefineMethod(ctx, factory_proto, "isScript", qjs_tt_factory_is_script, 1);
    webidlDefineMethod(ctx, factory_proto, "isScriptURL", qjs_tt_factory_is_script_url, 1);
    webidlDefineMethod(ctx, factory_proto, "getAttributeType", qjs_tt_factory_get_attribute_type, 2);
    webidlDefineMethod(ctx, factory_proto, "getPropertyType", qjs_tt_factory_get_property_type, 2);
    webidlDefineToStringTag(ctx, factory_proto, "TrustedTypePolicyFactory");
    JS_SetClassProto(ctx, g_trusted_type_policy_factory_class_id, JS_DupValue(ctx, factory_proto));

    const factory_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tt_factory_ctor, "TrustedTypePolicyFactory", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, factory_ctor, factory_proto);
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "TrustedTypePolicyFactory", JS_DupValue(ctx, factory_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };

    const factory_inst = JS_NewObjectClass(ctx, g_trusted_type_policy_factory_class_id);
    if (!jsIsException(factory_inst)) {
        const empty_str = jsNewString(ctx, "");
        const empty_html = ttCreateValueObject(ctx, g_trusted_html_class_id, empty_str);
        const empty_script = ttCreateValueObject(ctx, g_trusted_script_class_id, empty_str);
        JS_FreeValue(ctx, empty_str);

        if (fdata := unsafe { std.heap.c_allocator.create(TrustedTypePolicyFactoryData) } catch null) {
            fdata.* = TrustedTypePolicyFactoryData{
                empty_html: empty_html,
                empty_script: empty_script,
                default_policy: jsNull(),
                created_policy_names: ManagedVec<OwnedBytes>.init(std.heap.c_allocator),
                csp_state: TrustedTypesCspState{
                    policies: ManagedVec<TrustedTypesCspPolicy>.init(std.heap.c_allocator),
                },
                iframe_csp_states: ManagedVec<IframeCspEntry>.init(std.heap.c_allocator),
            };
            * = JS_SetOpaque(factory_inst, fdata);
            * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "trustedTypes", JS_DupValue(ctx, factory_inst), JS_PROP_CONFIGURABLE) };
        } else {
            JS_FreeValue(ctx, empty_html);
            JS_FreeValue(ctx, empty_script);
        }
        JS_FreeValue(ctx, factory_inst);
    }

    JS_FreeValue(ctx, factory_ctor);
    JS_FreeValue(ctx, factory_proto);

    // Expose per-iframe Trusted Types CSP configuration hook used by html_image_iframe_impl.cp.
    const iframe_csp_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_configure_iframe_csp, "__capsurf_configure_iframe_tt_csp", 3, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_configure_iframe_tt_csp", iframe_csp_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    const nav_tt_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_check_js_url_nav, "__capsurf_native_check_js_url_tt", 2, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_native_check_js_url_tt", nav_tt_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };

    // Expose temporary native helpers for eval/Function/toggleAttribute/srcdoc enforcement wrappers.
    const req_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_require_script_eval, "__capsurf_tt_require_script_eval", 2, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_tt_require_script_eval", JS_DupValue(ctx, req_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_tt_require_script", req_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    const bypass_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_set_bypass, "__capsurf_tt_set_bypass", 1, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_tt_set_bypass", bypass_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    const set_src_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_set_eval_source_url, "__capsurf_tt_set_eval_source_url", 2, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_tt_set_eval_source_url", set_src_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    const script_data_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_script_data, "__capsurf_tt_script_data", 1, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_tt_script_data", script_data_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };

    const tt_rt = unsafe { JS_GetRuntime(ctx) };
    unsafe { JS_SetEvalPrepHook(tt_rt, qjs_tt_eval_prep_hook, null); }

    // Wrap global Function, AsyncFunction, GeneratorFunction, AsyncGeneratorFunction,
    // Element.prototype.toggleAttribute, and HTMLIFrameElement.prototype.srcdoc setter
    // per W3C Trusted Types spec.
    // Note: global eval() uses native JS_SetEvalPrepHook so direct eval keeps lexical scope!
    const eval_wrap_js: []const u8 =
        "(function(g){" ++
        "var req=g.__capsurf_tt_require_script_eval;" ++
        "var bypass=g.__capsurf_tt_set_bypass;" ++
        "var setSrcUrl=g.__capsurf_tt_set_eval_source_url;" ++
        "var getScriptData=g.__capsurf_tt_script_data;" ++
        "try{delete g.__capsurf_tt_require_script_eval;}catch(_){}" ++
        "try{delete g.__capsurf_tt_set_bypass;}catch(_){}" ++
        "try{delete g.__capsurf_tt_set_eval_source_url;}catch(_){}" ++
        "try{delete g.__capsurf_tt_script_data;}catch(_){}" ++
        "if(typeof req!=='function'||typeof getScriptData!=='function')return;" ++
        "var tt=g.trustedTypes;" ++
        "if(!tt)return;" ++
        "if(typeof g.__capsurf_orig_eval!=='function'&&typeof g.eval==='function')g.__capsurf_orig_eval=g.eval;" ++
        "if(typeof g.__capsurf_orig_Function!=='function'&&typeof g.Function==='function')g.__capsurf_orig_Function=g.Function;" ++
        "function wrapFnCtor(origCtor,fnPrefix){" ++
        "if(typeof origCtor!=='function'||origCtor.__capsurf_tt_wrapped)return origCtor;" ++
        "var w=function(){" ++
        "var len=arguments.length;" ++
        "if(len>0){" ++
        "var rawArgs=new Array(len);" ++
        "var allTrusted=true;" ++
        "for(var i=0;i<len;i++){" ++
        "var a=arguments[i];" ++
        "if(tt.isScript(a)){rawArgs[i]=getScriptData(a);}else{allTrusted=false;rawArgs[i]=String(a);}" ++
        "}" ++
        "if(!allTrusted){" ++
        "var params=len>1?rawArgs.slice(0,len-1).join(','):'';" ++
        "var body=rawArgs[len-1];" ++
        "var fullSrc=fnPrefix+params+'\\n) {\\n'+body+'\\n}';" ++
        "var checked=req(fullSrc,'Function');" ++
        "if(checked!==fullSrc)throw new g.EvalError('Refused to evaluate a string as JavaScript because a Trusted Types default policy modified it.');" ++
        "}" ++
        "return origCtor.apply(this,rawArgs);" ++
        "}" ++
        "return origCtor.apply(this,arguments);" ++
        "};" ++
        "w.__capsurf_tt_wrapped=true;" ++
        "try{Object.defineProperty(w,'name',{value:origCtor.name||'Function',configurable:true});" ++
        "Object.defineProperty(w,'length',{value:origCtor.length,configurable:true});}catch(_){}" ++
        "w.prototype=origCtor.prototype;" ++
        "try{Object.defineProperty(origCtor.prototype,'constructor',{value:w,writable:true,configurable:true,enumerable:false});}catch(_){}" ++
        "return w;" ++
        "}" ++
        "var origFn=g.__capsurf_orig_Function||g.Function;" ++
        "if(typeof origFn==='function'&&!g.Function.__capsurf_tt_wrapped){" ++
        "var wFn=wrapFnCtor(origFn,'function anonymous(');" ++
        "try{Object.defineProperty(g,'Function',{value:wFn,writable:true,configurable:true,enumerable:false});}catch(_){g.Function=wFn;}" ++
        "}" ++
        "try{wrapFnCtor((async function(){}).constructor,'async function anonymous(');}catch(_){}" ++
        "try{wrapFnCtor((function*(){}).constructor,'function* anonymous(');}catch(_){}" ++
        "try{wrapFnCtor((async function*(){}).constructor,'async function* anonymous(');}catch(_){}" ++
        "if(typeof bypass==='function'){" ++
        "var origToggle=g.Element&&g.Element.prototype&&g.Element.prototype.toggleAttribute;" ++
        "if(typeof origToggle==='function'&&!origToggle.__capsurf_tt_wrapped){" ++
        "var wToggle=function toggleAttribute(){var prev=bypass(1);try{return origToggle.apply(this,arguments);}finally{bypass(prev);}};" ++
        "wToggle.__capsurf_tt_wrapped=true;" ++
        "try{Object.defineProperty(wToggle,'length',{value:origToggle.length,configurable:true});}catch(_){}" ++
        "try{Object.defineProperty(g.Element.prototype,'toggleAttribute',{value:wToggle,writable:true,configurable:true,enumerable:false});}catch(_){}" ++
        "}" ++
        "var sd=g.HTMLIFrameElement&&g.HTMLIFrameElement.prototype&&Object.getOwnPropertyDescriptor(g.HTMLIFrameElement.prototype,'srcdoc');" ++
        "if(sd&&typeof sd.set==='function'&&!sd.set.__capsurf_tt_wrapped){" ++
        "var origSdSet=sd.set;" ++
        "var wSdSet=function set(v){var prev=bypass(3);try{return origSdSet.call(this,v);}finally{bypass(prev);}};" ++
        "wSdSet.__capsurf_tt_wrapped=true;" ++
        "try{Object.defineProperty(g.HTMLIFrameElement.prototype,'srcdoc',{get:sd.get,set:wSdSet,enumerable:sd.enumerable,configurable:sd.configurable});}catch(_){}" ++
        "}" ++
        "}" ++
        "})(globalThis);";
    const ew_res = unsafe { JS_Eval(ctx, eval_wrap_js.ptr, eval_wrap_js.len, "<tt-eval-wrap>", 0) };
    if (jsIsException(ew_res)) {
        const ew_exc = JS_GetException(ctx);
        JS_FreeValue(ctx, ew_exc);
    } else {
        JS_FreeValue(ctx, ew_res);
    }
}

@c fn qjs_tt_script_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return jsNewString(ctx, "");
    }
    return ttExtractValue(ctx, unsafe { argv[0] }, g_trusted_script_class_id);
}

@c fn qjs_tt_set_bypass(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const prev = g_tt_bypass_mode;
    let mode: i32 = 0;
    if (argc >= 1) {
        if (unsafe { JS_ToInt32(ctx, &mode, argv[0]) } < 0) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            mode = 0;
        }
    }
    g_tt_bypass_mode = mode;
    return jsInt(prev);
}

@c fn qjs_tt_set_eval_source_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const prev_val = if (g_tt_eval_source_url_len > 0)
        jsNewString(ctx, g_tt_eval_source_url_buf[0..g_tt_eval_source_url_len])
    else
        jsNewString(ctx, "");

    if (argc < 1) {
        g_tt_eval_source_url_len = 0;
        return prev_val;
    }

    let parse_mode: i32 = 0;
    if (argc >= 2) {
        if (unsafe { JS_ToInt32(ctx, &parse_mode, argv[1]) } < 0) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            parse_mode = 0;
        }
    }

    let src_len: usize = 0;
    const src_cstr = unsafe { JS_ToCStringLen2(ctx, &src_len, argv[0], 0) };
    if (src_cstr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return prev_val;
    }
    defer unsafe { JS_FreeCString(ctx, src_cstr); }
    const src_slice = unsafe { src_cstr.?[0..src_len] };

    const target = if (parse_mode != 0) ttExtractSourceUrl(src_slice) else ttTrimAsciiWhitespace(src_slice);
    if (parse_mode != 0 && target.len == 0) {
        return prev_val;
    }
    const copy_len = @min(target.len, g_tt_eval_source_url_buf.len);
    let i: usize = 0;
    while (i < copy_len) : (i += 1) {
        g_tt_eval_source_url_buf[i] = target[i];
    }
    g_tt_eval_source_url_len = copy_len;
    return prev_val;
}

@c fn qjs_tt_eval_prep_hook(ctx: *JSContext, val: JSValue, is_direct: bool, opaque: (*void)?): JSValue {
    * = is_direct;
    * = opaque;
    if (g_tt_bypass_mode > 0) return JS_DupValue(ctx, val);
    if (ttIsTrustedScript(ctx, val)) {
        return ttExtractValue(ctx, val, g_trusted_script_class_id);
    }
    if (val.tag != JS_TAG_STRING) {
        return JS_DupValue(ctx, val);
    }
    const res = ttRequireScript(ctx, val, "eval");
    if (!jsIsException(res)) {
        let orig_len: usize = 0;
        const orig_ptr = unsafe { JS_ToCStringLen2(ctx, &orig_len, val, 0) };
        let res_len: usize = 0;
        const res_ptr = unsafe { JS_ToCStringLen2(ctx, &res_len, res, 0) };
        let modified = false;
        if (orig_ptr != null && res_ptr != null) {
            modified = !std.mem.eql(u8, unsafe { orig_ptr.?[0..orig_len] }, unsafe { res_ptr.?[0..res_len] });
        }
        if (orig_ptr != null) unsafe { JS_FreeCString(ctx, orig_ptr); }
        if (res_ptr != null) unsafe { JS_FreeCString(ctx, res_ptr); }
        if (modified) {
            JS_FreeValue(ctx, res);
            return webidlThrowError(ctx, "EvalError", "Refused to evaluate a string as JavaScript because a Trusted Types default policy modified it.");
        }
        // Also enforce CSP script-src / default-src without 'unsafe-eval' (e.g. in DedicatedWorkers).
        if (ttCspBlocksEval(ctx)) {
            JS_FreeValue(ctx, res);
            return webidlThrowError(ctx, "EvalError", "Refused to evaluate a string as JavaScript because 'unsafe-eval' is not an allowed source of script in the Content Security Policy.");
        }
        return res;
    }
    const exc = JS_GetException(ctx);
    const name_val = unsafe { JS_GetPropertyStr(ctx, exc, "name") };
    let is_type_error = false;
    if (!jsIsException(name_val) && !jsIsUndefined(name_val) && !jsIsNull(name_val)) {
        let nbuf: [256]u8 = [0; 256];
        if (ns := ttReadExactSlice(ctx, name_val, &nbuf)) {
            is_type_error = ttEql(ns, "TypeError");
        }
    }
    JS_FreeValue(ctx, name_val);
    if (is_type_error) {
        let msg_buf: [256]u8 = [0; 256];
        let msg: []const u8 = "Refused to evaluate a string as JavaScript because 'require-trusted-types-for' requires a TrustedScript.";
        const msg_val = unsafe { JS_GetPropertyStr(ctx, exc, "message") };
        if (!jsIsException(msg_val) && !jsIsUndefined(msg_val) && !jsIsNull(msg_val)) {
            if (ms := ttReadExactSlice(ctx, msg_val, &msg_buf)) {
                if (ms.len > 0) msg = ms;
            }
        }
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, exc);
        return webidlThrowError(ctx, "EvalError", msg);
    }
    return unsafe { JS_Throw(ctx, exc) };
}

@c fn qjs_tt_require_script_eval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const val = unsafe { argv[0] };
    let sink_buf: [64]u8 = [0; 64];
    let sink_name: []const u8 = "eval";
    if (argc >= 2) {
        const sarg = unsafe { argv[1] };
        if (!jsIsUndefined(sarg) && !jsIsNull(sarg)) {
            let slen: usize = 0;
            const scstr = unsafe { JS_ToCStringLen2(ctx, &slen, sarg, 0) };
            if (scstr != null) {
                const copy_len = @min(slen, sink_buf.len);
                let i: usize = 0;
                while (i < copy_len) : (i += 1) {
                    sink_buf[i] = unsafe { scstr.?[i] };
                }
                unsafe { JS_FreeCString(ctx, scstr); }
                if (copy_len > 0) sink_name = sink_buf[0..copy_len];
            }
        }
    }

    const res = ttRequireScript(ctx, val, sink_name);
    if (!jsIsException(res)) return res;

    const exc = JS_GetException(ctx);
    const name_val = unsafe { JS_GetPropertyStr(ctx, exc, "name") };
    let is_type_error = false;
    if (!jsIsException(name_val) && !jsIsUndefined(name_val) && !jsIsNull(name_val)) {
        let nbuf: [256]u8 = [0; 256];
        if (ns := ttReadExactSlice(ctx, name_val, &nbuf)) {
            is_type_error = ttEql(ns, "TypeError");
        }
    }
    JS_FreeValue(ctx, name_val);

    if (is_type_error) {
        let msg_buf: [256]u8 = [0; 256];
        let msg: []const u8 = "Refused to evaluate a string as JavaScript because 'require-trusted-types-for' requires a TrustedScript.";
        const msg_val = unsafe { JS_GetPropertyStr(ctx, exc, "message") };
        if (!jsIsException(msg_val) && !jsIsUndefined(msg_val) && !jsIsNull(msg_val)) {
            if (ms := ttReadExactSlice(ctx, msg_val, &msg_buf)) {
                if (ms.len > 0) msg = ms;
            }
        }
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, exc);
        return webidlThrowError(ctx, "EvalError", msg);
    }

    return unsafe { JS_Throw(ctx, exc) };
}

pub fn ttIsHtml(ctx: *JSContext, val: JSValue): bool {
    * = ctx;
    return ttIsClassInstance(val, g_trusted_html_class_id);
}

fn ttExtractValue(ctx: *JSContext, val: JSValue, class_id: u32): JSValue {
    if (ttIsClassInstance(val, class_id)) {
        if (ptr := JS_GetOpaque(val, class_id)) {
            const d = unsafe { @as(*TrustedValueData, @ptrCast(ptr)) };
            return JS_DupValue(ctx, d.value);
        }
    }
    return JS_DupValue(ctx, val);
}

pub fn ttExtractHtmlValue(ctx: *JSContext, val: JSValue): JSValue {
    return ttExtractValue(ctx, val, g_trusted_html_class_id);
}

pub fn ttIsTrustedScript(ctx: *JSContext, val: JSValue): bool {
    * = ctx;
    return ttIsClassInstance(val, g_trusted_script_class_id);
}

fn ttCspBlocksEval(ctx: *JSContext): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, g, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (jsIsException(tt_obj) || tt_obj.tag != JS_TAG_OBJECT) return false;
    const f_ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id);
    if (f_ptr == null) return false;
    const fd = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(f_ptr.?)) };
    for (pol of fd.csp_state.policies.items) {
        if (!pol.report_only && pol.blocks_eval) return true;
    }
    return false;
}

fn ttParseCspPolicyIntoState(csp: *TrustedTypesCspState, policy_text: []const u8, report_only: bool) {
    let require_tt_for_script = false;
    let has_tt_directive = false;
    let allow_duplicates = false;
    let allow_none = false;
    let allow_wildcard = false;
    let seen_script_src = false;
    let script_src_unsafe_eval = false;
    let seen_default_src = false;
    let default_src_unsafe_eval = false;
    let allowed_policies = ManagedVec<OwnedBytes>.init(std.heap.c_allocator);
    let seen_tt_directive = false;
    let seen_req_directive = false;
    let dir_start: usize = 0;
    let i: usize = 0;
    while (i <= policy_text.len) : (i += 1) {
        if (i == policy_text.len || policy_text[i] == ';') {
            const dir_raw = ttTrimAsciiWhitespace(policy_text[dir_start..i]);
            dir_start = i + 1;
            if (dir_raw.len == 0) continue;
            let has_non_ascii = false;
            for (b of dir_raw) {
                if (b > 0x7F) {
                    has_non_ascii = true;
                    break;
                }
            }
            if (has_non_ascii) continue;

            let name_end: usize = 0;
            while (name_end < dir_raw.len && !ttIsAsciiWhitespace(dir_raw[name_end])) : (name_end += 1) {}
            const dir_name = dir_raw[0..name_end];
            const dir_val = ttTrimAsciiWhitespace(dir_raw[name_end..]);

            if (ttEqlIgnoreCase(dir_name, "require-trusted-types-for")) {
                if (seen_req_directive) continue;
                seen_req_directive = true;
                let tok_start: usize = 0;
                let j: usize = 0;
                while (j <= dir_val.len) : (j += 1) {
                    if (j == dir_val.len || ttIsAsciiWhitespace(dir_val[j])) {
                        if (j > tok_start) {
                            const tok = dir_val[tok_start..j];
                            if (ttEqlIgnoreCase(tok, "'script'")) {
                                require_tt_for_script = true;
                            }
                        }
                        tok_start = j + 1;
                    }
                }
            } else if (ttEqlIgnoreCase(dir_name, "trusted-types")) {
                if (seen_tt_directive) continue;
                seen_tt_directive = true;
                has_tt_directive = true;
                let tok_start: usize = 0;
                let j: usize = 0;
                while (j <= dir_val.len) : (j += 1) {
                    if (j == dir_val.len || ttIsAsciiWhitespace(dir_val[j])) {
                        if (j > tok_start) {
                            const tok = dir_val[tok_start..j];
                            if (ttEqlIgnoreCase(tok, "'allow-duplicates'")) {
                                allow_duplicates = true;
                            } else if (ttEqlIgnoreCase(tok, "'none'")) {
                                allow_none = true;
                            } else if (ttEql(tok, "*")) {
                                allow_wildcard = true;
                            } else if (ttIsValidPolicyName(tok)) {
                                if (!ttVecContainsBytes(&allowed_policies, tok)) {
                                    let tok_ob = OwnedBytes.fromSlice(std.heap.c_allocator, tok) catch continue;
                                    allowed_policies.push(move tok_ob) catch {};
                                }
                            }
                        }
                        tok_start = j + 1;
                    }
                }
            } else if (ttEqlIgnoreCase(dir_name, "script-src")) {
                if (!seen_script_src) {
                    seen_script_src = true;
                    let tok_start: usize = 0;
                    let j: usize = 0;
                    while (j <= dir_val.len) : (j += 1) {
                        if (j == dir_val.len || ttIsAsciiWhitespace(dir_val[j])) {
                            if (j > tok_start && ttEqlIgnoreCase(dir_val[tok_start..j], "'unsafe-eval'")) {
                                script_src_unsafe_eval = true;
                            }
                            tok_start = j + 1;
                        }
                    }
                }
            } else if (ttEqlIgnoreCase(dir_name, "default-src")) {
                if (!seen_default_src) {
                    seen_default_src = true;
                    let tok_start: usize = 0;
                    let j: usize = 0;
                    while (j <= dir_val.len) : (j += 1) {
                        if (j == dir_val.len || ttIsAsciiWhitespace(dir_val[j])) {
                            if (j > tok_start && ttEqlIgnoreCase(dir_val[tok_start..j], "'unsafe-eval'")) {
                                default_src_unsafe_eval = true;
                            }
                            tok_start = j + 1;
                        }
                    }
                }
            }
        }
    }

    const blocks_eval = !report_only && ((seen_script_src && !script_src_unsafe_eval) || (!seen_script_src && seen_default_src && !default_src_unsafe_eval));

    if (!seen_req_directive && !seen_tt_directive && !blocks_eval) {
        ttFreeOwnedBytesVec(&allowed_policies);
        return;
    }

    let orig_pol = OwnedBytes.fromSlice(std.heap.c_allocator, policy_text) catch {
        ttFreeOwnedBytesVec(&allowed_policies);
        return;
    };
    let pol = TrustedTypesCspPolicy{
        require_tt_for_script: require_tt_for_script,
        has_tt_directive: has_tt_directive,
        allow_duplicates: allow_duplicates,
        allow_none: allow_none,
        allow_wildcard: allow_wildcard,
        report_only: report_only,
        blocks_eval: blocks_eval,
        allowed_policies: move allowed_policies,
        original_policy: move orig_pol,
    };
    csp.policies.push(move pol) catch {};
}

fn ttParseCspHeaderIntoState(csp: *TrustedTypesCspState, header_val: []const u8, report_only: bool) {
    let pol_start: usize = 0;
    let i: usize = 0;
    while (i <= header_val.len) : (i += 1) {
        if (i == header_val.len || header_val[i] == ',' || header_val[i] == '\n' || header_val[i] == '\r') {
            const pol_raw = ttTrimAsciiWhitespace(header_val[pol_start..i]);
            pol_start = i + 1;
            if (pol_raw.len > 0) {
                ttParseCspPolicyIntoState(csp, pol_raw, report_only);
            }
        }
    }
}

@c fn qjs_tt_check_js_url_nav(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const raw_arg = unsafe { argv[0] };
    if (jsIsNull(raw_arg) || jsIsUndefined(raw_arg)) return jsUndefined();
    let rlen: usize = 0;
    const rptr = unsafe { JS_ToCStringLen2(ctx, &rlen, raw_arg, 0) };
    if (rptr == null) return jsUndefined();
    defer unsafe { JS_FreeCString(ctx, rptr); }
    const raw_slice = unsafe { rptr.?[0..rlen] };
    const trimmed = std.mem.trimStart(u8, raw_slice, " \t\n\r\x0c");
    if (!std.ascii.startsWithIgnoreCase(trimmed, "javascript:")) {
        return jsNewString(ctx, raw_slice);
    }
    const body = trimmed["javascript:".len..];
    let dec_buf = OwnedBytes.init(std.heap.c_allocator);
    defer dec_buf.deinit();
    let i: usize = 0;
    while (i < body.len) : (i += 1) {
        if (body[i] == '%' && i + 2 < body.len) {
            const hi = std.fmt.charToDigit(body[i + 1], 16) catch 255;
            const lo = std.fmt.charToDigit(body[i + 2], 16) catch 255;
            if (hi < 16 && lo < 16) {
                const byte_arr: [1]u8 = [ @as(u8, (hi << 4) | lo) ];
                dec_buf.appendSlice(byte_arr[0..1]) catch {};
                i += 2;
                continue;
            }
        }
        dec_buf.appendSlice(body[i..i + 1]) catch {};
    }
    let sink_slice: []const u8 = "Location href";
    let sink_ptr: ([*]const u8)? = null;
    if (argc >= 2) {
        const sarg = unsafe { argv[1] };
        if (!jsIsNull(sarg) && !jsIsUndefined(sarg)) {
            let slen: usize = 0;
            const sp = unsafe { JS_ToCStringLen2(ctx, &slen, sarg, 0) };
            if (sp != null) {
                sink_ptr = sp;
                sink_slice = unsafe { sp.?[0..slen] };
            }
        }
    }
    defer if (sp := sink_ptr) {
        unsafe { JS_FreeCString(ctx, sp); }
    }
    return ttRequireScriptForNavigation(ctx, dec_buf.asSlice(), sink_slice);
}

@c fn qjs_tt_configure_iframe_csp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_trusted_type_policy_factory_class_id == 0) return jsUndefined();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let win_key: u64 = 0;
    if (argc >= 3 && unsafe { argv[2] }.tag == JS_TAG_OBJECT) {
        win_key = unsafe { argv[2] }.u.uint64;
    } else {
        const iframe_win = ttGetActiveIframeWin(ctx, global_obj);
        if (iframe_win.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, iframe_win);
            return jsUndefined();
        }
        win_key = iframe_win.u.uint64;
        JS_FreeValue(ctx, iframe_win);
    }

    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return jsUndefined();
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };

    let idx: usize = 0;
    if (existing_idx := ttFindIframeCspIndex(factory, win_key)) {
        idx = existing_idx;
        ttFreeCspStatePolicies(&factory.iframe_csp_states.items[idx].csp_state);
        for (*pn of factory.iframe_csp_states.items[idx].created_policy_names.items) {
            pn.deinit();
        }
        factory.iframe_csp_states.items[idx].created_policy_names.clear();
    } else {
        let entry = IframeCspEntry{
            win_key: win_key,
            csp_state: TrustedTypesCspState{
                policies: ManagedVec<TrustedTypesCspPolicy>.init(std.heap.c_allocator),
            },
            created_policy_names: ManagedVec<OwnedBytes>.init(std.heap.c_allocator),
        };
        factory.iframe_csp_states.push(move entry) catch return jsUndefined();
        idx = factory.iframe_csp_states.items.len - 1;
    }
    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        JS_FreeValue(ctx, factory.default_policy);
        factory.default_policy = jsNull();
    }

    if (argc >= 1) {
        const csp_arg = unsafe { argv[0] };
        if (!jsIsUndefined(csp_arg) && !jsIsNull(csp_arg)) {
            let slen: usize = 0;
            const cstr = unsafe { JS_ToCStringLen2(ctx, &slen, csp_arg, 0) };
            if (cstr != null) {
                const hdr_slice = unsafe { cstr.?[0..slen] };
                if (hdr_slice.len > 0) {
                    ttParseCspHeaderIntoState(&factory.iframe_csp_states.items[idx].csp_state, hdr_slice, false);
                }
                unsafe { JS_FreeCString(ctx, cstr); }
            }
        }
    }
    if (argc >= 2) {
        const ro_arg = unsafe { argv[1] };
        if (!jsIsUndefined(ro_arg) && !jsIsNull(ro_arg)) {
            let rlen: usize = 0;
            const rcstr = unsafe { JS_ToCStringLen2(ctx, &rlen, ro_arg, 0) };
            if (rcstr != null) {
                const ro_slice = unsafe { rcstr.?[0..rlen] };
                if (ro_slice.len > 0) {
                    ttParseCspHeaderIntoState(&factory.iframe_csp_states.items[idx].csp_state, ro_slice, true);
                }
                unsafe { JS_FreeCString(ctx, rcstr); }
            }
        }
    }
    return jsUndefined();
}

pub fn ttConfigureCspFromHeaderWithMode(ctx: *JSContext, header_val: []const u8, report_only: bool) {
    if (g_trusted_type_policy_factory_class_id == 0) return;
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) return;
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return;
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    ttParseCspHeaderIntoState(&factory.csp_state, header_val, report_only);
}

pub fn ttConfigureCspFromHeader(ctx: *JSContext, header_val: []const u8) {
    ttConfigureCspFromHeaderWithMode(ctx, header_val, false);
}

pub fn ttRequireHtml(ctx: *JSContext, val: JSValue, sink_name: []const u8): JSValue {
    if (g_tt_bypass_domparser && ttEql(sink_name, "DOMParser parseFromString")) {
        return JS_DupValue(ctx, val);
    }
    if (g_tt_bypass_inner_html_check && (ttEql(sink_name, "Element innerHTML") || ttEql(sink_name, "ShadowRoot innerHTML"))) {
        return JS_DupValue(ctx, val);
    }
    if (g_tt_bypass_doc_write_check && (ttEql(sink_name, "Document write") || ttEql(sink_name, "Document writeln"))) {
        return JS_DupValue(ctx, val);
    }
    const is_iframe_srcdoc = ttEql(sink_name, "HTMLIFrameElement srcdoc");
    if (ttIsClassInstance(val, g_trusted_html_class_id)) {
        if (g_tt_bypass_mode == 3 && is_iframe_srcdoc) {
            g_tt_bypass_mode = 2;
        }
        return ttExtractHtmlValue(ctx, val);
    }
    if (g_trusted_type_policy_factory_class_id == 0) {
        return JS_DupValue(ctx, val);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) {
        return JS_DupValue(ctx, val);
    }
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return JS_DupValue(ctx, val);
    const is_inner_html = ttEql(sink_name, "Element innerHTML") || ttEql(sink_name, "ShadowRoot innerHTML");
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    let active_csp = ttGetActiveCspState(ctx, global_obj, factory);
    if (!ttCspRequiresScript(active_csp)) {
        if (g_tt_bypass_mode == 3 && is_iframe_srcdoc) {
            g_tt_bypass_mode = 2;
        }
        return JS_DupValue(ctx, val);
    }

    const input_str = if (is_inner_html && jsIsNull(val)) jsNewString(ctx, "") else JS_ToString(ctx, val);
    if (jsIsException(input_str)) return jsException();

    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        if (pptr := JS_GetOpaque(factory.default_policy, g_trusted_type_policy_class_id)) {
            const pdata = unsafe { @as(*TrustedTypePolicyData, @ptrCast(pptr)) };
            if (!jsIsUndefined(pdata.create_html) && !jsIsNull(pdata.create_html) && JS_IsFunction(ctx, pdata.create_html)) {
                const type_name_val = jsNewString(ctx, "TrustedHTML");
                const sink_name_val = jsNewString(ctx, sink_name);
                let call_args: [3]JSValue = [ input_str, type_name_val, sink_name_val ];
                const res = JS_Call(ctx, pdata.create_html, jsUndefined(), 3, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, input_str);
                JS_FreeValue(ctx, type_name_val);
                JS_FreeValue(ctx, sink_name_val);
                if (jsIsException(res)) return jsException();
                if (jsIsNull(res) || jsIsUndefined(res)) {
                    JS_FreeValue(ctx, res);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, val, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        if (g_tt_bypass_mode == 3 && is_iframe_srcdoc) {
                            g_tt_bypass_mode = 2;
                        }
                        if (is_inner_html && jsIsNull(val)) {
                            return jsNewString(ctx, "");
                        }
                        return JS_DupValue(ctx, val);
                    }
                    return webidlThrowTypeError(ctx, "Trusted Types default policy did not return a TrustedHTML value.");
                }
                const out_str = JS_ToString(ctx, res);
                JS_FreeValue(ctx, res);
                if (!jsIsException(out_str) && g_tt_bypass_mode == 3 && is_iframe_srcdoc) {
                    g_tt_bypass_mode = 2;
                }
                return out_str;
            }
        }
    }

    let sample_buf: [512]u8 = [0; 512];
    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
    JS_FreeValue(ctx, input_str);
    if (!blocked) {
        if (g_tt_bypass_mode == 3 && is_iframe_srcdoc) {
            g_tt_bypass_mode = 2;
        }
        if (is_inner_html && jsIsNull(val)) {
            return jsNewString(ctx, "");
        }
        return JS_DupValue(ctx, val);
    }
    return webidlThrowTypeError(ctx, "This document requires 'TrustedHTML' assignment.");
}

pub fn ttRequireScriptUrl(ctx: *JSContext, val: JSValue, sink_name: []const u8): JSValue {
    if (ttIsClassInstance(val, g_trusted_script_url_class_id)) {
        return ttExtractValue(ctx, val, g_trusted_script_url_class_id);
    }
    if (g_trusted_type_policy_factory_class_id == 0) {
        return JS_DupValue(ctx, val);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) {
        return JS_DupValue(ctx, val);
    }
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return JS_DupValue(ctx, val);
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    let active_csp = ttGetActiveCspState(ctx, global_obj, factory);
    if (!ttCspRequiresScript(active_csp)) {
        return JS_DupValue(ctx, val);
    }

    const input_str = JS_ToString(ctx, val);
    if (jsIsException(input_str)) return jsException();

    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        if (pptr := JS_GetOpaque(factory.default_policy, g_trusted_type_policy_class_id)) {
            const pdata = unsafe { @as(*TrustedTypePolicyData, @ptrCast(pptr)) };
            if (!jsIsUndefined(pdata.create_script_url) && !jsIsNull(pdata.create_script_url) && JS_IsFunction(ctx, pdata.create_script_url)) {
                const type_name_val = jsNewString(ctx, "TrustedScriptURL");
                const sink_name_val = jsNewString(ctx, sink_name);
                let call_args: [3]JSValue = [ input_str, type_name_val, sink_name_val ];
                const res = JS_Call(ctx, pdata.create_script_url, jsUndefined(), 3, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, input_str);
                JS_FreeValue(ctx, type_name_val);
                JS_FreeValue(ctx, sink_name_val);
                if (jsIsException(res)) return jsException();
                if (jsIsNull(res) || jsIsUndefined(res)) {
                    JS_FreeValue(ctx, res);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, val, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return JS_DupValue(ctx, val);
                    }
                    return webidlThrowTypeError(ctx, "Trusted Types default policy did not return a TrustedScriptURL value.");
                }
                const out_str = JS_ToString(ctx, res);
                JS_FreeValue(ctx, res);
                return out_str;
            }
        }
    }

    let sample_buf: [512]u8 = [0; 512];
    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
    JS_FreeValue(ctx, input_str);
    if (!blocked) {
        return JS_DupValue(ctx, val);
    }
    return webidlThrowTypeError(ctx, "This document requires 'TrustedScriptURL' assignment.");
}

pub fn ttHasDefaultCreateScript(ctx: *JSContext): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, g, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (jsIsException(tt_obj) || tt_obj.tag != JS_TAG_OBJECT) return false;
    const f_ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id);
    if (f_ptr == null) return false;
    const fd = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(f_ptr.?)) };
    if (jsIsNull(fd.default_policy) || jsIsUndefined(fd.default_policy)) return false;
    const p_ptr = JS_GetOpaque(fd.default_policy, g_trusted_type_policy_class_id);
    if (p_ptr == null) return false;
    const pd = unsafe { @as(*TrustedTypePolicyData, @ptrCast(p_ptr.?)) };
    return JS_IsFunction(ctx, pd.create_script);
}

pub fn ttRequireScript(ctx: *JSContext, val: JSValue, sink_name: []const u8): JSValue {
    if (ttIsClassInstance(val, g_trusted_script_class_id)) {
        return ttExtractValue(ctx, val, g_trusted_script_class_id);
    }
    if (g_trusted_type_policy_factory_class_id == 0) {
        return JS_DupValue(ctx, val);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) {
        return JS_DupValue(ctx, val);
    }
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return JS_DupValue(ctx, val);
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    let active_csp = ttGetActiveCspState(ctx, global_obj, factory);
    if (!ttCspRequiresScript(active_csp)) {
        return JS_DupValue(ctx, val);
    }

    const input_str = JS_ToString(ctx, val);
    if (jsIsException(input_str)) return jsException();

    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        if (pptr := JS_GetOpaque(factory.default_policy, g_trusted_type_policy_class_id)) {
            const pdata = unsafe { @as(*TrustedTypePolicyData, @ptrCast(pptr)) };
            if (!jsIsUndefined(pdata.create_script) && !jsIsNull(pdata.create_script) && JS_IsFunction(ctx, pdata.create_script)) {
                const type_name_val = jsNewString(ctx, "TrustedScript");
                const sink_name_val = jsNewString(ctx, sink_name);
                let call_args: [3]JSValue = [ input_str, type_name_val, sink_name_val ];
                const res = JS_Call(ctx, pdata.create_script, jsUndefined(), 3, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, input_str);
                JS_FreeValue(ctx, type_name_val);
                JS_FreeValue(ctx, sink_name_val);
                if (jsIsException(res)) return jsException();
                if (jsIsNull(res) || jsIsUndefined(res)) {
                    JS_FreeValue(ctx, res);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, val, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return JS_DupValue(ctx, val);
                    }
                    return webidlThrowTypeError(ctx, "Trusted Types default policy did not return a TrustedScript value.");
                }
                const out_str = JS_ToString(ctx, res);
                JS_FreeValue(ctx, res);
                return out_str;
            }
        }
    }

    let sample_buf: [512]u8 = [0; 512];
    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
    JS_FreeValue(ctx, input_str);
    if (!blocked) {
        return JS_DupValue(ctx, val);
    }
    return webidlThrowTypeError(ctx, "This document requires 'TrustedScript' assignment.");
}

pub fn ttRequireScriptForNavigation(ctx: *JSContext, code: []const u8, sink_name: []const u8): JSValue {
    if (g_trusted_type_policy_factory_class_id == 0) {
        return jsNewString(ctx, code);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) {
        return jsNewString(ctx, code);
    }
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return jsNewString(ctx, code);
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    let active_csp = ttGetActiveCspState(ctx, global_obj, factory);
    if (!ttCspRequiresScript(active_csp)) {
        return jsNewString(ctx, code);
    }

    const input_str = jsNewString(ctx, code);
    defer JS_FreeValue(ctx, input_str);

    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        if (pptr := JS_GetOpaque(factory.default_policy, g_trusted_type_policy_class_id)) {
            const pdata = unsafe { @as(*TrustedTypePolicyData, @ptrCast(pptr)) };
            if (!jsIsUndefined(pdata.create_script) && !jsIsNull(pdata.create_script) && JS_IsFunction(ctx, pdata.create_script)) {
                const type_name_val = jsNewString(ctx, "TrustedScript");
                const sink_name_val = jsNewString(ctx, sink_name);
                let call_args: [3]JSValue = [ input_str, type_name_val, sink_name_val ];
                const res = JS_Call(ctx, pdata.create_script, jsUndefined(), 3, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, type_name_val);
                JS_FreeValue(ctx, sink_name_val);
                if (jsIsException(res)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return jsNewString(ctx, code);
                    }
                    return jsNull();
                }
                if (jsIsNull(res) || jsIsUndefined(res)) {
                    JS_FreeValue(ctx, res);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return jsNewString(ctx, code);
                    }
                    return jsNull();
                }
                const out_str = JS_ToString(ctx, res);
                JS_FreeValue(ctx, res);
                if (jsIsException(out_str)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return jsNewString(ctx, code);
                    }
                    return jsNull();
                }
                let url_buf = OwnedBytes.init(std.heap.c_allocator);
                defer url_buf.deinit();
                let url_ok = true;
                url_buf.appendSlice("javascript:") catch { url_ok = false; };
                if (url_ok) {
                    let olen: usize = 0;
                    const ocstr = unsafe { JS_ToCStringLen2(ctx, &olen, out_str, 0) };
                    if (ocstr != null) {
                        url_buf.appendSlice(unsafe { ocstr.?[0..olen] }) catch { url_ok = false; };
                        unsafe { JS_FreeCString(ctx, ocstr); }
                    } else {
                        url_ok = false;
                    }
                }
                if (url_ok) {
                    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "URL") };
                    defer JS_FreeValue(ctx, url_ctor);
                    if (JS_IsFunction(ctx, url_ctor)) {
                        const full_url_js = jsNewString(ctx, url_buf.items);
                        defer JS_FreeValue(ctx, full_url_js);
                        let url_args: [1]JSValue = [ full_url_js ];
                        const url_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&url_args)) };
                        if (jsIsException(url_obj)) {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                            JS_FreeValue(ctx, out_str);
                            let sample_buf: [512]u8 = [0; 512];
                            const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
                            const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                            if (!blocked) {
                                return jsNewString(ctx, code);
                            }
                            return jsNull();
                        }
                        JS_FreeValue(ctx, url_obj);
                    }
                }
                return out_str;
            }
        }
    }

    let sample_buf: [512]u8 = [0; 512];
    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
    if (!blocked) {
        return jsNewString(ctx, code);
    }
    return jsNull();
}

pub fn ttRequireAttrValue(ctx: *JSContext, elem_tag: []const u8, attr_name: []const u8, val: JSValue): JSValue {
    return ttRequireAttrValueNS(ctx, elem_tag, HTML_NAMESPACE, attr_name, "", val);
}

pub fn ttRequireAttrValueNS(ctx: *JSContext, elem_tag: []const u8, elem_ns: []const u8, attr_name: []const u8, attr_ns: []const u8, val: JSValue): JSValue {
    return ttRequireAttrValueNSForElem(ctx, jsUndefined(), elem_tag, elem_ns, attr_name, attr_ns, val);
}

pub fn ttRequireAttrValueNSForElem(ctx: *JSContext, elem: JSValue, elem_tag: []const u8, elem_ns: []const u8, attr_name: []const u8, attr_ns: []const u8, val: JSValue): JSValue {
    if (g_tt_bypass_next_attr_check) {
        g_tt_bypass_next_attr_check = false;
        return JS_DupValue(ctx, val);
    }
    if (elem_tag.len > 256 || attr_name.len > 256) {
        return JS_DupValue(ctx, val);
    }
    const is_html = ttEql(elem_ns, HTML_NAMESPACE);
    const is_svg = ttEql(elem_ns, SVG_NAMESPACE);
    const is_mathml = ttEql(elem_ns, MATHML_NAMESPACE);
    if (!is_html && !is_svg && !is_mathml) {
        return JS_DupValue(ctx, val);
    }
    const attr_ns_is_empty = attr_ns.len == 0;
    const attr_ns_is_xlink = ttEql(attr_ns, XLINK_NAMESPACE);
    if (!attr_ns_is_empty && !attr_ns_is_xlink) {
        return JS_DupValue(ctx, val);
    }
    let tag_buf: [256]u8 = [0; 256];
    const tag = ttSliceToAsciiLower(elem_tag, &tag_buf);
    const attr = attr_name;

    const expected_type = ttLookupAttributeType(tag, attr, is_html, is_svg, is_mathml, attr_ns_is_empty, attr_ns_is_xlink) ?? return JS_DupValue(ctx, val);

    if (g_tt_bypass_mode == 1) {
        if (val.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const cstr = unsafe { JS_ToCStringLen2(ctx, &slen, val, 0) };
            if (cstr != null) {
                unsafe { JS_FreeCString(ctx, cstr); }
                if (slen == 0) return JS_DupValue(ctx, val);
            }
        }
    } else if (g_tt_bypass_mode == 2) {
        if (is_html && attr_ns_is_empty && ttEql(tag, "iframe") && ttEql(attr, "srcdoc")) {
            return JS_DupValue(ctx, val);
        }
    }

    let sink_buf: [300]u8 = [0; 300];
    const sink_name = ttLookupAttributeSinkName(tag, attr, is_html, is_svg, is_mathml, attr_ns_is_empty, attr_ns_is_xlink, &sink_buf);

    if (g_trusted_type_policy_factory_class_id == 0) {
        return JS_DupValue(ctx, val);
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const tt_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "trustedTypes") };
    defer JS_FreeValue(ctx, tt_obj);
    if (tt_obj.tag != JS_TAG_OBJECT) {
        return JS_DupValue(ctx, val);
    }
    const ptr = JS_GetOpaque(tt_obj, g_trusted_type_policy_factory_class_id) ?? return JS_DupValue(ctx, val);
    let factory = unsafe { @as(*TrustedTypePolicyFactoryData, @ptrCast(ptr)) };
    let active_csp = ttGetCspStateForElement(ctx, global_obj, factory, elem) ?? return JS_DupValue(ctx, val);
    if (!ttCspRequiresScript(active_csp)) {
        return JS_DupValue(ctx, val);
    }

    let kind: i32 = 0;
    let target_class_id = g_trusted_html_class_id;
    let policy_err_msg: []const u8 = "Trusted Types default policy did not return a TrustedHTML value.";
    let req_err_msg: []const u8 = "This document requires 'TrustedHTML' assignment.";
    if (ttEql(expected_type, "TrustedScript")) {
        kind = 1;
        target_class_id = g_trusted_script_class_id;
        policy_err_msg = "Trusted Types default policy did not return a TrustedScript value.";
        req_err_msg = "This document requires 'TrustedScript' assignment.";
    } else if (ttEql(expected_type, "TrustedScriptURL")) {
        kind = 2;
        target_class_id = g_trusted_script_url_class_id;
        policy_err_msg = "Trusted Types default policy did not return a TrustedScriptURL value.";
        req_err_msg = "This document requires 'TrustedScriptURL' assignment.";
    }

    if (ttIsClassInstance(val, target_class_id)) {
        return ttExtractValue(ctx, val, target_class_id);
    }

    const input_str = JS_ToString(ctx, val);
    if (jsIsException(input_str)) return jsException();

    if (!jsIsNull(factory.default_policy) && !jsIsUndefined(factory.default_policy)) {
        if (pptr := JS_GetOpaque(factory.default_policy, g_trusted_type_policy_class_id)) {
            const pdata = unsafe { @as(*TrustedTypePolicyData, @ptrCast(pptr)) };
            let cb = pdata.create_html;
            if (kind == 1) {
                cb = pdata.create_script;
            } else if (kind == 2) {
                cb = pdata.create_script_url;
            }
            if (!jsIsUndefined(cb) && !jsIsNull(cb) && JS_IsFunction(ctx, cb)) {
                const type_name_val = jsNewString(ctx, expected_type);
                const sink_name_val = jsNewString(ctx, sink_name);
                let call_args: [3]JSValue = [ input_str, type_name_val, sink_name_val ];
                const res = JS_Call(ctx, cb, jsUndefined(), 3, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, input_str);
                JS_FreeValue(ctx, type_name_val);
                JS_FreeValue(ctx, sink_name_val);
                if (jsIsException(res)) return jsException();
                if (jsIsNull(res) || jsIsUndefined(res)) {
                    JS_FreeValue(ctx, res);
                    let sample_buf: [512]u8 = [0; 512];
                    const sample = ttFormatSample(ctx, sink_name, val, &sample_buf);
                    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
                    if (!blocked) {
                        return JS_DupValue(ctx, val);
                    }
                    return webidlThrowTypeError(ctx, policy_err_msg);
                }
                const out_str = JS_ToString(ctx, res);
                JS_FreeValue(ctx, res);
                return out_str;
            }
        }
    }

    let sample_buf: [512]u8 = [0; 512];
    const sample = ttFormatSample(ctx, sink_name, input_str, &sample_buf);
    const blocked = ttDispatchRequireScriptViolations(ctx, active_csp, sample);
    JS_FreeValue(ctx, input_str);
    if (!blocked) {
        return JS_DupValue(ctx, val);
    }
    return webidlThrowTypeError(ctx, req_err_msg);
}
