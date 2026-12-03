// test/unit/css/test_cap_css_stylo.cp
// Unit tests for cap:css/stylo (ElementView, AncestorBloomFilter, RuleTree, ComputedValues)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import { Document, NodeId, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles, makeDocumentElementView } from "../../../src/css/stylo_adapter.cp";

struct MockNode {
    tag: []const u8 = "",
    id: []const u8 = "",
    cls: []const u8 = "",
    parent: stylo.ElementHandle = stylo.NULL_ELEMENT,
    first_child: stylo.ElementHandle = stylo.NULL_ELEMENT,
    next_sibling: stylo.ElementHandle = stylo.NULL_ELEMENT,
    prev_sibling: stylo.ElementHandle = stylo.NULL_ELEMENT,
    hovered: bool = false,
}

struct MockTree {
    nodes: [4]MockNode = [MockNode{}, MockNode{}, MockNode{}, MockNode{}],
}

fn mockGetTree(ctx: usize): *const MockTree! {
    return unsafe { @ptrFromInt(ctx) };
}

fn mockTag(ctx: usize, el: stylo.ElementHandle): []const u8 {
    if (el >= 4) return "";
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].tag };
}

fn mockId(ctx: usize, el: stylo.ElementHandle): []const u8 {
    if (el >= 4) return "";
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].id };
}

fn mockClass(ctx: usize, el: stylo.ElementHandle): []const u8 {
    if (el >= 4) return "";
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].cls };
}

fn mockAttr(ctx: usize, el: stylo.ElementHandle, name: []const u8): ([]const u8)? {
    * = ctx;
    if (el == 2 && std.mem.eql(u8, name, "data-role")) return "card";
    return null;
}

fn mockParent(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    if (el >= 4) return stylo.NULL_ELEMENT;
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].parent };
}

fn mockPrev(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    if (el >= 4) return stylo.NULL_ELEMENT;
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].prev_sibling };
}

fn mockNext(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    if (el >= 4) return stylo.NULL_ELEMENT;
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].next_sibling };
}

fn mockFirstChild(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    if (el >= 4) return stylo.NULL_ELEMENT;
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].first_child };
}

fn mockIsElement(ctx: usize, el: stylo.ElementHandle): bool {
    * = ctx;
    return el >= 1 && el <= 3;
}

fn mockIsEmpty(ctx: usize, el: stylo.ElementHandle): bool {
    return mockFirstChild(ctx, el) == stylo.NULL_ELEMENT;
}

fn mockIsHovered(ctx: usize, el: stylo.ElementHandle): bool {
    if (el >= 4) return false;
    const t = mockGetTree(ctx);
    return unsafe { t.nodes[el].hovered };
}

fn mockAlwaysFalse(ctx: usize, el: stylo.ElementHandle): bool {
    * = ctx;
    * = el;
    return false;
}

fn approxEq(a: f32, b: f32): bool {
    const diff = if (a > b) a - b else b - a;
    return diff < 0.01;
}

