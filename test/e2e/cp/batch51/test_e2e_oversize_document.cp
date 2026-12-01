import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
} from "./batch51_helpers";

const ORIGIN: []const u8 = "https://ks.invalid/__fixtures/oversize-doc.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_oversize_document] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an announced over-cap document fails the navigation")) {
        let ok = false;
        if (res := client.send("Page.navigate", "{\"url\":\"" ++ ORIGIN ++ "?declared=67108864\"}") catch null) {
            defer alloc.free(res);
            if (err_txt := extractJsonString(res, "errorText")) {
                ok = std.mem.eql(u8, err_txt, "net::ERR_FILE_TOO_BIG");
            }
        }
        checkCase(
            "e2e_oversize_document",
            *passed,
            *failed,
            "an announced over-cap document fails the navigation",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an endless document with no Content-Length aborts mid-stream")) {
        let ok = false;
        if (res := client.send("Page.navigate", "{\"url\":\"" ++ ORIGIN ++ "?endless=1\"}") catch null) {
            defer alloc.free(res);
            if (err_txt := extractJsonString(res, "errorText")) {
                ok = std.mem.eql(u8, err_txt, "net::ERR_FILE_TOO_BIG");
            }
        }
        checkCase(
            "e2e_oversize_document",
            *passed,
            *failed,
            "an endless document with no Content-Length aborts mid-stream",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an under-cap document still navigates")) {
        let ok = false;
        if (res := client.send("Page.navigate", "{\"url\":\"" ++ ORIGIN ++ "\"}") catch null) {
            defer alloc.free(res);
            ok = extractJsonString(res, "errorText") == null &&
                std.mem.indexOf(u8, res, "\"error\"") == null;
        }
        checkCase(
            "e2e_oversize_document",
            *passed,
            *failed,
            "an under-cap document still navigates",
            ok,
        );
    }

    std.debug.print("[e2e_oversize_document] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
