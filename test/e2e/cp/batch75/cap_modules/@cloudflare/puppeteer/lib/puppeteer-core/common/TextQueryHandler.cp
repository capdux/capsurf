// Migrated from TypeScript (lib/puppeteer-core/common/TextQueryHandler.js) via cap from -ts

import { QueryHandler } from "./QueryHandler.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class TextQueryHandler extends QueryHandler {

    // TODO(cap-migrate): refine TS class member
    // [ts] static querySelectorAll = (element, selector, _p) => {
    // [ts] return textQuerySelectorAll(element, selector);
    // [ts] };
}

export { TextQueryHandler };
