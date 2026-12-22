// test/wpt/wpt_native_cli.cp
// Zero-CDP, zero-WebSocket, zero-subprocess multi-threaded in-process WPT runner CLI.
// Usage:
//   Mode 1 (direct wpt-tests.json filter, default):
//     [WPT_FILTER=/css/css-sizing/,/css/css-tables/,/css/css-flexbox/abspos/] \
//     [WPT_EXCLUDE=-print.html] [WPT_THREADS=8] [CAPSURF_MOLI_LAYOUT=0|1] \
//     [WPT_SHOW_FAILS=30] ./bin/test/wpt/wpt_native_cli
//   Mode 2 (explicit file list, backwards-compatible):
//     WPT_FILES_LIST=/path/to/list.txt [WPT_EXCLUDE=-print.html] \
//     [WPT_THREADS=8] [WPT_SHOW_FAILS=30] [CAPSURF_MOLI_LAYOUT=0|1] ./bin/test/wpt/wpt_native_cli

import { WptNativeRunner, WptBatchSummary } from "../../src/eval/wpt_native_runner.cp";
import { getHostMilliTimestamp } from "../../src/eval/host_clock.cp";

const DEFAULT_WPT_ROOT: []const u8 = "/data/dev/capsurf/test/wpt/.wpt";
const DEFAULT_WPT_TESTS_JSON: []const u8 = "/data/dev/capsurf/test/wpt/wpt-tests.json";
const DEFAULT_WPT_FILTER: []const u8 = "/css/css-sizing/,/css/css-tables/,/css/css-flexbox/abspos/";

let g_jsonl_fd: c_int = -1;

fn appendJsonEscaped(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), s: []const u8) {
    for (ch of s) {
        switch (ch) {
            '"' => out.appendSlice(allocator, "\\\"") catch {},
            '\\' => out.appendSlice(allocator, "\\\\") catch {},
            '\n' => out.appendSlice(allocator, "\\n") catch {},
            '\r' => out.appendSlice(allocator, "\\r") catch {},
            '\t' => out.appendSlice(allocator, "\\t") catch {},
            else => {
                if (ch < 0x20) {
                    let tmp: [6]u8 = [0; 6];
                    const u_hex = std.fmt.bufPrint(&tmp, "\\u{x:0>4}", .{ch}) catch "";
                    out.appendSlice(allocator, u_hex) catch {};
                } else {
                    out.append(allocator, ch) catch {};
                }
            },
        }
    }
}

fn writeJsonlLine(allocator: std.mem.Allocator, file_path: []const u8, passed: bool, sub_p: usize, sub_t: usize, elapsed_ms: u64, subtests_json_opt: []const u8) {
    if (g_jsonl_fd < 0) return;
    let line = std.ArrayListUnmanaged(u8).empty;
    defer line.deinit(allocator);
    line.appendSlice(allocator, "{\"path\":\"") catch return;
    appendJsonEscaped(allocator, *line, file_path);
    line.appendSlice(allocator, "\",\"status\":\"") catch return;
    line.appendSlice(allocator, if (passed) "PASS" else "FAIL") catch return;
    let num_buf: [128]u8 = [0; 128];
    const meta = std.fmt.bufPrint(&num_buf, "\",\"subtests_passed\":{d},\"subtests_total\":{d},\"elapsed_ms\":{d},\"subtests\":[", .{ sub_p, sub_t, elapsed_ms }) catch return;
    line.appendSlice(allocator, meta) catch return;
    if (subtests_json_opt.len > 0) {
        line.appendSlice(allocator, subtests_json_opt) catch return;
    }
    line.appendSlice(allocator, "]}\n") catch return;
    let written: usize = 0;
    while (written < line.items.len) {
        const n = std.c.write(g_jsonl_fd, unsafe { line.items.ptr + written }, line.items.len - written);
        if (n <= 0) break;
        written += @as(usize, @intCast(n));
    }
}

fn openJsonlOut(path: []const u8) {
    if (path.len == 0 || path.len >= 4095) return;
    let buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, buf[0..path.len], path);
    buf[path.len] = 0;
    const p = unsafe { @as([*:0]const u8, @ptrCast(&buf)) };
    const fd = std.c.open(p, .{ .ACCMODE = .WRONLY, .CREAT = true, .APPEND = true }, @as(std.c.mode_t, 0o644));
    if (fd >= 0) {
        g_jsonl_fd = fd;
    }
}

