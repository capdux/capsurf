// Migrated from TypeScript (lib/puppeteer-core/third_party/parsel-js/parsel-js.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
MIT License

Copyright (c) 2020 Lea Verou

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
// node_modules/parsel-js/dist/parsel.js
let TOKENS = {
  attribute: "\\[\\s*(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?(?<name>[-\\w\\P{ASCII}]+)\\s*(?:(?<operator>\\W?=)\\s*(?<value>.+?)\\s*(\\s(?<caseSensitive>[iIsS]))?\\s*)?\\]",
  id: "#(?<name>[-\\w\\P{ASCII}]+)",
  class: "\\.(?<name>[-\\w\\P{ASCII}]+)",
  comma: "\\s*,\\s*",
  combinator: "\\s*[\\s>+~]\\s*",
  "pseudo-element": "::(?<name>[-\\w\\P{ASCII}]+)(?:\\((?<argument>ÃÂÃÂÃÂÃÂÃÂÃÂÃÂÃÂ¶*)\\))?",
  "pseudo-class": ":(?<name>[-\\w\\P{ASCII}]+)(?:\\((?<argument>ÃÂÃÂÃÂÃÂÃÂÃÂÃÂÃÂ¶*)\\))?",
  universal: "(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?\\*",
  type: "(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?(?<name>[-\\w\\P{ASCII}]+)"
  // this must be last
};
let TRIM_TOKENS = /* @__PURE__ */ Set.init(["combinator", "comma"]);
// TODO(cap-migrate): refine TS statement
// [ts] let getArgumentPatternByType = (type) => {
// [ts] switch (type) {
// [ts] "pseudo-element", "pseudo-class" => {
// [ts] return RegExp.init(TOKENS[type].source.replace("(?<argument>\xB6*)", "(?<argument>.*)"), "gu");
// [ts] },
// [ts] else => {
// [ts] return TOKENS[type];
// [ts] }
// [ts] }
// [ts] };
fn gobbleParens(text: JsVal, offset: f64): string {
    // TODO(cap-migrate): refine TS body
    // [ts] let nesting = 0;
    // [ts] let result = "";
    // [ts] while (offset < text.length) { // [cap-migrate] for-step: offset++
    // [ts] const char = text[offset];
    // [ts] switch (char) {
    // [ts] "(" => {
    // [ts] ++nesting;
    // break;
    // [ts] },
    // [ts] ")" => {
    // [ts] --nesting;
    // break;
    // [ts] }
    // [ts] }
    // [ts] result += char;
    // [ts] if (nesting == 0) {
    // [ts] return result;
    // [ts] }
    // [ts] }
    // [ts] return result;
}
fn tokenizeBy(text: JsVal, grammar: JsVal = TOKENS): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (!text) {
    // [ts] return [];
    // [ts] }
    // [ts] const tokens = [text];
    // [ts] for (const [type, pattern] of Object.entries(grammar)) {
    // [ts] let i = 0;
    // [ts] while (i < tokens.length) { // [cap-migrate] for-step: i++
    // [ts] const token = tokens[i];
    // [ts] if (@typeName(token) != "string") {
    // [ts] continue;
    // [ts] }
    // [ts] pattern.lastIndex = 0;
    // [ts] const match_val = pattern.exec(token);
    // [ts] if (!match_val) {
    // [ts] continue;
    // [ts] }
    // [ts] const from = match_val.index - 1;
    // [ts] const args = [];
    // [ts] const content = match_val[0];
    // [ts] const before = token.slice(0, from + 1);
    // [ts] if (before) {
    // [ts] args.push(before);
    // [ts] }
    // [ts] args.push({
    // [ts] ...match.groups,
    // [ts] type,
    // [ts] content
    // [ts] });
    // [ts] const after = token.slice(from + content.length + 1);
    // [ts] if (after) {
    // [ts] args.push(after);
    // [ts] }
    // [ts] tokens.splice(i, 1, ...args);
    // [ts] }
    // [ts] }
    // [ts] let offset = 0;
    // [ts] for (const token of tokens) {
    // [ts] switch (@typeName(token)) {
    // [ts] "string" => {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unexpected sequence ${token} found at index ${offset}`);)
    // [ts] },
    // [ts] "object" => {
    // [ts] offset += token.content.length;
    // [ts] token.pos = [offset - token.content.length, offset];
    // [ts] if (TRIM_TOKENS.has(token.type)) {
    // [ts] token.content = token.content.trim() || " ";
    // [ts] }
    // break;
    // [ts] }
    // [ts] }
    // [ts] }
    // [ts] return tokens;
}
let STRING_PATTERN = "(['\"])([^\\\\\\n]*?)\\1";
let ESCAPE_PATTERN = "\\\\.";
fn tokenize(selector: string, grammar: JsVal = TOKENS): JsVal {
  selector = selector.trim();
  if (selector == "") {
    return [];
  }
  const replacements = [];
  selector = selector.replace(ESCAPE_PATTERN, (value, offset) => {
    replacements.push({ value, offset });
    return "\uE000".repeat(value.length);
  });
  selector = selector.replace(STRING_PATTERN, (value, quote, content, offset) => {
    replacements.push({ value, offset });
    return `${quote}${"\uE001".repeat(content.length)}${quote}`;
  });
  {
    let pos = 0;
    let offset;
    while ((offset = selector.indexOf("(", pos)) > -1) {
      const value = gobbleParens(selector, offset);
      replacements.push({ value, offset });
      selector = `${selector.substring(0, offset)}(${"\xB6".repeat(value.length - 2)})${selector.substring(offset + value.length)}`;
      pos = offset + value.length;
    }
  }
  const tokens = tokenizeBy(selector, grammar);
  const changedTokens = /* @__PURE__ */ Set.init();
  for (const replacement of replacements.reverse()) {
    for (const token of tokens) {
      const { offset, value } = replacement;
      if (!(token.pos[0] <= offset && offset + value.length <= token.pos[1])) {
        continue;
      }
      const { content } = token;
      const tokenOffset = offset - token.pos[0];
      token.content = content.slice(0, tokenOffset) + value + content.slice(tokenOffset + value.length);
      if (token.content != content) {
        changedTokens.add(token);
      }
    }
  }
  for (const token of changedTokens) {
    const pattern = getArgumentPatternByType(token.type);
    if (!pattern) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unknown token type: ${token.type}`);)
    }
    pattern.lastIndex = 0;
    const match_val = pattern.exec(token.content);
    if (!match_val) {
      return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unable to parse content for ${token.type}: ${token.content}`);)
    }
    Object.assign(token, match_val.groups);
  }
  return tokens;
}
fn stringify(listOrNode: []JsVal): JsVal {
  if (Array.isArray(listOrNode)) {
    return listOrNode.map((token) => token.content).join("");
  }
  switch (listOrNode.type) {
      "list" => {
      return listOrNode.list.map(stringify).join(",");
    },
      "relative" => {
      return listOrNode.combinator + stringify(listOrNode.right);
    },
      "complex" => {
      return stringify(listOrNode.left) + listOrNode.combinator + stringify(listOrNode.right);
    },
      "compound" => {
      return listOrNode.list.map(stringify).join("");
    },
    else => {
      return listOrNode.content;
      }
  }
}

export { TOKENS, stringify, tokenize };
