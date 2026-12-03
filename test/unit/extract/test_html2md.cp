// test/unit/extract/test_html2md.cp
// Unit tests for CapSurf HTML-to-Markdown Extractor (src/extract/html2md.cp)

import { test, expect_eq } from "cap:test";
import { Document } from "../../../src/dom/dom.cp";
import { Html2MdOptions, documentToMarkdown } from "../../../src/extract/html2md.cp";

fn htmlToMd(html: []const u8, opts: Html2MdOptions): []u8 {
    let doc = Document.init(std.heap.page_allocator) catch unreachable;
    defer doc.deinit();
    doc.parseHtml(html) catch unreachable;
    return documentToMarkdown(std.heap.page_allocator, &doc, opts) catch unreachable;
}

fn expectMdEq(actual: []const u8, expected: []const u8)! {
    if (!std.mem.eql(u8, actual, expected)) {
        std.debug.print("\n--- EXPECTED ---\n{s}\n--- ACTUAL ---\n{s}\n----------------\n", .{ expected, actual });
    }
    expect_eq(std.mem.eql(u8, actual, expected), true);
}

fn main() {
    test("1. Headings, paragraphs, line breaks, hr, and blockquotes", () => {
        const html =
            "<html><body>" ++
            "<h1>Main Title</h1>" ++
            "<p>First   paragraph\n  with\tcollapsed   spaces.</p>" ++
            "<h2>Sub Heading</h2>" ++
            "<p>Line one<br>Line two</p>" ++
            "<hr>" ++
            "<blockquote><p>Quoted text here.</p></blockquote>" ++
            "<h6>Level Six</h6>" ++
            "</body></html>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "# Main Title\n\n" ++
            "First paragraph with collapsed spaces.\n\n" ++
            "## Sub Heading\n\n" ++
            "Line one\nLine two\n\n" ++
            "---\n\n" ++
            "> Quoted text here.\n\n" ++
            "###### Level Six";

        expectMdEq(md, expected)?;
    });

    test("2. Inline formatting (strong/b, em/i, del/s)", () => {
        const html =
            "<p>Normal <strong>bold</strong> and <b>also bold</b>, " ++
            "<em>italic</em> and <i>also italic</i>, " ++
            "<del>deleted</del> and <s>struck</s>.</p>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected = "Normal **bold** and **also bold**, *italic* and *also italic*, ~~deleted~~ and ~~struck~~.";
        expectMdEq(md, expected)?;
    });

    test("3. Nested unordered and ordered lists", () => {
        const html =
            "<ul>" ++
            "<li>Alpha<ul><li>Alpha-1</li><li>Alpha-2</li></ul></li>" ++
            "<li>Beta</li>" ++
            "</ul>" ++
            "<ol start=\"3\">" ++
            "<li>Third<ol><li>Sub A</li><li>Sub B</li></ol></li>" ++
            "<li>Fourth</li>" ++
            "</ol>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "- Alpha\n" ++
            "  - Alpha-1\n" ++
            "  - Alpha-2\n" ++
            "- Beta\n\n" ++
            "3. Third\n" ++
            "   1. Sub A\n" ++
            "   2. Sub B\n" ++
            "4. Fourth";

        expectMdEq(md, expected)?;
    });

    test("4. Inline code with backtick escaping and fenced code blocks with language", () => {
        const html =
            "<p>Use <code>fmt.print(x)</code> or <code>a `b` c</code> in code.</p>" ++
            "<pre><code class=\"hljs language-rust\">fn main() {\n    println!(\"hi\");\n}\n</code></pre>" ++
            "<pre><code>plain  spaced   code\n\nsecond line</code></pre>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "Use `fmt.print(x)` or ``a `b` c`` in code.\n\n" ++
            "```rust\n" ++
            "fn main() {\n" ++
            "    println!(\"hi\");\n" ++
            "}\n" ++
            "```\n\n" ++
            "```\n" ++
            "plain  spaced   code\n\n" ++
            "second line\n" ++
            "```";

        expectMdEq(md, expected)?;
    });

    test("5. Links and images", () => {
        const html =
            "<p>Visit <a href=\"https://example.com/a(1)\">Example Site</a> " ++
            "and see <img src=\"https://example.com/pic.png\" alt=\"Logo [v2]\"> " ++
            "plus <img data-src=\"https://example.com/lazy.jpg\" alt=\"Lazy\">.</p>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "Visit [Example Site](https://example.com/a\\(1\\)) " ++
            "and see ![Logo \\[v2\\]](https://example.com/pic.png) " ++
            "plus ![Lazy](https://example.com/lazy.jpg).";

        expectMdEq(md, expected)?;
    });

    test("6. GFM Tables with headers, alignment, and pipe escaping", () => {
        const html =
            "<table>" ++
            "<thead><tr><th align=\"left\">Name</th><th align=\"right\">Score</th><th>Notes</th></tr></thead>" ++
            "<tbody>" ++
            "<tr><td>Alice</td><td>95</td><td>a | b</td></tr>" ++
            "<tr><td>Bob</td><td>88</td><td>ok</td></tr>" ++
            "</tbody>" ++
            "</table>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "| Name | Score | Notes |\n" ++
            "| :--- | ---: | --- |\n" ++
            "| Alice | 95 | a \\| b |\n" ++
            "| Bob | 88 | ok |";

        expectMdEq(md, expected)?;
    });

    test("7. Skip invisible subtrees (head, script, style, noscript, template, svg, hidden, aria-hidden, display:none, visibility:hidden)", () => {
        const html =
            "<!DOCTYPE html><html>" ++
            "<head><title>Page Title Should Not Leak</title><style>body { color: red; }</style></head>" ++
            "<body>" ++
            "<script>console.log('secret');</script>" ++
            "<noscript><p>Enable JS</p></noscript>" ++
            "<template><p>Template content</p></template>" ++
            "<svg><path d=\"M0 0\"></path><text>SVG Noise</text></svg>" ++
            "<svg aria-label=\"Chart Icon\"><path d=\"M0 0\"></path></svg>" ++
            "<p hidden>Hidden attr text</p>" ++
            "<div aria-hidden=\"true\">Aria hidden text</div>" ++
            "<span style=\"color: red; display: none;\">Display none text</span>" ++
            "<span style=\"visibility: hidden !important\">Visibility hidden text</span>" ++
            "<p>Visible paragraph</p>" ++
            "</body></html>";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected = "Chart Icon\n\nVisible paragraph";
        expectMdEq(md, expected)?;
    });

    test("8. Fenced code block backtick fence expansion, default language, and SVG title", () => {
        const html =
            "<pre><code>```js\nconsole.log(1);\n```</code></pre>" ++
            "<p>Icon: <svg><title>Status OK</title><circle r=\"5\"></circle></svg></p>";

        const md = htmlToMd(html, Html2MdOptions{ default_code_language: "md" });
        defer std.heap.page_allocator.free(md);

        const expected =
            "````md\n" ++
            "```js\n" ++
            "console.log(1);\n" ++
            "```\n" ++
            "````\n\n" ++
            "Icon: Status OK";

        expectMdEq(md, expected)?;
    });

    test("9. Headless GFM table and blank-line collapsing", () => {
        const html =
            "   \n\n  <p>Before</p><div><p></p></div><p>After</p>" ++
            "<table><tbody><tr><td>A</td><td>B</td></tr><tr><td>C</td><td>D</td></tr></tbody></table>   \n\n ";

        const md = htmlToMd(html, Html2MdOptions{});
        defer std.heap.page_allocator.free(md);

        const expected =
            "Before\n\n" ++
            "After\n\n" ++
            "|  |  |\n" ++
            "| --- | --- |\n" ++
            "| A | B |\n" ++
            "| C | D |";

        expectMdEq(md, expected)?;
    });
}
