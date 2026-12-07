// test/e2e/cp/test_direct_cdp_e2e_batch17.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 17 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

fn appendJsonEscaped(alloc: std.mem.Allocator, out: *std.ArrayList(u8), s: []const u8)! {
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            out.appendSlice(alloc, "\\\"")?;
        } else if (c == '\\') {
            out.appendSlice(alloc, "\\\\")?;
        } else if (c == '\n') {
            out.appendSlice(alloc, "\\n")?;
        } else if (c == '\r') {
            out.appendSlice(alloc, "\\r")?;
        } else if (c == '\t') {
            out.appendSlice(alloc, "\\t")?;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            out.appendSlice(alloc, esc[0..])?;
        } else {
            out.append(alloc, c)?;
        }
    }
}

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

fn sendAndFree(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn getDocRootId(client: *DirectCdpClient): i64 {
    const res = client.send("DOM.getDocument", "{}") catch return 0;
    defer client.alloc.free(res);
    return extractJsonInt(res, "nodeId") orelse 0;
}

fn querySelectorId(client: *DirectCdpClient, root_id: i64, selector: []const u8): i64 {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return 0;
    const res = client.send("DOM.querySelector", params) catch return 0;
    defer client.alloc.free(res);
    return extractJsonInt(res, "nodeId") orelse 0;
}

fn backendOf(client: *DirectCdpClient, selector: []const u8): i64 {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch return 0;
    defer client.alloc.free(doc_res);
    const root_id = extractJsonInt(doc_res, "nodeId") orelse return 0;

    const nid = querySelectorId(client, root_id, selector);
    if (nid <= 0) return 0;

    let d_buf: [128]u8 = undefined;
    const d_params = std.fmt.bufPrint(&d_buf, "{{\"nodeId\":{d}}}", .{nid}) catch return nid;
    const d_res = client.send("DOM.describeNode", d_params) catch return nid;
    defer client.alloc.free(d_res);
    return extractJsonInt(d_res, "backendNodeId") orelse nid;
}

fn evalWithAxData(client: *DirectCdpClient, cdp_reply: []const u8, js_fn_body: []const u8): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(
        client.alloc,
        "((reply) => { const nodes = reply.nodes || (reply.result && reply.result.nodes) || []; ",
    ) catch return false;
    expr.appendSlice(client.alloc, js_fn_body) catch return false;
    expr.appendSlice(client.alloc, " })(JSON.parse(\"") catch return false;
    appendJsonEscaped(client.alloc, *expr, cdp_reply) catch return false;
    expr.appendSlice(client.alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

fn evalWithAx(client: *DirectCdpClient, js_fn_body: []const u8): bool {
    const ax = client.send("Accessibility.getFullAXTree", "{}") catch return false;
    defer client.alloc.free(ax);
    return evalWithAxData(client, ax, js_fn_body);
}

// 1. data-transfer-items-add
fn runDataTransferItemsAdd(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var dt = new DataTransfer();" ++
        "    var file = new File([\"x\"], \"a.txt\", { type: \"text/plain\" });" ++
        "    dt.items.add(\"text\", \"text/plain\");" ++
        "    dt.items.add(file);" ++
        "    dt.items.add(file, \"text/x-file\");" ++
        "    var thrown = [];" ++
        "    [\"text\", {}, null, 1].forEach(function (value) {" ++
        "      try { dt.items.add(value); thrown.push(\"none\"); } catch (e) { thrown.push(e.name); }" ++
        "    });" ++
        "    globalThis.__addReport = JSON.stringify({" ++
        "      thrown: thrown," ++
        "      length: dt.items.length," ++
        "      items: Array.from(dt.items, function (item) { return [item.kind, item.type]; })," ++
        "      files: Array.from(dt.files, function (f) { return f instanceof File && f.name; })" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__addReport) return false;" ++
            "const r = JSON.parse(globalThis.__addReport);" ++
            "return JSON.stringify(r) === JSON.stringify({" ++
            "  thrown: ['TypeError', 'TypeError', 'TypeError', 'TypeError']," ++
            "  length: 3," ++
            "  items: [['string', 'text/plain'], ['file', 'text/plain'], ['string', 'text/x-file']]," ++
            "  files: ['a.txt']" ++
            "});" ++
            "})()",
        );
    }
    recordCase(res, "data-transfer-items-add", ok);
}

