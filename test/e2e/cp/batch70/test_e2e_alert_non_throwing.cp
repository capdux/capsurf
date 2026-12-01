import { CdpClient, appendJsonEscaped, checkCase, shouldRunCase } from "./batch70_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_alert_non_throwing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "alert does not throw";
    if (shouldRunCase(case_filter, case_name)) {
        const html =
            "<script>" ++
            "  (function () {" ++
            "    var out = { type: typeof window.alert, threw: null, returned: null };" ++
            "    try {" ++
            "      out.returned = String(alert(\"kitesurf alert probe\"));" ++
            "    } catch (e) {" ++
            "      out.threw = String((e && e.message) || e);" ++
            "    }" ++
            "    globalThis.__alertReport = JSON.stringify(out);" ++
            "  })();" ++
            "</script>";

        const pe = client.send("Page.enable", "{}") catch "";
        if (pe.len > 0) alloc.free(pe);

        let params_buf: std.ArrayList(u8) = .empty;
        defer params_buf.deinit(alloc);
        let set_ok = false;
        let prep_ok = true;
        params_buf.appendSlice(alloc, "{\"frameId\":\"") catch { prep_ok = false; };
        if (prep_ok) appendJsonEscaped(alloc, *params_buf, client.targetId()) catch { prep_ok = false; };
        if (prep_ok) params_buf.appendSlice(alloc, "\",\"html\":\"") catch { prep_ok = false; };
        if (prep_ok) appendJsonEscaped(alloc, *params_buf, html) catch { prep_ok = false; };
        if (prep_ok) params_buf.appendSlice(alloc, "\"}") catch { prep_ok = false; };

        if (prep_ok) {
            if (msg_id := client.sendAsync(client.sessionId(), "Page.setDocumentContent", params_buf.items) catch null) {
                let tries: usize = 0;
                while (tries < 256) : (tries += 1) {
                    const frame = client.tr.recvTextFrame() orelse break;
                    defer alloc.free(frame);
                    if (std.mem.indexOf(u8, frame, "\"Page.javascriptDialogOpening\"") != null) {
                        * = client.sendAsync(client.sessionId(), "Page.handleJavaScriptDialog", "{\"accept\":true}") catch {};
                        continue;
                    }
                    let id_pat_buf: [32]u8 = undefined;
                    const id_pat = std.fmt.bufPrint(&id_pat_buf, "\"id\":{d}", .{msg_id}) catch "";
                    if (id_pat.len > 0 && std.mem.indexOf(u8, frame, id_pat) != null) {
                        set_ok = std.mem.indexOf(u8, frame, "\"error\"") == null;
                        break;
                    }
                }
            }
        }

        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__alertReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return r.type === 'function' && r.threw === null && r.returned === 'undefined';" ++
            "})()",
        );
        checkCase("e2e_alert_non_throwing", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_alert_non_throwing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
