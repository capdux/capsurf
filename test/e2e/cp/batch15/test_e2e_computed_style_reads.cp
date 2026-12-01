import { CdpClient, checkCase, extractJsonInt, shouldRunCase } from "./batch15_helpers";

fn getPaintPrepares(client: *CdpClient): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "prepares");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_computed_style_reads] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: moving the selection does not re-run the cascade
    if (shouldRunCase(case_filter, "moving-selection-no-cascade")) {
        const set_ok = client.setContent("<div id=ed contenteditable><p id=p>abcdef</p></div>");
        let ok = set_ok && client.evalStr(
            "getComputedStyle(document.getElementById('p')).display",
            "block",
        );
        if (ok) {
            const before_opt = getPaintPrepares(*client);
            const display_ok = client.evalStr(
                "(() => {" ++
                "  const p = document.getElementById('p');" ++
                "  const text = p.firstChild;" ++
                "  let out = '';" ++
                "  for (let i = 0; i < 20; i++) {" ++
                "    getSelection().collapse(text, i % 6);" ++
                "    out = getComputedStyle(p).display;" ++
                "  }" ++
                "  return out;" ++
                "})()",
                "block",
            );
            const after_opt = getPaintPrepares(*client);
            if (before := before_opt) {
                if (after := after_opt) {
                    ok = display_ok && (after == before);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_computed_style_reads",
            *passed,
            *failed,
            "moving-selection-no-cascade",
            ok,
        );
    }

    // Case 2: a single-property read matches the full declaration
    if (shouldRunCase(case_filter, "single-property-matches-full")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  #flex { display: flex; width: 400px; color: rgb(10, 20, 30) }" ++
            "  #item { width: 50%; margin: 5% auto; padding: 2%; border: 1px solid currentcolor; text-decoration: underline }" ++
            "  #sticky { position: sticky; top: 10px; transform-origin: 20% 30% }" ++
            "  #hidden { display: none }" ++
            "  #grid { display: grid; grid-template-columns: 1fr 2fr; width: 300px }" ++
            "</style>" ++
            "<div id=flex><span id=item>item</span><div id=sticky>sticky</div></div>" ++
            "<div id=hidden><b id=inner>x</b></div>" ++
            "<div id=grid><i>a</i><i>b</i></div>" ++
            "<p id=para style=\"white-space: pre-wrap; font-weight: 700\">text</p>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const out = [];" ++
            "  for (const id of ['flex', 'item', 'sticky', 'hidden', 'inner', 'grid', 'para']) {" ++
            "    const el = document.getElementById(id);" ++
            "    const full = getComputedStyle(el);" ++
            "    for (const name of Array.from(full)) {" ++
            "      const want = full.getPropertyValue(name);" ++
            "      const kebab = getComputedStyle(el).getPropertyValue(name);" ++
            "      const camelName = name.replace(/-([a-z])/g, (_, c) => c.toUpperCase());" ++
            "      const camel = Reflect.get(getComputedStyle(el), camelName);" ++
            "      if (kebab !== want) out.push(id + ' ' + name + ' kebab');" ++
            "      if (!name.startsWith('-') && camel !== want) out.push(id + ' ' + name + ' camel');" ++
            "    }" ++
            "  }" ++
            "  return out.length === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_computed_style_reads",
            *passed,
            *failed,
            "single-property-matches-full",
            ok,
        );
    }

    std.debug.print(
        "[e2e_computed_style_reads] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
