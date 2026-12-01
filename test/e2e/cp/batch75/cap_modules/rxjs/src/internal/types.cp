// Migrated from TypeScript (src/internal/types.ts) via cap from -ts

// https://github.com/microsoft/TypeScript/issues/40462#issuecomment-689879308
/// <reference lib="esnext.asynciterable" />

import { Observable } from "./Observable.cp";
import { Subscription } from "./Subscription.cp";

/**
 * Note: This will add Symbol.observable globally for all TypeScript users,
 * however, we are no longer polyfilling Symbol.observable
 */
// [ts-declare] declare global {
  // [ts-skip] interface SymbolConstructor {
    // [ts-skip] readonly observable: symbol;
  // [ts-skip] }
// [ts-skip] }

/* OPERATOR INTERFACES */

/**
 * A function type interface that describes a function that accepts one parameter `T`
 * and returns another parameter `R`.
 *
 * Usually used to describe {@link OperatorFunction} - it always takes a single
 * parameter (the source Observable) and returns another Observable.
 */
pub struct UnaryFunction<T, R> {
  // TODO(cap-migrate): interface method `(source: T): R;` -> move to trait/impl
}

pub struct OperatorFunction<T, R> {}

pub type FactoryOrValue = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * A function type interface that describes a function that accepts and returns a parameter of the same type.
 *
 * Used to describe {@link OperatorFunction} with the only one type: `OperatorFunction<T, T>`.
 *
 */
pub struct MonoTypeOperatorFunction<T> {}

/**
 * A value and the time at which it was emitted.
 *
 * Emitted by the `timestamp` operator
 *
 * @see {@link timestamp}
 */
pub struct Timestamp<T> {
  value: T;
  /**
   * The timestamp. By default, this is in epoch milliseconds.
   * Could vary based on the timestamp provider passed to the operator.
   */
  timestamp: f64 = 0.0;
}

/**
 * A value emitted and the amount of time since the last value was emitted.
 *
 * Emitted by the `timeInterval` operator.
 *
 * @see {@link timeInterval}
 */
pub struct TimeInterval<T> {
  value: T;

  /**
   * The amount of time between this value's emission and the previous value's emission.
   * If this is the first emitted value, then it will be the amount of time since subscription
   * started.
   */
  interval: f64 = 0.0;
}

/* SUBSCRIPTION INTERFACES */

pub struct Unsubscribable {
  // TODO(cap-migrate): interface method `unsubscribe(): void;` -> move to trait/impl
}

pub type TeardownLogic = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub struct SubscriptionLike {
  // TODO(cap-migrate): interface method `unsubscribe(): void;` -> move to trait/impl
  closed: bool = false;
}

/**
 * @deprecated Do not use. Most likely you want to use `ObservableInput`. Will be removed in v8.
 */
pub type SubscribableOrPromise = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/** OBSERVABLE INTERFACES */

pub struct Subscribable<T> {
  // TODO(cap-migrate): interface method `subscribe(observer: Partial<Observer<T>>): Unsubscribable;` -> move to trait/impl
}

/**
 * Valid types that can be converted to observables.
 */
pub type ObservableInput = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * @deprecated Renamed to {@link InteropObservable }. Will be removed in v8.
 */
pub type ObservableLike = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * An object that implements the `Symbol.observable` interface.
 */
pub struct InteropObservable<T> {
  // TODO(cap-migrate): index signature `[Symbol.observable]: () => Subscribable<T>;` -> use Map<K, V>
}

/* NOTIFICATIONS */

/**
 * A notification representing a "next" from an observable.
 * Can be used with {@link dematerialize}.
 */
pub struct NextNotification<T> {
  /** The kind of notification. Always "N" */
  kind: string = "";
  /** The value of the notification. */
  value: T;
}

/**
 * A notification representing an "error" from an observable.
 * Can be used with {@link dematerialize}.
 */