fn readFileLocal(allocator: std.mem.Allocator, path: []const u8): ([]u8)! {
    if (path.len == 0 || path.len >= 4095) return error.PathTooLong;
    let buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, buf[0..path.len], path);
    buf[path.len] = 0;
    const p = unsafe { @as([*:0]const u8, @ptrCast(&buf)) };
    const fd = std.c.open(p, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(allocator, chunk[0..un])?;
    }
    return out.toOwnedSlice(allocator);
}

fn parseJsonStringArray(allocator: std.mem.Allocator, content: []const u8, out: *std.ArrayListUnmanaged([]const u8))! {
    let i: usize = 0;
    while (i < content.len) {
        if (content[i] != '"') {
            i += 1;
            continue;
        }
        i += 1;
        const start = i;
        while (i < content.len) {
            const c = content[i];
            if (c == '\\') {
                if (i + 1 < content.len) {
                    i += 2;
                } else {
                    i += 1;
                }
                continue;
            }
            if (c == '"') {
                break;
            }
            i += 1;
        }
        if (i < content.len && content[i] == '"') {
            const item = content[start..i];
            if (item.len > 0) {
                out.append(allocator, item)?;
            }
            i += 1;
        }
    }
}

fn splitCsvTrimmed(allocator: std.mem.Allocator, raw: []const u8, out: *std.ArrayListUnmanaged([]const u8))! {
    if (raw.len == 0) return;
    let it = std.mem.splitScalar(u8, raw, ',');
    while (part := it.next()) {
        const trimmed = std.mem.trim(u8, part, " \t\r\n");
        if (trimmed.len > 0) {
            out.append(allocator, trimmed)?;
        }
    }
}

fn isExcluded(path: []const u8, excludes: []const []const u8): bool {
    for (ex of excludes) {
        if (ex.len > 0 && std.mem.indexOf(u8, path, ex) != null) {
            return true;
        }
    }
    return false;
}

fn matchesPrefix(raw_path: []const u8, prefix: []const u8): bool {
    if (prefix.len == 0) return true;
    if (prefix[0] == '/') {
        if (raw_path.len > 0 && raw_path[0] == '/') {
            return std.mem.startsWith(u8, raw_path, prefix);
        }
        return std.mem.startsWith(u8, raw_path, prefix[1..]);
    }
    if (raw_path.len > 0 && raw_path[0] == '/') {
        return std.mem.startsWith(u8, raw_path[1..], prefix);
    }
    return std.mem.startsWith(u8, raw_path, prefix);
}

fn stripLeadingSlash(path: []const u8): []const u8 {
    if (path.len > 0 && path[0] == '/') {
        return path[1..];
    }
    return path;
}

fn dupeStr(allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
    if (s.len == 0) return "";
    const out = allocator.alloc(u8, s.len)?;
    std.mem.copyForwards(u8, out, s);
    return out;
}

struct FailSubtestInfo {
    name: []const u8 = "";
    message: []const u8 = "";

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.name.len > 0) allocator.free(_.name);
        if (_.message.len > 0) allocator.free(_.message);
        _.name = "";
        _.message = "";
    }
}

struct FailFileRecord {
    file_path: []const u8 = "";
    subtest_count: u8 = 0;
    subtests: [2]FailSubtestInfo = [FailSubtestInfo{}, FailSubtestInfo{}];
    fallback_msg: []const u8 = "";

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.file_path.len > 0) allocator.free(_.file_path);
        _.file_path = "";
        if (_.fallback_msg.len > 0) allocator.free(_.fallback_msg);
        _.fallback_msg = "";
        _.subtests[0].deinit(allocator);
        _.subtests[1].deinit(allocator);
    }
}

struct FailWorkerPartial {
    summary: WptBatchSummary = WptBatchSummary{},
    fails: std.ArrayListUnmanaged(FailFileRecord) = std.ArrayListUnmanaged(FailFileRecord).empty,

    fn deinit(*_, allocator: std.mem.Allocator) {
        let i: usize = 0;
        while (i < _.fails.items.len) : (i += 1) {
            _.fails.items[i].deinit(allocator);
        }
        _.fails.deinit(allocator);
    }
}

struct FailWorkerArg {
    wpt_root: []const u8 = "";
    rel_paths: []const []const u8 = [];
    start_idx: usize = 0;
    step: usize = 1;
    max_fails: usize = 0;
    out: *FailWorkerPartial;
}

