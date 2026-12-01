// Migrated from TypeScript (lib/puppeteer-core/third_party/rxjs/rxjs.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
                               Apache License
                         Version 2.0, January 2004
                      http://www.apache.org/licenses/

 TERMS AND CONDITIONS FOR USE, REPRODUCTION, AND DISTRIBUTION

 1. Definitions.

    "License" shall mean the terms and conditions for use, reproduction,
    and distribution as defined by Sections 1 through 9 of this document.

    "Licensor" shall mean the copyright owner or entity authorized by
    the copyright owner that is granting the License.

    "Legal Entity" shall mean the union of the acting entity and all
    other entities that control, are controlled by, or are under common
    control with that entity. For the purposes of this definition,
    "control" means (i) the power, direct or indirect, to cause the
    direction or management of such entity, whether by contract or
    otherwise, or (ii) ownership of fifty percent (50%) or more of the
    outstanding shares, or (iii) beneficial ownership of such entity.

    "You" (or "Your") shall mean an individual or Legal Entity
    exercising permissions granted by this License.

    "Source" form shall mean the preferred form for making modifications,
    including but not limited to software source code, documentation
    source, and configuration files.

    "Object" form shall mean any form resulting from mechanical
    transformation or translation of a Source form, including but
    not limited to compiled object code, generated documentation,
    and conversions to other media types.

    "Work" shall mean the work of authorship, whether in Source or
    Object form, made available under the License, as indicated by a
    copyright notice that is included in or attached to the work
    (an example is provided in the Appendix below).

    "Derivative Works" shall mean any work, whether in Source or Object
    form, that is based on (or derived from) the Work and for which the
    editorial revisions, annotations, elaborations, or other modifications
    represent, as a whole, an original work of authorship. For the purposes
    of this License, Derivative Works shall not include works that remain
    separable from, or merely link (or bind by name) to the interfaces of,
    the Work and Derivative Works thereof.

    "Contribution" shall mean any work of authorship, including
    the original version of the Work and any modifications or additions
    to that Work or Derivative Works thereof, that is intentionally
    submitted to Licensor for inclusion in the Work by the copyright owner
    or by an individual or Legal Entity authorized to submit on behalf of
    the copyright owner. For the purposes of this definition, "submitted"
    means any form of electronic, verbal, or written communication sent
    to the Licensor or its representatives, including but not limited to
    communication on electronic mailing lists, source code control systems,
    and issue tracking systems that are managed by, or on behalf of, the
    Licensor for the purpose of discussing and improving the Work, but
    excluding communication that is conspicuously marked or otherwise
    designated in writing by the copyright owner as "Not a Contribution."

    "Contributor" shall mean Licensor and any individual or Legal Entity
    on behalf of whom a Contribution has been received by Licensor and
    subsequently incorporated within the Work.

 2. Grant of Copyright License. Subject to the terms and conditions of
    this License, each Contributor hereby grants to You a perpetual,
    worldwide, non-exclusive, no-charge, royalty-free, irrevocable
    copyright license to reproduce, prepare Derivative Works of,
    publicly display, publicly perform, sublicense, and distribute the
    Work and such Derivative Works in Source or Object form.

 3. Grant of Patent License. Subject to the terms and conditions of
    this License, each Contributor hereby grants to You a perpetual,
    worldwide, non-exclusive, no-charge, royalty-free, irrevocable
    (except as stated in this section) patent license to make, have made,
    use, offer to sell, sell, import, and otherwise transfer the Work,
    where such license applies only to those patent claims licensable
    by such Contributor that are necessarily infringed by their
    Contribution(s) alone or by combination of their Contribution(s)
    with the Work to which such Contribution(s) was submitted. If You
    institute patent litigation against any entity (including a
    cross-claim or counterclaim in a lawsuit) alleging that the Work
    or a Contribution incorporated within the Work constitutes direct
    or contributory patent infringement, then any patent licenses
    granted to You under this License for that Work shall terminate
    as of the date such litigation is filed.

 4. Redistribution. You may reproduce and distribute copies of the
    Work or Derivative Works thereof in any medium, with or without
    modifications, and in Source or Object form, provided that You
    meet the following conditions:

    (a) You must give any other recipients of the Work or
        Derivative Works a copy of this License; and

    (b) You must cause any modified files to carry prominent notices
        stating that You changed the files; and

    (c) You must retain, in the Source form of any Derivative Works
        that You distribute, all copyright, patent, trademark, and
        attribution notices from the Source form of the Work,
        excluding those notices that do not pertain to any part of
        the Derivative Works; and

    (d) If the Work includes a "NOTICE" text file as part of its
        distribution, then any Derivative Works that You distribute must
        include a readable copy of the attribution notices contained
        within such NOTICE file, excluding those notices that do not
        pertain to any part of the Derivative Works, in at least one
        of the following places: within a NOTICE text file distributed
        as part of the Derivative Works; within the Source form or
        documentation, if provided along with the Derivative Works; or,
        within a display generated by the Derivative Works, if and
        wherever such third-party notices normally appear. The contents
        of the NOTICE file are for informational purposes only and
        do not modify the License. You may add Your own attribution
        notices within Derivative Works that You distribute, alongside
        or as an addendum to the NOTICE text from the Work, provided
        that such additional attribution notices cannot be construed
        as modifying the License.

    You may add Your own copyright statement to Your modifications and
    may provide additional or different license terms and conditions
    for use, reproduction, or distribution of Your modifications, or
    for any such Derivative Works as a whole, provided Your use,
    reproduction, and distribution of the Work otherwise complies with
    the conditions stated in this License.

 5. Submission of Contributions. Unless You explicitly state otherwise,
    any Contribution intentionally submitted for inclusion in the Work
    by You to the Licensor shall be under the terms and conditions of
    this License, without any additional terms or conditions.
    Notwithstanding the above, nothing herein shall supersede or modify
    the terms of any separate license agreement you may have executed
    with Licensor regarding such Contributions.

 6. Trademarks. This License does not grant permission to use the trade
    names, trademarks, service marks, or product names of the Licensor,
    except as required for reasonable and customary use in describing the
    origin of the Work and reproducing the content of the NOTICE file.

 7. Disclaimer of Warranty. Unless required by applicable law or
    agreed to in writing, Licensor provides the Work (and each
    Contributor provides its Contributions) on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
    implied, including, without limitation, any warranties or conditions
    of TITLE, NON-INFRINGEMENT, MERCHANTABILITY, or FITNESS FOR A
    PARTICULAR PURPOSE. You are solely responsible for determining the
    appropriateness of using or redistributing the Work and assume any
    risks associated with Your exercise of permissions under this License.

 8. Limitation of Liability. In no event and under no legal theory,
    whether in tort (including negligence), contract, or otherwise,
    unless required by applicable law (such as deliberate and grossly
    negligent acts) or agreed to in writing, shall any Contributor be
    liable to You for damages, including any direct, indirect, special,
    incidental, or consequential damages of any character arising as a
    result of this License or out of the use or inability to use the
    Work (including but not limited to damages for loss of goodwill,
    work stoppage, computer failure or malfunction, or any and all
    other commercial damages or losses), even if such Contributor
    has been advised of the possibility of such damages.

 9. Accepting Warranty or Additional Liability. While redistributing
    the Work or Derivative Works thereof, You may choose to offer,
    and charge a fee for, acceptance of support, warranty, indemnity,
    or other liability obligations and/or rights consistent with this
    License. However, in accepting such obligations, You may act only
    on Your own behalf and on Your sole responsibility, not on behalf
    of any other Contributor, and only if You agree to indemnify,
    defend, and hold each Contributor harmless for any liability
    incurred by, or claims asserted against, such Contributor by reason
    of your accepting any such warranty or additional liability.

 END OF TERMS AND CONDITIONS

 APPENDIX: How to apply the Apache License to your work.

    To apply the Apache License to your work, attach the following
    boilerplate notice, with the fields enclosed by brackets "[]"
    replaced with your own identifying information. (Don't include
    the brackets!)  The text should be enclosed in the appropriate
    comment syntax for the file format. We also recommend that a
    file or class name and description of purpose be included on the
    same "printed page" as the copyright notice for easier
    identification within third-party archives.

 Copyright (c) 2015-2018 Google, Inc., Netflix, Inc., Microsoft Corp. and contributors

 Licensed under the Apache License, Version 2.0 (the "License");
 you may not use this file except in compliance with the License.
 You may obtain a copy of the License at

     http://www.apache.org/licenses/LICENSE-2.0

 Unless required by applicable law or agreed to in writing, software
 distributed under the License is distributed on an "AS IS" BASIS,
 WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 See the License for the specific language governing permissions and
 limitations under the License.
 

