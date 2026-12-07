// test/e2e/cp/test_direct_cdp_e2e_batch4.cp
// Pure CP Multi-Threaded Direct-to-Kernel CDP E2E Test Suite - Batch 4 (4 worker threads, 32MB stack each)

import { DirectCdpClient } from "./direct_cdp.cp";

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

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx = std.mem.indexOf(u8, json, key_prefix) ?? return null;
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn extractJsonString(json: []const u8, key_prefix: []const u8): ([]const u8)? {
    const idx = std.mem.indexOf(u8, json, key_prefix) ?? return null;
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len || json[i] != '"') return null;
    i += 1;
    const start = i;
    while (i < json.len && json[i] != '"') : (i += 1) {
        if (json[i] == '\\' && i + 1 < json.len) {
            i += 1;
        }
    }
    if (i >= json.len) return null;
    return json[start..i];
}

fn queryNodeId(client: *DirectCdpClient, selector: []const u8): i64? {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_id = extractJsonInt(doc_res, "\"nodeId\":") ?? return null;

    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return null;
    const q_res = client.send("DOM.querySelector", params) catch return null;
    defer client.alloc.free(q_res);
    const nid = extractJsonInt(q_res, "\"nodeId\":") ?? return null;
    if (nid <= 0) return null;
    return nid;
}

fn setControlVal(client: *DirectCdpClient, node_id: i64, val: []const u8): ([]u8)? {
    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"value\":\"{s}\"}}",
        .{ node_id, val },
    ) catch return null;
    return client.send("Kitesurf.setControlValue", params) catch return null;
}

// 1. table-collapsed-border-spans
fn runTableCollapsedBorderSpans(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(300, 300);
    let ok = client.setContent(
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "body { margin: 0; background: #fff }" ++
        "table { border-collapse: collapse; border: 2px solid #e00; table-layout: fixed; width: 200px }" ++
        "td { border: 2px solid #e00; height: 40px; padding: 0 }" ++
        "</style><table><tbody>" ++
        "<tr><td colspan=\"2\" id=\"span2\"></td></tr>" ++
        "<tr><td id=\"a\"></td><td id=\"b\"></td></tr>" ++
        "<tr><td rowspan=\"2\" id=\"tall\"></td><td id=\"b1\"></td></tr>" ++
        "<tr><td id=\"b2\"></td></tr>" ++
        "</tbody></table>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "const span2 = r('span2'), a = r('a'), b = r('b'), tall = r('tall'), b1 = r('b1'), b2 = r('b2');" ++
            "return Math.round(span2.width) === 200 && " ++
            "Math.round(a.width) === 100 && Math.round(b.width) === 100 && " ++
            "tall.height > b1.height + 20 && " ++
            "Math.round(tall.top) === Math.round(b1.top) && " ++
            "b2.top > b1.top && " ++
            "tall.bottom >= b2.bottom - 2;" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            ok = std.mem.indexOf(u8, s, "\"data\"") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    recordCase(res, "table-collapsed-border-spans", ok);
}

// 2. script-inserted-text-fonts
fn runScriptInsertedTextFonts(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<p id=en>Latin only in the markup.</p>" ++
        "<script>" ++
        "en.insertAdjacentHTML(\"afterend\", \"<p lang=ar>هذا النطاق</p><p id=zh>该域名仅用于文档示例</p>\");" ++
        "</script>",
    );
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{}") catch null;
        if (s := shot) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const faces = client.send("Kitesurf.getFontFaces", "{}") catch null;
        if (f := faces) {
            ok = std.mem.indexOf(u8, f, "\"byTarget\"") != null;
            client.alloc.free(f);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const zh = document.getElementById('zh');" ++
            "if (!zh) return false;" ++
            "const range = document.createRange();" ++
            "range.selectNodeContents(zh);" ++
            "return range.getBoundingClientRect().width >= 150;" ++
            "})()",
        );
    }
    recordCase(res, "script-inserted-text-fonts", ok);
}

