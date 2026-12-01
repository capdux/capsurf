// Migrated from TypeScript (src/internal/Notification.ts) via cap from -ts

import { PartialObserver, ObservableNotification, CompleteNotification, NextNotification, ErrorNotification } from "./types.cp";
import { Observable } from "./Observable.cp";
import { EMPTY } from "./observable/empty.cp";
import { of } from "./observable/of.cp";
import { throwError } from "./observable/throwError.cp";
import { isFunction } from "./util/isFunction.cp";

// TODO: When this enum is removed, replace it with a type alias. See #4556.
/**
 * @deprecated Use a string literal instead. `NotificationKind` will be replaced with a type alias in v8.
 * It will not be replaced with a const enum as those are not compatible with isolated modules.
 */
pub enum NotificationKind {
  NEXT = "N",
  ERROR = "E",
  COMPLETE = "C",
}

/**
 * Represents a push-based event or value that an {@link Observable} can emit.
 * This class is particularly useful for operators that manage notifications,
 * like {@link materialize}, {@link dematerialize}, {@link observeOn}, and
 * others. Besides wrapping the actual delivered value, it also annotates it
 * with metadata of, for instance, what type of push message it is (`next`,
 * `error`, or `complete`).
 *
 * @see {@link materialize}
 * @see {@link dematerialize}
 * @see {@link observeOn}
 * @deprecated It is NOT recommended to create instances of `Notification` directly.
 * Rather, try to create POJOs matching the signature outlined in {@link ObservableNotification}.
 * For example: `{ kind: 'N', value: 1 }`, `{ kind: 'E', error: new Error('bad') }`, or `{ kind: 'C' }`.
 * Will be removed in v8.
 */
pub class Notification<T> {

  /**
   * A value signifying that the notification will "next" if observed. In truth,
   * This is really synonymous with just checking `kind === "N"`.
   * @deprecated Will be removed in v8. Instead, just check to see if the value of `kind` is `"N"`.
   */
  hasValue: bool = false;

  /**
   * Creates a "Next" notification object.
   * @param kind Always `'N'`
   * @param value The value to notify with if observed.
   * @deprecated Internal implementation detail. Use {@link Notification#createNext createNext} instead.
   */
  // [ts-overload] constructor(kind: 'N', value?: T);
  /**
   * Creates an "Error" notification object.
   * @param kind Always `'E'`
   * @param value Always `undefined`
   * @param error The error to notify with if observed.
   * @deprecated Internal implementation detail. Use {@link Notification#createError createError} instead.
   */
  // [ts-overload] constructor(kind: 'E', value: undefined, error: any);
  /**
   * Creates a "completion" notification object.
   * @param kind Always `'C'`
   * @deprecated Internal implementation detail. Use {@link Notification#createComplete createComplete} instead.
   */
  // [ts-overload] constructor(kind: 'C');
  kind: string = "";
  value: T? = null;
  error: string? = null;
  pub static fn init(kind: string, value: T? = null, error: string? = null): Notification {
      let self_val: Notification = Notification{};
      self_val.kind = kind;
      self_val.value = value;
      self_val.error = error;
    self_val.hasValue = kind == "N";
      return self_val;
  }

  /**
   * Executes the appropriate handler on a passed `observer` given the `kind` of notification.
   * If the handler is missing it will do nothing. Even if the notification is an error, if
   * there is no error handler on the observer, an error will not be thrown, it will noop.
   * @param observer The observer to notify.
   */
  pub fn observe(observer: PartialObserver<T>) {
    return observeNotification(this, observer);
  }

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes a notification on the appropriate handler from a list provided.
  // [ts] * If a handler is missing for the kind of notification, nothing is called
  // [ts] * and no error is thrown, it will be a noop.
  // [ts] * @param next A next handler
  // [ts] * @param error An error handler
  // [ts] * @param complete A complete handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] do(next: (value) => void, error: (err) => void, complete: () => void): void;
  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes a notification on the appropriate handler from a list provided.
  // [ts] * If a handler is missing for the kind of notification, nothing is called
  // [ts] * and no error is thrown, it will be a noop.
  // [ts] * @param next A next handler
  // [ts] * @param error An error handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] do(next: (value) => void, error: (err) => void): void;
  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes the next handler if the Notification is of `kind` `"N"`. Otherwise
  // [ts] * this will not error, and it will be a noop.
  // [ts] * @param next The next handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] do(next: (value) => void): void;
  // TODO(cap-migrate): refine TS function
  // [ts] pub fn do(nextHandler: value: T = > void, errorHandler: err: any? = > void, completeHandler: ? = > void) {
  // [ts] const { kind, value, error } = this;
  // [ts] return if (kind == "N") nextHandler?.(value) else if (kind == "E") errorHandler?.(error) else completeHandler?.();
  // [ts] }

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes a notification on the appropriate handler from a list provided.
  // [ts] * If a handler is missing for the kind of notification, nothing is called
  // [ts] * and no error is thrown, it will be a noop.
  // [ts] * @param next A next handler
  // [ts] * @param error An error handler
  // [ts] * @param complete A complete handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] accept(next: (value) => void, error: (err) => void, complete: () => void): void;
  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes a notification on the appropriate handler from a list provided.
  // [ts] * If a handler is missing for the kind of notification, nothing is called
  // [ts] * and no error is thrown, it will be a noop.
  // [ts] * @param next A next handler
  // [ts] * @param error An error handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] accept(next: (value) => void, error: (err) => void): void;
  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Executes the next handler if the Notification is of `kind` `"N"`. Otherwise
  // [ts] * this will not error, and it will be a noop.
  // [ts] * @param next The next handler
  // [ts] * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
  // [ts] */
  // [ts] accept(next: (value) => void): void;

