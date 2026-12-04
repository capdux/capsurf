// test/wpt/wpt_native_cli.cp
// Zero-CDP, zero-WebSocket, zero-subprocess multi-threaded in-process WPT runner CLI.
// Usage:
//   WPT_FILES_LIST=/path/to/list.txt [WPT_THREADS=8] [CAPSURF_MOLI_LAYOUT=0|1] ./bin/test/wpt/wpt_native_cli

import { WptNativeRunner } from "../../src/eval/wpt_native_runner.cp";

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

pub fn main()! {
    const allocator = std.heap.page_allocator;
    const wpt_root = "/data/dev/capsurf/test/wpt/.wpt";

    let list_path: []const u8 = "";
    if (ev := std.c.getenv("WPT_FILES_LIST")) {
        list_path = std.mem.span(ev);
    }
    if (list_path.len == 0) {
        std.debug.print("Usage: WPT_FILES_LIST=/path/to/list.txt [WPT_THREADS=8] [CAPSURF_MOLI_LAYOUT=0|1] wpt_native_cli\n", .{});
        return error.MissingFileList;
    }

    let threads: usize = 8;
    if (ev_t := std.c.getenv("WPT_THREADS")) {
        const ts = std.mem.span(ev_t);
        const parsed = std.fmt.parseInt(usize, ts, 10) catch 8;
        if (parsed >= 1 && parsed <= 32) {
            threads = parsed;
        }
    }

    let mode_label: []const u8 = "LEGACY(MOLI=0)";
    if (ev_m := std.c.getenv("CAPSURF_MOLI_LAYOUT")) {
        const ms = std.mem.span(ev_m);
        if (ms.len > 0 && ms[0] != '0') {
            mode_label = "MOLI(MOLI=1)";
        }
    }

    const content = readFileLocal(allocator, list_path)?;
    defer allocator.free(content);

    let files = std.ArrayListUnmanaged([]const u8).empty;
    defer files.deinit(allocator);

    let it = std.mem.splitScalar(u8, content, '\n');
    while (line_raw := it.next()) {
        let line = std.mem.trim(u8, line_raw, " \t\r\n");
        if (line.len == 0 || line[0] == '#') continue;
        if (line[0] == '/') {
            line = line[1..];
        }
        files.append(allocator, line)?;
    }

    const runner = WptNativeRunner{};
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
}
