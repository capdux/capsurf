import { CdpClient, checkCase, shouldRunCase } from "./batch49_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigator_send_beacon] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "navigator.sendBeacon is callable from page event handlers")) {
        const set_ok = client.setContent("<button id=send>send</button>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  let returned = false;" ++
            "  let threw = false;" ++
            "  document.querySelector('#send').addEventListener('click', () => {" ++
            "    try {" ++
            "      returned = navigator.sendBeacon('https://example.com/analytics', 'event');" ++
            "    } catch {" ++
            "      threw = true;" ++
            "    }" ++
            "  });" ++
            "  document.querySelector('#send').click();" ++
            "  return returned === true && threw === false && typeof navigator.sendBeacon === 'function';" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_send_beacon",
            *passed,
            *failed,
            "navigator.sendBeacon is callable from page event handlers",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "navigator.sendBeacon accepts relative URLs on HTTP documents")) {
        const reset_ok = client.resetTarget();
        const nav_ok = reset_ok && client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  try {" ++
            "    return navigator.sendBeacon('/analytics', 'event') === true;" ++
            "  } catch (error) {" ++
            "    return false;" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_send_beacon",
            *passed,
            *failed,
            "navigator.sendBeacon accepts relative URLs on HTTP documents",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "navigator.sendBeacon throws for an invalid URL")) {
        const reset_ok = client.resetTarget();
        const set_ok = reset_ok && client.setContent("<p>Beacon URL validation</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  try {" ++
            "    navigator.sendBeacon('http://example.com:80:');" ++
            "    return false;" ++
            "  } catch (error) {" ++
            "    const name = error?.name ?? String(error).split(':', 1)[0];" ++
            "    return name === 'TypeError';" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_navigator_send_beacon",
            *passed,
            *failed,
            "navigator.sendBeacon throws for an invalid URL",
            ok,
        );
    }

    std.debug.print("[e2e_navigator_send_beacon] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
