import { CdpClient, checkCase, shouldRunCase } from "./batch32_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_exec_command] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "execCommand edits the selection and queryCommand* reports it")) {
        const set_ok = client.setContent("<div id=host contenteditable>foo bar</div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const d = document;" ++
            "  const host = document.getElementById('host');" ++
            "  const text = host.firstChild;" ++
            "  const boldNoRange = d.execCommand('bold');" ++
            "  const boldEnabledNoRange = d.queryCommandEnabled('bold');" ++
            "  const range = document.createRange();" ++
            "  range.setStart(text, 0);" ++
            "  range.setEnd(text, 3);" ++
            "  getSelection().removeAllRanges();" ++
            "  getSelection().addRange(range);" ++
            "  const stateBefore = d.queryCommandState('bold');" ++
            "  const boldRet = d.execCommand('bold');" ++
            "  const htmlAfterBold = host.innerHTML;" ++
            "  const stateAfter = d.queryCommandState('bold');" ++
            "  const all = document.createRange();" ++
            "  all.selectNodeContents(host);" ++
            "  getSelection().removeAllRanges();" ++
            "  getSelection().addRange(all);" ++
            "  const indetermMixed = d.queryCommandIndeterm('bold');" ++
            "  const r = {" ++
            "    boldNoRange," ++
            "    boldEnabledNoRange," ++
            "    stateBefore," ++
            "    boldRet," ++
            "    htmlAfterBold," ++
            "    stateAfter," ++
            "    indetermMixed," ++
            "    scssRet: d.execCommand('styleWithCSS', false, 'true')," ++
            "    scssTrue: d.queryCommandState('stylewithcss')," ++
            "    scssOffRet: d.execCommand('styleWithCSS', false, 'FaLsE')," ++
            "    scssOff: d.queryCommandState('stylewithcss')," ++
            "    scssPadded: (d.execCommand('styleWithCSS', false, ' false'), d.queryCommandState('stylewithcss'))," ++
            "    scssValue: d.queryCommandValue('styleWithCSS')," ++
            "    dpsDefault: d.queryCommandValue('defaultparagraphseparator')," ++
            "    dpsRet: d.execCommand('defaultParagraphSeparator', false, 'P')," ++
            "    dpsAfter: d.queryCommandValue('defaultparagraphseparator')," ++
            "    dpsBadRet: d.execCommand('defaultParagraphSeparator', false, ' div ')," ++
            "    dpsUnchanged: d.queryCommandValue('defaultparagraphseparator')," ++
            "    copyRet: d.execCommand('copy')," ++
            "    copySupported: d.queryCommandSupported('copy')," ++
            "    boldSupported: d.queryCommandSupported('bold')," ++
            "  };" ++
            "  const expected = {" ++
            "    boldNoRange: false," ++
            "    boldEnabledNoRange: false," ++
            "    stateBefore: false," ++
            "    boldRet: true," ++
            "    htmlAfterBold: '<b>foo</b> bar'," ++
            "    stateAfter: true," ++
            "    indetermMixed: true," ++
            "    scssRet: true," ++
            "    scssTrue: true," ++
            "    scssOffRet: true," ++
            "    scssOff: false," ++
            "    scssPadded: true," ++
            "    scssValue: ''," ++
            "    dpsDefault: 'div'," ++
            "    dpsRet: true," ++
            "    dpsAfter: 'p'," ++
            "    dpsBadRet: false," ++
            "    dpsUnchanged: 'p'," ++
            "    copyRet: false," ++
            "    copySupported: false," ++
            "    boldSupported: true," ++
            "  };" ++
            "  return JSON.stringify(r) === JSON.stringify(expected);" ++
            "})()",
        );

        checkCase(
            "e2e_exec_command",
            *passed,
            *failed,
            "execCommand edits the selection and queryCommand* reports it",
            ok,
        );
    }

    std.debug.print("[e2e_exec_command] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
