import { CdpClient, checkCase, shouldRunCase, containsIgnoreCase } from "./batch86_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigate_isolate_death] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-navigate-whose-page-isolate-dies-before-the-page-is-ready-fails")) {
        // Equivalent to setContent(page, '<link rel="stylesheet" href="https://ks.invalid/__fixtures/slow-css?ms=2000"><script>document.title = "ran";</script><p>never ready</p>')
        // with browserFactory({ query: "?ksWallCapMs=800" }).
        const data_url =
            "data:text/html;charset=utf-8,%3Clink%20rel%3D%22stylesheet%22%20href%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fslow-css%3Fms%3D2000%22%3E%3Cscript%3Edocument.title%20%3D%20%22ran%22%3B%3C%2Fscript%3E%3Cp%3Enever%20ready%3C%2Fp%3E";
        let ok = false;
        const nav_res = client.navigateRaw(data_url) catch "";
        if (nav_res.len > 0) {
            defer alloc.free(nav_res);
            if (containsIgnoreCase(nav_res, "wall-clock cap")) {
                ok = true;
            } else {
                const eval_res = client.evaluate("document.title") catch "";
                if (eval_res.len > 0) {
                    defer alloc.free(eval_res);
                    if (containsIgnoreCase(eval_res, "wall-clock cap")) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(
            "e2e_navigate_isolate_death",
            *passed,
            *failed,
            "a-navigate-whose-page-isolate-dies-before-the-page-is-ready-fails",
            ok,
        );
    }

    std.debug.print("[e2e_navigate_isolate_death] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
