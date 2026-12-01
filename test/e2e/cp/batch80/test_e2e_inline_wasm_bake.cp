import { CdpClient, checkCase, shouldRunCase } from "./batch80_helpers";

const FIXTURE_URL: []const u8 = "http://127.0.0.1:8787/__fixtures/inline-wasm.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_wasm_bake] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case1 = "inline base64 wasm is discovered and baked";
    if (shouldRunCase(case_filter, case1)) {
        let ok = client.enableRuntime() &&
            client.gotoDomContentLoaded(FIXTURE_URL, 30000);
        if (ok) {
            ok = client.waitForTrue("document.title.startsWith('INLINEWASM:')", 20000);
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('INLINEWASM:')) return false;" ++
                "  const out = JSON.parse(document.title.slice('INLINEWASM:'.length));" ++
                "  return out.instantiate === 42 && out.hasModule === true && out.compile === 5;" ++
                "})()",
            ) && !client.saw_wasm_disallowed_error;
        }
        checkCase("e2e_inline_wasm_bake", *passed, *failed, case1, ok);
    }

    const case2 = "synchronous wasm construction matches complete bytes, not fingerprints";
    if (shouldRunCase(case_filter, case2)) {
        let ok = client.gotoDomContentLoaded(FIXTURE_URL, 30000);
        if (ok) {
            ok = client.waitForTrue("document.title.startsWith('INLINEWASM:')", 20000);
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('INLINEWASM:')) return false;" ++
                "  const out = JSON.parse(document.title.slice('INLINEWASM:'.length));" ++
                "  return out.syncA === 1 && out.syncB === 2 && out.tiny === 42 &&" ++
                "    out.view === 42 && /^threw: /.test(String(out.syncC));" ++
                "})()",
            );
        }
        checkCase("e2e_inline_wasm_bake", *passed, *failed, case2, ok);
    }

    std.debug.print("[e2e_inline_wasm_bake] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
