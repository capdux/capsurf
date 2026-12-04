import { test, expect_eq } from "cap:test";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { StyleSheet, Cascade, ComputedStyle, ListStyleType, formatListMarker } from "../../../src/css/cascade.cp";

fn strEq(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn main() {
    test("1. ListStyleType (disc/circle/square/lower-greek/armenian/georgian) & @counter-style extends", () => {
        let doc = Document.init(std.heap.page_allocator) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" +
            "<ul id=\"ul_disc\"><li id=\"li_disc\">D</li></ul>" +
            "<ul id=\"ul_circle\"><li id=\"li_circle\">C</li></ul>" +
            "<ul id=\"ul_square\"><li id=\"li_square\">S</li></ul>" +
            "<ol id=\"ol_greek\"><li id=\"li_greek\">G</li></ol>" +
            "<ol id=\"ol_arm\"><li id=\"li_arm\">A</li></ol>" +
            "<ol id=\"ol_geo\"><li id=\"li_geo\">Ge</li></ol>" +
            "<ol id=\"ol_ext\"><li id=\"li_ext1\">E1</li><li id=\"li_ext2\">E2</li></ol>" +
            "<ol id=\"ol_paren\"><li id=\"li_paren\">P</li></ol>" +
            "</body></html>";
        doc.parseHtml(html) catch unreachable;

        const css =
            "@counter-style my-roman { system: extends upper-roman; }\n" +
            "@counter-style paren-dec { system: extends decimal; prefix: \"(\"; suffix: \")\"; }\n" +
            "#ul_disc { list-style-type: disc; }\n" +
            "#ul_circle { list-style-type: circle; }\n" +
            "#ul_square { list-style-type: square; }\n" +
            "#ol_greek { list-style-type: lower-greek; }\n" +
            "#ol_arm { list-style-type: armenian; }\n" +
            "#ol_geo { list-style-type: georgian; }\n" +
            "#ol_ext { list-style-type: my-roman; }\n" +
            "#ol_paren { list-style: paren-dec; }\n";
        const sheet = StyleSheet.parse(css, 800.0, false);
        expect_eq(sheet.counter_style_count, @as(usize, 2));

        const count = doc.nodeCount();
        let styles: []ComputedStyle = std.heap.page_allocator.alloc(ComputedStyle, count) catch unreachable;
        defer std.heap.page_allocator.free(styles);
        Cascade.computeStyles(&doc, &sheet, styles, 16.0);

        const li_disc = doc.getElementById("li_disc");
        const li_circle = doc.getElementById("li_circle");
        const li_square = doc.getElementById("li_square");
        const li_greek = doc.getElementById("li_greek");
        const li_arm = doc.getElementById("li_arm");
        const li_geo = doc.getElementById("li_geo");
        const li_ext2 = doc.getElementById("li_ext2");
        const li_paren = doc.getElementById("li_paren");

        expect_eq(styles[li_disc].list_style_type == ListStyleType.Disc, true);
        expect_eq(styles[li_circle].list_style_type == ListStyleType.Circle, true);
        expect_eq(styles[li_square].list_style_type == ListStyleType.Square, true);
        expect_eq(styles[li_greek].list_style_type == ListStyleType.LowerGreek, true);
        expect_eq(styles[li_arm].list_style_type == ListStyleType.Armenian, true);
        expect_eq(styles[li_geo].list_style_type == ListStyleType.Georgian, true);
        expect_eq(styles[li_ext2].list_style_type == ListStyleType.UpperRoman, true);
        expect_eq(styles[li_paren].list_style_type == ListStyleType.Decimal, true);

        let b1: [32]u8 = undefined;
        let b2: [32]u8 = undefined;
        let b3: [32]u8 = undefined;
        let b4: [32]u8 = undefined;
        let b5: [32]u8 = undefined;
        let b6: [32]u8 = undefined;
        expect_eq(strEq(formatListMarker(&doc, styles, li_disc, &b1), "\xE2\x80\xA2"), true);
        expect_eq(strEq(formatListMarker(&doc, styles, li_circle, &b2), "\xE2\x97\xA6"), true);
        expect_eq(strEq(formatListMarker(&doc, styles, li_square, &b3), "\xE2\x96\xAA"), true);
        expect_eq(strEq(formatListMarker(&doc, styles, li_greek, &b4), "\xCE\xB1."), true);
        expect_eq(strEq(formatListMarker(&doc, styles, li_ext2, &b5), "II."), true);
        expect_eq(strEq(formatListMarker(&doc, styles, li_paren, &b6), "(1)"), true);
    });
}
