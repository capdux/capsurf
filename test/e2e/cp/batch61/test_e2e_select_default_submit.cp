import { CdpClient, checkCase, shouldRunCase } from "./batch61_helpers";

const FORM_HTML: []const u8 =
    "<!doctype html><title>f</title>" ++
    "<form id=f method=GET action=\"about:blank\">" ++
    "  <input name=query value=\"quantum computing\">" ++
    "  <select id=s name=searchtype><option value=all>All<option value=title>Title</select>" ++
    "  <select name=skip><option disabled value=x>X<option value=y>Y</select>" ++
    "  <button id=go>Search</button>" ++
    "</form>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_select_default_submit] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an unmarked single select submits its first enabled option")) {
        const set_ok = client.setContent(FORM_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = document.getElementById('s');" ++
            "  const state = {" ++
            "    value: s.value," ++
            "    index: s.selectedIndex," ++
            "    firstSelected: s.options[0].selected," ++
            "    entries: [...new FormData(document.getElementById('f'))].map((e) => e.join('='))," ++
            "  };" ++
            "  return JSON.stringify(state) === JSON.stringify({" ++
            "    value: 'all'," ++
            "    index: 0," ++
            "    firstSelected: true," ++
            "    entries: ['query=quantum computing', 'searchtype=all', 'skip=y']," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_select_default_submit",
            *passed,
            *failed,
            "an unmarked single select submits its first enabled option",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a selected attribute added to an earlier option wins a single select")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<select id=a><option>A<option selected>B</select>" ++
            "<select id=d><option>A<option selected>B</select>" ++
            "<select id=k><option>A<option selected>B<option>C</select>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const pick = (id) => {" ++
            "    const s = document.getElementById(id);" ++
            "    return s instanceof HTMLSelectElement ? [s.value, s.selectedIndex, ...[...s.options].map((o) => o.selected)] : null;" ++
            "  };" ++
            "  const [a, d, k] = ['a', 'd', 'k'].map((id) => document.getElementById(id));" ++
            "  if (!(a instanceof HTMLSelectElement && d instanceof HTMLSelectElement && k instanceof HTMLSelectElement)) return false;" ++
            "  if (a.options[0]) a.options[0].setAttribute('selected', '');" ++
            "  const opt = d.options[0];" ++
            "  if (opt) opt.defaultSelected = true;" ++
            "  if (k.options[0]) k.options[0].setAttribute('selected', '');" ++
            "  const afterFirst = pick('k');" ++
            "  if (k.options[1]) k.options[1].removeAttribute('selected');" ++
            "  if (k.options[1]) k.options[1].setAttribute('selected', '');" ++
            "  const state = { a: pick('a'), d: pick('d'), kFirst: afterFirst, kBack: pick('k') };" ++
            "  return JSON.stringify(state) === JSON.stringify({" ++
            "    a: ['A', 0, true, false]," ++
            "    d: ['A', 0, true, false]," ++
            "    kFirst: ['A', 0, true, false, false]," ++
            "    kBack: ['B', 1, false, true, false]," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_select_default_submit",
            *passed,
            *failed,
            "a selected attribute added to an earlier option wins a single select",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a script-emptied select re-picks its first option once its options change")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<select id=s><option>x<option>y</select><p id=p></p>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const s = document.getElementById('s');" ++
            "  if (!(s instanceof HTMLSelectElement)) return false;" ++
            "  const read = () => [s.value, s.selectedIndex];" ++
            "  s.selectedIndex = -1;" ++
            "  const p = document.getElementById('p');" ++
            "  if (p) p.append('unrelated');" ++
            "  const cleared = read();" ++
            "  s.remove(1);" ++
            "  s.add(new Option('z'));" ++
            "  const swapped = read();" ++
            "  return JSON.stringify({ cleared, swapped }) === JSON.stringify({ cleared: ['', -1], swapped: ['x', 0] });" ++
            "})()",
        );
        checkCase(
            "e2e_select_default_submit",
            *passed,
            *failed,
            "a script-emptied select re-picks its first option once its options change",
            ok,
        );
    }

    std.debug.print("[e2e_select_default_submit] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
