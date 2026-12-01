import {
    Bbox,
    CdpClient,
    ColorKind,
    checkCase,
    decodePng,
    shouldRunCase,
} from "./batch42_helpers";

fn pressScrollY(client: *CdpClient, key: []const u8, modifiers: i32, text: []const u8): i64? {
    if (!client.dispatchKey("keyDown", key, modifiers, text)) return null;
    return client.evalI64("Math.round(scrollY)");
}

fn startTerminalStream(client: *CdpClient, alloc: std.mem.Allocator, w: i32, h: i32): bool {
    let buf: [160]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"width\":{d},\"height\":{d},\"fps\":1,\"terminal\":true}}",
        .{ w, h },
    ) catch return false;
    const res = client.send("Kitesurf.startSceneStream", params) catch return false;
    defer alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn stopSceneStream(client: *CdpClient, alloc: std.mem.Allocator) {
    const res = client.send("Kitesurf.stopSceneStream", "{}") catch return;
    alloc.free(res);
}

fn evalFree(client: *CdpClient, alloc: std.mem.Allocator, expr: []const u8): bool {
    const res = client.evaluate(expr) catch return false;
    alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

pub fn runSuite(port: u16, user_data_dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc = gpa.allocator();

    let client = CdpClient.launch(alloc, port, user_data_dir) catch return false;
    defer {
        client.close();
        client.deinit();
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "terminal_vim_keys_arrows_page_space")) {
        let ok = client.setViewport(320, 170);
        if (ok) ok = client.gotoLoad("https://ks.invalid/__fixtures/events.html?ks_tty_css=1", 30_000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  document.body.innerHTML = `<input id=\"field\"><div id=\"editor\" contenteditable=\"true\">edit me</div><button id=\"button\">press</button><div style=\"height:2400px\">page</div>`;" ++
                "  const button = document.querySelector('#button');" ++
                "  if (!button) return false;" ++
                "  button.dataset.clicks = '0';" ++
                "  button.addEventListener('click', () => {" ++
                "    button.dataset.clicks = String(Number(button.dataset.clicks) + 1);" ++
                "  });" ++
                "  document.body.style.width = '1000px';" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 17;
        if (ok) ok = (pressScrollY(*client, "k", 0, "") ?? -1) == 0;
        if (ok) ok = client.dispatchKey("keyDown", "l", 0, "");
        if (ok) ok = (client.evalI64("Math.round(scrollX)") ?? -1) == 8;
        if (ok) ok = client.dispatchKey("keyDown", "h", 0, "");
        if (ok) ok = (client.evalI64("Math.round(scrollX)") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "ArrowDown", 0, "") ?? -1) == 17;
        if (ok) ok = (pressScrollY(*client, "ArrowUp", 0, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "PageDown", 0, "") ?? -1) > 100;
        if (ok) ok = (pressScrollY(*client, "PageUp", 0, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, " ", 0, " ") ?? -1) > 100;
        if (ok) ok = (pressScrollY(*client, " ", 8, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "f", 2, "") ?? -1) > 100;
        if (ok) ok = (pressScrollY(*client, "b", 2, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "d", 2, "") ?? -1) == 85;
        if (ok) ok = (pressScrollY(*client, "u", 2, "") ?? -1) == 0;

        if (ok) ok = evalFree(*client, alloc, "document.querySelector('#field').focus()");
        if (ok) ok = (pressScrollY(*client, "j", 0, "j") ?? -1) == 0;
        if (ok) ok = client.evalTrue("document.querySelector('#field')?.value === 'j'");
        if (ok) ok = (pressScrollY(*client, "ArrowDown", 0, "") ?? -1) == 0;

        if (ok) ok = evalFree(*client, alloc, "document.querySelector('#editor').focus()");
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 0;

        if (ok) {
            ok = evalFree(
                *client,
                alloc,
                "if (document.activeElement instanceof HTMLElement) document.activeElement.blur(); document.body.addEventListener('keydown', (event) => event.preventDefault(), { once: true });",
            );
        }
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 17;

        if (ok) ok = evalFree(*client, alloc, "document.querySelector('#button').focus()");
        if (ok) ok = (pressScrollY(*client, " ", 0, "") ?? -1) == 17;
        if (ok) ok = client.dispatchKey("keyUp", " ", 0, "");
        if (ok) ok = client.evalTrue("document.querySelector('#button')?.dataset.clicks === '1'");

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  document.body.insertAdjacentHTML('beforeend', '<a href=\"#target\" id=\"link\">link</a>');" ++
                "  const link = document.querySelector('#link');" ++
                "  if (!link) return false;" ++
                "  link.focus();" ++
                "  const css = getComputedStyle(link);" ++
                "  return css.display === 'inline' && css.backgroundColor === 'rgb(40, 74, 154)';" ++
                "})()",
            );
        }
        checkCase("keyboard_scroll", *passed, *failed, "terminal_vim_keys_arrows_page_space", ok);
    }

    if (shouldRunCase(case_filter, "terminal_link_underlines_preserve_layout")) {
        let ok = client.setViewport(400, 400);
        if (ok) ok = startTerminalStream(*client, alloc, 400, 400);
        defer stopSceneStream(*client, alloc);

        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 0; background: white; font: 20px/30px monospace }" ++
                "  a { color: #009dec; text-decoration: none; outline: none }" ++
                "  nav { margin-left: 32px; width: 160px; overflow-x: hidden; overflow-y: auto }" ++
                "  ul { list-style: none; margin: 0; padding: 0 }" ++
                "  li { margin-left: 1em; text-indent: -1em }" ++
                "  p { margin: 30px 32px; width: 140px }" ++
                "  #block { display: block; margin: 30px 32px; width: 150px }" ++
                "</style><nav><ul><li><a id=\"about\" href=\"#about\">About</a></li>" ++
                "  <li><a id=\"features\" href=\"#features\">Features</a></li></ul></nav>" ++
                "<p><a id=\"wrapped\" href=\"#wrapped\">one <span>two three</span> four five</a><span id=\"after\"> end</span></p>" ++
                "<a id=\"block\" href=\"#block\">Block link</a>",
            );
        }
        if (ok) {
            ok = evalFree(
                *client,
                alloc,
                "window.__geom = () => JSON.stringify(['about','features','wrapped','after','block'].map((id) => { const el = document.getElementById(id); const r = el.getBoundingClientRect(); return { id, display: getComputedStyle(el).display, x: r.x, y: r.y, w: r.width, h: r.height }; })); window.__before = window.__geom();",
            );
        }

        let about_text: Bbox? = null;
        if (ok) {
            if (orig_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(orig_bytes);
                if (orig := decodePng(alloc, orig_bytes)) {
                    defer orig.deinit(alloc);
                    about_text = orig.bboxFullX(0, 30, .blue);
                    const has_about = if (at := about_text) at.w > 20 else false;
                    const no_red = orig.bboxFullX(0, 400, .red) == null;
                    ok = has_about && no_red;
                } else ok = false;
            } else ok = false;
        }

        const step_ids: [5][]const u8 = [ "about", "features", "wrapped", "block", "wrapped" ];
        const step_mods: [5]i32 = [ 0, 0, 0, 0, 8 ];
        let si: usize = 0;
        while (si < 5 && ok) : (si += 1) {
            const id = step_ids[si];
            const mods = step_mods[si];
            ok = client.dispatchKey("keyDown", "Tab", mods, "");
            if (ok) {
                let expr_buf: [192]u8 = undefined;
                const expr = std.fmt.bufPrint(
                    &expr_buf,
                    "document.activeElement?.id === '{s}' && window.__geom() === window.__before",
                    .{id},
                ) catch "";
                ok = expr.len > 0 && client.evalTrue(expr);
            }
            if (ok) {
                let y_expr_buf: [128]u8 = undefined;
                let h_expr_buf: [128]u8 = undefined;
                const y_expr = std.fmt.bufPrint(&y_expr_buf, "Math.round(document.getElementById('{s}').getBoundingClientRect().y)", .{id}) catch "";
                const h_expr = std.fmt.bufPrint(&h_expr_buf, "Math.round(document.getElementById('{s}').getBoundingClientRect().height)", .{id}) catch "";
                const ly = client.evalI64(y_expr) orelse -1;
                const lh = client.evalI64(h_expr) orelse -1;
                if (ly < 0 || lh < 0) {
                    ok = false;
                } else if (std.mem.eql(u8, id, "wrapped") && lh <= 30) {
                    ok = false;
                } else if (shot_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(shot_bytes);
                    if (shot := decodePng(alloc, shot_bytes)) {
                        defer shot.deinit(alloc);
                        const band = shot.bboxFullX(@as(i32, @intCast(@max(0, ly - 3))), @as(i32, @intCast(ly + lh + 3)), .red);
                        if (band == null || band.?.w <= 20) ok = false;
                        const shot_about = shot.bboxFullX(0, 30, .blue);
                        if (shot_about == null || about_text == null || !shot_about.?.eq(about_text.?)) ok = false;
                        let y_off: i64 = ly;
                        while (y_off < ly + lh && ok) : (y_off += 30) {
                            const top_i = @as(i32, @intCast(y_off));
                            const bot_i = @as(i32, @intCast(y_off + 30));
                            const line = shot.bboxFullX(top_i, bot_i, .red);
                            const text = shot.bboxFullX(top_i, bot_i, .blue);
                            if (line == null || text == null) {
                                ok = false;
                            } else if (line.?.w <= 20 || line.?.h > 3 || line.?.y < text.?.y + text.?.h) {
                                ok = false;
                            }
                        }
                        if (ok && !std.mem.eql(u8, id, "about")) {
                            if (shot.bboxFullX(0, 28, .red) != null) ok = false;
                        }
                    } else ok = false;
                } else ok = false;
            }
        }
        checkCase("keyboard_scroll", *passed, *failed, "terminal_link_underlines_preserve_layout", ok);
    }

    if (shouldRunCase(case_filter, "terminal_focus_underline_wikipedia_blocks")) {
        let ok = client.setViewport(400, 300);
        if (ok) ok = startTerminalStream(*client, alloc, 400, 300);
        defer stopSceneStream(*client, alloc);

        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  .link-box { display: block; width: 156px; text-align: center; color: #36c; text-decoration: none; margin-bottom: 20px }" ++
                "  .link-box strong { display: block }" ++
                "  .link-box small { display: inline-block; color: #54595d; font-size: 13px }" ++
                "</style><a id=\"english\" class=\"link-box\" href=\"#english\"><strong>English</strong>" ++
                "  <small>7,249,000+ <span>articles</span></small></a>" ++
                "<a id=\"portuguese\" class=\"link-box\" href=\"#portuguese\"><strong>Português</strong>" ++
                "  <small>1,184,000+ <span>artigos</span></small></a>",
            );
        }
        if (ok) {
            ok = evalFree(
                *client,
                alloc,
                "window.__geom = () => JSON.stringify([...document.querySelectorAll('a, strong, small')].map((el) => { const r = el.getBoundingClientRect(); return { x: r.x, y: r.y, w: r.width, h: r.height }; })); window.__before = window.__geom();",
            );
        }
        const ids: [2][]const u8 = [ "english", "portuguese" ];
        let idx: usize = 0;
        while (idx < 2 && ok) : (idx += 1) {
            const id = ids[idx];
            ok = client.dispatchKey("keyDown", "Tab", 0, "");
            if (ok) {
                let expr_buf: [192]u8 = undefined;
                const expr = std.fmt.bufPrint(
                    &expr_buf,
                    "document.activeElement?.id === '{s}' && window.__geom() === window.__before",
                    .{id},
                ) catch "";
                ok = expr.len > 0 && client.evalTrue(expr);
            }
            if (ok) {
                if (shot_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(shot_bytes);
                    if (shot := decodePng(alloc, shot_bytes)) {
                        defer shot.deinit(alloc);
                        let li: usize = 0;
                        while (li < 2 && ok) : (li += 1) {
                            let top_buf: [192]u8 = undefined;
                            let bot_buf: [192]u8 = undefined;
                            const top_e = std.fmt.bufPrint(&top_buf, "Math.floor(document.querySelectorAll('strong')[{d}].getBoundingClientRect().y)", .{li}) catch "";
                            const bot_e = std.fmt.bufPrint(&bot_buf, "Math.ceil((() => {{ const r = document.querySelectorAll('strong')[{d}].getBoundingClientRect(); return r.y + r.height; }})())", .{li}) catch "";
                            const top = client.evalI64(top_e) orelse -1;
                            const bot = client.evalI64(bot_e) orelse -1;
                            if (top < 0 || bot < 0) {
                                ok = false;
                            } else {
                                const line = shot.bboxFullX(@as(i32, @intCast(top)), @as(i32, @intCast(bot)), .red);
                                if (li == idx) {
                                    if (line == null || line.?.w <= 30 || line.?.h > 3) ok = false;
                                } else {
                                    if (line != null) ok = false;
                                }
                            }
                        }
                    } else ok = false;
                } else ok = false;
            }
        }
        checkCase("keyboard_scroll", *passed, *failed, "terminal_focus_underline_wikipedia_blocks", ok);
    }

    if (shouldRunCase(case_filter, "terminal_focus_underlines_footer_flex_grid")) {
        let ok = client.setViewport(420, 500);
        if (ok) ok = startTerminalStream(*client, alloc, 420, 500);
        defer stopSceneStream(*client, alloc);

        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  a { display: inline-block; width: 320px; padding: 16px; text-decoration: none; color: #36c }" ++
                "  .icon { display: inline-block; width: 50px; height: 47px; background: #eee }" ++
                "  .text { display: inline-block; vertical-align: middle; max-width: 65% }" ++
                "  .title, .tagline { display: block; text-decoration: none !important }" ++
                "  .tagline { color: #54595d; font-size: 13px }" ++
                "  #flex { display: flex }" ++
                "  #grid { display: grid; grid-template-columns: 50px 1fr }" ++
                "</style><div><a id=\"commons\" href=\"#commons\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Commons</span><span class=\"tagline\">Free media collection</span></div>" ++
                "</a></div><div><a id=\"wikibooks\" href=\"#wikibooks\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Wikibooks</span><span class=\"tagline\">Free textbooks</span></div>" ++
                "</a></div><div><a id=\"flex\" href=\"#flex\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Flex link</span><span class=\"tagline\">nested content</span></div>" ++
                "</a></div><div><a id=\"grid\" href=\"#grid\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Grid link</span><span class=\"tagline\">nested content</span></div>" ++
                "</a></div>",
            );
        }
        if (ok) {
            ok = evalFree(
                *client,
                alloc,
                "window.__geom = () => JSON.stringify([...document.querySelectorAll('a, a *')].map((el) => { const r = el.getBoundingClientRect(); return { x: r.x, y: r.y, w: r.width, h: r.height }; })); window.__before = window.__geom(); window.__labels = [...document.querySelectorAll('.title, .tagline')].map((el) => { const r = el.getBoundingClientRect(); return { owner: el.closest('a')?.id || '', top: Math.floor(r.y), bottom: Math.ceil(r.y + r.height), left: Math.ceil(r.x), right: Math.floor(r.x + r.width) }; });",
            );
        }

        const orig_bytes_opt = if (ok) client.captureScreenshotPng(alloc) else null;
        if (orig_bytes_opt == null) ok = false;
        if (orig_bytes := orig_bytes_opt) {
            defer alloc.free(orig_bytes);
            if (orig := decodePng(alloc, orig_bytes)) {
                defer orig.deinit(alloc);
                if (orig.bboxFullX(0, 500, .red) != null) ok = false;
                const label_count = client.evalI64("window.__labels.length") orelse 0;
                if (label_count <= 0) ok = false;

                const step_ids: [5][]const u8 = [ "commons", "wikibooks", "flex", "grid", "flex" ];
                const step_mods: [5]i32 = [ 0, 0, 0, 0, 8 ];
                let si: usize = 0;
                while (si < 5 && ok) : (si += 1) {
                    const id = step_ids[si];
                    const mods = step_mods[si];
                    ok = client.dispatchKey("keyDown", "Tab", mods, "");
                    if (ok) {
                        let expr_buf: [192]u8 = undefined;
                        const expr = std.fmt.bufPrint(
                            &expr_buf,
                            "document.activeElement?.id === '{s}' && window.__geom() === window.__before",
                            .{id},
                        ) catch "";
                        ok = expr.len > 0 && client.evalTrue(expr);
                    }
                    if (ok) {
                        if (shot_bytes := client.captureScreenshotPng(alloc)) {
                            defer alloc.free(shot_bytes);
                            if (shot := decodePng(alloc, shot_bytes)) {
                                defer shot.deinit(alloc);
                                let li: i64 = 0;
                                while (li < label_count && ok) : (li += 1) {
                                    let b1: [64]u8 = undefined;
                                    let b2: [64]u8 = undefined;
                                    let b3: [64]u8 = undefined;
                                    let b4: [64]u8 = undefined;
                                    let b5: [96]u8 = undefined;
                                    const top = client.evalI64(std.fmt.bufPrint(&b1, "window.__labels[{d}].top", .{li}) catch "") orelse -1;
                                    const bot = client.evalI64(std.fmt.bufPrint(&b2, "window.__labels[{d}].bottom", .{li}) catch "") orelse -1;
                                    const left = client.evalI64(std.fmt.bufPrint(&b3, "window.__labels[{d}].left", .{li}) catch "") orelse -1;
                                    const right = client.evalI64(std.fmt.bufPrint(&b4, "window.__labels[{d}].right", .{li}) catch "") orelse -1;
                                    const is_owner = client.evalTrue(std.fmt.bufPrint(&b5, "window.__labels[{d}].owner === '{s}'", .{ li, id }) catch "");
                                    if (top < 0 || bot < 0 || left < 0 || right < 0) {
                                        ok = false;
                                    } else {
                                        const top_i = @as(i32, @intCast(top));
                                        const bot_i = @as(i32, @intCast(bot));
                                        const left_i = @as(i32, @intCast(left));
                                        const right_i = @as(i32, @intCast(right));
                                        const line = shot.bbox(top_i, bot_i, .red, left_i, right_i);
                                        const ink_shot = shot.bboxFullX(top_i, bot_i, .ink);
                                        const ink_orig = orig.bboxFullX(top_i, bot_i, .ink);
                                        const ink_eq = if (ink_shot != null && ink_orig != null) ink_shot.?.eq(ink_orig.?) else (ink_shot == null && ink_orig == null);
                                        if (!ink_eq) ok = false;
                                        if (is_owner) {
                                            if (line == null || line.?.w <= 30 || line.?.h > 3) ok = false;
                                        } else {
                                            if (line != null) ok = false;
                                        }
                                    }
                                }
                            } else ok = false;
                        } else ok = false;
                    }
                }
            } else ok = false;
        }
        checkCase("keyboard_scroll", *passed, *failed, "terminal_focus_underlines_footer_flex_grid", ok);
    }

    if (shouldRunCase(case_filter, "block_decorations_atomic_out_of_flow_opacity")) {
        let ok = client.setViewport(400, 350);
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  section { text-decoration: underline solid red 2px; text-underline-offset: 2px; opacity: .5 }" ++
                "  .row { height: 50px }" ++
                "</style><section>" ++
                "  <div class=\"row\"><div id=\"flow\">in-flow block</div></div>" ++
                "  <div class=\"row\"><span id=\"atomic\" style=\"display:inline-block\">atomic inline</span></div>" ++
                "  <div class=\"row\"><span id=\"floating\" style=\"float:left\">floating text</span></div>" ++
                "  <div class=\"row\" style=\"position:relative\"><span id=\"absolute\" style=\"position:absolute\">absolute text</span></div>" ++
                "  <div class=\"row\"><span id=\"own\" style=\"display:inline-block;text-decoration:underline solid green 2px\">own underline</span></div>" ++
                "</section>",
            );
        }
        if (ok) {
            if (shot_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot_bytes);
                if (shot := decodePng(alloc, shot_bytes)) {
                    defer shot.deinit(alloc);
                    const ids: [5][]const u8 = [ "flow", "atomic", "floating", "absolute", "own" ];
                    let ri: usize = 0;
                    while (ri < 5 && ok) : (ri += 1) {
                        const id = ids[ri];
                        let yb: [96]u8 = undefined;
                        let bb: [128]u8 = undefined;
                        const top = client.evalI64(std.fmt.bufPrint(&yb, "Math.floor(document.getElementById('{s}').getBoundingClientRect().y)", .{id}) catch "") orelse -1;
                        const bot = client.evalI64(std.fmt.bufPrint(&bb, "Math.ceil((() => {{ const r = document.getElementById('{s}').getBoundingClientRect(); return r.y + r.height + 4; }})())", .{id}) catch "") orelse -1;
                        if (top < 0 || bot < 0) {
                            ok = false;
                        } else {
                            const top_i = @as(i32, @intCast(top));
                            const bot_i = @as(i32, @intCast(bot));
                            const line = shot.bboxFullX(top_i, bot_i, .faded_red);
                            if (std.mem.eql(u8, id, "flow")) {
                                if (line == null || line.?.w <= 30 || line.?.h > 3) ok = false;
                            } else {
                                if (line != null) ok = false;
                            }
                            if (std.mem.eql(u8, id, "own")) {
                                const gl = shot.bboxFullX(top_i, bot_i, .faded_green);
                                if (gl == null || gl.?.w <= 30) ok = false;
                            }
                        }
                    }
                } else ok = false;
            } else ok = false;
        }
        checkCase("keyboard_scroll", *passed, *failed, "block_decorations_atomic_out_of_flow_opacity", ok);
    }

    if (shouldRunCase(case_filter, "vim_letters_page_keys_without_terminal")) {
        let ok = client.setViewport(320, 170);
        if (ok) ok = client.setContent("<div style=\"height:2400px\">page</div>");
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, "ArrowDown", 0, "") ?? -1) > 0;
        if (ok) ok = (pressScrollY(*client, "ArrowUp", 0, "") ?? -1) == 0;
        if (ok) ok = (pressScrollY(*client, " ", 0, "") ?? -1) > 0;
        checkCase("keyboard_scroll", *passed, *failed, "vim_letters_page_keys_without_terminal", ok);
    }

    if (shouldRunCase(case_filter, "terminal_scene_stream_vim_scroll_and_focus_link")) {
        let ok = client.setViewport(320, 170);
        if (ok) ok = startTerminalStream(*client, alloc, 320, 240);
        defer stopSceneStream(*client, alloc);

        if (ok) {
            ok = client.setContentDataUrl(
                "<style>a:focus { text-decoration: none !important }</style>" ++
                "<a id=\"link\" href=\"#target\">focused link</a><div style=\"height:2400px\">page</div>",
            );
        }
        if (ok) ok = (pressScrollY(*client, "j", 0, "") ?? -1) == 40;
        if (ok) ok = evalFree(*client, alloc, "scrollTo(0, 0)");
        if (ok) ok = client.dispatchKey("keyDown", "Tab", 0, "");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.activeElement;" ++
                "  if (!el || el.id !== 'link') return false;" ++
                "  const cs = getComputedStyle(el);" ++
                "  return cs.textDecorationLine === 'underline' && cs.textDecorationColor === 'rgb(255, 0, 0)';" ++
                "})()",
            );
        }
        if (ok) {
            if (shot_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot_bytes);
                if (shot := decodePng(alloc, shot_bytes)) {
                    defer shot.deinit(alloc);
                    const line = shot.bboxFullX(0, 50, .red);
                    if (line == null || line.?.w <= 20) ok = false;
                } else ok = false;
            } else ok = false;
        }
        checkCase("keyboard_scroll", *passed, *failed, "terminal_scene_stream_vim_scroll_and_focus_link", ok);
    }

    std.debug.print(
        "[keyboard_scroll] summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
