// test/wpt/wpt_native_cli.cp
// Zero-CDP, zero-WebSocket, zero-subprocess multi-threaded in-process WPT runner CLI.
// Usage:
//   Mode 1 (direct wpt-tests.json filter, default):
//     [WPT_FILTER=/css/css-sizing/,/css/css-tables/,/css/css-flexbox/abspos/] \
//     [WPT_EXCLUDE=-print.html] [WPT_THREADS=8] [CAPSURF_MOLI_LAYOUT=0|1] \
//     ./bin/test/wpt/wpt_native_cli
//   Mode 2 (explicit file list, backwards-compatible):
//     WPT_FILES_LIST=/path/to/list.txt [WPT_EXCLUDE=-print.html] \
//     [WPT_THREADS=8] [CAPSURF_MOLI_LAYOUT=0|1] ./bin/test/wpt/wpt_native_cli

import { WptNativeRunner } from "../../src/eval/wpt_native_runner.cp";

const DEFAULT_WPT_ROOT: []const u8 = "/data/dev/capsurf/test/wpt/.wpt";
const DEFAULT_WPT_TESTS_JSON: []const u8 = "/data/dev/capsurf/test/wpt/wpt-tests.json";
const DEFAULT_WPT_FILTER: []const u8 = "/css/css-sizing/,/css/css-tables/,/css/css-flexbox/abspos/";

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

        const summary = runner.runWptFileBatchConcurrent(allocator, wpt_root, files.items, threads)?;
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

        const summary = runner.runWptFileBatchConcurrent(allocator, wpt_root, matched.items, threads)?;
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
