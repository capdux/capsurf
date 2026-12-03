// test/unit/actor/test_page_actor.cp
// End-to-end native test of CapSurf PageActor:
// 1. Structure-first zero-layout semantic_tree_text & markdown dumps
// 2. Agent fill_node(backendNodeId) -> semantic tree reflection
// 3. On-demand FrozenLayoutSnapshot build & reuse without redundant layout passes

import { PageActor } from "../../../src/actor/page_actor.cp";
import {
    LayoutPolicy,
    DumpFormat,
    PageCommand,
    DumpPayload,
    FillNodePayload,
} from "../../../src/actor/protocol.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;
    let actor = PageActor.init(allocator, 800.0, 600.0)?;
    defer actor.deinit();

    const html =
        "<!DOCTYPE html><html><head><title>Agent Page</title></head><body>" ++
        "<h1>Welcome Agent</h1>" ++
        "<p>Read the <a href=\"https://example.com/docs\">Docs</a>.</p>" ++
        "<input id=\"email\" type=\"text\" aria-label=\"Email\" value=\"old@a.com\" />" ++
        "<button id=\"go\" style=\"display:block; width:140px; height:44px;\">Submit</button>" ++
        "</body></html>";

    // 1. Set content (must NOT trigger layout)
    const r1 = actor.handleCommand(allocator, PageCommand{ set_content: html });
    switch (r1) {
        .ok => |f| {
            if (f.document_gen != 1 || f.layout_gen != 0) return error.UnexpectedFenceAfterLoad;
        },
        else => return error.SetContentFailed,
    }

    // 2. Dump semantic_tree_text (still layout_gen == 0!)
    const r2 = actor.handleCommand(allocator, PageCommand{
        dump: DumpPayload{ format: DumpFormat.semantic_tree_text, with_frames: false },
    });
    switch (r2) {
        .text => |t| {
            defer allocator.free(t.content);
            if (t.fence.layout_gen != 0) return error.SemanticDumpTriggeredLayout;
            if (std.mem.indexOf(u8, t.content, "heading: Welcome Agent") == null) return error.MissingHeading;
            if (std.mem.indexOf(u8, t.content, "link: Docs") == null) return error.MissingLink;
            if (std.mem.indexOf(u8, t.content, "textbox: Email = old@a.com") == null) return error.MissingTextbox;
            if (std.mem.indexOf(u8, t.content, "button: Submit") == null) return error.MissingButton;
        },
        else => return error.SemanticDumpFailed,
    }

    // 3. Dump markdown (still layout_gen == 0!)
    const r3 = actor.handleCommand(allocator, PageCommand{
        dump: DumpPayload{ format: DumpFormat.markdown, with_frames: false },
    });
    switch (r3) {
        .text => |t| {
            defer allocator.free(t.content);
            if (t.fence.layout_gen != 0) return error.MarkdownDumpTriggeredLayout;
            if (std.mem.indexOf(u8, t.content, "# Welcome Agent") == null) return error.MissingMdHeading;
            if (std.mem.indexOf(u8, t.content, "[Docs](https://example.com/docs)") == null) return error.MissingMdLink;
        },
        else => return error.MarkdownDumpFailed,
    }

    // 4. Fill input by backendNodeId and verify semantic tree reflects new value
    const email_id = actor.doc.getElementById("email");
    if (email_id == 0) return error.EmailNodeNotFound;
    const r4 = actor.handleCommand(allocator, PageCommand{
        fill_node: FillNodePayload{ backend_node_id: email_id, value: "new@capsurf.dev" },
    });
    switch (r4) {
        .ok => {},
        else => return error.FillNodeFailed,
    }

    const r5 = actor.handleCommand(allocator, PageCommand{
        dump: DumpPayload{ format: DumpFormat.semantic_tree_text, with_frames: false },
    });
    switch (r5) {
        .text => |t| {
            defer allocator.free(t.content);
            if (std.mem.indexOf(u8, t.content, "textbox: Email = new@capsurf.dev") == null) return error.FillNotReflected;
        },
        else => return error.SemanticDumpAfterFillFailed,
    }

    // 5. Switch to on_demand layout policy and verify single frozen layout pass + reuse
    const r_pol = actor.handleCommand(allocator, PageCommand{ set_layout_policy: LayoutPolicy.on_demand });
    switch (r_pol) {
        .ok => {},
        else => return error.SetPolicyFailed,
    }
    const btn_id = actor.doc.getElementById("go");
    const r6 = actor.handleCommand(allocator, PageCommand{ get_bounding_rect: btn_id });
    switch (r6) {
        .rect => |rr| {
            if (rr.fence.layout_gen != 1) return error.ExpectedSingleLayoutPass;
            if (rr.box.width < 139.0 || rr.box.height < 43.0) return error.UnexpectedButtonRect;
        },
        else => return error.GetRectFailed,
    }

    // Second geometry read reuses FrozenLayoutSnapshot (layout_gen stays 1!)
    const r7 = actor.handleCommand(allocator, PageCommand{ get_bounding_rect: btn_id });
    switch (r7) {
        .rect => |rr| {
            if (rr.fence.layout_gen != 1) return error.LayoutSnapshotNotReused;
        },
        else => return error.SecondGetRectFailed,
    }

    std.debug.print("[PASS] test_page_actor: zero-layout AI extraction + fill_node + FrozenLayoutSnapshot reuse verified.\n", .{});
}
