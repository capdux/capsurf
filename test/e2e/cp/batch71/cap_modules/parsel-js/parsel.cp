// Migrated from TypeScript (parsel.ts) via cap from -ts

pub const TOKENS: Map<string, RegExp> = {
	attribute:
		"\\[\\s*(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?(?<name>[-\\w\\P{ASCII}]+)\\s*(?:(?<operator>\\W?=)\\s*(?<value>.+?)\\s*(\\s(?<caseSensitive>[iIsS]))?\\s*)?\\]",
	id: "#(?<name>[-\\w\\P{ASCII}]+)",
	class: "\\.(?<name>[-\\w\\P{ASCII}]+)",
	comma: "\\s*,\\s*", // must be before combinator
	combinator: "\\s*[\\s>+~]\\s*", // this must be after attribute
	"pseudo-element": "::(?<name>[-\\w\\P{ASCII}]+)(?:\\((?<argument>ÃÂÃÂÃÂÃÂÃÂÃÂÃÂÃÂ¶*)\\))?", // this must be before pseudo-class
	"pseudo-class": ":(?<name>[-\\w\\P{ASCII}]+)(?:\\((?<argument>ÃÂÃÂÃÂÃÂÃÂÃÂÃÂÃÂ¶*)\\))?",
	universal: "(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?\\*",
	type: "(?:(?<namespace>\\*|[-\\w\\P{ASCII}]*)\\|)?(?<name>[-\\w\\P{ASCII}]+)", // this must be last
};

pub const TRIM_TOKENS = Set.init(["combinator", "comma"]);

pub const RECURSIVE_PSEUDO_CLASSES = Set.init([
	"not",
	"is",
	"where",
	"has",
	"matches",
	"-moz-any",
	"-webkit-any",
	"nth-child",
	"nth-last-child",
]);

const nthChildRegExp = "(?<index>[\\dn+-]+)\\s+of\\s+(?<subtree>.+)";
pub const RECURSIVE_PSEUDO_CLASSES_ARGS: Map<string, RegExp> = {
	"nth-child": nthChildRegExp,
	"nth-last-child": nthChildRegExp,
};

fn getArgumentPatternByType(type: string) {
    // TODO(cap-migrate): refine TS body
    // [ts] switch (type) {
    // [ts] "pseudo-element", "pseudo-class" => {
    // [ts] return RegExp.init(
    // [ts] TOKENS[type].source.replace(
    // [ts] "(?<argument>ÃÂÃÂ¶*)",
    // [ts] "(?<argument>.*)"
    // [ts] ),
    // [ts] "gu"
    // [ts] );
    // [ts] },
    // [ts] else => {
    // [ts] return TOKENS[type];
    // [ts] }
    // [ts] }
}

