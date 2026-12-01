// Migrated from TypeScript (lib/puppeteer-core/common/PSelectorParser.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { tokenize, stringify, TOKENS } from "../third_party/parsel-js/parsel-js.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
TOKENS["nesting"] = "&";
TOKENS["combinator"] = "\\s*(>>>>?|[\\s>+~])\\s*";
const ESCAPE_REGEXP = "\\\\[\\s\\S]";
fn unquote(text: string): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (text.length <= 1) {
    // [ts] return text;
    // [ts] }
    // [ts] if ((text[0] == "\"" || text[0] == "'") && text.endsWith(text[0])) {
    // [ts] text = text.slice(1, -1);
    // [ts] }
    // [ts] return text.replace(ESCAPE_REGEXP, match_val => {
    // [ts] return match_val[1];
    // [ts] });
}
/**
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn parsePSelectors(selector: string): [ {
// [ts] let isPureCSS = true;
// [ts] let hasAria = false;
// [ts] let hasPseudoClasses = false;
// [ts] const tokens = tokenize(selector);
// [ts] if (tokens.length == 0) {
// [ts] return [[], isPureCSS, hasPseudoClasses, false];
// [ts] }
// [ts] let compoundSelector = [];
// [ts] let complexSelector = [compoundSelector];
// [ts] const selectors = [complexSelector];
// [ts] const storage = [];
// [ts] for (const token of tokens) {
// [ts] switch (token.type) {
// [ts] switch (token.content) {
// [ts] ">>>" /* PCombinator.Descendent */ => {
// [ts] isPureCSS = false;
// [ts] if (storage.length) {
// [ts] compoundSelector.push(stringify(storage));
// [ts] storage.splice(0);
// [ts] }
// [ts] compoundSelector = [];
// [ts] complexSelector.push(">>>" /* PCombinator.Descendent */);
// [ts] complexSelector.push(compoundSelector);
// [ts] continue;
// [ts] },
// [ts] ">>>>" /* PCombinator.Child */ => {
// [ts] isPureCSS = false;
// [ts] if (storage.length) {
// [ts] compoundSelector.push(stringify(storage));
// [ts] storage.splice(0);
// [ts] }
// [ts] compoundSelector = [];
// [ts] complexSelector.push(">>>>" /* PCombinator.Child */);
// [ts] complexSelector.push(compoundSelector);
// [ts] continue;
// [ts] }
// [ts] }
// [ts] "combinator" => {
// [ts] break;
// [ts] },
// [ts] "pseudo-element" => {
// [ts] if (!token.name.startsWith("-p-")) {
// [ts] break;
// [ts] }
// [ts] isPureCSS = false;
// [ts] if (storage.length) {
// [ts] compoundSelector.push(stringify(storage));
// [ts] storage.splice(0);
// [ts] }
// [ts] const name = token.name.slice(3);
// [ts] if (name == "aria") {
// [ts] hasAria = true;
// [ts] }
// [ts] compoundSelector.push({
// [ts] name,
// [ts] value: unquote(token.argument ?? ""),
// [ts] });
// [ts] continue;
// [ts] },
// [ts] "pseudo-class" => {
// [ts] hasPseudoClasses = true;
// break;
// [ts] },
// [ts] "comma" => {
// [ts] if (storage.length) {
// [ts] compoundSelector.push(stringify(storage));
// [ts] storage.splice(0);
// [ts] }
// [ts] compoundSelector = [];
// [ts] complexSelector = [compoundSelector];
// [ts] selectors.push(complexSelector);
// [ts] continue;
// [ts] }
// [ts] }
// [ts] storage.push(token);
// [ts] }
// [ts] if (storage.length) {
// [ts] compoundSelector.push(stringify(storage));
// [ts] }
// [ts] return [selectors, isPureCSS, hasPseudoClasses, hasAria];
// [ts] }
// [ts] export { parsePSelectors };
