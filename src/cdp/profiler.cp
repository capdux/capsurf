// Chrome DevTools Protocol (CDP) Profiler Domain for CapSurf
// Implements JS Precise Coverage (V8-compatible Profiler.startPreciseCoverage / takePreciseCoverage)

import { CdpRequest, CdpResponse, CdpEvent, extractJsonBool } from "./types.cp";
import { CdpPageSession } from "./session.cp";

pub const MAX_PROFILED_SCRIPTS: usize = 64;
pub const MAX_COV_RANGES: usize = 64;
const MAX_COV_EDITS: usize = 128;

pub struct CovRange {
    start_offset: u32 = 0,
    end_offset: u32 = 0,
    count: u64 = 0,
    is_block_coverage: bool = true,
    is_function: bool = false,
    func_name: [32]u8 = [0; 32],
    func_name_len: u8 = 0,

    fn setFuncName(*_, name: []const u8) {
        const n = @min(name.len, _.func_name.len);
        if (n > 0) @memcpy(_.func_name[0..n], name[0..n]);
        _.func_name_len = @as(u8, @intCast(n));
    }

    fn getFuncName(): []const u8 {
        return _.func_name[0..@as(usize, _.func_name_len)];
    }
}

pub struct ProfiledScript {
    script_id: [32]u8 = [0; 32],
    script_id_len: usize = 0,
    numeric_id: u32 = 0,
    url: [512]u8 = [0; 512],
    url_len: usize = 0,
    is_eval: bool = false,
    is_internal: bool = false,
    raw_source_len: usize = 0,
    ranges: [MAX_COV_RANGES]CovRange = [CovRange{}; MAX_COV_RANGES],
    range_count: usize = 0,

    fn setScriptId(*_, sid: []const u8) {
        const n = @min(sid.len, _.script_id.len);
        if (n > 0) @memcpy(_.script_id[0..n], sid[0..n]);
        _.script_id_len = n;
    }

    fn getScriptId(): []const u8 {
        return _.script_id[0.._.script_id_len];
    }

    fn setUrl(*_, u: []const u8) {
        const n = @min(u.len, _.url.len);
        if (n > 0) @memcpy(_.url[0..n], u[0..n]);
        _.url_len = n;
    }

    fn getUrl(): []const u8 {
        return _.url[0.._.url_len];
    }
}

struct CovEdit {
    pos: usize = 0,
    seq: usize = 0,
    is_close: bool = false,
    kind: u8 = 0, // 0 = "__capsurf_cov_hit(sid,r);", 1 = "{__capsurf_cov_hit(sid,r);", 2 = "}", 3 = "(__capsurf_cov_hit(sid,r),", 4 = ")"
    sid: u32 = 0,
    range_idx: u32 = 0,
}

pub struct ProfilerState {
    enabled: bool = false,
    precise_active: bool = false,
    call_count: bool = false,
    detailed: bool = false,
    scripts: [MAX_PROFILED_SCRIPTS]ProfiledScript = [ProfiledScript{}; MAX_PROFILED_SCRIPTS],
    script_count: usize = 0,
    next_numeric_id: u32 = 1,

    fn reset(*_) {
        _.enabled = false;
        _.precise_active = false;
        _.call_count = false;
        _.detailed = false;
        _.script_count = 0;
    }

    fn clearScripts(*_) {
        _.script_count = 0;
    }

    fn recordHit(*_, sid: u32, range_idx: u32) {
        let i: usize = 0;
        while (i < _.script_count) : (i += 1) {
            if (_.scripts[i].numeric_id == sid) {
                const ridx = @as(usize, range_idx);
                if (ridx < _.scripts[i].range_count) {
                    _.scripts[i].ranges[ridx].count += 1;
                }
                return;
            }
        }
    }

