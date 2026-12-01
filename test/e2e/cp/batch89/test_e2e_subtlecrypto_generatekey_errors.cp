import { CdpClient, checkCase, shouldRunCase } from "./batch89_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_subtlecrypto_generatekey_errors] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "generateKey-error-shapes-match-the-WebCrypto-spec")) {
        const html =
            "<script>\n" ++
            "  const errName = (p) => p.then(\n" ++
            "    () => \"no-throw\",\n" ++
            "    (e) => e.name,\n" ++
            "  );\n" ++
            "  Promise.all([\n" ++
            "    errName(crypto.subtle.generateKey({}, true, [\"sign\"])),\n" ++
            "    errName(crypto.subtle.generateKey(\"AES-CMAC\", true, [\"sign\"])),\n" ++
            "    errName(crypto.subtle.generateKey({ name: \"HMAC\", hash: \"MD5\" }, true, [\"sign\"])),\n" ++
            "    errName(crypto.subtle.generateKey({ name: \"RSA-PSS\", hash: \"SHA\", modulusLength: 2048, publicExponent: new Uint8Array([1, 0, 1]) }, true, [\"sign\"])),\n" ++
            "    crypto.subtle.generateKey({ name: \"AES-GCM\", length: 256 }, true, [\"encrypt\", \"decrypt\"])\n" ++
            "      .then((k) => k.constructor.name + \":\" + k.algorithm.name),\n" ++
            "  ]).then((r) => { document.title = JSON.stringify(r); });\n" ++
            "</script>";

        const set_ok = client.setContent(html);
        const ready = set_ok && client.waitForEvalTrue("document.title.length > 0", 15000);
        const ok = ready && client.evalTrue(
            "(() => {" ++
            "  try {" ++
            "    const r = JSON.parse(String(document.title));" ++
            "    return Array.isArray(r) && r.length === 5" ++
            "      && r[0] === 'TypeError'" ++
            "      && r[1] === 'NotSupportedError'" ++
            "      && r[2] === 'NotSupportedError'" ++
            "      && r[3] === 'NotSupportedError'" ++
            "      && r[4] === 'CryptoKey:AES-GCM';" ++
            "  } catch { return false; }" ++
            "})()",
        );

        checkCase(
            "e2e_subtlecrypto_generatekey_errors",
            *passed,
            *failed,
            "generateKey-error-shapes-match-the-WebCrypto-spec",
            ok,
        );
    }

    std.debug.print("[e2e_subtlecrypto_generatekey_errors] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
