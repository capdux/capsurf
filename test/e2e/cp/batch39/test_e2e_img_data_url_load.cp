import { CdpClient, checkCase, shouldRunCase } from "./batch39_helpers";

const PNG_2X2: []const u8 =
    "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAFElEQVR4nGP4z8DwnwEKGBgYGABQfgP9Qd1EnQAAAABJRU5ErkJggg==";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_img_data_url_load] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "a data: src fires load on a detached image, and error when undecodable";
    if (shouldRunCase(case_filter, case_name)) {
        const set_ok = client.setContent("<body></body>");
        const ok = set_ok && client.evalTrue(
            "new Promise((resolve) => {" ++
            "  const out = {};" ++
            "  const settle = (key, img, type) => {" ++
            "    out[key] = type + ':' + img.naturalWidth + ':' + img.complete;" ++
            "    if (Object.keys(out).length === 2) {" ++
            "      resolve(out.ok === 'load:2:true' && out.bad === 'error:0:true');" ++
            "    }" ++
            "  };" ++
            "  const ok = new Image();" ++
            "  ok.onload = () => settle('ok', ok, 'load');" ++
            "  ok.onerror = () => settle('ok', ok, 'error');" ++
            "  ok.src = 'data:image/png;base64," ++ PNG_2X2 ++ "';" ++
            "  const bad = new Image();" ++
            "  bad.onload = () => settle('bad', bad, 'load');" ++
            "  bad.onerror = () => settle('bad', bad, 'error');" ++
            "  bad.src = 'data:image/png;base64,bm90IGFuIGltYWdl';" ++
            "  setTimeout(() => resolve(false), 5000);" ++
            "})",
        );
        checkCase("e2e_img_data_url_load", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_img_data_url_load] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
