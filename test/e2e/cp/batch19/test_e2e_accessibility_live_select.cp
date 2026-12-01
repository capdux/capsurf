import { CdpClient, checkCase, shouldRunCase, appendJsonEscaped } from "./batch19_helpers";

const PAGE_HTML =
    "<!doctype html><title>Sort</title>" ++
    "<form id=\"f\">" ++
    "<select id=\"s\"><option value=\"ann\" selected>Announcement date</option><option value=\"sub\">Submission date</option></select>" ++
    "<select id=\"m\" multiple><option>Red</option><option selected>Green</option><option>Blue</option></select>" ++
    "<select id=\"d\"><option value=\"x\">First x</option><option value=\"x\">Second x</option></select>" ++
    "<select id=\"p\"><option>Plain one</option><option>Plain two</option></select>" ++
    "</form>";

const HIDDEN_OPTIONS_HTML =
    "<!doctype html><title>Hidden</title>" ++
    "<select id=\"menu\"><option>Menu shown</option><option style=\"display:none\">Menu inline hidden</option><option id=\"later\">Menu script hidden</option></select>" ++
    "<select id=\"grouped\"><optgroup label=\"Kept\"><option>Group shown</option></optgroup><optgroup label=\"Dropped\" style=\"display:none\"><option>Group hidden</option></optgroup></select>" ++
    "<select id=\"list\" size=\"3\"><option>List shown</option><option style=\"color:red; display: none !important\">List hidden</option></select>" ++
    "<select id=\"multi\" multiple><option>Multi shown</option><option style=\"display:none\">Multi hidden</option></select>";

fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [64]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    const start = i;
    if (i < json.len && json[i] == '-') i += 1;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(i64, json[start..i], 10) catch null;
}

fn backendOf(client: *CdpClient, alloc: std.mem.Allocator, selector: []const u8): i64 {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch return 0;
    defer alloc.free(doc_res);
    const root_id = extractJsonInt(doc_res, "nodeId") orelse return 0;

    let q_buf: [256]u8 = undefined;
    const q_params = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d},\"selector\":\"{s}\"}}", .{ root_id, selector }) catch return 0;
    const q_res = client.send("DOM.querySelector", q_params) catch return 0;
    defer alloc.free(q_res);
    const nid = extractJsonInt(q_res, "nodeId") orelse return 0;
    if (nid <= 0) return 0;

    let d_buf: [128]u8 = undefined;
    const d_params = std.fmt.bufPrint(&d_buf, "{{\"nodeId\":{d}}}", .{nid}) catch return nid;
    const d_res = client.send("DOM.describeNode", d_params) catch return nid;
    defer alloc.free(d_res);
    return extractJsonInt(d_res, "backendNodeId") orelse nid;
}

fn evalWithAx(client: *CdpClient, alloc: std.mem.Allocator, js_fn_body: []const u8): bool {
    const ax = client.send("Accessibility.getFullAXTree", "{}") catch return false;
    defer alloc.free(ax);

    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(alloc);
    expr.appendSlice(alloc, "((reply) => { const nodes = (reply.result || {}).nodes || []; ") catch return false;
    expr.appendSlice(alloc, js_fn_body) catch return false;
    expr.appendSlice(alloc, " })(JSON.parse(\"") catch return false;
    appendJsonEscaped(alloc, *expr, ax) catch return false;
    expr.appendSlice(alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_accessibility_live_select] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "option-selectedness-and-a-selects-value-follow-live-state-not-the-selected-attribute")) {
        let ok = client.setContent(PAGE_HTML);
        const sort_id = if (ok) backendOf(*client, alloc, "#s") else 0;
        const plain_id = if (ok) backendOf(*client, alloc, "#p") else 0;
        if (sort_id <= 0 || plain_id <= 0) ok = false;

        if (ok) {
            let js_buf: [768]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value)).sort();" ++
                "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
                "return JSON.stringify(sel) === JSON.stringify(['Announcement date', 'First x', 'Green', 'Plain one'])" ++
                "  && val({d}) === 'Announcement date' && val({d}) === 'Plain one';",
                .{ sort_id, plain_id },
            ) catch "return false;";
            ok = ok && evalWithAx(*client, alloc, js);
        }

        if (ok) {
            ok = ok && client.evalTrue("(document.getElementById('s').value = 'sub', true)");
            let js_buf: [512]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
                "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
                "return sel.includes('Submission date') && !sel.includes('Announcement date') && val({d}) === 'Submission date';",
                .{sort_id},
            ) catch "return false;";
            ok = ok && evalWithAx(*client, alloc, js);
        }

        if (ok) {
            ok = ok && client.evalTrue("(document.getElementById('s').selectedIndex = -1, true)");
            let js_buf: [512]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
                "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
                "return !sel.includes('Submission date') && !sel.includes('Announcement date') && val({d}) === undefined;",
                .{sort_id},
            ) catch "return false;";
            ok = ok && evalWithAx(*client, alloc, js);
        }

        if (ok) {
            ok = ok && client.evalTrue("(document.getElementById('m').options[0].selected = true, document.getElementById('d').selectedIndex = 1, true)");
            ok = ok && evalWithAx(*client, alloc,
                "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
                "return sel.includes('Red') && sel.includes('Green') && sel.includes('Second x') && !sel.includes('Blue') && !sel.includes('First x');"
            );
        }

        if (ok) {
            ok = ok && client.evalTrue("(document.getElementById('f').reset(), true)");
            ok = ok && evalWithAx(*client, alloc,
                "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value)).sort();" ++
                "return JSON.stringify(sel) === JSON.stringify(['Announcement date', 'First x', 'Green', 'Plain one']);"
            );
        }

        checkCase(
            "e2e_accessibility_live_select",
            *passed,
            *failed,
            "option-selectedness-and-a-selects-value-follow-live-state-not-the-selected-attribute",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "options-the-author-hid-with-display-none-are-not-pickable-a-selects-others-are")) {
        let ok = client.setContent(HIDDEN_OPTIONS_HTML);
        if (ok) {
            ok = ok && client.evalTrue("(document.getElementById('later').style.display = 'none', true)");
        }
        if (ok) {
            ok = ok && evalWithAx(*client, alloc,
                "const names = nodes.filter((n) => !n.ignored && n.role?.value === 'option').map((n) => String(n.name?.value)).sort();" ++
                "return JSON.stringify(names) === JSON.stringify(['Group shown', 'List shown', 'Menu shown', 'Multi shown']);"
            );
        }
        checkCase(
            "e2e_accessibility_live_select",
            *passed,
            *failed,
            "options-the-author-hid-with-display-none-are-not-pickable-a-selects-others-are",
            ok,
        );
    }

    std.debug.print("[e2e_accessibility_live_select] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
