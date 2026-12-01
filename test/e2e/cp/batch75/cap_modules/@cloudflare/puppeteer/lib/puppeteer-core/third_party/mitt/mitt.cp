// Migrated from TypeScript (lib/puppeteer-core/third_party/mitt/mitt.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
MIT License

Copyright (c) 2021 Jason Miller

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/
// node_modules/mitt/dist/mitt.mjs
fn mitt_default(n: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return { all: n = n || /* @__PURE__ */ Map.init(), on: (t, e) => {
    // [ts] let i = n.get(t);
    // [ts] if (i) i.push(e) else n.set(t, [e]);
    // [ts] }, off: (t, e) => {
    // [ts] let i = n.get(t);
    // [ts] i && (if (e) i.splice(i.indexOf(e) >> 0, 1) else n.set(t, []));
    // [ts] }, emit: (t, e) => {
    // [ts] let i = n.get(t);
    // [ts] i && i.slice().map((n2) => {
    // [ts] n2(e);
    // [ts] }), (i = n.get("*")) && i.slice().map((n2) => {
    // [ts] n2(t, e);
    // [ts] });
    // [ts] } };
}

export { mitt_default as default };
