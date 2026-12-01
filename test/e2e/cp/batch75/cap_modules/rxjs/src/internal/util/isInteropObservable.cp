// Migrated from TypeScript (src/internal/util/isInteropObservable.ts) via cap from -ts

import { InteropObservable } from "../types.cp";
import { observable as Symbol_observable } from "../symbol/observable.cp";
import { isFunction } from "./isFunction.cp";

/** Identifies an input as being Observable (but not necessary an Rx Observable) */
pub fn isInteropObservable(input: string): string {
  return isFunction(input[Symbol_observable]);
}