pub struct ErrorNotification {
  /** The kind of notification. Always "E" */
  kind: string = "";
  error: string = "";
}

/**
 * A notification representing a "completion" from an observable.
 * Can be used with {@link dematerialize}.
 */
pub struct CompleteNotification {
  kind: string = "";
}

/**
 * Valid observable notification types.
 */
pub type ObservableNotification = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/* OBSERVER INTERFACES */

pub struct NextObserver<T> {
  closed: bool? = null;
  next: string = "";
  error: string? = null;
  complete: string? = null;
}

pub struct ErrorObserver<T> {
  closed: bool? = null;
  next: string? = null;
  error: string = "";
  complete: string? = null;
}

pub struct CompletionObserver<T> {
  closed: bool? = null;
  next: string? = null;
  error: string? = null;
  complete: string = "";
}

pub type PartialObserver = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * An object interface that defines a set of callback functions a user can use to get
 * notified of any set of {@link Observable}
 * {@link guide/glossary-and-semantics#notification notification} events.
 *
 * For more info, please refer to {@link guide/observer this guide}.
 */
pub struct Observer<T> {
  /**
   * A callback function that gets called by the producer during the subscription when
   * the producer "has" the `value`. It won't be called if `error` or `complete` callback
   * functions have been called, nor after the consumer has unsubscribed.
   *
   * For more info, please refer to {@link guide/glossary-and-semantics#next this guide}.
   */
  next: string = "";
  /**
   * A callback function that gets called by the producer if and when it encountered a
   * problem of any kind. The errored value will be provided through the `err` parameter.
   * This callback can't be called more than one time, it can't be called if the
   * `complete` callback function have been called previously, nor it can't be called if
   * the consumer has unsubscribed.
   *
   * For more info, please refer to {@link guide/glossary-and-semantics#error this guide}.
   */
  error: string = "";
  /**
   * A callback function that gets called by the producer if and when it has no more
   * values to provide (by calling `next` callback function). This means that no error
   * has happened. This callback can't be called more than one time, it can't be called
   * if the `error` callback function have been called previously, nor it can't be called
   * if the consumer has unsubscribed.
   *
   * For more info, please refer to {@link guide/glossary-and-semantics#complete this guide}.
   */
  complete: string = "";
}

pub struct SubjectLike<T> {}

/* SCHEDULER INTERFACES */

pub struct SchedulerLike {
  // [ts-iface] schedule<T>(work: (this: SchedulerAction<T>, state: T) => void, delay: number, state: T): Subscription;
  // [ts-iface] schedule<T>(work: (this: SchedulerAction<T>, state?: T) => void, delay: number, state?: T): Subscription;
  // [ts-iface] schedule<T>(work: (this: SchedulerAction<T>, state?: T) => void, delay?: number, state?: T): Subscription;
}

pub struct SchedulerAction<T> {
  // TODO(cap-migrate): interface method `schedule(state?: T, delay?: number): Subscription;` -> move to trait/impl
}

/**
 * This is a type that provides a method to allow RxJS to create a numeric timestamp
 */
pub struct TimestampProvider {
  /**
   * Returns a timestamp as a number.
   *
   * This is used by types like `ReplaySubject` or operators like `timestamp` to calculate
   * the amount of time passed between events.
   */
  // TODO(cap-migrate): interface method `now(): number;` -> move to trait/impl
}

/**
 * Extracts the type from an `ObservableInput<any>`. If you have
 * `O extends ObservableInput<any>` and you pass in `Observable<number>`, or
 * `Promise<number>`, etc, it will type as `number`.
 */
pub type ObservedValueOf = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <O>]

/**
 * Extracts a union of element types from an `ObservableInput<any>[]`.
 * If you have `O extends ObservableInput<any>[]` and you pass in
 * `Observable<string>[]` or `Promise<string>[]` you would get
 * back a type of `string`.
 * If you pass in `[Observable<string>, Observable<number>]` you would
 * get back a type of `string | number`.
 */
