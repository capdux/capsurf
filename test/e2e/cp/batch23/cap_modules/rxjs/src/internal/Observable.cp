// Migrated from TypeScript (src/internal/Observable.ts) via cap from -ts

import { Operator } from "./Operator.cp";
import { SafeSubscriber, Subscriber } from "./Subscriber.cp";
import { isSubscription, Subscription } from "./Subscription.cp";
import { TeardownLogic, OperatorFunction, Subscribable, Observer } from "./types.cp";
import { observable as Symbol_observable } from "./symbol/observable.cp";
import { pipeFromArray } from "./util/pipe.cp";
import { config } from "./config.cp";
import { isFunction } from "./util/isFunction.cp";
import { errorContext } from "./util/errorContext.cp";

/**
 * A representation of any set of values over any amount of time. This is the most basic building block
 * of RxJS.
 */
pub class Observable<T> {

  /**
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   */
  source: Observable<string>? = null;

  /**
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   */
  operator: Operator<string, T>? = null;

  /**
   * @param subscribe The function that is called when the Observable is
   * initially subscribed to. This function is given a Subscriber, to which new values
   * can be `next`ed, or an `error` method can be called to raise an error, or
   * `complete` can be called to notify of a successful completion.
   */
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(subscribe: this: Observable<T>, subscriber: Subscriber<T>? = > TeardownLogic): Observable {
  // [ts] let self_val: Observable = Observable{};
  // [ts] if (subscribe) {
  // [ts] self_val._subscribe = subscribe;
  // [ts] }
  // [ts] return self_val;
  // [ts] }

  // HACK: Since TypeScript inherits static properties too, we have to
  // fight against TypeScript here so Subject can have a different static create signature
  /**
   * Creates a new Observable by calling the Observable constructor
   * @param subscribe the subscriber function to be passed to the Observable constructor
   * @return A new observable.
   * @deprecated Use `new Observable()` instead. Will be removed in v8.
   */
  // TODO(cap-migrate): refine TS class member
  // [ts] static create: (args) => any = (subscribe) => {
  // [ts] return Observable.init(subscribe);
  // [ts] };

  /**
   * Creates a new Observable, with this Observable instance as the source, and the passed
   * operator defined as the new observable's operator.
   * @param operator the operator defining the operation to take on the observable
   * @return A new observable with the Operator applied.
   * @deprecated Internal implementation detail, do not use directly. Will be made internal in v8.
   * If you have implemented an operator using `lift`, it is recommended that you create an
   * operator by simply returning `new Observable()` directly. See "Creating new operators from
   * scratch" section here: https://rxjs.dev/guide/operators
   */
  pub fn lift<R>(operator: Operator<T, R>? = null): Observable<R> {
    const observable = Observable.init();
    observable.source = this;
    observable.operator = operator;
    return observable;
  }

  // TODO(cap-migrate): refine TS class member
  // [ts] subscribe(observerOrNext?: Partial<Observer<T>> | ((value) => void)): Subscription;
  // TODO(cap-migrate): refine TS class member
  // [ts] /** @deprecated Instead of passing separate callback arguments, use an observer argument. Signatures taking separate callback arguments will be removed in v8. Details: https://rxjs.dev/deprecations/subscribe-arguments */
  // [ts] subscribe(next?: ((value) => void) | null, error?: ((error) => void) | null, complete?: (() => void) | null): Subscription;
  /**
   * Invokes an execution of an Observable and registers Observer handlers for notifications it will emit.
   *
   * <span class="informal">Use it when you have all these Observables, but still nothing is happening.</span>
   *
   * `subscribe` is not a regular operator, but a method that calls Observable's internal `subscribe` function. It
   * might be for example a function that you passed to Observable's constructor, but most of the time it is
   * a library implementation, which defines what will be emitted by an Observable, and when it be will emitted. This means
   * that calling `subscribe` is actually the moment when Observable starts its work, not when it is created, as it is often
   * the thought.
   *
   * Apart from starting the execution of an Observable, this method allows you to listen for values
   * that an Observable emits, as well as for when it completes or errors. You can achieve this in two
   * of the following ways.
   *
   * The first way is creating an object that implements {@link Observer} interface. It should have methods
   * defined by that interface, but note that it should be just a regular JavaScript object, which you can create
   * yourself in any way you want (ES6 class, classic function constructor, object literal etc.). In particular, do
   * not attempt to use any RxJS implementation details to create Observers - you don't need them. Remember also
   * that your object does not have to implement all methods. If you find yourself creating a method that doesn't
   * do anything, you can simply omit it. Note however, if the `error` method is not provided and an error happens,
   * it will be thrown asynchronously. Errors thrown asynchronously cannot be caught using `try`/`catch`. Instead,
   * use the {@link onUnhandledError} configuration option or use a runtime handler (like `window.onerror` or
   * `process.on('error)`) to be notified of unhandled errors. Because of this, it's recommended that you provide
   * an `error` method to avoid missing thrown errors.
   *
   * The second way is to give up on Observer object altogether and simply provide callback functions in place of its methods.
   * This means you can provide three functions as arguments to `subscribe`, where the first function is equivalent
   * of a `next` method, the second of an `error` method and the third of a `complete` method. Just as in case of an Observer,
   * if you do not need to listen for something, you can omit a function by passing `undefined` or `null`,
   * since `subscribe` recognizes these functions by where they were placed in function call. When it comes
   * to the `error` function, as with an Observer, if not provided, errors emitted by an Observable will be thrown asynchronously.
   *
   * You can, however, subscribe with no parameters at all. This may be the case where you're not interested in terminal events
   * and you also handled emissions internally by using operators (e.g. using `tap`).
   *
   * Whichever style of calling `subscribe` you use, in both cases it returns a Subscription object.
   * This object allows you to call `unsubscribe` on it, which in turn will stop the work that an Observable does and will clean
   * up all resources that an Observable used. Note that cancelling a subscription will not call `complete` callback
   * provided to `subscribe` function, which is reserved for a regular completion signal that comes from an Observable.
   *
   * Remember that callbacks provided to `subscribe` are not guaranteed to be called asynchronously.
   * It is an Observable itself that decides when these functions will be called. For example {@link of}
   * by default emits all its values synchronously. Always check documentation for how given Observable
   * will behave when subscribed and if its default behavior can be modified with a `scheduler`.
   *
   * #### Examples
   *
   * Subscribe with an {@link guide/observer Observer}
   *
   * ```ts
   * import { of } from 'rxjs';
   *
   * const sumObserver = {
   *   sum: 0,
   *   next(value) {
   *     console.log('Adding: ' + value);
   *     this.sum = this.sum + value;
   *   },
   *   error() {
   *     // We actually could just remove this method,
   *     // since we do not really care about errors right now.
   *   },
   *   complete() {
   *     console.log('Sum equals: ' + this.sum);
   *   }
   * };
   *
   * of(1, 2, 3) // Synchronously emits 1, 2, 3 and then completes.
   *   .subscribe(sumObserver);
   *
   * // Logs:
   * // 'Adding: 1'
   * // 'Adding: 2'
   * // 'Adding: 3'
   * // 'Sum equals: 6'
   * ```
   *
   * Subscribe with functions ({@link deprecations/subscribe-arguments deprecated})
   *
   * ```ts
   * import { of } from 'rxjs'
   *
   * let sum = 0;
   *
   * of(1, 2, 3).subscribe(
   *   value => {
   *     console.log('Adding: ' + value);
   *     sum = sum + value;
   *   },
   *   undefined,
   *   () => console.log('Sum equals: ' + sum)
   * );
   *
   * // Logs:
   * // 'Adding: 1'
   * // 'Adding: 2'
   * // 'Adding: 3'
   * // 'Sum equals: 6'
   * ```
   *
   * Cancel a subscription
   *
   * ```ts
   * import { interval } from 'rxjs';
   *
   * const subscription = interval(1000).subscribe({
   *   next(num) {
   *     console.log(num)
   *   },
   *   complete() {
   *     // Will not be called, even when cancelling subscription.
   *     console.log('completed!');
   *   }
   * });
   *
   * setTimeout(() => {
   *   subscription.unsubscribe();
   *   console.log('unsubscribed!');
   * }, 2500);
   *
   * // Logs:
   * // 0 after 1s
   * // 1 after 2s
   * // 'unsubscribed!' after 2.5s
   * ```
   *
   * @param observerOrNext Either an {@link Observer} with some or all callback methods,
   * or the `next` handler that is called for each value emitted from the subscribed Observable.
   * @param error A handler for a terminal event resulting from an error. If no error handler is provided,
   * the error will be thrown asynchronously as unhandled.
   * @param complete A handler for a terminal event resulting from successful completion.
   * @return A subscription reference to the registered handlers.
   */
  pub fn subscribe(observerOrNext: string? = null, error: string? = null, complete: string? = null): Subscription {
      // TODO(cap-migrate): refine TS body
      // [ts] const subscriber = if (isSubscriber(observerOrNext)) observerOrNext else SafeSubscriber.init(observerOrNext, error, complete);
      // [ts] errorContext(() => {
      // [ts] const { operator, source } = this;
      // [ts] subscriber.add(
      // [ts] operator ? // We're dealing with a subscription in the
      // operator chain to one of our lifted operators.
      // [ts] operator.call(subscriber, source) : source ? // If `source` has a value, but `operator` does not, something that
      // had intimate knowledge of our API, like our `Subject`, must have
      // set it. We're going to just call `_subscribe` directly.
      // [ts] _._subscribe(subscriber) : // In all other cases, we're likely wrapping a user-provided initializer
      // function, so we need to catch errors and handle them appropriately.
      // [ts] _._trySubscribe(subscriber)
      // [ts] );
      // [ts] });
      // [ts] return subscriber;
  }

  /** @internal */
  fn _trySubscribe(sink: Subscriber<T>): TeardownLogic {
    { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      return _._subscribe(sink);
    } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
      // We don't need to return anything in this case,
      // because it's just going to try to `add()` to a subscription
      // above.
      sink.error(err);
    }
  }

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * Used as a NON-CANCELLABLE means of subscribing to an observable, for use with
  // [ts] * APIs that expect promises, like `async/await`. You cannot unsubscribe from this.
  // [ts] *
  // [ts] * **WARNING**: Only use this with observables you *know* will complete. If the source
  // [ts] * observable does not complete, you will end up with a promise that is hung up, and
  // [ts] * potentially all of the state of an async function hanging out in memory. To avoid
  // [ts] * this situation, look into adding something like {@link timeout}, {@link take},
  // [ts] * {@link takeWhile}, or {@link takeUntil} amongst others.
  // [ts] *
  // [ts] * #### Example
  // [ts] *
  // [ts] * ```ts
  // [ts] * import { interval, take } from 'rxjs';
  // [ts] *
  // [ts] * const source$ = interval(1000).pipe(take(4));
  // [ts] *
  // [ts] * async function getTotal() {
  // [ts] *   let total = 0;
  // [ts] *
  // [ts] *   await source$.forEach(value => {
  // [ts] *     total += value;
  // [ts] *     console.log('observable -> ' + value);
  // [ts] *   });
  // [ts] *
  // [ts] *   return total;
  // [ts] * }
  // [ts] *
  // [ts] * getTotal().then(
  // [ts] *   total => console.log('Total: ' + total)
  // [ts] * );
  // [ts] *
  // [ts] * // Expected:
  // [ts] * // 'observable -> 0'
  // [ts] * // 'observable -> 1'
  // [ts] * // 'observable -> 2'
  // [ts] * // 'observable -> 3'
  // [ts] * // 'Total: 6'
  // [ts] * ```
  // [ts] *
  // [ts] * @param next A handler for each value emitted by the observable.
  // [ts] * @return A promise that either resolves on observable completion or
  // [ts] * rejects with the handled error.
  // [ts] */
  // [ts] forEach(next: (value) => void): Promise<void>;

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * @param next a handler for each value emitted by the observable
  // [ts] * @param promiseCtor a constructor function used to instantiate the Promise
  // [ts] * @return a promise that either resolves on observable completion or
  // [ts] *  rejects with the handled error
  // [ts] * @deprecated Passing a Promise constructor will no longer be available
  // [ts] * in upcoming versions of RxJS. This is because it adds weight to the library, for very
  // [ts] * little benefit. If you need this functionality, it is recommended that you either
  // [ts] * polyfill Promise, or you create an adapter to convert the returned native promise
  // [ts] * to whatever promise implementation you wanted. Will be removed in v8.
  // [ts] */
  // [ts] forEach(next: (value) => void, promiseCtor: PromiseConstructorLike): Promise<void>;