// 2. document-created-legacy-members
fn runDocumentCreatedLegacyMembers(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var doc = document.implementation.createHTMLDocument(\"t\");" ++
        "    doc.body.setAttribute(\"link\", \"red\");" ++
        "    doc.bgColor = \"blue\";" ++
        "    globalThis.__createdReport = JSON.stringify({" ++
        "      colors: [doc.linkColor, doc.body.getAttribute(\"bgcolor\"), doc.fgColor]," ++
        "      lastModified: /^\\d\\d\\/\\d\\d\\/\\d\\d\\d\\d \\d\\d:\\d\\d:\\d\\d$/.test(doc.lastModified)" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__createdReport) return false;" ++
            "const r = JSON.parse(globalThis.__createdReport);" ++
            "return JSON.stringify(r) === JSON.stringify({ colors: ['red', 'blue', ''], lastModified: true });" ++
            "})()",
        );
    }
    recordCase(res, "document-created-legacy-members", ok);
}

// 3. document-legacy-members
fn runDocumentLegacyMembers(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    document.designMode = \"on\";" ++
        "    globalThis.__docReport = JSON.stringify({" ++
        "      designMode: document.designMode," ++
        "      lastModified: /^\\d\\d\\/\\d\\d\\/\\d\\d\\d\\d \\d\\d:\\d\\d:\\d\\d$/.test(document.lastModified)," ++
        "      fullscreen: [document.fullscreenEnabled, document.fullscreenElement," ++
        "        document.exitFullscreen() instanceof Promise]," ++
        "      legacy: [typeof document.clear, document.clear(), document.captureEvents()," ++
        "        document.releaseEvents()]," ++
        "      all: typeof document.all" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__docReport) return false;" ++
            "const r = JSON.parse(globalThis.__docReport);" ++
            "return JSON.stringify(r) === JSON.stringify({" ++
            "  designMode: 'off'," ++
            "  lastModified: true," ++
            "  fullscreen: [false, null, true]," ++
            "  legacy: ['function', null, null, null]," ++
            "  all: 'undefined'" ++
            "});" ++
            "})()",
        );
    }
    recordCase(res, "document-legacy-members", ok);
}

// 4. document-title-svg
fn runDocumentTitleSvg(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent(
        "<!doctype html><head><title>Real title</title></head><body>" ++
        "<div id=box></div><svg><title>Icon</title></svg>" ++
        "<script>document.getElementById(\"box\").appendChild(document.querySelector(\"head > title\"));</script>",
    );
    if (ok1) {
        ok1 = client.evalTrue("document.title === 'Real title'");
    }
    if (ok1) {
        ok1 = client.evalTrue(
            "(function(){" ++
            "document.title = 'Renamed';" ++
            "return document.title === 'Renamed' && document.querySelector('svg title')?.textContent === 'Icon';" ++
            "})()",
        );
    }

    let ok2 = client.navigate(
        "data:image/svg+xml;charset=utf-8,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2210%22%20height%3D%2210%22%3E%3Ctitle%3ELogo%3C%2Ftitle%3E%3Crect%20width%3D%2210%22%20height%3D%2210%22%2F%3E%3C%2Fsvg%3E",
    );
    if (ok2) {
        ok2 = client.evalTrue(
            "(function(){" ++
            "if (document.title !== 'Logo') return false;" ++
            "const parsed = new DOMParser().parseFromString(" ++
            "  '<svg xmlns=\"http://www.w3.org/2000/svg\"><title>Parsed</title></svg>'," ++
            "  'image/svg+xml'" ++
            ").title;" ++
            "return parsed === 'Parsed';" ++
            "})()",
        );
    }

    recordCase(res, "document-title-svg", ok1 && ok2);
}

