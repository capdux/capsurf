import { CdpClient, checkCase, shouldRunCase } from "./batch60_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_text] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "script.text reads and writes the script's text, and a script built with it runs";
    if (shouldRunCase(case_filter, c1)) {
        const set_ok = client.setContent(
            "<script id=\"s\">var a = 1;</script>" ++
            "<script>" ++
            "  var built = document.createElement(\"script\");" ++
            "  built.text = \"window.ranFromText = true;\";" ++
            "  document.head.appendChild(built);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = document.getElementById('s');" ++
            "  if (!(s instanceof HTMLScriptElement)) return false;" ++
            "  const initial = s.text;" ++
            "  s.text = 'var b = 2;';" ++
            "  const written = s.textContent;" ++
            "  Reflect.set(s, 'text', null);" ++
            "  const nulled = s.text;" ++
            "  return initial === 'var a = 1;'" ++
            "    && written === 'var b = 2;'" ++
            "    && nulled === 'null'" ++
            "    && Reflect.get(window, 'ranFromText') === true;" ++
            "})()",
        );
        checkCase("e2e_script_text", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_script_text] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
