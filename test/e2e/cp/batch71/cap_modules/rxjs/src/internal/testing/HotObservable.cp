// Migrated from TypeScript (src/internal/testing/HotObservable.ts) via cap from -ts

import { Subject } from "../Subject.cp";
import { Subscriber } from "../Subscriber.cp";
import { Subscription } from "../Subscription.cp";
import { Scheduler } from "../Scheduler.cp";
import { TestMessage } from "./TestMessage.cp";
import { SubscriptionLog } from "./SubscriptionLog.cp";
import { SubscriptionLoggable } from "./SubscriptionLoggable.cp";
import { applyMixins } from "../util/applyMixins.cp";
import { observeNotification } from "../Notification.cp";

pub class HotObservable<T> extends Subject {

  pub subscriptions: []SubscriptionLog = [];
  scheduler: Scheduler;
  // @ts-ignore: Property has no initializer and is not definitely assigned
  logSubscribedFrame: string = "";
  // @ts-ignore: Property has no initializer and is not definitely assigned
  logUnsubscribedFrame: string = "";

  messages: []TestMessage = [];
  pub static fn init(messages: []TestMessage, scheduler: Scheduler): HotObservable {
      let self_val: HotObservable = HotObservable{};
      self_val.messages = messages;
    // [cap-migrate] super();
    self_val.scheduler = scheduler;
      return self_val;
  }

  /** @internal */
  fn _subscribe(subscriber: Subscriber<string>): Subscription {
    const subject: HotObservable<T> = this;
    const index = subject.logSubscribedFrame();
    const subscription = Subscription.init();
    subscription.add(
      Subscription.init(() => {
        subject.logUnsubscribedFrame(index);
      })
    );
    subscription.add(super._subscribe(subscriber));
    return subscription;
  }

  pub fn setup() {
      // TODO(cap-migrate): refine TS body
      // [ts] const subject = this;
      // [ts] const messagesLength = subject.messages.length;
      // [ts] /* tslint:disable:no-var-keyword */
      // [ts] let i = 0;
      // [ts] while (i < messagesLength) { // [cap-migrate] for-step: i++
      // [ts] (() => {
      // [ts] const { notification, frame } = subject.messages[i];
      // [ts] /* tslint:enable */
      // [ts] subject.scheduler.schedule(() => {
      // [ts] observeNotification(notification, subject);
      // [ts] }, frame);
      // [ts] })();
      // [ts] }
  }
}
applyMixins(HotObservable, [SubscriptionLoggable]);
