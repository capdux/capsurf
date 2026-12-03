// test/unit/eval/test_wpt_concurrent_bench.cp
// Multi-threaded in-process WPT benchmark: executes 40 real .wpt/dom/nodes/ files
// concurrently across 8 OS threads with zero subprocess / zero WebSocket overhead.

import { WptNativeRunner } from "../../../src/eval/wpt_native_runner.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;
    const runner = WptNativeRunner{};
    const wpt_root = "/data/dev/capsurf/test/wpt/.wpt";

    const files: [40][]const u8 = [
        "dom/nodes/append-on-Document.html",
        "dom/nodes/attach-shadow-realm-after-adoption.html",
        "dom/nodes/attributes.html",
        "dom/nodes/attributes-namednodemap.html",
        "dom/nodes/Attr-prefix.html",
        "dom/nodes/case.html",
        "dom/nodes/CharacterData-appendChild.html",
        "dom/nodes/CharacterData-appendData.html",
        "dom/nodes/CharacterData-data.html",
        "dom/nodes/CharacterData-deleteData.html",
        "dom/nodes/CharacterData-insertData.html",
        "dom/nodes/CharacterData-remove.html",
        "dom/nodes/CharacterData-replaceData.html",
        "dom/nodes/CharacterData-substringData.html",
        "dom/nodes/CharacterData-surrogates.html",
        "dom/nodes/ChildNode-after.html",
        "dom/nodes/ChildNode-before.html",
        "dom/nodes/ChildNode-replaceWith.html",
        "dom/nodes/Comment-constructor.html",
        "dom/nodes/create-element-realm-after-adoption.html",
        "dom/nodes/Document-adoptNode.html",
        "dom/nodes/Document-characterSet-normalization-1.html",
        "dom/nodes/Document-characterSet-normalization-2.html",
        "dom/nodes/Document-constructor.html",
        "dom/nodes/Document-createAttribute.html",
        "dom/nodes/Document-createCDATASection.html",
        "dom/nodes/Document-createComment.html",
        "dom/nodes/Document-createElement.html",
        "dom/nodes/Document-createElement-namespace.html",
        "dom/nodes/Document-createElementNS.html",
        "dom/nodes/Document-createEvent.https.html",
        "dom/nodes/Document-createProcessingInstruction.html",
        "dom/nodes/Document-createTextNode.html",
        "dom/nodes/Document-createTreeWalker.html",
        "dom/nodes/Document-doctype.html",
        "dom/nodes/DocumentFragment-constructor.html",
        "dom/nodes/DocumentFragment-getElementById.html",
        "dom/nodes/DocumentFragment-querySelectorAll-after-modification.html",
        "dom/nodes/Document-getElementById.html",
        "dom/nodes/Document-getElementsByClassName.html",
    ];

    const summary = runner.runWptFileBatchConcurrent(allocator, wpt_root, files[0..], 8)?;
    std.debug.print(
        "[WPT Concurrent 8-Thread Bench] files={d}/{d} passed, subtests={d}/{d} passed, elapsed={d}ms\n",
        .{ summary.files_passed, summary.files_total, summary.subtests_passed, summary.subtests_total, summary.elapsed_ms },
    );

    if (summary.files_total != 40) return error.UnexpectedFileCount;
    if (summary.subtests_total == 0) return error.NoSubtestsExecuted;
}