    fn instrumentScript(
        *_,
        script_id: []const u8,
        url: []const u8,
        code: []const u8,
        is_eval: bool,
        is_internal: bool,
        out_buf: *([]u8)?,
    ): []const u8 {
        out_buf.* = null;
        if (!_.precise_active || is_internal || code.len == 0) {
            return code;
        }
        if (_.script_count >= MAX_PROFILED_SCRIPTS) {
            return code;
        }

        const s_idx = _.script_count;
        const num_id = _.next_numeric_id;
        _.next_numeric_id += 1;

        _.scripts[s_idx] = ProfiledScript{};
        _.scripts[s_idx].setScriptId(script_id);
        _.scripts[s_idx].numeric_id = num_id;
        _.scripts[s_idx].setUrl(url);
        _.scripts[s_idx].is_eval = is_eval;
        _.scripts[s_idx].is_internal = is_internal;
        _.scripts[s_idx].raw_source_len = code.len;
        _.script_count += 1;

        // Range 0: top-level script [0, code.len), executed on eval (count = 1)
        _.scripts[s_idx].ranges[0] = CovRange{
            start_offset: 0,
            end_offset: @as(u32, @intCast(code.len)),
            count: 1,
            is_block_coverage: _.detailed,
            is_function: true,
        };
        _.scripts[s_idx].range_count = 1;

        let edits: [MAX_COV_EDITS]CovEdit = [CovEdit{}; MAX_COV_EDITS];
        let edit_count: usize = 0;

        scanAndPlanInstrumentation(
            code,
            num_id,
            _.detailed,
            &_.scripts[s_idx],
            &edits,
            &edit_count,
        );

        if (edit_count == 0) {
            return code;
        }

        // Sort edits by (pos, is_close, seq)
        sortCovEdits(edits[0..edit_count]);

        let list = std.ArrayListUnmanaged(u8).empty;
        let cur: usize = 0;
        let ei: usize = 0;
        let hook_buf: [64]u8 = [0; 64];
        while (ei < edit_count) : (ei += 1) {
            const ed = edits[ei];
            if (ed.pos > cur && ed.pos <= code.len) {
                list.appendSlice(std.heap.c_allocator, code[cur..ed.pos]) catch {
                    list.deinit(std.heap.c_allocator);
                    return code;
                };
                cur = ed.pos;
            }
            const piece: []const u8 = switch (ed.kind) {
                0 => std.fmt.bufPrint(&hook_buf, "__capsurf_cov_hit({d},{d});", .{ ed.sid, ed.range_idx }) catch "",
                1 => std.fmt.bufPrint(&hook_buf, "{{__capsurf_cov_hit({d},{d});", .{ ed.sid, ed.range_idx }) catch "",
                2 => "}",
                3 => std.fmt.bufPrint(&hook_buf, "(__capsurf_cov_hit({d},{d}),", .{ ed.sid, ed.range_idx }) catch "",
                4 => ")",
                else => "",
            };
            if (piece.len > 0) {
                list.appendSlice(std.heap.c_allocator, piece) catch {
                    list.deinit(std.heap.c_allocator);
                    return code;
                };
            }
        }
        if (cur < code.len) {
            list.appendSlice(std.heap.c_allocator, code[cur..code.len]) catch {
                list.deinit(std.heap.c_allocator);
                return code;
            };
        }

        const owned = list.toOwnedSlice(std.heap.c_allocator) catch {
            list.deinit(std.heap.c_allocator);
            return code;
        };
        out_buf.* = owned;
        return owned;
    }
}

fn isIdentStart(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

fn isIdentChar(c: u8): bool {
    return isIdentStart(c) || (c >= '0' && c <= '9');
}

fn isWhitespace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

fn skipWsAndComments(code: []const u8, start: usize): usize {
    let i = start;
    while (i < code.len) {
        const c = code[i];
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
        }
        break;
    }
    return i;
}

fn skipStringLiteral(code: []const u8, start: usize): usize {
    const quote = code[start];
    let i = start + 1;
    while (i < code.len) {
        if (code[i] == '\\') {
            i += 2;
            continue;
        }
        if (code[i] == quote) {
            return i + 1;
        }
        i += 1;
    }
    return code.len;
}

fn skipRegexLiteral(code: []const u8, start: usize): usize {
    let i = start + 1;
    let in_class = false;
    while (i < code.len) {
        const c = code[i];
        if (c == '\\') {
            i += 2;
            continue;
        }
        if (c == '[') {
            in_class = true;
        } else if (c == ']') {
            in_class = false;
        } else if (c == '/' && !in_class) {
            i += 1;
            while (i < code.len && isIdentStart(code[i])) : (i += 1) {}
            return i;
        } else if (c == '\n' || c == '\r') {
            return start + 1;
        }
        i += 1;
    }
    return code.len;
}

