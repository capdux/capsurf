import { CdpClient, checkCase, shouldRunCase } from "./batch41_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_span_white_space] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "spaces at inline span edges survive and give break opportunities";
    if (shouldRunCase(case_filter, case_name)) {
        const sentence_spans =
            "<span>a</span><span>a</span><span>a</span><span>a</span><span> </span>" ++
            "<span>b</span><span>b</span><span>b</span><span>b</span><span> </span>" ++
            "<span>c</span><span>c</span><span>c</span><span>c</span><span> </span>" ++
            "<span>d</span><span>d</span><span>d</span><span>d</span><span> </span>" ++
            "<span>e</span><span>e</span><span>e</span><span>e</span><span> </span>" ++
            "<span>f</span><span>f</span><span>f</span><span>f</span><span> </span>" ++
            "<span>g</span><span>g</span><span>g</span><span>g</span><span> </span>" ++
            "<span>h</span><span>h</span><span>h</span><span>h</span><span> </span>" ++
            "<span>i</span><span>i</span><span>i</span><span>i</span><span> </span>" ++
            "<span>j</span><span>j</span><span>j</span><span>j</span><span> </span>" ++
            "<span>k</span><span>k</span><span>k</span><span>k</span><span> </span>" ++
            "<span>l</span><span>l</span><span>l</span><span>l</span>";
        const set_ok = client.setContent(
            "<style>body { margin: 0; font: 16px/20px sans-serif } p { margin: 0; width: max-content }</style>" ++
            "<p id=plain>a b</p>" ++
            "<p id=leading>a<span> b</span></p>" ++
            "<p id=trailing><a>a </a>b</p>" ++
            "<p id=only-space><span>a</span><span> </span><span>b</span></p>" ++
            "<p id=glued>ab</p>" ++
            "<p id=collapsed><span>a </span><span> </span><span> b</span></p>" ++
            "<p id=edges><span> </span> a b <span> </span></p>" ++
            "<div style=\"width: 200px\"><p id=wrapped style=\"width: auto\">" ++ sentence_spans ++ "</p></div>" ++
            "<div style=\"display: grid; width: 200px; place-content: center\"><p id=grid style=\"width: auto\">" ++ sentence_spans ++ "</p></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const boxes = Object.fromEntries(" ++
            "    [...document.querySelectorAll('p')].map((p) => {" ++
            "      const r = p.getBoundingClientRect();" ++
            "      return [p.id, { w: Math.round(r.width), h: Math.round(r.height) }];" ++
            "    })" ++
            "  );" ++
            "  const box = (id) => boxes[id];" ++
            "  for (const id of ['leading', 'trailing', 'only-space', 'collapsed']) {" ++
            "    if (!box(id) || box(id).w !== box('plain').w) return false;" ++
            "  }" ++
            "  if (!(box('plain').w > box('glued').w)) return false;" ++
            "  if (box('edges').w !== box('plain').w) return false;" ++
            "  for (const id of ['wrapped', 'grid']) {" ++
            "    if (!box(id) || !(box(id).w <= 200) || !(box(id).h >= 60)) return false;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
        checkCase("e2e_inline_span_white_space", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_inline_span_white_space] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
