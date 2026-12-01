// Migrated from TypeScript (src/internal/util/ObjectUnsubscribedError.ts) via cap from -ts

import { createErrorClass } from "./createErrorClass.cp";

pub struct ObjectUnsubscribedError {}

pub struct ObjectUnsubscribedErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (): ObjectUnsubscribedError;` -> move to trait/impl
}

/**
 * An error thrown when an action is invalid because the object has been
 * unsubscribed.
 *
 * @see {@link Subject}
 * @see {@link BehaviorSubject}
 *
 * @class ObjectUnsubscribedError
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const ObjectUnsubscribedError: ObjectUnsubscribedErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn ObjectUnsubscribedErrorImpl() {
// [ts] _super(this);
// [ts] _.name = "ObjectUnsubscribedError";
// [ts] _.message = "object unsubscribed";
// [ts] }
// [ts] );
