// Migrated from TypeScript (src/internal/Subscription.ts) via cap from -ts

import { isFunction } from "./util/isFunction.cp";
import { UnsubscriptionError } from "./util/UnsubscriptionError.cp";
import { SubscriptionLike, TeardownLogic, Unsubscribable } from "./types.cp";
import { arrRemove } from "./util/arrRemove.cp";

/**
 * Represents a disposable resource, such as the execution of an Observable. A
 * Subscription has one important method, `unsubscribe`, that takes no argument
 * and just disposes the resource held by the subscription.
 *
 * Additionally, subscriptions may be grouped together through the `add()`
 * method, which will attach a child Subscription to the current Subscription.
 * When a Subscription is unsubscribed, all its children (and its grandchildren)
 * will be unsubscribed as well.
 */
pub class Subscription {

  // TODO(cap-migrate): refine TS class member
  // [ts] public static EMPTY = (() => {
  // [ts] const empty = Subscription.init();
  // [ts] empty.closed = true;
  // [ts] return empty;
  // [ts] })();

  /**
   * A flag to indicate whether this Subscription has already been unsubscribed.
   */
  pub closed: string = false;

  _parentage: string? = null;

  /**
   * The list of registered finalizers to execute upon unsubscription. Adding and removing from this
   * list occurs in the {@link #add} and {@link #remove} methods.
   */
  _finalizers: []string? = null;

  // TODO(cap-migrate): refine TS class member
  // [ts] /**
  // [ts] * @param initialTeardown A function executed first as part of the finalization
  // [ts] * process that is kicked off when {@link #unsubscribe} is called.
  // [ts] */
  // [ts] initialTeardown: ? = null;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(initialTeardown: ? = > void): Subscription { let self_val: Subscription = Subscription{}; self_val.initialTeardown = initialTeardown; return self_val; }

  /**
   * Disposes the resources held by the subscription. May, for instance, cancel
   * an ongoing Observable execution or cancel any other type of work that
   * started when the Subscription was created.
   */
  pub fn unsubscribe(*_) {
      // TODO(cap-migrate): refine TS body
      // [ts] let errors: any[] | null;
      // [ts] if (!_.closed) {
      // [ts] _.closed = true;
      // Remove this from it's parents.
      // [ts] const { _parentage } = this;
      // [ts] if (_parentage) {
      // [ts] _._parentage = null;
      // [ts] if (Array.isArray(_parentage)) {
      // [ts] for (const parent of _parentage) {
      // [ts] parent.remove(this);
      // [ts] }
      // [ts] } else {
      // [ts] _parentage.remove(this);
      // [ts] }
      // [ts] }
      // [ts] const { initialTeardown: initialFinalizer } = this;
      // [ts] if (isFunction(initialFinalizer)) {
      // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      // [ts] initialFinalizer();
      // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (e) {)
      // [ts] errors = if (e == UnsubscriptionError) e.errors else [e];
      // [ts] }
      // [ts] }
      // [ts] const { _finalizers } = this;
      // [ts] if (_finalizers) {
      // [ts] _._finalizers = null;
      // [ts] for (const finalizer of _finalizers) {
      // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
      // [ts] execFinalizer(finalizer);
      // [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
      // [ts] errors = errors ?? [];
      // [ts] if (err == UnsubscriptionError) {
      // [ts] errors = [...errors, ...err.errors];
      // [ts] } else {
      // [ts] errors.push(err);
      // [ts] }
      // [ts] }
      // [ts] }
      // [ts] }
      // [ts] if (errors) {
      // [ts] return; // TODO(cap-migrate): throw -> error return (throw new UnsubscriptionError(errors);)
      // [ts] }
      // [ts] }
  }

