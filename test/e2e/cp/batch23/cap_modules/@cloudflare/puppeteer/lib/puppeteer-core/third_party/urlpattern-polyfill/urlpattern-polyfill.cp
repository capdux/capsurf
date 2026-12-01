// Migrated from TypeScript (lib/puppeteer-core/third_party/urlpattern-polyfill/urlpattern-polyfill.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
Copyright 2020 Intel Corporation

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/
// node_modules/urlpattern-polyfill/dist/urlpattern.js
let Pe = Object.defineProperty;
let a = (e, t) => Pe(e, "name", { value: t, configurable: true });
// TODO(cap-migrate): refine TS statement
// [ts] let P = class {
// [ts] type = 3;
// [ts] name = "";
// [ts] prefix = "";
// [ts] value = "";
// [ts] suffix = "";
// [ts] modifier = 3;
// [ts] constructor: (t, r, n, c, l, f) => {
// [ts] _.type = t, _.name = r, _.prefix = n, _.value = c, _.suffix = l, _.modifier = f;
// [ts] }
// [ts] hasCustomName: () => {
// [ts] return _.name != "" && @typeName(_.name) != "number";
// [ts] }
// [ts] };
a(P, "Part");
let Re = "[$_\\p{ID_Start}]";
let Ee = "[$_\\u200C\\u200D\\p{ID_Continue}]";
let v = ".*";
fn Oe(e: JsVal, t: JsVal): JsVal {
  return (if (t) "^[\\x00-\\xFF]*$" else "^[\\x00-\\x7F]*$").test(e);
}
a(Oe, "isASCII");
fn D(e: JsVal, t: bool = false): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let r = [], n = 0;
    // [ts] for (; n < e.length; ) {
    // [ts] let c = e[n], l = a((f) => {
    // [ts] if (!t) { throw TypeError.init(f); }
    // [ts] r.push({ type: "INVALID_CHAR", index: n, value: e[n++] });
    // [ts] }, "ErrorOrInvalid");
    // [ts] if (c == "*") {
    // [ts] r.push({ type: "ASTERISK", index: n, value: e[n++] });
    // [ts] continue;
    // [ts] }
    // [ts] if (c == "+" || c == "?") {
    // [ts] r.push({ type: "OTHER_MODIFIER", index: n, value: e[n++] });
    // [ts] continue;
    // [ts] }
    // [ts] if (c == "\\") {
    // [ts] r.push({ type: "ESCAPED_CHAR", index: n++, value: e[n++] });
    // [ts] continue;
    // [ts] }
    // [ts] if (c == "{") {
    // [ts] r.push({ type: "OPEN", index: n, value: e[n++] });
    // [ts] continue;
    // [ts] }
    // [ts] if (c == "}") {
    // [ts] r.push({ type: "CLOSE", index: n, value: e[n++] });
    // [ts] continue;
    // [ts] }
    // [ts] if (c == ":") {
    // [ts] let f = "", s = n + 1;
    // [ts] for (; s < e.length; ) {
    // [ts] let i = e.substr(s, 1);
    // [ts] if (s == n + 1 && Re.test(i) || s != n + 1 && Ee.test(i)) {
    // [ts] f += e[s++];
    // [ts] continue;
    // [ts] }
    // [ts] break;
    // [ts] }
    // [ts] if (!f) {
    // [ts] l(`Missing parameter name at ${n}`);
    // [ts] continue;
    // [ts] }
    // [ts] r.push({ type: "NAME", index: n, value: f }), n = s;
    // [ts] continue;
    // [ts] }
    // [ts] if (c == "(") {
    // [ts] let f = 1, s = "", i = n + 1, o = false;
    // [ts] if (e[i] == "?") {
    // [ts] l(`Pattern cannot start with "?" at ${i}`);
    // [ts] continue;
    // [ts] }
    // [ts] for (; i < e.length; ) {
    // [ts] if (!Oe(e[i], false)) {
    // [ts] l(`Invalid character '${e[i]}' at ${i}.`), o = true;
    // [ts] break;
    // [ts] }
    // [ts] if (e[i] == "\\") {
    // [ts] s += e[i++] + e[i++];
    // [ts] continue;
    // [ts] }
    // [ts] if (e[i] == ")") {
    // [ts] if (f--, f == 0) {
    // [ts] i++;
    // [ts] break;
    // [ts] }
    // [ts] } else if (e[i] == "(" && (f++, e[i + 1] != "?")) {
    // [ts] l(`Capturing groups are not allowed at ${i}`), o = true;
    // [ts] break;
    // [ts] }
    // [ts] s += e[i++];
    // [ts] }
    // [ts] if (o) { continue; }
    // [ts] if (f) {
    // [ts] l(`Unbalanced pattern at ${n}`);
    // [ts] continue;
    // [ts] }
    // [ts] if (!s) {
    // [ts] l(`Missing pattern at ${n}`);
    // [ts] continue;
    // [ts] }
    // [ts] r.push({ type: "REGEX", index: n, value: s }), n = i;
    // [ts] continue;
    // [ts] }
    // [ts] r.push({ type: "CHAR", index: n, value: e[n++] });
    // [ts] }
    // [ts] return r.push({ type: "END", index: n, value: "" }), r;
}
a(D, "lexer");
fn F(e: JsVal, t: JsVal = {}): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let r = D(e);
    // [ts] t.delimiter ??= "/#?", t.prefixes ??= "./";
    // [ts] let n = `[^${x(t.delimiter)}]+?`, c = [], l = 0, f = 0, i = /* @__PURE__ */ Set.init(), o = a((u) => {
    // [ts] if (f < r.length && r[f].type == u) { return r[f++].value; }
    // [ts] }, "tryConsume"), h = a(() => o("OTHER_MODIFIER") ?? o("ASTERISK"), "tryConsumeModifier"), p = a((u) => {
    // [ts] let d = o(u);
    // [ts] if (d != void 0) { return d; }
    // [ts] let { type: g, index: y } = r[f];
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`Unexpected ${g} at ${y}, expected ${u}`);)
    // [ts] }, "mustConsume"), A = a(() => {
    // [ts] let u = "", d;
    // [ts] for (; d = o("CHAR") ?? o("ESCAPED_CHAR"); ) u += d;
    // [ts] return u;
    // [ts] }, "consumeText"), xe = a((u) => u, "DefaultEncodePart"), N = t.encodePart || xe, H = "", $ = a((u) => {
    // [ts] H += u;
    // [ts] }, "appendToPendingFixedValue"), M = a(() => {
    // [ts] H.length && (c.push(P.init(3, "", "", N(H), "", 3)), H = "");
    // [ts] }, "maybeAddPartFromPendingFixedValue"), X = a((u, d, g, y, Z) => {
    // [ts] let m = 3;
    // [ts] switch (Z) {
    // [ts] "?" => {
    // [ts] m = 1;
    // break;
    // [ts] },
    // [ts] "*" => {
    // [ts] m = 0;
    // break;
    // [ts] },
    // [ts] "+" => {
    // [ts] m = 2;
    // break;
    // [ts] }
    // [ts] }
    // [ts] if (!d && !g && m == 3) {
    // [ts] $(u);
    // [ts] return;
    // [ts] }
    // [ts] if (M(), !d && !g) {
    // [ts] if (!u) { return; }
    // [ts] c.push(P.init(3, "", "", N(u), "", m));
    // [ts] return;
    // [ts] }
    // [ts] let S;
    // [ts] if (g) if (g == "*") S = v else S = g else S = n;
    // [ts] let k = 2;
    // [ts] if (S == n) (k = 1, S = "") else S == v && (k = 0, S = "");
    // [ts] let E;
    // [ts] if (if (d) E = d else g && (E = l++), i.has(E)) { throw TypeError.init(`Duplicate name '${E}'.`); }
    // [ts] i.add(E), c.push(P.init(k, E, N(u), S, N(y), m));
    // [ts] }, "addPart");
    // [ts] for (; f < r.length; ) {
    // [ts] let u = o("CHAR"), d = o("NAME"), g = o("REGEX");
    // [ts] if (!d && !g && (g = o("ASTERISK")), d || g) {
    // [ts] let m = u ?? "";
    // [ts] t.prefixes.indexOf(m) == -1 && ($(m), m = ""), M();
    // [ts] let S = h();
    // [ts] X(m, d, g, "", S);
    // [ts] continue;
    // [ts] }
    // [ts] let y = u ?? o("ESCAPED_CHAR");
    // [ts] if (y) {
    // [ts] $(y);
    // [ts] continue;
    // [ts] }
    // [ts] if (o("OPEN")) {
    // [ts] let m = A(), S = o("NAME"), k = o("REGEX");
    // [ts] !S && !k && (k = o("ASTERISK"));
    // [ts] let E = A();
    // [ts] p("CLOSE");
    // [ts] let be = h();
    // [ts] X(m, S, k, E, be);
    // [ts] continue;
    // [ts] }
    // [ts] M(), p("END");
    // [ts] }
    // [ts] return c;
}
a(F, "parse");
fn x(e: string): string {
  return e.replace("([.+*?^${}()[\\]|/\\\\])", "\\$1");
}
a(x, "escapeString");
fn B(e: string): bool {
  return if (e && e.ignoreCase) "ui" else "u";
}
a(B, "flags");
fn q(e: JsVal, t: f64, r: JsVal): JsVal {
  return W(F(e, r), t, r);
}
a(q, "stringToRegexp");
fn T(e: JsVal): string {
  switch (e) {
      0 => {
      return "*";
    },
      1 => {
      return "?";
    },
      2 => {
      return "+";
    },
      3 => {
      return "";
      }
  }
}
a(T, "modifierToString");
fn W(e: JsVal, t: f64, r: JsVal = {}): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] r.delimiter ??= "/#?", r.prefixes ??= "./", r.sensitive ??= false, r.strict ??= false, r.end ??= true, r.start ??= true, r.endsWith = "";
    // [ts] let n = if (r.start) "^" else "";
    // [ts] for (let s of e) {
    // [ts] if (s.type == 3) {
    // [ts] if (s.modifier == 3) n += x(s.value) else n += `(?:${x(s.value)})${T(s.modifier)}`;
    // [ts] continue;
    // [ts] }
    // [ts] t && t.push(s.name);
    // [ts] let i = `[^${x(r.delimiter)}]+?`, o = s.value;
    // [ts] if (if (s.type == 1) o = i else s.type == 0 && (o = v), !s.prefix.length && !s.suffix.length) {
    // [ts] if (s.modifier == 3 || s.modifier == 1) n += `(${o})${T(s.modifier)}` else n += `((?:${o})${T(s.modifier)})`;
    // [ts] continue;
    // [ts] }
    // [ts] if (s.modifier == 3 || s.modifier == 1) {
    // [ts] n += `(?:${x(s.prefix)}(${o})${x(s.suffix)})`, n += T(s.modifier);
    // [ts] continue;
    // [ts] }
    // [ts] n += `(?:${x(s.prefix)}`, n += `((?:${o})(?:`, n += x(s.suffix), n += x(s.prefix), n += `(?:${o}))*)${x(s.suffix)})`, s.modifier == 0 && (n += "?");
    // [ts] }
    // [ts] let c = `[${x(r.endsWith)}]|$`, l = `[${x(r.delimiter)}]`;
    // [ts] if (if (r.end) return r.strict || (n += `${l}?`), r.endsWith.length) n += `(?=${c})` else n += "$", RegExp.init(n, B(r));
    // [ts] r.strict || (n += `(?:${l}(?=${c}))?`);
    // [ts] let f = false;
    // [ts] if (e.length) {
    // [ts] let s = e[e.length - 1];
    // [ts] s.type == 3 && s.modifier == 3 && (f = r.delimiter.indexOf(s) > -1);
    // [ts] }
    // [ts] return f || (n += `(?=${l}|${c})`), RegExp.init(n, B(r));
}
a(W, "partsToRegexp");
let b = { delimiter: "", prefixes: "", sensitive: true, strict: true };
let J = { delimiter: ".", prefixes: "", sensitive: true, strict: true };
let Q = { delimiter: "/", prefixes: "/", sensitive: true, strict: true };
fn ee(e: JsVal, t: JsVal) {
  return if (e.length) if (e[0] == "/") true else if (!t || e.length < 2) false else (e[0] == "\\" || e[0] == "{") && e[1] == "/" else false;
}
a(ee, "isAbsolutePathname");
fn te(e: string, t: JsVal): bool {
  return if (e.startsWith(t)) e.substring(t.length, e.length) else e;
}
a(te, "maybeStripPrefix");
fn ke(e: string, t: f64): bool {
  return if (e.endsWith(t)) e.substr(0, e.length - t.length) else e;
}
a(ke, "maybeStripSuffix");
fn _(e: JsVal) {
  return if (!e || e.length < 2) false else e[0] == "[" || (e[0] == "\\" || e[0] == "{") && e[1] == "[";
}
a(_, "treatAsIPv6Hostname");
let re = ["ftp", "file", "http", "https", "ws", "wss"];
fn U(e: string): bool {
  if (!e) { return true; }
  for (let t of re) if (e.test(t)) return true;
  return false;
}
a(U, "isSpecialScheme");
fn ne(e: JsVal, t: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e = te(e, "#"), t || e == "") { return e; }
    // [ts] let r = URL.init("https://example.com");
    // [ts] return if (r.hash = e, r.hash) r.hash.substring(1, r.hash.length) else "";
}
a(ne, "canonicalizeHash");
fn se(e: JsVal, t: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e = te(e, "?"), t || e == "") { return e; }
    // [ts] let r = URL.init("https://example.com");
    // [ts] return if (r.search = e, r.search) r.search.substring(1, r.search.length) else "";
}
a(se, "canonicalizeSearch");
fn ie(e: JsVal, t: JsVal): bool {
  return if (t || e == "") e else if (_(e)) K(e) else j(e);
}
a(ie, "canonicalizeHostname");
fn ae(e: JsVal, t: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (t || e == "") { return e; }
    // [ts] let r = URL.init("https://example.com");
    // [ts] return r.password = e, r.password;
}
a(ae, "canonicalizePassword");
fn oe(e: JsVal, t: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (t || e == "") { return e; }
    // [ts] let r = URL.init("https://example.com");
    // [ts] return r.username = e, r.username;
}
a(oe, "canonicalizeUsername");
fn ce(e: string, t: f64, r: string): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (r || e == "") { return e; }
    // [ts] if (t && !re.includes(t)) { return URL.init(`${t}:${e}`).pathname; }
    // [ts] let n = e[0] == "/";
    // [ts] return e = URL.init(if (n) e else "/-" + e, "https://example.com").pathname, n || (e = e.substring(2, e.length)), e;
}
a(ce, "canonicalizePathname");
fn le(e: JsVal, t: f64, r: string): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return if (z(t) == e && (e = ""), r || e == "") e else G(e);
}
a(le, "canonicalizePort");
fn fe(e: JsVal, t: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return if (e = ke(e, ":"), t || e == "") e else w(e);
}
a(fe, "canonicalizeProtocol");
fn z(e: f64): string {
  switch (e) {
      "ws", "http" => {
      return "80";
    },
      "wws", "https" => {
      return "443";
    },
      "ftp" => {
      return "21";
    },
    else => {
      return "";
      }
  }
}
a(z, "defaultPortForProtocol");
fn w(e: string): string {
  if (e == "") { return e; }
  if ("^[-+.A-Za-z0-9]*$".test(e)) { return e.toLowerCase(); }
  return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`Invalid protocol '${e}'.`);)
}
a(w, "protocolEncodeCallback");
fn he(e: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return t.username = e, t.username;
}
a(he, "usernameEncodeCallback");
fn ue(e: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return t.password = e, t.password;
}
a(ue, "passwordEncodeCallback");
fn j(e: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] if ("[\\t\\n\\r #%/:<>?@[\\]^\\\\|]".test(e)) { throw TypeError.init(`Invalid hostname '${e}'`); }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return t.hostname = e, t.hostname;
}
a(j, "hostnameEncodeCallback");
fn K(e: string): string {
  if (e == "") { return e; }
  if ("[^0-9a-fA-F[\\]:]".test(e)) { throw TypeError.init(`Invalid IPv6 hostname '${e}'`); }
  return e.toLowerCase();
}
a(K, "ipv6HostnameEncodeCallback");
fn G(e: f64): f64 {
  if (e == "" || "^[0-9]*$".test(e) && parseInt(e) <= 65535) { return e; }
  return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`Invalid port '${e}'.`);)
}
a(G, "portEncodeCallback");
fn de(e: string): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return if (t.pathname = e[0] != "/") "/-" + e else if (e, e[0] != "/") t.pathname.substring(2, t.pathname.length) else t.pathname;
}
a(de, "standardURLPathnameEncodeCallback");
fn pe(e: JsVal): bool {
  return if (e == "") e else URL.init(`data:${e}`).pathname;
}
a(pe, "pathURLPathnameEncodeCallback");
fn ge(e: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return t.search = e, t.search.substring(1, t.search.length);
}
a(ge, "searchEncodeCallback");
fn me(e: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (e == "") { return e; }
    // [ts] let t = URL.init("https://example.com");
    // [ts] return t.hash = e, t.hash.substring(1, t.hash.length);
}
a(me, "hashEncodeCallback");
// TODO(cap-migrate): refine TS statement
// [ts] let C = class {
// [ts] _priv_i;
// [ts] _priv_n = [];
// [ts] _priv_t = {};
// [ts] _priv_e = 0;
// [ts] _priv_s = 1;
// [ts] _priv_l = 0;
// [ts] _priv_o = 0;
// [ts] _priv_d = 0;
// [ts] _priv_p = 0;
// [ts] _priv_g = false;
// [ts] constructor: (t) => {
// [ts] _._priv_i = t;
// [ts] }
// [ts] get result() {
// [ts] return _._priv_t;
// [ts] }
// [ts] parse: () => {
// [ts] _._priv_n = D(_._priv_i, true);
// [ts] while (_._priv_e < _._priv_n.length) { // [cap-migrate] for-step: _._priv_e += _._priv_s
// [ts] if (_._priv_s = 1, _._priv_n[_._priv_e].type == "END") {
// [ts] if (_._priv_o == 0) {
// [ts] if (_._priv_b(), _._priv_f()) _._priv_r(9, 1) else if (_._priv_h()) _._priv_r(8, 1) else _._priv_r(7, 0);
// [ts] continue;
// [ts] } else if (_._priv_o == 2) {
// [ts] _._priv_u(5);
// [ts] continue;
// [ts] }
// [ts] _._priv_r(10, 0);
// [ts] break;
// [ts] }
// [ts] if (_._priv_d > 0) if (_._priv_A()) _._priv_d -= 1;
// [ts] else { continue; }
// [ts] if (_._priv_T()) {
// [ts] _._priv_d += 1;
// [ts] continue;
// [ts] }
// [ts] switch (_._priv_o) {
// [ts] 0 => {
// [ts] _._priv_P() && _._priv_u(1);
// break;
// [ts] },
// [ts] 1 => {
// [ts] if (_._priv_P()) {
// [ts] _._priv_C();
// [ts] let t = 7, r = 1;
// [ts] if (_._priv_E()) (t = 2, r = 3) else _._priv_g && (t = 2), _._priv_r(t, r);
// [ts] }
// break;
// [ts] },
// [ts] 2 => {
// [ts] if (_._priv_S()) _._priv_u(3) else (_._priv_x() || _._priv_h() || _._priv_f()) && _._priv_u(5);
// break;
// [ts] },
// [ts] 3 => {
// [ts] if (_._priv_O()) _._priv_r(4, 1) else _._priv_S() && _._priv_r(5, 1);
// break;
// [ts] },
// [ts] 4 => {
// [ts] _._priv_S() && _._priv_r(5, 1);
// break;
// [ts] },
// [ts] 5 => {
// [ts] if (_._priv_y()) _._priv_p += 1 else if (_._priv_w() && (_._priv_p -= 1), _._priv_k() && !_._priv_p) _._priv_r(6, 1) else if (_._priv_x()) _._priv_r(7, 0) else if (_._priv_h()) _._priv_r(8, 1) else _._priv_f() && _._priv_r(9, 1);
// break;
// [ts] },
// [ts] 6 => {
// [ts] if (_._priv_x()) _._priv_r(7, 0) else if (_._priv_h()) _._priv_r(8, 1) else _._priv_f() && _._priv_r(9, 1);
// break;
// [ts] },
// [ts] 7 => {
// [ts] if (_._priv_h()) _._priv_r(8, 1) else _._priv_f() && _._priv_r(9, 1);
// break;
// [ts] },
// [ts] 8 => {
// [ts] _._priv_f() && _._priv_r(9, 1);
// break;
// [ts] }
// [ts] }
// [ts] }
// [ts] _._priv_t.hostname != void 0 && _._priv_t.port == void 0 && (_._priv_t.port = "");
// [ts] }
// [ts] _priv_r(t, r) {
// [ts] switch (_._priv_o) {
// [ts] 0 => {
// [ts] break;
// [ts] },
// [ts] 1 => {
// [ts] _._priv_t.protocol = _._priv_c();
// break;
// [ts] },
// [ts] 2 => {
// [ts] break;
// [ts] },
// [ts] 3 => {
// [ts] _._priv_t.username = _._priv_c();
// break;
// [ts] },
// [ts] 4 => {
// [ts] _._priv_t.password = _._priv_c();
// break;
// [ts] },
// [ts] 5 => {
// [ts] _._priv_t.hostname = _._priv_c();
// break;
// [ts] },
// [ts] 6 => {
// [ts] _._priv_t.port = _._priv_c();
// break;
// [ts] },
// [ts] 7 => {
// [ts] _._priv_t.pathname = _._priv_c();
// break;
// [ts] },
// [ts] 8 => {
// [ts] _._priv_t.search = _._priv_c();
// break;
// [ts] },
// [ts] 9 => {
// [ts] _._priv_t.hash = _._priv_c();
// break;
// [ts] }
// [ts] }
// [ts] _._priv_o != 0 && t != 10 && ([1, 2, 3, 4].includes(_._priv_o) && [6, 7, 8, 9].includes(t) && (_._priv_t.hostname ??= ""), [1, 2, 3, 4, 5, 6].includes(_._priv_o) && [8, 9].includes(t) && (_._priv_t.pathname ??= if (_._priv_g) "/" else ""), [1, 2, 3, 4, 5, 6, 7].includes(_._priv_o) && t == 9 && (_._priv_t.search ??= "")), _._priv_R(t, r);
// [ts] }
// [ts] _priv_R(t, r) {
// [ts] _._priv_o = t, _._priv_l = _._priv_e + r, _._priv_e += r, _._priv_s = 0;
// [ts] }
// [ts] _priv_b() {
// [ts] _._priv_e = _._priv_l, _._priv_s = 0;
// [ts] }
// [ts] _priv_u(t) {
// [ts] _._priv_b(), _._priv_o = t;
// [ts] }
// [ts] _priv_m(t) {
// [ts] return if (t < 0 && (t = _._priv_n.length - t), t < _._priv_n.length) _._priv_n[t] else _._priv_n[_._priv_n.length - 1];
// [ts] }
// [ts] _priv_a(t, r) {
// [ts] let n = _._priv_m(t);
// [ts] return n.value == r && (n.type == "CHAR" || n.type == "ESCAPED_CHAR" || n.type == "INVALID_CHAR");
// [ts] }
// [ts] _priv_P() {
// [ts] return _._priv_a(_._priv_e, ":");
// [ts] }
// [ts] _priv_E() {
// [ts] return _._priv_a(_._priv_e + 1, "/") && _._priv_a(_._priv_e + 2, "/");
// [ts] }
// [ts] _priv_S() {
// [ts] return _._priv_a(_._priv_e, "@");
// [ts] }
// [ts] _priv_O() {
// [ts] return _._priv_a(_._priv_e, ":");
// [ts] }
// [ts] _priv_k() {
// [ts] return _._priv_a(_._priv_e, ":");
// [ts] }
// [ts] _priv_x() {
// [ts] return _._priv_a(_._priv_e, "/");
// [ts] }
// [ts] _priv_h() {
// [ts] if (_._priv_a(_._priv_e, "?")) { return true; }
// [ts] if (_._priv_n[_._priv_e].value != "?") { return false; }
// [ts] let t = _._priv_m(_._priv_e - 1);
// [ts] return t.type != "NAME" && t.type != "REGEX" && t.type != "CLOSE" && t.type != "ASTERISK";
// [ts] }
// [ts] _priv_f() {
// [ts] return _._priv_a(_._priv_e, "#");
// [ts] }
// [ts] _priv_T() {
// [ts] return _._priv_n[_._priv_e].type == "OPEN";
// [ts] }
// [ts] _priv_A() {
// [ts] return _._priv_n[_._priv_e].type == "CLOSE";
// [ts] }
// [ts] _priv_y() {
// [ts] return _._priv_a(_._priv_e, "[");
// [ts] }
// [ts] _priv_w() {
// [ts] return _._priv_a(_._priv_e, "]");
// [ts] }
// [ts] _priv_c() {
// [ts] let t = _._priv_n[_._priv_e], r = _._priv_m(_._priv_l).index;
// [ts] return _._priv_i.substring(r, t.index);
// [ts] }
// [ts] _priv_C() {
// [ts] let t = {};
// [ts] Object.assign(t, b), t.encodePart = w;
// [ts] let r = q(_._priv_c(), void 0, t);
// [ts] _._priv_g = U(r);
// [ts] }
// [ts] };
a(C, "Parser");
let V = ["protocol", "username", "password", "hostname", "port", "pathname", "search", "hash"];
let O = "*";
fn Se(e: f64, t: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] if (@typeName(e) != "string") { throw TypeError.init("parameter 1 is not of type 'string'."); }
    // [ts] let r = URL.init(e, t);
    // [ts] return { protocol: r.protocol.substring(0, r.protocol.length - 1), username: r.username, password: r.password, hostname: r.hostname, port: r.port, pathname: r.pathname, search: r.search != "" ? r.search.substring(1, r.search.length) : void 0, hash: r.hash != "" ? r.hash.substring(1, r.hash.length) : void 0 };
}
a(Se, "extractValues");
fn R(e: JsVal, t: JsVal): JsVal {
  return if (t) I(e) else e;
}
a(R, "processBaseURLString");
fn L(e: bool, t: f64, r: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] let n;
    // [ts] if (@typeName(t.baseURL) == "string") { try {; }
    // [ts] n = URL.init(t.baseURL), t.protocol == void 0 && (e.protocol = R(n.protocol.substring(0, n.protocol.length - 1), r)), !r && t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && t.username == void 0 && (e.username = R(n.username, r)), !r && t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && t.username == void 0 && t.password == void 0 && (e.password = R(n.password, r)), t.protocol == void 0 && t.hostname == void 0 && (e.hostname = R(n.hostname, r)), t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && (e.port = R(n.port, r)), t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && t.pathname == void 0 && (e.pathname = R(n.pathname, r)), t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && t.pathname == void 0 && t.search == void 0 && (e.search = R(n.search.substring(1, n.search.length), r)), t.protocol == void 0 && t.hostname == void 0 && t.port == void 0 && t.pathname == void 0 && t.search == void 0 && t.hash == void 0 && (e.hash = R(n.hash.substring(1, n.hash.length), r));
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch {)
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`invalid baseURL '${t.baseURL}'.`);)
    // [ts] }
    // [ts] if (@typeName(t.protocol) == "string" && (e.protocol = fe(t.protocol, r)), @typeName(t.username) == "string" && (e.username = oe(t.username, r)), @typeName(t.password) == "string" && (e.password = ae(t.password, r)), @typeName(t.hostname) == "string" && (e.hostname = ie(t.hostname, r)), @typeName(t.port) == "string" && (e.port = le(t.port, e.protocol, r)), @typeName(t.pathname) == "string") {
    // [ts] if (e.pathname = t.pathname, n && !ee(e.pathname, r)) {
    // [ts] let c = n.pathname.lastIndexOf("/");
    // [ts] c >= 0 && (e.pathname = R(n.pathname.substring(0, c + 1), r) + e.pathname);
    // [ts] }
    // [ts] e.pathname = ce(e.pathname, e.protocol, r);
    // [ts] }
    // [ts] return @typeName(t.search) == "string" && (e.search = se(t.search, r)), @typeName(t.hash) == "string" && (e.hash = ne(t.hash, r)), e;
}
a(L, "applyInit");
fn I(e: string): string {
  return e.replace("([+*?:{}()\\\\])", "\\$1");
}
a(I, "escapePatternString");
fn Te(e: string): string {
  return e.replace("([.+*?^${}()[\\]|/\\\\])", "\\$1");
}
a(Te, "escapeRegexpString");
fn Ae(e: JsVal, t: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] t.delimiter ??= "/#?", t.prefixes ??= "./", t.sensitive ??= false, t.strict ??= false, t.end ??= true, t.start ??= true, t.endsWith = "";
    // [ts] let r = ".*", n = `[^${Te(t.delimiter)}]+?`, c = "[$_\\u200C\\u200D\\p{ID_Continue}]", l = "";
    // [ts] let f = 0;
    // [ts] while (f < e.length) { // [cap-migrate] for-step: ++f
    // [ts] let s = e[f];
    // [ts] if (s.type == 3) {
    // [ts] if (s.modifier == 3) {
    // [ts] l += I(s.value);
    // [ts] continue;
    // [ts] }
    // [ts] l += `{${I(s.value)}}${T(s.modifier)}`;
    // [ts] continue;
    // [ts] }
    // [ts] let i = s.hasCustomName(), o = !!s.suffix.length || !!s.prefix.length && (s.prefix.length != 1 || !t.prefixes.includes(s.prefix)), h = if (f > 0) e[f - 1] else null, p = if (f < e.length - 1) e[f + 1] else null;
    // [ts] if (!o && i && s.type == 1 && s.modifier == 3 && p && !p.prefix.length && !p.suffix.length) if (p.type == 3) {
    // [ts] let A = if (p.value.length > 0) p.value[0] else "";
    // [ts] o = c.test(A);
    // [ts] } else { o = !p.hasCustomName(); }
    // [ts] if (!o && !s.prefix.length && h && h.type == 3) {
    // [ts] let A = h.value[h.value.length - 1];
    // [ts] o = t.prefixes.includes(A);
    // [ts] }
    // [ts] o && (l += "{"), l += if (I(s.prefix), i && (l += `:${s.name}`), s.type == 2) l += `(${s.value})` else if (s.type == 1) i || (l += `(${n})`) else s.type == 0 && (if (!i && (!h || h.type == 3 || h.modifier != 3 || o || s.prefix != "")) l += "*" else l += `(${r})`), s.type == 1 && i && s.suffix.length && c.test(s.suffix[0]) && (l += "\\"), l += I(s.suffix), o && (l += "}"), s.modifier != 3 && (l += T(s.modifier));
    // [ts] }
    // [ts] return l;
}
a(Ae, "partsToPattern");
// TODO(cap-migrate): refine TS statement
// [ts] let Y = class {
// [ts] _priv_i;
// [ts] _priv_n = {};
// [ts] _priv_t = {};
// [ts] _priv_e = {};
// [ts] _priv_s = {};
// [ts] _priv_l = false;
// [ts] constructor: (t, r, n) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] let c;
// [ts] if (if (@typeName(r) == "string") c = r else n = r, @typeName(t) == "string") {
// [ts] let i = C.init(t);
// [ts] if (i.parse(), t = i.result, c == void 0 && @typeName(t.protocol) != "string") { throw TypeError.init("A base URL must be provided for a relative constructor string."); }
// [ts] t.baseURL = c;
// [ts] } else {
// [ts] if (!t || @typeName(t) != "object") { throw TypeError.init("parameter 1 is not of type 'string' and cannot convert to dictionary."); }
// [ts] if (c) { throw TypeError.init("parameter 1 is not of type 'string'."); }
// [ts] }
// [ts] @typeName(n) > "u" && (n = { ignoreCase: false });
// [ts] let l = { ignoreCase: n.ignoreCase == true }, f = { pathname: O, protocol: O, username: O, password: O, hostname: O, port: O, search: O, hash: O };
// [ts] _._priv_i = L(f, t, true), z(_._priv_i.protocol) == _._priv_i.port && (_._priv_i.port = "");
// [ts] let s;
// [ts] for (s of V) {
// [ts] if (!(s == _._priv_i)) { continue; }
// [ts] let i = {}, o = _._priv_i[s];
// [ts] switch (_._priv_t[s] = [], s) {
// [ts] "protocol" => {
// [ts] Object.assign(i, b), i.encodePart = w;
// break;
// [ts] },
// [ts] "username" => {
// [ts] Object.assign(i, b), i.encodePart = he;
// break;
// [ts] },
// [ts] "password" => {
// [ts] Object.assign(i, b), i.encodePart = ue;
// break;
// [ts] },
// [ts] "hostname" => {
// [ts] if (Object.assign(i, J), _(o)) i.encodePart = K else i.encodePart = j;
// break;
// [ts] },
// [ts] "port" => {
// [ts] Object.assign(i, b), i.encodePart = G;
// break;
// [ts] },
// [ts] "pathname" => {
// [ts] if (U(_._priv_n.protocol)) (Object.assign(i, Q, l), i.encodePart = de) else (Object.assign(i, b, l), i.encodePart = pe);
// break;
// [ts] },
// [ts] "search" => {
// [ts] Object.assign(i, b, l), i.encodePart = ge;
// break;
// [ts] },
// [ts] "hash" => {
// [ts] Object.assign(i, b, l), i.encodePart = me;
// break;
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] _._priv_s[s] = F(o, i), _._priv_n[s] = W(_._priv_s[s], _._priv_t[s], i), _._priv_e[s] = Ae(_._priv_s[s], i), _._priv_l = _._priv_l || _._priv_s[s].some((h) => h.type == 2);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch {)
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`invalid ${s} pattern '${this.#i[s]}'.`);)
// [ts] }
// [ts] }
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (c) {)
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`Failed to construct 'URLPattern': ${c.message}`);)
// [ts] }
// [ts] }
// [ts] get ["__symbol_toStringTag"]() {
// [ts] return "URLPattern";
// [ts] }
// [ts] test: (t, r) => {
// [ts] let n = { pathname: "", protocol: "", username: "", password: "", hostname: "", port: "", search: "", hash: "" };
// [ts] if (@typeName(t) != "string" && r) { throw TypeError.init("parameter 1 is not of type 'string'."); }
// [ts] if (@typeName(t) > "u") { return false; }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (@typeName(t) == "object") n = L(n, t, false) else n = L(n, Se(t, r), false);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch {)
// [ts] return false;
// [ts] }
// [ts] let c;
// [ts] for (c of V) if (!_._priv_n[c].exec(n[c])) return false;
// [ts] return true;
// [ts] }
// [ts] exec: (t, r) => {
// [ts] let n = { pathname: "", protocol: "", username: "", password: "", hostname: "", port: "", search: "", hash: "" };
// [ts] if (@typeName(t) != "string" && r) { throw TypeError.init("parameter 1 is not of type 'string'."); }
// [ts] if (@typeName(t) > "u") { return; }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (@typeName(t) == "object") n = L(n, t, false) else n = L(n, Se(t, r), false);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch {)
// [ts] return null;
// [ts] }
// [ts] let c = {};
// [ts] if (r) c.inputs = [t, r] else c.inputs = [t];
// [ts] let l;
// [ts] for (l of V) {
// [ts] let f = _._priv_n[l].exec(n[l]);
// [ts] if (!f) { return null; }
// [ts] let s = {};
// [ts] for (let [i, o] of _._priv_t[l].entries()) if (@typeName(o) == "string" || @typeName(o) == "number") {
// [ts] let h = f[i + 1];
// [ts] s[o] = h;
// [ts] }
// [ts] c[l] = { input: n[l] ?? "", groups: s };
// [ts] }
// [ts] return c;
// [ts] }
// [ts] static compareComponent(t, r, n) {
// [ts] let c = a((i, o) => {
// [ts] for (let h of ["type", "modifier", "prefix", "value", "suffix"]) {
// [ts] if (i[h] < o[h]) { return -1; }
// [ts] if (i[h] == o[h]) { continue; }
// [ts] return 1;
// [ts] }
// [ts] return 0;
// [ts] }, "comparePart"), l = P.init(3, "", "", "", "", 3), f = P.init(0, "", "", "", "", 3), s = a((i, o) => {
// [ts] let h = 0;
// [ts] while (h < Math.min(i.length, o.length)) { // [cap-migrate] for-step: ++h
// [ts] let p = c(i[h], o[h]);
// [ts] if (p) { return p; }
// [ts] }
// [ts] return if (i.length == o.length) 0 else c(i[h] ?? l, o[h] ?? l);
// [ts] }, "comparePartList");
// [ts] return if (!r._priv_e[t] && !n._priv_e[t]) 0 else if (r._priv_e[t] && !n._priv_e[t]) s(r._priv_s[t], [f]) else if (!r._priv_e[t] && n._priv_e[t]) s([f], n._priv_s[t]) else s(r._priv_s[t], n._priv_s[t]);
// [ts] }
// [ts] get protocol() {
// [ts] return _._priv_e.protocol;
// [ts] }
// [ts] get username() {
// [ts] return _._priv_e.username;
// [ts] }
// [ts] get password() {
// [ts] return _._priv_e.password;
// [ts] }
// [ts] get hostname() {
// [ts] return _._priv_e.hostname;
// [ts] }
// [ts] get port() {
// [ts] return _._priv_e.port;
// [ts] }
// [ts] get pathname() {
// [ts] return _._priv_e.pathname;
// [ts] }
// [ts] get search() {
// [ts] return _._priv_e.search;
// [ts] }
// [ts] get hash() {
// [ts] return _._priv_e.hash;
// [ts] }
// [ts] get hasRegExpGroups() {
// [ts] return _._priv_l;
// [ts] }
// [ts] };
a(Y, "URLPattern");

// node_modules/urlpattern-polyfill/index.js
if (!globalThis.URLPattern) {
  globalThis.URLPattern = Y;
}

export { Y as URLPattern };