fn failWorkerMain(arg: FailWorkerArg) {
    const allocator = std.heap.page_allocator;
    const runner = WptNativeRunner{};
    let local = FailWorkerPartial{};
    let i = arg.start_idx;
    while (i < arg.rel_paths.len) : (i += arg.step) {
        const f_start_ms = getHostMilliTimestamp();
        let rep = runner.runWptFile(allocator, arg.wpt_root, arg.rel_paths[i]) catch {
            const f_end_ms = getHostMilliTimestamp();
            const f_el: u64 = if (f_end_ms > f_start_ms) @as(u64, @intCast(f_end_ms - f_start_ms)) else 0;
            writeJsonlLine(allocator, arg.rel_paths[i], false, 0, 0, f_el, "");
            local.summary.files_total += 1;
            if (local.fails.items.len < arg.max_fails) {
                let rec = FailFileRecord{};
                rec.file_path = dupeStr(allocator, arg.rel_paths[i]) catch "";
                rec.fallback_msg = dupeStr(allocator, "[runWptFile error]") catch "";
                local.fails.append(allocator, rec) catch {
                    rec.deinit(allocator);
                };
            }
            continue;
        };
        defer rep.deinit(allocator);
        const f_end_ms = getHostMilliTimestamp();
        const f_el: u64 = if (f_end_ms > f_start_ms) @as(u64, @intCast(f_end_ms - f_start_ms)) else 0;
        if (g_jsonl_fd >= 0) {
            let sbuf = std.ArrayListUnmanaged(u8).empty;
            defer sbuf.deinit(allocator);
            let si: usize = 0;
            while (si < rep.subtests.items.len) : (si += 1) {
                const st = &rep.subtests.items[si];
                if (si > 0) sbuf.append(allocator, ',') catch {};
                sbuf.appendSlice(allocator, "{\"name\":\"") catch {};
                appendJsonEscaped(allocator, *sbuf, st.name);
                sbuf.appendSlice(allocator, "\",\"status\":\"") catch {};
                sbuf.appendSlice(allocator, if (st.passed) "PASS" else "FAIL") catch {};
                sbuf.appendSlice(allocator, "\",\"message\":\"") catch {};
                if (!st.passed) {
                    const m_cap: usize = if (std.c.getenv("WPT_FULL_MSG") != null) 4096 else 240;
                    const m_end = @min(st.message.len, m_cap);
                    appendJsonEscaped(allocator, *sbuf, st.message[0..m_end]);
                }
                sbuf.appendSlice(allocator, "\"}") catch {};
            }
            writeJsonlLine(
                allocator,
                rep.file_path,
                rep.passed,
                rep.subtests_passed,
                rep.subtests_passed + rep.subtests_failed,
                f_el,
                sbuf.items,
            );
        }
        local.summary.files_total += 1;
        if (rep.passed) {
            local.summary.files_passed += 1;
        } else if (local.fails.items.len < arg.max_fails) {
            let rec = FailFileRecord{};
            rec.file_path = dupeStr(allocator, rep.file_path) catch "";
            let st_idx: usize = 0;
            while (st_idx < rep.subtests.items.len && rec.subtest_count < 2) : (st_idx += 1) {
                const st = &rep.subtests.items[st_idx];
                if (!st.passed) {
                    const slot = @as(usize, rec.subtest_count);
                    rec.subtests[slot].name = dupeStr(allocator, st.name) catch "";
                    rec.subtests[slot].message = dupeStr(allocator, st.message) catch "";
                    rec.subtest_count += 1;
                }
            }
            if (rec.subtest_count == 0) {
                rec.fallback_msg = dupeStr(allocator, "[reftest fail]") catch "";
            }
            local.fails.append(allocator, rec) catch {
                rec.deinit(allocator);
            };
        }
        local.summary.subtests_total += rep.subtests_passed + rep.subtests_failed;
        local.summary.subtests_passed += rep.subtests_passed;
    }
    arg.out.* = local;
}