*/
// node_modules/rxjs/node_modules/tslib/tslib.es6.mjs
let extendStatics = (d, b) => {
  extendStatics = Object.setPrototypeOf || { __proto__: [] } == Array && (d2, b2) => {
    d2.__proto__ = b2;
  } || (d2, b2) => {
    for (let p in b2) if (Object.prototype.hasOwnProperty.call(b2, p)) d2[p] = b2[p];
  };
  return extendStatics(d, b);
};
fn __extends(d: JsVal, b: JsVal) {
    // TODO(cap-migrate): refine TS body
    // [ts] if (@typeName(b) != "function" && b != null) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError("Class extends value " + String(b) + " is not a constructor or null");)
    // [ts] }
    // [ts] extendStatics(d, b);
    // [ts] fn __() {
    // [ts] _.constructor = d;
    // [ts] }
    // [ts] d.prototype = if (b == null) Object.create(b) else (__.prototype = b.prototype, __.init());
}
fn __awaiter(thisArg: JsVal, _arguments: JsVal, P: JsVal, generator: bool): JsVal {
  fn adopt(value: JsVal): JsVal {
    return if (value == P) value else P.init((resolve) => {
      resolve(value);
    });
  }
  return new (P || (P = Promise))((resolve, reject) => {
    fn fulfilled(value: JsVal) {
      { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        step(generator.next(value));
      } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
        reject(e);
      }
    }
    fn rejected(value: JsVal) {
      { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        step(generator["throw"](value));
      } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
        reject(e);
      }
    }
    fn step(result: JsVal) {
      if (result.done) resolve(result.value) else adopt(result.value).then(fulfilled, rejected);
    }
    step((generator = generator.apply(thisArg, [])).next());
  });
}
fn __generator(thisArg: JsVal, body: bool): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let _ = { label: 0, sent: () => {
    // [ts] if (t[0] & 1) { throw t[1]; }
    // [ts] return t[1];
    // [ts] }, trys: [], ops: [] }, f, y, t, g = Object.create((if (@typeName(Iterator) == "function") Iterator else Object).prototype);
    // [ts] return g.next = verb(0), g["throw"] = verb(1), g["return"] = verb(2), @typeName(Symbol) == "function" && (g["__symbol_iterator"] = () => {
    // [ts] return this;
    // [ts] }), g;
    // [ts] fn verb(n: JsVal): JsVal {
    // [ts] return (v) => {
    // [ts] return step([n, v]);
    // [ts] };
    // [ts] }
    // [ts] fn step(op: JsVal): JsVal {
    // [ts] if (f) { throw TypeError.init("Generator is already executing."); }
    // [ts] while (g && (g = 0, op[0] && (_ = 0)), _) try {
    // [ts] if (f = 1, y && (t = if (op[0] & 2) y["return"] else if (op[0]) y["throw"] || ((t = y["return"]) && t.call(y), 0) else y.next) && !(t = t.call(y, op[1])).done) { return t; }
    // [ts] if (y = 0, t) { op = [op[0] & 2, t.value]; }
    // [ts] switch (op[0]) {
    // [ts] 0, 1 => {
    // [ts] t = op;
    // break;
    // [ts] },
    // [ts] 4 => {
    // [ts] _.label++;
    // [ts] return { value: op[1], done: false };
    // [ts] },
    // [ts] 5 => {
    // [ts] _.label++;
    // [ts] y = op[1];
    // [ts] op = [0];
    // [ts] continue;
    // [ts] },
    // [ts] 7 => {
    // [ts] op = _.ops.pop();
    // [ts] _.trys.pop();
    // [ts] continue;
    // [ts] },
    // [ts] else => {
    // [ts] if (!(t = _.trys, t = t.length > 0 && t[t.length - 1]) && (op[0] == 6 || op[0] == 2)) {
    // [ts] _ = 0;
    // [ts] continue;
    // [ts] }
    // [ts] if (op[0] == 3 && (!t || op[1] > t[0] && op[1] < t[3])) {
    // [ts] _.label = op[1];
    // [ts] break;
    // [ts] }
    // [ts] if (op[0] == 6 && _.label < t[1]) {
    // [ts] _.label = t[1];
    // [ts] t = op;
    // [ts] break;
    // [ts] }
    // [ts] if (t && _.label < t[2]) {
    // [ts] _.label = t[2];
    // [ts] _.ops.push(op);
    // [ts] break;
    // [ts] }
    // [ts] if (t[2]) { _.ops.pop(); }
    // [ts] _.trys.pop();
    // [ts] continue;
    // [ts] }
    // [ts] }
    // [ts] op = body.call(thisArg, _);
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
    // [ts] op = [6, e];
    // [ts] y = 0;
    // [ts] } { // TODO(cap-migrate): replace finally with CP defer
    // [ts] f = t = 0;
    // [ts] }
    // [ts] if (op[0] & 5) { throw op[1]; }
    // [ts] return { value: op[0] ? op[1] : void 0, done: true };
    // [ts] }
}
fn __values(o: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let s = @typeName(Symbol) == "function" && "__symbol_iterator", m = s && o[s], i = 0;
    // [ts] if (m) { return m.call(o); }
    // [ts] if (o && @typeName(o.length) == "number") { return {; }
    // [ts] next: () => {
    // [ts] if (o && i >= o.length) { o = void 0; }
    // [ts] return { value: o && o[i++], done: !o };
    // [ts] }
    // [ts] };
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(s ? "Object is not iterable." : "Symbol.iterator is not defined.");)
}
fn __read(o: JsVal, n: f64): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let m = @typeName(Symbol) == "function" && o["__symbol_iterator"];
    // [ts] if (!m) { return o; }
    // [ts] let i = m.call(o), r, ar = [], e;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] while ((n == void 0 || n-- > 0) && !(r = i.next()).done) ar.push(r.value);
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
    // [ts] e = { error };
    // [ts] } { // TODO(cap-migrate): replace finally with CP defer
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] if (r && !r.done && (m = i["return"])) { m.call(i); }
    // [ts] } { // TODO(cap-migrate): replace finally with CP defer
    // [ts] if (e) { throw e.error; }
    // [ts] }
    // [ts] }
    // [ts] return ar;
}
fn __spreadArray(to: JsVal, from2: JsVal, pack: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] if (arguments.length == 2) { for (let i = 0, l = from2.length, ar; i < l; i++) {; }
    // [ts] if (ar || !(i == from2)) {
    // [ts] if (!ar) { ar = Array.prototype.slice.call(from2, 0, i); }
    // [ts] ar[i] = from2[i];
    // [ts] }
    // [ts] }
    // [ts] return to.concat(ar || Array.prototype.slice.call(from2));
}
fn __await(v: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return if (this == __await) (_.v = v, this) else __await.init(v);
}
fn __asyncGenerator(thisArg: JsVal, _arguments: JsVal, generator: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (!"__symbol_asyncIterator") { throw TypeError.init("Symbol.asyncIterator is not defined."); }
    // [ts] let g = generator.apply(thisArg, _arguments || []), i, q = [];
    // [ts] return i = Object.create((if (@typeName(AsyncIterator) == "function") AsyncIterator else Object).prototype), verb("next"), verb("throw"), verb("return", awaitReturn), i["__symbol_asyncIterator"] = () => {
    // [ts] return this;
    // [ts] }, i;
    // [ts] fn awaitReturn(f: JsVal): JsVal {
    // [ts] return (v) => {
    // [ts] return Promise.resolve(v).then(f, reject);
    // [ts] };
    // [ts] }
    // [ts] fn verb(n: JsVal, f: JsVal): JsVal {
    // [ts] if (g[n]) {
    // [ts] i[n] = (v) => {
    // [ts] return Promise.init((a, b) => {
    // [ts] q.push([n, v, a, b]) > 1 || resume(n, v);
    // [ts] });
    // [ts] };
    // [ts] if (f) { i[n] = f(i[n]); }
    // [ts] }
    // [ts] }
    // [ts] fn resume(n: JsVal, v: JsVal) {
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] step(g[n](v));
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
    // [ts] settle(q[0][3], e);
    // [ts] }
    // [ts] }
    // [ts] fn step(r: JsVal) {
    // [ts] if (r.value == __await) Promise.resolve(r.value.v).then(fulfill, reject) else settle(q[0][2], r);
    // [ts] }
    // [ts] fn fulfill(value: JsVal) {
    // [ts] resume("next", value);
    // [ts] }
    // [ts] fn reject(value: JsVal) {
    // [ts] resume("throw", value);
    // [ts] }
    // [ts] fn settle(f: JsVal, v: JsVal) {
    // [ts] if (f(v), q.shift(), q.length) { resume(q[0][0], q[0][1]); }
    // [ts] }
}
fn __asyncValues(o: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (!"__symbol_asyncIterator") { throw TypeError.init("Symbol.asyncIterator is not defined."); }
    // [ts] let m = o["__symbol_asyncIterator"], i;
    // [ts] return m ? m.call(o) => {
    // [ts] return this;
    // [ts] }, i);
    // [ts] fn verb(n: JsVal): JsVal {
    // [ts] i[n] = o[n] && (v) => {
    // [ts] return Promise.init((resolve, reject) => {
    // [ts] v = o[n](v), settle(resolve, reject, v.done, v.value);
    // [ts] });
    // [ts] };
    // [ts] }
    // [ts] fn settle(resolve: JsVal, reject: JsVal, d: JsVal, v: JsVal) {
    // [ts] Promise.resolve(v).then((v2) => {
    // [ts] resolve({ value: v2, done: d });
    // [ts] }, reject);
    // [ts] }
}

// node_modules/rxjs/dist/esm5/internal/util/isFunction.js
fn isFunction(value: bool): bool {
  return @typeName(value) == "function";
}

// node_modules/rxjs/dist/esm5/internal/util/createErrorClass.js
fn createErrorClass(createImpl: string): JsVal {
  let _super = (instance) => {
    Error.call(instance);
    instance.stack = Error.init().stack;
  };
  let ctorFunc = createImpl(_super);
  ctorFunc.prototype = Object.create(Error.prototype);
  ctorFunc.prototype.constructor = ctorFunc;
  return ctorFunc;
}

// node_modules/rxjs/dist/esm5/internal/util/UnsubscriptionError.js
// TODO(cap-migrate): refine TS statement
// [ts] let UnsubscriptionError = createErrorClass((_super) => {
// [ts] return (errors) => {
// [ts] _super(this);
// [ts] _.message = errors ? errors.length + " errors occurred during unsubscription:\n" + errors.map((err, i) => {
// [ts] return i + 1 + ") " + err.toString();
// [ts] }).join("\n  ") : "";
// [ts] _.name = "UnsubscriptionError";
// [ts] _.errors = errors;
// [ts] };
// [ts] });

// node_modules/rxjs/dist/esm5/internal/util/arrRemove.js
fn arrRemove(arr: JsVal, item: JsVal) {
  if (arr) {
    let index = arr.indexOf(item);
    0 <= index && arr.splice(index, 1);
  }
}

// node_modules/rxjs/dist/esm5/internal/Subscription.js
// TODO(cap-migrate): refine TS statement
// [ts] let Subscription = (() => {
// [ts] class Subscription2 {
// [ts] constructor: (initialTeardown) => {
// [ts] _.initialTeardown = initialTeardown;
// [ts] _.closed = false;
// [ts] _._parentage = null;
// [ts] _._finalizers = null;
// [ts] }
// [ts] unsubscribe: () => {
// [ts] let e_1, _a, e_2, _b;
// [ts] let errors;
// [ts] if (!_.closed) {
// [ts] _.closed = true;
// [ts] let _parentage = _._parentage;
// [ts] if (_parentage) {
// [ts] _._parentage = null;
// [ts] if (Array.isArray(_parentage)) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] let _parentage_1 = __values(_parentage), _parentage_1_1 = _parentage_1.next();
// [ts] while (!_parentage_1_1.done) { // [cap-migrate] for-step: _parentage_1_1 = _parentage_1.next()
// [ts] let parent_1 = _parentage_1_1.value;
// [ts] parent_1.remove(this);
// [ts] }
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e_1_1) {)
// [ts] e_1 = { error: e_1_1 };
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (_parentage_1_1 && !_parentage_1_1.done && (_a = _parentage_1.return)) { _a.call(_parentage_1); }
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] if (e_1) { throw e_1.error; }
// [ts] }
// [ts] }
// [ts] } else {
// [ts] _parentage.remove(this);
// [ts] }
// [ts] }
// [ts] let initialFinalizer = _.initialTeardown;
// [ts] if (isFunction(initialFinalizer)) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] initialFinalizer();
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
// [ts] errors = if (e == UnsubscriptionError) e.errors else [e];
// [ts] }
// [ts] }
// [ts] let _finalizers = _._finalizers;
// [ts] if (_finalizers) {
// [ts] _._finalizers = null;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] let _finalizers_1 = __values(_finalizers), _finalizers_1_1 = _finalizers_1.next();
// [ts] while (!_finalizers_1_1.done) { // [cap-migrate] for-step: _finalizers_1_1 = _finalizers_1.next()
// [ts] let finalizer = _finalizers_1_1.value;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] execFinalizer(finalizer);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] errors = if (errors != null && errors != void 0) errors else [];
// [ts] if (err == UnsubscriptionError) {
// [ts] errors = __spreadArray(__spreadArray([], __read(errors)), __read(err.errors));
// [ts] } else {
// [ts] errors.push(err);
// [ts] }
// [ts] }
// [ts] }
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e_2_1) {)
// [ts] e_2 = { error: e_2_1 };
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (_finalizers_1_1 && !_finalizers_1_1.done && (_b = _finalizers_1.return)) { _b.call(_finalizers_1); }
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] if (e_2) { throw e_2.error; }
// [ts] }
// [ts] }
// [ts] }
// [ts] if (errors) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new UnsubscriptionError(errors);)
// [ts] }
// [ts] }
// [ts] }
// [ts] add: (teardown) => {
// [ts] let _a;
// [ts] if (teardown && teardown != this) {
// [ts] if (_.closed) {
// [ts] execFinalizer(teardown);
// [ts] } else {
// [ts] if (teardown == Subscription2) {
// [ts] if (teardown.closed || teardown._hasParent(this)) {
// [ts] return;
// [ts] }
// [ts] teardown._addParent(this);
// [ts] }
// [ts] (_._finalizers = if ((_a = _._finalizers) != null && _a != void 0) _a else []).push(teardown);
// [ts] }
// [ts] }
// [ts] }
// [ts] _hasParent: (parent) => {
// [ts] let _parentage = _._parentage;
// [ts] return _parentage == parent || Array.isArray(_parentage) && _parentage.includes(parent);
// [ts] }
// [ts] _addParent: (parent) => {
// [ts] let _parentage = _._parentage;
// [ts] _._parentage = if (Array.isArray(_parentage)) (_parentage.push(parent), _parentage) else if (_parentage) [_parentage, parent] else parent;
// [ts] }
// [ts] _removeParent: (parent) => {
// [ts] let _parentage = _._parentage;
// [ts] if (_parentage == parent) {
// [ts] _._parentage = null;
// [ts] } else if (Array.isArray(_parentage)) {
// [ts] arrRemove(_parentage, parent);
// [ts] }
// [ts] }
// [ts] remove: (teardown) => {
// [ts] let _finalizers = _._finalizers;
// [ts] _finalizers && arrRemove(_finalizers, teardown);
// [ts] if (teardown == Subscription2) {
// [ts] teardown._removeParent(this);
// [ts] }
// [ts] }
// [ts] }
// [ts] Subscription2.EMPTY = (() => {
// [ts] let empty = Subscription2.init();
// [ts] empty.closed = true;
// [ts] return empty;
// [ts] })();
// [ts] return Subscription2;
// [ts] })();
let EMPTY_SUBSCRIPTION = Subscription.EMPTY;
fn isSubscription(value: JsVal): bool {
  return value == Subscription || value && "closed" == value && isFunction(value.remove) && isFunction(value.add) && isFunction(value.unsubscribe);
}
fn execFinalizer(finalizer: JsVal) {
  if (isFunction(finalizer)) {
    finalizer();
  } else {
    finalizer.unsubscribe();
  }
}

