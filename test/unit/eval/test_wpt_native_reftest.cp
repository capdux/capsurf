// test/unit/eval/test_wpt_native_reftest.cp
// Unit tests for CapSurf Native In-Process WPT Reftest Engine

import { test, expect_eq } from "cap:test";
import {
    WptNativeRunner,
    WptReftestKind,
    parseWptReftestMeta,
    wptResolveRelPath,
} from "../../../src/eval/wpt_native_runner.cp";

fn main() {
    test("1. parseWptReftestMeta parses match, mismatch, fuzzy, quotes, and comments", () => {
        const html1 =
            "<!DOCTYPE html><html><head>\n" ++
            "  <!-- <link rel=\"match\" href=\"commented.html\"> -->\n" ++
            "  <link rel=\"match\" href=\"../reference/ref-filled-green-100px-square.xht\">\n" ++
            "  <meta name=\"fuzzy\" content=\"maxDifference=0-2; totalPixels=0-150\">\n" ++
            "</head><body></body></html>";
        const m1 = parseWptReftestMeta(html1);
        expect_eq(m1.kind == WptReftestKind.match, true);
        expect_eq(std.mem.eql(u8, m1.ref_href, "../reference/ref-filled-green-100px-square.xht"), true);
        expect_eq(m1.fuzzy_max_diff, @as(u32, 2));
        expect_eq(m1.fuzzy_total_pixels, @as(u64, 150));

        const html2 =
            "<!DOCTYPE html><html><HEAD>\n" ++
            "  <LINK HREF='/css/reference/ref.html' REL='MISMATCH' />\n" ++
            "</HEAD><body></body></html>";
        const m2 = parseWptReftestMeta(html2);
        expect_eq(m2.kind == WptReftestKind.mismatch, true);
        expect_eq(std.mem.eql(u8, m2.ref_href, "/css/reference/ref.html"), true);
        expect_eq(m2.fuzzy_max_diff, @as(u32, 0));
        expect_eq(m2.fuzzy_total_pixels, @as(u64, 0));

        const html3 = "<!DOCTYPE html><html><head><title>Plain testharness</title></head><body></body></html>";
        const m3 = parseWptReftestMeta(html3);
        expect_eq(m3.kind == WptReftestKind.none, true);
        expect_eq(m3.ref_href.len, @as(usize, 0));
    });

    test("2. wptResolveRelPath normalizes relative and absolute WPT hrefs", () => {
        const p1 = wptResolveRelPath(std.heap.page_allocator, "css/css-grid/grid-001.html", "../reference/ref-filled-green-100px-square.xht") catch unreachable;
        defer std.heap.page_allocator.free(p1);
        expect_eq(std.mem.eql(u8, p1, "css/reference/ref-filled-green-100px-square.xht"), true);

        const p2 = wptResolveRelPath(std.heap.page_allocator, "css/css-grid/grid-001.html", "/css/reference/ref.html") catch unreachable;
        defer std.heap.page_allocator.free(p2);
        expect_eq(std.mem.eql(u8, p2, "css/reference/ref.html"), true);
    });

    test("3. Reftest match passes on identical rendered pixels", () => {
        const runner = WptNativeRunner.init();
        const green_grid =
            "<!DOCTYPE html><html><head><style>" ++
            "body { margin: 0; }" ++
            ".g { display: grid; grid-template-columns: 50px 50px; grid-template-rows: 100px; width: 100px; height: 100px; }" ++
            ".a { background-color: rgb(0, 128, 0); }" ++
            ".b { background-color: rgb(0, 128, 0); }" ++
            "</style></head><body><div class=\"g\"><div class=\"a\"></div><div class=\"b\"></div></div></body></html>";
        const green_ref =
            "<!DOCTYPE html><html><head><style>" ++
            "body { margin: 0; }" ++
            ".box { width: 100px; height: 100px; background-color: rgb(0, 128, 0); }" ++
            "</style></head><body><div class=\"box\"></div></body></html>";

        let rep = runner.runReftestHtml(
            std.heap.page_allocator,
            "css/css-grid/green-match.html",
            green_grid,
            green_ref,
            WptReftestKind.match,
            0,
            0,
        ) catch unreachable;
        defer rep.deinit(std.heap.page_allocator);

        expect_eq(rep.passed, true);
        expect_eq(rep.subtests_passed, @as(u32, 1));
        expect_eq(rep.subtests_failed, @as(u32, 0));

        // Identical HTML must also match with 0 diff pixels
        let rep_same = runner.runReftestHtml(
            std.heap.page_allocator,
            "css/css-grid/same-html.html",
            green_ref,
            green_ref,
            WptReftestKind.match,
            0,
            0,
        ) catch unreachable;
        defer rep_same.deinit(std.heap.page_allocator);

        expect_eq(rep_same.passed, true);
        expect_eq(rep_same.subtests_passed, @as(u32, 1));
        expect_eq(rep_same.subtests_failed, @as(u32, 0));
    });

    test("4. Reftest match fails and mismatch passes on different colors", () => {
        const runner = WptNativeRunner.init();
        const red_html =
            "<!DOCTYPE html><html><head><style>body { margin: 0; } div { width: 100px; height: 100px; background-color: rgb(255, 0, 0); }</style></head><body><div></div></body></html>";
        const green_html =
            "<!DOCTYPE html><html><head><style>body { margin: 0; } div { width: 100px; height: 100px; background-color: rgb(0, 128, 0); }</style></head><body><div></div></body></html>";

        let rep_match = runner.runReftestHtml(
            std.heap.page_allocator,
            "css/css-grid/red-vs-green-match.html",
            red_html,
            green_html,
            WptReftestKind.match,
            0,
            0,
        ) catch unreachable;
        defer rep_match.deinit(std.heap.page_allocator);

        expect_eq(rep_match.passed, false);
        expect_eq(rep_match.subtests_passed, @as(u32, 0));
        expect_eq(rep_match.subtests_failed, @as(u32, 1));

        let rep_mismatch = runner.runReftestHtml(
            std.heap.page_allocator,
            "css/css-grid/red-vs-green-mismatch.html",
            red_html,
            green_html,
            WptReftestKind.mismatch,
            0,
            0,
        ) catch unreachable;
        defer rep_mismatch.deinit(std.heap.page_allocator);

        expect_eq(rep_mismatch.passed, true);
        expect_eq(rep_mismatch.subtests_passed, @as(u32, 1));
        expect_eq(rep_mismatch.subtests_failed, @as(u32, 0));
    });
}