fn findMatchingDelim(code: []const u8, open_pos: usize, open_ch: u8, close_ch: u8): usize? {
    let depth: usize = 0;
    let i = open_pos;
    let allow_regex = true;
    while (i < code.len) {
        const c = code[i];
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') {
            i = skipStringLiteral(code, i);
            allow_regex = false;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
            if (allow_regex) {
                i = skipRegexLiteral(code, i);
                allow_regex = false;
                continue;
            }
        }
        if (c == open_ch) {
            depth += 1;
            allow_regex = true;
        } else if (c == close_ch) {
            if (depth > 0) depth -= 1;
            if (depth == 0) return i;
            allow_regex = false;
        } else if (c == '(' || c == '[' || c == '{' || c == ',' || c == ';' || c == ':' || c == '=' || c == '!' || c == '?' || c == '&' || c == '|') {
            allow_regex = true;
        } else if (isIdentChar(c)) {
            allow_regex = false;
        } else {
            allow_regex = true;
        }
        i += 1;
    }
    return null;
}

fn findStatementEnd(code: []const u8, start: usize): usize {
    let paren: usize = 0;
    let brace: usize = 0;
    let bracket: usize = 0;
    let i = start;
    let allow_regex = true;
    while (i < code.len) {
        const c = code[i];
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') {
            i = skipStringLiteral(code, i);
            allow_regex = false;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
            if (allow_regex) {
                i = skipRegexLiteral(code, i);
                allow_regex = false;
                continue;
            }
        }
        if (c == '(') { paren += 1; allow_regex = true; }
        else if (c == ')') { if (paren > 0) paren -= 1; allow_regex = false; }
        else if (c == '[') { bracket += 1; allow_regex = true; }
        else if (c == ']') { if (bracket > 0) bracket -= 1; allow_regex = false; }
        else if (c == '{') { brace += 1; allow_regex = true; }
        else if (c == '}') {
            if (brace > 0) {
                brace -= 1;
                if (brace == 0 && paren == 0 && bracket == 0) {
                    return i + 1;
                }
            } else if (paren == 0 && bracket == 0) {
                return i;
            }
            allow_regex = false;
        } else if (c == ';' && paren == 0 && brace == 0 && bracket == 0) {
            return i + 1;
        } else if (isIdentChar(c)) {
            allow_regex = false;
        } else {
            allow_regex = true;
        }
        i += 1;
    }
    return code.len;
}

fn findTernaryColon(code: []const u8, start: usize): usize? {
    let paren: usize = 0;
    let brace: usize = 0;
    let bracket: usize = 0;
    let ternary_depth: usize = 0;
    let i = start;
    let allow_regex = true;
    while (i < code.len) {
        const c = code[i];
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') {
            i = skipStringLiteral(code, i);
            allow_regex = false;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
            if (allow_regex) {
                i = skipRegexLiteral(code, i);
                allow_regex = false;
                continue;
            }
        }
        if (c == '(') { paren += 1; allow_regex = true; }
        else if (c == ')') {
            if (paren == 0 && brace == 0 && bracket == 0) return null;
            if (paren > 0) paren -= 1;
            allow_regex = false;
        } else if (c == '[') { bracket += 1; allow_regex = true; }
        else if (c == ']') {
            if (paren == 0 && brace == 0 && bracket == 0) return null;
            if (bracket > 0) bracket -= 1;
            allow_regex = false;
        } else if (c == '{') { brace += 1; allow_regex = true; }
        else if (c == '}') {
            if (paren == 0 && brace == 0 && bracket == 0) return null;
            if (brace > 0) brace -= 1;
            allow_regex = false;
        } else if (c == '?' && paren == 0 && brace == 0 && bracket == 0) {
            const next_c: u8 = if (i + 1 < code.len) code[i + 1] else 0;
            if (next_c != '.' && next_c != '?') {
                ternary_depth += 1;
            } else {
                i += 1;
            }
            allow_regex = true;
        } else if (c == ':' && paren == 0 && brace == 0 && bracket == 0) {
            if (ternary_depth == 0) return i;
            ternary_depth -= 1;
            allow_regex = true;
        } else if ((c == ';' || c == ',') && paren == 0 && brace == 0 && bracket == 0) {
            return null;
        } else if (isIdentChar(c)) {
            allow_regex = false;
        } else {
            allow_regex = true;
        }
        i += 1;
    }
    return null;
}

