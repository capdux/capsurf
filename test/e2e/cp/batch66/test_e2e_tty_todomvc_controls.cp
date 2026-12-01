import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch66_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tty_todomvc_controls] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "tty-keeps-todomvc-toggle-all-out-of-new-todo-value")) {
        const html =
            "<!doctype html><style>" ++
            "  .todoapp { position: relative }" ++
            "  .new-todo { box-sizing: border-box; padding: 16px 16px 16px 60px; width: 100% }" ++
            "  .main { position: relative }" ++
            "  .toggle-all { bottom: 100%; position: absolute; right: 100%; width: 1px }" ++
            "  .toggle-all + label { font-size: 0 }" ++
            "  .toggle-all + label::before { content: \"\xE2\x9D\xAF\"; font-size: 22px }" ++
            "</style><section class=\"todoapp\">" ++
            "  <header><input class=\"new-todo\" value=\"bread\"></header>" ++
            "  <main class=\"main\">" ++
            "    <input id=\"toggle-all\" class=\"toggle-all\" type=\"checkbox\">" ++
            "    <label for=\"toggle-all\">Toggle All Input</label>" ++
            "  </main>" ++
            "</section>";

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
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const input = document.querySelector('.new-todo');" ++
                "  const label = document.querySelector('label');" ++
                "  if (!input || !label) return false;" ++
                "  const paddingLeft = getComputedStyle(input).paddingLeft;" ++
                "  const labelFontSize = getComputedStyle(label).fontSize;" ++
                "  const labelIcon = getComputedStyle(label, '::before').content;" ++
                "  return Math.abs(Number.parseFloat(paddingLeft) - 24) < 0.05" ++
                "    && labelFontSize === '0px'" ++
                "    && labelIcon === 'none';" ++
                "})()",
            );
        }

        checkCase(
            "e2e_tty_todomvc_controls",
            *passed,
            *failed,
            "tty-keeps-todomvc-toggle-all-out-of-new-todo-value",
            ok,
        );
    }

    std.debug.print("[e2e_tty_todomvc_controls] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
