// test/e2e/cp/test_direct_cdp_e2e_batch3.cp
// Pure CP Multi-Threaded Direct-to-Kernel CDP E2E Test Suite Batch 3 (4 worker threads, 32MB stack)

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

fn dispatchKeyChar(client: *DirectCdpClient, ch: u8): bool {
    let down_buf: [128]u8 = [0; 128];
    const down_params = std.fmt.bufPrint(
        &down_buf,
        "{{\"type\":\"keyDown\",\"key\":\"{c}\",\"text\":\"{c}\"}}",
        .{ ch, ch },
    ) catch return false;
    const r1 = client.send("Input.dispatchKeyEvent", down_params) catch return false;
    client.alloc.free(r1);

    let up_buf: [128]u8 = [0; 128];
    const up_params = std.fmt.bufPrint(
        &up_buf,
        "{{\"type\":\"keyUp\",\"key\":\"{c}\",\"text\":\"{c}\"}}",
        .{ ch, ch },
    ) catch return false;
    const r2 = client.send("Input.dispatchKeyEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

fn capturePngJson(client: *DirectCdpClient): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    if (std.mem.indexOf(u8, res, "\"data\"") == null) {
        client.alloc.free(res);
        return null;
    }
    return res;
}

// 1. tabs-tab-stops
fn runTabsTabStops(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><body style=\"margin:0;font:16px/24px ui-monospace,monospace\">" ++
        "<pre style=\"margin:0;padding:0\" id=\"pre\"><span id=\"l1\">\t\t</span><span id=\"t1\">X</span>\n" ++
        "<span id=\"l2\">                </span><span id=\"t2\">Y</span>\n" ++
        "</pre></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x*100)/100, w: Math.round(b.width*100)/100 }; };" ++
            "const l1 = g('l1'), t1 = g('t1'), t2 = g('t2');" ++
            "return Math.abs(t1.x - t2.x) < 0.6 && t1.x > 100 && l1.w > 120;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style=\"margin:0\"><pre style=\"margin:0;font:16px/24px sans-serif\"><span>iiiiiiii\t</span><span id=\"near\">X</span>\n" ++
            "<span>                </span><span id=\"control\">Y</span></pre></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const near = document.getElementById('near').getBoundingClientRect().x;" ++
            "const control = document.getElementById('control').getBoundingClientRect().x;" ++
            "return Math.abs(near - control) < 0.6;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style=\"margin:0;font:16px/24px ui-monospace,monospace\">" ++
            "<div id=\"tabbox\" style=\"display:inline-block\"><pre style=\"margin:0;padding:0\">\t<span id=\"tabtext\">X</span></pre></div>" ++
            "<div id=\"spacebox\" style=\"display:inline-block\"><pre style=\"margin:0;padding:0\">        <span id=\"spacetext\">X</span></pre></div>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x*100)/100, w: Math.round(b.width*100)/100 }; };" ++
            "const tabbox = g('tabbox'), tabtext = g('tabtext'), spacebox = g('spacebox');" ++
            "return (tabtext.x - tabbox.x) > 50 && " ++
            "(tabtext.x + tabtext.w) <= (tabbox.x + tabbox.w + 0.5) && " ++
            "Math.abs(tabbox.w - spacebox.w) < 1;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style=\"margin:0;font:16px/24px ui-monospace,monospace\">" ++
            "<div id=\"box\" style=\"width:200px\"><pre id=\"pre\" style=\"margin:0;padding:0;white-space:pre-wrap\">\t<span id=\"w1\">alpha</span> <span id=\"w2\">beta</span> <span id=\"w3\">gamma</span></pre></div>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x*100)/100, right: Math.round(b.right*100)/100 }; };" ++
            "const box = g('box'), w1 = g('w1'), w2 = g('w2'), w3 = g('w3');" ++
            "return w1.right <= box.right + 0.5 && w2.right <= box.right + 0.5 && w3.right <= box.right + 0.5 && (w1.x - box.x) > 50;" ++
            "})()",
        );
    }

    recordCase(res, "tabs-tab-stops", ok);
}

