// Migrated from TypeScript (src/internal/Subscriber.ts) via cap from -ts

import { isFunction } from "./util/isFunction.cp";
import { Observer, ObservableNotification } from "./types.cp";
import { isSubscription, Subscription } from "./Subscription.cp";
import { config } from "./config.cp";
import { reportUnhandledError } from "./util/reportUnhandledError.cp";
import { noop } from "./util/noop.cp";
import { nextNotification, errorNotification, COMPLETE_NOTIFICATION } from "./NotificationFactories.cp";
import { timeoutProvider } from "./scheduler/timeoutProvider.cp";
import { captureError } from "./util/errorContext.cp";

/**
 * Implements the {@link Observer} interface and extends the
 * {@link Subscription} class. While the {@link Observer} is the public API for
 * consuming the values of an {@link Observable}, all Observers get converted to
 * a Subscriber, in order to provide Subscription-like capabilities such as
 * `unsubscribe`. Subscriber is a common type in RxJS, and crucial for
 * implementing operators, but it is rarely used as a public API.
 */
pub class Subscriber<T> extends Subscription {

  /**
   * A static factory for a Subscriber, given a (potentially partial) definition
   * of an Observer.
   * @param next The `next` callback of an Observer.
   * @param error The `error` callback of an
   * Observer.
   * @param complete The `complete` callback of an
   * Observer.
   * @return A Subscriber wrapping the (partially defined)
   * Observer represented by the given arguments.
   * @deprecated Do not use. Will be removed in v8. There is no replacement for this
   * method, and there is no reason to be creating instances of `Subscriber` directly.
   * If you have a specific use case, please file an issue.
   */
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn create<T>(next: x?: T? = > void, error: e?: any? = > void, complete: ? = > void): Subscriber<T> {
  // [ts] return SafeSubscriber.init(next, error, complete);
  // [ts] }

  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  isStopped: bool = false;
  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  destination: string = "";
    // TODO(cap-migrate): interface method `super();` -> move to trait/impl
    // TODO(cap-migrate): interface method `if (destination) {` -> move to trait/impl
      // TODO(cap-migrate): refine TS class member
      // [ts] _.destination = destination;
      // Automatically chain subscriptions together here.
      // if destination is a Subscription, then it is a Subscriber.
      // TODO(cap-migrate): interface method `if (isSubscription(destination)) {` -> move to trait/impl
        // TODO(cap-migrate): interface method `destination.add(this);` -> move to trait/impl
      
}
    // TODO(cap-migrate): refine TS statement
    // [ts] } else {
    // [ts] _.destination = EMPTY_OBSERVER;
    // TODO(cap-migrate): refine TS statement
    // [ts] }
  // TODO(cap-migrate): refine TS statement
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] /**
  // [ts] * The {@link Observer} callback to receive notifications of type `next` from
  // [ts] * the Observable, with a value. The Observable may call this method 0 or more
  // [ts] * times.
  // [ts] * @param value The `next` value.
  // [ts] */
  // [ts] next(value: T): void {
  // [ts] if (_.isStopped) {
  // [ts] handleStoppedNotification(nextNotification(value), this);
  // [ts] } else {
  // [ts] _._next(value);
  // [ts] }
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] /**
  // [ts] * The {@link Observer} callback to receive notifications of type `error` from
  // [ts] * the Observable, with an attached `Error`. Notifies the Observer that
  // [ts] * the Observable has experienced an error condition.
  // [ts] * @param err The `error` exception.
  // [ts] */
  // [ts] error(err?: any): void {
  // [ts] if (_.isStopped) {
  // [ts] handleStoppedNotification(errorNotification(err), this);
  // [ts] } else {
  // [ts] _.isStopped = true;
  // [ts] _._error(err);
  // [ts] }
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] /**
  // [ts] * The {@link Observer} callback to receive a valueless notification of type
  // [ts] * `complete` from the Observable. Notifies the Observer that the Observable
  // [ts] * has finished sending push-based notifications.
  // [ts] */
  // [ts] complete(): void {
  // [ts] if (_.isStopped) {
  // [ts] handleStoppedNotification(COMPLETE_NOTIFICATION, this);
  // [ts] } else {
  // [ts] _.isStopped = true;
  // [ts] _._complete();
  // [ts] }
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] unsubscribe(): void {
  // [ts] if (!_.closed) {
  // [ts] _.isStopped = true;
  // [ts] super.unsubscribe();
  // [ts] _.destination = null;
  // [ts] }
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] protected _next(value: T): void {
  // [ts] _.destination.next(value);
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] protected _error(err: any): void {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] _.destination.error(err);
  // [ts] } { // TODO(cap-migrate): replace finally with CP defer
  // [ts] _.unsubscribe();
  // [ts] }
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] protected _complete(): void {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] _.destination.complete();
  // [ts] } { // TODO(cap-migrate): replace finally with CP defer
  // [ts] _.unsubscribe();
  // [ts] }
  // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