fn runBatchAndPrintFails(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_paths: []const []const u8,
    requested_workers: usize,
    max_fails: usize,
    printed_total: *usize,
): WptBatchSummary! {
    const start_ms = getHostMilliTimestamp();
    let partials: [16]FailWorkerPartial = [FailWorkerPartial{}; 16];
    defer {
        let di: usize = 0;
        while (di < 16) : (di += 1) {
            partials[di].deinit(allocator);
        }
    }

    let workers: usize = 1;
    if (rel_paths.len > 1 && requested_workers > 1) {
        workers = @min(@min(requested_workers, rel_paths.len), @as(usize, 16));
    }

    if (workers <= 1) {
        const arg = FailWorkerArg{
            wpt_root: wpt_root,
            rel_paths: rel_paths,
            start_idx: 0,
            step: 1,
            max_fails: max_fails,
            out: &partials[0],
        };
        failWorkerMain(arg);
    } else {
        let handles: [16](std.Thread)? = [null; 16];
        let wi: usize = 0;
        while (wi < workers) : (wi += 1) {
            const arg = FailWorkerArg{
                wpt_root: wpt_root,
                rel_paths: rel_paths,
                start_idx: wi,
                step: workers,
                max_fails: max_fails,
                out: &partials[wi],
            };
            handles[wi] = std.Thread.spawn(.{}, failWorkerMain, .{arg}) catch null;
            if (handles[wi] == null) {
                failWorkerMain(arg);
            }
        }
        let ji: usize = 0;
        while (ji < workers) : (ji += 1) {
            if (h := handles[ji]) {
                h.join();
            }
        }
    }

    let summary = WptBatchSummary{};
    let ai: usize = 0;
    while (ai < workers) : (ai += 1) {
        summary.files_total += partials[ai].summary.files_total;
        summary.files_passed += partials[ai].summary.files_passed;
        summary.subtests_total += partials[ai].summary.subtests_total;
        summary.subtests_passed += partials[ai].summary.subtests_passed;
    }

    let printed_this: usize = 0;
    let pi: usize = 0;
    while (pi < workers && printed_this < max_fails) : (pi += 1) {
        const fails = partials[pi].fails.items;
        let fi: usize = 0;
        while (fi < fails.len && printed_this < max_fails) : (fi += 1) {
            const rec = &fails[fi];
            printed_this += 1;
            printed_total.* += 1;
            std.debug.print("  FAIL [{d}] {s}\n", .{ printed_total.*, rec.file_path });
            if (rec.subtest_count > 0) {
                let si: usize = 0;
                while (si < @as(usize, rec.subtest_count)) : (si += 1) {
                    const st = &rec.subtests[si];
                    std.debug.print("    - {s}: {s}\n", .{ st.name, st.message });
                }
            } else {
                std.debug.print("    - {s}\n", .{ rec.fallback_msg });
            }
        }
    }

    const end_ms = getHostMilliTimestamp();
    if (end_ms > start_ms) {
        summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
    }
    return summary;
}

