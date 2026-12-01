import { CdpClient, checkCase, shouldRunCase } from "./batch63_helpers";

const MIB: i64 = 1048576;

fn runTextContentChurn(alloc: std.mem.Allocator, port: u16, dir: []const u8, observe: bool): i64? {
    let client = CdpClient.launch(alloc, port, dir) catch return null;
    defer client.deinit();
    defer client.close();

    if (!client.setContent("<style id=s></style><p>text</p>")) return null;
    const before = client.getHeapUsedBytes() orelse return null;

    const expr = if (observe)
        "(() => {\n" ++
        "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
        "  const style = document.querySelector('#s');\n" ++
        "  new MutationObserver(() => {}).observe(style, { childList: true });\n" ++
        "  for (let i = 0; i < 150; i++) style.textContent = base + '\\n.x' + i + '{color:red}';\n" ++
        "  return style.childNodes.length === 1 && style.textContent.length > base.length;\n" ++
        "})()"
    else
        "(() => {\n" ++
        "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
        "  const style = document.querySelector('#s');\n" ++
        "  for (let i = 0; i < 150; i++) style.textContent = base + '\\n.x' + i + '{color:red}';\n" ++
        "  return style.childNodes.length === 1 && style.textContent.length > base.length;\n" ++
        "})()";

    if (!client.evalTrue(expr)) return null;
    const after = client.getHeapUsedBytes() orelse return null;
    return after - before;
}

