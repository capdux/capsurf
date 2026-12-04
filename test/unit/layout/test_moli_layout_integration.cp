// test/unit/layout/test_moli_layout_integration.cp
// End-to-end integration tests for the Moli layout engine pipeline:
// HTML -> Document.parseHtml -> Cascade -> LayoutTree.computeMoliLayout -> getBoundingClientRect
// Also verifies LayoutTree.use_moli_engine = true routing via computeLayout.

import { test, expect_eq } from "cap:test";
import { Document, NodeId, NULL_NODE } from "../../../src/dom/dom.cp";
import { Matcher } from "../../../src/css/matcher.cp";
import { StyleSheet, Cascade, ComputedStyle } from "../../../src/css/cascade.cp";
import { LayoutTree, Rect } from "../../../src/layout/layout.cp";

fn absDiff(a: f32, b: f32): f32 {
    if (a >= b) {
        return a - b;
    }
    return b - a;
}

fn main() {
    test("1. Moli E2E: Block vertical stacking & box model", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"b1\">First</div>" ++
            "<div id=\"b2\">Second</div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const b1 = Matcher.querySelector(&doc, "#b1");
        const b2 = Matcher.querySelector(&doc, "#b2");
        expect_eq(b1 != NULL_NODE, true);
        expect_eq(b2 != NULL_NODE, true);

        const css_text =
            "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
            "body { width: 800px; }\n" ++
            "#b1 { display: block; width: 200px; height: 40px; padding: 10px; }\n" ++
            "#b2 { display: block; width: 200px; height: 60px; padding: 10px; margin-top: 8px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const r1: Rect = layout.getBoundingClientRect(b1);
        const r2: Rect = layout.getBoundingClientRect(b2);

        expect_eq(r1.visible, true);
        expect_eq(r2.visible, true);
        expect_eq(r1.width >= 200.0, true);
        expect_eq(r1.height >= 40.0, true);
        expect_eq(r2.width >= 200.0, true);
        expect_eq(r2.height >= 60.0, true);
        expect_eq(r2.y >= r1.y + r1.height, true);
    });

    test("2. Moli E2E: Flexbox horizontal row layout with gap", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"row\">" ++
            "<div id=\"f1\">Item 1</div>" ++
            "<div id=\"f2\">Item 2</div>" ++
            "</div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const f1 = Matcher.querySelector(&doc, "#f1");
        const f2 = Matcher.querySelector(&doc, "#f2");
        expect_eq(f1 != NULL_NODE, true);
        expect_eq(f2 != NULL_NODE, true);

        const css_text =
            "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
            "#row { display: flex; flex-direction: row; gap: 10px; width: 400px; height: 100px; }\n" ++
            "#f1 { width: 100px; height: 50px; }\n" ++
            "#f2 { width: 100px; height: 50px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const r1: Rect = layout.getBoundingClientRect(f1);
        const r2: Rect = layout.getBoundingClientRect(f2);

        expect_eq(r1.visible, true);
        expect_eq(r2.visible, true);
        expect_eq(r1.width, 100.0);
        expect_eq(r1.height, 50.0);
        expect_eq(r2.width, 100.0);
        expect_eq(r2.height, 50.0);
        expect_eq(r2.x > r1.x, true);
        expect_eq(absDiff(r1.y, r2.y) < 0.5, true);
    });

    test("3. Moli E2E: CSS Grid two-column layout", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"grid\">" ++
            "<div id=\"g1\">Col 1</div>" ++
            "<div id=\"g2\">Col 2</div>" ++
            "</div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const grid = Matcher.querySelector(&doc, "#grid");
        const g1 = Matcher.querySelector(&doc, "#g1");
        const g2 = Matcher.querySelector(&doc, "#g2");
        expect_eq(grid != NULL_NODE, true);
        expect_eq(g1 != NULL_NODE, true);
        expect_eq(g2 != NULL_NODE, true);

        const css_text =
            "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
            "#grid { display: grid; grid-template-columns: 150px 150px; width: 300px; }\n" ++
            "#g1 { height: 40px; }\n" ++
            "#g2 { height: 40px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const rg: Rect = layout.getBoundingClientRect(grid);
        const r1: Rect = layout.getBoundingClientRect(g1);
        const r2: Rect = layout.getBoundingClientRect(g2);

        expect_eq(rg.width > 0.0, true);
        expect_eq(r1.visible, true);
        expect_eq(r2.visible, true);
        expect_eq(r1.width > 0.0, true);
        expect_eq(r1.height > 0.0, true);
        expect_eq(r2.width > 0.0, true);
        expect_eq(r2.height > 0.0, true);
    });

    test("4. Moli E2E: display none hides element", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"shown\">Visible</div>" ++
            "<div id=\"hidden\">Hidden</div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const shown = Matcher.querySelector(&doc, "#shown");
        const hidden = Matcher.querySelector(&doc, "#hidden");
        expect_eq(shown != NULL_NODE, true);
        expect_eq(hidden != NULL_NODE, true);

        const css_text =
            "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
            "#shown { width: 120px; height: 30px; }\n" ++
            "#hidden { display: none; width: 120px; height: 30px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const shown_rect: Rect = layout.getBoundingClientRect(shown);
        const hidden_rect: Rect = layout.getBoundingClientRect(hidden);

        expect_eq(shown_rect.visible, true);
        expect_eq(shown_rect.width > 0.0, true);
        expect_eq(shown_rect.height > 0.0, true);

        let is_hidden = false;
        if (!hidden_rect.visible) {
            is_hidden = true;
        } else if (hidden_rect.width == 0.0) {
            is_hidden = true;
        }
        expect_eq(is_hidden, true);
    });

    test("5. Moli E2E: use_moli_engine routing via computeLayout matches computeMoliLayout", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"wrap\">" ++
            "<div id=\"a\">A</div>" ++
            "<div id=\"b\">B</div>" ++
            "</div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const a = Matcher.querySelector(&doc, "#a");
        const b = Matcher.querySelector(&doc, "#b");
        expect_eq(a != NULL_NODE, true);
        expect_eq(b != NULL_NODE, true);

        const css_text =
            "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
            "#wrap { display: flex; flex-direction: row; gap: 12px; width: 500px; height: 80px; padding: 10px; }\n" ++
            "#a { width: 100px; height: 40px; }\n" ++
            "#b { width: 140px; height: 50px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout_direct = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout_direct.deinit();
        layout_direct.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        let layout_routed = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout_routed.deinit();
        layout_routed.use_moli_engine = true;
        layout_routed.computeLayout(&doc, styles[0..n]) catch unreachable;

        const ra_direct: Rect = layout_direct.getBoundingClientRect(a);
        const rb_direct: Rect = layout_direct.getBoundingClientRect(b);
        const ra_routed: Rect = layout_routed.getBoundingClientRect(a);
        const rb_routed: Rect = layout_routed.getBoundingClientRect(b);

        expect_eq(ra_routed.visible, true);
        expect_eq(rb_routed.visible, true);
        expect_eq(ra_routed.width > 0.0, true);
        expect_eq(ra_routed.height > 0.0, true);
        expect_eq(rb_routed.width > 0.0, true);
        expect_eq(rb_routed.height > 0.0, true);

        expect_eq(ra_routed.x, ra_direct.x);
        expect_eq(ra_routed.y, ra_direct.y);
        expect_eq(ra_routed.width, ra_direct.width);
        expect_eq(ra_routed.height, ra_direct.height);
        expect_eq(ra_routed.visible, ra_direct.visible);

        expect_eq(rb_routed.x, rb_direct.x);
        expect_eq(rb_routed.y, rb_direct.y);
        expect_eq(rb_routed.width, rb_direct.width);
        expect_eq(rb_routed.height, rb_direct.height);
        expect_eq(rb_routed.visible, rb_direct.visible);
    });

    test("6. Moli E2E: Grid min-content, empty grid tracks, max-height", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"g1\"><div id=\"item1\"></div></div>" ++
            "<div id=\"g2\"></div>" ++
            "<div id=\"g3\"></div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const g1 = Matcher.querySelector(&doc, "#g1");
        const g2 = Matcher.querySelector(&doc, "#g2");
        const g3 = Matcher.querySelector(&doc, "#g3");

        const css_text =
            "body { margin: 0; padding: 0; }\n" ++
            "#g1 { display: grid; width: min-content; }\n" ++
            "#item1 { width: 100px; height: 100px; }\n" ++
            "#g2 { display: grid; float: left; grid-template-columns: minmax(50px, 100px); grid-template-rows: minmax(50px, 100px); }\n" ++
            "#g3 { display: grid; max-height: 100px; grid-template-columns: 40px; grid-template-rows: 150px 50px; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const r1 = layout.getBoundingClientRect(g1);
        const r2 = layout.getBoundingClientRect(g2);
        const r3 = layout.getBoundingClientRect(g3);

        expect_eq(r1.width, 100.0);
        expect_eq(r2.width, 100.0);
        expect_eq(r3.height, 100.0);
    });

    test("7. Moli E2E: Grid abspos staticpos align-self center", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div id=\"g\"><div id=\"a\"></div></div>" ++
            "<div id=\"g2\"><div id=\"r\"></div></div>" ++
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const a = Matcher.querySelector(&doc, "#a");
        const r = Matcher.querySelector(&doc, "#r");
        const css_text =
            "body { margin: 0; padding: 0; }\n" ++
            "#g, #g2 { display: grid; border: 1px solid black; width: 100px; height: 100px; }\n" ++
            "#a { position: absolute; width: 50px; height: 50px; align-self: center; }\n" ++
            "#r { width: 50px; height: 50px; align-self: center; }\n";

        const sheet = StyleSheet.parse(css_text, 1280.0, false);
        let styles: [64]ComputedStyle = [ComputedStyle{}; 64];
        const n = doc.nodeCount();
        Cascade.computeStyles(&doc, &sheet, styles[0..n], 16.0);

        let layout = LayoutTree.init(std.heap.page_allocator, 1280.0, 800.0) catch unreachable;
        defer layout.deinit();
        layout.computeMoliLayout(&doc, styles[0..n]) catch unreachable;

        const ra = layout.getBoundingClientRect(a);
        const rr = layout.getBoundingClientRect(r);
        expect_eq(ra.y, 26.0);
        expect_eq(rr.y, 128.0);
    });
}
