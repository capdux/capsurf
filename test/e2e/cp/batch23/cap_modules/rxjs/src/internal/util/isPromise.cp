// Migrated from TypeScript (src/internal/util/isPromise.ts) via cap from -ts

import { isFunction } from "./isFunction.cp";

/**
 * Tests to see if the object is "thennable".
 * @param value the object to test
 */
pub fn isPromise(value: string): string {
  return isFunction(value?.then);
}
