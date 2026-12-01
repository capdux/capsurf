import { CdpClient, checkCase, shouldRunCase } from "./batch93_helpers";

const FIRST: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const NEXT: []const u8 = "https://ks-other.invalid/__fixtures/lifecycle.html";

fn countUnloadCookies(json: []const u8, expected_domain_only: []const u8): bool {
    let count: usize = 0;
    let pos: usize = 0;
    while (idx := std.mem.indexOfPos(u8, json, pos, "\"name\":\"ks_unload\"")) {
        count += 1;
        const win_start = if (idx > 128) idx - 128 else 0;
        const win_end = @min(json.len, idx + 256);
        const obj_slice = json[win_start..win_end];
        let dom_pat_buf: [128]u8 = undefined;
        const dom_pat = std.fmt.bufPrint(&dom_pat_buf, "\"domain\":\"{s}\"", .{expected_domain_only}) catch return false;
        if (std.mem.indexOf(u8, obj_slice, dom_pat) == null) {
            return false;
        }
        pos = idx + 18;
    }
    return count == 1;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_unload_cookie_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an outgoing document's unload cookies stay on its own host")) {
        let ok = client.gotoLoad(FIRST, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => { addEventListener('pagehide', () => { document.cookie = 'ks_unload=1; Path=/'; }); return true; })()",
            );
        }
        if (ok) {
            ok = client.gotoLoad(NEXT, 15000);
        }
        if (ok) {
            const res = client.send("Network.getAllCookies", "{}") catch "";
            defer if (res.len > 0) alloc.free(res);
            ok = res.len > 0 && std.mem.indexOf(u8, res, "\"error\"") == null &&
                countUnloadCookies(res, "ks.invalid");
        }

        checkCase(
            "e2e_unload_cookie_origin",
            *passed,
            *failed,
            "an outgoing document's unload cookies stay on its own host",
            ok,
        );
    }

    std.debug.print("[e2e_unload_cookie_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
