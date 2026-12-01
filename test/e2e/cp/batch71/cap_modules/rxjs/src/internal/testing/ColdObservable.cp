// Migrated from TypeScript (src/internal/testing/ColdObservable.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subscription } from "../Subscription.cp";
import { Scheduler } from "../Scheduler.cp";
import { TestMessage } from "./TestMessage.cp";
import { SubscriptionLog } from "./SubscriptionLog.cp";
import { SubscriptionLoggable } from "./SubscriptionLoggable.cp";
import { applyMixins } from "../util/applyMixins.cp";
import { Subscriber } from "../Subscriber.cp";
import { observeNotification } from "../Notification.cp";

pub class ColdObservable<T> extends Observable {
  pub subscriptions: []SubscriptionLog = [];
  scheduler: Scheduler;
  // @ts-ignore: Property has no initializer and is not definitely assigned
  logSubscribedFrame: string = "";
  // @ts-ignore: Property has no initializer and is not definitely assigned
  logUnsubscribedFrame: string = "";

  messages: []TestMessage = [];
  pub static fn init(messages: []TestMessage, scheduler: Scheduler): ColdObservable {
      let self_val: ColdObservable = ColdObservable{};
      self_val.messages = messages;
    // [cap-migrate] super(function (this: Observable<T>, subscriber: Subscriber<any>) {
    // [cap-migrate] const observable: ColdObservable<T> = this as any;
    // [cap-migrate] const index = observable.logSubscribedFrame();
    // [cap-migrate] const subscription = new Subscription();
    // [cap-migrate] subscription.add(
    // [cap-migrate] new Subscription(() => {
    // [cap-migrate] observable.logUnsubscribedFrame(index);
    // [cap-migrate] })
    // [cap-migrate] );
    // [cap-migrate] observable.scheduleMessages(subscriber);
    // [cap-migrate] return subscription;
    // [cap-migrate] });
    self_val.scheduler = scheduler;
      return self_val;
  }

  pub fn scheduleMessages(subscriber: Subscriber<string>) {
    const messagesLength = _.messages.length;
    let i = 0;
    while (i < messagesLength) { // [cap-migrate] for-step: i++
      const message = _.messages[i];
      subscriber.add(
        _.scheduler.schedule(
          (state) => {
            const { message: { notification }, subscriber: destination } = state;
            observeNotification(notification, destination);
          },
          message.frame,
          { message, subscriber }
        )
      );
    }
  }
}
applyMixins(ColdObservable, [SubscriptionLoggable]);