// 2. inline-positioning-regressions (selected 2 cases)
fn runInlinePositioningRegressions(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(800, 600);
    let ok = client.setContent(
        "<!doctype html><style>" ++
        "html, body { margin: 0 }" ++
        "#column { float: left; width: 800px }" ++
        "#header { height: 100px; position: relative }" ++
        "#logo { display: inline-block; position: relative; top: 50%; transform: translateY(-50%); width: 220px; height: 33px; line-height: 0; font-size: 0; margin: 0; }" ++
        "#labels { float: right; position: relative; left: 25px; top: 50%; transform: translateY(-50%); width: 200px; line-height: 20px; background: #f00; }" ++
        "#labels > span { display: inline-block; padding: 5px 0; margin-left: 40px }" ++
        "</style><div id=\"column\"><div id=\"header\"><h1 id=\"logo\"></h1><div id=\"labels\"><span>English</span><span>Aplicacoes</span></div></div></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const r = document.getElementById('labels').getBoundingClientRect();" ++
            "return Math.round(r.x) === 625 && r.top <= 35 && r.bottom >= 35 && r.left <= 725 && r.right >= 725;" ++
            "})()",
        );
    }
    if (ok) {
        if (shot := capturePngJson(client)) {
            client.alloc.free(shot);
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            ".outer { height: 200px }" ++
            ".parent { width: 100px }" ++
            "#percent { height: 100% }" ++
            "#flex { display: flex }" ++
            ".child { display: inline-block; position: relative; top: 50%; width: 10px; height: 10px; }" ++
            "</style>" ++
            "<div class=\"outer\"><div id=\"percent\" class=\"parent\"><span class=\"child\"></span></div></div>" ++
            "<div id=\"flex\" class=\"outer\"><div id=\"stretched\" class=\"parent\"><span class=\"child\"></span></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const off = (id) => { const p = document.getElementById(id); return p.firstElementChild.getBoundingClientRect().top - p.getBoundingClientRect().top; };" ++
            "return Math.abs(off('percent') - 107) < 2 && off('percent') === off('stretched');" ++
            "})()",
        );
    }

    recordCase(res, "inline-positioning-regressions", ok);
}

// 3. canvas-natural-size
fn runCanvasNaturalSize(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><style>body { margin: 0 } div { width: 200px; height: 100px; position: relative }</style>" ++
        "<div><canvas id=\"flow\" width=\"400\" height=\"300\"></canvas></div>" ++
        "<div><canvas id=\"abspos\" width=\"400\" height=\"300\" style=\"position: absolute; top: 0; left: 0\"></canvas></div>" ++
        "<div style=\"width: 100px\"><canvas id=\"default\"></canvas></div>" ++
        "<div><canvas id=\"capped\" width=\"400\" height=\"300\" style=\"max-width: 100%\"></canvas></div>" ++
        "<div><img id=\"img\" src=\"data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%22400%22%20height%3D%22300%22%2F%3E\"></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "const sleep = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "for (let i = 0; i < 40 && (document.getElementById('img').getBoundingClientRect().width === 0); i++) await sleep(25);" ++
            "const sz = (id) => { const r = document.getElementById(id).getBoundingClientRect(); return [r.width, r.height]; };" ++
            "const a = sz('flow'), b = sz('abspos'), c = sz('default'), d = sz('capped'), e = sz('img');" ++
            "return a[0] === 400 && a[1] === 300 && " ++
            "b[0] === 400 && b[1] === 300 && " ++
            "c[0] === 300 && c[1] === 150 && " ++
            "d[0] === 200 && d[1] === 150 && " ++
            "e[0] === 200 && e[1] === 150;" ++
            "})()",
        );
    }
    recordCase(res, "canvas-natural-size", ok);
}

// 4. canvas-detached-readback
fn runCanvasDetachedReadback(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><script>" ++
        "globalThis.detachedCanvas = document.createElement(\"canvas\");" ++
        "detachedCanvas.width = 2;" ++
        "detachedCanvas.height = 2;" ++
        "globalThis.detachedContext = detachedCanvas.getContext(\"2d\");" ++
        "detachedContext.fillStyle = \"red\";" ++
        "detachedContext.fillRect(0, 0, 2, 2);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "const sleep = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "const ctx = globalThis.detachedContext;" ++
            "if (!ctx || !ctx.__ksDbg) return false;" ++
            "for (let i = 0; i < 40 && ctx.__ksDbg.last !== 'detached'; i++) await sleep(25);" ++
            "if (ctx.__ksDbg.last !== 'detached') return false;" ++
            "const sentBefore = ctx.__ksDbg.opsSent;" ++
            "const px = Array.from(ctx.getImageData(1, 1, 1, 1).data);" ++
            "const sentAfter = ctx.__ksDbg.opsSent;" ++
            "document.body.appendChild(globalThis.detachedCanvas);" ++
            "return sentBefore === 0 && sentAfter > 0 && " ++
            "px[0] === 255 && px[1] === 0 && px[2] === 0 && px[3] === 255 && " ++
            "globalThis.detachedCanvas.isConnected === true;" ++
            "})()",
        );
    }
    recordCase(res, "canvas-detached-readback", ok);
}

