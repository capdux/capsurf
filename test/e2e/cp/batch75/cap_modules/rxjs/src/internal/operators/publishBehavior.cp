// Migrated from TypeScript (src/internal/operators/publishBehavior.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { BehaviorSubject } from "../BehaviorSubject.cp";
import { ConnectableObservable } from "../observable/ConnectableObservable.cp";
import { UnaryFunction } from "../types.cp";

/**
 * Creates a {@link ConnectableObservable} that utilizes a {@link BehaviorSubject}.
 *
 * @param initialValue The initial value passed to the {@link BehaviorSubject}.
 * @return A function that returns a {@link ConnectableObservable}
 * @deprecated Will be removed in v8. To create a connectable observable that uses a
 * {@link BehaviorSubject} under the hood, use {@link connectable}.
 * `source.pipe(publishBehavior(initValue))` is equivalent to
 * `connectable(source, { connector: () => new BehaviorSubject(initValue), resetOnDisconnect: false })`.
 * If you're using {@link refCount} after `publishBehavior`, use the {@link share} operator instead.
 * `source.pipe(publishBehavior(initValue), refCount())` is equivalent to
 * `source.pipe(share({ connector: () => new BehaviorSubject(initValue), resetOnError: false, resetOnComplete: false, resetOnRefCountZero: false  }))`.
 * Details: https://rxjs.dev/deprecations/multicasting
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn publishBehavior<T>(initialValue: T): UnaryFunction<Observable<T>, ConnectableObservable<T>> {
// Note that this has *never* supported the selector function.
// [ts] return (source) => {
// [ts] const subject = BehaviorSubject.init(initialValue);
// [ts] return ConnectableObservable.init(source, () => subject);
// [ts] };
// [ts] }