fn findExprEnd(code: []const u8, start: usize): usize {
    let paren: usize = 0;
    let brace: usize = 0;
    let bracket: usize = 0;
    let i = start;
    let allow_regex = true;
    while (i < code.len) {
        const c = code[i];
        if (c == '\n' && paren == 0 && brace == 0 && bracket == 0) {
            return i;
        }
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') {
            i = skipStringLiteral(code, i);
            allow_regex = false;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
            if (allow_regex) {
                i = skipRegexLiteral(code, i);
                allow_regex = false;
                continue;
            }
        }
        if (c == '(') { paren += 1; allow_regex = true; }
        else if (c == ')') {
            if (paren == 0 && brace == 0 && bracket == 0) return i;
            if (paren > 0) paren -= 1;
            allow_regex = false;
        } else if (c == '[') { bracket += 1; allow_regex = true; }
        else if (c == ']') {
            if (paren == 0 && brace == 0 && bracket == 0) return i;
            if (bracket > 0) bracket -= 1;
            allow_regex = false;
        } else if (c == '{') { brace += 1; allow_regex = true; }
        else if (c == '}') {
            if (paren == 0 && brace == 0 && bracket == 0) return i;
            if (brace > 0) brace -= 1;
            allow_regex = false;
        } else if ((c == ';' || c == ',' || c == ':') && paren == 0 && brace == 0 && bracket == 0) {
            return i;
        } else if (isIdentChar(c)) {
            allow_regex = false;
        } else {
            allow_regex = true;
        }
        i += 1;
    }
    return code.len;
}

fn sortCovEdits(edits: []CovEdit) {
    let i: usize = 1;
    while (i < edits.len) : (i += 1) {
        const key = edits[i];
        let j = i;
        while (j > 0) {
            const prev = edits[j - 1];
            let swap = false;
            if (prev.pos > key.pos) {
                swap = true;
            } else if (prev.pos == key.pos) {
                if (!prev.is_close && key.is_close) {
                    swap = false;
                } else if (prev.is_close && !key.is_close) {
                    swap = true;
                } else if (!prev.is_close && !key.is_close && prev.seq > key.seq) {
                    swap = true;
                } else if (prev.is_close && key.is_close && prev.seq < key.seq) {
                    swap = true;
                }
            }
            if (!swap) break;
            edits[j] = prev;
            j -= 1;
        }
        edits[j] = key;
    }
}

fn addRangeAndEdit(
    ps: *ProfiledScript,
    edits: *[MAX_COV_EDITS]CovEdit,
    edit_count: *usize,
    sid: u32,
    start_off: usize,
    end_off: usize,
    is_func: bool,
    func_name: []const u8,
    detailed: bool,
    open_pos: usize,
    open_kind: u8,
    close_pos: usize,
    close_kind: u8,
    has_close: bool,
) {
    if (ps.range_count >= MAX_COV_RANGES) return;
    if (has_close && edit_count.* + 2 > MAX_COV_EDITS) return;
    if (!has_close && edit_count.* + 1 > MAX_COV_EDITS) return;
    if (end_off <= start_off) return;

    const r_idx = ps.range_count;
    ps.ranges[r_idx] = CovRange{
        start_offset: @as(u32, @intCast(start_off)),
        end_offset: @as(u32, @intCast(end_off)),
        count: 0,
        is_block_coverage: detailed,
        is_function: is_func,
    };
    if (func_name.len > 0) {
        ps.ranges[r_idx].setFuncName(func_name);
    }
    ps.range_count += 1;

    const seq_id = edit_count.*;
    edits[edit_count.*] = CovEdit{
        pos: open_pos,
        seq: seq_id,
        is_close: false,
        kind: open_kind,
        sid: sid,
        range_idx: @as(u32, @intCast(r_idx)),
    };
    edit_count.* += 1;

    if (has_close) {
        edits[edit_count.*] = CovEdit{
            pos: close_pos,
            seq: seq_id,
            is_close: true,
            kind: close_kind,
            sid: sid,
            range_idx: @as(u32, @intCast(r_idx)),
        };
        edit_count.* += 1;
    }
}

