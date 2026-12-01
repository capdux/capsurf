import { CdpClient, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch24_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_contextual_class_name] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "inserted-script-may-name-class-of-get-or-async")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var s = document.createElement('script');" ++
            "s.textContent = \"class of extends Array { tag() { return 'of'; } } var get = class get {}; window.parsed = new of().tag() + ':' + get.name + ':' + (class async {}).name;\";" ++
            "document.head.appendChild(s);" ++
            "setTimeout(function () { document.title = 'done ' + window.parsed; }, 100);" ++
            "</script>",
        );

        let ok = false;
        if (set_ok) {
            const deadline = nowMs() + 20_000;
            while (nowMs() < deadline) {
                if (client.evalTrue("document.title.startsWith('done')")) {
                    ok = client.evalStr("document.title", "done of:get:async");
                    break;
                }
                sleepMs(50);
            }
        }

        checkCase(
            "e2e_boa_contextual_class_name",
            *passed,
            *failed,
            "inserted-script-may-name-class-of-get-or-async",
            ok,
        );
    }

    std.debug.print("[e2e_boa_contextual_class_name] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
