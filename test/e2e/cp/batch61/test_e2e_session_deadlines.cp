import { CdpClient, RawWsSession, WsCloseInfo, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch61_helpers";

fn waitClose(ws: *RawWsSession, timeout_ms: i64): WsCloseInfo {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (info := ws.pollOnce()) {
            return info;
        }
        sleepMs(20);
    }
    return WsCloseInfo{ closed: false };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_session_deadlines] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();
    client.disconnectWsOnly();
    sleepMs(30);

    if (shouldRunCase(case_filter, "an idle session is closed with a reason the client can read")) {
        let ok = false;
        if (ws := RawWsSession.connect(alloc, port, "/devtools/browser?ksIdleMs=600") catch null) {
            let s = ws;
            defer s.deinit();
            const ev = waitClose(*s, 20000);
            ok = ev.closed && ev.code == 1001 && std.mem.indexOf(u8, ev.reason(), "idle") != null;
            if (!ok) {
                std.debug.print("  [diag c1] closed={any} code={d} reason='{s}'\n", .{ ev.closed, ev.code, ev.reason() });
            }
        } else {
            std.debug.print("  [diag c1] connect failed\n", .{});
        }
        checkCase(
            "e2e_session_deadlines",
            *passed,
            *failed,
            "an idle session is closed with a reason the client can read",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page JS alone does not renew the idle clock")) {
        let ok = false;
        if (ws := RawWsSession.connect(alloc, port, "/devtools/browser?ksIdleMs=1500") catch null) {
            let s = ws;
            defer s.deinit();
            const nav_msg =
                "{\"id\":1,\"method\":\"Page.navigate\",\"params\":{\"url\":\"data:text/html,%3Cscript%3EsetInterval(()%20%3D%3E%20fetch('%2F')%2C%20100)%3C%2Fscript%3E\"}}";
            * = s.sendText(nav_msg);
            const ev = waitClose(*s, 30000);
            ok = ev.closed && std.mem.indexOf(u8, ev.reason(), "idle") != null;
        }
        checkCase(
            "e2e_session_deadlines",
            *passed,
            *failed,
            "page JS alone does not renew the idle clock",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "client traffic renews the idle clock, and the wall clock still fires")) {
        let ok = false;
        if (ws := RawWsSession.connect(alloc, port, "/devtools/browser?ksIdleMs=800&ksMaxSessionMs=3000") catch null) {
            let s = ws;
            defer s.deinit();
            const started = nowMs();
            let last_ping = started;
            let ticks: i64 = 0;
            let ev = WsCloseInfo{ closed: false };
            while ((nowMs() - started) < 30000) {
                if (info := s.pollOnce()) {
                    ev = info;
                    break;
                }
                const now = nowMs();
                if ((now - last_ping) >= 300) {
                    ticks += 1;
                    last_ping = now;
                    let msg_buf: [128]u8 = undefined;
                    const msg = std.fmt.bufPrint(&msg_buf, "{{\"id\":{d},\"method\":\"Target.getTargets\"}}", .{100 + ticks}) catch "";
                    if (msg.len > 0) {
                        * = s.sendText(msg);
                    }
                }
                sleepMs(20);
            }
            const elapsed = nowMs() - started;
            ok = ev.closed && elapsed > 1200 && std.mem.indexOf(u8, ev.reason(), "session exceeded") != null;
            if (!ok) {
                std.debug.print("  [diag c3] closed={any} code={d} elapsed={d} reason='{s}'\n", .{ ev.closed, ev.code, elapsed, ev.reason() });
            }
        } else {
            std.debug.print("  [diag c3] connect failed\n", .{});
        }
        checkCase(
            "e2e_session_deadlines",
            *passed,
            *failed,
            "client traffic renews the idle clock, and the wall clock still fires",
            ok,
        );
    }

    std.debug.print("[e2e_session_deadlines] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