fn scanAndPlanInstrumentation(
    code: []const u8,
    sid: u32,
    detailed: bool,
    ps: *ProfiledScript,
    edits: *[MAX_COV_EDITS]CovEdit,
    edit_count: *usize,
) {
    let i: usize = 0;
    let allow_regex = true;
    let last_paren_start: usize = 0;
    let has_last_paren = false;
    let last_ident_start: usize = 0;
    let has_last_ident = false;

    while (i < code.len) {
        const c = code[i];
        if (isWhitespace(c)) {
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') {
            i = skipStringLiteral(code, i);
            allow_regex = false;
            has_last_paren = false;
            has_last_ident = false;
            continue;
        }
        if (c == '/' && i + 1 < code.len) {
            if (code[i + 1] == '/') {
                i += 2;
                while (i < code.len && code[i] != '\n') : (i += 1) {}
                continue;
            }
            if (code[i + 1] == '*') {
                i += 2;
                while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) : (i += 1) {}
                i = if (i + 1 < code.len) i + 2 else code.len;
                continue;
            }
            if (allow_regex) {
                i = skipRegexLiteral(code, i);
                allow_regex = false;
                has_last_paren = false;
                has_last_ident = false;
                continue;
            }
        }

        // Arrow function =>
        if (c == '=' && i + 1 < code.len && code[i + 1] == '>') {
            let fn_start = i;
            if (has_last_paren) {
                fn_start = last_paren_start;
            } else if (has_last_ident) {
                fn_start = last_ident_start;
            }
            const body_pos = skipWsAndComments(code, i + 2);
            if (body_pos < code.len && code[body_pos] == '{') {
                if (close_b := findMatchingDelim(code, body_pos, '{', '}')) {
                    addRangeAndEdit(
                        ps, edits, edit_count, sid,
                        fn_start, close_b + 1,
                        true, "", detailed,
                        body_pos + 1, 0,
                        0, 0, false,
                    );
                }
            } else if (body_pos < code.len) {
                const expr_end = findExprEnd(code, body_pos);
                if (expr_end > body_pos) {
                    addRangeAndEdit(
                        ps, edits, edit_count, sid,
                        fn_start, expr_end,
                        true, "", detailed,
                        body_pos, 3,
                        expr_end, 4, true,
                    );
                }
            }
            i += 2;
            allow_regex = true;
            has_last_paren = false;
            has_last_ident = false;
            continue;
        }

        // Ternary ? : (only when detailed == true)
        if (detailed && c == '?') {
            const next_c: u8 = if (i + 1 < code.len) code[i + 1] else 0;
            if (next_c != '.' && next_c != '?') {
                const e1_start = skipWsAndComments(code, i + 1);
                if (colon_pos := findTernaryColon(code, e1_start)) {
                    let e1_end = colon_pos;
                    while (e1_end > e1_start && isWhitespace(code[e1_end - 1])) : (e1_end -= 1) {}
                    if (e1_end > e1_start) {
                        addRangeAndEdit(
                            ps, edits, edit_count, sid,
                            e1_start, e1_end,
                            false, "", detailed,
                            e1_start, 3,
                            e1_end, 4, true,
                        );
                    }
                    const e2_start = skipWsAndComments(code, colon_pos + 1);
                    let e2_end = findExprEnd(code, e2_start);
                    while (e2_end > e2_start && isWhitespace(code[e2_end - 1])) : (e2_end -= 1) {}
                    if (e2_end > e2_start) {
                        addRangeAndEdit(
                            ps, edits, edit_count, sid,
                            e2_start, e2_end,
                            false, "", detailed,
                            e2_start, 3,
                            e2_end, 4, true,
                        );
                    }
                }
                i += 1;
                allow_regex = true;
                has_last_paren = false;
                has_last_ident = false;
                continue;
            }
        }

        // Identifiers & Keywords
        if (isIdentStart(c)) {
            const tok_start = i;
            while (i < code.len && isIdentChar(code[i])) : (i += 1) {}
            const tok = code[tok_start..i];
            const prev_is_dot = tok_start > 0 && code[tok_start - 1] == '.';

            if (!prev_is_dot && std.mem.eql(u8, tok, "function")) {
                let p = skipWsAndComments(code, i);
                if (p < code.len && code[p] == '*') {
                    p = skipWsAndComments(code, p + 1);
                }
                let fname: []const u8 = "";
                if (p < code.len && isIdentStart(code[p])) {
                    const ns = p;
                    while (p < code.len && isIdentChar(code[p])) : (p += 1) {}
                    fname = code[ns..p];
                    p = skipWsAndComments(code, p);
                }
                if (p < code.len && code[p] == '(') {
                    if (close_p := findMatchingDelim(code, p, '(', ')')) {
                        const b_open = skipWsAndComments(code, close_p + 1);
                        if (b_open < code.len && code[b_open] == '{') {
                            if (b_close := findMatchingDelim(code, b_open, '{', '}')) {
                                addRangeAndEdit(
                                    ps, edits, edit_count, sid,
                                    tok_start, b_close + 1,
                                    true, fname, detailed,
                                    b_open + 1, 0,
                                    0, 0, false,
                                );
                            }
                        }
                    }
                }
                allow_regex = true;
                has_last_paren = false;
                has_last_ident = false;
                continue;
            }

            if (detailed && !prev_is_dot && std.mem.eql(u8, tok, "if")) {
                const p_open = skipWsAndComments(code, i);
                if (p_open < code.len && code[p_open] == '(') {
                    if (p_close := findMatchingDelim(code, p_open, '(', ')')) {
                        const b_start = skipWsAndComments(code, p_close + 1);
                        if (b_start < code.len) {
                            if (code[b_start] == '{') {
                                if (b_close := findMatchingDelim(code, b_start, '{', '}')) {
                                    addRangeAndEdit(
                                        ps, edits, edit_count, sid,
                                        b_start, b_close + 1,
                                        false, "", detailed,
                                        b_start + 1, 0,
                                        0, 0, false,
                                    );
                                }
                            } else {
                                const s_end = findStatementEnd(code, b_start);
                                if (s_end > b_start) {
                                    addRangeAndEdit(
                                        ps, edits, edit_count, sid,
                                        b_start, s_end,
                                        false, "", detailed,
                                        b_start, 1,
                                        s_end, 2, true,
                                    );
                                }
                            }
                        }
                    }
                }
                allow_regex = true;
                has_last_paren = false;
                has_last_ident = false;
                continue;
            }

            if (detailed && !prev_is_dot && std.mem.eql(u8, tok, "else")) {
                const b_start = skipWsAndComments(code, i);
                if (b_start < code.len) {
                    const is_else_if = b_start + 2 <= code.len &&
                        std.mem.eql(u8, code[b_start .. b_start + 2], "if") &&
                        (b_start + 2 == code.len || !isIdentChar(code[b_start + 2]));
                    if (!is_else_if) {
                        if (code[b_start] == '{') {
                            if (b_close := findMatchingDelim(code, b_start, '{', '}')) {
                                addRangeAndEdit(
                                    ps, edits, edit_count, sid,
                                    b_start, b_close + 1,
                                    false, "", detailed,
                                    b_start + 1, 0,
                                    0, 0, false,
                                );
                            }
                        } else {
                            const s_end = findStatementEnd(code, b_start);
                            if (s_end > b_start) {
                                addRangeAndEdit(
                                    ps, edits, edit_count, sid,
                                    b_start, s_end,
                                    false, "", detailed,
                                    b_start, 1,
                                    s_end, 2, true,
                                );
                            }
                        }
                    }
                }
                allow_regex = true;
                has_last_paren = false;
                has_last_ident = false;
                continue;
            }

            last_ident_start = tok_start;
            has_last_ident = true;
            has_last_paren = false;
            allow_regex = std.mem.eql(u8, tok, "return") ||
                std.mem.eql(u8, tok, "throw") ||
                std.mem.eql(u8, tok, "case") ||
                std.mem.eql(u8, tok, "in") ||
                std.mem.eql(u8, tok, "of") ||
                std.mem.eql(u8, tok, "typeof") ||
                std.mem.eql(u8, tok, "void") ||
                std.mem.eql(u8, tok, "delete") ||
                std.mem.eql(u8, tok, "await") ||
                std.mem.eql(u8, tok, "yield");
            continue;
        }

        if (c == '(') {
            if (close_p := findMatchingDelim(code, i, '(', ')')) {
                const after_p = skipWsAndComments(code, close_p + 1);
                if (after_p + 1 < code.len && code[after_p] == '=' && code[after_p + 1] == '>') {
                    last_paren_start = i;
                    has_last_paren = true;
                    i = close_p + 1;
                    allow_regex = false;
                    has_last_ident = false;
                    continue;
                }
            }
            allow_regex = true;
            has_last_paren = false;
            has_last_ident = false;
            i += 1;
            continue;
        }

        allow_regex = (c == '[' || c == '{' || c == ',' || c == ';' || c == ':' || c == '=' || c == '!' || c == '&' || c == '|' || c == '+' || c == '-' || c == '*' || c == '%' || c == '<' || c == '>');
        has_last_paren = false;
        has_last_ident = false;
        i += 1;
    }
}