fn main() {
    test("1. ElementView & AncestorBloomFilter: add, mightContain, merge, clear, DOM adapter", () => {
        let bloom_a: stylo.AncestorBloomFilter = stylo.AncestorBloomFilter.empty();
        expect_eq(bloom_a.isEmpty(), true);
        bloom_a.add("Section");
        expect_eq(bloom_a.mightContain("section"), true);
        expect_eq(bloom_a.mightContain("SECTION"), true);

        let tree = MockTree{};
        tree.nodes[1] = MockNode{ tag: "main", id: "app", cls: "container dark-theme", first_child: 2 };
        tree.nodes[2] = MockNode{ tag: "article", id: "post-1", cls: "card featured", parent: 1, hovered: true };

        const view = stylo.ElementView{
            ctx: unsafe { @intFromPtr(&tree) },
            tag_name: mockTag,
            id: mockId,
            class_name: mockClass,
            get_attr: mockAttr,
            parent: mockParent,
            prev_sibling: mockPrev,
            next_sibling: mockNext,
            first_child: mockFirstChild,
            is_element: mockIsElement,
            is_empty: mockIsEmpty,
            is_hovered: mockIsHovered,
            is_focused: mockAlwaysFalse,
            is_checked: mockAlwaysFalse,
            is_disabled: mockAlwaysFalse,
        };

        expect_eq(std.mem.eql(u8, view.tagName(1), "main"), true);
        expect_eq(view.hasClass(1, "dark-theme"), true);
        expect_eq(view.hasClass(1, "missing"), false);
        expect_eq(view.parentOf(2), @as(stylo.ElementHandle, 1));
        expect_eq(view.isHovered(2), true);
        expect_eq(view.isEmpty(2), true);
        expect_eq(view.isEmpty(1), false);
        if (role := view.attr(2, "data-role")) {
            expect_eq(std.mem.eql(u8, role, "card"), true);
        } else {
            expect_eq(true, false);
        }

        let bloom_b: stylo.AncestorBloomFilter = stylo.AncestorBloomFilter.empty();
        view.pushToBloom(1, &bloom_b);
        expect_eq(bloom_b.mightContainTag("MAIN"), true);
        expect_eq(bloom_b.mightContainId("app"), true);
        expect_eq(bloom_b.mightContainClass("container"), true);
        expect_eq(bloom_b.mightContainClass("dark-theme"), true);

        bloom_a.merge(bloom_b);
        expect_eq(bloom_a.mightContain("section"), true);
        expect_eq(bloom_a.mightContainTag("main"), true);

        bloom_a.clear();
        expect_eq(bloom_a.isEmpty(), true);
        expect_eq(bloom_a.mightContainTag("main"), false);
    });

    test("2. RuleTree prefix sharing & CascadePriority (@layer + !important reversal)", () => {
        // Normal @layer: later layer (layer 2) > earlier layer (layer 1); unlayered > layered
        const p_layer1: stylo.CascadePriority = stylo.CascadePriority.make(.Author, false, 1, 0x000100, 10);
        const p_layer2: stylo.CascadePriority = stylo.CascadePriority.make(.Author, false, 2, 0x000001, 5);
        const p_unlayered: stylo.CascadePriority = stylo.CascadePriority.make(.Author, false, stylo.UNLAYERED_ORDER, 0x000001, 1);
        expect_eq(p_layer2.compare(p_layer1), @as(i8, 1));
        expect_eq(p_unlayered.compare(p_layer2), @as(i8, 1));

        // !important @layer: CSS Cascade 5 reverses layer order! Earlier layer (layer 1) > later layer (layer 2) > unlayered !important
        const p_imp_layer1: stylo.CascadePriority = stylo.CascadePriority.make(.Author, true, 1, 0x000001, 1);
        const p_imp_layer2: stylo.CascadePriority = stylo.CascadePriority.make(.Author, true, 2, 0x010000, 99);
        const p_imp_unlayered: stylo.CascadePriority = stylo.CascadePriority.make(.Author, true, stylo.UNLAYERED_ORDER, 0x010000, 99);
        expect_eq(p_imp_layer1.compare(p_imp_layer2), @as(i8, 1));
        expect_eq(p_imp_layer2.compare(p_imp_unlayered), @as(i8, 1));
        expect_eq(p_imp_unlayered.compare(p_unlayered), @as(i8, 1));

        // Origin precedence: Important UA > Important Author > Normal Author > Normal UA
        const p_ua_norm: stylo.CascadePriority = stylo.CascadePriority.make(.UserAgent, false, stylo.UNLAYERED_ORDER, 1, 1);
        const p_ua_imp: stylo.CascadePriority = stylo.CascadePriority.make(.UserAgent, true, stylo.UNLAYERED_ORDER, 1, 1);
        expect_eq(p_unlayered.compare(p_ua_norm), @as(i8, 1));
        expect_eq(p_ua_imp.compare(p_imp_layer1), @as(i8, 1));

        // RuleTree shared prefix deduplication
        let tree: stylo.RuleTree = stylo.RuleTree.init(std.heap.page_allocator) catch unreachable;
        defer tree.deinit();

        const r1 = stylo.StyleRuleRef{ rule_id: 10, priority: p_ua_norm, layer_id: stylo.UNLAYERED_ORDER, important: false };
        const r2 = stylo.StyleRuleRef{ rule_id: 20, priority: p_layer1, layer_id: 1, important: false };
        const r3 = stylo.StyleRuleRef{ rule_id: 30, priority: p_unlayered, layer_id: stylo.UNLAYERED_ORDER, important: false };
        const r4 = stylo.StyleRuleRef{ rule_id: 40, priority: p_imp_layer1, layer_id: 1, important: true };

        const chain_a: [3]stylo.StyleRuleRef = [r1, r2, r3];
        const chain_b: [3]stylo.StyleRuleRef = [r1, r2, r3];
        const chain_c: [3]stylo.StyleRuleRef = [r1, r2, r4];

        const id_a: u32 = tree.insertOrderedChain(chain_a[0..]) catch unreachable;
        const id_b: u32 = tree.insertOrderedChain(chain_b[0..]) catch unreachable;
        expect_eq(id_a, id_b);
        expect_eq(tree.nodeCount(), @as(usize, 4)); // root + r1 + r2 + r3

        const id_c: u32 = tree.insertOrderedChain(chain_c[0..]) catch unreachable;
        expect_eq(id_c != id_a, true);
        expect_eq(tree.nodeCount(), @as(usize, 5)); // shared root->r1->r2, only r4 added

        let collected: [8]stylo.StyleRuleRef = [stylo.StyleRuleRef{}; 8];
        const n: usize = tree.collectChain(id_c, collected[0..]);
        expect_eq(n, @as(usize, 3));
        expect_eq(collected[0].rule_id, @as(u32, 10));
        expect_eq(collected[1].rule_id, @as(u32, 20));
        expect_eq(collected[2].rule_id, @as(u32, 40));
    });

    test("3. ComputedValues.inheritFrom & Relative Units (em/rem/vw/cqw/pt/ch)", () => {
        const ctx = stylo.StyleContext{
            root_font_size: 20.0,
            parent_font_size: 24.0,
            viewport_w: 1000.0,
            viewport_h: 500.0,
            container_w: 400.0,
            container_h: 200.0,
        };

        expect_eq(approxEq(stylo.resolveLengthPx("2em", &ctx, 16.0).?, 32.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("1.5rem", &ctx, 16.0).?, 30.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("10vw", &ctx, 16.0).?, 100.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("20vh", &ctx, 16.0).?, 100.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("25cqw", &ctx, 16.0).?, 100.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("50cqh", &ctx, 16.0).?, 100.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("12pt", &ctx, 16.0).?, 16.0), true);
        expect_eq(approxEq(stylo.resolveLengthPx("4ch", &ctx, 16.0).?, 32.0), true);

        let parent: stylo.ComputedValues = stylo.ComputedValues.initial();
        parent.applyDeclaration("font-size", "24px", &ctx, null);
        parent.applyDeclaration("color", "#ff0000", &ctx, null);
        parent.applyDeclaration("direction", "rtl", &ctx, null);
        parent.applyDeclaration("display", "flex", &ctx, null);
        parent.applyDeclaration("padding-top", "12px", &ctx, null);

        let child: stylo.ComputedValues = stylo.ComputedValues.inheritFrom(&parent);
        // Inherited properties copied from parent
        expect_eq(approxEq(child.inherited_font.font_size_px, 24.0), true);
        expect_eq(child.inherited_text.color.r, @as(u8, 255));
        expect_eq(child.inherited_box.direction == .Rtl, true);
        // Reset properties restored to CSS initial values
        expect_eq(child.box.display == .Inline, true);
        expect_eq(approxEq(child.mpb.padding_top_px, 0.0), true);
    });

    test("4. Logical Properties in LTR vs RTL & currentColor", () => {
        const ctx = stylo.StyleContext{};

        // LTR: margin-inline-start -> margin-left, inset-inline-start -> left
        let ltr_style: stylo.ComputedValues = stylo.ComputedValues.initial();
        ltr_style.applyDeclaration("direction", "ltr", &ctx, null);
        ltr_style.applyDeclaration("margin-inline-start", "18px", &ctx, null);
        ltr_style.applyDeclaration("padding-block-end", "14px", &ctx, null);
        ltr_style.applyDeclaration("inset-inline-start", "9px", &ctx, null);
        expect_eq(approxEq(ltr_style.mpb.margin_left.value, 18.0), true);
        expect_eq(approxEq(ltr_style.mpb.margin_right.value, 0.0), true);
        expect_eq(approxEq(ltr_style.mpb.padding_bottom_px, 14.0), true);
        expect_eq(approxEq(ltr_style.position.left.value, 9.0), true);

        // RTL: margin-inline-start -> margin-right, inset-inline-start -> right
        let rtl_style: stylo.ComputedValues = stylo.ComputedValues.initial();
        rtl_style.applyDeclaration("direction", "rtl", &ctx, null);
        rtl_style.applyDeclaration("margin-inline-start", "22px", &ctx, null);
        rtl_style.applyDeclaration("inset-inline-start", "11px", &ctx, null);
        expect_eq(approxEq(rtl_style.mpb.margin_right.value, 22.0), true);
        expect_eq(approxEq(rtl_style.mpb.margin_left.value, 0.0), true);
        expect_eq(approxEq(rtl_style.position.right.value, 11.0), true);

        // currentColor resolves to element's computed color
        rtl_style.applyDeclaration("color", "rgb(10, 20, 30)", &ctx, null);
        rtl_style.applyDeclaration("border-color", "currentColor", &ctx, null);
        expect_eq(rtl_style.mpb.border_top_color.r, @as(u8, 10));
        expect_eq(rtl_style.mpb.border_top_color.g, @as(u8, 20));
        expect_eq(rtl_style.mpb.border_top_color.b, @as(u8, 30));
    });

    test("5. CSS-wide Keywords: initial, inherit, unset, revert", () => {
        const ctx = stylo.StyleContext{};
        let parent: stylo.ComputedValues = stylo.ComputedValues.initial();
        parent.applyDeclaration("color", "#00ff00", &ctx, null);
        parent.applyDeclaration("display", "grid", &ctx, null);
        parent.applyDeclaration("padding-left", "30px", &ctx, null);

        let child: stylo.ComputedValues = stylo.ComputedValues.inheritFrom(&parent);
        // Override then apply keywords
        child.applyDeclaration("color", "#0000ff", &ctx, &parent);
        expect_eq(child.inherited_text.color.b, @as(u8, 255));

        // initial resets color to black
        child.applyDeclaration("color", "initial", &ctx, &parent);
        expect_eq(child.inherited_text.color.r, @as(u8, 0));
        expect_eq(child.inherited_text.color.g, @as(u8, 0));
        expect_eq(child.inherited_text.color.b, @as(u8, 0));

        // unset on inherited property inherits parent's green
        child.applyDeclaration("color", "unset", &ctx, &parent);
        expect_eq(child.inherited_text.color.g, @as(u8, 255));

        // inherit on non-inherited property copies parent's grid & padding-left
        child.applyDeclaration("display", "inherit", &ctx, &parent);
        child.applyDeclaration("padding-left", "inherit", &ctx, &parent);
        expect_eq(child.box.display == .Grid, true);
        expect_eq(approxEq(child.mpb.padding_left_px, 30.0), true);

        // unset / revert on non-inherited property resets to initial
        child.applyDeclaration("display", "unset", &ctx, &parent);
        child.applyDeclaration("padding-left", "revert", &ctx, &parent);
        expect_eq(child.box.display == .Inline, true);
        expect_eq(approxEq(child.mpb.padding_left_px, 0.0), true);
    });

    test("6. SelectorMatcher: Specificity, Attr ops, Combinators, Pseudo-classes & Bloom pruning", () => {
        // 24-bit specificity: (ids << 16) | (classes << 8) | elements
        expect_eq(stylo.SelectorMatcher.computeSpecificity("*"), @as(u32, 0x000000));
        expect_eq(stylo.SelectorMatcher.computeSpecificity("div"), @as(u32, 0x000001));
        expect_eq(stylo.SelectorMatcher.computeSpecificity("div.card"), @as(u32, 0x000101));
        expect_eq(stylo.SelectorMatcher.computeSpecificity("#app > ul.list li:nth-child(2)"), @as(u32, 0x010202));
        expect_eq(stylo.SelectorMatcher.computeSpecificity(":where(#app .card)"), @as(u32, 0x000000));
        expect_eq(stylo.SelectorMatcher.computeSpecificity(":is(#app, .card) span"), @as(u32, 0x010001));

        let tree = MockTree{};
        tree.nodes[1] = MockNode{ tag: "main", id: "app", cls: "container", first_child: 2 };
        tree.nodes[2] = MockNode{ tag: "article", id: "post-1", cls: "card featured", parent: 1, next_sibling: 3, hovered: true };
        tree.nodes[3] = MockNode{ tag: "span", id: "badge", cls: "pill", parent: 1, prev_sibling: 2 };

        const view = stylo.ElementView{
            ctx: unsafe { @intFromPtr(&tree) },
            tag_name: mockTag,
            id: mockId,
            class_name: mockClass,
            get_attr: mockAttr,
            parent: mockParent,
            prev_sibling: mockPrev,
            next_sibling: mockNext,
            first_child: mockFirstChild,
            is_element: mockIsElement,
            is_empty: mockIsEmpty,
            is_hovered: mockIsHovered,
            is_focused: mockAlwaysFalse,
            is_checked: mockAlwaysFalse,
            is_disabled: mockAlwaysFalse,
        };

        let bloom: stylo.AncestorBloomFilter = stylo.AncestorBloomFilter.empty();
        view.pushToBloom(1, &bloom);

        expect_eq(stylo.SelectorMatcher.matches(&view, 2, "MAIN#app > article.card[data-role='CARD' i]:hover", &bloom), true);
        expect_eq(stylo.SelectorMatcher.matches(&view, 2, "[data-role^='ca'][data-role$='rd'][data-role*='ar']", &bloom), true);
        expect_eq(stylo.SelectorMatcher.matches(&view, 2, "section article.card", &bloom), false); // pruned by bloom
        expect_eq(stylo.SelectorMatcher.matches(&view, 3, "article.card + span.pill", &bloom), true);
        expect_eq(stylo.SelectorMatcher.matches(&view, 3, "article ~ span:nth-child(2)", &bloom), true);
        expect_eq(stylo.SelectorMatcher.matches(&view, 3, ":not(.card):is(span, div)", &bloom), true);
        expect_eq(stylo.SelectorMatcher.matches(&view, 1, ":root", null), true);
    });

    test("7. End-to-End HTML Document + Stylo StyleResolver (@layer, !important, var(), :nth-child, >/~, RTL, inline)", () => {
        const html =
            "<html><head><style>" ++
            ":root { --brand: #123456; --pad: 14px; }" ++
            "@layer base, theme;" ++
            "@layer base {" ++
            "  .item { color: #ff0000; padding-top: 4px; opacity: 0.5 !important; }" ++
            "}" ++
            "@layer theme {" ++
            "  .item { color: var(--brand, #000000); padding-top: var(--pad, 6px); opacity: 0.9 !important; }" ++
            "}" ++
            "#list > li:nth-child(2) { background-color: var(--missing-bg, #00ff00); font-weight: bold; }" ++
            "#first ~ li.rtl-item { direction: rtl; margin-inline-start: 24px; }" ++
            "@media (min-width: 800px) { #list > li.media-hit { padding-left: 32px; } }" ++
            "</style></head>" ++
            "<body>" ++
            "  <ul id=\"list\">" ++
            "    <li id=\"first\" class=\"item\">One</li>" ++
            "    <li id=\"second\" class=\"item rtl-item media-hit\">Two</li>" ++
            "    <li id=\"third\" class=\"item\" style=\"color: #abcdef; padding-top: 20px;\">Three</li>" ++
            "  </ul>" ++
            "</body></html>";

        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc: Document = Document.init(alloc) catch unreachable;
        defer doc.deinit();
        doc.parseHtml(html) catch unreachable;

        const styles = resolveDocumentStyles(alloc, &doc, "", 1024.0, 768.0) catch unreachable;
        defer alloc.free(styles);

        const first_id = doc.getElementById("first");
        const second_id = doc.getElementById("second");
        const third_id = doc.getElementById("third");
        expect_eq(first_id != NULL_NODE, true);
        expect_eq(second_id != NULL_NODE, true);
        expect_eq(third_id != NULL_NODE, true);

        // #first:
        // - normal @layer theme beats @layer base: color = var(--brand) = #123456 (0x12, 0x34, 0x56), padding-top = 14px
        // - !important @layer base beats @layer theme (CSS Cascade 5 reversal): opacity = 0.5
        const s1 = styles[@as(usize, first_id)];
        expect_eq(s1.inherited_text.color.r, @as(u8, 0x12));
        expect_eq(s1.inherited_text.color.g, @as(u8, 0x34));
        expect_eq(s1.inherited_text.color.b, @as(u8, 0x56));
        expect_eq(approxEq(s1.mpb.padding_top_px, 14.0), true);
        expect_eq(approxEq(s1.effects.opacity, 0.5), true);

        // #second:
        // - #list > li:nth-child(2): background-color = var(--missing-bg, #00ff00) -> rgb(0, 255, 0), font-weight = 700
        // - #first ~ li.rtl-item: direction = rtl, margin-inline-start: 24px -> margin_right = 24px, margin_left = 0px
        // - @media (min-width: 800px) with vw=1024: padding-left = 32px
        const s2 = styles[@as(usize, second_id)];
        expect_eq(s2.effects.background_color.r, @as(u8, 0));
        expect_eq(s2.effects.background_color.g, @as(u8, 255));
        expect_eq(s2.effects.background_color.b, @as(u8, 0));
        expect_eq(s2.inherited_font.font_weight, @as(u16, 700));
        expect_eq(s2.inherited_box.direction == .Rtl, true);
        expect_eq(approxEq(s2.mpb.margin_right.value, 24.0), true);
        expect_eq(approxEq(s2.mpb.margin_left.value, 0.0), true);
        expect_eq(approxEq(s2.mpb.padding_left_px, 32.0), true);

        // #third:
        // - inline style overrides normal @layer theme: color = #abcdef (0xab, 0xcd, 0xef), padding-top = 20px
        // - !important @layer base still wins over normal inline: opacity = 0.5
        const s3 = styles[@as(usize, third_id)];
        expect_eq(s3.inherited_text.color.r, @as(u8, 0xab));
        expect_eq(s3.inherited_text.color.g, @as(u8, 0xcd));
        expect_eq(s3.inherited_text.color.b, @as(u8, 0xef));
        expect_eq(approxEq(s3.mpb.padding_top_px, 20.0), true);
        expect_eq(approxEq(s3.effects.opacity, 0.5), true);
    });

    test("8. CSS4 Selectors & SelectorClockCache (:has, :is, :where, :nth-of-type, :lang, ::marker)", () => {
        runTest8Css4Selectors()?;
    });

    test("9. CSS Math (calc/min/max/clamp), Extended Colors (hsl/oklch/color-mix) & formatListMarker", () => {
        runTest9MathColorsMarker()?;
    });

    test("10. @supports, @container & Moli ResolvedLayoutStyle ComputedValues fields", () => {
        runTest10SupportsContainerMoli()?;
    });
}