// 3. kitesurf-page-ops
fn runKitesurfPageOps(client: *DirectCdpClient, res: *SuiteResult) {
    // Subcase A: Kitesurf.getPageState
    let ok = client.navigate("data:text/html,<title>State</title><p id=p>a</p>");
    if (ok) {
        const before = client.send("Kitesurf.getPageState", "{}") catch null;
        if (b := before) {
            const no_err = std.mem.indexOf(u8, b, "\"error\"") == null;
            const has_title = std.mem.indexOf(u8, b, "\"title\":\"State\"") != null;
            const has_href = std.mem.indexOf(u8, b, "\"href\":\"data:text/html") != null;
            const scroll_y = extractJsonInt(b, "\"scrollY\":") ?? -1;
            const seq_before = extractJsonInt(b, "\"seq\":") ?? -1;
            client.alloc.free(b);
            if (!no_err || !has_title || !has_href || scroll_y != 0 || seq_before < 0) {
                ok = false;
            } else {
                ok = client.evalTrue("(function(){ document.getElementById('p').append('b'); return true; })()");
                if (ok) {
                    const after = client.send("Kitesurf.getPageState", "{}") catch null;
                    if (a := after) {
                        const seq_after = extractJsonInt(a, "\"seq\":") ?? -1;
                        client.alloc.free(a);
                        ok = seq_after > seq_before;
                    } else {
                        ok = false;
                    }
                }
            }
        } else {
            ok = false;
        }
    }

    // Subcase B: Kitesurf.setControlValue
    if (ok) {
        ok = client.setContent(
            "<input id=t><input id=ro readonly value=keep><input id=off disabled>" ++
            "<select id=s><option value=a>A<option value=b>B<option value=c disabled>C</select>" ++
            "<script>" ++
            "window.events = [];" ++
            "for (const id of ['t', 's']) {" ++
            "  const el = document.getElementById(id);" ++
            "  el.addEventListener('input', (e) => events.push(id + ':input:' + e.isTrusted));" ++
            "  el.addEventListener('change', (e) => events.push(id + ':change:' + e.isTrusted));" ++
            "}" ++
            "</script>",
        );
    }
    if (ok) {
        const tid = queryNodeId(client, "#t") ?? 0;
        const sid = queryNodeId(client, "#s") ?? 0;
        const roid = queryNodeId(client, "#ro") ?? 0;
        const offid = queryNodeId(client, "#off") ?? 0;
        const nonctl_id = queryNodeId(client, "p, body") ?? 0;
        if (tid <= 0 || sid <= 0 || roid <= 0 || offid <= 0 || nonctl_id <= 0) {
            ok = false;
        } else {
            if (r1 := setControlVal(client, tid, "hello")) {
                ok = ok && std.mem.indexOf(u8, r1, "\"changed\":true") != null &&
                    std.mem.indexOf(u8, r1, "\"value\":\"hello\"") != null;
                client.alloc.free(r1);
            } else {
                ok = false;
            }
            if (r2 := setControlVal(client, sid, "b")) {
                ok = ok && std.mem.indexOf(u8, r2, "\"changed\":true") != null &&
                    std.mem.indexOf(u8, r2, "\"value\":\"b\"") != null;
                client.alloc.free(r2);
            } else {
                ok = false;
            }
            if (ok) {
                ok = client.evalTrue(
                    "window.events.join(',') === 't:input:true,t:change:true,s:input:true,s:change:true'",
                );
            }
            if (r3 := setControlVal(client, roid, "x")) {
                ok = ok && std.mem.indexOf(u8, r3, "\"changed\":false") != null &&
                    std.mem.indexOf(u8, r3, "control is read-only") != null;
                client.alloc.free(r3);
            } else {
                ok = false;
            }
            if (r4 := setControlVal(client, offid, "x")) {
                ok = ok && std.mem.indexOf(u8, r4, "\"changed\":false") != null &&
                    std.mem.indexOf(u8, r4, "control is disabled") != null;
                client.alloc.free(r4);
            } else {
                ok = false;
            }
            if (r5 := setControlVal(client, sid, "c")) {
                ok = ok && std.mem.indexOf(u8, r5, "\"changed\":false") != null &&
                    std.mem.indexOf(u8, r5, "no such option") != null;
                client.alloc.free(r5);
            } else {
                ok = false;
            }
            if (r_nonctl := setControlVal(client, nonctl_id, "x")) {
                ok = ok && std.mem.indexOf(u8, r_nonctl, "\"changed\":false") != null;
                client.alloc.free(r_nonctl);
            } else {
                ok = false;
            }
            if (r6 := setControlVal(client, -1, "x")) {
                ok = ok && std.mem.indexOf(u8, r6, "\"changed\":false") != null &&
                    std.mem.indexOf(u8, r6, "bad nodeId") != null;
                client.alloc.free(r6);
            } else {
                ok = false;
            }
        }
    }

    // Subcase C: Kitesurf.getPaintDamageSince
    if (ok) {
        ok = client.setContent(
            "<style>.on { background: rgb(200, 0, 0) }</style>" ++
            "<div id=box style=\"width:40px;height:40px\">x</div><div id=still>y</div>",
        );
    }
    if (ok) {
        if (s1 := client.send("Page.captureScreenshot", "{}") catch null) {
            client.alloc.free(s1);
        } else {
            ok = false;
        }
        if (m1 := client.send("Kitesurf.markPaintDamage", "{}") catch null) {
            client.alloc.free(m1);
        } else {
            ok = false;
        }
        if (ok) {
            ok = client.evalTrue("(function(){ document.getElementById('box').classList.add('on'); return true; })()");
        }
        if (ok) {
            if (s2 := client.send("Page.captureScreenshot", "{}") catch null) {
                client.alloc.free(s2);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const box_id = queryNodeId(client, "#box") ?? 0;
            const still_id = queryNodeId(client, "#still") ?? 0;
            let box_str_buf: [32]u8 = [0; 32];
            let still_str_buf: [32]u8 = [0; 32];
            const box_str = std.fmt.bufPrint(&box_str_buf, "{d}", .{box_id}) catch "";
            const still_str = std.fmt.bufPrint(&still_str_buf, "{d}", .{still_id}) catch "";
            if (dmg := client.send("Kitesurf.getPaintDamageSince", "{}") catch null) {
                ok = box_id > 0 && still_id > 0 &&
                    std.mem.indexOf(u8, dmg, "\"error\"") == null &&
                    std.mem.indexOf(u8, dmg, box_str) != null &&
                    std.mem.indexOf(u8, dmg, still_str) == null;
                client.alloc.free(dmg);
            } else {
                ok = false;
            }
            if (ok) {
                if (m2 := client.send("Kitesurf.markPaintDamage", "{}") catch null) {
                    client.alloc.free(m2);
                } else {
                    ok = false;
                }
            }
            if (ok) {
                ok = client.evalTrue("(function(){ document.getElementById('box').classList.remove('on'); return true; })()");
            }
            if (ok) {
                if (s3 := client.send("Page.captureScreenshot", "{}") catch null) {
                    client.alloc.free(s3);
                } else {
                    ok = false;
                }
            }
            if (ok) {
                let ex_buf: [128]u8 = [0; 128];
                const ex_params = std.fmt.bufPrint(&ex_buf, "{{\"excludeNodeId\":{d}}}", .{box_id}) catch "";
                if (ex_dmg := client.send("Kitesurf.getPaintDamageSince", ex_params) catch null) {
                    ok = std.mem.indexOf(u8, ex_dmg, box_str) == null;
                    client.alloc.free(ex_dmg);
                } else {
                    ok = false;
                }
            }
        }
    }

    recordCase(res, "kitesurf-page-ops", ok);
}

// 4. inline-metrics-regressions (strut line-height & vertical-align: top)
fn runInlineMetricsRegressions(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(800, 600);
    let ok = client.setContent(
        "<!doctype html><style>" ++
        "html, body { margin: 0 }" ++
        "#root { width: 40px; font-size: 16px; line-height: normal }" ++
        "#root > span { display: inline-block; width: 10px; height: 10px }" ++
        "</style><div id=\"root\">text<br><span id=\"box\"></span></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const box = document.getElementById('box').getBoundingClientRect();" ++
            "return Math.round(root.height) === 44 && Math.round(box.y) === 29;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { width: 40px; font-size: 16px; line-height: normal }" ++
            "canvas { width: 10px; height: 10px }" ++
            "</style><div id=\"root\">text<br><canvas id=\"box\" width=\"10\" height=\"10\"></canvas></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const box = document.getElementById('box').getBoundingClientRect();" ++
            "return Math.round(root.height) === 44 && Math.round(box.y) === 29;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "#root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style><div id=\"root\">text<br><span id=\"box\"></span></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const box = document.getElementById('box').getBoundingClientRect();" ++
            "return Math.round(root.height) === 120 && Math.round(box.y) === 86;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "canvas { width: 10px; height: 10px }" ++
            "</style><div id=\"root\">text<br><canvas id=\"box\" width=\"10\" height=\"10\"></canvas></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const box = document.getElementById('box').getBoundingClientRect();" ++
            "return Math.round(root.height) === 120 && Math.round(box.y) === 86;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "#root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style><div id=\"root\">text<br><span id=\"first\"></span><br><span id=\"second\"></span></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const first = document.getElementById('first').getBoundingClientRect();" ++
            "const second = document.getElementById('second').getBoundingClientRect();" ++
            "return Math.round(root.height) === 180 && Math.round(first.y) === 86 && Math.round(second.y) === 146;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { width: 100px; font-size: 16px; line-height: normal }" ++
            "#root > span { display: inline-block; width: 40px; height: 40px; vertical-align: top }" ++
            "</style><div id=\"root\"><span></span><span></span></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const root = document.getElementById('root').getBoundingClientRect();" ++
            "const spans = document.querySelectorAll('#root > span');" ++
            "if (spans.length !== 2) return false;" ++
            "const a = spans[0].getBoundingClientRect();" ++
            "const b = spans[1].getBoundingClientRect();" ++
            "return root.height === 40 && a.y === 0 && b.y === 0;" ++
            "})()",
        );
    }
    recordCase(res, "inline-metrics-regressions", ok);
}

