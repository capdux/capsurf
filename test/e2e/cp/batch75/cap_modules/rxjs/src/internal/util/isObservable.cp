// Migrated from TypeScript (src/internal/util/isObservable.ts) via cap from -ts

/** prettier */
import { Observable } from "../Observable.cp";
import { isFunction } from "./isFunction.cp";

/**
 * Tests to see if the object is an RxJS {@link Observable}
 * @param obj the object to test
 */
pub fn isObservable(obj: string): string {
  // The !! is to ensure that this publicly exposed function returns
  // `false` if something like `null` or `0` is passed.
  return !!obj && (obj == Observable || (isFunction(obj.lift) && isFunction(obj.subscribe)));
}