fn runInnerHtmlChurn(alloc: std.mem.Allocator, port: u16, dir: []const u8, mode: []const u8): i64? {
    let client = CdpClient.launch(alloc, port, dir) catch return null;
    defer client.deinit();
    defer client.close();

    if (!client.setContent("<div id=unrelated></div><div id=host></div>")) return null;
    const before = client.getHeapUsedBytes() orelse return null;

    let expr_buf: [2048]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{\n" ++
        "  const mode = '{s}';\n" ++
        "  const host = document.querySelector('#host');\n" ++
        "  const unrelated = document.querySelector('#unrelated');\n" ++
        "  if (mode === 'ancestor') {{\n" ++
        "    new MutationObserver(() => {{}}).observe(document.body, {{ childList: true, subtree: true }});\n" ++
        "  }} else if (mode === 'unrelated') {{\n" ++
        "    new MutationObserver(() => {{}}).observe(unrelated, {{ childList: true }});\n" ++
        "  }}\n" ++
        "  const children = '<input type=checkbox checked>'.repeat(200);\n" ++
        "  for (let i = 0; i < 150; i++) host.innerHTML = children + '<i>' + i + '</i>';\n" ++
        "  const inputs = Array.from(host.querySelectorAll('input'));\n" ++
        "  const checked = inputs.every((input) => input.checked);\n" ++
        "  const checkedMatchesSelector = inputs.every((input) => input.matches(':checked'));\n" ++
        "  const firstInput = inputs[0];\n" ++
        "  firstInput.removeAttribute('checked');\n" ++
        "  const checkedFollowsAttribute = !firstInput.checked;\n" ++
        "  const checkedSelectorFollowsAttribute = !firstInput.matches(':checked');\n" ++
        "  firstInput.checked = false;\n" ++
        "  firstInput.setAttribute('checked', '');\n" ++
        "  const radios = document.createElement('div');\n" ++
        "  radios.innerHTML = '<input id=\"radio-a\" type=\"radio\" name=\"group\"><input id=\"radio-b\" type=\"radio\" name=\"group\">';\n" ++
        "  host.appendChild(radios);\n" ++
        "  const radioA = radios.querySelector('#radio-a');\n" ++
        "  const radioB = radios.querySelector('#radio-b');\n" ++
        "  radioA.setAttribute('checked', '');\n" ++
        "  radioB.setAttribute('checked', '');\n" ++
        "  return (host.childNodes.length - 1) === 201 && checked && checkedMatchesSelector && checkedFollowsAttribute && checkedSelectorFollowsAttribute && !firstInput.checked && !firstInput.matches(':checked') && firstInput.defaultChecked && !radioA.checked && radioB.checked && !radioA.matches(':checked') && radioB.matches(':checked');\n" ++
        "}})()",
        .{mode},
    ) catch return null;

    if (!client.evalTrue(expr)) return null;
    const after = client.getHeapUsedBytes() orelse return null;
    return after - before;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "unwrapped textContent replacements do not retain every old text node")) {
        let ok = false;
        if (observed_delta := runTextContentChurn(alloc, port, dir, true)) {
            if (freed_delta := runTextContentChurn(alloc, port, dir, false)) {
                ok = freed_delta < (observed_delta - 3 * MIB) && freed_delta < (16 * MIB);
            }
        }
        checkCase(
            "e2e_text_content_memory",
            *passed,
            *failed,
            "unwrapped textContent replacements do not retain every old text node",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an unrelated observer does not retain innerHTML replacements")) {
        let ok = false;
        if (observed_delta := runInnerHtmlChurn(alloc, port, dir, "ancestor")) {
            if (freed_delta := runInnerHtmlChurn(alloc, port, dir, "none")) {
                if (unrelated_delta := runInnerHtmlChurn(alloc, port, dir, "unrelated")) {
                    const diff = if (unrelated_delta >= freed_delta) unrelated_delta - freed_delta else freed_delta - unrelated_delta;
                    ok = observed_delta > (unrelated_delta + 16 * MIB) && diff < (4 * MIB);
                }
            }
        }
        checkCase(
            "e2e_text_content_memory",
            *passed,
            *failed,
            "an unrelated observer does not retain innerHTML replacements",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "held DOM wrappers survive textContent and innerHTML replacement")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (c.setContent(
                "<style id=s></style><div id=host><span>old text</span></div>" ++
                "<select id=select><option>choice</option></select>",
            )) {
                ok = c.evalTrue(
                    "(async () => {\n" ++
                    "  const style = document.querySelector('#s');\n" ++
                    "  style.textContent = 'before';\n" ++
                    "  const heldText = style.firstChild;\n" ++
                    "  const host = document.querySelector('#host');\n" ++
                    "  const heldElement = host.firstChild;\n" ++
                    "  const heldDescendant = heldElement.firstChild;\n" ++
                    "  const parsed = new DOMParser().parseFromString('', 'text/html');\n" ++
                    "  const heldAdoptedText = parsed.createTextNode('adopted text');\n" ++
                    "  host.appendChild(heldAdoptedText);\n" ++
                    "  const select = document.querySelector('#select');\n" ++
                    "  const heldSelectLabel = select.lastChild;\n" ++
                    "  const selectLabelValue = heldSelectLabel.textContent;\n" ++
                    "  const cssomStyle = document.createElement('style');\n" ++
                    "  document.head.appendChild(cssomStyle);\n" ++
                    "  cssomStyle.sheet.insertRule('.held { color: red; }');\n" ++
                    "  const heldCssomText = cssomStyle.firstChild;\n" ++
                    "  const cssomTextValue = heldCssomText.textContent;\n" ++
                    "  let cssomTextMutations = 0;\n" ++
                    "  new MutationObserver((records) => { cssomTextMutations += records.length; }).observe(heldCssomText, { characterData: true });\n" ++
                    "  cssomStyle.sheet.insertRule('.second { color: blue; }');\n" ++
                    "  await Promise.resolve();\n" ++
                    "  style.textContent = 'after';\n" ++
                    "  host.innerHTML = '<b>new text</b>';\n" ++
                    "  select.remove(0);\n" ++
                    "  cssomStyle.sheet.deleteRule(1);\n" ++
                    "  cssomStyle.sheet.deleteRule(0);\n" ++
                    "  return heldText.parentNode === null &&\n" ++
                    "    heldText.textContent === 'before' &&\n" ++
                    "    heldElement.parentNode === null &&\n" ++
                    "    heldElement.textContent === 'old text' &&\n" ++
                    "    heldDescendant.parentNode === heldElement &&\n" ++
                    "    heldDescendant.textContent === 'old text' &&\n" ++
                    "    heldAdoptedText.parentNode === null &&\n" ++
                    "    heldAdoptedText.textContent === 'adopted text' &&\n" ++
                    "    heldSelectLabel.parentNode === null &&\n" ++
                    "    heldSelectLabel.textContent === 'choice' &&\n" ++
                    "    selectLabelValue === 'choice' &&\n" ++
                    "    heldCssomText.parentNode === null &&\n" ++
                    "    heldCssomText.textContent === '.held { color: red; }' &&\n" ++
                    "    cssomTextValue === '.held { color: red; }' &&\n" ++
                    "    cssomTextMutations === 0 &&\n" ++
                    "    host.innerHTML === '<b>new text</b>';\n" ++
                    "})()",
                );
            }
        }
        checkCase(
            "e2e_text_content_memory",
            *passed,
            *failed,
            "held DOM wrappers survive textContent and innerHTML replacement",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "subtree observers see mutations before removal delivery")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (c.setContent("<div id=host><span>before</span></div>")) {
                ok = c.evalTrue(
                    "(async () => {\n" ++
                    "  const host = document.querySelector('#host');\n" ++
                    "  const text = host.firstChild.firstChild;\n" ++
                    "  let deliveryCount = 0;\n" ++
                    "  const records = await new Promise((resolve) => {\n" ++
                    "    const observer = new MutationObserver((entries) => {\n" ++
                    "      deliveryCount++;\n" ++
                    "      resolve(entries.map((entry) => ({ type: entry.type, target: entry.target.nodeName, oldValue: entry.oldValue })));\n" ++
                    "    });\n" ++
                    "    const options = { childList: true, characterData: true, characterDataOldValue: true, subtree: true };\n" ++
                    "    observer.observe(host, options);\n" ++
                    "    observer.observe(document.body, options);\n" ++
                    "    host.textContent = '';\n" ++
                    "    text.data = 'after';\n" ++
                    "  });\n" ++
                    "  text.data = 'after delivery';\n" ++
                    "  await new Promise((resolve) => setTimeout(resolve, 0));\n" ++
                    "  const postDeliveryRecords = deliveryCount - 1;\n" ++
                    "  const characterOnlyHost = document.createElement('div');\n" ++
                    "  characterOnlyHost.innerHTML = '<span>character before</span>';\n" ++
                    "  document.body.appendChild(characterOnlyHost);\n" ++
                    "  const characterOnlyText = characterOnlyHost.firstChild.firstChild;\n" ++
                    "  const characterOnlyRecords = await new Promise((resolve) => {\n" ++
                    "    new MutationObserver((entries) => {\n" ++
                    "      resolve(entries.map((entry) => entry.type));\n" ++
                    "    }).observe(characterOnlyHost, { characterData: true, subtree: true });\n" ++
                    "    characterOnlyHost.textContent = '';\n" ++
                    "    characterOnlyText.data = 'character after';\n" ++
                    "  });\n" ++
                    "  const staleHost = document.createElement('div');\n" ++
                    "  staleHost.innerHTML = '<span>stale before</span>';\n" ++
                    "  const staleText = staleHost.firstChild.firstChild;\n" ++
                    "  let staleRecords = 0;\n" ++
                    "  const staleObserver = new MutationObserver((entries) => { staleRecords += entries.length; });\n" ++
                    "  staleObserver.observe(staleHost, { characterData: true, subtree: true });\n" ++
                    "  staleHost.textContent = '';\n" ++
                    "  await new Promise((resolve) => setTimeout(resolve, 0));\n" ++
                    "  staleText.data = 'after checkpoint';\n" ++
                    "  await new Promise((resolve) => setTimeout(resolve, 0));\n" ++
                    "  staleObserver.disconnect();\n" ++
                    "  return records.length === 2 &&\n" ++
                    "    records[0].type === 'childList' && records[0].target === 'DIV' && records[0].oldValue === null &&\n" ++
                    "    records[1].type === 'characterData' && records[1].target === '#text' && records[1].oldValue === 'before' &&\n" ++
                    "    postDeliveryRecords === 0 &&\n" ++
                    "    characterOnlyRecords.length === 1 && characterOnlyRecords[0] === 'characterData' &&\n" ++
                    "    staleRecords === 0;\n" ++
                    "})()",
                );
            }
        }
        checkCase(
            "e2e_text_content_memory",
            *passed,
            *failed,
            "subtree observers see mutations before removal delivery",
            ok,
        );
    }

    std.debug.print("[e2e_text_content_memory] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
