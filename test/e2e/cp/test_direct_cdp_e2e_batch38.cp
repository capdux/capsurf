// test/e2e/cp/test_direct_cdp_e2e_batch38.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 38 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. replaced-display-table (test/e2e/replaced-display-table.e2e.test.ts)
//   2. css-counters (test/e2e/css-counters.e2e.test.ts + html/counters.html + html/counters-ref.html)
//   3. white-space-pre-line (test/e2e/white-space-pre-line.e2e.test.ts)
//   4. text-setters (test/e2e/text-setters.e2e.test.ts + html/text-setters.html)
//   5. size-container-abspos (test/e2e/size-container-abspos.e2e.test.ts)
//   6. custom-element-import-node (test/e2e/custom-element-import-node.e2e.test.ts)
//   7. grid-abspos-static-position (test/e2e/grid-abspos-static-position.e2e.test.ts + html/grid-abspos.html)
//   8. grid-auto-row-content-size (test/e2e/grid-auto-row-content-size.e2e.test.ts + html/grid-auto-row.html)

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
// 1. replaced-display-table (test/e2e/replaced-display-table.e2e.test.ts)
// ============================================================================
const REPLACED_DISPLAY_TABLE_HTML =
    "<!doctype html><title>t</title>\n" ++
    "<canvas id=\"c\" style=\"display:table\">fallback</canvas>\n" ++
    "<video id=\"v\" style=\"display:table\"><source src=\"x.mp4\"></video>\n" ++
    "<iframe id=\"f\" style=\"display:table\">fallback</iframe>";

fn runReplacedDisplayTable(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(REPLACED_DISPLAY_TABLE_HTML);
    if (ok) {
        ok = client.evalContains(
            "[\"c\", \"v\", \"f\"].map((id) => {\n" ++
            "  const r = document.getElementById(id).getBoundingClientRect();\n" ++
            "  return id + \":\" + Math.round(r.width) + \"x\" + Math.round(r.height);\n" ++
            "}).join(\" \")",
            "\"c:300x150 v:300x150 f:304x154\"",
        );
    }
    recordCase(res, "replaced-display-table", ok);
}

// ============================================================================
// 2. css-counters (test/e2e/css-counters.e2e.test.ts)
// ============================================================================
const COUNTERS_HTML =
    "<style>\n" ++
    "  body { margin: 0; font: 16px monospace; }\n" ++
    "  #toc h3 { margin: 0; }\n" ++
    "  #nested ol, #nested li { list-style: none; }\n" ++
    "  #roman { list-style-type: upper-roman; }\n" ++
    "  #toc { counter-reset: chapter; }\n" ++
    "  #toc h3 { counter-increment: chapter; }\n" ++
    "  #toc h3::before { content: \"Ch \" counter(chapter) \": \"; }\n" ++
    "  #nested { counter-reset: item; }\n" ++
    "  #nested ol { counter-reset: item; }\n" ++
    "  #nested li { counter-increment: item; }\n" ++
    "  #nested li::before { content: counters(item, \".\") \" \"; }\n" ++
    "  #attr::after { content: \" [\" attr(data-tag) \"]\"; }\n" ++
    "</style>\n" ++
    "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>\n" ++
    "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>\n" ++
    "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>\n" ++
    "<ol reversed><li>three</li><li>two</li><li>one</li></ol>\n" ++
    "<div id=\"attr\" data-tag=\"badge\">label</div>";

const COUNTERS_REF_HTML =
    "<style>\n" ++
    "  body { margin: 0; font: 16px monospace; }\n" ++
    "  #toc h3 { margin: 0; }\n" ++
    "  #nested ol, #nested li { list-style: none; }\n" ++
    "  #roman { list-style-type: upper-roman; }\n" ++
    "  #toc h3:nth-child(1)::before { content: \"Ch 1: \"; }\n" ++
    "  #toc h3:nth-child(2)::before { content: \"Ch 2: \"; }\n" ++
    "  #toc h3:nth-child(3)::before { content: \"Ch 3: \"; }\n" ++
    "  #nested > li:nth-child(1)::before { content: \"1 \"; }\n" ++
    "  #nested ol li:nth-child(1)::before { content: \"1.1 \"; }\n" ++
    "  #nested ol li:nth-child(2)::before { content: \"1.2 \"; }\n" ++
    "  #nested > li:nth-child(2)::before { content: \"2 \"; }\n" ++
    "  #attr::after { content: \" [badge]\"; }\n" ++
    "</style>\n" ++
    "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>\n" ++
    "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>\n" ++
    "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>\n" ++
    "<ol><li value=\"3\">three</li><li value=\"2\">two</li><li value=\"1\">one</li></ol>\n" ++
    "<div id=\"attr\" data-tag=\"badge\">label</div>";

