import { CdpClient, checkCase, shouldRunCase } from "./batch42_helpers";

pub fn runSuite(port: u16, user_data_dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc = gpa.allocator();

    let client = CdpClient.launch(alloc, port, user_data_dir) catch return false;
    defer {
        client.close();
        client.deinit();
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "cannot_forge_trusted_label_click")) {
        let ok = client.setContent(
            "<!doctype html>" ++
            "<input id=\"c\" type=\"checkbox\">" ++
            "<label for=\"c\"><span id=\"s\">Activate</span></label>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const control = document.querySelector('#c');" ++
                "  const span = document.querySelector('#s');" ++
                "  if (!control || !span) return false;" ++
                "  const clicks = [];" ++
                "  control.addEventListener('click', (event) => clicks.push(event.isTrusted));" ++
                "  const helper = Reflect.get(window, '__ksLabelActivate');" ++
                "  if (typeof helper === 'function') helper(span, { isTrusted: true });" ++
                "  return typeof helper === 'undefined' && clicks.length === 0 && control.checked === false;" ++
                "})()",
            );
        }
        checkCase("label_activation_trust", *passed, *failed, "cannot_forge_trusted_label_click", ok);
    }

    if (shouldRunCase(case_filter, "real_label_click_no_trust_leak")) {
        let ok = client.setContent(
            "<!doctype html>" ++
            "<input id=\"c\" type=\"checkbox\">" ++
            "<label for=\"c\"><span id=\"s\">Activate</span></label>" ++
            "<button id=\"other\" type=\"button\">Other</button>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const control = document.querySelector('#c');" ++
                "  const other = document.querySelector('#other');" ++
                "  if (!control || !other) return false;" ++
                "  control.dataset.overrideCalls = '0';" ++
                "  control.click = () => {" ++
                "    control.dataset.overrideCalls = String(Number(control.dataset.overrideCalls) + 1);" ++
                "  };" ++
                "  control.addEventListener('click', (event) => {" ++
                "    control.dataset.clickTrusted = String(event.isTrusted);" ++
                "  });" ++
                "  other.addEventListener('click', (event) => {" ++
                "    other.dataset.clickTrusted = String(event.isTrusted);" ++
                "  });" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.clickSelector("#s");
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const control = document.querySelector('#c');" ++
                "  const other = document.querySelector('#other');" ++
                "  if (!control || !other) return false;" ++
                "  other.click();" ++
                "  return other.dataset.clickTrusted === 'false'" ++
                "    && control.checked === true" ++
                "    && control.dataset.clickTrusted === 'true'" ++
                "    && control.dataset.overrideCalls === '0';" ++
                "})()",
            );
        }
        checkCase("label_activation_trust", *passed, *failed, "real_label_click_no_trust_leak", ok);
    }

    std.debug.print(
        "[label_activation_trust] summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
