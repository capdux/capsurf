// Migrated from TypeScript (lib/puppeteer-core/common/AriaQueryHandler.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { assert } from "../util/assert.cp";
import { AsyncIterableUtil } from "../util/AsyncIterableUtil.cp";
import { QueryHandler } from "./QueryHandler.cp";

/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
fn isKnownAttribute(attribute: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return ["name", "role"].includes(attribute);
}
/**
 * The selectors consist of an accessible name to query for and optionally
 * further aria attributes on the form `[<attribute>=<value>]`.
 * Currently, we only support the `name` and `role` attribute.
 * The following examples showcase how the syntax works wrt. querying:
 *
 * - 'title[role="heading"]' queries for elements with name 'title' and role 'heading'.
 * - '[role="image"]' queries for elements with role 'image' and any name.
 * - 'label' queries for elements with name 'label' and any role.
 * - '[name=""][role="button"]' queries for elements with no name and role 'button'.
 */
const ATTRIBUTE_REGEXP = "\\[\\s*(?<attribute>\\w+)\\s*=\\s*(?<quote>\"|')(?<value>\\\\.|.*?(?=\\k<quote>))\\k<quote>\\s*\\]";
fn parseARIASelector(selector: string): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (selector.length > 10_000) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(`Selector ${selector} is too long`);)
    // [ts] }
    // [ts] const queryOptions = {};
    // [ts] const defaultName = selector.replace(ATTRIBUTE_REGEXP, (_unused, attribute, __, value) => {
    // [ts] assert(isKnownAttribute(attribute), `Unknown aria attribute "${attribute}" in selector`);
    // [ts] queryOptions[attribute] = value;
    // [ts] return "";
    // [ts] });
    // [ts] if (defaultName && !queryOptions.name) {
    // [ts] queryOptions.name = defaultName;
    // [ts] }
    // [ts] return queryOptions;
}
/**
 * @internal
 */
class ARIAQueryHandler extends QueryHandler {

    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelector = async (node, selector, _p) => {
    // [ts] return await ariaQuerySelector(node, selector);
    // [ts] };
    // TODO(cap-migrate): interface method `static async *queryAll(element, selector) {` -> move to trait/impl
        const { name, role } = parseARIASelector(selector);
        // TODO(cap-migrate): interface method `yield* element.queryAXTree(name, role);` -> move to trait/impl
    
}
    // TODO(cap-migrate): refine TS statement
    // [ts] static queryOne = async (element, selector) => {
    // [ts] return ((await AsyncIterableUtil.first(_.queryAll(element, selector))) ?? null);
    // [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] }

export { ARIAQueryHandler };
