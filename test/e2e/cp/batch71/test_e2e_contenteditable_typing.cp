import { CdpClient, checkCase, shouldRunCase } from "./batch71_helpers";

const CE_PAGE: []const u8 =
    "<div id=ed contenteditable><p>ab</p></div>" ++
    "<script>" ++
    "  globalThis.__log = [];" ++
    "  const ed = document.getElementById('ed');" ++
    "  for (const t of ['keydown', 'keypress', 'beforeinput', 'textInput', 'input', 'keyup']) {" ++
    "    ed.addEventListener(t, (e) => {" ++
    "      let r = e.type;" ++
    "      if (e.type === 'beforeinput' || e.type === 'input') r += ' ' + e.inputType + ' ' + JSON.stringify(e.data);" ++
    "      if (e.type === 'textInput') r += ' ' + JSON.stringify(e.data);" ++
    "      if (e.type === 'keypress') r += ' ' + e.key;" ++
    "      __log.push(r);" ++
    "    });" ++
    "  }" ++
    "  globalThis.__take = () => { const l = __log.slice(); __log.length = 0; return { log: l, html: ed.innerHTML }; };" ++
    "  globalThis.__caret = (offset) => {" ++
    "    ed.focus();" ++
    "    getSelection().collapse(ed.querySelector('p').firstChild, offset);" ++
    "  };" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_contenteditable_typing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "typing into a contenteditable fires Chrome's editing events and edits the DOM")) {
        let ok = false;
        if (client.gotoDataHtml(CE_PAGE, 15000)) {
            * = client.evalTrue("(() => { globalThis.__caret(1); globalThis.__take(); return true; })()");

            const k1 = client.devtoolsKey("x", "KeyX", 88, "x");
            const c1 = k1 && client.evalTrue(
                "JSON.stringify(globalThis.__take()) === JSON.stringify({" ++
                "  log: ['keydown', 'keypress x', 'beforeinput insertText \"x\"', 'textInput \"x\"', 'input insertText \"x\"', 'keyup']," ++
                "  html: '<p>axb</p>'" ++
                "})",
            );

            const k2 = c1 && client.typeText("y");
            const c2 = k2 && client.evalTrue(
                "JSON.stringify(globalThis.__take()) === JSON.stringify({" ++
                "  log: ['keydown', 'keypress y', 'beforeinput insertText \"y\"', 'textInput \"y\"', 'input insertText \"y\"', 'keyup']," ++
                "  html: '<p>axyb</p>'" ++
                "})",
            );

            const k3 = c2 && client.devtoolsKey("Backspace", "Backspace", 8, "");
            const c3 = k3 && client.evalTrue(
                "JSON.stringify(globalThis.__take()) === JSON.stringify({" ++
                "  log: ['keydown', 'beforeinput deleteContentBackward null', 'input deleteContentBackward null', 'keyup']," ++
                "  html: '<p>axb</p>'" ++
                "})",
            );

            const k4 = c3 && client.devtoolsKey("Enter", "Enter", 13, "\r");
            const c4 = k4 && client.evalTrue(
                "JSON.stringify(globalThis.__take()) === JSON.stringify({" ++
                "  log: ['keydown', 'keypress Enter', 'beforeinput insertParagraph null', 'textInput \"\\\\n\"', 'input insertParagraph null', 'keyup']," ++
                "  html: '<p>ax</p><p>b</p>'" ++
                "})",
            );

            const setup_ranges = c4 && client.evalTrue(
                "(() => {" ++
                "  const ed = document.getElementById('ed');" ++
                "  getSelection().collapse(ed.querySelector('p').firstChild, 2);" ++
                "  ed.addEventListener('beforeinput', (e) => {" ++
                "    globalThis.__ranges = e.getTargetRanges().map((r) => `${r.startContainer.nodeName}:${r.startOffset}-${r.endOffset}`).join();" ++
                "    e.preventDefault();" ++
                "  }, { once: true });" ++
                "  return true;" ++
                "})()",
            );
            const k5 = setup_ranges && client.devtoolsKey("Backspace", "Backspace", 8, "");
            ok = k5 && client.evalTrue(
                "JSON.stringify([globalThis.__ranges, document.getElementById('ed').innerHTML]) === JSON.stringify(['#text:1-2', '<p>ax</p><p>b</p>'])",
            );
        }
        checkCase(
            "e2e_contenteditable_typing",
            *passed,
            *failed,
            "typing into a contenteditable fires Chrome's editing events and edits the DOM",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cancelling keydown, keypress, beforeinput or textInput stops the edit")) {
        let ok = false;
        if (client.gotoDataHtml(CE_PAGE, 15000)) {
            * = client.evalTrue("(() => { globalThis.__caret(1); return true; })()");
            const events: [4][]const u8 = [
                "keydown",
                "keypress",
                "beforeinput",
                "textInput",
            ];
            let all_ev_ok = true;
            for (ev of events) {
                let reg_buf: [256]u8 = undefined;
                const reg_expr = std.fmt.bufPrint(
                    &reg_buf,
                    "(() => {{ document.getElementById('ed').addEventListener('{s}', (e) => e.preventDefault(), {{ once: true }}); globalThis.__take(); return true; }})()",
                    .{ev},
                ) catch "";
                if (reg_expr.len == 0 || !client.evalTrue(reg_expr)) {
                    all_ev_ok = false;
                    break;
                }
                if (!client.devtoolsKey("q", "KeyQ", 81, "q")) {
                    all_ev_ok = false;
                    break;
                }
                if (std.mem.eql(u8, ev, "keydown")) {
                    if (!client.evalTrue(
                        "(() => { const g = globalThis.__take(); return g.html === '<p>ab</p>' && !g.log.includes('input insertText \"q\"') && JSON.stringify(g.log) === JSON.stringify(['keydown', 'keyup']); })()",
                    )) {
                        all_ev_ok = false;
                        break;
                    }
                } else {
                    if (!client.evalTrue(
                        "(() => { const g = globalThis.__take(); return g.html === '<p>ab</p>' && !g.log.includes('input insertText \"q\"'); })()",
                    )) {
                        all_ev_ok = false;
                        break;
                    }
                }
            }
            ok = all_ev_ok;
        }
        checkCase(
            "e2e_contenteditable_typing",
            *passed,
            *failed,
            "cancelling keydown, keypress, beforeinput or textInput stops the edit",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an editor that renders its own text from textInput works")) {
        const html =
            "<div id=ed contenteditable><span data-offset-key=k><br></span></div>" ++
            "<script>" ++
            "  let model = '';" ++
            "  const ed = document.getElementById('ed');" ++
            "  ed.addEventListener('textInput', (e) => {" ++
            "    e.preventDefault();" ++
            "    model += e.data;" ++
            "    ed.innerHTML = '<span data-offset-key=k>' + model + '</span>';" ++
            "    getSelection().collapse(ed.firstChild.firstChild, model.length);" ++
            "  });" ++
            "  ed.addEventListener('keydown', (e) => {" ++
            "    if (e.key !== 'Backspace') return;" ++
            "    e.preventDefault();" ++
            "    model = model.slice(0, -1);" ++
            "    ed.innerHTML = '<span data-offset-key=k>' + (model || '<br>') + '</span>';" ++
            "  });" ++
            "</script>";
        let ok = false;
        if (client.gotoDataHtml(html, 15000)) {
            const focused = client.evalTrue("(() => { document.getElementById('ed').focus(); return true; })()");
            const typed = focused && client.typeText("hello") && client.pressKey("Backspace");
            ok = typed && client.evalTrue("document.getElementById('ed').innerHTML === '<span data-offset-key=\"k\">hell</span>'");
        }
        checkCase(
            "e2e_contenteditable_typing",
            *passed,
            *failed,
            "an editor that renders its own text from textInput works",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "isContentEditable follows the nearest contenteditable state")) {
        const html =
            "<div id=a contenteditable><p id=b>x<span id=c contenteditable=false>y</span></p></div><p id=d>z</p>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "JSON.stringify(['a', 'b', 'c', 'd'].map((id) => document.getElementById(id).isContentEditable)) === JSON.stringify([true, true, false, false])",
        );
        checkCase(
            "e2e_contenteditable_typing",
            *passed,
            *failed,
            "isContentEditable follows the nearest contenteditable state",
            ok,
        );
    }

    std.debug.print("[e2e_contenteditable_typing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