// 5. accessibility
fn runAccessibility(client: *DirectCdpClient, res: *SuiteResult) {
    const a11y_url = "https://ks.invalid/__fixtures/accessibility.html";
    const parity_url = "https://ks.invalid/__fixtures/accessibility-parity.html";

    // Case 5.1: getFullAXTree exposes role + name for landmarks and controls
    let ok1 = client.navigate(a11y_url) && sendAndFree(client, "Accessibility.enable", "{}");
    if (ok1) {
        if (ax := client.send("Accessibility.getFullAXTree", "{}") catch null) {
            defer client.alloc.free(ax);
            ok1 = evalWithAxData(
                client,
                ax,
                "const byRole = (r) => nodes.filter((n) => !n.ignored && n.role?.value === r);" ++
                "const byName = (nm) => nodes.find((n) => !n.ignored && n.name?.value === nm);" ++
                "const roots = nodes.filter((n) => n.role?.value === 'RootWebArea');" ++
                "if (roots.length !== 1) return false;" ++
                "if (byRole('banner').length !== 1 || byRole('navigation').length !== 1 || byRole('main').length !== 1 || byRole('contentinfo').length !== 1) return false;" ++
                "const h1 = nodes.find((n) => n.role?.value === 'heading' && n.name?.value === 'Site Title');" ++
                "if (!h1 || h1.properties?.find((p) => p.name === 'level')?.value?.value !== 1) return false;" ++
                "if (!byName('About us') || !byName('Home')) return false;" ++
                "const form = byRole('form')[0];" ++
                "if (form?.name?.value !== 'Sign up') return false;" ++
                "const email = nodes.find((n) => n.role?.value === 'textbox' && n.name?.value === 'Email address');" ++
                "if (!email || !email.properties?.some((p) => p.name === 'required' && p.value?.value === true)) return false;" ++
                "const pw = nodes.find((n) => n.role?.value === 'textbox' && n.name?.value === 'Password');" ++
                "if (!pw) return false;" ++
                "const freeRadio = nodes.find((n) => n.role?.value === 'radio' && n.name?.value === 'Free');" ++
                "const proRadio = nodes.find((n) => n.role?.value === 'radio' && n.name?.value === 'Pro');" ++
                "if (freeRadio?.properties?.find((p) => p.name === 'checked')?.value?.value !== 'true') return false;" ++
                "if (proRadio?.properties?.find((p) => p.name === 'checked')?.value?.value !== 'false') return false;" ++
                "const slider = byRole('slider')[0];" ++
                "if (!slider) return false;" ++
                "if (slider.properties?.find((p) => p.name === 'valuemin')?.value?.value !== 0) return false;" ++
                "if (slider.properties?.find((p) => p.name === 'valuemax')?.value?.value !== 10) return false;" ++
                "if (slider.properties?.find((p) => p.name === 'valuenow')?.value?.value !== 5) return false;" ++
                "const cancel = nodes.find((n) => n.role?.value === 'button' && n.name?.value === 'Cancel');" ++
                "if (!cancel?.properties?.some((p) => p.name === 'disabled' && p.value?.value === true)) return false;" ++
                "const like = nodes.find((n) => n.role?.value === 'button' && n.name?.value === 'Like');" ++
                "if (like?.properties?.find((p) => p.name === 'pressed')?.value?.value !== 'false') return false;" ++
                "const pres = nodes.filter((n) => n.ignoredReasons?.some((r) => r.name === 'presentationalRole'));" ++
                "if (pres.length === 0 || !pres.every((n) => n.ignored && n.role?.value === 'none')) return false;" ++
                "return byRole('alert').length === 1;",
            );
        } else {
            ok1 = false;
        }
    }

    // Case 5.2: queryAXTree filters by role and accessible name
    let ok2 = client.navigate(a11y_url) && sendAndFree(client, "Accessibility.enable", "{}");
    if (ok2) {
        if (r1 := client.send("Accessibility.queryAXTree", "{\"role\":\"button\"}") catch null) {
            defer client.alloc.free(r1);
            ok2 = evalWithAxData(
                client,
                r1,
                "const names = nodes.map((n) => n.name?.value ?? '');" ++
                "return ['Create account', 'Cancel', 'Like', 'Retry'].every((x) => names.includes(x));",
            );
        } else {
            ok2 = false;
        }
    }
    if (ok2) {
        if (r2 := client.send("Accessibility.queryAXTree", "{\"accessibleName\":\"Sign up\"}") catch null) {
            defer client.alloc.free(r2);
            ok2 = evalWithAxData(
                client,
                r2,
                "if (nodes.length < 1) return false;" ++
                "const roles = new Set(nodes.map((n) => n.role?.value));" ++
                "return roles.has('form') || roles.has('heading');",
            );
        } else {
            ok2 = false;
        }
    }

    // Case 5.3: getPartialAXTree on an ignored element surfaces ignoredReasons
    let ok3 = client.setContent(
        "<!doctype html><div id=x style='display:none'>hidden</div><div id=y>bare</div>",
    );
    const root3 = if (ok3) getDocRootId(client) else 0;
    const hidden_id = if (root3 > 0) querySelectorId(client, root3, "#x") else 0;
    const bare_id = if (root3 > 0) querySelectorId(client, root3, "#y") else 0;
    if (hidden_id <= 0 || bare_id <= 0) ok3 = false;
    if (ok3) {
        let p1_buf: [128]u8 = undefined;
        const p1 = std.fmt.bufPrint(&p1_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{hidden_id}) catch "";
        if (res1 := client.send("Accessibility.getPartialAXTree", p1) catch null) {
            defer client.alloc.free(res1);
            let js_buf: [256]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const s = nodes.find((n) => n.backendDOMNodeId === {d}); return !!s && s.ignored === true && (s.ignoredReasons ?? []).map((r) => r.name).includes('notRendered');",
                .{hidden_id},
            ) catch "return false;";
            ok3 = evalWithAxData(client, res1, js);
        } else {
            ok3 = false;
        }
    }
    if (ok3) {
        let p2_buf: [128]u8 = undefined;
        const p2 = std.fmt.bufPrint(&p2_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{bare_id}) catch "";
        if (res2 := client.send("Accessibility.getPartialAXTree", p2) catch null) {
            defer client.alloc.free(res2);
            let js_buf: [256]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const s = nodes.find((n) => n.backendDOMNodeId === {d}); return !!s && s.ignored === false && s.role?.value === 'generic';",
                .{bare_id},
            ) catch "return false;";
            ok3 = evalWithAxData(client, res2, js);
        } else {
            ok3 = false;
        }
    }

    // Case 5.4: getPartialAXTree returns subtree + ancestors
    let ok4 = client.navigate(a11y_url) && sendAndFree(client, "Accessibility.enable", "{}");
    const root4 = if (ok4) getDocRootId(client) else 0;
    const form_id = if (root4 > 0) querySelectorId(client, root4, "form") else 0;
    if (form_id <= 0) ok4 = false;
    if (ok4) {
        let p_buf: [128]u8 = undefined;
        const p = std.fmt.bufPrint(&p_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{form_id}) catch "";
        if (ax4 := client.send("Accessibility.getPartialAXTree", p) catch null) {
            defer client.alloc.free(ax4);
            ok4 = evalWithAxData(
                client,
                ax4,
                "const roles = nodes.map((n) => n.role?.value);" ++
                "return ['form', 'textbox', 'button', 'checkbox', 'radio', 'slider', 'main', 'RootWebArea'].every((r) => roles.includes(r));",
            );
        } else {
            ok4 = false;
        }
    }

    // Case 5.5: getFullAXTree matches Chrome's ignored/pruned tree shape
    let ok5 = client.navigate(parity_url) && sendAndFree(client, "Accessibility.enable", "{}");
    if (ok5) {
        if (ax5 := client.send("Accessibility.getFullAXTree", "{}") catch null) {
            defer client.alloc.free(ax5);
            ok5 = evalWithAxData(
                client,
                ax5,
                "const reasons = (n) => (n?.ignoredReasons ?? []).map((r) => r.name);" ++
                "const byRole = (r) => nodes.filter((n) => !n.ignored && n.role?.value === r);" ++
                "const names = nodes.filter((n) => !n.ignored).map((n) => n.name?.value ?? '');" ++
                "const texts = nodes.filter((n) => !n.ignored && n.role?.value === 'StaticText').map((n) => String(n.name?.value ?? ''));" ++
                "const ignored = nodes.filter((n) => n.ignored);" ++
                "if (ignored.length === 0) return false;" ++
                "for (const n of ignored) { if (n.role?.value !== 'none' || n.name !== undefined || n.properties !== undefined) return false; }" ++
                "if (!nodes.find((n) => reasons(n).includes('notRendered'))) return false;" ++
                "if (names.includes('never-emitted-1') || names.includes('never-emitted-2') || texts.join(' ').includes('never-emitted-3')) return false;" ++
                "if (!names.includes('climbs-back') || names.includes('also-hidden')) return false;" ++
                "const pres = nodes.filter((n) => reasons(n).includes('presentationalRole'));" ++
                "if (pres.length === 0 || !texts.join(' ').includes('layout-cell-a')) return false;" ++
                "if (byRole('table').length !== 1 || (byRole('columnheader').length + byRole('cell').length) === 0) return false;" ++
                "if (!nodes.find((n) => reasons(n).includes('ariaHiddenElement'))) return false;" ++
                "if (names.includes('inherited-hidden')) return false;" ++
                "const pop = nodes.find((n) => !n.ignored && n.name?.value === 'Open menu');" ++
                "if (pop?.properties?.find((p) => p.name === 'hasPopup')?.value?.value !== 'menu') return false;" ++
                "const popLb = nodes.find((n) => !n.ignored && n.name?.value === 'Choose');" ++
                "if (popLb?.properties?.find((p) => p.name === 'hasPopup')?.value?.value !== 'listbox') return false;" ++
                "if (byRole('generic').length === 0) return false;" ++
                "if (!texts.includes('generic text') || !texts.includes('real text')) return false;" ++
                "if (texts.some((t) => t.trim() === '')) return false;" ++
                "return nodes.some((n) => reasons(n).includes('uninteresting'));",
            );
        } else {
            ok5 = false;
        }
    }

    // Case 5.6: getFullAXTree computes url, focusable, level and keyshortcuts
    let ok6 = client.navigate(parity_url) && sendAndFree(client, "Accessibility.enable", "{}");
    const root6 = if (ok6) getDocRootId(client) else 0;
    const outer_id = if (root6 > 0) querySelectorId(client, root6, "#outer") else 0;
    const inner_id = if (root6 > 0) querySelectorId(client, root6, "#inner") else 0;
    const tabdiv_id = if (root6 > 0) querySelectorId(client, root6, "#tabdiv") else 0;
    const offbtn_id = if (root6 > 0) querySelectorId(client, root6, "#offbtn") else 0;
    if (outer_id <= 0 || inner_id <= 0 || tabdiv_id <= 0 || offbtn_id <= 0) ok6 = false;
    if (ok6) {
        if (ax6 := client.send("Accessibility.getFullAXTree", "{}") catch null) {
            defer client.alloc.free(ax6);
            let js_buf: [1536]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "const prop = (n, nm) => n?.properties?.find((p) => p.name === nm)?.value?.value;" ++
                "const named = (nm) => nodes.find((n) => !n.ignored && n.name?.value === nm);" ++
                "const byId = (id) => nodes.find((n) => n.backendDOMNodeId === id);" ++
                "const root = nodes.find((n) => n.role?.value === 'RootWebArea');" ++
                "if (prop(root, 'url') !== '{s}') return false;" ++
                "if (prop(named('Relative link'), 'url') !== 'https://ks.invalid/relative/path?q=1') return false;" ++
                "if (prop(named('Logo'), 'url') !== 'https://ks.invalid/img/logo.png') return false;" ++
                "if (prop(named('Shortcut link'), 'keyshortcuts') !== 'Ctrl+Alt+k') return false;" ++
                "if (prop(byId({d}), 'level') !== 1) return false;" ++
                "if (prop(byId({d}), 'level') !== 2) return false;" ++
                "if (prop(named('Relative link'), 'focusable') !== true) return false;" ++
                "if (prop(byId({d}), 'focusable') !== true) return false;" ++
                "if (prop(byId({d}), 'focusable') !== undefined) return false;" ++
                "if (nodes.some((n) => (n.properties ?? []).some((p) => p.value?.value === false && p.name === 'focusable'))) return false;" ++
                "const pop = named('Open menu');" ++
                "return prop(pop, 'hasPopup') === 'menu' && !(pop?.properties ?? []).some((p) => p.name === 'haspopup');",
                .{ parity_url, outer_id, inner_id, tabdiv_id, offbtn_id },
            ) catch "return false;";
            ok6 = evalWithAxData(client, ax6, js);
        } else {
            ok6 = false;
        }
    }

    // Case 5.7: getFullAXTree reports live value/checked, not attributes
    let ok7 = client.navigate(a11y_url);
    if (ok7) {
        ok7 = client.evalTrue(
            "(() => {" ++
            "  document.querySelector('#email').value = 'typed@example.com';" ++
            "  document.querySelector('input[name=\"tos\"]').checked = true;" ++
            "  document.querySelector('input[value=\"pro\"]').checked = true;" ++
            "  return true;" ++
            "})()",
        );
    }
    if (ok7) {
        if (ax7 := client.send("Accessibility.getFullAXTree", "{}") catch null) {
            defer client.alloc.free(ax7);
            ok7 = evalWithAxData(
                client,
                ax7,
                "const ctl = (r, nm) => nodes.find((n) => !n.ignored && n.role?.value === r && n.name?.value === nm);" ++
                "const chk = (n) => n?.properties?.find((p) => p.name === 'checked')?.value?.value;" ++
                "return ctl('textbox', 'Email address')?.value?.value === 'typed@example.com'" ++
                "  && chk(ctl('checkbox', 'Accept terms')) === 'true'" ++
                "  && chk(ctl('radio', 'Pro')) === 'true'" ++
                "  && chk(ctl('radio', 'Free')) === 'false';",
            );
        } else {
            ok7 = false;
        }
    }

    recordCase(res, "accessibility", ok1 && ok2 && ok3 && ok4 && ok5 && ok6 && ok7);
}