// 5. canvas-image-bytes (data: URL same-origin drawImage readability)
fn runCanvasImageBytes(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><body>" ++
        "<img id=\"same\" src=\"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAAEklEQVR42mP4z8DwHx9mGBkKAMLXf4HVAzL9AAAAAElFTkSuQmCC\">" ++
        "<canvas id=\"c1\" width=\"8\" height=\"8\"></canvas>" ++
        "</body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "const sleep = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "const img = document.getElementById('same');" ++
            "for (let i = 0; i < 60 && !img.complete; i++) await sleep(25);" ++
            "if (!img.complete || img.naturalWidth !== 8 || img.naturalHeight !== 8) return false;" ++
            "const ctx = document.getElementById('c1').getContext('2d');" ++
            "ctx.drawImage(img, 0, 0);" ++
            "await sleep(100);" ++
            "const p = ctx.getImageData(4, 4, 1, 1).data;" ++
            "return p[0] === 255 && p[1] === 0 && p[2] === 0 && p[3] === 255;" ++
            "})()",
        );
    }
    recordCase(res, "canvas-image-bytes", ok);
}

// 6. document-types (data:image/png centred & shrink-to-fit)
fn runDocumentTypes(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(400, 300);
    let ok = client.navigate(
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACgAAAAUCAIAAABwJOjsAAAAI0lEQVR42u3NsQ0AAAjAoP7/tJ7hIAk7TZ1ILBaLxWKx+E+8ffodDqIehz0AAAAASUVORK5CYII=",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const el = document.querySelector('img');" ++
            "if (!el) return false;" ++
            "const r = el.getBoundingClientRect();" ++
            "return document.title === '40\\u00d720' && " ++
            "el.naturalWidth === 40 && el.naturalHeight === 20 && " ++
            "r.x === 180 && r.y === 140 && r.width === 40 && r.height === 20;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.navigate(
            "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAyAAAADICAIAAACf7RJNAAAC/0lEQVR42u3WMQ0AAAjAsPk3DSb4aFIFu1YNAACnJAAAMFgAAAYLAMBgAQBgsAAADBYAgMECAMBgAQAYLAAAgwUAgMECADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAAIMFAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAAAYLAMBgAQAYLAAAgwUAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAACQAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAwGABAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAgMECAMBgAQAYLAAAgwUAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAAIMFAIDBAgAwWAAABgsAAIMFAGCwAAAMFgAABgsAwGABABgsAAAMFgCAwQIAMFgAAAYLAACDBQBgsAAADBYAAAYLAMBgAQAYLAAADBYAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAAAwWAIDBAgAwWAAAGCwAAIMFAGCwAAAMFgAABgsAwGABABgsAAAMFgCAwQIAMFgAABgsAACDBQBgsAAAMFgAAAYLAMBgAQAYLAAADBYAgMECADBYAAAYLAAAgwUAYLAAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgAwWAAAGCwAAIMFAGCwAAAwWAAABgsAwGABAGCwAAAMFgCAwQIAMFgAABgsAACDBQBgsAAAMFgAAAYLAMBgAQBgsAAADBYAgMECAMBgAQAYLAAAgwUAYLAAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAwGABAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAwDMLO9Wzc2k+TA8AAAAASUVORK5CYII=",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const r = document.querySelector('img')?.getBoundingClientRect();" ++
            "if (!r) return false;" ++
            "return r.x === 0 && r.y === 100 && r.width === 400 && r.height === 100;" ++
            "})()",
        );
    }

    recordCase(res, "document-types", ok);
}