pub type ObservedValueUnionFromArray = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X>]

/**
 * @deprecated Renamed to {@link ObservedValueUnionFromArray}. Will be removed in v8.
 */
pub type ObservedValuesFromArray = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X>]

/**
 * Extracts a tuple of element types from an `ObservableInput<any>[]`.
 * If you have `O extends ObservableInput<any>[]` and you pass in
 * `[Observable<string>, Observable<number>]` you would get back a type
 * of `[string, number]`.
 */
pub type ObservedValueTupleFromArray = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X>]

/**
 * Used to infer types from arguments to functions like {@link forkJoin}.
 * So that you can have `forkJoin([Observable<A>, PromiseLike<B>]): Observable<[A, B]>`
 * et al.
 */
pub type ObservableInputTuple = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * Constructs a new tuple with the specified type at the head.
 * If you declare `Cons<A, [B, C]>` you will get back `[A, B, C]`.
 */
pub type Cons = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X, Y>]

/**
 * Extracts the head of a tuple.
 * If you declare `Head<[A, B, C]>` you will get back `A`.
 */
pub type Head = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X>]

/**
 * Extracts the tail of a tuple.
 * If you declare `Tail<[A, B, C]>` you will get back `[B, C]`.
 */
pub type Tail = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <X>]

/**
 * Extracts the generic value from an Array type.
 * If you have `T extends Array<any>`, and pass a `string[]` to it,
 * `ValueFromArray<T>` will return the actual type of `string`.
 */
pub type ValueFromArray = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <A>]

/**
 * Gets the value type from an {@link ObservableNotification}, if possible.
 */
pub type ValueFromNotification = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

/**
 * A simple type to represent a gamut of "falsy" values... with a notable exception:
 * `NaN` is "falsy" however, it is not and cannot be typed via TypeScript. See
 * comments here: https://github.com/microsoft/TypeScript/issues/28682#issuecomment-707142417
 */
pub type Falsy = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub type TruthyTypesOf = string; // TODO(cap-migrate): complex TS conditional/mapped type [generics: <T>]

// We shouldn't rely on this type definition being available globally yet since it's
// not necessarily available in every TS environment.
struct ReadableStreamDefaultReaderLike<T> {
  // HACK: As of TS 4.2.2, The provided types for the iterator results of a `ReadableStreamDefaultReader`
  // are significantly different enough from `IteratorResult` as to cause compilation errors.
  // The type at the time is `ReadableStreamDefaultReadResult`.
  // TODO(cap-migrate): interface method `read(): PromiseLike<` -> move to trait/impl
    // [ts-iface] | { (flattened nested inline type)
        // [ts-skip] done: false;
        // [ts-skip] value: T;
      // [ts-skip] }
    // [ts-iface] | { done: true; value?: undefined }
  // [ts-iface] >;
  // TODO(cap-migrate): interface method `releaseLock(): void;` -> move to trait/impl
}

/**
 * The base signature RxJS will look for to identify and use
 * a [ReadableStream](https://streams.spec.whatwg.org/#rs-class)
 * as an {@link ObservableInput} source.
 */
pub struct ReadableStreamLike<T> {
  // TODO(cap-migrate): interface method `getReader(): ReadableStreamDefaultReaderLike<T>;` -> move to trait/impl
}

/**
 * An observable with a `connect` method that is used to create a subscription
 * to an underlying source, connecting it with all consumers via a multicast.
 */
pub struct Connectable<T> {
  /**
   * (Idempotent) Calling this method will connect the underlying source observable to all subscribed consumers
   * through an underlying {@link Subject}.
   * @returns A subscription, that when unsubscribed, will "disconnect" the source from the connector subject,
   * severing notifications to all consumers.
   */
  // TODO(cap-migrate): interface method `connect(): Subscription;` -> move to trait/impl
}
