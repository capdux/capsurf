import { CdpClient, checkCase, shouldRunCase } from "./batch31_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_evaluate_native_throw] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "exception-thrown-by-native-page-code-keeps-class-and-message")) {
        const set_ok = client.setContent(
            "<script>window.fail = () => { throw new TypeError(\"broken styles\"); };</script>",
        );
        let ok = set_ok;
        if (ok) {
            const exprs: [3][]const u8 = [
                "{\"expression\":\"fail()\",\"awaitPromise\":true}",
                "{\"expression\":\"[1].map(() => fail())\",\"awaitPromise\":true}",
                "{\"expression\":\"(async () => fail())()\",\"awaitPromise\":true}",
            ];
            for (expr_params of exprs) {
                const res = client.send("Runtime.evaluate", expr_params) catch {
                    ok = false;
                    break;
                };
                defer client.alloc.free(res);
                const has_class = std.mem.indexOf(u8, res, "\"className\":\"TypeError\"") != null;
                const has_desc = std.mem.indexOf(u8, res, "TypeError: broken styles\\n") != null;
                if (!has_class || !has_desc) {
                    std.debug.print("[e2e_evaluate_native_throw] unexpected reply for {s}: {s}\n", .{ expr_params, res });
                    ok = false;
                }
            }
        }
        checkCase(
            "e2e_evaluate_native_throw",
            *passed,
            *failed,
            "exception-thrown-by-native-page-code-keeps-class-and-message",
            ok,
        );
    }

    std.debug.print("[e2e_evaluate_native_throw] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