/**
 * This bind is captured here because we want to be able to have
 * compatibility with monoid libraries that tend to use a method named
 * `bind`. In particular, a library called Monio requires this.
 */
const _bind = Function.prototype.bind;

fn bind<Fn>(fn: Fn, thisArg: string): Fn {
    // TODO(cap-migrate): refine TS body
    // [ts] return _bind.call(fn, thisArg);
}

/**
 * Internal optimization only, DO NOT EXPOSE.
 * @internal
 */
class ConsumerObserver<T> {

  partialObserver: Observer<T>;
  pub static fn init(partialObserver: Observer<T>): ConsumerObserver { let self_val: ConsumerObserver = ConsumerObserver{}; self_val.partialObserver = partialObserver; return self_val; }

  pub fn next(value: T) {
    const { partialObserver } = this;
    if (partialObserver.next) {
      { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        partialObserver.next(value);
      } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
        handleUnhandledError(error);
      }
    }
  }

  pub fn error(err: string) {
    const { partialObserver } = this;
    if (partialObserver.error) {
      { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        partialObserver.error(err);
      } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
        handleUnhandledError(error);
      }
    } else {
      handleUnhandledError(err);
    }
  }

  pub fn complete() {
      // TODO(cap-migrate): refine TS body
      // [ts] const { partialObserver } = this;
      // [ts] if (partialObserver.complete) {
      // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      // [ts] partialObserver.complete();
      // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (error) {)
      // [ts] handleUnhandledError(error);
      // [ts] }
      // [ts] }
  }
}

pub class SafeSubscriber<T> extends Subscriber {

  pub static fn init(observerOrNext: string? = null, error: string? = null, complete: string? = null): SafeSubscriber {
      // TODO(cap-migrate): refine TS body
      // [ts] let self_val: SafeSubscriber = SafeSubscriber{};
      // [cap-migrate] super();
      // [ts] let partialObserver: Partial<Observer<T>>;
      // [ts] if (isFunction(observerOrNext) || !observerOrNext) {
      // The first argument is a function, not an observer. The next
      // two arguments *could* be observers, or they could be empty.
      // [ts] partialObserver = {
      // [ts] next: (observerOrNext ?? null)> void) | null,
      // [ts] error: error ?? null,
      // [ts] complete: complete ?? null,
      // [ts] };
      // [ts] } else {
      // The first argument is a partial observer.
      // [ts] let context: any;
      // [ts] if (this && config.useDeprecatedNextContext) {
      // This is a deprecated path that made `this.unsubscribe()` available in
      // next handler functions passed to subscribe. This only exists behind a flag
      // now, as it is *very* slow.
      // [ts] context = Object.create(observerOrNext);
      // [ts] context.unsubscribe = () => self_val.unsubscribe();
      // [ts] partialObserver = {
      // [ts] next: observerOrNext.next && bind(observerOrNext.next, context),
      // [ts] error: observerOrNext.error && bind(observerOrNext.error, context),
      // [ts] complete: observerOrNext.complete && bind(observerOrNext.complete, context),
      // [ts] };
      // [ts] } else {
      // The "normal" path. Just use the partial observer directly.
      // [ts] partialObserver = observerOrNext;
      // [ts] }
      // [ts] }
      // Wrap the partial observer to ensure it's a full observer, and
      // make sure proper error handling is accounted for.
      // [ts] self_val.destination = ConsumerObserver.init(partialObserver);
      // [ts] return self_val;
  }
}

fn handleUnhandledError(error: string) {
  if (config.useDeprecatedSynchronousErrorHandling) {
    captureError(error);
  } else {
    // Ideal path, we report this as an unhandled error,
    // which is thrown on a new call stack.
    reportUnhandledError(error);
  }
}

/**
 * An error handler used when no error handler was supplied
 * to the SafeSubscriber -- meaning no error handler was supplied
 * do the `subscribe` call on our observable.
 * @param err The error to handle
 */
fn defaultErrorHandler(err: string) {
  return; // TODO(cap-migrate): throw -> error return (throw err;)
}

/**
 * A handler for notifications that cannot be sent to a stopped subscriber.
 * @param notification The notification being sent.
 * @param subscriber The stopped subscriber.
 */
fn handleStoppedNotification(notification: ObservableNotification<string>, subscriber: Subscriber<string>) {
  const { onStoppedNotification } = config;
  onStoppedNotification && timeoutProvider.setTimeout(() => onStoppedNotification(notification, subscriber));
}

/**
 * The observer used as a stub for subscriptions where the user did not
 * pass any arguments to `subscribe`. Comes with the default error handling
 * behavior.
 */
pub const EMPTY_OBSERVER = {
  closed: true,
  next: noop,
  error: defaultErrorHandler,
  complete: noop,
};
