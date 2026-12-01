// Migrated from TypeScript (src/internal/util/UnsubscriptionError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct UnsubscriptionError {
  errors: []string = [];
}

pub struct UnsubscriptionErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (errors: any[]): UnsubscriptionError;` -> move to trait/impl
}

/**
 * An error thrown when one or more errors have occurred during the
 * `unsubscribe` of a {@link Subscription}.
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const UnsubscriptionError: UnsubscriptionErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn UnsubscriptionErrorImpl(errors: []string) {
// [ts] _super(this);
// [ts] _.message = errors ? `${errors.length} errors occurred during unsubscription:
// [ts] ${errors.map((err, i) => `${i + 1}) ${err.toString()}`).join('\n  ')}`
// [ts] : "";
// [ts] _.name = "UnsubscriptionError";
// [ts] _.errors = errors;
// [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] );