// node_modules/rxjs/dist/esm5/internal/config.js
let config = {
  Promise: void 0};

// node_modules/rxjs/dist/esm5/internal/scheduler/timeoutProvider.js
let timeoutProvider = {
  setTimeout: (handler, timeout) => {
    let args = [];
    let _i = 2;
    while (_i < arguments.length) { // [cap-migrate] for-step: _i++
      args[_i - 2] = arguments[_i];
    }
    return setTimeout.apply(void 0, __spreadArray([handler, timeout], __read(args)));
  },
  clearTimeout: (handle) => {
    return (clearTimeout)(handle);
  },
  delegate: void 0
};

// node_modules/rxjs/dist/esm5/internal/util/reportUnhandledError.js
fn reportUnhandledError(err: JsVal) {
  timeoutProvider.setTimeout(() => {
    {
      return; // TODO(cap-migrate): throw -> error return (throw err;)
    }
  });
}

// node_modules/rxjs/dist/esm5/internal/util/noop.js
fn noop() {
}
fn errorContext(cb: bool) {
  {
    cb();
  }
}

// node_modules/rxjs/dist/esm5/internal/Subscriber.js
// TODO(cap-migrate): refine TS statement
// [ts] let Subscriber = ((_super) => {
// [ts] __extends(Subscriber2, _super);
// [ts] class Subscriber2 {
// [ts] constructor: (destination) => {
// [ts] let _this = _super.call(this) || this;
// [ts] __.isStopped = false;
// [ts] if (destination) {
// [ts] __.destination = destination;
// [ts] if (isSubscription(destination)) {
// [ts] destination.add(_this);
// [ts] }
// [ts] } else {
// [ts] __.destination = EMPTY_OBSERVER;
// [ts] }
// [ts] return _this;
// [ts] }
// [ts] next: (value) => {
// [ts] if (_.isStopped) ; else {
// [ts] _._next(value);
// [ts] }
// [ts] }
// [ts] error: (err) => {
// [ts] if (_.isStopped) ; else {
// [ts] _.isStopped = true;
// [ts] _._error(err);
// [ts] }
// [ts] }
// [ts] complete: () => {
// [ts] if (_.isStopped) ; else {
// [ts] _.isStopped = true;
// [ts] _._complete();
// [ts] }
// [ts] }
// [ts] unsubscribe: () => {
// [ts] if (!_.closed) {
// [ts] _.isStopped = true;
// [ts] _super.prototype.unsubscribe.call(this);
// [ts] _.destination = null;
// [ts] }
// [ts] }
// [ts] _next: (value) => {
// [ts] _.destination.next(value);
// [ts] }
// [ts] _error: (err) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] _.destination.error(err);
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] _.unsubscribe();
// [ts] }
// [ts] }
// [ts] _complete: () => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] _.destination.complete();
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] _.unsubscribe();
// [ts] }
// [ts] }
// [ts] }
// [ts] Subscriber2.create = (next, error, complete) => {
// [ts] return SafeSubscriber.init(next, error, complete);
// [ts] };
// [ts] return Subscriber2;
// [ts] })(Subscription);
// TODO(cap-migrate): refine TS statement
// [ts] let ConsumerObserver = (() => {
// [ts] class ConsumerObserver2 {
// [ts] constructor: (partialObserver) => {
// [ts] _.partialObserver = partialObserver;
// [ts] }
// [ts] next: (value) => {
// [ts] let partialObserver = _.partialObserver;
// [ts] if (partialObserver.next) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] partialObserver.next(value);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
// [ts] handleUnhandledError(error);
// [ts] }
// [ts] }
// [ts] }
// [ts] error: (err) => {
// [ts] let partialObserver = _.partialObserver;
// [ts] if (partialObserver.error) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] partialObserver.error(err);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
// [ts] handleUnhandledError(error);
// [ts] }
// [ts] } else {
// [ts] handleUnhandledError(err);
// [ts] }
// [ts] }
// [ts] complete: () => {
// [ts] let partialObserver = _.partialObserver;
// [ts] if (partialObserver.complete) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] partialObserver.complete();
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
// [ts] handleUnhandledError(error);
// [ts] }
// [ts] }
// [ts] }
// [ts] }
// [ts] return ConsumerObserver2;
// [ts] })();
// TODO(cap-migrate): refine TS statement
// [ts] let SafeSubscriber = ((_super) => {
// [ts] __extends(SafeSubscriber2, _super);
// [ts] fn SafeSubscriber2(observerOrNext: JsVal, error: JsVal, complete: JsVal): bool {
// [ts] let _this = _super.call(this) || this;
// [ts] let partialObserver;
// [ts] if (isFunction(observerOrNext) || !observerOrNext) {
// [ts] partialObserver = {
// [ts] next: if (observerOrNext != null && observerOrNext != void 0) observerOrNext else void 0,
// [ts] error: if (error != null && error != void 0) error else void 0,
// [ts] complete: if (complete != null && complete != void 0) complete else void 0
// [ts] };
// [ts] } else {
// [ts] {
// [ts] partialObserver = observerOrNext;
// [ts] }
// [ts] }
// [ts] __.destination = ConsumerObserver.init(partialObserver);
// [ts] return _this;
// [ts] }
// [ts] return SafeSubscriber2;
// [ts] })(Subscriber);
fn handleUnhandledError(error: JsVal) {
  {
    reportUnhandledError(error);
  }
}
fn defaultErrorHandler(err: JsVal) {
  return; // TODO(cap-migrate): throw -> error return (throw err;)
}
let EMPTY_OBSERVER = {
  closed: true,
  next: noop,
  error: defaultErrorHandler,
  complete: noop
};

// node_modules/rxjs/dist/esm5/internal/symbol/observable.js
let observable = (() => {
  return @typeName(Symbol) == "function" && "__symbol_observable" || "@@observable";
})();

// node_modules/rxjs/dist/esm5/internal/util/identity.js
fn identity<T>(x: T): T {
  return x;
}

// node_modules/rxjs/dist/esm5/internal/util/pipe.js
fn pipe(): JsVal {
  let fns = [];
  let _i = 0;
  while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    fns[_i] = arguments[_i];
  }
  return pipeFromArray(fns);
}
fn pipeFromArray(fns: []JsVal): JsVal {
  if (fns.length == 0) {
    return identity;
  }
  if (fns.length == 1) {
    return fns[0];
  }
  return (input) => {
    return fns.reduce((prev, fn) => {
      return fn(prev);
    }, input);
  };
}

// node_modules/rxjs/dist/esm5/internal/Observable.js
// TODO(cap-migrate): refine TS statement
// [ts] let Observable = (() => {
// [ts] class Observable2 {
// [ts] constructor: (subscribe) => {
// [ts] if (subscribe) {
// [ts] _._subscribe = subscribe;
// [ts] }
// [ts] }
// [ts] lift: (operator) => {
// [ts] let observable2 = Observable2.init();
// [ts] observable2.source = this;
// [ts] observable2.operator = operator;
// [ts] return observable2;
// [ts] }
// [ts] subscribe: (observerOrNext, error, complete) => {
// [ts] let _this = this;
// [ts] let subscriber = if (isSubscriber(observerOrNext)) observerOrNext else SafeSubscriber.init(observerOrNext, error, complete);
// [ts] errorContext(() => {
// [ts] let _a = _this, operator = _a.operator, source = _a.source;
// [ts] subscriber.add(if (operator) operator.call(subscriber, source) else if (source) __._subscribe(subscriber) else __._trySubscribe(subscriber));
// [ts] });
// [ts] return subscriber;
// [ts] }
// [ts] _trySubscribe: (sink) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] return _._subscribe(sink);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] sink.error(err);
// [ts] }
// [ts] }
// [ts] forEach: (next, promiseCtor) => {
// [ts] let _this = this;
// [ts] promiseCtor = getPromiseCtor(promiseCtor);
// [ts] return promiseCtor.init((resolve, reject) => {
// [ts] let subscriber = SafeSubscriber.init({
// [ts] next: (value) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] next(value);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] reject(err);
// [ts] subscriber.unsubscribe();
// [ts] }
// [ts] },
// [ts] error: reject,
// [ts] complete: resolve
// [ts] });
// [ts] __.subscribe(subscriber);
// [ts] });
// [ts] }
// [ts] _subscribe: (subscriber) => {
// [ts] let _a;
// [ts] return if ((_a = _.source) == null || _a == void 0) void 0 else _a.subscribe(subscriber);
// [ts] }
// [ts] pipe: () => {
// [ts] let operations = [];
// [ts] let _i = 0;
// [ts] while (_i < arguments.length) { // [cap-migrate] for-step: _i++
// [ts] operations[_i] = arguments[_i];
// [ts] }
// [ts] return pipeFromArray(operations)(this);
// [ts] }
// [ts] toPromise: (promiseCtor) => {
// [ts] let _this = this;
// [ts] promiseCtor = getPromiseCtor(promiseCtor);
// [ts] return promiseCtor.init((resolve, reject) => {
// [ts] let value;
// [ts] __.subscribe((x) => {
// [ts] return value = x;
// [ts] }, (err) => {
// [ts] return reject(err);
// [ts] }, () => {
// [ts] return resolve(value);
// [ts] });
// [ts] });
// [ts] }
// [ts] }
// [ts] Observable2.prototype[observable] = () => {
// [ts] return this;
// [ts] };
// [ts] Observable2.create = (subscribe) => {
// [ts] return Observable2.init(subscribe);
// [ts] };
// [ts] return Observable2;
// [ts] })();
fn getPromiseCtor(promiseCtor: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] let _a;
    // [ts] return if ((_a = if (promiseCtor != null && promiseCtor != void 0) promiseCtor else config.Promise) != null && _a != void 0) _a else Promise;
}
fn isObserver(value: JsVal): bool {
  return value && isFunction(value.next) && isFunction(value.error) && isFunction(value.complete);
}
fn isSubscriber(value: JsVal): bool {
  return value && value == Subscriber || isObserver(value) && isSubscription(value);
}

