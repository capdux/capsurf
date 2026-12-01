import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
} from "./batch19_helpers";

const HTML_A11Y =
    "<!doctype html><html><head><meta charset=\"utf-8\"><title>a11y</title></head><body>" ++
    "<header><h1>Site Title</h1></header>" ++
    "<nav aria-label=\"Primary\"><ul><li><a href=\"/home\">Home</a></li><li><a href=\"/about\" aria-label=\"About us\">About</a></li></ul></nav>" ++
    "<main><h2 id=\"form-heading\">Sign up</h2>" ++
    "<form aria-labelledby=\"form-heading\">" ++
    "<label for=\"email\">Email address</label><input id=\"email\" type=\"email\" required placeholder=\"you@example.com\">" ++
    "<label for=\"pw\">Password</label><input id=\"pw\" type=\"password\" required>" ++
    "<label><input type=\"checkbox\" name=\"tos\"> Accept terms</label>" ++
    "<fieldset><legend>Plan</legend><label><input type=\"radio\" name=\"plan\" value=\"free\" checked>Free</label><label><input type=\"radio\" name=\"plan\" value=\"pro\">Pro</label></fieldset>" ++
    "<input type=\"range\" name=\"vol\" min=\"0\" max=\"10\" value=\"5\">" ++
    "<button type=\"submit\">Create account</button><button type=\"button\" disabled>Cancel</button>" ++
    "</form>" ++
    "<section aria-label=\"Gallery\"><img src=\"/x.png\" alt=\"A puppy\"><img src=\"/y.png\" alt=\"\"><button aria-pressed=\"false\" aria-label=\"Like\"><img src=\"/heart.png\" alt=\"\"></button></section>" ++
    "<div role=\"alert\" id=\"err\">Something went wrong</div>" ++
    "<div aria-describedby=\"err\"><button>Retry</button></div>" ++
    "</main><footer><p>Footer text</p></footer></body></html>";

const HTML_PARITY =
    "<!doctype html><html><head><meta charset=\"utf-8\"><title>a11y parity</title></head><body>" ++
    "<div id=\"gone\" style=\"display:none\"><button>never-emitted-1</button><a href=\"/x\">never-emitted-2</a><p>never-emitted-3</p></div>" ++
    "<div id=\"invis\" style=\"visibility:hidden\"><button>also-hidden</button><button id=\"reshown\" style=\"visibility:visible\">climbs-back</button></div>" ++
    "<table id=\"layout\"><tr><td>layout-cell-a</td><td>layout-cell-b</td></tr></table>" ++
    "<table id=\"data\"><caption>Quarterly</caption><tr><th scope=\"col\">Q</th><th scope=\"col\">Revenue</th></tr><tr><td>Q1</td><td>100</td></tr></table>" ++
    "<div id=\"ah\" aria-hidden=\"true\"><button id=\"ah-child\">inherited-hidden</button></div>" ++
    "<button id=\"pop\" aria-haspopup=\"true\">Open menu</button>" ++
    "<button id=\"pop-listbox\" aria-haspopup=\"listbox\">Choose</button>" ++
    "<div id=\"plain\"><span id=\"plainspan\">generic text</span></div>" ++
    "<p id=\"para\">   <span>real text</span>   </p>" ++
    "<a id=\"rel\" href=\"/relative/path?q=1\">Relative link</a>" ++
    "<a id=\"akey\" href=\"/shortcut\" accesskey=\"k\">Shortcut link</a>" ++
    "<img id=\"relimg\" src=\"/img/logo.png\" alt=\"Logo\">" ++
    "<ul><li id=\"outer\">Outer item<ul><li id=\"inner\">Inner item</li></ul></li></ul>" ++
    "<div id=\"tabdiv\" tabindex=\"0\">Focusable div</div>" ++
    "<button id=\"offbtn\" disabled>Disabled button</button>" ++
    "</body></html>";

struct A11yServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn a11yServerThread(ctx: *A11yServerCtx) {
    let req_buf: [2048]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 64) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];
        const body = if (std.mem.indexOf(u8, req, "accessibility-parity.html") != null) HTML_PARITY else HTML_A11Y;
        let hdr_buf: [256]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
            .{body.len},
        ) catch "";
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, body);
        closeFd(cfd);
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

