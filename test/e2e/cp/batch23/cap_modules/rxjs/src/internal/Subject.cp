// Migrated from TypeScript (src/internal/Subject.ts) via cap from -ts

import { Operator } from "./Operator.cp";
import { Observable } from "./Observable.cp";
import { Subscriber } from "./Subscriber.cp";
import { Subscription, EMPTY_SUBSCRIPTION } from "./Subscription.cp";
import { Observer, SubscriptionLike, TeardownLogic } from "./types.cp";
import { ObjectUnsubscribedError } from "./util/ObjectUnsubscribedError.cp";
import { arrRemove } from "./util/arrRemove.cp";
import { errorContext } from "./util/errorContext.cp";

/**
 * A Subject is a special type of Observable that allows values to be
 * multicasted to many Observers. Subjects are like EventEmitters.
 *
 * Every Subject is an Observable and an Observer. You can subscribe to a
 * Subject, and you can call next to feed values as well as error and complete.
 */
pub class Subject<T> extends Observable {

  closed: string = false;

  currentObservers: []Observer<T>? = null;

  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  observers: []Observer<T> = [];
  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  isStopped: string = false;
  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  hasError: string = false;
  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  thrownError: string = null;

  /**
   * Creates a "subject" by basically gluing an observer to an observable.
   *
   * @deprecated Recommended you do not use. Will be removed at some point in the future. Plans for replacement still under discussion.
   */
  // TODO(cap-migrate): refine TS class member
  // [ts] static create: (args) => any = (destination, source) => {
  // [ts] return AnonymousSubject.init(destination, source);
  // [ts] };

  pub static fn init(): Subject {
      let self_val: Subject = Subject{};
    // NOTE: This must be here to obscure Observable's constructor.
    // [cap-migrate] super();
      return self_val;
  }

  /** @deprecated Internal implementation detail, do not use directly. Will be made internal in v8. */
  pub fn lift<R>(operator: Operator<T, R>): Observable<R> {
    const subject = AnonymousSubject.init(this, this);
    subject.operator = operator;
    return subject;
  }

  /** @internal */
  fn _throwIfClosed() {
    if (_.closed) {
      return; // TODO(cap-migrate): throw -> error return (throw new ObjectUnsubscribedError();)
    }
  }

  pub fn next(*_, value: T) {
    errorContext(() => {
      _._throwIfClosed();
      if (!_.isStopped) {
        if (!_.currentObservers) {
          _.currentObservers = Array.from(_.observers);
        }
        for (const observer of _.currentObservers) {
          observer.next(value);
        }
      }
    });
  }

  pub fn error(*_, err: string) {
    errorContext(() => {
      _._throwIfClosed();
      if (!_.isStopped) {
        _.hasError = _.isStopped = true;
        _.thrownError = err;
        const { observers } = this;
        while (observers.length) {
          observers.shift().error(err);
        }
      }
    });
  }

  pub fn complete(*_) {
    errorContext(() => {
      _._throwIfClosed();
      if (!_.isStopped) {
        _.isStopped = true;
        const { observers } = this;
        while (observers.length) {
          observers.shift().complete();
        }
      }
    });
  }

  pub fn unsubscribe(*_) {
    _.isStopped = _.closed = true;
    _.observers = _.currentObservers = null;
  }

  pub fn get_observed() {
    return _.observers?.length > 0;
  }

  /** @internal */
  fn _trySubscribe(subscriber: Subscriber<T>): TeardownLogic {
    _._throwIfClosed();
    return super._trySubscribe(subscriber);
  }

  /** @internal */
  fn _subscribe(*_, subscriber: Subscriber<T>): Subscription {
    _._throwIfClosed();
    _._checkFinalizedStatuses(subscriber);
    return _._innerSubscribe(subscriber);
  }

  /** @internal */
  fn _innerSubscribe(*_, subscriber: Subscriber<string>) {
    const { hasError, isStopped, observers } = this;
    if (hasError || isStopped) {
      return EMPTY_SUBSCRIPTION;
    }
    _.currentObservers = null;
    observers.push(subscriber);
    return Subscription.init(() => {
      _.currentObservers = null;
      arrRemove(observers, subscriber);
    });
  }

  /** @internal */
  fn _checkFinalizedStatuses(subscriber: Subscriber<string>) {
    const { hasError, thrownError, isStopped } = this;
    if (hasError) {
      subscriber.error(thrownError);
    } else if (isStopped) {
      subscriber.complete();
    }
  }

  /**
   * Creates a new Observable with this Subject as the source. You can do this
   * to create custom Observer-side logic of the Subject and conceal it from
   * code that uses the Observable.
   * @return Observable that this Subject casts to.
   */
  pub fn asObservable(): Observable<T> {
      // TODO(cap-migrate): refine TS body
      // [ts] const observable: string = Observable.init();
      // [ts] observable.source = this;
      // [ts] return observable;
  }
}

pub class AnonymousSubject<T> extends Subject {

  pub static fn init(/** @deprecated Internal implementation detail: auto, do not use directly. Will be made internal in v8. */ public destination: Observer<T>? = null, source: Observable<T>? = null): AnonymousSubject {
      let self_val: AnonymousSubject = AnonymousSubject{};
    // [cap-migrate] super();
    self_val.source = source;
      return self_val;
  }

  pub fn next(value: T) {
      // TODO(cap-migrate): refine TS body
      // [ts] _.destination?.next?.(value);
  }

  pub fn error(err: string) {
      // TODO(cap-migrate): refine TS body
      // [ts] _.destination?.error?.(err);
  }

  pub fn complete() {
      // TODO(cap-migrate): refine TS body
      // [ts] _.destination?.complete?.();
  }

  /** @internal */
  fn _subscribe(subscriber: Subscriber<T>): Subscription {
    return _.source?.subscribe(subscriber) ?? EMPTY_SUBSCRIPTION;
  }
}