// 7. inline-wasm-bake
fn runInlineWasmBake(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "const B64 = 'AGFzbQEAAAABBwFgAn9/AX8DAgEABwcBA2FkZAAACgkBBwAgACABags=';" ++
            "const COLLIDE_A = 'AGFzbQEAAAABBQFgAAF/AwIBAAUDAQABBwkBBXZhbHVlAAAKCQEHAEEAKAAACwtGAQBBAAtAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA==';" ++
            "const COLLIDE_B = 'AGFzbQEAAAABBQFgAAF/AwIBAAUDAQABBwkBBXZhbHVlAAAKCQEHAEEAKAAACwtGAQBBAAtAAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA==';" ++
            "const decode = (b64) => Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));" ++
            "const syncValue = (bytes) => new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports.value();" ++
            "const bytes = decode(B64);" ++
            "const r = await WebAssembly.instantiate(bytes, {});" ++
            "if (r.instance.exports.add(20, 22) !== 42 || !(r.module instanceof WebAssembly.Module)) return false;" ++
            "const m = await WebAssembly.compile(bytes);" ++
            "if (new WebAssembly.Instance(m, {}).exports.add(2, 3) !== 5) return false;" ++
            "if (syncValue(decode(COLLIDE_A)) !== 1) return false;" ++
            "if (syncValue(decode(COLLIDE_B)) !== 2) return false;" ++
            "const unrelated = decode(COLLIDE_B);" ++
            "unrelated[unrelated.length - 64] = 3;" ++
            "let syncCThrew = false;" ++
            "try { syncValue(unrelated); } catch (e) { syncCThrew = true; }" ++
            "if (!syncCThrew) return false;" ++
            "if (new WebAssembly.Instance(new WebAssembly.Module(bytes), {}).exports.add(20, 22) !== 42) return false;" ++
            "const padded = new Uint8Array(bytes.length + 3);" ++
            "padded.set(bytes, 3);" ++
            "const view = new Uint8Array(padded.buffer, 3, bytes.length);" ++
            "if (new WebAssembly.Instance(new WebAssembly.Module(view), {}).exports.add(20, 22) !== 42) return false;" ++
            "return true;" ++
            "})()",
        );
    }
    recordCase(res, "inline-wasm-bake", ok);
}

// 8. caret-after-typing
fn runCaretAfterTyping(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(400, 120);
    let ok = client.setContent(
        "<!doctype html><style>body { margin: 0 } #c { font: 16px monospace; width: 300px }</style><input id=\"c\" type=\"text\" />",
    );
    if (ok) {
        ok = client.evalTrue("(() => { document.querySelector('#c').focus(); return true; })()");
    }
    if (ok) {
        const chars = "abcd";
        let i: usize = 0;
        while (i < chars.len) : (i += 1) {
            if (!dispatchKeyChar(client, chars[i])) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "const i = document.querySelector('#c');" ++
            "return i.value === 'abcd' && i.selectionStart === 4 && i.selectionEnd === 4;" ++
            "})()",
        );
    }
    if (ok) {
        if (typed := capturePngJson(client)) {
            defer client.alloc.free(typed);
            ok = client.evalTrue("(() => { document.querySelector('#c').setSelectionRange(4, 4); return true; })()");
            if (ok) {
                if (shot4 := capturePngJson(client)) {
                    defer client.alloc.free(shot4);
                    ok = std.mem.eql(u8, typed, shot4);
                } else {
                    ok = false;
                }
            }
            if (ok) {
                ok = client.evalTrue("(() => { document.querySelector('#c').setSelectionRange(3, 3); return true; })()");
            }
            if (ok) {
                if (shot3 := capturePngJson(client)) {
                    defer client.alloc.free(shot3);
                    ok = !std.mem.eql(u8, typed, shot3);
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("(() => { document.querySelector('#c').value = 'abcdef'; return true; })()");
    }
    if (ok) {
        if (written := capturePngJson(client)) {
            defer client.alloc.free(written);
            ok = client.evalTrue("(() => { document.querySelector('#c').setSelectionRange(6, 6); return true; })()");
            if (ok) {
                if (shot6 := capturePngJson(client)) {
                    defer client.alloc.free(shot6);
                    ok = std.mem.eql(u8, written, shot6);
                } else {
                    ok = false;
                }
            }
            if (ok) {
                ok = client.evalTrue("(() => { document.querySelector('#c').setSelectionRange(5, 5); return true; })()");
            }
            if (ok) {
                if (shot5 := capturePngJson(client)) {
                    defer client.alloc.free(shot5);
                    ok = !std.mem.eql(u8, written, shot5);
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "caret-after-typing", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTabsTabStops(&client, res);
    runInlinePositioningRegressions(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvasNaturalSize(&client, res);
    runCanvasDetachedReadback(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvasImageBytes(&client, res);
    runDocumentTypes(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineWasmBake(&client, res);
    runCaretAfterTyping(&client, res);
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
    std.debug.print("Direct CDP E2E Batch3 Summary: {d} passed, {d} failed\n", .{ total_passed, total_failed });
    if (total_failed > 0) {
        std.process.exit(1);
    }
}