fn runCssCounters(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(600, 400);
    if (ok) {
        ok = client.setContent(COUNTERS_HTML);
    }
    if (ok) {
        const test_shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (test_shot.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(test_shot);
            ok = client.setContent(COUNTERS_REF_HTML);
            if (ok) {
                const ref_shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
                if (ref_shot.len == 0) {
                    ok = false;
                } else {
                    defer client.alloc.free(ref_shot);
                    ok = test_shot.len > 2000 && std.mem.eql(u8, test_shot, ref_shot);
                }
            }
        }
    }
    recordCase(res, "css-counters", ok);
}

// ============================================================================
// 3. white-space-pre-line (test/e2e/white-space-pre-line.e2e.test.ts)
// ============================================================================
const WHITE_SPACE_PRE_LINE_DATA_URL =
    "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%20style%3D%22margin%3A20px%3Bfont%3A16px%2F20px%20sans-serif%22%3E%0A%3Ca%20id%3D%22pill%22%20style%3D%22display%3Ainline-flex%3Balign-items%3Acenter%3Bjustify-content%3Acenter%3Bpadding%3A12px%2024px%3Bborder%3A1px%20solid%20%23000%3Bborder-radius%3A9999px%22%3E%0A%3Cspan%20id%3D%22label%22%20style%3D%22white-space%3Apre-line%22%3E%20Start%20building%20for%20free%20%3C%2Fspan%3E%3C%2Fa%3E%0A%3C%2Fbody%3E%3C%2Fhtml%3E";

fn runWhiteSpacePreLine(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate(WHITE_SPACE_PRE_LINE_DATA_URL);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const a = document.getElementById('pill').getBoundingClientRect();\n" ++
            "  const s = document.getElementById('label').getBoundingClientRect();\n" ++
            "  const pill = Math.round(a.height);\n" ++
            "  const label = Math.round(s.height);\n" ++
            "  return label <= 20 && pill <= 48;\n" ++
            "})()",
        );
    }
    recordCase(res, "white-space-pre-line", ok);
}

// ============================================================================
// 4. text-setters (test/e2e/text-setters.e2e.test.ts + html/text-setters.html)
// ============================================================================
const TEXT_SETTERS_HTML =
    "<div id=\"a\"></div>\n" ++
    "<div id=\"b\"></div>\n" ++
    "<div id=\"c\"></div>\n" ++
    "<p id=\"status\">init</p>\n" ++
    "<script>\n" ++
    "  var report = {};\n" ++
    "  var a = document.getElementById(\"a\");\n" ++
    "  a.innerText = \"abc\\r\\ndef\\nghi\";\n" ++
    "  report.innerTextBr = a.innerHTML === \"abc<br>def<br>ghi\";\n" ++
    "  a.innerText = null;\n" ++
    "  report.innerTextNull = a.innerHTML === \"\";\n" ++
    "  a.innerText = undefined;\n" ++
    "  report.innerTextUndefined = a.innerHTML === \"undefined\";\n" ++
    "  var b = document.getElementById(\"b\");\n" ++
    "  b.append(\"A\", \"B\", document.createElement(\"span\"), \"D\", \"E\");\n" ++
    "  b.childNodes[2].outerText = \"Replaced\";\n" ++
    "  report.outerTextMerge =\n" ++
    "    b.innerHTML === \"ABReplacedDE\" &&\n" ++
    "    b.childNodes.length === 3 &&\n" ++
    "    b.childNodes[1].data === \"BReplacedD\";\n" ++
    "  var c = document.getElementById(\"c\");\n" ++
    "  c.appendChild(document.createElement(\"span\"));\n" ++
    "  c.childNodes[0].outerText = \"\\n\\r\\n\\r\";\n" ++
    "  report.outerTextBrs =\n" ++
    "    c.childNodes.length === 3 && c.innerHTML === \"<br><br><br>\";\n" ++
    "  var threw = false;\n" ++
    "  try { document.createElement(\"span\").outerText = \"\"; }\n" ++
    "  catch (e) { threw = e && e.name === \"NoModificationAllowedError\"; }\n" ++
    "  report.outerTextDetachedThrows = threw;\n" ++
    "  var svg = document.createElementNS(\"http://www.w3.org/2000/svg\", \"svg\");\n" ++
    "  svg.innerText = \"abc\";\n" ++
    "  report.svgInnerTextExpando = svg.innerHTML === \"\" && svg.innerText === \"abc\";\n" ++
    "  globalThis.__tsReport = JSON.stringify(report);\n" ++
    "  document.getElementById(\"status\").textContent = \"done\";\n" ++
    "</script>";

