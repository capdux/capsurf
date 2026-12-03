// test/unit/ax/test_semantic_tree.cp
// Unit tests for CapSurf Native AI Semantic Tree Engine (src/ax/semantic_tree.cp)

import { test, expect_eq } from "cap:test";
import { Document, NodeId, NULL_NODE } from "../../../src/dom/dom.cp";
import { SemanticTree, SemanticNode } from "../../../src/ax/semantic_tree.cp";

fn findByRoleAndName(tree: *const SemanticTree, role: []const u8, name: []const u8): (*const SemanticNode)? {
    let i: usize = 0;
    while (i < tree.nodes.items.len) : (i += 1) {
        const n = &tree.nodes.items[i];
        if (std.mem.eql(u8, n.role, role) && std.mem.eql(u8, n.name, name)) {
            return n;
        }
    }
    return null;
}

fn findByRole(tree: *const SemanticTree, role: []const u8): (*const SemanticNode)? {
    let i: usize = 0;
    while (i < tree.nodes.items.len) : (i += 1) {
        const n = &tree.nodes.items[i];
        if (std.mem.eql(u8, n.role, role)) {
            return n;
        }
    }
    return null;
}

fn main() {
    test("1. Role derivation (explicit ARIA + implicit HTML roles)", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<!DOCTYPE html><html><head><title>Semantic Demo</title></head><body>" ++
            "<header><nav aria-label=\"Primary\"><a href=\"https://capsurf.dev\">Docs</a></nav></header>" ++
            "<main>" ++
            "<h1>Main Title</h1><h3>Sub Title</h3>" ++
            "<article><section aria-label=\"Highlights\"><button>Go</button></section></article>" ++
            "<aside>Sidebar</aside>" ++
            "<form aria-label=\"User Form\">" ++
            "  <input type=\"text\" value=\"alice\" placeholder=\"User\">" ++
            "  <input type=\"checkbox\" checked aria-label=\"Agree\">" ++
            "  <input type=\"radio\" aria-label=\"OptA\">" ++
            "  <input type=\"submit\" value=\"Send\">" ++
            "  <input type=\"number\" value=\"42\" aria-label=\"Age\">" ++
            "  <input type=\"range\" value=\"50\" aria-label=\"Vol\">" ++
            "  <input type=\"date\" aria-label=\"Date\">" ++
            "  <textarea aria-label=\"Bio\">Hello CP</textarea>" ++
            "  <select aria-label=\"Country\"><option selected>AU</option><option>US</option></select>" ++
            "  <select multiple aria-label=\"Tags\"><option>Fast</option></select>" ++
            "</form>" ++
            "<ul><li>One</li></ul>" ++
            "<table><tr><th>Col</th></tr><tr><td>Val</td></tr></table>" ++
            "<img src=\"a.png\" alt=\"Logo\">" ++
            "<dialog>Modal</dialog>" ++
            "<div role=\"unknown tab\" aria-selected=\"true\">Tab 1</div>" ++
            "</main>" ++
            "<footer>Foot</footer>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;

        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // RootWebArea with document title
        expect_eq(tree.nodes.items.len > 0, true);
        expect_eq(std.mem.eql(u8, tree.nodes.items[0].role, "RootWebArea"), true);
        expect_eq(std.mem.eql(u8, tree.nodes.items[0].name, "Semantic Demo"), true);

        // Landmarks
        expect_eq(findByRole(&tree, "banner") != null, true);
        expect_eq(findByRoleAndName(&tree, "navigation", "Primary") != null, true);
        expect_eq(findByRole(&tree, "main") != null, true);
        expect_eq(findByRole(&tree, "article") != null, true);
        expect_eq(findByRoleAndName(&tree, "region", "Highlights") != null, true);
        expect_eq(findByRole(&tree, "complementary") != null, true);
        expect_eq(findByRole(&tree, "contentinfo") != null, true);
        expect_eq(findByRole(&tree, "form") != null, true);
        expect_eq(findByRole(&tree, "dialog") != null, true);

        // Link + URL
        const link = findByRoleAndName(&tree, "link", "Docs");
        expect_eq(link != null, true);
        if (ln := link) {
            expect_eq(std.mem.eql(u8, ln.url, "https://capsurf.dev"), true);
        }

        // Headings + levels
        const h1 = findByRoleAndName(&tree, "heading", "Main Title");
        expect_eq(h1 != null, true);
        if (n := h1) expect_eq(n.level, 1);

        const h3 = findByRoleAndName(&tree, "heading", "Sub Title");
        expect_eq(h3 != null, true);
        if (n := h3) expect_eq(n.level, 3);

        // Inputs & controls
        const tb = findByRoleAndName(&tree, "textbox", "User");
        expect_eq(tb != null, true);
        if (n := tb) expect_eq(std.mem.eql(u8, n.value, "alice"), true);

        const cb = findByRoleAndName(&tree, "checkbox", "Agree");
        expect_eq(cb != null, true);
        if (n := cb) expect_eq(n.checked ?? false, true);

        const rad = findByRoleAndName(&tree, "radio", "OptA");
        expect_eq(rad != null, true);
        if (n := rad) expect_eq(n.checked ?? true, false);

        expect_eq(findByRoleAndName(&tree, "button", "Send") != null, true);
        expect_eq(findByRoleAndName(&tree, "spinbutton", "Age") != null, true);
        expect_eq(findByRoleAndName(&tree, "slider", "Vol") != null, true);
        expect_eq(findByRoleAndName(&tree, "combobox", "Date") != null, true);

        const bio = findByRoleAndName(&tree, "textbox", "Bio");
        expect_eq(bio != null, true);
        if (n := bio) expect_eq(std.mem.eql(u8, n.value, "Hello CP"), true);

        const country = findByRoleAndName(&tree, "combobox", "Country");
        expect_eq(country != null, true);
        if (n := country) expect_eq(std.mem.eql(u8, n.value, "AU"), true);

        expect_eq(findByRoleAndName(&tree, "listbox", "Tags") != null, true);

        // List, table, img, explicit fallback role
        expect_eq(findByRole(&tree, "list") != null, true);
        expect_eq(findByRole(&tree, "listitem") != null, true);
        expect_eq(findByRole(&tree, "table") != null, true);
        expect_eq(findByRole(&tree, "row") != null, true);
        expect_eq(findByRoleAndName(&tree, "columnheader", "Col") != null, true);
        expect_eq(findByRoleAndName(&tree, "cell", "Val") != null, true);
        expect_eq(findByRoleAndName(&tree, "img", "Logo") != null, true);

        const tab = findByRoleAndName(&tree, "tab", "Tab 1");
        expect_eq(tab != null, true);
        if (n := tab) expect_eq(n.selected ?? false, true);
    });

    test("2. AccName priority & ARIA/HTML states", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<span id=\"lbl1\">Labelled Name</span>" ++
            "<button aria-label=\"Direct Label\" aria-labelledby=\"lbl1\" title=\"Tip\">Inner</button>" ++
            "<button aria-labelledby=\"lbl1\" title=\"Tip\">Inner2</button>" ++
            "<label for=\"email\">Email Address</label>" ++
            "<input id=\"email\" type=\"text\" placeholder=\"you@example.com\" disabled>" ++
            "<label>Wrapped Check <input type=\"checkbox\" aria-checked=\"true\"></label>" ++
            "<button aria-expanded=\"false\">Menu</button>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // aria-label beats aria-labelledby, title, and text
        expect_eq(findByRoleAndName(&tree, "button", "Direct Label") != null, true);
        // aria-labelledby beats title and text
        expect_eq(findByRoleAndName(&tree, "button", "Labelled Name") != null, true);
        // <label for="email"> beats placeholder, and disabled=true
        const email = findByRoleAndName(&tree, "textbox", "Email Address");
        expect_eq(email != null, true);
        if (n := email) {
            expect_eq(n.disabled, true);
        }
        // ancestor <label> + aria-checked="true"
        const wcb = findByRoleAndName(&tree, "checkbox", "Wrapped Check");
        expect_eq(wcb != null, true);
        if (n := wcb) {
            expect_eq(n.checked ?? false, true);
        }
        // aria-expanded="false"
        const menu = findByRoleAndName(&tree, "button", "Menu");
        expect_eq(menu != null, true);
        if (n := menu) {
            expect_eq(n.expanded != null, true);
            expect_eq(n.expanded ?? true, false);
        }
    });

    test("3. Hidden/script skipping & generic wrapper collapsing", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><head><meta charset=\"utf-8\"><link rel=\"stylesheet\" href=\"a.css\"><style>.x{}</style></head><body>" ++
            "<script>var secret = 1;</script>" ++
            "<noscript><p>No JS</p></noscript>" ++
            "<template><button>In Template</button></template>" ++
            "<div hidden><button>Hidden Attr</button></div>" ++
            "<div aria-hidden=\"true\"><button>Aria Hidden</button></div>" ++
            "<div style=\"display: none\"><button>Display None</button></div>" ++
            "<div style=\"color: red; visibility: hidden;\"><button>Vis Hidden</button></div>" ++
            "<input type=\"hidden\" value=\"tok\">" ++
            "<div><span><div><button>Survived</button></div></span></div>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // Only RootWebArea + button: Survived should remain (all generic div/span/html/body collapsed!)
        expect_eq(tree.nodes.items.len, 2);
        expect_eq(std.mem.eql(u8, tree.nodes.items[0].role, "RootWebArea"), true);
        expect_eq(std.mem.eql(u8, tree.nodes.items[1].role, "button"), true);
        expect_eq(std.mem.eql(u8, tree.nodes.items[1].name, "Survived"), true);
        expect_eq(tree.nodes.items[1].parent_id, tree.nodes.items[0].node_id);
        expect_eq(tree.nodes.items[0].child_ids.items.len, 1);
    });

    test("4. Cross-frame attachChildFrame & exact renderText / renderJson output", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let parent_doc = Document.init(alloc) catch unreachable;
        defer parent_doc.deinit();
        parent_doc.parseHtml("<html><body><a href=\"https://example.com/a\">A</a><iframe id=\"f1\"></iframe></body></html>") catch unreachable;

        let child_doc = Document.init(alloc) catch unreachable;
        defer child_doc.deinit();
        child_doc.parseHtml("<html><body><button>Child action</button></body></html>") catch unreachable;

        let parent_tree = SemanticTree.buildFromDocument(alloc, &parent_doc) catch unreachable;
        defer parent_tree.deinit();

        let child_tree = SemanticTree.buildFromDocument(alloc, &child_doc) catch unreachable;
        defer child_tree.deinit();

        const iframe_nid = parent_doc.getElementById("f1");
        expect_eq(iframe_nid != NULL_NODE, true);

        // Non-matching owner should be ignored
        const count_before = parent_tree.nodes.items.len;
        parent_tree.attachChildFrame(99999, child_tree.nodes.items) catch unreachable;
        expect_eq(parent_tree.nodes.items.len, count_before);

        // Matching iframe owner attaches child frame tree
        parent_tree.attachChildFrame(iframe_nid, child_tree.nodes.items) catch unreachable;
        expect_eq(parent_tree.nodes.items.len, count_before + child_tree.nodes.items.len);

        const rendered = parent_tree.renderText(alloc) catch unreachable;
        defer alloc.free(rendered);

        // Verify exact link arrow formatting & nested child button formatting
        expect_eq(std.mem.indexOf(u8, rendered, "- RootWebArea\n") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "  - link: A → https://example.com/a [backendNodeId=") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "  - Iframe [backendNodeId=") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "    - RootWebArea\n") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "      - button: Child action [backendNodeId=") != null, true);

        // Verify compact JSON output
        const json_out = parent_tree.renderJson(alloc) catch unreachable;
        defer alloc.free(json_out);
        expect_eq(json_out.len > 2 && json_out[0] == '[' && json_out[json_out.len - 1] == ']', true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"role\":\"Iframe\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"name\":\"Child action\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"url\":\"https://example.com/a\"") != null, true);
    });

    test("5. Non-recursive iterative renderText handles deep trees (2048 depth) & exact format", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let tree = SemanticTree.initEmpty(alloc);
        defer tree.deinit();

        // Build synthetic deep chain of 2048 nodes + sibling textbox with value
        const depth: u32 = 2048;
        const root_id = tree.addNode(SemanticNode{
            backend_node_id: 1,
            role: "RootWebArea",
            parent_id: 0,
        }) catch unreachable;

        let curr_parent = root_id;
        let i: u32 = 2;
        while (i <= depth) : (i += 1) {
            curr_parent = tree.addNode(SemanticNode{
                backend_node_id: i,
                role: "generic",
                parent_id: curr_parent,
            }) catch unreachable;
        }

        * = tree.addNode(SemanticNode{
            backend_node_id: depth + 1,
            role: "textbox",
            name: "Name",
            value: "value",
            parent_id: root_id,
        }) catch unreachable;

        const text = tree.renderText(alloc) catch unreachable;
        defer alloc.free(text);

        // Count lines
        let lines: usize = 1;
        for (c of text) {
            if (c == '\n') lines += 1;
        }
        expect_eq(lines, @as(usize, depth + 1));
        expect_eq(std.mem.startsWith(u8, text, "- RootWebArea [backendNodeId=1]\n"), true);
        expect_eq(std.mem.endsWith(u8, text, "  - textbox: Name = value [backendNodeId=2049]"), true);
    });

    test("6. Header/footer landmarks vs generic inside sectioning ancestors", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<header aria-label=\"Site Top\">Top</header>" ++
            "<main>" ++
            "  <header aria-label=\"Main Header\">MH</header>" ++
            "  <article>" ++
            "    <header aria-label=\"Article Header\">AH</header>" ++
            "    <footer aria-label=\"Article Footer\">AF</footer>" ++
            "  </article>" ++
            "  <aside><footer aria-label=\"Aside Footer\">ASF</footer></aside>" ++
            "  <nav><header aria-label=\"Nav Header\">NH</header></nav>" ++
            "  <section aria-label=\"Sec\"><footer aria-label=\"Sec Footer\">SF</footer></section>" ++
            "</main>" ++
            "<footer aria-label=\"Site Bottom\">Bottom</footer>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // Top-level header/footer are landmarks
        expect_eq(findByRoleAndName(&tree, "banner", "Site Top") != null, true);
        expect_eq(findByRoleAndName(&tree, "contentinfo", "Site Bottom") != null, true);

        // Nested inside main/article/aside/nav/section -> generic (NOT banner/contentinfo)
        expect_eq(findByRoleAndName(&tree, "banner", "Main Header") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Main Header") != null, true);
        expect_eq(findByRoleAndName(&tree, "banner", "Article Header") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Article Header") != null, true);
        expect_eq(findByRoleAndName(&tree, "contentinfo", "Article Footer") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Article Footer") != null, true);
        expect_eq(findByRoleAndName(&tree, "contentinfo", "Aside Footer") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Aside Footer") != null, true);
        expect_eq(findByRoleAndName(&tree, "banner", "Nav Header") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Nav Header") != null, true);
        expect_eq(findByRoleAndName(&tree, "contentinfo", "Sec Footer") == null, true);
        expect_eq(findByRoleAndName(&tree, "generic", "Sec Footer") != null, true);
    });

    test("7. Named vs unnamed section and form landmarks", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<section><button>In Unnamed Section</button></section>" ++
            "<section aria-label=\"Named Section\"><button>In Named Section</button></section>" ++
            "<form><button>In Unnamed Form</button></form>" ++
            "<form aria-label=\"Login Form\"><button>Sign In</button></form>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // Unnamed section/form collapse to generic and are omitted, preserving children
        expect_eq(findByRoleAndName(&tree, "region", "") == null, true);
        expect_eq(findByRoleAndName(&tree, "form", "") == null, true);
        expect_eq(findByRoleAndName(&tree, "button", "In Unnamed Section") != null, true);
        expect_eq(findByRoleAndName(&tree, "button", "In Unnamed Form") != null, true);

        // Named section/form become landmarks
        expect_eq(findByRoleAndName(&tree, "region", "Named Section") != null, true);
        expect_eq(findByRoleAndName(&tree, "form", "Login Form") != null, true);
    });

    test("8. Table semantics (caption, rowgroup, columnheader/rowheader, cell vs gridcell)", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<table>" ++
            "  <caption>Quarterly Sales</caption>" ++
            "  <thead><tr><th>Region</th><th>Q1</th></tr></thead>" ++
            "  <tbody><tr><th scope=\"row\">APAC</th><td>100</td></tr></tbody>" ++
            "  <tfoot><tr><th scope=\"rowgroup\">Total</th><td>100</td></tr></tfoot>" ++
            "</table>" ++
            "<table role=\"grid\" aria-label=\"Data Grid\">" ++
            "  <tr><td>Grid Val</td></tr>" ++
            "</table>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        expect_eq(findByRoleAndName(&tree, "table", "Quarterly Sales") != null, true);
        expect_eq(findByRoleAndName(&tree, "caption", "Quarterly Sales") != null, true);
        expect_eq(findByRole(&tree, "rowgroup") != null, true);
        expect_eq(findByRoleAndName(&tree, "columnheader", "Region") != null, true);
        expect_eq(findByRoleAndName(&tree, "rowheader", "APAC") != null, true);
        expect_eq(findByRoleAndName(&tree, "rowheader", "Total") != null, true);
        expect_eq(findByRoleAndName(&tree, "cell", "100") != null, true);
        expect_eq(findByRoleAndName(&tree, "grid", "Data Grid") != null, true);
        expect_eq(findByRoleAndName(&tree, "gridcell", "Grid Val") != null, true);
    });

    test("9. Extended HTML5 implicit roles (details/summary, dl/dt/dd, figure, progress/meter/output, search, menu, svg, math)", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<details open><summary>More Info</summary><p>Detail body</p></details>" ++
            "<details><summary>Closed Info</summary></details>" ++
            "<dl><dt>TermA</dt><dd>DefA</dd></dl>" ++
            "<figure><img src=\"c.png\" alt=\"Chart\"><figcaption>Sales Chart</figcaption></figure>" ++
            "<progress value=\"70\" max=\"100\" aria-label=\"Upload\"></progress>" ++
            "<meter value=\"0.6\" min=\"0\" max=\"1\" aria-label=\"Disk\"></meter>" ++
            "<output aria-label=\"Result\">OK</output>" ++
            "<search aria-label=\"Site Search\"><input type=\"search\" aria-label=\"Query\"></search>" ++
            "<menu aria-label=\"Actions\"><menuitem>Copy</menuitem></menu>" ++
            "<select aria-label=\"Fruit\"><optgroup label=\"Citrus\"><option selected>Orange</option></optgroup></select>" ++
            "<svg aria-label=\"Diagram\"></svg>" ++
            "<math aria-label=\"Equation\"></math>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // details/summary expanded state
        const open_sum = findByRoleAndName(&tree, "button", "More Info");
        expect_eq(open_sum != null, true);
        if (n := open_sum) expect_eq(n.expanded ?? false, true);

        const closed_sum = findByRoleAndName(&tree, "button", "Closed Info");
        expect_eq(closed_sum != null, true);
        if (n := closed_sum) {
            expect_eq(n.expanded != null, true);
            expect_eq(n.expanded ?? true, false);
        }

        // dl/dt/dd
        expect_eq(findByRole(&tree, "list") != null, true);
        expect_eq(findByRole(&tree, "term") != null, true);
        expect_eq(findByRole(&tree, "definition") != null, true);

        // figure/figcaption
        expect_eq(findByRoleAndName(&tree, "figure", "Sales Chart") != null, true);
        expect_eq(findByRoleAndName(&tree, "caption", "Sales Chart") != null, true);

        // progress, meter, output
        const prog = findByRoleAndName(&tree, "progressbar", "Upload");
        expect_eq(prog != null, true);
        if (n := prog) {
            expect_eq(std.mem.eql(u8, n.valuenow, "70"), true);
            expect_eq(std.mem.eql(u8, n.valuemin, "0"), true);
            expect_eq(std.mem.eql(u8, n.valuemax, "100"), true);
        }

        const mtr = findByRoleAndName(&tree, "meter", "Disk");
        expect_eq(mtr != null, true);
        if (n := mtr) {
            expect_eq(std.mem.eql(u8, n.valuenow, "0.6"), true);
            expect_eq(std.mem.eql(u8, n.valuemin, "0"), true);
            expect_eq(std.mem.eql(u8, n.valuemax, "1"), true);
        }

        const outp = findByRoleAndName(&tree, "status", "Result");
        expect_eq(outp != null, true);
        if (n := outp) {
            expect_eq(std.mem.eql(u8, n.live, "polite"), true);
        }

        // search, menu/menuitem, optgroup/option, svg, math
        expect_eq(findByRoleAndName(&tree, "search", "Site Search") != null, true);
        expect_eq(findByRoleAndName(&tree, "searchbox", "Query") != null, true);
        expect_eq(findByRoleAndName(&tree, "menu", "Actions") != null, true);
        expect_eq(findByRoleAndName(&tree, "menuitem", "Copy") != null, true);
        expect_eq(findByRole(&tree, "group") != null, true);
        expect_eq(findByRoleAndName(&tree, "option", "Orange") != null, true);
        expect_eq(findByRoleAndName(&tree, "graphics-document", "Diagram") != null, true);
        expect_eq(findByRoleAndName(&tree, "math", "Equation") != null, true);
    });

    test("10. Inert subtree inheritance & presentational role conflict resolution", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<div inert><button>Inert Button</button><a href=\"/x\">Inert Link</a></div>" ++
            "<button>Active Button</button>" ++
            "<button role=\"presentation\">Focusable Pres Button</button>" ++
            "<button disabled role=\"presentation\">Disabled Pres Button</button>" ++
            "<h2 role=\"none\" aria-label=\"Global Aria Heading\">H2</h2>" ++
            "<h2 role=\"none\">Presentational Heading</h2>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // Entire inert subtree must be skipped
        expect_eq(findByRoleAndName(&tree, "button", "Inert Button") == null, true);
        expect_eq(findByRoleAndName(&tree, "link", "Inert Link") == null, true);
        expect_eq(findByRoleAndName(&tree, "button", "Active Button") != null, true);

        // Focusable button ignores role="presentation" -> remains button
        expect_eq(findByRoleAndName(&tree, "button", "Focusable Pres Button") != null, true);
        // Disabled button is not focusable -> role="presentation" strips button role
        expect_eq(findByRoleAndName(&tree, "button", "Disabled Pres Button") == null, true);
        // Global ARIA property conflicts with role="none" -> remains heading
        expect_eq(findByRoleAndName(&tree, "heading", "Global Aria Heading") != null, true);
        // Non-focusable h2 without global ARIA -> role="none" strips heading role
        expect_eq(findByRoleAndName(&tree, "heading", "Presentational Heading") == null, true);
    });

    test("11. aria-labelledby multi-ID concatenation (incl. hidden targets) & aria-describedby / title description", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<span id=\"p1\" style=\"display:none\">Billing</span>" ++
            "<span id=\"p2\" aria-hidden=\"true\">Address</span>" ++
            "<span id=\"d1\" hidden>Must match</span>" ++
            "<span id=\"d2\">your card</span>" ++
            "<input type=\"text\" aria-labelledby=\"p1 p2\" aria-describedby=\"d1 d2\">" ++
            "<button aria-label=\"Save\" aria-description=\"Saves draft\">S</button>" ++
            "<button aria-label=\"Close\" title=\"Close dialog\">X</button>" ++
            "<button title=\"Only Title\"></button>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        // Multi-ID aria-labelledby + multi-ID aria-describedby (both referencing hidden nodes)
        const addr = findByRoleAndName(&tree, "textbox", "Billing Address");
        expect_eq(addr != null, true);
        if (n := addr) {
            expect_eq(std.mem.eql(u8, n.description, "Must match your card"), true);
        }

        // aria-description
        const save = findByRoleAndName(&tree, "button", "Save");
        expect_eq(save != null, true);
        if (n := save) {
            expect_eq(std.mem.eql(u8, n.description, "Saves draft"), true);
        }

        // title fallback as description when name came from aria-label
        const close_btn = findByRoleAndName(&tree, "button", "Close");
        expect_eq(close_btn != null, true);
        if (n := close_btn) {
            expect_eq(std.mem.eql(u8, n.description, "Close dialog"), true);
        }

        // When title was used as name, it must not duplicate as description
        const only_title = findByRoleAndName(&tree, "button", "Only Title");
        expect_eq(only_title != null, true);
        if (n := only_title) {
            expect_eq(n.description.len, 0);
        }
    });

    test("12. aria-owns child reparenting & cycle protection", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<ul id=\"list1\" aria-label=\"Items\" aria-owns=\"owned1 owned2\">" ++
            "  <li>Native</li>" ++
            "</ul>" ++
            "<div id=\"owned1\" role=\"listitem\">Owned One</div>" ++
            "<div id=\"owned2\" role=\"listitem\" aria-owns=\"list1\">Owned Two</div>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        const list_node = findByRoleAndName(&tree, "list", "Items");
        expect_eq(list_node != null, true);
        if (ln := list_node) {
            // 1 native child + 2 aria-owns children = 3 children
            expect_eq(ln.child_ids.items.len, 3);
            expect_eq(ln.owns.items.len, 2);

            const o1_id: u32 = ln.owns.items[0];
            const o2_id: u32 = ln.owns.items[1];
            const o1_idx = tree.findNodeIndexById(o1_id);
            const o2_idx = tree.findNodeIndexById(o2_id);
            expect_eq(o1_idx != null, true);
            expect_eq(o2_idx != null, true);
            if (idx1 := o1_idx) {
                expect_eq(tree.nodes.items[idx1].parent_id, ln.node_id);
            }
            if (idx2 := o2_idx) {
                expect_eq(tree.nodes.items[idx2].parent_id, ln.node_id);
                // Cycle back to list1 must be rejected
                expect_eq(tree.nodes.items[idx2].owns.items.len, 0);
            }
        }

        const json_out = tree.renderJson(alloc) catch unreachable;
        defer alloc.free(json_out);
        expect_eq(std.mem.indexOf(u8, json_out, "\"owns\":[") != null, true);
    });

    test("13. Full ARIA 1.2 states, range values & renderText/renderJson state annotations", () => {
        const alloc: std.mem.Allocator = std.heap.page_allocator;
        let doc = Document.init(alloc) catch unreachable;
        defer doc.deinit();

        const html =
            "<html><body>" ++
            "<h2 aria-label=\"Settings\">Settings</h2>" ++
            "<input type=\"text\" aria-label=\"Email\" required readonly aria-invalid=\"spelling\" aria-autocomplete=\"list\" placeholder=\"a@b.c\">" ++
            "<input type=\"range\" aria-label=\"Volume\" min=\"0\" max=\"100\" value=\"45\" aria-valuetext=\"45 percent\">" ++
            "<button aria-label=\"Bold\" aria-pressed=\"true\" aria-haspopup=\"menu\" aria-expanded=\"false\">B</button>" ++
            "<div role=\"listbox\" aria-label=\"Multi\" aria-multiselectable=\"true\" aria-orientation=\"vertical\">" ++
            "  <div role=\"option\" aria-selected=\"true\">Alpha</div>" ++
            "</div>" ++
            "<div role=\"alertdialog\" aria-label=\"Confirm\" aria-modal=\"true\" aria-busy=\"true\" aria-live=\"assertive\">Sure?</div>" ++
            "</body></html>";

        doc.parseHtml(html) catch unreachable;
        let tree = SemanticTree.buildFromDocument(alloc, &doc) catch unreachable;
        defer tree.deinit();

        const email = findByRoleAndName(&tree, "textbox", "Email");
        expect_eq(email != null, true);
        if (n := email) {
            expect_eq(n.required, true);
            expect_eq(n.readonly, true);
            expect_eq(std.mem.eql(u8, n.invalid, "spelling"), true);
            expect_eq(std.mem.eql(u8, n.autocomplete, "list"), true);
            expect_eq(std.mem.eql(u8, n.placeholder, "a@b.c"), true);
        }

        const vol = findByRoleAndName(&tree, "slider", "Volume");
        expect_eq(vol != null, true);
        if (n := vol) {
            expect_eq(std.mem.eql(u8, n.valuenow, "45"), true);
            expect_eq(std.mem.eql(u8, n.valuemin, "0"), true);
            expect_eq(std.mem.eql(u8, n.valuemax, "100"), true);
            expect_eq(std.mem.eql(u8, n.valuetext, "45 percent"), true);
            expect_eq(std.mem.eql(u8, n.orientation, "horizontal"), true);
        }

        const bold = findByRoleAndName(&tree, "button", "Bold");
        expect_eq(bold != null, true);
        if (n := bold) {
            expect_eq(std.mem.eql(u8, n.pressed, "true"), true);
            expect_eq(std.mem.eql(u8, n.haspopup, "menu"), true);
            expect_eq(n.expanded != null && !(n.expanded ?? true), true);
        }

        const lb = findByRoleAndName(&tree, "listbox", "Multi");
        expect_eq(lb != null, true);
        if (n := lb) {
            expect_eq(n.multiselectable, true);
            expect_eq(std.mem.eql(u8, n.orientation, "vertical"), true);
        }

        const dlg = findByRoleAndName(&tree, "alertdialog", "Confirm");
        expect_eq(dlg != null, true);
        if (n := dlg) {
            expect_eq(n.modal, true);
            expect_eq(n.busy, true);
            expect_eq(std.mem.eql(u8, n.live, "assertive"), true);
        }

        const rendered = tree.renderText(alloc) catch unreachable;
        defer alloc.free(rendered);
        expect_eq(std.mem.indexOf(u8, rendered, "[level=2]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[required]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[readonly]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[invalid=spelling]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[pressed=true]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[expanded=false]") != null, true);
        expect_eq(std.mem.indexOf(u8, rendered, "[selected]") != null, true);

        const json_out = tree.renderJson(alloc) catch unreachable;
        defer alloc.free(json_out);
        expect_eq(std.mem.indexOf(u8, json_out, "\"required\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"readonly\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"invalid\":\"spelling\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"multiselectable\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"orientation\":\"vertical\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"valuenow\":\"45\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"valuemin\":\"0\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"valuemax\":\"100\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"valuetext\":\"45 percent\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"live\":\"assertive\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"busy\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"modal\":true") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"pressed\":\"true\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"haspopup\":\"menu\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"autocomplete\":\"list\"") != null, true);
        expect_eq(std.mem.indexOf(u8, json_out, "\"placeholder\":\"a@b.c\"") != null, true);
    });
}
