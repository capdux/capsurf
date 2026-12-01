import { CdpClient, checkCase, shouldRunCase } from "./batch28_helpers";

const HTML =
    "<script>" ++
    "  (function () {" ++
    "    var dt = new DataTransfer();" ++
    "    var file = new File(['x'], 'a.txt', { type: 'text/plain' });" ++
    "    dt.items.add('text', 'text/plain');" ++
    "    dt.items.add(file);" ++
    "    dt.items.add(file, 'text/x-file');" ++
    "    var thrown = [];" ++
    "    ['text', {}, null, 1].forEach(function (value) {" ++
    "      try { dt.items.add(value); thrown.push('none'); } catch (e) { thrown.push(e.name); }" ++
    "    });" ++
    "    globalThis.__addReport = JSON.stringify({" ++
    "      thrown: thrown," ++
    "      length: dt.items.length," ++
    "      items: Array.from(dt.items, function (item) { return [item.kind, item.type]; })," ++
    "      files: Array.from(dt.files, function (file) { return file instanceof File && file.name; })," ++
    "    });" ++
    "  })();" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_data_transfer_items_add] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "DataTransferItemList.add-overload-selection")) {
        const set_ok = client.setContent(HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__addReport || 'null');" ++
            "  if (!r) return false;" ++
            "  const exp = {" ++
            "    thrown: ['TypeError', 'TypeError', 'TypeError', 'TypeError']," ++
            "    length: 3," ++
            "    items: [['string', 'text/plain'], ['file', 'text/plain'], ['string', 'text/x-file']]," ++
            "    files: ['a.txt']" ++
            "  };" ++
            "  return JSON.stringify(r) === JSON.stringify(exp);" ++
            "})()",
        );
        checkCase(
            "e2e_data_transfer_items_add",
            *passed,
            *failed,
            "DataTransferItemList.add-overload-selection",
            ok,
        );
    }

    std.debug.print("[e2e_data_transfer_items_add] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
