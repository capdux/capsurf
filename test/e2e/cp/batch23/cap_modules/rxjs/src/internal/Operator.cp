// Migrated from TypeScript (src/internal/Operator.ts) via cap from -ts

import { Subscriber } from "./Subscriber.cp";
import { TeardownLogic } from "./types.cp";

/***
 * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
 */
pub struct Operator<T, R> {
  // TODO(cap-migrate): interface method `call(subscriber: Subscriber<R>, source: any): TeardownLogic;` -> move to trait/impl
}
