import { CdpClient, checkCase, shouldRunCase } from "./batch74_helpers";

const HTML: []const u8 =
    "<script>" ++
    "  (async function () {" ++
    "    var out = { threw: null, extractable: null, type: null };" ++
    "    try {" ++
    "      var key = await crypto.subtle.generateKey(" ++
    "        { name: \"AES-GCM\", length: 256 }," ++
    "        true," ++
    "        new Set([\"encrypt\"])" ++
    "      );" ++
    "      out.extractable = key.extractable;" ++
    "      out.type = key.type;" ++
    "    } catch (e) {" ++
    "      out.threw = String((e && e.message) || e);" ++
    "    }" ++
    "    globalThis.__keyUsagesReport = JSON.stringify(out);" ++
    "  })();" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_crypto_key_usages_array] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "generateKey accepts a Set of key usages")) {
        const set_ok = client.setContent(HTML);
        const ready_ok = set_ok && client.waitForEvalTrue("globalThis.__keyUsagesReport !== undefined", 30000);
        const ok = ready_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__keyUsagesReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return r.threw === null && r.extractable === true && r.type === 'secret';" ++
            "})()",
        );
        checkCase(
            "e2e_crypto_key_usages_array",
            *passed,
            *failed,
            "generateKey accepts a Set of key usages",
            ok,
        );
    }

    std.debug.print("[e2e_crypto_key_usages_array] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