// 6. accessibility-live-select
fn runAccessibilityLiveSelect(client: *DirectCdpClient, res: *SuiteResult) {
    const page_html =
        "<!doctype html><title>Sort</title>" ++
        "<form id=\"f\">" ++
        "<select id=\"s\"><option value=\"ann\" selected>Announcement date</option><option value=\"sub\">Submission date</option></select>" ++
        "<select id=\"m\" multiple><option>Red</option><option selected>Green</option><option>Blue</option></select>" ++
        "<select id=\"d\"><option value=\"x\">First x</option><option value=\"x\">Second x</option></select>" ++
        "<select id=\"p\"><option>Plain one</option><option>Plain two</option></select>" ++
        "</form>";

    let ok1 = client.setContent(page_html);
    const sort_id = if (ok1) backendOf(client, "#s") else 0;
    const plain_id = if (ok1) backendOf(client, "#p") else 0;
    if (sort_id <= 0 || plain_id <= 0) ok1 = false;

    if (ok1) {
        let js_buf: [768]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value)).sort();" ++
            "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
            "return JSON.stringify(sel) === JSON.stringify(['Announcement date', 'First x', 'Green', 'Plain one'])" ++
            "  && val({d}) === 'Announcement date' && val({d}) === 'Plain one';",
            .{ sort_id, plain_id },
        ) catch "return false;";
        ok1 = evalWithAx(client, js);
    }

    if (ok1) {
        ok1 = client.evalTrue("(document.getElementById('s').value = 'sub', true)");
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
            "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
            "return sel.includes('Submission date') && !sel.includes('Announcement date') && val({d}) === 'Submission date';",
            .{sort_id},
        ) catch "return false;";
        ok1 = ok1 && evalWithAx(client, js);
    }

    if (ok1) {
        ok1 = client.evalTrue("(document.getElementById('s').selectedIndex = -1, true)");
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
            "const val = (b) => nodes.find((n) => n.backendDOMNodeId === b)?.value?.value;" ++
            "return !sel.includes('Submission date') && !sel.includes('Announcement date') && val({d}) === undefined;",
            .{sort_id},
        ) catch "return false;";
        ok1 = ok1 && evalWithAx(client, js);
    }

    if (ok1) {
        ok1 = client.evalTrue("(document.getElementById('m').options[0].selected = true, document.getElementById('d').selectedIndex = 1, true)");
        ok1 = ok1 && evalWithAx(
            client,
            "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value));" ++
            "return sel.includes('Red') && sel.includes('Green') && sel.includes('Second x') && !sel.includes('Blue') && !sel.includes('First x');",
        );
    }

    if (ok1) {
        ok1 = client.evalTrue("(document.getElementById('f').reset(), true)");
        ok1 = ok1 && evalWithAx(
            client,
            "const sel = nodes.filter((n) => !n.ignored && n.role?.value === 'option' && n.properties?.some((p) => p.name === 'selected' && p.value?.value === true)).map((n) => String(n.name?.value)).sort();" ++
            "return JSON.stringify(sel) === JSON.stringify(['Announcement date', 'First x', 'Green', 'Plain one']);",
        );
    }

    const hidden_options =
        "<!doctype html><title>Hidden</title>" ++
        "<select id=\"menu\"><option>Menu shown</option><option style=\"display:none\">Menu inline hidden</option><option id=\"later\">Menu script hidden</option></select>" ++
        "<select id=\"grouped\"><optgroup label=\"Kept\"><option>Group shown</option></optgroup><optgroup label=\"Dropped\" style=\"display:none\"><option>Group hidden</option></optgroup></select>" ++
        "<select id=\"list\" size=\"3\"><option>List shown</option><option style=\"color:red; display: none !important\">List hidden</option></select>" ++
        "<select id=\"multi\" multiple><option>Multi shown</option><option style=\"display:none\">Multi hidden</option></select>";

    let ok2 = client.setContent(hidden_options);
    if (ok2) {
        ok2 = client.evalTrue("(document.getElementById('later').style.display = 'none', true)");
    }
    if (ok2) {
        ok2 = evalWithAx(
            client,
            "const names = nodes.filter((n) => !n.ignored && n.role?.value === 'option').map((n) => String(n.name?.value)).sort();" ++
            "return JSON.stringify(names) === JSON.stringify(['Group shown', 'List shown', 'Menu shown', 'Multi shown']);",
        );
    }

    recordCase(res, "accessibility-live-select", ok1 && ok2);
}