fn runTextSetters(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(TEXT_SETTERS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(globalThis.__tsReport);\n" ++
            "  return r.innerTextBr === true &&\n" ++
            "    r.innerTextNull === true &&\n" ++
            "    r.innerTextUndefined === true &&\n" ++
            "    r.outerTextMerge === true &&\n" ++
            "    r.outerTextBrs === true &&\n" ++
            "    r.outerTextDetachedThrows === true &&\n" ++
            "    r.svgInnerTextExpando === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "text-setters", ok);
}

// ============================================================================
// 5. size-container-abspos (test/e2e/size-container-abspos.e2e.test.ts)
// ============================================================================
const SIZE_CONTAINER_ABSPOS_HTML =
    "<!doctype html>\n" ++
    "<style>body { margin: 0; background: #fff }</style>\n" ++
    "<div style=\"position: relative; width: 100px; height: 100px; background: #e00\">\n" ++
    "  <div style=\"container-type: inline-size; height: 0\">\n" ++
    "    <div id=\"abs\" style=\"position: absolute; inset: 0; background: rgb(0, 128, 0)\"></div>\n" ++
    "  </div>\n" ++
    "</div>";

fn runSizeContainerAbspos(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent(SIZE_CONTAINER_ABSPOS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = document.getElementById('abs').getBoundingClientRect();\n" ++
            "  return Math.round(r.x) === 0 && Math.round(r.y) === 0 &&\n" ++
            "    Math.round(r.width) === 100 && Math.round(r.height) === 100;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (shot.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(shot);
            ok = std.mem.indexOf(u8, shot, "\"data\"") != null;
        }
    }
    recordCase(res, "size-container-abspos", ok);
}

// ============================================================================
// 6. custom-element-import-node (test/e2e/custom-element-import-node.e2e.test.ts)
// ============================================================================
const CUSTOM_ELEMENT_IMPORT_NODE_HTML =
    "<script>\n" ++
    "  customElements.define(\"x-adorner\", class extends HTMLElement { show() { return \"shown\"; } });\n" ++
    "  const t = document.createElement(\"template\");\n" ++
    "  t.innerHTML = \"<div><x-adorner></x-adorner></div>\";\n" ++
    "  window.__ce = JSON.stringify({\n" ++
    "    importNode: typeof document.importNode(t.content, true).querySelector(\"x-adorner\").show,\n" ++
    "    createElementNS: typeof document.createElementNS(\"http://www.w3.org/1999/xhtml\", \"x-adorner\").show,\n" ++
    "    inertClone: typeof t.content.cloneNode(true).querySelector(\"x-adorner\").show,\n" ++
    "    svgNamespace: typeof document.createElementNS(\"http://www.w3.org/2000/svg\", \"x-adorner\").show,\n" ++
    "  });\n" ++
    "</script>";

fn runCustomElementImportNode(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(CUSTOM_ELEMENT_IMPORT_NODE_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ce = JSON.parse(window.__ce);\n" ++
            "  return ce.importNode === \"function\" &&\n" ++
            "    ce.createElementNS === \"function\" &&\n" ++
            "    ce.inertClone === \"undefined\" &&\n" ++
            "    ce.svgNamespace === \"undefined\";\n" ++
            "})()",
        );
    }
    recordCase(res, "custom-element-import-node", ok);
}

