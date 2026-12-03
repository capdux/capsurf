// test/unit/integration/test_cp_ecosystem.cp
// Integration smoke test verifying CapSurf directly consumes newly delivered CP packages:
// urlpattern, cap:url (DataUrl & PSL isSameSite)

import { URLPattern } from "cap:url/pattern";
import { parseDataUrl, isSameSite, registrableDomain } from "cap:url";

pub fn main()! {
    // 1. WHATWG URLPattern from installed `urlpattern` package
    if (pat := URLPattern.fromString("https://*.example.com/books/:id", null)) {
        if (!pat.testUrl("https://api.example.com/books/42", null)) {
            return error.UrlPatternExpectedMatch;
        }
        if (pat.testUrl("https://other.org/books/42", null)) {
            return error.UrlPatternUnexpectedMatch;
        }
    } else {
        return error.UrlPatternInitFailed;
    }

    // 2. Enhanced cap:url data: URL & PSL site boundary
    if (du := parseDataUrl("data:text/html;charset=utf-8,<h1>Hi</h1>")) {
        if (!std.mem.eql(u8, du.essence(), "text/html")) return error.BadDataUrlMime;
        let out: [128]u8 = [0; 128];
        if (dec_buf := du.decodePayload(out[0..])) {
            if (!std.mem.eql(u8, dec_buf, "<h1>Hi</h1>")) return error.BadDataUrlBody;
        } else {
            return error.BadDataUrlDecode;
        }
    } else {
        return error.BadDataUrlParse;
    }

    if (!isSameSite("https://a.example.co.uk/1", "https://b.example.co.uk/2")) {
        return error.ExpectedSameSite;
    }
    if (isSameSite("https://a.example.co.uk/1", "https://b.other.co.uk/2")) {
        return error.ExpectedCrossSite;
    }
    if (rd := registrableDomain("www.bbc.co.uk")) {
        if (!std.mem.eql(u8, rd, "bbc.co.uk")) return error.BadRegistrableDomain;
    } else {
        return error.MissingRegistrableDomain;
    }

    std.debug.print("[PASS] test_cp_ecosystem: urlpattern + cap:url (dataUrl & PSL isSameSite) verified in CapSurf.\n", .{});
}