  // TODO(cap-migrate): refine TS function
  // [ts] pub fn forEach(next: value: T = > void, promiseCtor: PromiseConstructorLike? = null) {
  // [ts] promiseCtor = getPromiseCtor(promiseCtor);
  // [ts] return promiseCtor.init((resolve, reject) => {
  // [ts] const subscriber = SafeSubscriber.init({
  // [ts] next: (value) => {
  // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
  // [ts] next(value);
  // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
  // [ts] reject(err);
  // [ts] subscriber.unsubscribe();
  // [ts] }
  // [ts] },
  // [ts] error: reject,
  // [ts] complete: resolve,
  // [ts] });
  // [ts] _.subscribe(subscriber);
  // [ts] });
  // [ts] }

  /** @internal */
  fn _subscribe(subscriber: Subscriber<string>): TeardownLogic {
    return _.source?.subscribe(subscriber);
  }

  /**
   * An interop point defined by the es7-observable spec https://github.com/zenparsing/es-observable
   * @return This instance of the observable.
   */
  // TODO(cap-migrate): index signature `[Symbol_observable]() {` -> use Map<K, V>
    // TODO(cap-migrate): refine TS class member
    // [ts] return this;
  
}

  // TODO(cap-migrate): refine TS statement
  // [ts] /* tslint:disable:max-line-length */
  // [ts] pipe(): Observable<T>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(op1: OperatorFunction<T, A>): Observable<A>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(op1: OperatorFunction<T, A>, op2: OperatorFunction<A, B>): Observable<B>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(op1: OperatorFunction<T, A>, op2: OperatorFunction<A, B>, op3: OperatorFunction<B, C>): Observable<C>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>
  // [ts] ): Observable<D>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>
  // [ts] ): Observable<E>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>,
  // [ts] op6: OperatorFunction<E, F>
  // [ts] ): Observable<F>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>,
  // [ts] op6: OperatorFunction<E, F>,
  // [ts] op7: OperatorFunction<F, G>
  // [ts] ): Observable<G>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>,
  // [ts] op6: OperatorFunction<E, F>,
  // [ts] op7: OperatorFunction<F, G>,
  // [ts] op8: OperatorFunction<G, H>
  // [ts] ): Observable<H>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>,
  // [ts] op6: OperatorFunction<E, F>,
  // [ts] op7: OperatorFunction<F, G>,
  // [ts] op8: OperatorFunction<G, H>,
  // [ts] op9: OperatorFunction<H, I>
  // [ts] ): Observable<I>;
  // TODO(cap-migrate): refine TS statement
  // [ts] pipe(
  // [ts] op1: OperatorFunction<T, A>,
  // [ts] op2: OperatorFunction<A, B>,
  // [ts] op3: OperatorFunction<B, C>,
  // [ts] op4: OperatorFunction<C, D>,
  // [ts] op5: OperatorFunction<D, E>,
  // [ts] op6: OperatorFunction<E, F>,
  // [ts] op7: OperatorFunction<F, G>,
  // [ts] op8: OperatorFunction<G, H>,
  // [ts] op9: OperatorFunction<H, I>,
  // [ts] ...operations: OperatorFunction<any, any>[]
  // [ts] ): Observable<unknown>;
  /* tslint:enable:max-line-length */

  // TODO(cap-migrate): refine TS statement
  // [ts] /**
  // [ts] * Used to stitch together functional operators into a chain.
  // [ts] *
  // [ts] * ## Example
  // [ts] *
  // [ts] * ```ts
  // [ts] * import { interval, filter, map, scan } from 'rxjs';
  // [ts] *
  // [ts] * interval(1000)
  // [ts] *   .pipe(
  // [ts] *     filter(x => x % 2 === 0),
  // [ts] *     map(x => x + x),
  // [ts] *     scan((acc, x) => acc + x)
  // [ts] *   )
  // [ts] *   .subscribe(x => console.log(x));
  // [ts] * ```
  // [ts] *
  // [ts] * @return The Observable result of all the operators having been called
  // [ts] * in the order they were passed in.
  // [ts] */
  // [ts] pipe(...operations: OperatorFunction<any, any>[]): Observable<any> {
  // [ts] return pipeFromArray(operations)(this);
  // [ts] }

  // TODO(cap-migrate): refine TS statement
  // [ts] /* tslint:disable:max-line-length */
  // [ts] /** @deprecated Replaced with {@link firstValueFrom} and {@link lastValueFrom}. Will be removed in v8. Details: https://rxjs.dev/deprecations/to-promise */
  // [ts] toPromise(): Promise<T | null>;
  // TODO(cap-migrate): refine TS statement
  // [ts] /** @deprecated Replaced with {@link firstValueFrom} and {@link lastValueFrom}. Will be removed in v8. Details: https://rxjs.dev/deprecations/to-promise */
  // [ts] toPromise(PromiseCtor: @typeName(Promise)): Promise<T | null>;
  // TODO(cap-migrate): refine TS statement
  // [ts] /** @deprecated Replaced with {@link firstValueFrom} and {@link lastValueFrom}. Will be removed in v8. Details: https://rxjs.dev/deprecations/to-promise */
  // [ts] toPromise(PromiseCtor: PromiseConstructorLike): Promise<T | null>;
  /* tslint:enable:max-line-length */

  // TODO(cap-migrate): refine TS statement
  // [ts] /**
  // [ts] * Subscribe to this Observable and get a Promise resolving on
  // [ts] * `complete` with the last emission (if any).
  // [ts] *
  // [ts] * **WARNING**: Only use this with observables you *know* will complete. If the source
  // [ts] * observable does not complete, you will end up with a promise that is hung up, and
  // [ts] * potentially all of the state of an async function hanging out in memory. To avoid
  // [ts] * this situation, look into adding something like {@link timeout}, {@link take},
  // [ts] * {@link takeWhile}, or {@link takeUntil} amongst others.
  // [ts] *
  // [ts] * @param [promiseCtor] a constructor function used to instantiate
  // [ts] * the Promise
  // [ts] * @return A Promise that resolves with the last value emit, or
  // [ts] * rejects on an error. If there were no emissions, Promise
  // [ts] * resolves with undefined.
  // [ts] * @deprecated Replaced with {@link firstValueFrom} and {@link lastValueFrom}. Will be removed in v8. Details: https://rxjs.dev/deprecations/to-promise
  // [ts] */
  // [ts] toPromise(promiseCtor?: PromiseConstructorLike): Promise<T | null> {
  // [ts] promiseCtor = getPromiseCtor(promiseCtor);
  // [ts] return promiseCtor.init((resolve, reject) => {
  // [ts] let value: T | null;
  // [ts] _.subscribe(
  // [ts] (x) => (value = x),
  // [ts] (err) => reject(err),
  // [ts] () => resolve(value)
  // [ts] );
  // [ts] });
  // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

/**
 * Decides between a passed promise constructor from consuming code,
 * A default configured promise constructor, and the native promise
 * constructor and returns it. If nothing can be found, it will throw
 * an error.
 * @param promiseCtor The optional promise constructor to passed by consuming code
 */
fn getPromiseCtor(promiseCtor: PromiseConstructorLike?) {
  return promiseCtor ?? config.Promise ?? Promise;
}

fn isObserver<T>(value: string): string {
  return value && isFunction(value.next) && isFunction(value.error) && isFunction(value.complete);
}

fn isSubscriber<T>(value: string): string {
  return (value && value == Subscriber) || (isObserver(value) && isSubscription(value));
}
