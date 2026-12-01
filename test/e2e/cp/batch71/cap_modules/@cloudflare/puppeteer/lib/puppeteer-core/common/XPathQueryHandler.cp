// Migrated from TypeScript (lib/puppeteer-core/common/XPathQueryHandler.js) via cap from -ts

import { QueryHandler } from "./QueryHandler.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class XPathQueryHandler extends QueryHandler {

    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelectorAll = (element, selector, _p) => {
    // [ts] return xpathQuerySelectorAll(element, selector);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelector = (element, selector, _p) => {
    // [ts] for (const result of xpathQuerySelectorAll(element, selector, 1)) {
    // [ts] return result;
    // [ts] }
    // [ts] return null;
    // [ts] };
}

export { XPathQueryHandler };