fn runTest8Css4Selectors()! {
    const html =
        "<html lang=\"en-US\"><body>" ++
        "  <div id=\"box\" class=\"card\" data-role=\"Hero\">" ++
        "    <span id=\"b1\" class=\"badge\">1</span>" ++
        "    <p id=\"p1\">First P</p>" ++
        "    <p id=\"p2\">Second P</p>" ++
        "  </div>" ++
        "</body></html>";

    const alloc: std.mem.Allocator = std.heap.page_allocator;
    let doc: Document = Document.init(alloc) catch unreachable;
    defer doc.deinit();
    doc.parseHtml(html) catch unreachable;

    const view = makeDocumentElementView(&doc);
    const box_id = doc.getElementById("box");
    const p1_id = doc.getElementById("p1");
    const p2_id = doc.getElementById("p2");

    expect_eq(stylo.SelectorMatcher.matches(&view, box_id, "div:has(> .badge)", null), true);
    expect_eq(stylo.SelectorMatcher.matches(&view, box_id, "div:has(> .missing)", null), false);
    expect_eq(stylo.SelectorMatcher.matches(&view, box_id, "div[data-role='hero' i]", null), true);
    expect_eq(stylo.SelectorMatcher.matches(&view, box_id, "div[data-role='hero' s]", null), false);
    expect_eq(stylo.SelectorMatcher.matches(&view, p1_id, "p:first-of-type", null), true);
    expect_eq(stylo.SelectorMatcher.matches(&view, p2_id, "p:nth-of-type(2)", null), true);
    expect_eq(stylo.SelectorMatcher.matches(&view, p2_id, "p:nth-last-child(1)", null), true);
    expect_eq(stylo.SelectorMatcher.matches(&view, p2_id, ":lang(en)", null), true);
    expect_eq(stylo.SelectorMatcher.computeSpecificity(":where(#a, .b)"), @as(u32, 0));
    expect_eq(stylo.SelectorMatcher.computeSpecificity(":is(#a, .b)") > stylo.SelectorMatcher.computeSpecificity(".b"), true);
    expect_eq(stylo.SelectorMatcher.extractPseudoElement("li::marker") == .Marker, true);
}

