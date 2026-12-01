// Migrated from TypeScript (lib/puppeteer-core/common/PierceQueryHandler.js) via cap from -ts

import { QueryHandler } from "./QueryHandler.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class PierceQueryHandler extends QueryHandler {

    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelector = (element, selector, _p) => {
    // [ts] return pierceQuerySelector(element, selector);
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelectorAll = (element, selector, _p) => {
    // [ts] return pierceQuerySelectorAll(element, selector);
    // [ts] };
}

export { PierceQueryHandler };
