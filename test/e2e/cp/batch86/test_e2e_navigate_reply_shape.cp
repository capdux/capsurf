import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch86_helpers";

fn hasBaseReplyShape(res: []const u8): bool {
    const fid = extractJsonString(res, "frameId") orelse return false;
    const lid = extractJsonString(res, "loaderId") orelse return false;
    if (fid.len == 0 || lid.len == 0) return false;
    if (std.mem.indexOf(u8, res, "\"isDownload\":false") == null) return false;
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return false;
    return true;
}

fn countResultKeys(res: []const u8): usize {
    // Extract the "result":{...} object and count top-level keys inside it
    const rpos = std.mem.indexOf(u8, res, "\"result\":{") orelse return 0;
    const obj_start = rpos + "\"result\":".len;
    let depth: i32 = 0;
    let in_str = false;
    let keys: usize = 0;
    let expecting_key = true;
    let i = obj_start;
    while (i < res.len) : (i += 1) {
        const ch = res[i];
        if (in_str) {
            if (ch == '\\') {
                i += 1;
                continue;
            }
            if (ch == '"') {
                in_str = false;
            }
            continue;
        }
        if (ch == '"') {
            in_str = true;
            if (depth == 1 && expecting_key) {
                keys += 1;
                expecting_key = false;
            }
        } else if (ch == '{') {
            depth += 1;
        } else if (ch == '}') {
            depth -= 1;
            if (depth == 0) break;
        } else if (ch == ',' && depth == 1) {
            expecting_key = true;
        }
    }
    return keys;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigate_reply_shape] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page-navigate-replies-with-chromes-keys-isdownload-included")) {
        let ok = true;

        const r1 = client.navigateRaw("data:text/html,<p>loaded</p>") catch "";
        if (r1.len == 0) {
            ok = false;
        } else {
            defer alloc.free(r1);
            if (!hasBaseReplyShape(r1) || countResultKeys(r1) != 3 || std.mem.indexOf(u8, r1, "\"errorText\"") != null) {
                std.debug.print("[e2e_navigate_reply_shape] r1 mismatch: {s}\n", .{r1});
                ok = false;
            }
        }

        if (ok) {
            const r2 = client.navigateRaw("about:blank") catch "";
            if (r2.len == 0) {
                ok = false;
            } else {
                defer alloc.free(r2);
                if (!hasBaseReplyShape(r2) || countResultKeys(r2) != 3 || std.mem.indexOf(u8, r2, "\"errorText\"") != null) {
                    std.debug.print("[e2e_navigate_reply_shape] r2 mismatch: {s}\n", .{r2});
                    ok = false;
                }
            }
        }

        if (ok) {
            const r3 = client.navigateRaw("https://ks.invalid/__fixtures/status-204") catch "";
            if (r3.len == 0) {
                ok = false;
            } else {
                defer alloc.free(r3);
                const et = extractJsonString(r3, "errorText") orelse "";
                if (!hasBaseReplyShape(r3) || countResultKeys(r3) != 4 || !std.mem.eql(u8, et, "net::ERR_ABORTED")) {
                    std.debug.print("[e2e_navigate_reply_shape] r3 mismatch: {s}\n", .{r3});
                    ok = false;
                }
            }
        }

        checkCase(
            "e2e_navigate_reply_shape",
            *passed,
            *failed,
            "page-navigate-replies-with-chromes-keys-isdownload-included",
            ok,
        );
    }

    std.debug.print("[e2e_navigate_reply_shape] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
