import { CdpClient, checkCase, shouldRunCase } from "./batch6_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dom_parser_dataset] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: dataset reads data-* off a DOMParser result
    if (shouldRunCase(case_filter, "dom-parser-dataset-read")) {
        let ok1 = false;
        if (client.navigate("data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3C%2Fbody%3E%3C%2Fhtml%3E")) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const parsed = new DOMParser().parseFromString(" ++
                "    '<div data-post-count=\"7\" data-next-cursor=\"abc\"></div>'," ++
                "    'text/html'" ++
                "  );" ++
                "  const root = parsed.querySelector('[data-post-count]');" ++
                "  return root !== null" ++
                "    && root.dataset.postCount === '7'" ++
                "    && root.dataset.nextCursor === 'abc'" ++
                "    && root.dataset.notThere === undefined" ++
                "    && ('postCount' in root.dataset) === true;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_dom_parser_dataset",
            *passed,
            *failed,
            "dom-parser-dataset-read",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_dom_parser_dataset] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
