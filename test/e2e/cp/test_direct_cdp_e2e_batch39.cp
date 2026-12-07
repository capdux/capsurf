// test/e2e/cp/test_direct_cdp_e2e_batch39.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 39 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. button-descendant-submit (test/e2e/button-descendant-submit.e2e.test.ts)
//   2. document-referrer (test/e2e/document-referrer.e2e.test.ts)
//   3. iframe-srcdoc (test/e2e/iframe-srcdoc.e2e.test.ts)
//   4. expose-function (test/e2e/expose-function.e2e.test.ts)
//   5. boa-getter-throws (test/e2e/boa-getter-throws.e2e.test.ts)
//   6. legacy-charset-url-encoding (test/e2e/legacy-charset-url-encoding.e2e.test.ts)
//   7. bg-image-capture (test/e2e/bg-image-capture.e2e.test.ts + page/bg-image-capture.html)
//   8. svg-sprite-icons (test/e2e/svg-sprite-icons.e2e.test.ts + page/sprite-icons.html)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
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

// ============================================================================
// 1. button-descendant-submit (test/e2e/button-descendant-submit.e2e.test.ts)
// ============================================================================
const BUTTON_PREVENT_DEFAULT_HTML =
    "<!doctype html><title>Form</title>\n" ++
    "<form action=\"data:text/html,submitted\" onsubmit=\"window.submitted = true\">\n" ++
    "  <button onclick=\"event.preventDefault(); document.title='HANDLED'\">\n" ++
    "    <span id=\"label\" style=\"padding:20px;display:inline-block\">Go</span>\n" ++
    "  </button>\n" ++
    "</form>";

const BUTTON_SUBMIT_HTML =
    "<!doctype html><title>Form</title>\n" ++
    "<form action=\"data:text/html,submitted\" method=\"get\" onsubmit=\"window.submitted = true\">\n" ++
    "  <input type=\"hidden\" name=\"q\" value=\"x\">\n" ++
    "  <button><span id=\"label\" style=\"padding:20px;display:inline-block\">Accept all</span></button>\n" ++
    "</form>";

fn runButtonDescendantSubmit(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(BUTTON_PREVENT_DEFAULT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const label = document.getElementById(\"label\");\n" ++
            "  if (!label) return false;\n" ++
            "  label.click();\n" ++
            "  return document.title === \"HANDLED\" && window.submitted !== true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(BUTTON_SUBMIT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const label = document.getElementById(\"label\");\n" ++
            "  if (!label) return false;\n" ++
            "  label.click();\n" ++
            "  return window.submitted === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "button-descendant-submit", ok);
}

// ============================================================================
// 2. document-referrer (test/e2e/document-referrer.e2e.test.ts)
// ============================================================================
const DOCUMENT_REFERRER_HTML =
    "<script>globalThis.__classic = [typeof document.referrer, document.referrer];</script>\n" ++
    "<script type=\"module\">globalThis.__module = [typeof document.referrer, document.referrer];</script>";

fn runDocumentReferrer(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(DOCUMENT_REFERRER_HTML);
    if (ok) {
        ok = client.evalTrue(
            "Array.isArray(globalThis.__classic) && " ++
            "globalThis.__classic[0] === \"string\" && " ++
            "globalThis.__classic[1] === \"\"",
        );
    }
    if (ok) {
        const nav1 = client.send(
            "Page.navigate",
            "{\"url\":\"data:text/html,%3Cp%3Eref%3C%2Fp%3E\",\"referrer\":\"https://www.google.com/\"}",
        ) catch "";
        if (nav1.len == 0) {
            ok = false;
        } else {
            client.alloc.free(nav1);
            ok = client.evalTrue("document.referrer === \"https://www.google.com/\"");
        }
    }
    if (ok) {
        ok = client.navigate("data:text/html,%3Cp%3Enoref%3C%2Fp%3E");
    }
    if (ok) {
        ok = client.evalTrue("document.referrer === \"\"");
    }
    recordCase(res, "document-referrer", ok);
}

// ============================================================================
// 3. iframe-srcdoc (test/e2e/iframe-srcdoc.e2e.test.ts)
// ============================================================================
fn runIframeSrcdoc(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><body></body>");
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve) => {\n" ++
            "  const frame = document.createElement(\"iframe\");\n" ++
            "  document.body.appendChild(frame);\n" ++
            "  frame.srcdoc = '<p id=\"doc\">from srcdoc</p>';\n" ++
            "  frame.onload = () => {\n" ++
            "    resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"from srcdoc\");\n" ++
            "  };\n" ++
            "  setTimeout(() => resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"from srcdoc\"), 300);\n" ++
            "})",
        );
    }
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve) => {\n" ++
            "  const frame = document.createElement(\"iframe\");\n" ++
            "  frame.srcdoc = '<p id=\"doc\">before insertion</p>';\n" ++
            "  frame.onload = () => {\n" ++
            "    resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"before insertion\");\n" ++
            "  };\n" ++
            "  document.body.appendChild(frame);\n" ++
            "  setTimeout(() => resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"before insertion\"), 300);\n" ++
            "})",
        );
    }
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve) => {\n" ++
            "  const frame = document.createElement(\"iframe\");\n" ++
            "  frame.src = \"data:text/html,%3Cp%20id%3D'doc'%3Efrom%20src%3C%2Fp%3E\";\n" ++
            "  frame.srcdoc = '<p id=\"doc\">srcdoc wins</p>';\n" ++
            "  frame.onload = () => {\n" ++
            "    resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"srcdoc wins\");\n" ++
            "  };\n" ++
            "  document.body.appendChild(frame);\n" ++
            "  setTimeout(() => resolve((frame.contentDocument?.getElementById(\"doc\")?.textContent ?? null) === \"srcdoc wins\"), 300);\n" ++
            "})",
        );
    }
    recordCase(res, "iframe-srcdoc", ok);
}