pub fn main()! {
    const allocator = std.heap.page_allocator;
    const wpt_root = DEFAULT_WPT_ROOT;

    let threads: usize = 8;
    if (ev_t := std.c.getenv("WPT_THREADS")) {
        const ts = std.mem.span(ev_t);
        const parsed = std.fmt.parseInt(usize, ts, 10) catch 8;
        if (parsed >= 1 && parsed <= 32) {
            threads = parsed;
        }
    }

    let mode_label: []const u8 = "MOLI(DEFAULT=1)";
    if (ev_m := std.c.getenv("CAPSURF_MOLI_LAYOUT")) {
        const ms = std.mem.span(ev_m);
        if (ms.len > 0 && ms[0] == '0') {
            mode_label = "LEGACY(MOLI=0)";
        }
    }

    let show_fails: usize = 0;
    if (ev_sf := std.c.getenv("WPT_SHOW_FAILS")) {
        const sfs = std.mem.span(ev_sf);
        show_fails = std.fmt.parseInt(usize, sfs, 10) catch 0;
    }

    if (ev_jo := std.c.getenv("WPT_JSONL_OUT")) {
        openJsonlOut(std.mem.span(ev_jo));
    }
    defer {
        if (g_jsonl_fd >= 0) {
            * = std.c.close(g_jsonl_fd);
            g_jsonl_fd = -1;
        }
    }

    let excludes = std.ArrayListUnmanaged([]const u8).empty;
    defer excludes.deinit(allocator);
    if (ev_ex := std.c.getenv("WPT_EXCLUDE")) {
        const ex_str = std.mem.span(ev_ex);
        splitCsvTrimmed(allocator, ex_str, *excludes)?;
    }

    const runner = WptNativeRunner{};

    let list_path: []const u8 = "";
    if (ev := std.c.getenv("WPT_FILES_LIST")) {
        list_path = std.mem.span(ev);
    }

    if (list_path.len > 0) {
        const content = readFileLocal(allocator, list_path)?;
        defer allocator.free(content);

        let files = std.ArrayListUnmanaged([]const u8).empty;
        defer files.deinit(allocator);

        let it = std.mem.splitScalar(u8, content, '\n');
        while (line_raw := it.next()) {
            let line = std.mem.trim(u8, line_raw, " \t\r\n");
            if (line.len == 0 || line[0] == '#') continue;
            if (isExcluded(line, excludes.items)) continue;
            line = stripLeadingSlash(line);
            files.append(allocator, line)?;
        }

        let printed_fails: usize = 0;
        const summary = if (show_fails > 0 || g_jsonl_fd >= 0)
            runBatchAndPrintFails(allocator, wpt_root, files.items, threads, show_fails, *printed_fails)?
        else
            runner.runWptFileBatchConcurrent(allocator, wpt_root, files.items, threads)?;
        std.debug.print(
            "[WPT-Native {s} threads={d}] files={d}/{d} passed | subtests={d}/{d} passed | elapsed={d}ms\n",
            .{
                mode_label,
                threads,
                summary.files_passed,
                summary.files_total,
                summary.subtests_passed,
                summary.subtests_total,
                summary.elapsed_ms,
            },
        );
        return;
    }

    let filter_raw: []const u8 = DEFAULT_WPT_FILTER;
    if (ev_f := std.c.getenv("WPT_FILTER")) {
        const fs = std.mem.span(ev_f);
        if (fs.len > 0) {
            filter_raw = fs;
        }
    }

    let prefixes = std.ArrayListUnmanaged([]const u8).empty;
    defer prefixes.deinit(allocator);
    splitCsvTrimmed(allocator, filter_raw, *prefixes)?;
    if (prefixes.items.len == 0) {
        splitCsvTrimmed(allocator, DEFAULT_WPT_FILTER, *prefixes)?;
    }

    const json_content = readFileLocal(allocator, DEFAULT_WPT_TESTS_JSON)?;
    defer allocator.free(json_content);

    let all_tests = std.ArrayListUnmanaged([]const u8).empty;
    defer all_tests.deinit(allocator);
    parseJsonStringArray(allocator, json_content, *all_tests)?;

    let matched = std.ArrayListUnmanaged([]const u8).empty;
    defer matched.deinit(allocator);

    let total_files_passed: u64 = 0;
    let total_files_total: u64 = 0;
    let total_subtests_passed: u64 = 0;
    let total_subtests_total: u64 = 0;
    let total_elapsed_ms: u64 = 0;
    let remaining_fails: usize = show_fails;
    let printed_fails: usize = 0;

    for (prefix of prefixes.items) {
        matched.clearRetainingCapacity();
        for (raw_path of all_tests.items) {
            if (!matchesPrefix(raw_path, prefix)) continue;
            if (isExcluded(raw_path, excludes.items)) continue;
            const rel = stripLeadingSlash(raw_path);
            if (rel.len > 0) {
                matched.append(allocator, rel)?;
            }
        }

        let summary = WptBatchSummary{};
        if (remaining_fails > 0 || g_jsonl_fd >= 0) {
            const before_printed = printed_fails;
            summary = runBatchAndPrintFails(allocator, wpt_root, matched.items, threads, remaining_fails, *printed_fails)?;
            const delta = printed_fails - before_printed;
            if (delta >= remaining_fails) {
                remaining_fails = 0;
            } else {
                remaining_fails -= delta;
            }
        } else {
            summary = runner.runWptFileBatchConcurrent(allocator, wpt_root, matched.items, threads)?;
        }
        std.debug.print(
            "[WPT-Native {s} threads={d} filter={s}] files={d}/{d} passed | subtests={d}/{d} passed | elapsed={d}ms\n",
            .{
                mode_label,
                threads,
                prefix,
                summary.files_passed,
                summary.files_total,
                summary.subtests_passed,
                summary.subtests_total,
                summary.elapsed_ms,
            },
        );

        total_files_passed += summary.files_passed;
        total_files_total += summary.files_total;
        total_subtests_passed += summary.subtests_passed;
        total_subtests_total += summary.subtests_total;
        total_elapsed_ms += summary.elapsed_ms;
    }

    std.debug.print(
        "[WPT-Native {s} threads={d} filter=TOTAL] files={d}/{d} passed | subtests={d}/{d} passed | elapsed={d}ms\n",
        .{
            mode_label,
            threads,
            total_files_passed,
            total_files_total,
            total_subtests_passed,
            total_subtests_total,
            total_elapsed_ms,
        },
    );
}