// ============================================================================
// 7. grid-abspos-static-position (test/e2e/grid-abspos-static-position.e2e.test.ts)
// ============================================================================
const GRID_ABSPOS_HTML =
    "<style>\n" ++
    "  body { margin: 0; font: 16px monospace; }\n" ++
    "  #g {\n" ++
    "    position: relative; display: grid;\n" ++
    "    grid: 40px 40px / 40px 40px;\n" ++
    "    width: 80px; height: 80px;\n" ++
    "    padding: 6px 10px 14px 2px;\n" ++
    "    border: solid; border-width: 5px 2px 3px 4px;\n" ++
    "  }\n" ++
    "  #auto { position: absolute; width: 10px; height: 10px; background: #f66; }\n" ++
    "  #areaed { position: absolute; grid-area: 2 / 2; width: 10px; height: 10px; background: #66f; }\n" ++
    "</style>\n" ++
    "<div id=\"g\"><div id=\"auto\"></div><div id=\"areaed\"></div></div>";

fn runGridAbsposStaticPosition(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 300);
    if (ok) {
        ok = client.setContent(GRID_ABSPOS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const g = document.getElementById(\"g\").getBoundingClientRect();\n" ++
            "  const auto = document.getElementById(\"auto\").getBoundingClientRect();\n" ++
            "  const areaed = document.getElementById(\"areaed\").getBoundingClientRect();\n" ++
            "  return Math.round(auto.x - g.x) === 6 &&\n" ++
            "    Math.round(auto.y - g.y) === 11 &&\n" ++
            "    Math.round(areaed.x - g.x) === 46 &&\n" ++
            "    Math.round(areaed.y - g.y) === 51;\n" ++
            "})()",
        );
    }
    recordCase(res, "grid-abspos-static-position", ok);
}

// ============================================================================
// 8. grid-auto-row-content-size (test/e2e/grid-auto-row-content-size.e2e.test.ts)
// ============================================================================
const GRID_AUTO_ROW_HTML =
    "<style>\n" ++
    "  body { margin: 0; }\n" ++
    "  .grid { display: grid; grid-template-columns: 1fr 400px 1fr; }\n" ++
    "  .head { grid-column: span 3; height: 72px; background: #cde; }\n" ++
    "  main { grid-column: 2; grid-row: 2; }\n" ++
    "  .tall { height: 3000px; background: #efe; }\n" ++
    "  .foot { grid-column: span 3; height: 200px; background: #edc; }\n" ++
    "</style>\n" ++
    "<div class=\"grid\" id=\"fr\">\n" ++
    "  <div class=\"head\"></div>\n" ++
    "  <main id=\"fr-main\"><div class=\"tall\"></div></main>\n" ++
    "  <div class=\"foot\" id=\"fr-foot\"></div>\n" ++
    "</div>\n" ++
    "<div class=\"grid\" id=\"fixed\" style=\"grid-template-columns: 100px 400px 100px\">\n" ++
    "  <div class=\"head\"></div>\n" ++
    "  <main id=\"fixed-main\"><div class=\"tall\"></div></main>\n" ++
    "  <div class=\"foot\" id=\"fixed-foot\"></div>\n" ++
    "</div>";

fn runGridAutoRowContentSize(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(GRID_AUTO_ROW_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const read = (prefix) => {\n" ++
            "    const grid = document.getElementById(prefix).getBoundingClientRect();\n" ++
            "    const main = document.getElementById(prefix + \"-main\").getBoundingClientRect();\n" ++
            "    const foot = document.getElementById(prefix + \"-foot\").getBoundingClientRect();\n" ++
            "    return {\n" ++
            "      mainHeight: Math.round(main.height),\n" ++
            "      footTop: Math.round(foot.top - grid.top),\n" ++
            "    };\n" ++
            "  };\n" ++
            "  const fr = read(\"fr\");\n" ++
            "  const fixed = read(\"fixed\");\n" ++
            "  return fr.mainHeight === 3000 && fr.footTop === 3072 &&\n" ++
            "    fixed.mainHeight === 3000 && fixed.footTop === 3072;\n" ++
            "})()",
        );
    }
    recordCase(res, "grid-auto-row-content-size", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runReplacedDisplayTable(&client, res);
    runCssCounters(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runWhiteSpacePreLine(&client, res);
    runTextSetters(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSizeContainerAbspos(&client, res);
    runCustomElementImportNode(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runGridAbsposStaticPosition(&client, res);
    runGridAutoRowContentSize(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 38 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
