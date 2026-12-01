import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch23_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_accessor_descriptor] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page-code-reads-a-boa-accessor-back-as-an-accessor")) {
        const html =
            "<!doctype html><title>t</title><script>" ++
            "var s = document.createElement(\"script\");" ++
            "s.textContent = \"var calls = 0; window.boaProps = { plain: 1, get value() { calls++; return 'v'; }, set value(x) { window.boaSet = x; } };\";" ++
            "document.head.appendChild(s);" ++
            "setTimeout(function () {" ++
            "  var d = Object.getOwnPropertyDescriptor(window.boaProps, \"value\");" ++
            "  d.set(\"typed\");" ++
            "  document.title = JSON.stringify({" ++
            "    get: typeof d.get, set: typeof d.set, hasValue: \"value\" in d, getterRan: window.calls," ++
            "    boaSet: window.boaSet, plain: Object.getOwnPropertyDescriptor(window.boaProps, \"plain\").value," ++
            "  });" ++
            "}, 100);" ++
            "</script>";

        let ok = false;
        if (client.setContent(html)) {
            const deadline = nowMs() + 20000;
            while (nowMs() < deadline) {
                if (client.evalTrue("document.title.startsWith('{')")) {
                    ok = client.evalTrue(
                        "(() => {" ++
                        "  const o = JSON.parse(document.title);" ++
                        "  return o.get === 'function'" ++
                        "    && o.set === 'function'" ++
                        "    && o.hasValue === false" ++
                        "    && o.getterRan === 0" ++
                        "    && o.boaSet === 'typed'" ++
                        "    && o.plain === 1;" ++
                        "})()",
                    );
                    break;
                }
                sleepMs(50);
            }
        }
        checkCase(
            "e2e_boa_accessor_descriptor",
            *passed,
            *failed,
            "page-code-reads-a-boa-accessor-back-as-an-accessor",
            ok,
        );
    }

    std.debug.print("[e2e_boa_accessor_descriptor] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