// 5. text-content-memory (heldCssomText / cssomTextMutations / freed)
fn runTextContentMemory(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style id=s></style><div id=host><span>old text</span></div>" ++
        "<select id=select><option>choice</option></select>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const style = document.querySelector('#s');" ++
            "for (let i = 0; i < 60; i++) { style.textContent = '.x' + i + '{color:red}'; }" ++
            "const freedChildCount = style.childNodes.length;" ++
            "style.textContent = 'before';" ++
            "const heldText = style.firstChild;" ++
            "const host = document.querySelector('#host');" ++
            "const heldElement = host.firstChild;" ++
            "const heldDescendant = heldElement.firstChild;" ++
            "const parsed = new DOMParser().parseFromString('', 'text/html');" ++
            "const heldAdoptedText = parsed.createTextNode('adopted text');" ++
            "host.appendChild(heldAdoptedText);" ++
            "const select = document.querySelector('#select');" ++
            "const heldSelectLabel = select.lastChild;" ++
            "const cssomStyle = document.createElement('style');" ++
            "document.head.appendChild(cssomStyle);" ++
            "cssomStyle.sheet.insertRule('.held { color: red; }');" ++
            "const heldCssomText = cssomStyle.firstChild;" ++
            "const cssomTextValue = heldCssomText.textContent;" ++
            "let cssomTextMutations = 0;" ++
            "new MutationObserver((records) => { cssomTextMutations += records.length; }).observe(heldCssomText, { characterData: true });" ++
            "cssomStyle.sheet.insertRule('.second { color: blue; }');" ++
            "await Promise.resolve();" ++
            "style.textContent = 'after';" ++
            "host.innerHTML = '<b>new text</b>';" ++
            "select.remove(0);" ++
            "cssomStyle.sheet.deleteRule(1);" ++
            "cssomStyle.sheet.deleteRule(0);" ++
            "return freedChildCount === 1 && " ++
            "heldText.parentNode === null && heldText.textContent === 'before' && " ++
            "heldElement.parentNode === null && heldElement.textContent === 'old text' && " ++
            "heldDescendant.parentNode === heldElement && heldDescendant.textContent === 'old text' && " ++
            "heldAdoptedText.parentNode === null && heldAdoptedText.textContent === 'adopted text' && " ++
            "heldSelectLabel.parentNode === null && heldSelectLabel.textContent === 'choice' && " ++
            "heldCssomText.parentNode === null && " ++
            "heldCssomText.textContent === '.held { color: red; }' && " ++
            "cssomTextValue === '.held { color: red; }' && " ++
            "cssomTextMutations === 0 && " ++
            "host.innerHTML === '<b>new text</b>';" ++
            "})()",
        );
    }
    recordCase(res, "text-content-memory", ok);
}