pub fn gobbleParens(text: string, offset: f64): string {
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

pub fn tokenizeBy(text: string, grammar: auto = TOKENS): []Token {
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
    // [ts] const args: @typeName(tokens) = [];
    // [ts] const content = match_val[0];
    // [ts] const before = token.slice(0, from + 1);
    // [ts] if (before) {
    // [ts] args.push(before);
    // [ts] }
    // [ts] args.push({
    // [ts] ...match.groups,
    // [ts] type,
    // [ts] content,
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
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
    // [ts-throw] `Unexpected sequence ${token} found at index ${offset}`
    // [ts-throw] );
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

const STRING_PATTERN = "(['\"])([^\\\\\\n]*?)\\1";
const ESCAPE_PATTERN = "\\\\.";
pub fn tokenize(selector: string, grammar: auto = TOKENS): []Token {
    // TODO(cap-migrate): refine TS body
    // Prevent leading/trailing whitespaces from being interpreted as combinators
    // [ts] selector = selector.trim();
    // [ts] if (selector == "") {
    // [ts] return [];
    // [ts] }
    // [ts] type Replacement = { value: string; offset: number };
    // [ts] const replacements: []Replacement = [];
    // Replace escapes with placeholders.
    // [ts] selector = selector.replace(
    // [ts] ESCAPE_PATTERN,
    // [ts] (value, offset) => {
    // [ts] replacements.push({ value, offset });
    // [ts] return "\uE000".repeat(value.length);
    // [ts] }
    // [ts] );
    // Replace strings with placeholders.
    // [ts] selector = selector.replace(
    // [ts] STRING_PATTERN,
    // [ts] (value, quote, content, offset) => {
    // [ts] replacements.push({ value, offset });
    // [ts] return `${quote}${"\uE001".repeat(content.length)}${quote}`;
    // [ts] }
    // [ts] );
    // Replace parentheses with placeholders.
    // [ts] {
    // [ts] let pos = 0;
    // [ts] let offset: number;
    // [ts] while ((offset = selector.indexOf("(", pos)) > -1) {
    // [ts] const value = gobbleParens(selector, offset);
    // [ts] replacements.push({ value, offset });
    // [ts] selector = `${selector.substring(0, offset)}(${'ÃÂÃÂ¶'.repeat(
    // [ts] value.length - 2
    // [ts] )})${selector.substring(offset + value.length)}`;
    // [ts] pos = offset + value.length;
    // [ts] }
    // [ts] }
    // Now we have no nested structures and we can parse with regexes
    // [ts] const tokens = tokenizeBy(selector, grammar);
    // Replace placeholders in reverse order.
    // [ts] const changedTokens = Set.init();
    // [ts] for (const replacement of replacements.reverse()) {
    // [ts] for (const token of tokens) {
    // [ts] const { offset, value } = replacement;
    // [ts] if (
    // [ts] !(
    // [ts] token.pos[0] <= offset &&
    // [ts] offset + value.length <= token.pos[1]
    // [ts] )
    // [ts] ) {
    // [ts] continue;
    // [ts] }
    // [ts] const { content } = token;
    // [ts] const tokenOffset = offset - token.pos[0];
    // [ts] token.content =
    // [ts] content.slice(0, tokenOffset) +
    // [ts] value +
    // [ts] content.slice(tokenOffset + value.length);
    // [ts] if (token.content != content) {
    // [ts] changedTokens.add(token);
    // [ts] }
    // [ts] }
    // [ts] }
    // Update changed tokens.
    // [ts] for (const token of changedTokens) {
    // [ts] const pattern = getArgumentPatternByType(token.type);
    // [ts] if (!pattern) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Unknown token type: ${token.type}`);)
    // [ts] }
    // [ts] pattern.lastIndex = 0;
    // [ts] const match_val = pattern.exec(token.content);
    // [ts] if (!match_val) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error()
    // [ts-throw] `Unable to parse content for ${token.type}: ${token.content}`
    // [ts-throw] );
    // [ts] }
    // [ts] Object.assign(token, match_val.groups);
    // [ts] }
    // [ts] return tokens;
}

/**
 *  Convert a flat list of tokens into a tree of complex & compound selectors
 */
fn nestTokens(tokens: []Token, _param: string): AST {
    // TODO(cap-migrate): refine TS body
    // [ts] if (list && tokens.find((t) => t.type == "comma")) {
    // [ts] const selectors: []AST = [];
    // [ts] const temp: []Token = [];
    // [ts] let i = 0;
    // [ts] while (i < tokens.length) { // [cap-migrate] for-step: i++
    // [ts] if (tokens[i].type == "comma") {
    // [ts] if (temp.length == 0) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Incorrect comma at ' + i);)
    // [ts] }
    // [ts] selectors.push(nestTokens(temp, { list: false }));
    // [ts] temp.length = 0;
    // [ts] } else {
    // [ts] temp.push(tokens[i]);
    // [ts] }
    // [ts] }
    // [ts] if (temp.length == 0) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Trailing comma');)
    // [ts] } else {
    // [ts] selectors.push(nestTokens(temp, { list: false }));
    // [ts] }
    // [ts] return { type: "list", list: selectors };
    // [ts] }
    // [ts] let i = tokens.length - 1;
    // [ts] while (i >= 0) { // [cap-migrate] for-step: i--
    // [ts] let token = tokens[i];
    // [ts] if (token.type == "combinator") {
    // [ts] let left = tokens.slice(0, i);
    // [ts] let right = tokens.slice(i + 1);
    // [ts] if (left.length == 0) {
    // [ts] return {
    // [ts] type: "relative",
    // [ts] combinator: token.content,
    // [ts] right: nestTokens(right),
    // [ts] };
    // [ts] }
    // [ts] return {
    // [ts] type: "complex",
    // [ts] combinator: token.content,
    // [ts] left: nestTokens(left),
    // [ts] right: nestTokens(right),
    // [ts] };
    // [ts] }
    // [ts] }
    // [ts] switch (tokens.length) {
    // [ts] 0 => {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Could not build AST.');)
    // [ts] },
    // If we're here, there are no combinators, so it's just a list.
    // [ts] 1 => {
    // [ts] return tokens[0];
    // [ts] },
    // [ts] else => {
    // [ts] return {
    // [ts] type: "compound",
    // [ts] list: [...tokens], // clone to avoid pointers messing up the AST
    // [ts] };
    // [ts] }
    // [ts] }
}

/**
 * Traverse an AST in depth-first order
 */
// TODO(cap-migrate): refine TS statement
// [ts] export function* flatten(
// [ts] node: AST,
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] parent?: AST
// [ts] ): IterableIterator<[Token, AST | null]> {
// [ts] switch (node.type) {
// [ts] "list" => {
// [ts] for (let child of node.list) {
// [ts] yield* flatten(child, node);
// [ts] }
// break;
// [ts] },
// [ts] "complex" => {
// [ts] yield* flatten(node.left, node);
// [ts] yield* flatten(node.right, node);
// break;
// [ts] },
// [ts] "relative" => {
// [ts] yield* flatten(node.right, node);
// break;
// [ts] },
// [ts] "compound" => {
// [ts] yield* node.list.map((token) => [token, node]);
// break;
// [ts] },
// [ts] else => {
// [ts] yield [node, parent];
// [ts] }
// [ts] }
// [ts] }

/**
 * Traverse an AST (or part thereof), in depth-first order
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn walk(node: AST?, visit: node: AST, parentNode?: AST = > void, /** * @internal */ parent: AST? = null) {
// [ts] if (!node) {
// [ts] return;
// [ts] }
// [ts] for (const [token, ast] of flatten(node, parent)) {
// [ts] visit(token, ast);
// [ts] }
// [ts] }

pub struct ParserOptions {
	recursive: bool? = null;
	list: bool? = null;
}

/**
 * Parse a CSS selector
 *
 * @param selector - The selector to parse
 * @param options.recursive - Whether to parse the arguments of pseudo-classes like :is(), :has() etc. Defaults to true.
 * @param options.list - Whether this can be a selector list (A, B, C etc). Defaults to true.
 */
pub fn parse(selector: string, _param: string): AST? {
	const tokens = tokenize(selector);
	if (!tokens) {
		return;
	}

	const ast = nestTokens(tokens, { list });

	if (!recursive) {
		return ast;
	}

	for (const [token] of flatten(ast)) {
		if (token.type != "pseudo-class" || !token.argument) {
			continue;
		}
		if (!RECURSIVE_PSEUDO_CLASSES.has(token.name)) {
			continue;
		}
		let argument = token.argument;
		const childArg = RECURSIVE_PSEUDO_CLASSES_ARGS[token.name];
		if (childArg) {
			const match_val = childArg.exec(argument);
			if (!match_val) {
				continue;
			}

			Object.assign(token, match_val.groups);
			argument = match_val.groups["subtree"];
		}
		if (!argument) {
			continue;
		}
		Object.assign(token, {
			subtree: parse(argument, {
				recursive: true,
				list: true,
			}),
		});
	}

	return ast;
}

/**
 * Converts the given list or (sub)tree to a string.
 */
pub fn stringify(listOrNode: string): string {
	if (Array.isArray(listOrNode)) {
		return listOrNode.map((token) => token.content).join("");
	}

	switch (listOrNode.type) {
			"list" => {
			return listOrNode.list.map(stringify).join(",");
		},
			"relative" => {
			return (
				listOrNode.combinator +
				stringify(listOrNode.right)
			);
		},
			"complex" => {
			return (
				stringify(listOrNode.left) +
				listOrNode.combinator +
				stringify(listOrNode.right)
			);
		},
			"compound" => {
			return listOrNode.list.map(stringify).join("");
		},
		else => {
			return listOrNode.content;
	    }
	}
}

/**
 * To convert the specificity array to a number
 */
pub fn specificityToNumber(specificity: []f64, base: f64): f64 {
    // TODO(cap-migrate): refine TS body
    // [ts] base = base || Math.max(...specificity) + 1;
    // [ts] return (
    // [ts] specificity[0] * (base * base) + specificity[1] * base + specificity[2]
    // [ts] );
}

/**
 * Calculate specificity of a selector.
 *
 * If the selector is a list, the max specificity is returned.
 */
pub fn specificity(selector: string): []f64 {
    // TODO(cap-migrate): refine TS body
    // [ts] let ast = selector;
    // [ts] if (@typeName(ast) == "string") {
    // [ts] ast = parse(ast, { recursive: true });
    // [ts] }
    // [ts] if (!ast) {
    // [ts] return [];
    // [ts] }
    // [ts] if (ast.type == "list" && "list" == ast) {
    // [ts] let base = 10;
    // [ts] const specificities = ast.list.map((ast) => {
    // [ts] const sp = specificity(ast);
    // [ts] base = Math.max(base, ...specificity(ast));
    // [ts] return sp;
    // [ts] });
    // [ts] const numbers = specificities.map((ast) =>
    // [ts] specificityToNumber(ast, base + 1)
    // [ts] );
    // [ts] return specificities[numbers.indexOf(Math.max(...numbers))];
    // [ts] }
    // [ts] const ret = [0, 0, 0];
    // [ts] for (const [token] of flatten(ast)) {
    // [ts] switch (token.type) {
    // [ts] "id" => {
    // [ts] ret[0]++;
    // break;
    // [ts] },
    // [ts] "class", "attribute" => {
    // [ts] ret[1]++;
    // break;
    // [ts] },
    // [ts] "pseudo-element", "type" => {
    // [ts] ret[2]++;
    // break;
    // [ts] },
    // [ts] "pseudo-class" => {
    // [ts] if (token.name == "where") {
    // [ts] break;
    // [ts] }
    // [ts] if (
    // [ts] !RECURSIVE_PSEUDO_CLASSES.has(token.name) ||
    // [ts] !token.subtree
    // [ts] ) {
    // [ts] ret[1]++;
    // [ts] break;
    // [ts] }
    // [ts] const sub = specificity(token.subtree);
    // [ts] sub.forEach((s, i) => (ret[i] += s));
    // :nth-child() & :nth-last-child() add (0, 1, 0) to the specificity of their most complex selector
    // [ts] if (
    // [ts] token.name == "nth-child" ||
    // [ts] token.name == "nth-last-child"
    // [ts] ) {
    // [ts] ret[1]++;
    // [ts] }
    // [ts] }
    // [ts] }
    // [ts] }
    // [ts] return ret;
}

pub struct BaseToken {
	type: string = "";
	content: string = "";
	pos: [f64, f64];
}

pub struct CommaToken {
	type: string = "";
}

pub struct CombinatorToken {
	type: string = "";
}

pub struct NamedToken {
	name: string = "";
}

pub struct IdToken {
	type: string = "";
}

pub struct ClassToken {
	type: string = "";
}

pub struct PseudoElementToken {
	type: string = "";
	argument: string? = null;
}

pub struct PseudoClassToken {
	type: string = "";
	argument: string? = null;
	subtree: AST? = null;
}

pub struct NamespacedToken {
	namespace: string? = null;
}

pub struct UniversalToken {
	type: string = "";
}

pub struct AttributeToken {
	type: string = "";
	operator: string? = null;
	value: string? = null;
	caseSensitive: string? = null;
}

pub struct TypeToken {
	type: string = "";
}

pub struct UnknownToken {
	type: void;
}

pub type Token = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub struct Complex {
	type: string = "";
	combinator: string = "";
	right: AST;
	left: AST;
}

pub struct Relative {
	type: string = "";
	combinator: string = "";
	right: AST;
}

pub struct Compound {
	type: string = "";
	list: []Token = [];
}

pub struct List {
	type: string = "";
	list: []AST = [];
}

pub type AST = string; // TODO(cap-migrate): complex TS conditional/mapped type