// 7. alert-non-throwing
fn runAlertNonThrowing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var out = { type: typeof window.alert, threw: null, returned: null };" ++
        "    try {" ++
        "      out.returned = String(alert(\"kitesurf alert probe\"));" ++
        "    } catch (e) {" ++
        "      out.threw = String((e && e.message) || e);" ++
        "    }" ++
        "    globalThis.__alertReport = JSON.stringify(out);" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__alertReport) return false;" ++
            "const r = JSON.parse(globalThis.__alertReport);" ++
            "return JSON.stringify(r) === JSON.stringify({ type: 'function', threw: null, returned: 'undefined' });" ++
            "})()",
        );
    }
    recordCase(res, "alert-non-throwing", ok);
}

// 8. attr-type-url
fn runAttrTypeUrl(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  #t {" ++
        "    --url: attr(data-u type(<url>));" ++
        "    --url-fallback: attr(data-u type(<url>), none);" ++
        "    --number: attr(data-n type(<number>));" ++
        "  }" ++
        "</style><div id=t data-u='url(\"https://example.test/a.png\")' data-n=\"3\"></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.getElementById('t');" ++
            "if (!el) return false;" ++
            "const cs = getComputedStyle(el);" ++
            "return cs.getPropertyValue('--url') === '' &&" ++
            "  cs.getPropertyValue('--url-fallback') === 'none' &&" ++
            "  cs.getPropertyValue('--number') === '3';" ++
            "})()",
        );
    }
    recordCase(res, "attr-type-url", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDataTransferItemsAdd(&client, res);
    runDocumentCreatedLegacyMembers(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDocumentLegacyMembers(&client, res);
    runDocumentTitleSvg(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAccessibility(&client, res);
    runAccessibilityLiveSelect(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAlertNonThrowing(&client, res);
    runAttrTypeUrl(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print(
        "Direct CDP E2E Batch 17 Summary (4 threads): {d} passed, {d} failed in {d}ms\n",
        .{ total_passed, total_failed, elapsed_ms },
    );
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
