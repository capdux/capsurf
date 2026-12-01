import { CdpClient, appendUrlEncoded, checkCase, extractJsonInt, shouldRunCase } from "./batch66_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tty_wheel_grid] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "tty-wheel-input-scrolls-by-whole-cells")) {
        const html =
            "<!doctype html><html><body style=\"margin:0;width:2000px;height:3000px\">" ++
            "  <div id=\"scroller\" style=\"width:200px;height:200px;overflow:scroll\">" ++
            "    <div style=\"width:600px;height:600px\"></div>" ++
            "  </div>" ++
            "</body></html>";

        let url_buf: std.ArrayList(u8) = .empty;
        defer url_buf.deinit(alloc);
        let ok = true;
        url_buf.appendSlice(alloc, "data:text/html,") catch { ok = false; };
        if (ok) {
            appendUrlEncoded(alloc, *url_buf, html) catch { ok = false; };
        }
        if (ok) {
            url_buf.appendSlice(alloc, "?ks_tty_css=1&ks_tty_cell=8x17") catch { ok = false; };
        }
        if (ok) {
            ok = client.gotoLoad(url_buf.items, 15000);
        }

        let left: i32 = 0;
        let top: i32 = 0;
        if (ok) {
            const rect_res = client.evaluate(
                "(() => { const v = document.getElementById('scroller').getBoundingClientRect(); return { left: Math.round(v.left), top: Math.round(v.top) }; })()",
            ) catch "";
            if (rect_res.len > 0) {
                defer alloc.free(rect_res);
                if (lv := extractJsonInt(rect_res, "left")) {
                    left = @as(i32, @intCast(lv));
                } else {
                    ok = false;
                }
                if (tv := extractJsonInt(rect_res, "top")) {
                    top = @as(i32, @intCast(tv));
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => { const s = document.getElementById('scroller'); s.scrollLeft = 3; s.scrollTop = 5; return true; })()",
            );
        }
        if (ok) {
            ok = client.mouseMove(left + 50, top + 50);
        }
        if (ok) {
            ok = client.mouseWheel(left + 50, top + 50, 16, 34);
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { const s = document.getElementById('scroller'); return (s.scrollLeft - 3) === 16 && (s.scrollTop - 5) === 34; })()",
            );
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const s = document.getElementById('scroller');" ++
                "  s.scrollTop = s.scrollHeight;" ++
                "  s.scrollTop -= 10;" ++
                "  window.scrollTo(0, 0);" ++
                "  globalThis.__nearEnd = s.scrollTop;" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.mouseWheel(left + 50, top + 50, 0, 17);
        }
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('scroller').scrollTop === globalThis.__nearEnd && window.scrollY === 17",
            );
        }

        if (ok) {
            ok = client.mouseMove(left + 500, top + 500);
        }
        if (ok) {
            ok = client.mouseWheel(left + 500, top + 500, 16, 0);
        }
        if (ok) {
            ok = client.evalTrue("window.scrollX === 16");
        }

        checkCase(
            "e2e_tty_wheel_grid",
            *passed,
            *failed,
            "tty-wheel-input-scrolls-by-whole-cells",
            ok,
        );
    }

    std.debug.print("[e2e_tty_wheel_grid] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
