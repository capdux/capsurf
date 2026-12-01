import { CdpClient, checkCase, shouldRunCase } from "./batch10_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_collection_named_shadowing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: collection named properties don't shadow subclass members
    if (shouldRunCase(case_filter, "collection-named-properties-no-shadow")) {
        const set_ok = client.setContent(
            "<select id=\"s\"><option id=\"add\">a</option><option id=\"selectedIndex\" selected>b</option>" ++
            "<option id=\"plain\">c</option></select>" ++
            "<script>" ++
            "  (function () {" ++
            "    var options = document.getElementById('s').options;" ++
            "    globalThis.__shadowReport = JSON.stringify({" ++
            "      members: [typeof options.add, typeof options.remove, options.selectedIndex]," ++
            "      named: [options.plain === document.getElementById('plain')," ++
            "        options.namedItem('add') === document.getElementById('add')]," ++
            "      reflection: [Object.getOwnPropertyDescriptor(options, 'add')," ++
            "        Object.getOwnPropertyNames(options).filter(function (k) { return isNaN(k); })," ++
            "        Object.getOwnPropertyDescriptor(options, 'plain').value === document.getElementById('plain')," ++
            "        delete options.add, typeof options.add, delete options.plain]," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__shadowReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r.members) === '[\"function\",\"function\",1]'" ++
            "    && JSON.stringify(r.named) === '[true,true]'" ++
            "    && JSON.stringify(r.reflection) === '[null,[\"plain\"],true,true,\"function\",false]';" ++
            "})()",
        );
        checkCase(
            "e2e_collection_named_shadowing",
            *passed,
            *failed,
            "collection-named-properties-no-shadow",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_collection_named_shadowing] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