// 6. webfont-link (inline @font-face & span geometry comparison)
fn runWebfontLink(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(800, 600);
    let ok = client.setContent(
        "<!doctype html><title>webfont link</title>" ++
        "<style>" ++
        "@font-face { font-family: 'KsLocalAlias'; src: local('DejaVu Sans'), local('Liberation Sans'), local('Arial'); font-weight: 400; }" ++
        "@font-face { font-family: 'KsLocalBold'; src: local('DejaVu Sans'), local('Liberation Sans'), local('Arial'); font-weight: 700; }" ++
        "</style>" ++
        "<body style=\"margin:20px;background:#fff\">" ++
        "<div><span id=\"small\" style=\"font: 16px KsLocalAlias, sans-serif\">Hamburgefonstiv WWII</span></div>" ++
        "<div><span id=\"large\" style=\"font: 32px KsLocalAlias, sans-serif\">Hamburgefonstiv WWII</span></div>" ++
        "<div><span id=\"bold\" style=\"font: 700 32px KsLocalBold, sans-serif\">Hamburgefonstiv WWII</span></div>" ++
        "<div><span id=\"fallback\" style=\"font: 32px sans-serif\">Hamburgefonstiv WWII</span></div>" ++
        "</body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const w = (id) => document.getElementById(id).getBoundingClientRect().width;" ++
            "const small = w('small'), large = w('large'), bold = w('bold'), fb = w('fallback');" ++
            "return small > 50 && large > small * 1.5 && bold > 100 && fb > 100 && " ++
            "document.fonts && document.fonts.size >= 0;" ++
            "})()",
        );
    }
    recordCase(res, "webfont-link", ok);
}

