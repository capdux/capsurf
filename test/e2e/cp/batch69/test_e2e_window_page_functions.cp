import { CdpClient, checkCase, shouldRunCase } from "./batch69_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_window_page_functions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a function the page stores on window reads back as itself")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var arrow = () => {}; window.setTimeout = arrow;" ++
            "var method = ({ m() {} }).m; window.requestAnimationFrame = method;" ++
            "var bound = function () {}.bind(null); window.addEventListener = bound;" ++
            "var viaBoa = new Function(\"a\", \"var f = function () {}; a.setInterval = f; return a.setInterval === f;\")(window);" ++
            "document.title = JSON.stringify([window.setTimeout === arrow, window.requestAnimationFrame === method, window.addEventListener === bound, viaBoa]);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue("document.title === '[true,true,true,true]'");
        checkCase(
            "e2e_window_page_functions",
            *passed,
            *failed,
            "a function the page stores on window reads back as itself",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a bound or proxied function stored on window reads back as itself")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var fresh = function () {}.bind(null); window.pageHook = fresh;" ++
            "var proxied = new Proxy(() => {}, {}); window.pageProxy = proxied;" ++
            "document.title = JSON.stringify([window.pageHook === fresh, window.pageProxy === proxied]);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue("document.title === '[true,true]'");
        checkCase(
            "e2e_window_page_functions",
            *passed,
            *failed,
            "a bound or proxied function stored on window reads back as itself",
            ok,
        );
    }

    std.debug.print("[e2e_window_page_functions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