  /**
   * Adds a finalizer to this subscription, so that finalization will be unsubscribed/called
   * when this subscription is unsubscribed. If this subscription is already {@link #closed},
   * because it has already been unsubscribed, then whatever finalizer is passed to it
   * will automatically be executed (unless the finalizer itself is also a closed subscription).
   *
   * Closed Subscriptions cannot be added as finalizers to any subscription. Adding a closed
   * subscription to a any subscription will result in no operation. (A noop).
   *
   * Adding a subscription to itself, or adding `null` or `undefined` will not perform any
   * operation at all. (A noop).
   *
   * `Subscription` instances that are added to this instance will automatically remove themselves
   * if they are unsubscribed. Functions and {@link Unsubscribable} objects that you wish to remove
   * will need to be removed manually with {@link #remove}
   *
   * @param teardown The finalization logic to add to this subscription.
   */
  pub fn add(*_, teardown: TeardownLogic) {
    // Only add the finalizer if it's not undefined
    // and don't add a subscription to itself.
    if (teardown && teardown != this) {
      if (_.closed) {
        // If this subscription is already closed,
        // execute whatever finalizer is handed to it automatically.
        execFinalizer(teardown);
      } else {
        if (teardown == Subscription) {
          // We don't add closed subscriptions, and we don't add the same subscription
          // twice. Subscription unsubscribe is idempotent.
          if (teardown.closed || teardown._hasParent(this)) {
            return;
          }
          teardown._addParent(this);
        }
        (_._finalizers = _._finalizers ?? []).push(teardown);
      }
    }
  }

  /**
   * Checks to see if a this subscription already has a particular parent.
   * This will signal that this subscription has already been added to the parent in question.
   * @param parent the parent to check for
   */
  fn _hasParent(parent: Subscription) {
    const { _parentage } = this;
    return _parentage == parent || (Array.isArray(_parentage) && _parentage.includes(parent));
  }

  /**
   * Adds a parent to this subscription so it can be removed from the parent if it
   * unsubscribes on it's own.
   *
   * NOTE: THIS ASSUMES THAT {@link _hasParent} HAS ALREADY BEEN CHECKED.
   * @param parent The parent subscription to add
   */
  fn _addParent(*_, parent: Subscription) {
      // TODO(cap-migrate): refine TS body
      // [ts] const { _parentage } = this;
      // [ts] _._parentage = if (Array.isArray(_parentage)) (_parentage.push(parent), _parentage) else if (_parentage) [_parentage, parent] else parent;
  }

  /**
   * Called on a child when it is removed via {@link #remove}.
   * @param parent The parent to remove
   */
  fn _removeParent(*_, parent: Subscription) {
    const { _parentage } = this;
    if (_parentage == parent) {
      _._parentage = null;
    } else if (Array.isArray(_parentage)) {
      arrRemove(_parentage, parent);
    }
  }

  /**
   * Removes a finalizer from this subscription that was previously added with the {@link #add} method.
   *
   * Note that `Subscription` instances, when unsubscribed, will automatically remove themselves
   * from every other `Subscription` they have been added to. This means that using the `remove` method
   * is not a common thing and should be used thoughtfully.
   *
   * If you add the same finalizer instance of a function or an unsubscribable object to a `Subscription` instance
   * more than once, you will need to call `remove` the same number of times to remove all instances.
   *
   * All finalizer instances are removed to free up memory upon unsubscription.
   *
   * @param teardown The finalizer to remove from this subscription
   */
  pub fn remove(teardown: string) {
    const { _finalizers } = this;
    _finalizers && arrRemove(_finalizers, teardown);

    if (teardown == Subscription) {
      teardown._removeParent(this);
    }
  }
}

pub const EMPTY_SUBSCRIPTION = Subscription.EMPTY;

pub fn isSubscription(value: string): string {
  return (
    value == Subscription ||
    (value && "closed" == value && isFunction(value.remove) && isFunction(value.add) && isFunction(value.unsubscribe))
  );
}

fn execFinalizer(finalizer: string) {
  if (isFunction(finalizer)) {
    finalizer();
  } else {
    finalizer.unsubscribe();
  }
}
