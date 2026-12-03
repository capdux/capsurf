// test/unit/eval/test_wpt_native_runner.cp
// Unit tests for CapSurf Native In-Process WPT Runner Core

import { test, expect_eq } from "cap:test";
import {
    WptNativeRunner,
    WptFileReport,
    WptBatchSummary,
    WptSubtestResult,
} from "../../../src/eval/wpt_native_runner.cp";

fn main() {
    test("1. WPT in-process DOM queries, assert_equals, assert_true, assert_false", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html>\n" ++
            "<head>\n" ++
            "  <title>DOM Query WPT</title>\n" ++
            "  <script src=\"/resources/testharness.js\"></script>\n" ++
            "  <script src=\"/resources/testharnessreport.js\"></script>\n" ++
            "</head>\n" ++
            "<body>\n" ++
            "  <div id=\"root\" class=\"box primary\">\n" ++
            "    <span class=\"item\">alpha</span>\n" ++
            "    <span class=\"item\">beta</span>\n" ++
            "  </div>\n" ++
            "  <script>\n" ++
            "    test(function() {\n" ++
            "      var root = document.getElementById('root');\n" ++
            "      assert_true(root !== null, 'root exists');\n" ++
            "      assert_equals(root.tagName, 'DIV');\n" ++
            "      assert_equals(root.getAttribute('class'), 'box primary');\n" ++
            "    }, 'getElementById and attributes');\n" ++
            "    test(function() {\n" ++
            "      var items = document.querySelectorAll('.item');\n" ++
            "      assert_equals(items.length, 2);\n" ++
            "      assert_equals(items[0].textContent, 'alpha');\n" ++
            "      assert_equals(items[1].textContent, 'beta');\n" ++
            "      assert_false(items.length === 0);\n" ++
            "    }, 'querySelectorAll items');\n" ++
            "    done();\n" ++
            "  </script>\n" ++
            "</body>\n" ++
            "</html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/query.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(std.mem.eql(u8, report.file_path, "dom/query.html"), true);
        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 2));
        expect_eq(report.subtests_failed, @as(u32, 0));
        expect_eq(report.subtests.items.len, @as(usize, 2));
        expect_eq(std.mem.eql(u8, report.subtests.items[0].name, "getElementById and attributes"), true);
        expect_eq(report.subtests.items[0].passed, true);
    });

    test("2. WPT assert_throws_js, assert_throws_dom, and promise_test", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html><body>\n" ++
            "<script>\n" ++
            "  test(function() {\n" ++
            "    assert_throws_js(TypeError, function() {\n" ++
            "      null.foo();\n" ++
            "    }, 'null deref throws TypeError');\n" ++
            "  }, 'assert_throws_js passes on TypeError');\n" ++
            "  test(function() {\n" ++
            "    assert_throws_dom('SyntaxError', function() {\n" ++
            "      var e = new Error('bad selector');\n" ++
            "      e.name = 'SyntaxError';\n" ++
            "      throw e;\n" ++
            "    });\n" ++
            "  }, 'assert_throws_dom passes on SyntaxError');\n" ++
            "  promise_test(function() {\n" ++
            "    return Promise.resolve(42).then(function(v) {\n" ++
            "      assert_equals(v, 42);\n" ++
            "    });\n" ++
            "  }, 'promise_test drains microtasks');\n" ++
            "</script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/throws_and_promise.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, true);
        expect_eq(report.subtests_passed, @as(u32, 3));
        expect_eq(report.subtests_failed, @as(u32, 0));
    });

    test("3. WPT intentional failure detection and error reporting", () => {
        const runner = WptNativeRunner.init();
        const html =
            "<!DOCTYPE html>\n" ++
            "<html><body>\n" ++
            "<script>\n" ++
            "  test(function() {\n" ++
            "    assert_equals(1 + 1, 2);\n" ++
            "  }, 'passing subtest');\n" ++
            "  test(function() {\n" ++
            "    assert_equals(1 + 1, 3, 'math mismatch');\n" ++
            "  }, 'failing subtest');\n" ++
            "  test(function() {\n" ++
            "    assert_true(false, 'expected true');\n" ++
            "  }, 'second failing subtest');\n" ++
            "</script>\n" ++
            "</body></html>\n";

        let report = runner.runHtmlTest(std.heap.page_allocator, "dom/failing.html", html) catch unreachable;
        defer report.deinit(std.heap.page_allocator);

        expect_eq(report.passed, false);
        expect_eq(report.subtests_passed, @as(u32, 1));
        expect_eq(report.subtests_failed, @as(u32, 2));
        expect_eq(report.subtests.items.len, @as(usize, 3));
        expect_eq(report.subtests.items[0].passed, true);
        expect_eq(report.subtests.items[1].passed, false);
        expect_eq(report.subtests.items[1].message.len > 0, true);
        expect_eq(report.subtests.items[2].passed, false);
    });

    test("4. WPT batch execution and subtest aggregation", () => {
        const runner = WptNativeRunner.init();

        const html_a =
            "<!DOCTYPE html><html><body><div id='a'>hello</div><script>\n" ++
            "  test(function() { assert_equals(document.getElementById('a').textContent, 'hello'); }, 'a1');\n" ++
            "  test(function() { assert_true(true); }, 'a2');\n" ++
            "</script></body></html>";

        const html_b =
            "<!DOCTYPE html><html><body><script>\n" ++
            "  test(function() { assert_equals(2 * 3, 6); }, 'b1');\n" ++
            "  test(function() { assert_equals('x', 'y'); }, 'b2_fail');\n" ++
            "</script></body></html>";

        const html_c =
            "<!DOCTYPE html><html><body><p class='ok'>1</p><script>\n" ++
            "  test(function() { assert_equals(document.querySelector('.ok').tagName, 'P'); }, 'c1');\n" ++
            "  test(function() { assert_false(false); }, 'c2');\n" ++
            "  test(function() { assert_equals(10, 10); }, 'c3');\n" ++
            "</script></body></html>";

        const names: [3][]const u8 = [
            "batch/a.html",
            "batch/b.html",
            "batch/c.html",
        ];
        const htmls: [3][]const u8 = [
            html_a,
            html_b,
            html_c,
        ];

        const summary = runner.runBatch(std.heap.page_allocator, names[0..], htmls[0..]) catch unreachable;

        expect_eq(summary.files_total, @as(u32, 3));
        expect_eq(summary.files_passed, @as(u32, 2));
        expect_eq(summary.subtests_total, @as(u32, 7));
        expect_eq(summary.subtests_passed, @as(u32, 6));
    });
}
