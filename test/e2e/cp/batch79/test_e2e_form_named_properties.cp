import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch79_helpers";

const PROBE_JS: []const u8 =
    "(function (realm) {" ++
    "  \"use strict\";" ++
    "  var f = document.getElementById(\"f\");" ++
    "  var tag = function (v) { return v && v.tagName ? v.tagName + \":\" + v.getAttribute(\"name\") : typeof v; };" ++
    "  f.id.disabled = false;" ++
    "  (window.__forms = window.__forms || {})[realm] = {" ++
    "    id: tag(f.id)," ++
    "    action: tag(f.action)," ++
    "    method: tag(f.method)," ++
    "    byIndex: tag(f[0])," ++
    "    attribute: f.getAttribute(\"id\")," ++
    "    elements: f.elements.length," ++
    "    submit: typeof f.submit," ++
    "    plain: tag(document.getElementById(\"g\").id) + \":\" + document.getElementById(\"g\").id," ++
    "    enabled: !f.id.disabled" ++
    "  };" ++
    "})";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_form_named_properties] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-forms-named-controls-override-its-own-members-on-v8-and-on-boa")) {
        let html: std.ArrayList(u8) = .empty;
        defer html.deinit(alloc);
        const build_ok = blk: {
            html.appendSlice(
                alloc,
                "<!doctype html><title>t</title>" ++
                "<form id=\"f\"><input name=\"id\" value=\"1\" disabled><input name=\"action\"><input name=\"method\"></form>" ++
                "<input form=\"f\" name=\"outside\">" ++
                "<form id=\"g\"><input name=\"quantity\"></form>" ++
                "<script>",
            ) catch break :blk false;
            html.appendSlice(alloc, PROBE_JS) catch break :blk false;
            html.appendSlice(
                alloc,
                "(\"v8\");\n" ++
                "var s = document.createElement(\"script\");\n" ++
                "s.textContent = ",
            ) catch break :blk false;
            html.appendSlice(alloc, "\"") catch break :blk false;
            // Escape PROBE_JS + ("boa"); inside a JS double-quoted string
            for (c of PROBE_JS) {
                if (c == '"') {
                    html.appendSlice(alloc, "\\\"") catch break :blk false;
                } else if (c == '\\') {
                    html.appendSlice(alloc, "\\\\") catch break :blk false;
                } else {
                    html.append(alloc, c) catch break :blk false;
                }
            }
            html.appendSlice(alloc, "(\\\"boa\\\");\";\ndocument.head.appendChild(s);\n</script>") catch break :blk false;
            break :blk true;
        };

        const set_ok = build_ok && client.setContent(html.items);
        const wait_ok = set_ok && client.waitForEvalTrue(
            "!!(globalThis.__forms && globalThis.__forms.boa)",
            20_000,
        );
        const ok = wait_ok && client.evalTrue(
            "(() => {" ++
            "  const expected = {" ++
            "    id: 'INPUT:id'," ++
            "    action: 'INPUT:action'," ++
            "    method: 'INPUT:method'," ++
            "    byIndex: 'INPUT:id'," ++
            "    attribute: 'f'," ++
            "    elements: 4," ++
            "    submit: 'function'," ++
            "    plain: 'string:g'," ++
            "    enabled: true" ++
            "  };" ++
            "  const f = globalThis.__forms;" ++
            "  return !!f" ++
            "    && JSON.stringify(f.v8) === JSON.stringify(expected)" ++
            "    && JSON.stringify(f.boa) === JSON.stringify(expected);" ++
            "})()",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "a-forms-named-controls-override-its-own-members-on-v8-and-on-boa",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "engine-form-algorithms-ignore-the-named-control-override")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<form id=\"r\"><input name=\"q\" value=\"orig\"><input id=\"reset-click\" type=\"reset\" name=\"reset\"></form>" ++
            "<form id=\"s\"><input name=\"q\" value=\"orig\"><input id=\"reset-js\" type=\"reset\" name=\"reset\"></form>" ++
            "<form id=\"e\"><input name=\"a\" value=\"1\"><input name=\"elements\" value=\"2\"></form>",
        );
        const setup_ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  document.querySelector('#r input[name=q]').value = 'changed';" ++
            "  document.querySelector('#s input[name=q]').value = 'changed';" ++
            "  const s = document.getElementById('s');" ++
            "  s.addEventListener('reset', (e) => { globalThis.__resetTarget = e.target === s; });" ++
            "  return true;" ++
            "})()",
        );
        const click_ok = setup_ok && client.clickSelector("#reset-click");
        const ok = click_ok && client.evalTrue(
            "(() => {" ++
            "  document.getElementById('reset-js').click();" ++
            "  const form = document.getElementById('e');" ++
            "  const r = {" ++
            "    clickReset: document.querySelector('#r input[name=q]').value," ++
            "    jsReset: document.querySelector('#s input[name=q]').value," ++
            "    formData: [...new FormData(form).entries()].map(([k, v]) => k + '=' + String(v))," ++
            "    resetTargetIsPageForm: globalThis.__resetTarget" ++
            "  };" ++
            "  return r.clickReset === 'orig'" ++
            "    && r.jsReset === 'orig'" ++
            "    && JSON.stringify(r.formData) === JSON.stringify(['a=1', 'elements=2'])" ++
            "    && r.resetTargetIsPageForm === true;" ++
            "})()",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "engine-form-algorithms-ignore-the-named-control-override",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-form-with-a-control-named-elements-submits-all-its-fields")) {
        let url: std.ArrayList(u8) = .empty;
        defer url.deinit(alloc);
        const body_html =
            "<form id=\"e\" action=\"/__fixtures/policy-doc.html\">" ++
            "<input name=\"a\" value=\"1\"><input name=\"elements\" value=\"2\">" ++
            "<button id=\"go\">go</button></form>";
        const url_ok = blk: {
            url.appendSlice(alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=") catch break :blk false;
            appendUrlEncoded(alloc, *url, body_html) catch break :blk false;
            break :blk true;
        };
        const nav_ok = url_ok && client.gotoLoad(url.items, 20_000);
        if (nav_ok) {
            client.clearEvents();
        }
        const click_ok = nav_ok && client.clickSelector("#go");
        const wait_nav = click_ok && client.waitForLoadEvent(20_000);
        const ok = wait_nav && client.evalTrue(
            "new URL(location.href).search === '?a=1&elements=2'",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "a-form-with-a-control-named-elements-submits-all-its-fields",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "controls-named-after-tree-members-do-not-break-engine-walks")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><div id=\"host\"><form id=\"f\">" ++
            "<input name=\"parentNode\" value=\"x\"><input name=\"firstChild\"><input name=\"nextSibling\">" ++
            "</form></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const form = document.getElementById('f');" ++
            "  const host = document.getElementById('host');" ++
            "  let insert = '';" ++
            "  try { form.appendChild(host); } catch (e) { insert = e.name; }" ++
            "  const entries = [...new FormData(form).entries()].map(([k, v]) => k + '=' + String(v));" ++
            "  return JSON.stringify(entries) === JSON.stringify(['parentNode=x', 'firstChild=', 'nextSibling='])" ++
            "    && insert === 'HierarchyRequestError'" ++
            "    && form.parentNode === host" ++
            "    && (form.firstChild ? form.firstChild.tagName : null) === 'INPUT';" ++
            "})()",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "controls-named-after-tree-members-do-not-break-engine-walks",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "numeric-names-do-not-override-form-indices")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><form id=\"f\"><input name=\"first\"><input name=\"0\"><input name=\"5\"></form>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const form = document.getElementById('f');" ++
            "  return form[0] === form.elements[0] && form[5] === undefined;" ++
            "})()",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "numeric-names-do-not-override-form-indices",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "detached-forms-keep-externally-associated-controls")) {
        const set_ok = client.setContent("<!doctype html><title>t</title>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const doc = document.implementation.createHTMLDocument('t');" ++
            "  const form = doc.createElement('form');" ++
            "  form.id = 'f';" ++
            "  const input = doc.createElement('input');" ++
            "  input.name = 'q';" ++
            "  input.value = 'x';" ++
            "  input.setAttribute('form', 'f');" ++
            "  doc.body.appendChild(form);" ++
            "  doc.body.appendChild(input);" ++
            "  return form.ownerDocument === doc" ++
            "    && input.form === form" ++
            "    && form.elements.length === 1" ++
            "    && new FormData(form).get('q') === 'x';" ++
            "})()",
        );
        checkCase(
            "e2e_form_named_properties",
            *passed,
            *failed,
            "detached-forms-keep-externally-associated-controls",
            ok,
        );
    }

    std.debug.print("[e2e_form_named_properties] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
