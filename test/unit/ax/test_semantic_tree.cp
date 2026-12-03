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
            "<form>" ++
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
}
