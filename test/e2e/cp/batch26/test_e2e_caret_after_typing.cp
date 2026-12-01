import { CdpClient, checkCase, shouldRunCase } from "./batch26_helpers";

fn setCaret(client: *CdpClient, at: i32): bool {
    let buf: [160]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &buf,
        "(() => {{ document.querySelector('#c').setSelectionRange({d}, {d}); return true; }})()",
        .{ at, at },
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_caret_after_typing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "typing leaves the painted caret at the end of the value")) {
        let ok = client.setViewport(400, 120);
        if (ok) {
            ok = client.setContent(
                "<style>body { margin: 0 } #c { font: 16px monospace; width: 300px }</style>" ++
                "<input id=\"c\" type=\"text\" />",
            );
        }
        if (ok) {
            ok = client.evalTrue("(() => { document.querySelector('#c').focus(); return true; })()");
        }
        if (ok) {
            const chars: [4][]const u8 = .{ "a", "b", "c", "d" };
            for (ch of chars) {
                if (!client.dispatchKey("keyDown", ch, ch)) {
                    ok = false;
                    break;
                }
                if (!client.dispatchKey("keyUp", ch, "")) {
                    ok = false;
                    break;
                }
            }
        }

        let typed_b64: ([]u8)? = null;
        defer if (b := typed_b64) alloc.free(b);
        if (ok) {
            typed_b64 = client.captureScreenshotBase64(alloc);
            ok = typed_b64 != null;
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const i = document.querySelector('#c');" ++
                "  return i.value === 'abcd' && i.selectionStart === 4 && i.selectionEnd === 4;" ++
                "})()",
            );
        }
        if (ok) {
            ok = setCaret(*client, 4);
            if (ok) {
                if (f4 := client.captureScreenshotBase64(alloc)) {
                    defer alloc.free(f4);
                    if (tb := typed_b64) {
                        ok = std.mem.eql(u8, f4, tb);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
        if (ok) {
            ok = setCaret(*client, 3);
            if (ok) {
                if (f3 := client.captureScreenshotBase64(alloc)) {
                    defer alloc.free(f3);
                    if (tb := typed_b64) {
                        ok = !std.mem.eql(u8, f3, tb);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
        if (ok) {
            ok = client.evalTrue("(() => { document.querySelector('#c').value = 'abcdef'; return true; })()");
        }

        let written_b64: ([]u8)? = null;
        defer if (b := written_b64) alloc.free(b);
        if (ok) {
            written_b64 = client.captureScreenshotBase64(alloc);
            ok = written_b64 != null;
        }
        if (ok) {
            ok = setCaret(*client, 6);
            if (ok) {
                if (f6 := client.captureScreenshotBase64(alloc)) {
                    defer alloc.free(f6);
                    if (wb := written_b64) {
                        ok = std.mem.eql(u8, f6, wb);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
        if (ok) {
            ok = setCaret(*client, 5);
            if (ok) {
                if (f5 := client.captureScreenshotBase64(alloc)) {
                    defer alloc.free(f5);
                    if (wb := written_b64) {
                        ok = !std.mem.eql(u8, f5, wb);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }

        checkCase(
            "e2e_caret_after_typing",
            *passed,
            *failed,
            "typing leaves the painted caret at the end of the value",
            ok,
        );
    }

    std.debug.print("[e2e_caret_after_typing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
