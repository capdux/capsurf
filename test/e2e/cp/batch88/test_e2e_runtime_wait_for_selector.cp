import { CdpFrameScanner } from "cap:cdp";
import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch88_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_runtime_wait_for_selector] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "waitForSelector resolves for existing and later elements")) {
        let ok = false;
        if (client.setContent("<p id=early>early</p>")) {
            const early_ok = client.evalTrue("Boolean(document.querySelector('#early'))");
            if (early_ok) {
                const late_id = client.evaluateAsync(
                    "new Promise((resolve) => {" ++
                    "  const existing = document.querySelector('#late');" ++
                    "  if (existing) { resolve(existing); return; }" ++
                    "  const obs = new MutationObserver(() => {" ++
                    "    const el = document.querySelector('#late');" ++
                    "    if (el) { obs.disconnect(); resolve(el); }" ++
                    "  });" ++
                    "  obs.observe(document.documentElement, { childList: true, subtree: true });" ++
                    "})",
                    false,
                    true,
                ) catch 0;

                const mut_id = client.evaluateAsync(
                    "(() => {" ++
                    "  const element = document.createElement('p');" ++
                    "  element.id = 'late';" ++
                    "  element.textContent = 'late';" ++
                    "  document.body.appendChild(element);" ++
                    "  return true;" ++
                    "})()",
                    true,
                    false,
                ) catch 0;

                if (late_id > 0 && mut_id > 0) {
                    let got_late = false;
                    let got_mut = false;
                    let tries: usize = 0;
                    while (tries < 512 && (!got_late || !got_mut)) : (tries += 1) {
                        const frame = client.tr.recvTextFrame() orelse break;
                        defer alloc.free(frame);
                        if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                            if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                                if (rid == late_id) {
                                    const oid = extractJsonString(frame, "objectId") ?? "";
                                    got_late = oid.len > 0 && std.mem.indexOf(u8, frame, "\"exceptionDetails\"") == null;
                                } else if (rid == mut_id) {
                                    got_mut = std.mem.indexOf(u8, frame, "\"value\":true") != null;
                                }
                            }
                        }
                    }
                    ok = got_late && got_mut;
                }
            }
        }
        checkCase(
            "e2e_runtime_wait_for_selector",
            *passed,
            *failed,
            "waitForSelector resolves for existing and later elements",
            ok,
        );
    }

    std.debug.print("[e2e_runtime_wait_for_selector] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
