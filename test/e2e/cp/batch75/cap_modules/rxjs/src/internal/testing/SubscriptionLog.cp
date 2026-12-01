// Migrated from TypeScript (src/internal/testing/SubscriptionLog.ts) via cap from -ts

pub class SubscriptionLog {
  subscribedFrame: f64 = 0.0;
  unsubscribedFrame: f64 = 0.0;
  pub static fn init(subscribedFrame: f64, unsubscribedFrame: f64 = Infinity): SubscriptionLog {
      let self_val: SubscriptionLog = SubscriptionLog{};
      self_val.subscribedFrame = subscribedFrame;
      self_val.unsubscribedFrame = unsubscribedFrame;
      return self_val;
  }
}