fn runTest9MathColorsMarker()! {
    const ctx = stylo.StyleContext{};
    const c1 = stylo.evalCssMathPx("calc(100px + 2 * 10px)", &ctx, 16.0, 200.0);
    expect_eq(c1 != null && approxEq(c1.?, 120.0), true);
    const c2 = stylo.evalCssMathPx("min(80px, 50px + 20px)", &ctx, 16.0, 200.0);
    expect_eq(c2 != null && approxEq(c2.?, 70.0), true);
    const c3 = stylo.evalCssMathPx("max(10px, 2rem)", &ctx, 16.0, 200.0);
    expect_eq(c3 != null && approxEq(c3.?, 32.0), true);
    const c4 = stylo.evalCssMathPx("clamp(10px, 50px, 30px)", &ctx, 16.0, 200.0);
    expect_eq(c4 != null && approxEq(c4.?, 30.0), true);

    const cur = stylo.RgbaColor.rgba(10, 20, 30, 255);
    const green = stylo.parseCssColor("hsl(120deg, 100%, 50%)", cur);
    expect_eq(green != null && green.?.g >= 254 && green.?.r <= 1, true);
    const mixed = stylo.parseCssColor("color-mix(in srgb, #ff0000 50%, #0000ff 50%)", cur);
    expect_eq(mixed != null && mixed.?.r >= 126 && mixed.?.r <= 129 && mixed.?.b >= 126 && mixed.?.b <= 129, true);

    let buf: [32]u8 = [0; 32];
    const roman = stylo.formatListMarker(.LowerRoman, 14, buf[0..]);
    expect_eq(std.mem.eql(u8, roman, "xiv."), true);
}

