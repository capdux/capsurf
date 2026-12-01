import { CdpClient, checkCase, shouldRunCase } from "./batch18_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_options_collection_interface] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "select-options-is-an-htmloptionscollection")) {
        const set_ok = client.setContent(
            "<select id=\"s\"><option>a</option><option selected>b</option></select>" ++
            "<script>" ++
            "  (function () {" ++
            "    var s = document.getElementById('s');" ++
            "    var options = s.options;" ++
            "    var proto = HTMLOptionsCollection.prototype;" ++
            "    var before = options.selectedIndex;" ++
            "    options.selectedIndex = 0;" ++
            "    Object.getOwnPropertyDescriptor(proto, 'length').set.call(options, 3);" ++
            "    globalThis.__optionsReport = {" ++
            "      iface: [options instanceof HTMLOptionsCollection," ++
            "        Object.getPrototypeOf(proto) === HTMLCollection.prototype," ++
            "        Object.prototype.toString.call(options), typeof proto.add, proto.add.length]," ++
            "      selectedIndex: [before, s.selectedIndex, options.selectedIndex]," ++
            "      length: [s.length, options.length]" ++
            "    };" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__optionsReport;" ++
            "  if (!r) return false;" ++
            "  return r.iface[0] === true" ++
            "    && r.iface[1] === true" ++
            "    && r.iface[2] === '[object HTMLOptionsCollection]'" ++
            "    && r.iface[3] === 'function'" ++
            "    && r.iface[4] === 1" ++
            "    && r.selectedIndex[0] === 1" ++
            "    && r.selectedIndex[1] === 0" ++
            "    && r.selectedIndex[2] === 0" ++
            "    && r.length[0] === 3" ++
            "    && r.length[1] === 3;" ++
            "})()",
        );
        checkCase(
            "e2e_options_collection_interface",
            *passed,
            *failed,
            "select-options-is-an-htmloptionscollection",
            ok,
        );
    }

    std.debug.print("[e2e_options_collection_interface] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
