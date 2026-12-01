import { CdpClient, checkCase, shouldRunCase } from "./batch91_helpers";

fn sendTabAndCheck(client: *CdpClient, modifiers: i32, expected_id: []const u8): bool {
    let down_buf: [160]u8 = undefined;
    const down_payload = std.fmt.bufPrint(
        &down_buf,
        "{{\"type\":\"keyDown\",\"key\":\"Tab\",\"code\":\"Tab\",\"modifiers\":{d}}}",
        .{modifiers},
    ) catch return false;
    if (!client.dispatchKey(down_payload)) return false;

    let up_buf: [160]u8 = undefined;
    const up_payload = std.fmt.bufPrint(
        &up_buf,
        "{{\"type\":\"keyUp\",\"key\":\"Tab\",\"code\":\"Tab\",\"modifiers\":{d}}}",
        .{modifiers},
    ) catch return false;
    if (!client.dispatchKey(up_payload)) return false;

    let expr_buf: [128]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(document.activeElement && document.activeElement.id) === '{s}'",
        .{expected_id},
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tab_focus] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "tab-and-shift-tab-follow-sequential-focus-order-and-honor-cancellation")) {
        const html =
            "<style>a:focus { background-color: rgb(1, 2, 3) }</style>\n" ++
            "<a id=\"link\" href=\"#done\">follow me</a>\n" ++
            "<a id=\"empty-tabindex\" href=\"#empty\" tabindex=\"\">empty</a>\n" ++
            "<a id=\"invalid-tabindex\" href=\"#invalid\" tabindex=\"abc\">invalid</a>\n" ++
            "<a id=\"partial-tabindex\" href=\"#partial\" tabindex=\"3abc\">partial</a>\n" ++
            "<div id=\"not-focusable\" tabindex=\"abc\">skip me</div>\n" ++
            "<button id=\"disabled\" disabled>disabled</button>\n" ++
            "<a id=\"hidden\" href=\"#hidden\" style=\"display:none\">hidden</a>\n" ++
            "<div id=\"inert\" inert><a id=\"inert-link\" href=\"#inert\">inert</a></div>\n" ++
            "<input id=\"field\">\n" ++
            "<a id=\"negative\" href=\"#negative\" tabindex=\"-1\">negative</a>\n" ++
            "<div id=\"editable\" contenteditable=\"true\">edit</div>\n" ++
            "<div id=\"second\" tabindex=\"2\">second</div>\n" ++
            "<div id=\"first\" tabindex=\"1\">first</div>\n" ++
            "<a id=\"later\" href=\"#later\" style=\"margin-top: 600px; display:block\">later</a>\n" ++
            "<div id=\"done\">destination</div>";

        let ok = client.setContent(html) && client.setViewport(400, 160);

        if (ok) {
            ok = sendTabAndCheck(*client, 0, "first") &&
                sendTabAndCheck(*client, 0, "second") &&
                sendTabAndCheck(*client, 0, "link") &&
                sendTabAndCheck(*client, 0, "empty-tabindex") &&
                sendTabAndCheck(*client, 0, "invalid-tabindex") &&
                sendTabAndCheck(*client, 0, "partial-tabindex") &&
                sendTabAndCheck(*client, 0, "field") &&
                sendTabAndCheck(*client, 0, "editable") &&
                sendTabAndCheck(*client, 0, "later") &&
                sendTabAndCheck(*client, 0, "first");
        }

        if (ok) {
            ok = sendTabAndCheck(*client, 8, "later") &&
                client.evalTrue("window.scrollY > 0");
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const field = document.querySelector('#field');" ++
                "  if (!field) return false;" ++
                "  field.addEventListener('keydown', (event) => { event.preventDefault(); });" ++
                "  field.focus();" ++
                "  return document.activeElement === field;" ++
                "})()",
            ) &&
                sendTabAndCheck(*client, 0, "field") &&
                sendTabAndCheck(*client, 8, "field");
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const link = document.querySelector('#link');" ++
                "  if (!link) return false;" ++
                "  link.focus();" ++
                "  return getComputedStyle(link).backgroundColor === 'rgb(1, 2, 3)';" ++
                "})()",
            );
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const link = document.querySelector('#link');" ++
                "  if (!link) return false;" ++
                "  link.dataset.clicks = '0';" ++
                "  link.addEventListener('click', () => {" ++
                "    link.dataset.clicks = String(Number(link.dataset.clicks) + 1);" ++
                "  });" ++
                "  return true;" ++
                "})()",
            ) &&
                client.dispatchKey("{\"type\":\"keyDown\",\"key\":\"Enter\"}") &&
                client.evalTrue(
                    "(() => {" ++
                    "  const link = document.querySelector('#link');" ++
                    "  return !!link && link.dataset.clicks === '1' && location.hash === '#done';" ++
                    "})()",
                );
        }

        checkCase(
            "e2e_tab_focus",
            *passed,
            *failed,
            "tab-and-shift-tab-follow-sequential-focus-order-and-honor-cancellation",
            ok,
        );
    }

    std.debug.print("[e2e_tab_focus] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
