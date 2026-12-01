import { CdpClient, checkCase, extractJsonString, shouldRunCase } from "./batch95_helpers";

const XHTML =
    "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" \"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">\n" ++
    "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n" ++
    " <head>\n" ++
    "  <title>CSS Reftest Reference</title>\n" ++
    "  <style type=\"text/css\"><![CDATA[\n" ++
    "  div\n" ++
    "  {\n" ++
    "  background-color: green;\n" ++
    "  height: 100px;\n" ++
    "  width: 100px;\n" ++
    "  }\n" ++
    "  ]]></style>\n" ++
    " </head>\n" ++
    " <body>\n" ++
    "  <p>Test passes if there is a filled green square and <strong>no red</strong>.</p>\n" ++
    "  <div></div>\n" ++
    " </body>\n" ++
    "</html>";

const MINIFIED_HTML =
    "<!DOCTYPE html><html><head><link rel=\"preconnect\" href=\"https://a.example/\">" ++
    "<link rel=\"preconnect\" href=\"https://b.example/\"><title>Maps-like</title>" ++
    "<script>window.__isXml = document.contentType === \"application/xhtml+xml\";</script>" ++
    "</head><body><p>body text</p></body></html>";

const COMMENTED_XHTML =
    "<!DOCTYPE html><!-- <svg> --><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>t</title>" ++
    "<style><![CDATA[ div { width: 100px; height: 10px; } ]]></style></head><body><div></div></body></html>";

const SELF_CLOSED_SCRIPT_HEAD =
    "<head><script type=\"application/json\" id=\"first\" />" ++
    "<script type=\"application/json\" id=\"second\">{\"ok\":true}</script></head><body></body>";

const FALSE_XHTML_1 = "<!DOCTYPE html><!-- XHTML --><html>" ++ SELF_CLOSED_SCRIPT_HEAD ++ "</html>";
const FALSE_XHTML_2 = "<!DOCTYPE html><htmlish xmlns=\"http://www.w3.org/1999/xhtml\">" ++ SELF_CLOSED_SCRIPT_HEAD ++ "</htmlish>";
const FALSE_XHTML_3 = "<htmlish xmlns=\"http://www.w3.org/1999/xhtml\">" ++ SELF_CLOSED_SCRIPT_HEAD ++ "</htmlish>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_xhtml_doctype_parser_routing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "DOCTYPE-first XHTML keeps the XML parser and its CDATA stylesheet")) {
        const set_ok = client.setContent(XHTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const div = document.querySelector('div');" ++
            "  const rect = div.getBoundingClientRect();" ++
            "  const cs = getComputedStyle(div);" ++
            "  const styleText = document.querySelector('style').textContent ?? '';" ++
            "  const childTypes = JSON.stringify([...document.childNodes].map((n) => n.nodeType));" ++
            "  return rect.width === 100" ++
            "    && rect.height === 100" ++
            "    && cs.backgroundColor === 'rgb(0, 128, 0)'" ++
            "    && !styleText.includes('CDATA')" ++
            "    && document.firstChild === document.doctype" ++
            "    && childTypes === '[10,1]';" ++
            "})()",
        );
        checkCase(
            "e2e_xhtml_doctype_parser_routing",
            *passed,
            *failed,
            "DOCTYPE-first XHTML keeps the XML parser and its CDATA stylesheet",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an HTML doctype stays HTML when its line mentions xhtml later on")) {
        const set_ok = client.setContent(MINIFIED_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const titleParent = document.querySelector('title').parentNode.nodeName;" ++
            "  const head = JSON.stringify([...document.head.children].map((e) => e.nodeName));" ++
            "  const linkChildren = document.querySelector('link').childNodes.length;" ++
            "  const ranScript = window.__isXml;" ++
            "  const bodyText = document.body.innerText.trim();" ++
            "  return titleParent === 'HEAD'" ++
            "    && head === '[\"LINK\",\"LINK\",\"TITLE\",\"SCRIPT\"]'" ++
            "    && linkChildren === 0" ++
            "    && ranScript === false" ++
            "    && bodyText === 'body text';" ++
            "})()",
        );
        checkCase(
            "e2e_xhtml_doctype_parser_routing",
            *passed,
            *failed,
            "an HTML doctype stays HTML when its line mentions xhtml later on",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a tag inside a prolog comment does not end the XHTML sniff")) {
        const set_ok = client.setContent(COMMENTED_XHTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const styleText = document.querySelector('style')?.textContent ?? '';" ++
            "  const width = document.querySelector('div')?.getBoundingClientRect().width;" ++
            "  return !styleText.includes('CDATA') && width === 100;" ++
            "})()",
        );
        checkCase(
            "e2e_xhtml_doctype_parser_routing",
            *passed,
            *failed,
            "a tag inside a prolog comment does not end the XHTML sniff",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "XHTML sniff ignores comments and tag-name prefixes")) {
        const markers: [3][]const u8 = [FALSE_XHTML_1, FALSE_XHTML_2, FALSE_XHTML_3];
        let ok = true;
        for (html of markers) {
            if (!client.setContent(html)) {
                ok = false;
                break;
            }
            if (!client.evalTrue(
                "(() => document.documentElement.localName === 'html' && document.querySelectorAll('script').length === 1)()",
            )) {
                ok = false;
                break;
            }
        }
        checkCase(
            "e2e_xhtml_doctype_parser_routing",
            *passed,
            *failed,
            "XHTML sniff ignores comments and tag-name prefixes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "getOuterHTML restores a source doctype that follows comments")) {
        const set_ok = client.setContent("<!-- a -->\n<!----><!doctype html><p>x</p>");
        let ok = false;
        if (set_ok) {
            const res = client.send("DOM.getOuterHTML", "{\"nodeId\":0,\"includeDoctype\":true}") catch "";
            defer if (res.len > 0) alloc.free(res);
            if (outer := extractJsonString(res, "outerHTML")) {
                const match_nl = std.mem.startsWith(u8, outer, "<!-- a -->\\n<!----><!DOCTYPE html><html>");
                const match_no_nl = std.mem.startsWith(u8, outer, "<!-- a --><!----><!DOCTYPE html><html>");
                ok = (match_nl || match_no_nl) && client.evalTrue("document.compatMode === 'CSS1Compat'");
            }
        }
        checkCase(
            "e2e_xhtml_doctype_parser_routing",
            *passed,
            *failed,
            "getOuterHTML restores a source doctype that follows comments",
            ok,
        );
    }

    std.debug.print("[e2e_xhtml_doctype_parser_routing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
