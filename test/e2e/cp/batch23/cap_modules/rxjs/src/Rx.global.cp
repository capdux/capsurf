// Migrated from TypeScript (src/Rx.global.js) via cap from -ts

((root, factory) => {
  root.Rx = factory();
})(window || global || this, () => {
  return require("../dist/package/Rx");
});
