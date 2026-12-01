import { CdpClient, checkCase, shouldRunCase } from "./batch9_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_children_options_sameobject] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: children and options are one live collection per element
    if (shouldRunCase(case_filter, "children-and-options-are-one-live-collection-per-element")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<ul id=u><li>a</li>text<li>b</li></ul>" ++
            "<select id=s><option>A</option><optgroup><option>B</option></optgroup></select>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const u = document.getElementById('u');" ++
            "  const s = document.getElementById('s');" ++
            "  if (!u || !(s instanceof HTMLSelectElement)) return false;" ++
            "  const kids = u.children;" ++
            "  const opts = s.options;" ++
            "  const beforeOk = kids.length === 2 && opts.length === 2 && s.length === 2;" ++
            "  const li = document.createElement('li');" ++
            "  li.textContent = 'c';" ++
            "  u.appendChild(li);" ++
            "  const firstChild = u.firstElementChild;" ++
            "  if (!firstChild) return false;" ++
            "  firstChild.remove();" ++
            "  const group = s.querySelector('optgroup');" ++
            "  if (!group) return false;" ++
            "  group.appendChild(document.createElement('option'));" ++
            "  return beforeOk" ++
            "    && u.children === kids" ++
            "    && s.options === opts" ++
            "    && JSON.stringify(Array.from(kids, (e) => e.textContent)) === '[\"b\",\"c\"]'" ++
            "    && u.firstElementChild?.textContent === 'b'" ++
            "    && u.childElementCount === 2" ++
            "    && opts.length === 3" ++
            "    && s.length === 3;" ++
            "})()",
        );
        checkCase(
            "e2e_children_options_sameobject",
            *passed,
            *failed,
            "children-and-options-are-one-live-collection-per-element",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_children_options_sameobject] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