// node_modules/rxjs/dist/esm5/internal/util/lift.js
fn hasLift(source: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return isFunction(if (source == null || source == void 0) void 0 else source.lift);
}
fn operate(init: bool): JsVal {
  return (source) => {
    if (hasLift(source)) {
      return source.lift((liftedSource) => {
        { // TODO(cap-migrate): replace try/catch with CP ?T / ?
          return init(liftedSource, this);
        } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
          _.error(err);
        }
      });
    }
    return; // TODO(cap-migrate): throw -> error return (throw new TypeError("Unable to lift unknown Observable type");)
  };
}

// node_modules/rxjs/dist/esm5/internal/operators/OperatorSubscriber.js
fn createOperatorSubscriber(destination: JsVal, onNext: bool, onComplete: bool, onError: bool, onFinalize: bool): JsVal {
  return OperatorSubscriber.init(destination, onNext, onComplete, onError, onFinalize);
}
// TODO(cap-migrate): refine TS statement
// [ts] let OperatorSubscriber = ((_super) => {
// [ts] __extends(OperatorSubscriber2, _super);
// [ts] class OperatorSubscriber2 {
// [ts] constructor: (destination, onNext, onComplete, onError, onFinalize, shouldUnsubscribe) => {
// [ts] let _this = _super.call(this, destination) || this;
// [ts] __.onFinalize = onFinalize;
// [ts] __.shouldUnsubscribe = shouldUnsubscribe;
// [ts] __._next = onNext ? (value) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] onNext(value);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] destination.error(err);
// [ts] }
// [ts] } : _super.prototype._next;
// [ts] __._error = onError ? (err) => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] onError(err);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err2) {)
// [ts] destination.error(err2);
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] _.unsubscribe();
// [ts] }
// [ts] } : _super.prototype._error;
// [ts] __._complete = onComplete ? () => {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] onComplete();
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] destination.error(err);
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] _.unsubscribe();
// [ts] }
// [ts] } : _super.prototype._complete;
// [ts] return _this;
// [ts] }
// [ts] unsubscribe: () => {
// [ts] let _a;
// [ts] if (!_.shouldUnsubscribe || _.shouldUnsubscribe()) {
// [ts] let closed_1 = _.closed;
// [ts] _super.prototype.unsubscribe.call(this);
// [ts] !closed_1 && (if ((_a = _.onFinalize) == null || _a == void 0) void 0 else _a.call(this));
// [ts] }
// [ts] }
// [ts] }
// [ts] return OperatorSubscriber2;
// [ts] })(Subscriber);

// node_modules/rxjs/dist/esm5/internal/util/ObjectUnsubscribedError.js
let ObjectUnsubscribedError = createErrorClass((_super) => {
  return () => {
    _super(this);
    _.name = "ObjectUnsubscribedError";
    _.message = "object unsubscribed";
  };
});

// node_modules/rxjs/dist/esm5/internal/Subject.js
// TODO(cap-migrate): refine TS statement
// [ts] let Subject = ((_super) => {
// [ts] __extends(Subject2, _super);
// [ts] class Subject2 {
// [ts] constructor: () => {
// [ts] let _this = _super.call(this) || this;
// [ts] __.closed = false;
// [ts] __.currentObservers = null;
// [ts] __.observers = [];
// [ts] __.isStopped = false;
// [ts] __.hasError = false;
// [ts] __.thrownError = null;
// [ts] return _this;
// [ts] }
// [ts] lift: (operator) => {
// [ts] let subject = AnonymousSubject.init(this, this);
// [ts] subject.operator = operator;
// [ts] return subject;
// [ts] }
// [ts] _throwIfClosed: () => {
// [ts] if (_.closed) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new ObjectUnsubscribedError();)
// [ts] }
// [ts] }
// [ts] next: (value) => {
// [ts] let _this = this;
// [ts] errorContext(() => {
// [ts] let e_1, _a;
// [ts] __._throwIfClosed();
// [ts] if (!__.isStopped) {
// [ts] if (!__.currentObservers) {
// [ts] __.currentObservers = Array.from(__.observers);
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] let _b = __values(__.currentObservers), _c = _b.next();
// [ts] while (!_c.done) { // [cap-migrate] for-step: _c = _b.next()
// [ts] let observer = _c.value;
// [ts] observer.next(value);
// [ts] }
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e_1_1) {)
// [ts] e_1 = { error: e_1_1 };
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (_c && !_c.done && (_a = _b.return)) { _a.call(_b); }
// [ts] } { // TODO(cap-migrate): replace finally with CP defer
// [ts] if (e_1) { throw e_1.error; }
// [ts] }
// [ts] }
// [ts] }
// [ts] });
// [ts] }
// [ts] error: (err) => {
// [ts] let _this = this;
// [ts] errorContext(() => {
// [ts] __._throwIfClosed();
// [ts] if (!__.isStopped) {
// [ts] __.hasError = __.isStopped = true;
// [ts] __.thrownError = err;
// [ts] let observers = __.observers;
// [ts] while (observers.length) {
// [ts] observers.shift().error(err);
// [ts] }
// [ts] }
// [ts] });
// [ts] }
// [ts] complete: () => {
// [ts] let _this = this;
// [ts] errorContext(() => {
// [ts] __._throwIfClosed();
// [ts] if (!__.isStopped) {
// [ts] __.isStopped = true;
// [ts] let observers = __.observers;
// [ts] while (observers.length) {
// [ts] observers.shift().complete();
// [ts] }
// [ts] }
// [ts] });
// [ts] }
// [ts] unsubscribe: () => {
// [ts] _.isStopped = _.closed = true;
// [ts] _.observers = _.currentObservers = null;
// [ts] }
// [ts] _trySubscribe: (subscriber) => {
// [ts] _._throwIfClosed();
// [ts] return _super.prototype._trySubscribe.call(this, subscriber);
// [ts] }
// [ts] _subscribe: (subscriber) => {
// [ts] _._throwIfClosed();
// [ts] _._checkFinalizedStatuses(subscriber);
// [ts] return _._innerSubscribe(subscriber);
// [ts] }
// [ts] _innerSubscribe: (subscriber) => {
// [ts] let _this = this;
// [ts] let _a = this, hasError = _a.hasError, isStopped = _a.isStopped, observers = _a.observers;
// [ts] if (hasError || isStopped) {
// [ts] return EMPTY_SUBSCRIPTION;
// [ts] }
// [ts] _.currentObservers = null;
// [ts] observers.push(subscriber);
// [ts] return Subscription.init(() => {
// [ts] __.currentObservers = null;
// [ts] arrRemove(observers, subscriber);
// [ts] });
// [ts] }
// [ts] _checkFinalizedStatuses: (subscriber) => {
// [ts] let _a = this, hasError = _a.hasError, thrownError = _a.thrownError, isStopped = _a.isStopped;
// [ts] if (hasError) {
// [ts] subscriber.error(thrownError);
// [ts] } else if (isStopped) {
// [ts] subscriber.complete();
// [ts] }
// [ts] }
// [ts] asObservable: () => {
// [ts] let observable2 = Observable.init();
// [ts] observable2.source = this;
// [ts] return observable2;
// [ts] }
// [ts] }
// TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: Object.defineProperty(Subject2.prototype, "observed", {
// [ts-skip] get: function() {
// [ts-skip] var _a;
// [ts-skip] return ((_a = this.observers) === null || _a === void 0 ? void 0 : _a.length) > 0;
// [ts-skip] },
// [ts-skip] enumerable: false,
// [ts-skip] configurable: true
// [ts-skip] });
// [ts] Subject2.create = (destination, source) => {
// [ts] return AnonymousSubject.init(destination, source);
// [ts] };
// [ts] return Subject2;
// [ts] })(Observable);
// TODO(cap-migrate): refine TS statement
// [ts] let AnonymousSubject = ((_super) => {
// [ts] __extends(AnonymousSubject2, _super);
// [ts] class AnonymousSubject2 {
// [ts] constructor: (destination, source) => {
// [ts] let _this = _super.call(this) || this;
// [ts] __.destination = destination;
// [ts] __.source = source;
// [ts] return _this;
// [ts] }
// [ts] next: (value) => {
// [ts] let _a, _b;
// [ts] if ((_b = if ((_a = _.destination) == null || _a == void 0) void 0 else _a.next) == null || _b == void 0) void 0 else _b.call(_a, value);
// [ts] }
// [ts] error: (err) => {
// [ts] let _a, _b;
// [ts] if ((_b = if ((_a = _.destination) == null || _a == void 0) void 0 else _a.error) == null || _b == void 0) void 0 else _b.call(_a, err);
// [ts] }
// [ts] complete: () => {
// [ts] let _a, _b;
// [ts] if ((_b = if ((_a = _.destination) == null || _a == void 0) void 0 else _a.complete) == null || _b == void 0) void 0 else _b.call(_a);
// [ts] }
// [ts] _subscribe: (subscriber) => {
// [ts] let _a, _b;
// [ts] return if ((_b = if ((_a = _.source) == null || _a == void 0) void 0 else _a.subscribe(subscriber)) != null && _b != void 0) _b else EMPTY_SUBSCRIPTION;
// [ts] }
// [ts] }
// [ts] return AnonymousSubject2;
// [ts] })(Subject);

// node_modules/rxjs/dist/esm5/internal/scheduler/dateTimestampProvider.js
let dateTimestampProvider = {
  now: () => {
    return (dateTimestampProvider.delegate || Date).now();
  },
  delegate: void 0
};

// node_modules/rxjs/dist/esm5/internal/ReplaySubject.js
// TODO(cap-migrate): refine TS statement
// [ts] let ReplaySubject = ((_super) => {
// [ts] __extends(ReplaySubject2, _super);
// [ts] class ReplaySubject2 {
// [ts] constructor: (_bufferSize, _windowTime, _timestampProvider) => {
// [ts] if (_bufferSize == void 0) {
// [ts] _bufferSize = Infinity;
// [ts] }
// [ts] if (_windowTime == void 0) {
// [ts] _windowTime = Infinity;
// [ts] }
// [ts] if (_timestampProvider == void 0) {
// [ts] _timestampProvider = dateTimestampProvider;
// [ts] }
// [ts] let _this = _super.call(this) || this;
// [ts] __._bufferSize = _bufferSize;
// [ts] __._windowTime = _windowTime;
// [ts] __._timestampProvider = _timestampProvider;
// [ts] __._buffer = [];
// [ts] __._infiniteTimeWindow = true;
// [ts] __._infiniteTimeWindow = _windowTime == Infinity;
// [ts] __._bufferSize = Math.max(1, _bufferSize);
// [ts] __._windowTime = Math.max(1, _windowTime);
// [ts] return _this;
// [ts] }
// [ts] next: (value) => {
// [ts] let _a = this, isStopped = _a.isStopped, _buffer = _a._buffer, _infiniteTimeWindow = _a._infiniteTimeWindow, _timestampProvider = _a._timestampProvider, _windowTime = _a._windowTime;
// [ts] if (!isStopped) {
// [ts] _buffer.push(value);
// [ts] !_infiniteTimeWindow && _buffer.push(_timestampProvider.now() + _windowTime);
// [ts] }
// [ts] _._trimBuffer();
// [ts] _super.prototype.next.call(this, value);
// [ts] }
// [ts] _subscribe: (subscriber) => {
// [ts] _._throwIfClosed();
// [ts] _._trimBuffer();
// [ts] let subscription = _._innerSubscribe(subscriber);
// [ts] let _a = this, _infiniteTimeWindow = _a._infiniteTimeWindow, _buffer = _a._buffer;
// [ts] let copy = _buffer.slice();
// [ts] let i = 0;
// [ts] while (i < copy.length && !subscriber.closed) { // [cap-migrate] for-step: i += if (_infiniteTimeWindow) 1 else 2
// [ts] subscriber.next(copy[i]);
// [ts] }
// [ts] _._checkFinalizedStatuses(subscriber);
// [ts] return subscription;
// [ts] }
// [ts] _trimBuffer: () => {
// [ts] let _a = this, _bufferSize = _a._bufferSize, _timestampProvider = _a._timestampProvider, _buffer = _a._buffer, _infiniteTimeWindow = _a._infiniteTimeWindow;
// [ts] let adjustedBufferSize = (if (_infiniteTimeWindow) 1 else 2) * _bufferSize;
// [ts] _bufferSize < Infinity && adjustedBufferSize < _buffer.length && _buffer.splice(0, _buffer.length - adjustedBufferSize);
// [ts] if (!_infiniteTimeWindow) {
// [ts] let now = _timestampProvider.now();
// [ts] let last2 = 0;
// [ts] let i = 1;
// [ts] while (i < _buffer.length && _buffer[i] <= now) { // [cap-migrate] for-step: i += 2
// [ts] last2 = i;
// [ts] }
// [ts] last2 && _buffer.splice(0, last2 + 1);
// [ts] }
// [ts] }
// [ts] }
// [ts] return ReplaySubject2;
// [ts] })(Subject);

