// Migrated from TypeScript (src/internal/util/isIterable.ts) via cap from -ts

import { iterator as Symbol_iterator } from "../symbol/iterator.cp";
import { isFunction } from "./isFunction.cp";

/** Identifies an input as being an Iterable */
pub fn isIterable(input: string): string {
    // TODO(cap-migrate): refine TS body
    // [ts] return isFunction(input?.[Symbol_iterator]);
}
