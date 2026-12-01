import { CdpClient, Point, checkCase, shouldRunCase } from "./batch48_helpers";

fn clickCentre(client: *CdpClient, selector: []const u8): bool {
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const w = globalThis; w.__ks_log = []; document.querySelector('#i').focus(); const r = document.querySelector('{s}').getBoundingClientRect(); return `${{Math.round(r.x + r.width / 2)}},${{Math.round(r.y + r.height / 2)}}`; }})()",
        .{selector},
    ) catch return false;
    const p = client.evalPoint(expr);
    if (!p.ok) return false;
    if (!client.dispatchMouseBtn("mousePressed", p.x, p.y, "left", 1)) return false;
    if (!client.dispatchMouseBtn("mouseReleased", p.x, p.y, "left", 1)) return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_mousedown_focus_default_action] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "mousedown-focus-runs-post-dispatch-and-honours-preventDefault")) {
        const nav_ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/events.html", 30_000);
        const setup_ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const w = globalThis;" ++
            "  document.body.innerHTML = `" ++
            "    <input id=\"i\" value=\"typed\">" ++
            "    <div id=\"plain\" style=\"width:200px;height:60px\">plain</div>" ++
            "    <div id=\"prevented\" style=\"width:200px;height:60px\">prevented</div>" ++
            "    <button id=\"btn\" style=\"width:200px;height:40px\">button</button>`;" ++
            "  w.__ks_log = [];" ++
            "  const rec = (label) => w.__ks_log.push(`${label}:${document.activeElement?.id || 'body'}`);" ++
            "  for (const id of ['plain', 'prevented', 'btn']) {" ++
            "    const el = document.getElementById(id);" ++
            "    el.addEventListener('mousedown', (e) => { rec(`mousedown@${id}`); if (id === 'prevented') e.preventDefault(); });" ++
            "    el.addEventListener('mouseup', () => rec(`mouseup@${id}`));" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );

        let ok = setup_ok;
        if (ok) {
            ok = clickCentre(*client, "#plain") && client.evalTrue(
                "JSON.stringify(globalThis.__ks_log) === JSON.stringify(['mousedown@plain:i', 'mouseup@plain:body']) && (document.activeElement?.id || 'body') === 'body'",
            );
        }
        if (ok) {
            ok = clickCentre(*client, "#prevented") && client.evalTrue(
                "JSON.stringify(globalThis.__ks_log) === JSON.stringify(['mousedown@prevented:i', 'mouseup@prevented:i']) && (document.activeElement?.id || 'body') === 'i'",
            );
        }
        if (ok) {
            ok = clickCentre(*client, "#btn") && client.evalTrue(
                "JSON.stringify(globalThis.__ks_log) === JSON.stringify(['mousedown@btn:i', 'mouseup@btn:btn']) && (document.activeElement?.id || 'body') === 'btn'",
            );
        }
        checkCase(
            "e2e_mousedown_focus_default_action",
            *passed,
            *failed,
            "mousedown-focus-runs-post-dispatch-and-honours-preventDefault",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "mouseup-form-submissions-follow-the-mouseup-navigation")) {
        let ok = client.resetTarget() && client.ensureLifecycleEnabled();

        // Scenario 1: GET + form.submit()
        if (ok) {
            const set_ok = client.setContentViaDataUrl(
                "<form id=\"f\" method=\"get\" action=\"https://ks.invalid/__fixtures/form-echo\">" ++
                "  <input name=\"user\" value=\"rui\">" ++
                "  <button id=\"submit\" type=\"submit\">submit</button>" ++
                "</form>",
            );
            const p = client.evalPoint(
                "(() => { const b = document.querySelector('#submit').getBoundingClientRect(); return `${Math.round(b.left + b.width / 2)},${Math.round(b.top + b.height / 2)}`; })()",
            );
            const hook_ok = set_ok && p.ok && client.evalTrue(
                "(() => { const form = document.getElementById('f'); document.getElementById('submit').addEventListener('mouseup', () => form.submit()); return true; })()",
            );
            client.clearEvents();
            const sent_ok = hook_ok &&
                client.dispatchMouseBtn("mousePressed", p.x, p.y, "left", 1) &&
                client.dispatchMouseBtn("mouseReleased", p.x, p.y, "left", 1);
            const nav_ok = sent_ok &&
                client.waitForFrameNavigatedPrefix("https://ks.invalid/__fixtures/form-echo", 10_000) &&
                client.waitForTrue("Boolean(document.getElementById('method'))", 10_000);
            const nav_count = client.countFrameNavigatedPrefix("https://ks.invalid/__fixtures/form-echo");
            ok = nav_ok && nav_count == 1 && client.evalTrue(
                "document.getElementById('method')?.textContent === 'GET' && " ++
                "document.getElementById('body')?.textContent === '' && " ++
                "document.getElementById('query')?.textContent === '?user=rui'",
            );
        }

        // Scenario 2: POST + form.requestSubmit()
        if (ok) {
            const set_ok = client.setContentViaDataUrl(
                "<form id=\"f\" method=\"post\" action=\"https://ks.invalid/__fixtures/form-echo\">" ++
                "  <input name=\"user\" value=\"rui\">" ++
                "  <button id=\"submit\" type=\"submit\">submit</button>" ++
                "</form>",
            );
            const p = client.evalPoint(
                "(() => { const b = document.querySelector('#submit').getBoundingClientRect(); return `${Math.round(b.left + b.width / 2)},${Math.round(b.top + b.height / 2)}`; })()",
            );
            const hook_ok = set_ok && p.ok && client.evalTrue(
                "(() => { const form = document.getElementById('f'); document.getElementById('submit').addEventListener('mouseup', () => form.requestSubmit()); return true; })()",
            );
            client.clearEvents();
            const sent_ok = hook_ok &&
                client.dispatchMouseBtn("mousePressed", p.x, p.y, "left", 1) &&
                client.dispatchMouseBtn("mouseReleased", p.x, p.y, "left", 1);
            const nav_ok = sent_ok &&
                client.waitForFrameNavigatedPrefix("https://ks.invalid/__fixtures/form-echo", 10_000) &&
                client.waitForTrue("Boolean(document.getElementById('method'))", 10_000);
            const nav_count = client.countFrameNavigatedPrefix("https://ks.invalid/__fixtures/form-echo");
            ok = nav_ok && nav_count == 1 && client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' && " ++
                "document.getElementById('body')?.textContent === 'user=rui' && " ++
                "document.getElementById('query')?.textContent === ''",
            );
        }

        checkCase(
            "e2e_mousedown_focus_default_action",
            *passed,
            *failed,
            "mouseup-form-submissions-follow-the-mouseup-navigation",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "mouse-input-dispatches-the-pointer-stream-used-by-select-widgets")) {
        const nav_ok = client.resetTarget() && client.gotoDomContentLoaded("https://ks.invalid/__fixtures/events.html", 30_000);
        const p = if (nav_ok) client.evalPoint(
            "(() => {" ++
            "  document.body.innerHTML = '<button id=\"trigger\">Open</button>';" ++
            "  const trigger = document.querySelector('#trigger');" ++
            "  const w = globalThis;" ++
            "  w.__ks_pointerLog = [];" ++
            "  trigger.addEventListener('pointerdown', (event) => {" ++
            "    const current = event.currentTarget;" ++
            "    current.hasPointerCapture(event.pointerId);" ++
            "    current.setPointerCapture(event.pointerId);" ++
            "    current.releasePointerCapture(event.pointerId);" ++
            "    w.__ks_pointerDetails = {" ++
            "      pointerId: event.pointerId," ++
            "      pointerType: event.pointerType," ++
            "      isPrimary: event.isPrimary," ++
            "      isTrusted: event.isTrusted" ++
            "    };" ++
            "    w.__ks_pointerLog.push('pointerdown');" ++
            "    event.preventDefault();" ++
            "  });" ++
            "  trigger.addEventListener('pointerup', () => w.__ks_pointerLog.push('pointerup'));" ++
            "  trigger.addEventListener('pointermove', () => w.__ks_pointerLog.push('pointermove'));" ++
            "  trigger.addEventListener('mousedown', () => w.__ks_pointerLog.push('mousedown'));" ++
            "  trigger.addEventListener('mousemove', () => w.__ks_pointerLog.push('mousemove'));" ++
            "  trigger.addEventListener('mouseup', () => w.__ks_pointerLog.push('mouseup'));" ++
            "  trigger.addEventListener('click', () => w.__ks_pointerLog.push('click'));" ++
            "  const rect = trigger.getBoundingClientRect();" ++
            "  return `${Math.round(rect.x + rect.width / 2)},${Math.round(rect.y + rect.height / 2)}`;" ++
            "})()",
        ) else Point{};

        let move_buf: [256]u8 = undefined;
        const move_params = std.fmt.bufPrint(
            &move_buf,
            "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"buttons\":1}}",
            .{ p.x + 1, p.y },
        ) catch "";

        const disp_ok = p.ok && move_params.len > 0 &&
            client.dispatchMouseBtn("mousePressed", p.x, p.y, "left", 1) &&
            client.dispatchMouse(move_params) &&
            client.dispatchMouseBtn("mouseReleased", p.x + 1, p.y, "left", 1);

        const ok = disp_ok && client.evalTrue(
            "(() => {" ++
            "  const w = globalThis;" ++
            "  return JSON.stringify(w.__ks_pointerLog) === JSON.stringify(['pointerdown', 'pointermove', 'pointerup', 'click']) &&" ++
            "    JSON.stringify(w.__ks_pointerDetails) === JSON.stringify({ pointerId: 1, pointerType: 'mouse', isPrimary: true, isTrusted: true });" ++
            "})()",
        );
        checkCase(
            "e2e_mousedown_focus_default_action",
            *passed,
            *failed,
            "mouse-input-dispatches-the-pointer-stream-used-by-select-widgets",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "mouse-caret-placement-drives-subsequent-text-edits")) {
        const nav_ok = client.resetTarget() && client.gotoDomContentLoaded("https://ks.invalid/__fixtures/events.html", 30_000);
        const p = if (nav_ok) client.evalPoint(
            "(async () => {" ++
            "  document.body.innerHTML = '<textarea id=\"editor\" style=\"width:400px;height:40px\"></textarea>';" ++
            "  const editor = document.querySelector('#editor');" ++
            "  editor.value = '0123456789abcdef';" ++
            "  editor.setSelectionRange(editor.value.length, editor.value.length);" ++
            "  await new Promise((resolve) => setTimeout(resolve, 0));" ++
            "  globalThis.__ks_selectCount = 0;" ++
            "  editor.addEventListener('select', () => { globalThis.__ks_selectCount++; });" ++
            "  const rect = editor.getBoundingClientRect();" ++
            "  return `${Math.round(rect.x + 1)},${Math.round(rect.y + rect.height / 2)}`;" ++
            "})()",
        ) else Point{};

        let ok = p.ok &&
            client.dispatchMouseBtn("mousePressed", p.x, p.y, "left", 1) &&
            client.dispatchMouseBtn("mouseReleased", p.x, p.y, "left", 1) &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.selectionStart === 0 && e.selectionEnd === 0; })()");

        if (ok) {
            ok = client.dispatchKey("{\"type\":\"keyDown\",\"key\":\"X\",\"code\":\"KeyX\",\"text\":\"X\",\"unmodifiedText\":\"X\"}") &&
                client.dispatchKey("{\"type\":\"keyUp\",\"key\":\"X\",\"code\":\"KeyX\"}") &&
                client.evalTrue(
                    "(async () => {" ++
                    "  await new Promise((resolve) => setTimeout(resolve, 0));" ++
                    "  const e = document.querySelector('#editor');" ++
                    "  return e.value === 'X0123456789abcdef' && e.selectionStart === 1 && e.selectionEnd === 1 && globalThis.__ks_selectCount === 0;" ++
                    "})()",
                );
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => { const e = document.querySelector('#editor'); e.value = 'A' + String.fromCodePoint(0x1f600) + 'B'; e.setSelectionRange(3, 3); return true; })()",
            ) &&
                client.dispatchKey("{\"type\":\"keyDown\",\"key\":\"Backspace\",\"code\":\"Backspace\"}") &&
                client.dispatchKey("{\"type\":\"keyUp\",\"key\":\"Backspace\",\"code\":\"Backspace\"}") &&
                client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.value === 'AB' && e.selectionStart === 1 && e.selectionEnd === 1; })()");
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => { const e = document.querySelector('#editor'); e.value = 'A' + String.fromCodePoint(0x1f600) + 'B'; e.setSelectionRange(1, 1); return true; })()",
            ) &&
                client.dispatchKey("{\"type\":\"keyDown\",\"key\":\"Delete\",\"code\":\"Delete\"}") &&
                client.dispatchKey("{\"type\":\"keyUp\",\"key\":\"Delete\",\"code\":\"Delete\"}") &&
                client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.value === 'AB' && e.selectionStart === 1 && e.selectionEnd === 1; })()");
        }

        checkCase(
            "e2e_mousedown_focus_default_action",
            *passed,
            *failed,
            "mouse-caret-placement-drives-subsequent-text-edits",
            ok,
        );
    }

    std.debug.print("[e2e_mousedown_focus_default_action] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