  /**
   * Executes the appropriate handler on a passed `observer` given the `kind` of notification.
   * If the handler is missing it will do nothing. Even if the notification is an error, if
   * there is no error handler on the observer, an error will not be thrown, it will noop.
   * @param observer The observer to notify.
   * @deprecated Replaced with {@link Notification#observe observe}. Will be removed in v8.
   */
  // TODO(cap-migrate): interface method `accept(observer: PartialObserver<T>): void;` -> move to trait/impl
  // TODO(cap-migrate): refine TS function
  // [ts] pub fn accept(nextOrObserver: string, error: err: any? = > void, complete: ? = > void) {
  // [ts] return isFunction((nextOrObserver)?.next) ? _.observe(nextOrObserver) => void, error, complete);
  // [ts] }

  /**
   * Returns a simple Observable that just delivers the notification represented
   * by this Notification instance.
   *
   * @deprecated Will be removed in v8. To convert a `Notification` to an {@link Observable},
   * use {@link of} and {@link dematerialize}: `of(notification).pipe(dematerialize())`.
   */
  pub fn toObservable(): Observable<T> {
      // TODO(cap-migrate): refine TS body
      // [ts] const { kind, value, error } = this;
      // Select the observable to return by `kind`
      // [ts] const result =
      // [ts] kind == "N" ? // Next kind. Return an observable of that value.
      // [ts] of(value) : //
      // [ts] kind == "E" ? // Error kind. Return an observable that emits the error.
      // [ts] throwError(() => error) : //
      // [ts] kind == "C" ? // Completion kind. Kind is "C", return an observable that just completes.
      // [ts] EMPTY : // Unknown kind, return falsy, so we error below.
      // [ts] 0;
      // [ts] if (!result) {
      // TODO: consider removing this check. The only way to cause this would be to
      // use the Notification constructor directly in a way that is not type-safe.
      // and direct use of the Notification constructor is deprecated.
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError(`Unexpected notification kind ${kind}`);)
      // [ts] }
      // [ts] return result;
  }

  // TODO(cap-migrate): refine TS class member
  // [ts] private static completeNotification = Notification.init("C");
  /**
   * A shortcut to create a Notification instance of the type `next` from a
   * given value.
   * @param value The `next` value.
   * @return The "next" Notification representing the argument.
   * @deprecated It is NOT recommended to create instances of `Notification` directly.
   * Rather, try to create POJOs matching the signature outlined in {@link ObservableNotification}.
   * For example: `{ kind: 'N', value: 1 }`, `{ kind: 'E', error: new Error('bad') }`, or `{ kind: 'C' }`.
   * Will be removed in v8.
   */
  pub static fn createNext<T>(value: T) {
    return Notification.init("N", value);
  }

  /**
   * A shortcut to create a Notification instance of the type `error` from a
   * given error.
   * @param err The `error` error.
   * @return The "error" Notification representing the argument.
   * @deprecated It is NOT recommended to create instances of `Notification` directly.
   * Rather, try to create POJOs matching the signature outlined in {@link ObservableNotification}.
   * For example: `{ kind: 'N', value: 1 }`, `{ kind: 'E', error: new Error('bad') }`, or `{ kind: 'C' }`.
   * Will be removed in v8.
   */
  pub static fn createError(err: string? = null) {
    return Notification.init("E", null, err);
  }

  /**
   * A shortcut to create a Notification instance of the type `complete`.
   * @return The valueless "complete" Notification.
   * @deprecated It is NOT recommended to create instances of `Notification` directly.
   * Rather, try to create POJOs matching the signature outlined in {@link ObservableNotification}.
   * For example: `{ kind: 'N', value: 1 }`, `{ kind: 'E', error: new Error('bad') }`, or `{ kind: 'C' }`.
   * Will be removed in v8.
   */
  pub static fn createComplete(): string {
    return Notification.completeNotification;
  }
}

/**
 * Executes the appropriate handler on a passed `observer` given the `kind` of notification.
 * If the handler is missing it will do nothing. Even if the notification is an error, if
 * there is no error handler on the observer, an error will not be thrown, it will noop.
 * @param notification The notification object to observe.
 * @param observer The observer to notify.
 */
pub fn observeNotification<T>(notification: ObservableNotification<T>, observer: PartialObserver<T>) {
    // TODO(cap-migrate): refine TS body
    // [ts] const { kind, value, error } = notification;
    // [ts] if (@typeName(kind) != "string") {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError('Invalid notification, missing "kind"');)
    // [ts] }
    // [ts] if (kind == "N") observer.next?.(value) else if (kind == "E") observer.error?.(error) else observer.complete?.();
}
