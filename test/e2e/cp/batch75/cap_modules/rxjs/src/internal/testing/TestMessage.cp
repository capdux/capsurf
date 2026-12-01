// Migrated from TypeScript (src/internal/testing/TestMessage.ts) via cap from -ts

import { ObservableNotification } from "../types.cp";

pub struct TestMessage {
  frame: f64 = 0.0;
  notification: ObservableNotification<string>;
  isGhost: bool? = null;
}