// node_modules/rxjs/dist/esm5/internal/scheduler/Action.js
// TODO(cap-migrate): refine TS statement
// [ts] let Action = ((_super) => {
// [ts] __extends(Action2, _super);
// [ts] class Action2 {
// [ts] constructor: (scheduler, work) => {
// [ts] return _super.call(this) || this;
// [ts] }
// [ts] schedule: (state, delay2) => {
// [ts] return this;
// [ts] }
// [ts] }
// [ts] return Action2;
// [ts] })(Subscription);

// node_modules/rxjs/dist/esm5/internal/scheduler/intervalProvider.js
let intervalProvider = {
  setInterval: (handler, timeout) => {
    let args = [];
    let _i = 2;
    while (_i < arguments.length) { // [cap-migrate] for-step: _i++
      args[_i - 2] = arguments[_i];
    }
    return setInterval.apply(void 0, __spreadArray([handler, timeout], __read(args)));
  },
  clearInterval: (handle) => {
    return (clearInterval)(handle);
  },
  delegate: void 0
};

// node_modules/rxjs/dist/esm5/internal/scheduler/AsyncAction.js
// TODO(cap-migrate): refine TS statement
// [ts] let AsyncAction = ((_super) => {
// [ts] __extends(AsyncAction2, _super);
// [ts] class AsyncAction2 {
// [ts] constructor: (scheduler, work) => {
// [ts] let _this = _super.call(this, scheduler, work) || this;
// [ts] __.scheduler = scheduler;
// [ts] __.work = work;
// [ts] __.pending = false;
// [ts] return _this;
// [ts] }
// [ts] schedule: (state, delay2) => {
// [ts] let _a;
// [ts] if (delay2 == void 0) {
// [ts] delay2 = 0;
// [ts] }
// [ts] if (_.closed) {
// [ts] return this;
// [ts] }
// [ts] _.state = state;
// [ts] let id = _.id;
// [ts] let scheduler = _.scheduler;
// [ts] if (id != null) {
// [ts] _.id = _.recycleAsyncId(scheduler, id, delay2);
// [ts] }
// [ts] _.pending = true;
// [ts] _.delay = delay2;
// [ts] _.id = if ((_a = _.id) != null && _a != void 0) _a else _.requestAsyncId(scheduler, _.id, delay2);
// [ts] return this;
// [ts] }
// [ts] requestAsyncId: (scheduler, _id, delay2) => {
// [ts] if (delay2 == void 0) {
// [ts] delay2 = 0;
// [ts] }
// [ts] return intervalProvider.setInterval(scheduler.flush.bind(scheduler, this), delay2);
// [ts] }
// [ts] recycleAsyncId: (_scheduler, id, delay2) => {
// [ts] if (delay2 == void 0) {
// [ts] delay2 = 0;
// [ts] }
// [ts] if (delay2 != null && _.delay == delay2 && _.pending == false) {
// [ts] return id;
// [ts] }
// [ts] if (id != null) {
// [ts] intervalProvider.clearInterval(id);
// [ts] }
// [ts] return void 0;
// [ts] }
// [ts] execute: (state, delay2) => {
// [ts] if (_.closed) {
// [ts] return Error.init("executing a cancelled action");
// [ts] }
// [ts] _.pending = false;
// [ts] let error = _._execute(state, delay2);
// [ts] if (error) {
// [ts] return error;
// [ts] } else if (_.pending == false && _.id != null) {
// [ts] _.id = _.recycleAsyncId(_.scheduler, _.id, null);
// [ts] }
// [ts] }
// [ts] _execute: (state, _delay) => {
// [ts] let errored = false;
// [ts] let errorValue;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] _.work(state);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
// [ts] errored = true;
// [ts] errorValue = if (e) e else Error.init("Scheduled action threw falsy error");
// [ts] }
// [ts] if (errored) {
// [ts] _.unsubscribe();
// [ts] return errorValue;
// [ts] }
// [ts] }
// [ts] unsubscribe: () => {
// [ts] if (!_.closed) {
// [ts] let _a = this, id = _a.id, scheduler = _a.scheduler;
// [ts] let actions = scheduler.actions;
// [ts] _.work = _.state = _.scheduler = null;
// [ts] _.pending = false;
// [ts] arrRemove(actions, this);
// [ts] if (id != null) {
// [ts] _.id = _.recycleAsyncId(scheduler, id, null);
// [ts] }
// [ts] _.delay = null;
// [ts] _super.prototype.unsubscribe.call(this);
// [ts] }
// [ts] }
// [ts] }
// [ts] return AsyncAction2;
// [ts] })(Action);

// node_modules/rxjs/dist/esm5/internal/Scheduler.js
// TODO(cap-migrate): refine TS statement
// [ts] let Scheduler = (() => {
// [ts] class Scheduler2 {
// [ts] constructor: (schedulerActionCtor, now) => {
// [ts] if (now == void 0) {
// [ts] now = Scheduler2.now;
// [ts] }
// [ts] _.schedulerActionCtor = schedulerActionCtor;
// [ts] _.now = now;
// [ts] }
// [ts] schedule: (work, delay2, state) => {
// [ts] if (delay2 == void 0) {
// [ts] delay2 = 0;
// [ts] }
// [ts] return _.schedulerActionCtor.init(this, work).schedule(state, delay2);
// [ts] }
// [ts] }
// [ts] Scheduler2.now = dateTimestampProvider.now;
// [ts] return Scheduler2;
// [ts] })();

// node_modules/rxjs/dist/esm5/internal/scheduler/AsyncScheduler.js
// TODO(cap-migrate): refine TS statement
// [ts] let AsyncScheduler = ((_super) => {
// [ts] __extends(AsyncScheduler2, _super);
// [ts] class AsyncScheduler2 {
// [ts] constructor: (SchedulerAction, now) => {
// [ts] if (now == void 0) {
// [ts] now = Scheduler.now;
// [ts] }
// [ts] let _this = _super.call(this, SchedulerAction, now) || this;
// [ts] __.actions = [];
// [ts] __._active = false;
// [ts] return _this;
// [ts] }
// [ts] flush: (action) => {
// [ts] let actions = _.actions;
// [ts] if (_._active) {
// [ts] actions.push(action);
// [ts] return;
// [ts] }
// [ts] let error;
// [ts] _._active = true;
// [ts] do {
// [ts] if (error = action.execute(action.state, action.delay)) {
// [ts] break;
// [ts] }
// [ts] } while (action = actions.shift());
// [ts] _._active = false;
// [ts] if (error) {
// [ts] while (action = actions.shift()) {
// [ts] action.unsubscribe();
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw error;)
// [ts] }
// [ts] }
// [ts] }
// [ts] return AsyncScheduler2;
// [ts] })(Scheduler);

// node_modules/rxjs/dist/esm5/internal/scheduler/async.js
let asyncScheduler = AsyncScheduler.init(AsyncAction);
let async = asyncScheduler;

// node_modules/rxjs/dist/esm5/internal/observable/empty.js
let EMPTY = Observable.init((subscriber) => {
  return subscriber.complete();
});

// node_modules/rxjs/dist/esm5/internal/util/isScheduler.js
fn isScheduler(value: JsVal): bool {
  return value && isFunction(value.schedule);
}

// node_modules/rxjs/dist/esm5/internal/util/args.js
fn last(arr: JsVal): f64 {
  return arr[arr.length - 1];
}
fn popScheduler(args: []JsVal): JsVal {
  return if (isScheduler(last(args))) args.pop() else void 0;
}
fn popNumber(args: []JsVal, defaultValue: f64): bool {
  return if (@typeName(last)(args) == "number") args.pop() else defaultValue;
}

// node_modules/rxjs/dist/esm5/internal/util/isArrayLike.js
let isArrayLike = ((x) => {
  return x && @typeName(x.length) == "number" && @typeName(x) != "function";
});

// node_modules/rxjs/dist/esm5/internal/util/isPromise.js
fn isPromise(value: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return isFunction(if (value == null || value == void 0) void 0 else value.then);
}

// node_modules/rxjs/dist/esm5/internal/util/isInteropObservable.js
fn isInteropObservable(input: JsVal): JsVal {
  return isFunction(input[observable]);
}

// node_modules/rxjs/dist/esm5/internal/util/isAsyncIterable.js
fn isAsyncIterable(obj: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return "__symbol_asyncIterator" && isFunction(if (obj == null || obj == void 0) void 0 else obj["__symbol_asyncIterator"]);
}

// node_modules/rxjs/dist/esm5/internal/util/throwUnobservableError.js
fn createInvalidObservableTypeError(input: JsVal): bool {
  return TypeError.init("You provided " + (if (input != null && @typeName(input) == "object") "an invalid object" else "'" + input + "'") + " where a stream was expected. You can provide an Observable, Promise, ReadableStream, Array, AsyncIterable, or Iterable.");
}

// node_modules/rxjs/dist/esm5/internal/symbol/iterator.js
fn getSymbolIterator(): JsVal {
  if (@typeName(Symbol) != "function" || !"__symbol_iterator") {
    return "@@iterator";
  }
  return "__symbol_iterator";
}
let iterator = getSymbolIterator();

// node_modules/rxjs/dist/esm5/internal/util/isIterable.js
fn isIterable(input: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return isFunction(if (input == null || input == void 0) void 0 else input[iterator]);
}

