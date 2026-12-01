import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch98_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_error_stack] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an-errors-stack-on-boa-leads-with-its-name-and-message")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var s = document.createElement(\"script\");" ++
            "s.textContent = " ++
            "\"var first = function (e) { return String(e.stack).split(\\\"\\\\n\\\")[0]; };\\n\" +" ++
            "\"var named = new Error(\\\"renamed\\\");\\n\" +" ++
            "\"named.name = \\\"ConfigError\\\";\\n\" +" ++
            "\"var out = [first(new TypeError(\\\"bad thing\\\")), first(named), first(new Error())];\\n\" +" ++
            "\"try { null.x; } catch (e) { out.push(String(e.stack).indexOf(e.message) >= 0); }\\n\" +" ++
            "\"window.__stacks = out;\\n\";" ++
            "document.head.appendChild(s);" ++
            "</script>",
        );

        let ready = false;
        if (set_ok) {
            const deadline = nowMs() + 20_000;
            while (nowMs() < deadline) {
                if (client.evalTrue("!!globalThis.__stacks")) {
                    ready = true;
                    break;
                }
                sleepMs(50);
            }
        }

        let stacks_ok = false;
        if (ready) {
            const res = client.evaluate("JSON.stringify(globalThis.__stacks)") catch "";
            defer if (res.len > 0) alloc.free(res);
            stacks_ok = std.mem.indexOf(u8, res, "TypeError: bad thing") != null &&
                std.mem.indexOf(u8, res, "ConfigError: renamed") != null &&
                std.mem.indexOf(u8, res, "\\\"Error\\\"") != null &&
                std.mem.indexOf(u8, res, ",true]") != null;
            if (!stacks_ok) {
                std.debug.print("[e2e_boa_error_stack] unexpected stacks res: {s}\n", .{res});
            }
        }

        checkCase(
            "e2e_boa_error_stack",
            *passed,
            *failed,
            "an-errors-stack-on-boa-leads-with-its-name-and-message",
            set_ok && ready && stacks_ok,
        );
    }

    std.debug.print("[e2e_boa_error_stack] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
