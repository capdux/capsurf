import { CdpClient, appendJsonEscaped, checkCase, shouldRunCase } from "./batch87_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_response_body_unknown_id] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "Network.getResponseBody fails for an id the engine never issued")) {
        let ok = false;
        const res = client.sendRoot("Network.getResponseBody", "{\"requestId\":\"never-issued\"}") catch null;
        if (r := res) {
            defer alloc.free(r);
            ok = std.mem.indexOf(u8, r, "-32000") != null &&
                std.mem.indexOf(u8, r, "No resource with given identifier found") != null;
        }
        checkCase(
            "e2e_response_body_unknown_id",
            *passed,
            *failed,
            "Network.getResponseBody fails for an id the engine never issued",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Network.getResponseBody still answers a request the engine issued")) {
        client.clearDocRequestId();
        const en_ok = client.sendOk("Network.enable", "{}");
        const nav_ok = client.navigate("data:text/html;charset=utf-8,%3Cp%3Ekept%3C%2Fp%3E");
        if (client.docRequestId().len == 0) {
            * = client.evalTrue("true");
        }
        const doc_id = client.docRequestId();
        let ok = false;
        if (en_ok && nav_ok && doc_id.len > 0) {
            let pbuf: std.ArrayList(u8) = .empty;
            defer pbuf.deinit(alloc);
            const p_ok = blk: {
                pbuf.appendSlice(alloc, "{\"requestId\":\"") catch break :blk false;
                appendJsonEscaped(alloc, *pbuf, doc_id) catch break :blk false;
                pbuf.appendSlice(alloc, "\"}") catch break :blk false;
                break :blk true;
            };
            if (p_ok) {
                const body_res = client.send("Network.getResponseBody", pbuf.items) catch null;
                if (br := body_res) {
                    defer alloc.free(br);
                    ok = std.mem.indexOf(u8, br, "<p>kept</p>") != null ||
                        std.mem.indexOf(u8, br, "\\u003cp\\u003ekept\\u003c/p\\u003e") != null;
                }
            }
        }
        checkCase(
            "e2e_response_body_unknown_id",
            *passed,
            *failed,
            "Network.getResponseBody still answers a request the engine issued",
            ok,
        );
    }

    std.debug.print("[e2e_response_body_unknown_id] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
