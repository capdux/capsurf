import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch81_helpers";

const MARKUP: []const u8 =
    "<!doctype html><title>input reply</title><p>input reply</p><script>" ++
    "Object.defineProperty(Object.prototype, \"then\", {" ++
    "  configurable: true," ++
    "  get() {" ++
    "    const own = (k) => Object.prototype.hasOwnProperty.call(this, k);" ++
    "    if (own(\"defaultPrevented\") && own(\"cookieWrites\") && !own(\"hashNavigateTo\")) {" ++
    "      this.hashNavigateTo = \"https://ks-other.invalid/__fixtures/lifecycle.html#moved\";" ++
    "    }" ++
    "    return undefined;" ++
    "  }," ++
    "});" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_input_reply_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "key-event-reply-cannot-move-origin")) {
        let ok = client.setDataContent(MARKUP);
        let start_buf: [2048]u8 = undefined;
        let start_url: []const u8 = "";
        if (ok) {
            const r = client.evaluate("location.href") catch null;
            if (res := r) {
                defer alloc.free(res);
                if (u := extractJsonString(res, "value")) {
                    const n = @min(u.len, start_buf.len);
                    @memcpy(start_buf[0..n], u[0..n]);
                    start_url = start_buf[0..n];
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            const pe = client.send("Page.enable", "{}") catch null;
            if (res := pe) alloc.free(res) else ok = false;
        }
        if (ok) {
            client.setCaptureEvents(true);
            client.clearEvents();

            const kd = client.send(
                "Input.dispatchKeyEvent",
                "{\"type\":\"keyDown\",\"key\":\"Escape\",\"code\":\"Escape\",\"windowsVirtualKeyCode\":27}",
            ) catch null;
            if (res := kd) alloc.free(res) else ok = false;

            if (ok) {
                const ku = client.send(
                    "Input.dispatchKeyEvent",
                    "{\"type\":\"keyUp\",\"key\":\"Escape\",\"code\":\"Escape\",\"windowsVirtualKeyCode\":27}",
                ) catch null;
                if (res := ku) alloc.free(res) else ok = false;
            }
            if (ok) {
                const ck = client.evaluate("document.cookie = 'ks_after_key=1; Path=/'") catch null;
                if (res := ck) alloc.free(res) else ok = false;
            }
            if (ok) {
                const tg = client.sendRoot("Target.getTargets", "{}") catch null;
                if (res := tg) {
                    defer alloc.free(res);
                    if (std.mem.indexOf(u8, res, start_url) == null) ok = false;
                } else {
                    ok = false;
                }
            }
            if (ok) {
                const href_res = client.evaluate("location.href") catch null;
                if (res := href_res) {
                    defer alloc.free(res);
                    if (u := extractJsonString(res, "value")) {
                        if (!std.mem.eql(u8, u, start_url)) ok = false;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
            if (ok) {
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "Page.frameNavigated") != null) {
                        ok = false;
                    }
                }
            }
            if (ok) {
                const cookies_res = client.send("Network.getAllCookies", "{}") catch null;
                if (res := cookies_res) {
                    defer alloc.free(res);
                    if (std.mem.indexOf(u8, res, "ks_after_key") != null) ok = false;
                } else {
                    ok = false;
                }
            }

            client.setCaptureEvents(false);
            client.clearEvents();
        }
        checkCase("e2e_input_reply_origin", *passed, *failed, "key-event-reply-cannot-move-origin", ok);
    }

    std.debug.print("[e2e_input_reply_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