fn evalWithJsonData(client: *CdpClient, alloc: std.mem.Allocator, cdp_reply: []const u8, js_fn_body: []const u8): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(alloc);
    expr.appendSlice(alloc, "((reply) => { const result = reply.result || {}; const nodes = result.nodes || []; ") catch return false;
    expr.appendSlice(alloc, js_fn_body) catch return false;
    expr.appendSlice(alloc, " })(JSON.parse(\"") catch return false;
    appendJsonEscaped(alloc, *expr, cdp_reply) catch return false;
    expr.appendSlice(alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

fn sendAndFree(client: *CdpClient, alloc: std.mem.Allocator, method: []const u8, params: []const u8): bool {
    const send_fn = CdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    defer alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn querySelectorId(client: *CdpClient, alloc: std.mem.Allocator, root_id: i64, selector: []const u8): i64 {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&params_buf, "{{\"nodeId\":{d},\"selector\":\"{s}\"}}", .{ root_id, selector }) catch return 0;
    const res = client.send("DOM.querySelector", params) catch return 0;
    defer alloc.free(res);
    return extractJsonInt(res, "nodeId") orelse 0;
}

fn getDocRootId(client: *CdpClient, alloc: std.mem.Allocator): i64 {
    const res = client.send("DOM.getDocument", "{}") catch return 0;
    defer alloc.free(res);
    return extractJsonInt(res, "nodeId") orelse 0;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20462;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_accessibility] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = A11yServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, a11yServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_accessibility] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const a11y_url = "http://127.0.0.1:20462/__fixtures/accessibility.html";
    const parity_url = "http://127.0.0.1:20462/__fixtures/accessibility-parity.html";

    if (shouldRunCase(case_filter, "accessibility-getfullaxtree-exposes-role-name-for-landmarks-and-controls")) {
        let ok = client.navigate(a11y_url) && sendAndFree(*client, alloc, "Accessibility.enable", "{}");
        if (ok) {
            if (ax := client.send("Accessibility.getFullAXTree", "{}") catch null) {
                defer alloc.free(ax);
                ok = evalWithJsonData(*client, alloc, ax,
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
                    "return byRole('alert').length === 1;"
                );
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getfullaxtree-exposes-role-name-for-landmarks-and-controls",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-queryaxtree-filters-by-role-and-accessible-name")) {
        let ok = client.navigate(a11y_url) && sendAndFree(*client, alloc, "Accessibility.enable", "{}");
        if (ok) {
            if (r1 := client.send("Accessibility.queryAXTree", "{\"role\":\"button\"}") catch null) {
                defer alloc.free(r1);
                ok = ok && evalWithJsonData(*client, alloc, r1,
                    "const names = nodes.map((n) => n.name?.value ?? '');" ++
                    "return ['Create account', 'Cancel', 'Like', 'Retry'].every((x) => names.includes(x));"
                );
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (r2 := client.send("Accessibility.queryAXTree", "{\"accessibleName\":\"Sign up\"}") catch null) {
                defer alloc.free(r2);
                ok = ok && evalWithJsonData(*client, alloc, r2,
                    "if (nodes.length < 1) return false;" ++
                    "const roles = new Set(nodes.map((n) => n.role?.value));" ++
                    "return roles.has('form') || roles.has('heading');"
                );
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-queryaxtree-filters-by-role-and-accessible-name",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-getpartialaxtree-on-an-ignored-element-surfaces-ignoredreasons")) {
        let ok = client.setContent("<!doctype html><div id=x style='display:none'>hidden</div><div id=y>bare</div>");
        const root_id = if (ok) getDocRootId(*client, alloc) else 0;
        const hidden_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#x") else 0;
        const bare_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#y") else 0;
        if (hidden_id <= 0 || bare_id <= 0) ok = false;

        if (ok) {
            let p1_buf: [128]u8 = undefined;
            const p1 = std.fmt.bufPrint(&p1_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{hidden_id}) catch "";
            if (res1 := client.send("Accessibility.getPartialAXTree", p1) catch null) {
                defer alloc.free(res1);
                let js_buf: [256]u8 = undefined;
                const js = std.fmt.bufPrint(
                    &js_buf,
                    "const s = nodes.find((n) => n.backendDOMNodeId === {d}); return !!s && s.ignored === true && (s.ignoredReasons ?? []).some((r) => r.name === 'notRendered');",
                    .{hidden_id},
                ) catch "return false;";
                ok = ok && evalWithJsonData(*client, alloc, res1, js);
            } else {
                ok = false;
            }
        }
        if (ok) {
            let p2_buf: [128]u8 = undefined;
            const p2 = std.fmt.bufPrint(&p2_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{bare_id}) catch "";
            if (res2 := client.send("Accessibility.getPartialAXTree", p2) catch null) {
                defer alloc.free(res2);
                let js_buf: [256]u8 = undefined;
                const js = std.fmt.bufPrint(
                    &js_buf,
                    "const s = nodes.find((n) => n.backendDOMNodeId === {d}); return !!s && s.ignored === false && s.role?.value === 'generic';",
                    .{bare_id},
                ) catch "return false;";
                ok = ok && evalWithJsonData(*client, alloc, res2, js);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getpartialaxtree-on-an-ignored-element-surfaces-ignoredreasons",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-getpartialaxtree-returns-subtree-ancestors")) {
        let ok = client.navigate(a11y_url) && sendAndFree(*client, alloc, "Accessibility.enable", "{}");
        const root_id = if (ok) getDocRootId(*client, alloc) else 0;
        const form_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "form") else 0;
        if (form_id <= 0) ok = false;

        if (ok) {
            let p_buf: [128]u8 = undefined;
            const p = std.fmt.bufPrint(&p_buf, "{{\"backendNodeId\":{d},\"fetchRelatives\":true}}", .{form_id}) catch "";
            if (res := client.send("Accessibility.getPartialAXTree", p) catch null) {
                defer alloc.free(res);
                ok = evalWithJsonData(*client, alloc, res,
                    "const roles = nodes.map((n) => n.role?.value);" ++
                    "return ['form', 'textbox', 'button', 'checkbox', 'radio', 'slider', 'main', 'RootWebArea'].every((r) => roles.includes(r));"
                );
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getpartialaxtree-returns-subtree-ancestors",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-getfullaxtree-matches-chromes-ignored-pruned-tree-shape")) {
        let ok = client.navigate(parity_url) && sendAndFree(*client, alloc, "Accessibility.enable", "{}");
        if (ok) {
            if (ax := client.send("Accessibility.getFullAXTree", "{}") catch null) {
                defer alloc.free(ax);
                ok = evalWithJsonData(*client, alloc, ax,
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
                    "return nodes.some((n) => reasons(n).includes('uninteresting'));"
                );
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getfullaxtree-matches-chromes-ignored-pruned-tree-shape",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-getfullaxtree-computes-url-focusable-level-and-keyshortcuts")) {
        let ok = client.navigate(parity_url) && sendAndFree(*client, alloc, "Accessibility.enable", "{}");
        const root_id = if (ok) getDocRootId(*client, alloc) else 0;
        const outer_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#outer") else 0;
        const inner_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#inner") else 0;
        const tabdiv_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#tabdiv") else 0;
        const offbtn_id = if (root_id > 0) querySelectorId(*client, alloc, root_id, "#offbtn") else 0;
        if (outer_id <= 0 || inner_id <= 0 || tabdiv_id <= 0 || offbtn_id <= 0) ok = false;

        if (ok) {
            if (ax := client.send("Accessibility.getFullAXTree", "{}") catch null) {
                defer alloc.free(ax);
                let js_buf: [1536]u8 = undefined;
                const js = std.fmt.bufPrint(
                    &js_buf,
                    "const prop = (n, nm) => n?.properties?.find((p) => p.name === nm)?.value?.value;" ++
                    "const named = (nm) => nodes.find((n) => !n.ignored && n.name?.value === nm);" ++
                    "const byId = (id) => nodes.find((n) => n.backendDOMNodeId === id);" ++
                    "const root = nodes.find((n) => n.role?.value === 'RootWebArea');" ++
                    "if (prop(root, 'url') !== '{s}') return false;" ++
                    "if (prop(named('Relative link'), 'url') !== 'http://127.0.0.1:20462/relative/path?q=1') return false;" ++
                    "if (prop(named('Logo'), 'url') !== 'http://127.0.0.1:20462/img/logo.png') return false;" ++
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
                ok = evalWithJsonData(*client, alloc, ax, js);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getfullaxtree-computes-url-focusable-level-and-keyshortcuts",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "accessibility-getfullaxtree-reports-live-value-checked-not-attributes")) {
        let ok = client.navigate(a11y_url);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  document.querySelector('#email').value = 'typed@example.com';" ++
                "  document.querySelector('input[name=\"tos\"]').checked = true;" ++
                "  document.querySelector('input[value=\"pro\"]').checked = true;" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            if (ax := client.send("Accessibility.getFullAXTree", "{}") catch null) {
                defer alloc.free(ax);
                ok = evalWithJsonData(*client, alloc, ax,
                    "const ctl = (r, nm) => nodes.find((n) => !n.ignored && n.role?.value === r && n.name?.value === nm);" ++
                    "const chk = (n) => n?.properties?.find((p) => p.name === 'checked')?.value?.value;" ++
                    "return ctl('textbox', 'Email address')?.value?.value === 'typed@example.com'" ++
                    "  && chk(ctl('checkbox', 'Accept terms')) === 'true'" ++
                    "  && chk(ctl('radio', 'Pro')) === 'true'" ++
                    "  && chk(ctl('radio', 'Free')) === 'false';"
                );
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_accessibility",
            *passed,
            *failed,
            "accessibility-getfullaxtree-reports-live-value-checked-not-attributes",
            ok,
        );
    }

    std.debug.print("[e2e_accessibility] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