fn runTest10SupportsContainerMoli()! {
    expect_eq(stylo.evalSupportsCondition("(display: grid) and (not (foo-bar: 1))"), true);
    expect_eq(stylo.evalContainerCondition("(min-width: 400px) and (max-width: 900px)", 600.0, 400.0), true);
    expect_eq(stylo.evalContainerCondition("(width > 800px)", 600.0, 400.0), false);

    const html =
        "<html><head><style>" ++
        "@supports (display: flex) {" ++
        "  #target {" ++
        "    aspect-ratio: 16 / 9;" ++
        "    transform: translate(10px, 20px) scale(2);" ++
        "    mix-blend-mode: multiply;" ++
        "    isolation: isolate;" ++
        "    contain: layout paint;" ++
        "    will-change: transform;" ++
        "    pointer-events: none;" ++
        "    text-transform: uppercase;" ++
        "    vertical-align: middle;" ++
        "    outline: 2px solid #ff0000;" ++
        "    text-decoration: underline;" ++
        "    grid-auto-flow: column dense;" ++
        "    content: \"hi\";" ++
        "    width: calc(50px + 25px);" ++
        "  }" ++
        "}" ++
        "</style></head><body><div id=\"target\">T</div></body></html>";

    const alloc: std.mem.Allocator = std.heap.page_allocator;
    let doc: Document = Document.init(alloc) catch unreachable;
    defer doc.deinit();
    doc.parseHtml(html) catch unreachable;

    const styles = resolveDocumentStyles(alloc, &doc, "", 1024.0, 768.0) catch unreachable;
    defer alloc.free(styles);

    const tid = doc.getElementById("target");
    const st = styles[@as(usize, tid)];
    expect_eq(approxEq(st.box.width.value, 75.0), true);
    expect_eq(st.containment.aspect_ratio != null && approxEq(st.containment.aspect_ratio.?, 16.0 / 9.0), true);
    expect_eq(st.visual.has_transform, true);
    expect_eq(st.visual.establishes_transform_containing_block, true);
    expect_eq(approxEq(st.visual.transform_matrix[0], 2.0), true);
    expect_eq(approxEq(st.visual.transform_matrix[4], 10.0), true);
    expect_eq(approxEq(st.visual.transform_matrix[5], 20.0), true);
    expect_eq(st.visual.mix_blend_mode == .Multiply, true);
    expect_eq(st.visual.isolation == .Isolate, true);
    expect_eq(st.containment.contain_layout && st.containment.contain_paint, true);
    expect_eq(st.containment.will_change_stacking_context, true);
    expect_eq(st.visual.pointer_events_none, true);
    expect_eq(st.text_extra.text_transform == .Uppercase, true);
    expect_eq(st.text_extra.vertical_align == .Middle, true);
    expect_eq(approxEq(st.visual.outline_width_px, 2.0), true);
    expect_eq((st.text_extra.text_decoration_line & stylo.TEXT_DECORATION_UNDERLINE) != 0, true);
    expect_eq(st.grid_extra.grid_auto_flow == .ColumnDense, true);
    expect_eq(st.generated.content_kind == .String && std.mem.eql(u8, st.generated.contentStr(), "hi"), true);
}