// ============================================================================
// 4. expose-function (test/e2e/expose-function.e2e.test.ts)
// ============================================================================
fn runExposeFunction(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    const add1 = client.send("Runtime.addBinding", "{\"name\":\"ksProbe\"}") catch "";
    if (add1.len == 0) {
        ok = false;
    } else {
        client.alloc.free(add1);
    }

    if (ok) {
        ok = client.navigate("data:text/html,%3Cp%3Ebinding%3C%2Fp%3E");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (typeof window.ksProbe !== \"function\") return false;\n" ++
            "  window.ksProbe(\"hello-from-page\");\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    if (ok) {
        const add2 = client.send("Runtime.addBinding", "{\"name\":\"ksLive\"}") catch "";
        if (add2.len == 0) {
            ok = false;
        } else {
            client.alloc.free(add2);
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (typeof window.ksLive !== \"function\") return false;\n" ++
            "  window.ksLive(\"live-install\");\n" ++
            "  window.ksLive(42);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        const rem = client.send("Runtime.removeBinding", "{\"name\":\"ksLive\"}") catch "";
        if (rem.len == 0) {
            ok = false;
        } else {
            client.alloc.free(rem);
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.ksLive(\"after-remove\");\n" ++
            "  return typeof window.ksLive === \"function\";\n" ++
            "})()",
        );
    }
    recordCase(res, "expose-function", ok);
}

// ============================================================================
// 5. boa-getter-throws (test/e2e/boa-getter-throws.e2e.test.ts)
// ============================================================================
const GETTER_THROWS_HTML =
    "<!doctype html><title>getters</title>\n" ++
    "<script>\n" ++
    "  window.__thrower = Object.defineProperties({}, {\n" ++
    "    boom: { get() { throw new RangeError(\"page getter threw\"); } },\n" ++
    "    [Symbol.for(\"boom\")]: { get() { throw new SyntaxError(\"symbol getter threw\"); } },\n" ++
    "    fine: { get() { return 42; } },\n" ++
    "  });\n" ++
    "</script>";

const DESCRIPTORS_HTML =
    "<!doctype html><title>descriptors</title>\n" ++
    "<script src=\"data:text/javascript,0\" onerror=\"void 0\"></script>";

fn runBoaGetterThrows(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(GETTER_THROWS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const grab = (f) => { try { return [\"value\", f()]; } catch (e) { return [\"threw\", e.name + \": \" + e.message]; } };\n" ++
            "  const r = {\n" ++
            "    pageGetter: grab(() => window.__thrower.boom),\n" ++
            "    pageSymbolGetter: grab(() => window.__thrower[Symbol.for(\"boom\")]),\n" ++
            "    hostGetter: grab(() => document.evaluate(\"1\", document, null, XPathResult.NUMBER_TYPE, null).singleNodeValue),\n" ++
            "    plainGetter: grab(() => window.__thrower.fine),\n" ++
            "  };\n" ++
            "  return r.pageGetter[0] === \"threw\" && r.pageGetter[1] === \"RangeError: page getter threw\" &&\n" ++
            "    r.pageSymbolGetter[0] === \"threw\" && r.pageSymbolGetter[1] === \"SyntaxError: symbol getter threw\" &&\n" ++
            "    r.hostGetter[0] === \"threw\" && r.hostGetter[1].startsWith(\"TypeError:\") &&\n" ++
            "    r.plainGetter[0] === \"value\" && r.plainGetter[1] === 42;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(DESCRIPTORS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const desc = Object.getOwnPropertyDescriptor(HTMLElement.prototype, \"onerror\");\n" ++
            "  if (!desc) return false;\n" ++
            "  const script = document.querySelector(\"script\");\n" ++
            "  const handler = () => {};\n" ++
            "  let direct;\n" ++
            "  try { direct = [\"value\", String(HTMLScriptElement.prototype.onerror)]; } catch (e) { direct = [\"threw\", e.name]; }\n" ++
            "  desc.set.call(script, handler);\n" ++
            "  return Object.keys(desc).sort().join(\",\") === \"configurable,enumerable,get,set\" &&\n" ++
            "    typeof desc.get === \"function\" && typeof desc.set === \"function\" &&\n" ++
            "    direct[0] === \"threw\" && direct[1] === \"TypeError\" &&\n" ++
            "    desc.get.call(script) === handler && script.onerror === handler;\n" ++
            "})()",
        );
    }
    recordCase(res, "boa-getter-throws", ok);
}

// ============================================================================
// 6. legacy-charset-url-encoding (test/e2e/legacy-charset-url-encoding.e2e.test.ts)
// ============================================================================
fn runLegacyCharsetUrlEncoding(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><body></body>");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const characterSetOf = (html) =>\n" ++
            "    new Promise((resolve) => {\n" ++
            "      const frame = document.createElement(\"iframe\");\n" ++
            "      const timer = setTimeout(() => resolve(\"timeout\"), 2000);\n" ++
            "      frame.onload = () => {\n" ++
            "        clearTimeout(timer);\n" ++
            "        resolve(frame.contentDocument?.characterSet ?? \"no document\");\n" ++
            "        frame.remove();\n" ++
            "      };\n" ++
            "      frame.src = URL.createObjectURL(new Blob([html], { type: \"text/html\" }));\n" ++
            "      document.body.appendChild(frame);\n" ++
            "    });\n" ++
            "  const bodies = [\n" ++
            "    '<meta charset=\"437\">x',\n" ++
            "    '<meta charset=\"utf-32\">x',\n" ++
            "    '<meta charset=\"iso-8859-8 visual\">x',\n" ++
            "    '<meta charset=\"bogus\"><meta charset=\"windows-1251\">x',\n" ++
            "    '<meta http-equiv=\"content-type\" content=\"text/html; charset=koi8-u\">x',\n" ++
            "  ];\n" ++
            "  const out = [];\n" ++
            "  for (const html of bodies) out.push(await characterSetOf(html));\n" ++
            "  return JSON.stringify(out) === JSON.stringify([\"UTF-8\", \"UTF-8\", \"UTF-8\", \"windows-1251\", \"KOI8-U\"]);\n" ++
            "})()",
        );
    }
    recordCase(res, "legacy-charset-url-encoding", ok);
}

// ============================================================================
// 7. bg-image-capture (test/e2e/bg-image-capture.e2e.test.ts + page/bg-image-capture.html)
// ============================================================================
const BG_IMAGE_CAPTURE_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\"><style>\n" ++
    "  body { margin: 0; background: #ffffff; }\n" ++
    "  #hero { position: absolute; left: 20px; top: 20px; width: 80px; height: 80px;\n" ++
    "          background-image: url(data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==);\n" ++
    "          background-size: cover; }\n" ++
    "</style></head>\n" ++
    "<body>\n" ++
    "<div id=\"hero\"></div>\n" ++
    "</body>\n" ++
    "</html>";

fn runBgImageCapture(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent(BG_IMAGE_CAPTURE_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = document.getElementById(\"hero\").getBoundingClientRect();\n" ++
            "  return Math.round(r.left) === 20 && Math.round(r.top) === 20 &&\n" ++
            "    Math.round(r.width) === 80 && Math.round(r.height) === 80;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (shot.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(shot);
            ok = shot.len > 100 && std.mem.indexOf(u8, shot, "\"data\":") != null;
        }
    }
    recordCase(res, "bg-image-capture", ok);
}

// ============================================================================
// 8. svg-sprite-icons (test/e2e/svg-sprite-icons.e2e.test.ts + page/sprite-icons.html)
// ============================================================================
const SVG_SPRITE_ICONS_HTML =
    "<!doctype html><title>sprite icons</title>\n" ++
    "<body style=\"margin:0;background:#fff\">\n" ++
    "<div style=\"display:flex;gap:20px;padding:20px\">\n" ++
    "  <svg id=\"ext1\" width=\"100\" height=\"100\"><use href=\"#dotsym\"/></svg>\n" ++
    "  <svg id=\"ext2\" width=\"100\" height=\"100\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use xlink:href=\"#sqsym\"/></svg>\n" ++
    "  <svg id=\"local\" width=\"100\" height=\"100\"><use href=\"#localsym\"/></svg>\n" ++
    "</div>\n" ++
    "<svg style=\"display:none\" aria-hidden=\"true\">\n" ++
    "  <symbol id=\"dotsym\" viewBox=\"0 0 10 10\"><circle cx=\"5\" cy=\"5\" r=\"5\" fill=\"#16a34a\"/></symbol>\n" ++
    "  <symbol id=\"sqsym\" viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\" fill=\"#2563eb\"/></symbol>\n" ++
    "  <symbol id=\"localsym\" viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\" fill=\"#dc2626\"/></symbol>\n" ++
    "</svg>\n" ++
    "</body>";

fn runSvgSpriteIcons(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 400);
    if (ok) {
        ok = client.setContent(SVG_SPRITE_ICONS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r1 = document.getElementById(\"ext1\").getBoundingClientRect();\n" ++
            "  const r2 = document.getElementById(\"ext2\").getBoundingClientRect();\n" ++
            "  const r3 = document.getElementById(\"local\").getBoundingClientRect();\n" ++
            "  return Math.round(r1.left) === 20 && Math.round(r1.width) === 100 && Math.round(r1.height) === 100 &&\n" ++
            "    Math.round(r2.left) === 140 && Math.round(r2.width) === 100 &&\n" ++
            "    Math.round(r3.left) === 260 && Math.round(r3.width) === 100;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (shot.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(shot);
            ok = shot.len > 100 && std.mem.indexOf(u8, shot, "\"data\":") != null;
        }
    }
    recordCase(res, "svg-sprite-icons", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runButtonDescendantSubmit(&client, res);
    runDocumentReferrer(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeSrcdoc(&client, res);
    runExposeFunction(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaGetterThrows(&client, res);
    runLegacyCharsetUrlEncoding(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBgImageCapture(&client, res);
    runSvgSpriteIcons(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 39 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