pub struct ProfilerHandler {
    static fn handle(
        session: *CdpPageSession,
        state: *ProfilerState,
        req: CdpRequest,
        out_buf: []u8,
        out_events: []CdpEvent,
        event_count: *usize,
    ): CdpResponse {
        * = session;
        * = out_events;
        event_count.* = 0;

        if (std.mem.eql(u8, req.method, "Profiler.enable")) {
            state.enabled = true;
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Profiler.disable")) {
            state.reset();
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Profiler.startPreciseCoverage")) {
            state.enabled = true;
            state.precise_active = true;
            state.call_count = extractJsonBool(req.params_raw, "callCount") ?? false;
            state.detailed = extractJsonBool(req.params_raw, "detailed") ?? false;
            state.clearScripts();
            return CdpResponse.ok(req.id, "{\"timestamp\":0}");
        }

        if (std.mem.eql(u8, req.method, "Profiler.stopPreciseCoverage")) {
            state.precise_active = false;
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Profiler.takePreciseCoverage")) {
            let pos: usize = 0;
            const prefix = "{\"result\":[";
            if (pos + prefix.len > out_buf.len) return CdpResponse.err(req.id, -32000, "Buffer overflow");
            @memcpy(out_buf[pos .. pos + prefix.len], prefix);
            pos += prefix.len;

            let emitted: usize = 0;
            let si: usize = 0;
            while (si < state.script_count) : (si += 1) {
                const sc = &state.scripts[si];
                if (sc.is_internal) continue;
                // Ignore anonymous eval() scripts when url is empty
                if (sc.is_eval && sc.url_len == 0) continue;

                const comma = if (emitted > 0) "," else "";
                const is_blk = if (state.detailed) "true" else "false";
                const hdr = std.fmt.bufPrint(
                    out_buf[pos..],
                    "{s}{{\"scriptId\":\"{s}\",\"url\":\"{s}\",\"functions\":[{{\"functionName\":\"\",\"ranges\":[",
                    .{ comma, sc.getScriptId(), sc.getUrl() },
                ) catch break;
                pos += hdr.len;

                let ri: usize = 0;
                while (ri < sc.range_count) : (ri += 1) {
                    const rg = &sc.ranges[ri];
                    const rcomma = if (ri > 0) "," else "";
                    const r_str = std.fmt.bufPrint(
                        out_buf[pos..],
                        "{s}{{\"startOffset\":{d},\"endOffset\":{d},\"count\":{d}}}",
                        .{ rcomma, rg.start_offset, rg.end_offset, rg.count },
                    ) catch break;
                    pos += r_str.len;
                }

                const tail = std.fmt.bufPrint(
                    out_buf[pos..],
                    "],\"isBlockCoverage\":{s}}}]}}",
                    .{is_blk},
                ) catch break;
                pos += tail.len;
                emitted += 1;
            }

            const suffix = "]}";
            if (pos + suffix.len > out_buf.len) return CdpResponse.err(req.id, -32000, "Buffer overflow");
            @memcpy(out_buf[pos .. pos + suffix.len], suffix);
            pos += suffix.len;
            return CdpResponse.ok(req.id, out_buf[0..pos]);
        }

        return CdpResponse.ok(req.id, "{}");
    }
}