// node_modules/rxjs/dist/esm5/internal/util/isReadableStreamLike.js
fn readableStreamLikeToAsyncGenerator(readableStream: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return __asyncGenerator(this, arguments, () => {
    // [ts] let reader, _a, value, done;
    // [ts] return __generator(this, (_b) => {
    // [ts] switch (_b.label) {
    // [ts] 0 => {
    // [ts] reader = readableStream.getReader();
    // [ts] _b.label = 1;
    // [ts] },
    // [ts] 1 => {
    // [ts] _b.trys.push([1, , 9, 10]);
    // [ts] _b.label = 2;
    // [ts] },
    // [ts] 2 => {
    // [ts] return [4, __await(reader.read())];
    // [ts] },
    // [ts] 3 => {
    // [ts] _a = _b.sent(), value = _a.value, done = _a.done;
    // [ts] if (!done) { return [3, 5]; }
    // [ts] return [4, __await(void 0)];
    // [ts] },
    // [ts] 4 => {
    // [ts] return [2, _b.sent()];
    // [ts] },
    // [ts] 5 => {
    // [ts] return [4, __await(value)];
    // [ts] },
    // [ts] 6 => {
    // [ts] return [4, _b.sent()];
    // [ts] },
    // [ts] 7 => {
    // [ts] _b.sent();
    // [ts] return [3, 2];
    // [ts] },
    // [ts] 8 => {
    // [ts] return [3, 10];
    // [ts] },
    // [ts] 9 => {
    // [ts] reader.releaseLock();
    // [ts] return [7];
    // [ts] },
    // [ts] 10 => {
    // [ts] return [2];
    // [ts] }
    // [ts] }
    // [ts] });
    // [ts] });
}
fn isReadableStreamLike(obj: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return isFunction(if (obj == null || obj == void 0) void 0 else obj.getReader);
}

// node_modules/rxjs/dist/esm5/internal/observable/innerFrom.js
fn innerFrom(input: bool): JsVal {
  if (input == Observable) {
    return input;
  }
  if (input != null) {
    if (isInteropObservable(input)) {
      return fromInteropObservable(input);
    }
    if (isArrayLike(input)) {
      return fromArrayLike(input);
    }
    if (isPromise(input)) {
      return fromPromise(input);
    }
    if (isAsyncIterable(input)) {
      return fromAsyncIterable(input);
    }
    if (isIterable(input)) {
      return fromIterable(input);
    }
    if (isReadableStreamLike(input)) {
      return fromReadableStreamLike(input);
    }
  }
  return; // TODO(cap-migrate): throw -> error return (throw createInvalidObservableTypeError(input);)
}
fn fromInteropObservable(obj: JsVal): JsVal {
  return Observable.init((subscriber) => {
    let obs = obj[observable]();
    if (isFunction(obs.subscribe)) {
      return obs.subscribe(subscriber);
    }
    return; // TODO(cap-migrate): throw -> error return (throw new TypeError("Provided object does not correctly implement Symbol.observable");)
  });
}
fn fromArrayLike(array: JsVal): JsVal {
  return Observable.init((subscriber) => {
    let i = 0;
    while (i < array.length && !subscriber.closed) { // [cap-migrate] for-step: i++
      subscriber.next(array[i]);
    }
    subscriber.complete();
  });
}
fn fromPromise(promise: JsVal): JsVal {
  return Observable.init((subscriber) => {
    promise.then((value) => {
      if (!subscriber.closed) {
        subscriber.next(value);
        subscriber.complete();
      }
    }, (err) => {
      return subscriber.error(err);
    }).then(null, reportUnhandledError);
  });
}
fn fromIterable(iterable: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // [ts] let e_1, _a;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] let iterable_1 = __values(iterable), iterable_1_1 = iterable_1.next();
    // [ts] while (!iterable_1_1.done) { // [cap-migrate] for-step: iterable_1_1 = iterable_1.next()
    // [ts] let value = iterable_1_1.value;
    // [ts] subscriber.next(value);
    // [ts] if (subscriber.closed) {
    // [ts] return;
    // [ts] }
    // [ts] }
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e_1_1) {)
    // [ts] e_1 = { error: e_1_1 };
    // [ts] } { // TODO(cap-migrate): replace finally with CP defer
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] if (iterable_1_1 && !iterable_1_1.done && (_a = iterable_1.return)) { _a.call(iterable_1); }
    // [ts] } { // TODO(cap-migrate): replace finally with CP defer
    // [ts] if (e_1) { throw e_1.error; }
    // [ts] }
    // [ts] }
    // [ts] subscriber.complete();
    // [ts] });
}
fn fromAsyncIterable(asyncIterable: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // [ts] process: (asyncIterable, subscriber) => {
    // [ts] return subscriber.error(err);
    // [ts] });
    // [ts] });
}
fn fromReadableStreamLike(readableStream: JsVal): JsVal {
  return fromAsyncIterable(readableStreamLikeToAsyncGenerator(readableStream));
}
fn process(asyncIterable: JsVal, subscriber: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let asyncIterable_1, asyncIterable_1_1;
    // [ts] let e_2, _a;
    // [ts] return __awaiter(this, void 0, void 0, () => {
    // [ts] let value, e_2_1;
    // [ts] return __generator(this, (_b) => {
    // [ts] switch (_b.label) {
    // [ts] 0 => {
    // [ts] _b.trys.push([0, 5, 6, 11]);
    // [ts] asyncIterable_1 = __asyncValues(asyncIterable);
    // [ts] _b.label = 1;
    // [ts] },
    // [ts] 1 => {
    // [ts] return [4, asyncIterable_1.next()];
    // [ts] },
    // [ts] 2 => {
    // [ts] if (!(asyncIterable_1_1 = _b.sent(), !asyncIterable_1_1.done)) { return [3, 4]; }
    // [ts] value = asyncIterable_1_1.value;
    // [ts] subscriber.next(value);
    // [ts] if (subscriber.closed) {
    // [ts] return [2];
    // [ts] }
    // [ts] _b.label = 3;
    // [ts] },
    // [ts] 3 => {
    // [ts] return [3, 1];
    // [ts] },
    // [ts] 4 => {
    // [ts] return [3, 11];
    // [ts] },
    // [ts] 5 => {
    // [ts] e_2_1 = _b.sent();
    // [ts] e_2 = { error: e_2_1 };
    // [ts] return [3, 11];
    // [ts] },
    // [ts] 6 => {
    // [ts] _b.trys.push([6, , 9, 10]);
    // [ts] if (!(asyncIterable_1_1 && !asyncIterable_1_1.done && (_a = asyncIterable_1.return))) { return [3, 8]; }
    // [ts] return [4, _a.call(asyncIterable_1)];
    // [ts] },
    // [ts] 7 => {
    // [ts] _b.sent();
    // [ts] _b.label = 8;
    // [ts] },
    // [ts] 8 => {
    // [ts] return [3, 10];
    // [ts] },
    // [ts] 9 => {
    // [ts] if (e_2) { throw e_2.error; }
    // [ts] return [7];
    // [ts] },
    // [ts] 10 => {
    // [ts] return [7];
    // [ts] },
    // [ts] 11 => {
    // [ts] subscriber.complete();
    // [ts] return [2];
    // [ts] }
    // [ts] }
    // [ts] });
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/util/executeSchedule.js
fn executeSchedule(parentSubscription: JsVal, scheduler: JsVal, work: JsVal, delay2: f64, repeat: bool): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (delay2 == void 0) {
    // [ts] delay2 = 0;
    // [ts] }
    // [ts] if (repeat == void 0) {
    // [ts] repeat = false;
    // [ts] }
    // [ts] let scheduleSubscription = scheduler.schedule(() => {
    // [ts] work();
    // [ts] if (repeat) {
    // [ts] parentSubscription.add(_.schedule(null, delay2));
    // [ts] } else {
    // [ts] _.unsubscribe();
    // [ts] }
    // [ts] }, delay2);
    // [ts] parentSubscription.add(scheduleSubscription);
    // [ts] if (!repeat) {
    // [ts] return scheduleSubscription;
    // [ts] }
}

// node_modules/rxjs/dist/esm5/internal/operators/observeOn.js
fn observeOn(scheduler: JsVal, delay2: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (delay2 == void 0) {
    // [ts] delay2 = 0;
    // [ts] }
    // [ts] return operate((source, subscriber) => {
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] return executeSchedule(subscriber, scheduler, () => {
    // [ts] return subscriber.next(value);
    // [ts] }, delay2);
    // [ts] }, () => {
    // [ts] return executeSchedule(subscriber, scheduler, () => {
    // [ts] return subscriber.complete();
    // [ts] }, delay2);
    // [ts] }, (err) => {
    // [ts] return executeSchedule(subscriber, scheduler, () => {
    // [ts] return subscriber.error(err);
    // [ts] }, delay2);
    // [ts] }));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/subscribeOn.js
fn subscribeOn(scheduler: JsVal, delay2: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (delay2 == void 0) {
    // [ts] delay2 = 0;
    // [ts] }
    // [ts] return operate((source, subscriber) => {
    // [ts] subscriber.add(scheduler.schedule(() => {
    // [ts] return source.subscribe(subscriber);
    // [ts] }, delay2));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduleObservable.js
fn scheduleObservable(input: JsVal, scheduler: JsVal): JsVal {
  return innerFrom(input).pipe(subscribeOn(scheduler), observeOn(scheduler));
}

// node_modules/rxjs/dist/esm5/internal/scheduled/schedulePromise.js
fn schedulePromise(input: JsVal, scheduler: JsVal): JsVal {
  return innerFrom(input).pipe(subscribeOn(scheduler), observeOn(scheduler));
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduleArray.js
fn scheduleArray(input: JsVal, scheduler: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // [ts] let i = 0;
    // [ts] return scheduler.schedule(() => {
    // [ts] if (i == input.length) {
    // [ts] subscriber.complete();
    // [ts] } else {
    // [ts] subscriber.next(input[i++]);
    // [ts] if (!subscriber.closed) {
    // [ts] _.schedule();
    // [ts] }
    // [ts] }
    // [ts] });
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduleIterable.js
fn scheduleIterable(input: JsVal, scheduler: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return Observable.init((subscriber) => {
    // [ts] let iterator2;
    // [ts] executeSchedule(subscriber, scheduler, () => {
    // [ts] iterator2 = input[iterator]();
    // [ts] executeSchedule(subscriber, scheduler, () => {
    // [ts] let _a;
    // [ts] let value;
    // [ts] let done;
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] _a = iterator2.next(), value = _a.value, done = _a.done;
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
    // [ts] subscriber.error(err);
    // [ts] return;
    // [ts] }
    // [ts] if (done) {
    // [ts] subscriber.complete();
    // [ts] } else {
    // [ts] subscriber.next(value);
    // [ts] }
    // [ts] }, 0, true);
    // [ts] });
    // [ts] return () => {
    // [ts] return isFunction(if (iterator2 == null || iterator2 == void 0) void 0 else iterator2.return) && iterator2.return();
    // [ts] };
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduleAsyncIterable.js
fn scheduleAsyncIterable(input: JsVal, scheduler: JsVal): JsVal {
  if (!input) {
    return; // TODO(cap-migrate): throw -> error return (throw new Error("Iterable cannot be null");)
  }
  return Observable.init((subscriber) => {
    executeSchedule(subscriber, scheduler, () => {
      let iterator2 = input["__symbol_asyncIterator"]();
      executeSchedule(subscriber, scheduler, () => {
        iterator2.next().then((result) => {
          if (result.done) {
            subscriber.complete();
          } else {
            subscriber.next(result.value);
          }
        });
      }, 0, true);
    });
  });
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduleReadableStreamLike.js
fn scheduleReadableStreamLike(input: JsVal, scheduler: JsVal): JsVal {
  return scheduleAsyncIterable(readableStreamLikeToAsyncGenerator(input), scheduler);
}

// node_modules/rxjs/dist/esm5/internal/scheduled/scheduled.js
fn scheduled(input: JsVal, scheduler: JsVal): JsVal {
  if (input != null) {
    if (isInteropObservable(input)) {
      return scheduleObservable(input, scheduler);
    }
    if (isArrayLike(input)) {
      return scheduleArray(input, scheduler);
    }
    if (isPromise(input)) {
      return schedulePromise(input, scheduler);
    }
    if (isAsyncIterable(input)) {
      return scheduleAsyncIterable(input, scheduler);
    }
    if (isIterable(input)) {
      return scheduleIterable(input, scheduler);
    }
    if (isReadableStreamLike(input)) {
      return scheduleReadableStreamLike(input, scheduler);
    }
  }
  return; // TODO(cap-migrate): throw -> error return (throw createInvalidObservableTypeError(input);)
}

// node_modules/rxjs/dist/esm5/internal/observable/from.js
fn from(input: bool, scheduler: JsVal): JsVal {
  return if (scheduler) scheduled(input, scheduler) else innerFrom(input);
}

// node_modules/rxjs/dist/esm5/internal/observable/of.js
fn of(): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let args = [];
    // [ts] let _i = 0;
    // [ts] while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    // [ts] args[_i] = arguments[_i];
    // [ts] }
    // [ts] let scheduler = popScheduler(args);
    // [ts] return from(args, scheduler);
}

// node_modules/rxjs/dist/esm5/internal/util/EmptyError.js
let EmptyError = createErrorClass((_super) => {
  return () => {
    _super(this);
    _.name = "EmptyError";
    _.message = "no elements in sequence";
  };
});

// node_modules/rxjs/dist/esm5/internal/firstValueFrom.js
fn firstValueFrom(source: JsVal, config2: JsVal): JsVal {
  return Promise.init((resolve, reject) => {
    let subscriber = SafeSubscriber.init({
      next: (value) => {
        resolve(value);
        subscriber.unsubscribe();
      },
      error: reject,
      complete: () => {
        {
          reject(EmptyError.init());
        }
      }
    });
    source.subscribe(subscriber);
  });
}

// node_modules/rxjs/dist/esm5/internal/util/isDate.js
fn isValidDate(value: JsVal): bool {
  return value == Date && !isNaN(value);
}

// node_modules/rxjs/dist/esm5/internal/operators/map.js
fn map(project: bool, thisArg: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return operate((source, subscriber) => {
    // [ts] let index = 0;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] subscriber.next(project.call(thisArg, value, index++));
    // [ts] }));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/util/mapOneOrManyArgs.js
let isArray = Array.isArray;
fn callOrApply(fn: JsVal, args: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return if (isArray(args)) fn.apply(void 0, __spreadArray([], __read(args))) else fn(args);
}
fn mapOneOrManyArgs(fn: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return map((args) => {
    // [ts] return callOrApply(fn, args);
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/mergeInternals.js
fn mergeInternals(source: JsVal, subscriber: JsVal, project: JsVal, concurrent: JsVal, onBeforeNext: JsVal, expand: bool, innerSubScheduler: JsVal, additionalFinalizer: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let buffer = [];
    // [ts] let active = 0;
    // [ts] let index = 0;
    // [ts] let isComplete = false;
    // [ts] let checkComplete = () => {
    // [ts] if (isComplete && !buffer.length && !active) {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] };
    // [ts] let outerNext = (value) => {
    // [ts] return if (active < concurrent) doInnerSub(value) else buffer.push(value);
    // [ts] };
    // [ts] let doInnerSub = (value) => {
    // [ts] expand && subscriber.next(value);
    // [ts] active++;
    // [ts] let innerComplete = false;
    // [ts] innerFrom: (project(value, index++)) => {
    // [ts] if (onBeforeNext == null || onBeforeNext == void 0) void 0 else onBeforeNext(innerValue);
    // [ts] if (expand) {
    // [ts] outerNext(innerValue);
    // [ts] } else {
    // [ts] subscriber.next(innerValue);
    // [ts] }
    // [ts] }, () => {
    // [ts] innerComplete = true;
    // [ts] }, void 0, () => {
    // [ts] if (innerComplete) {
    // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
    // [ts] active--;
    // [ts] let _loop_1 = () => {
    // [ts] let bufferedValue = buffer.shift();
    // [ts] if (innerSubScheduler) ; else {
    // [ts] doInnerSub(bufferedValue);
    // [ts] }
    // [ts] };
    // [ts] while (buffer.length && active < concurrent) {
    // [ts] _loop_1();
    // [ts] }
    // [ts] checkComplete();
    // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
    // [ts] subscriber.error(err);
    // [ts] }
    // [ts] }
    // [ts] }));
    // [ts] };
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, outerNext, () => {
    // [ts] isComplete = true;
    // [ts] checkComplete();
    // [ts] }));
    // [ts] return () => {
    // [ts] if (additionalFinalizer == null || additionalFinalizer == void 0) void 0 else additionalFinalizer();
    // [ts] };
}

// node_modules/rxjs/dist/esm5/internal/operators/mergeMap.js
fn mergeMap(project: bool, resultSelector: f64, concurrent: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (concurrent == void 0) {
    // [ts] concurrent = Infinity;
    // [ts] }
    // [ts] if (isFunction(resultSelector)) {
    // [ts] return mergeMap((a, i) => {
    // [ts] return map((b, ii) => {
    // [ts] return resultSelector(a, b, i, ii);
    // [ts] })(innerFrom(project(a, i)));
    // [ts] }, concurrent);
    // [ts] } else if (@typeName(resultSelector) == "number") {
    // [ts] concurrent = resultSelector;
    // [ts] }
    // [ts] return operate((source, subscriber) => {
    // [ts] return mergeInternals(source, subscriber, project, concurrent);
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/mergeAll.js
fn mergeAll(concurrent: f64): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (concurrent == void 0) {
    // [ts] concurrent = Infinity;
    // [ts] }
    // [ts] return mergeMap(identity, concurrent);
}

// node_modules/rxjs/dist/esm5/internal/operators/concatAll.js
fn concatAll(): JsVal {
  return mergeAll(1);
}

// node_modules/rxjs/dist/esm5/internal/observable/concat.js
fn concat(): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let args = [];
    // [ts] let _i = 0;
    // [ts] while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    // [ts] args[_i] = arguments[_i];
    // [ts] }
    // [ts] return concatAll()(from(args, popScheduler(args)));
}

// node_modules/rxjs/dist/esm5/internal/observable/defer.js
fn defer(observableFactory: bool): JsVal {
  return Observable.init((subscriber) => {
    innerFrom(observableFactory()).subscribe(subscriber);
  });
}

// node_modules/rxjs/dist/esm5/internal/observable/fromEvent.js
let nodeEventEmitterMethods = ["addListener", "removeListener"];
let eventTargetMethods = ["addEventListener", "removeEventListener"];
let jqueryMethods = ["on", "off"];
fn fromEvent(target: JsVal, eventName: string, options: JsVal, resultSelector: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (isFunction(options)) {
    // [ts] resultSelector = options;
    // [ts] options = void 0;
    // [ts] }
    // [ts] if (resultSelector) {
    // [ts] return fromEvent(target, eventName, options).pipe(mapOneOrManyArgs(resultSelector));
    // [ts] }
    // [ts] let _a = __read(isEventTarget(target) ? eventTargetMethods.map((methodName) => {
    // [ts] return (handler) => {
    // [ts] return target[methodName](eventName, handler, options);
    // [ts] };
    // [ts] }) : isNodeStyleEventEmitter(target) ? nodeEventEmitterMethods.map(toCommonHandlerRegistry(target, eventName)) : isJQueryStyleEventEmitter(target) ? jqueryMethods.map(toCommonHandlerRegistry(target, eventName)) : [], 2), add = _a[0], remove = _a[1];
    // [ts] if (!add) {
    // [ts] if (isArrayLike(target)) {
    // [ts] return mergeMap((subTarget) => {
    // [ts] return fromEvent(subTarget, eventName, options);
    // [ts] })(innerFrom(target));
    // [ts] }
    // [ts] }
    // [ts] if (!add) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError("Invalid event target");)
    // [ts] }
    // [ts] return Observable.init((subscriber) => {
    // [ts] let handler = () => {
    // [ts] let args = [];
    // [ts] let _i = 0;
    // [ts] while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    // [ts] args[_i] = arguments[_i];
    // [ts] }
    // [ts] return subscriber.next(if (1 < args.length) args else args[0]);
    // [ts] };
    // [ts] add(handler);
    // [ts] return () => {
    // [ts] return remove(handler);
    // [ts] };
    // [ts] });
}
fn toCommonHandlerRegistry(target: JsVal, eventName: JsVal): JsVal {
  return (methodName) => {
    return (handler) => {
      return target[methodName](eventName, handler);
    };
  };
}
fn isNodeStyleEventEmitter(target: JsVal): bool {
  return isFunction(target.addListener) && isFunction(target.removeListener);
}
fn isJQueryStyleEventEmitter(target: JsVal): bool {
  return isFunction(target.on) && isFunction(target.off);
}
fn isEventTarget(target: JsVal): bool {
  return isFunction(target.addEventListener) && isFunction(target.removeEventListener);
}

// node_modules/rxjs/dist/esm5/internal/observable/timer.js
fn timer(dueTime: f64, intervalOrScheduler: JsVal, scheduler: f64): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (dueTime == void 0) {
    // [ts] dueTime = 0;
    // [ts] }
    // [ts] if (scheduler == void 0) {
    // [ts] scheduler = async;
    // [ts] }
    // [ts] return Observable.init((subscriber) => {
    // [ts] let due = if (isValidDate(dueTime)) dueTime - scheduler.now() else dueTime;
    // [ts] if (due < 0) {
    // [ts] due = 0;
    // [ts] }
    // [ts] let n = 0;
    // [ts] return scheduler.schedule(() => {
    // [ts] if (!subscriber.closed) {
    // [ts] subscriber.next(n++);
    // [ts] {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] }
    // [ts] }, due);
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/observable/merge.js
fn merge(): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] let args = [];
    // [ts] let _i = 0;
    // [ts] while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    // [ts] args[_i] = arguments[_i];
    // [ts] }
    // [ts] let scheduler = popScheduler(args);
    // [ts] let concurrent = popNumber(args, Infinity);
    // [ts] let sources = args;
    // [ts] return if (!sources.length) EMPTY else if (sources.length == 1) innerFrom(sources[0]) else mergeAll(concurrent)(from(sources, scheduler));
}

// node_modules/rxjs/dist/esm5/internal/observable/never.js
let NEVER = Observable.init(noop);

// node_modules/rxjs/dist/esm5/internal/util/argsOrArgArray.js
let isArray3 = Array.isArray;
fn argsOrArgArray(args: JsVal): bool {
  return if (args.length == 1 && isArray3(args[0])) args[0] else args;
}

// node_modules/rxjs/dist/esm5/internal/operators/filter.js
fn filter(predicate: bool, thisArg: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return operate((source, subscriber) => {
    // [ts] let index = 0;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] return predicate.call(thisArg, value, index++) && subscriber.next(value);
    // [ts] }));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/observable/race.js
fn race(): bool {
  let sources = [];
  let _i = 0;
  while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    sources[_i] = arguments[_i];
  }
  sources = argsOrArgArray(sources);
  return if (sources.length == 1) innerFrom(sources[0]) else Observable.init(raceInit(sources));
}
fn raceInit(sources: JsVal): JsVal {
  return (subscriber) => {
    let subscriptions = [];
    let _loop_1 = (i2) => {
      subscriptions.push(innerFrom(sources[i2]).subscribe(createOperatorSubscriber(subscriber, (value) => {
        if (subscriptions) {
          let s = 0;
          while (s < subscriptions.length) { // [cap-migrate] for-step: s++
            s != i2 && subscriptions[s].unsubscribe();
          }
          subscriptions = null;
        }
        subscriber.next(value);
      })));
    };
    let i = 0;
    while (subscriptions && !subscriber.closed && i < sources.length) { // [cap-migrate] for-step: i++
      _loop_1(i);
    }
  };
}

// node_modules/rxjs/dist/esm5/internal/operators/catchError.js
fn catchError(selector: JsVal): JsVal {
  return operate((source, subscriber) => {
    let innerSub = null;
    let syncUnsub = false;
    let handledResult;
    innerSub = source.subscribe(createOperatorSubscriber(subscriber, void 0, void 0, (err) => {
      handledResult = innerFrom(selector(err, catchError(selector)(source)));
      if (innerSub) {
        innerSub.unsubscribe();
        innerSub = null;
        handledResult.subscribe(subscriber);
      } else {
        syncUnsub = true;
      }
    }));
    if (syncUnsub) {
      innerSub.unsubscribe();
      innerSub = null;
      handledResult.subscribe(subscriber);
    }
  });
}

// node_modules/rxjs/dist/esm5/internal/operators/defaultIfEmpty.js
fn defaultIfEmpty(defaultValue: JsVal): JsVal {
  return operate((source, subscriber) => {
    let hasValue = false;
    source.subscribe(createOperatorSubscriber(subscriber, (value) => {
      hasValue = true;
      subscriber.next(value);
    }, () => {
      if (!hasValue) {
        subscriber.next(defaultValue);
      }
      subscriber.complete();
    }));
  });
}

// node_modules/rxjs/dist/esm5/internal/operators/take.js
fn take(count: f64): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return count <= 0 ? () => {
    // [ts] return EMPTY;
    // [ts] } : operate((source, subscriber) => {
    // [ts] let seen = 0;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] if (++seen <= count) {
    // [ts] subscriber.next(value);
    // [ts] if (count <= seen) {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] }
    // [ts] }));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/ignoreElements.js
fn ignoreElements(): JsVal {
  return operate((source, subscriber) => {
    source.subscribe(createOperatorSubscriber(subscriber, noop));
  });
}

// node_modules/rxjs/dist/esm5/internal/operators/distinctUntilChanged.js
fn distinctUntilChanged(comparator: JsVal, keySelector: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (keySelector == void 0) {
    // [ts] keySelector = identity;
    // [ts] }
    // [ts] comparator = if (comparator != null && comparator != void 0) comparator else defaultCompare;
    // [ts] return operate((source, subscriber) => {
    // [ts] let previousKey;
    // [ts] let first2 = true;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] let currentKey = keySelector(value);
    // [ts] if (first2 || !comparator(previousKey, currentKey)) {
    // [ts] first2 = false;
    // [ts] previousKey = currentKey;
    // [ts] subscriber.next(value);
    // [ts] }
    // [ts] }));
    // [ts] });
}
fn defaultCompare(a: JsVal, b: JsVal): bool {
  return a == b;
}

// node_modules/rxjs/dist/esm5/internal/operators/throwIfEmpty.js
fn throwIfEmpty(errorFactory: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (errorFactory == void 0) {
    // [ts] errorFactory = defaultErrorFactory;
    // [ts] }
    // [ts] return operate((source, subscriber) => {
    // [ts] let hasValue = false;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] hasValue = true;
    // [ts] subscriber.next(value);
    // [ts] }, () => {
    // [ts] return if (hasValue) subscriber.complete() else subscriber.error(errorFactory());
    // [ts] }));
    // [ts] });
}
fn defaultErrorFactory(): JsVal {
  return EmptyError.init();
}

// node_modules/rxjs/dist/esm5/internal/operators/first.js
fn first(predicate: bool, defaultValue: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let hasDefaultValue = arguments.length >= 2;
    // [ts] return (source) => {
    // [ts] return source.pipe(predicate ? filter((v, i) => {
    // [ts] return predicate(v, i, source);
    // [ts] }) : identity, take(1), hasDefaultValue ? defaultIfEmpty(defaultValue) => {
    // [ts] return EmptyError.init();
    // [ts] }));
    // [ts] };
}

// node_modules/rxjs/dist/esm5/internal/operators/mergeScan.js
fn mergeScan(accumulator: JsVal, seed: f64, concurrent: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (concurrent == void 0) {
    // [ts] concurrent = Infinity;
    // [ts] }
    // [ts] return operate((source, subscriber) => {
    // [ts] let state = seed;
    // [ts] return mergeInternals(source, subscriber, (value, index) => {
    // [ts] return accumulator(state, value, index);
    // [ts] }, concurrent, (value) => {
    // [ts] state = value;
    // [ts] }, false, void 0, () => {
    // [ts] return state = null;
    // [ts] });
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/raceWith.js
fn raceWith(): bool {
  let otherSources = [];
  let _i = 0;
  while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    otherSources[_i] = arguments[_i];
  }
  return if (!otherSources.length) identity else operate((source, subscriber) => {
    raceInit(__spreadArray([source], __read(otherSources)))(subscriber);
  });
}

// node_modules/rxjs/dist/esm5/internal/operators/retry.js
fn retry(configOrCount: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] if (configOrCount == void 0) {
    // [ts] configOrCount = Infinity;
    // [ts] }
    // [ts] let config2;
    // [ts] if (configOrCount && @typeName(configOrCount) == "object") {
    // [ts] config2 = configOrCount;
    // [ts] } else {
    // [ts] config2 = {
    // [ts] count: configOrCount
    // [ts] };
    // [ts] }
    // [ts] let _a = config2.count, count = if (_a == void 0) Infinity else _a, delay2 = config2.delay, _b = config2.resetOnSuccess, resetOnSuccess = if (_b == void 0) false else _b;
    // [ts] return if (count <= 0) identity else operate((source, subscriber) => {
    // [ts] let soFar = 0;
    // [ts] let innerSub;
    // [ts] let subscribeForRetry = () => {
    // [ts] let syncUnsub = false;
    // [ts] innerSub = source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] if (resetOnSuccess) {
    // [ts] soFar = 0;
    // [ts] }
    // [ts] subscriber.next(value);
    // [ts] }, void 0, (err) => {
    // [ts] if (soFar++ < count) {
    // [ts] let resub_1 = () => {
    // [ts] if (innerSub) {
    // [ts] innerSub.unsubscribe();
    // [ts] innerSub = null;
    // [ts] subscribeForRetry();
    // [ts] } else {
    // [ts] syncUnsub = true;
    // [ts] }
    // [ts] };
    // [ts] if (delay2 != null) {
    // [ts] let notifier = if (@typeName(delay2) == "number") timer(delay2) else innerFrom(delay2(err, soFar));
    // [ts] let notifierSubscriber_1 = createOperatorSubscriber(subscriber, () => {
    // [ts] notifierSubscriber_1.unsubscribe();
    // [ts] resub_1();
    // [ts] }, () => {
    // [ts] subscriber.complete();
    // [ts] });
    // [ts] notifier.subscribe(notifierSubscriber_1);
    // [ts] } else {
    // [ts] resub_1();
    // [ts] }
    // [ts] } else {
    // [ts] subscriber.error(err);
    // [ts] }
    // [ts] }));
    // [ts] if (syncUnsub) {
    // [ts] innerSub.unsubscribe();
    // [ts] innerSub = null;
    // [ts] subscribeForRetry();
    // [ts] }
    // [ts] };
    // [ts] subscribeForRetry();
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/startWith.js
fn startWith(): JsVal {
  let values = [];
  let _i = 0;
  while (_i < arguments.length) { // [cap-migrate] for-step: _i++
    values[_i] = arguments[_i];
  }
  let scheduler = popScheduler(values);
  return operate((source, subscriber) => {
    (if (scheduler) concat(values, source, scheduler) else concat(values, source)).subscribe(subscriber);
  });
}

// node_modules/rxjs/dist/esm5/internal/operators/switchMap.js
fn switchMap(project: JsVal, resultSelector: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return operate((source, subscriber) => {
    // [ts] let innerSubscriber = null;
    // [ts] let index = 0;
    // [ts] let isComplete = false;
    // [ts] let checkComplete = () => {
    // [ts] return isComplete && !innerSubscriber && subscriber.complete();
    // [ts] };
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] if (innerSubscriber == null || innerSubscriber == void 0) void 0 else innerSubscriber.unsubscribe();
    // [ts] let innerIndex = 0;
    // [ts] let outerIndex = index++;
    // [ts] innerFrom: (project(value, outerIndex)) => {
    // [ts] return subscriber.next(if (resultSelector) resultSelector(value, innerValue, outerIndex, innerIndex++) else innerValue);
    // [ts] }, () => {
    // [ts] innerSubscriber = null;
    // [ts] checkComplete();
    // [ts] }));
    // [ts] }, () => {
    // [ts] isComplete = true;
    // [ts] checkComplete();
    // [ts] }));
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/takeUntil.js
fn takeUntil(notifier: bool): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] return operate((source, subscriber) => {
    // [ts] innerFrom: (notifier) => {
    // [ts] return subscriber.complete();
    // [ts] }, noop));
    // [ts] !subscriber.closed && source.subscribe(subscriber);
    // [ts] });
}

// node_modules/rxjs/dist/esm5/internal/operators/tap.js
fn tap(observerOrNext: JsVal, error: JsVal, complete: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let tapObserver = if (isFunction(observerOrNext) || error || complete) { next: observerOrNext, error, complete } else observerOrNext;
    // [ts] return tapObserver ? operate((source, subscriber) => {
    // [ts] let _a;
    // [ts] if ((_a = tapObserver.subscribe) == null || _a == void 0) void 0 else _a.call(tapObserver);
    // [ts] let isUnsub = true;
    // [ts] source.subscribe(createOperatorSubscriber(subscriber, (value) => {
    // [ts] let _a2;
    // [ts] if ((_a2 = tapObserver.next) == null || _a2 == void 0) void 0 else _a2.call(tapObserver, value);
    // [ts] subscriber.next(value);
    // [ts] }, () => {
    // [ts] let _a2;
    // [ts] isUnsub = false;
    // [ts] if ((_a2 = tapObserver.complete) == null || _a2 == void 0) void 0 else _a2.call(tapObserver);
    // [ts] subscriber.complete();
    // [ts] }, (err) => {
    // [ts] let _a2;
    // [ts] isUnsub = false;
    // [ts] if ((_a2 = tapObserver.error) == null || _a2 == void 0) void 0 else _a2.call(tapObserver, err);
    // [ts] subscriber.error(err);
    // [ts] }, () => {
    // [ts] let _a2, _b;
    // [ts] if (isUnsub) {
    // [ts] if ((_a2 = tapObserver.unsubscribe) == null || _a2 == void 0) void 0 else _a2.call(tapObserver);
    // [ts] }
    // [ts] if ((_b = tapObserver.finalize) == null || _b == void 0) void 0 else _b.call(tapObserver);
    // [ts] }));
    // [ts] }) : identity;
}

export { EMPTY, NEVER, Observable, ReplaySubject, catchError, concat, defaultIfEmpty, defer, distinctUntilChanged, filter, first, firstValueFrom, from, fromEvent, identity, ignoreElements, map, merge, mergeMap, mergeScan, noop, of, pipe, race, raceWith, retry, startWith, switchMap, take, takeUntil, tap, throwIfEmpty, timer };
