// test/unit/actor/test_protocol.cp
// Unit tests for CapSurf Native Beam Actor Mailbox Protocol & FrozenLayoutSnapshot

import {
    LayoutPolicy,
    DumpFormat,
    WaitUntil,
    ResourcePolicy,
    OutputFence,
    FrozenBox,
    FrozenLayoutSnapshot,
    PageCommand,
    PageReply,
    PageEvent,
    NavigatePayload,
    DumpPayload,
    ClickNodePayload,
    TextReply,
    parseDumpFormat,
    parseWaitUntil,
} from "../../../src/actor/protocol.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;

    // 1. Parse dump & wait CLI tokens
    if (parseDumpFormat("semantic_tree_text") != DumpFormat.semantic_tree_text) return error.BadDumpFormat;
    if (parseDumpFormat("markdown") != DumpFormat.markdown) return error.BadDumpFormat;
    if (parseDumpFormat("screenshot_full") != DumpFormat.screenshot_full) return error.BadDumpFormat;
    if (parseWaitUntil("networkidle") != WaitUntil.network_idle) return error.BadWaitUntil;
    if (parseWaitUntil("done") != WaitUntil.done) return error.BadWaitUntil;

    // 2. ResourcePolicy defaults vs allResources
    const s_only = ResourcePolicy.structureOnly();
    if (s_only.allowsVisualMedia()) return error.StructurePolicyShouldSkipMedia;
    const all_res = ResourcePolicy.allResources();
    if (!all_res.allowsVisualMedia()) return error.AllPolicyShouldAllowMedia;

    // 3. OutputFence ordering
    const f1 = OutputFence{ document_gen: 1, style_gen: 2, layout_gen: 0 };
    const f2 = OutputFence{ document_gen: 1, style_gen: 2, layout_gen: 1 };
    if (!f2.isNewerThan(f1)) return error.FenceOrderingFailed;
    if (f1.equals(f2)) return error.FenceEqualityFailed;

    // 4. FrozenLayoutSnapshot hit-test & z-index precedence
    let snap = FrozenLayoutSnapshot.init(f2, 1280.0, 720.0);
    defer snap.deinit(allocator);
    snap.pushBox(allocator, FrozenBox{ node_id: 10, x: 0.0, y: 0.0, width: 400.0, height: 300.0, visible: true, z_index: 0 })?;
    snap.pushBox(allocator, FrozenBox{ node_id: 20, x: 50.0, y: 50.0, width: 100.0, height: 40.0, visible: true, z_index: 5 })?;
    snap.pushBox(allocator, FrozenBox{ node_id: 30, x: 50.0, y: 50.0, width: 100.0, height: 40.0, visible: false, z_index: 99 })?;

    if (snap.hitTest(75.0, 65.0) != 20) return error.HitTestWrongNode;
    if (snap.hitTest(10.0, 10.0) != 10) return error.HitTestBgFailed;
    if (snap.hitTest(900.0, 900.0) != 0) return error.HitTestMissFailed;
    if (b := snap.findBox(20)) {
        if (b.width != 100.0) return error.FindBoxWrongWidth;
    } else {
        return error.FindBoxMissing;
    }

    // 5. Typed PageCommand / PageReply dispatch smoke check
    const cmd: PageCommand = PageCommand{ dump: DumpPayload{ format: DumpFormat.semantic_tree_text, with_frames: true } };
    let handled = false;
    switch (cmd) {
        .dump => |d| {
            if (d.format == DumpFormat.semantic_tree_text && d.with_frames) {
                handled = true;
            }
        },
        else => {},
    }
    if (!handled) return error.CommandDispatchFailed;

    const rep: PageReply = PageReply{ text: TextReply{ fence: f2, content: "- RootWebArea" } };
    switch (rep) {
        .text => |t| {
            if (!std.mem.eql(u8, t.content, "- RootWebArea")) return error.ReplyMismatch;
        },
        else => return error.UnexpectedReply,
    }

    std.debug.print("[PASS] test_protocol: Beam Actor protocol & FrozenLayoutSnapshot verified.\n", .{});
}