// 7. select-default-submit
fn runSelectDefaultSubmit(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>f</title>" ++
        "<form id=f method=GET action=\"about:blank\">" ++
        "  <input name=query value=\"quantum computing\">" ++
        "  <select id=s name=searchtype><option value=all>All<option value=title>Title</select>" ++
        "  <select name=skip><option disabled value=x>X<option value=y>Y</select>" ++
        "  <button id=go>Search</button>" ++
        "</form>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const s = document.getElementById('s');" ++
            "const entries = [...new FormData(document.getElementById('f'))].map((e) => e.join('='));" ++
            "return s.value === 'all' && s.selectedIndex === 0 && s.options[0].selected === true && " ++
            "entries.join('|') === 'query=quantum computing|searchtype=all|skip=y';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<select id=a><option>A<option selected>B</select>" ++
            "<select id=d><option>A<option selected>B</select>" ++
            "<select id=k><option>A<option selected>B<option>C</select>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const pick = (id) => { const s = document.getElementById(id); return [s.value, s.selectedIndex, ...[...s.options].map((o) => o.selected)].join(','); };" ++
            "const a = document.getElementById('a'), d = document.getElementById('d'), k = document.getElementById('k');" ++
            "a.options[0].setAttribute('selected', '');" ++
            "d.options[0].defaultSelected = true;" ++
            "k.options[0].setAttribute('selected', '');" ++
            "const kFirst = pick('k');" ++
            "k.options[1].removeAttribute('selected');" ++
            "k.options[1].setAttribute('selected', '');" ++
            "return pick('a') === 'A,0,true,false' && " ++
            "pick('d') === 'A,0,true,false' && " ++
            "kFirst === 'A,0,true,false,false' && " ++
            "pick('k') === 'B,1,false,true,false';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<select id=s><option>x<option>y</select><p id=p></p>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const s = document.getElementById('s');" ++
            "s.selectedIndex = -1;" ++
            "document.getElementById('p').append('unrelated');" ++
            "const c0 = s.value, c1 = s.selectedIndex;" ++
            "s.remove(1);" ++
            "s.add(new Option('z'));" ++
            "return c0 === '' && c1 === -1 && s.value === 'x' && s.selectedIndex === 0;" ++
            "})()",
        );
    }
    recordCase(res, "select-default-submit", ok);
}

