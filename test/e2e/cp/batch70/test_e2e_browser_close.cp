import {
    CdpNativeWsTransport,
    CdpBrowserLaunchOptions,
} from "cap:cdp";
import { RawWsSession, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch70_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const case_name = "Browser.close replies, then the engine closes the socket";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        let tr = CdpNativeWsTransport.init(alloc);
        defer tr.deinit();

        const opts = CdpBrowserLaunchOptions{
            headless: true,
            executable_path: "/data/dev/capsurf/bin_dev/main",
            remote_debugging_port: port,
            user_data_dir: dir,
            timeout_ms: 15000,
        };
        let launched = true;
        tr.launchAndConnect(opts) catch |e| {
            std.debug.print("[e2e_browser_close] launch error: {any}\n", .{e});
            launched = false;
        };

        if (launched) {
            // Close only the WS fd (do not kill child_pid) so the single-threaded accept loop
            // can accept our RawWsSession on /devtools/browser.
            if (tr.fd >= 0) {
                * = std.c.close(tr.fd);
                tr.fd = -1;
            }
            sleepMs(20);
            if (ws_res := RawWsSession.connect(alloc, port, "/devtools/browser") catch null) {
                let ws = ws_res;
                defer ws.deinit();

                let saw_reply = false;
                let reply_before_close = false;
                let saw_close = false;
                let close_code: u16 = 0;
                let reason_buf: [256]u8 = undefined;
                let reason_len: usize = 0;

                if (ws.sendText("{\"id\":1,\"method\":\"Browser.close\"}")) {
                    const t0 = nowMs();
                    while ((nowMs() - t0) < 5_000) {
                        const ev = ws.pollFrame();
                        if (ev.kind == 1) {
                            if (txt := ev.text) {
                                defer alloc.free(txt);
                                if (std.mem.indexOf(u8, txt, "\"id\":1") != null &&
                                    std.mem.indexOf(u8, txt, "\"result\":{}") != null)
                                {
                                    saw_reply = true;
                                    if (!saw_close) reply_before_close = true;
                                }
                            }
                        } else if (ev.kind == 2) {
                            saw_close = true;
                            close_code = ev.close_code;
                            reason_len = ev.reason_len;
                            if (reason_len > 0) {
                                @memcpy(reason_buf[0..reason_len], ev.reason_buf[0..reason_len]);
                            }
                            break;
                        } else {
                            sleepMs(10);
                        }
                    }
                }

                const reason = reason_buf[0..reason_len];
                ok = saw_reply && reply_before_close && saw_close &&
                    close_code == 1000 && std.mem.eql(u8, reason, "Browser.close");
            }
        }

        checkCase("e2e_browser_close", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_browser_close] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
