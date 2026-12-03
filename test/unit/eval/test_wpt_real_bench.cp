// test/unit/eval/test_wpt_real_bench.cp
// Live in-process benchmark executing real WPT files from test/wpt/.wpt/dom/nodes/
// with zero subprocess / zero WebSocket overhead via WptNativeRunner.

import { WptNativeRunner } from "../../../src/eval/wpt_native_runner.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;
    const runner = WptNativeRunner{};
    const wpt_root = "/data/dev/capsurf/test/wpt/.wpt";

    const files: [10][]const u8 = [
        "dom/nodes/Attr-prefix.html",
        "dom/nodes/CharacterData-appendChild.html",
        "dom/nodes/CharacterData-appendData.html",
        "dom/nodes/CharacterData-data.html",
        "dom/nodes/CharacterData-deleteData.html",
        "dom/nodes/CharacterData-insertData.html",
        "dom/nodes/CharacterData-remove.html",
        "dom/nodes/CharacterData-replaceData.html",
        "dom/nodes/CharacterData-substringData.html",
        "dom/nodes/CharacterData-surrogates.html",
    ];

    const summary = runner.runWptFileBatch(allocator, wpt_root, files[0..])?;
    std.debug.print(
        "[WPT Native Bench] files={d}/{d} passed, subtests={d}/{d} passed, elapsed={d}ms\n",
        .{ summary.files_passed, summary.files_total, summary.subtests_passed, summary.subtests_total, summary.elapsed_ms },
    );

    if (summary.files_total != 10) return error.UnexpectedFileCount;
    if (summary.subtests_total == 0) return error.NoSubtestsExecuted;
}