// 8. cdp-input-and-box-model
fn runCdpInputAndBoxModel(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);
    // Part 1: DOM.getBoxModel on inline anchors and boxless #hidden
    let ok = client.setContent(
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>inline box model</title>" ++
        "<style>" ++
        "* { box-sizing: border-box; margin: 0; padding: 0; }" ++
        "body { width: 800px; font-size: 16px; }" ++
        "p { margin: 20px 0 0 0; }" ++
        "#padded { padding: 3px 7px; border: 1px solid red; }" ++
        "#blocky { display: inline-block; }" ++
        "#hidden { display: none; }" ++
        "</style></head><body>" ++
        "<p>lead text <a id=\"plain\" href=\"/more\">More information</a> trailing</p>" ++
        "<p><a id=\"padded\" href=\"/padded\">Padded link</a></p>" ++
        "<p><a id=\"blocky\" href=\"/blocky\">Blocky link</a></p>" ++
        "<p><a id=\"hidden\" href=\"/hidden\">Hidden link</a></p>" ++
        "</body></html>",
    );
    if (ok) {
        if (en := client.send("DOM.enable", "{}") catch null) {
            client.alloc.free(en);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const plain_id = queryNodeId(client, "#plain") ?? 0;
        const hidden_id = queryNodeId(client, "#hidden") ?? 0;
        if (plain_id <= 0 || hidden_id <= 0) {
            ok = false;
        } else {
            let pbuf: [128]u8 = [0; 128];
            const pparams = std.fmt.bufPrint(&pbuf, "{{\"nodeId\":{d}}}", .{plain_id}) catch "";
            if (bm := client.send("DOM.getBoxModel", pparams) catch null) {
                const w = extractJsonInt(bm, "\"width\":") ?? 0;
                const h = extractJsonInt(bm, "\"height\":") ?? 0;
                ok = w > 0 && h > 0;
                client.alloc.free(bm);
            } else {
                ok = false;
            }
            if (ok) {
                let hbuf: [128]u8 = [0; 128];
                const hparams = std.fmt.bufPrint(&hbuf, "{{\"nodeId\":{d}}}", .{hidden_id}) catch "";
                if (hbm := client.send("DOM.getBoxModel", hparams) catch null) {
                    // #hidden has no box model, so if it didn't error, fail
                    client.alloc.free(hbm);
                    ok = false;
                }
            }
        }
    }

    // Part 2: DOM.getBoxModel / DOM.getContentQuads with Runtime objectId
    if (ok) {
        ok = client.setContent(
            "<div id=\"box\" style=\"position:absolute;left:30px;top:40px;width:120px;height:50px\"></div>",
        );
    }
    if (ok) {
        const eval_res = client.send(
            "Runtime.evaluate",
            "{\"expression\":\"document.getElementById('box')\"}",
        ) catch null;
        if (er := eval_res) {
            if (obj_id := extractJsonString(er, "\"objectId\":")) {
                let obuf: [256]u8 = [0; 256];
                const oparams = std.fmt.bufPrint(&obuf, "{{\"objectId\":\"{s}\"}}", .{obj_id}) catch "";
                if (bm := client.send("DOM.getBoxModel", oparams) catch null) {
                    const w = extractJsonInt(bm, "\"width\":") ?? 0;
                    const h = extractJsonInt(bm, "\"height\":") ?? 0;
                    const has_content = std.mem.indexOf(u8, bm, "[30,40,150,40,150,90,30,90]") != null;
                    ok = ok && w == 120 && h == 50 && has_content;
                    client.alloc.free(bm);
                } else {
                    ok = false;
                }
                if (ok) {
                    if (qd := client.send("DOM.getContentQuads", oparams) catch null) {
                        ok = std.mem.indexOf(u8, qd, "[30,40,150,40,150,90,30,90]") != null;
                        client.alloc.free(qd);
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
            client.alloc.free(er);
        } else {
            ok = false;
        }
    }

    // Part 3: Input.insertText
    if (ok) {
        ok = client.setContent("<!doctype html><html><body><input id=\"i\" type=\"text\" /></body></html>");
    }
    if (ok) {
        ok = client.evalTrue("(function(){ document.querySelector('#i').focus(); return true; })()");
    }
    if (ok) {
        if (t1 := client.send("Input.insertText", "{\"text\":\"hello@example.com\"}") catch null) {
            client.alloc.free(t1);
        } else {
            ok = false;
        }
        if (ok) {
            if (t2 := client.send("Input.insertText", "{\"text\":\"/inbox\"}") catch null) {
                client.alloc.free(t2);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (t3 := client.send("Input.insertText", "{\"text\":\"\\r\"}") catch null) {
                client.alloc.free(t3);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (t4 := client.send("Input.insertText", "{\"text\":\"\\t\"}") catch null) {
                client.alloc.free(t4);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue("document.querySelector('#i').value === 'hello@example.com/inbox'");
        }
    }

    recordCase(res, "cdp-input-and-box-model", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTableCollapsedBorderSpans(&client, res);
    runScriptInsertedTextFonts(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runKitesurfPageOps(&client, res);
    runInlineMetricsRegressions(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTextContentMemory(&client, res);
    runWebfontLink(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSelectDefaultSubmit(&client, res);
    runCdpInputAndBoxModel(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    let th1: std.Thread? = null;
    let th2: std.Thread? = null;
    let th3: std.Thread? = null;
    let th4: std.Thread? = null;

    th1 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker1, .{&r1}) catch null;
    th2 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker2, .{&r2}) catch null;
    th3 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker3, .{&r3}) catch null;
    th4 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 4 Summary: {d} passed, {d} failed\n", .{ total_passed, total_failed });
    if (total_failed > 0) {
        std.process.exit(1);
    }
}
