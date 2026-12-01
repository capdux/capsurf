// Migrated from TypeScript (src/internal/util/createErrorClass.ts) via cap from -ts

/**
 * Used to create Error subclasses until the community moves away from ES5.
 *
 * This is because compiling from TypeScript down to ES5 has issues with subclassing Errors
 * as well as other built-in types: https://github.com/Microsoft/TypeScript/issues/12123
 *
 * @param createImpl A factory function to create the actual constructor implementation. The returned
 * function should be a named function that calls `_super` internally.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn createErrorClass<T>(createImpl: _super: any = > any): T {
// [ts] const _super = (instance) => {
// [ts] Error.call(instance);
// [ts] instance.stack = Error.init().stack;
// [ts] };
// [ts] const ctorFunc = createImpl(_super);
// [ts] ctorFunc.prototype = Object.create(Error.prototype);
// [ts] ctorFunc.prototype.constructor = ctorFunc;
// [ts] return ctorFunc;
// [ts] }
