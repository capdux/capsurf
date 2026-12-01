import { CdpClient, checkCase, shouldRunCase } from "./batch8_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_form_data_blob_entries] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: FormData stores Blob values as File entries
    if (shouldRunCase(case_filter, "formdata-stores-blob-values-as-file-entries")) {
        let ok1 = false;
        const html =
            "<script>" ++
            "(function () {" ++
            "  var blob = new Blob(['abc'], { type: 'text/plain' });" ++
            "  var file = new File(['x'], 'orig.txt', { type: 'text/x', lastModified: 5 });" ++
            "  var fd = new FormData();" ++
            "  fd.append('blob', blob);" ++
            "  fd.append('named', blob, 'b.txt');" ++
            "  fd.append('file', file);" ++
            "  fd.append('renamed', file, 'renamed.txt');" ++
            "  fd.set('set', blob, 's.txt');" ++
            "  fd.append('text', 'plain');" ++
            "  function describe(v) {" ++
            "    return v instanceof File ? [v.name, v.type, v.size, v.lastModified === 5] : v;" ++
            "  }" ++
            "  var out = {};" ++
            "  fd.forEach(function (v, k) { out[k] = describe(v); });" ++
            "  out.sameFile = fd.get('file') === file;" ++
            "  globalThis.__fdReport = JSON.stringify(out);" ++
            "})();" ++
            "</script>";

        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  if (!globalThis.__fdReport) return false;" ++
                "  const d = JSON.parse(globalThis.__fdReport);" ++
                "  const eqArr = (a, b) => Array.isArray(a) && a.length === b.length && a.every((v, i) => v === b[i]);" ++
                "  return eqArr(d.blob, ['blob', 'text/plain', 3, false])" ++
                "    && eqArr(d.named, ['b.txt', 'text/plain', 3, false])" ++
                "    && eqArr(d.file, ['orig.txt', 'text/x', 1, true])" ++
                "    && eqArr(d.renamed, ['renamed.txt', 'text/x', 1, true])" ++
                "    && eqArr(d.set, ['s.txt', 'text/plain', 3, false])" ++
                "    && d.text === 'plain'" ++
                "    && d.sameFile === true;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_form_data_blob_entries",
            *passed,
            *failed,
            "formdata-stores-blob-values-as-file-entries",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_form_data_blob_entries] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
