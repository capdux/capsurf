// Migrated from TypeScript (rollup.config.js) via cap from -ts

import { terser } from "rollup-plugin-terser";
import typescript from "@rollup/plugin-typescript";

// TODO(cap-migrate): refine TS statement
// [ts] export default [
// [ts] {
// [ts] input: "parsel.ts",
// [ts] output: [
// [ts] {
// [ts] file: "dist/parsel.cjs",
// [ts] format: "cjs",
// [ts] },
// [ts] {
// [ts] name: "parsel",
// [ts] file: "dist/nomodule/parsel.js",
// [ts] format: "iife",
// [ts] },
// [ts] {
// [ts] name: "parsel",
// [ts] file: "dist/umd/parsel.js",
// [ts] format: "umd",
// [ts] },
// [ts] {
// [ts] file: "dist/parsel.js",
// [ts] format: "es",
// [ts] },
// [ts] ].concat(
// [ts] [
// [ts] {
// [ts] file: "dist/parsel.min.cjs",
// [ts] format: "cjs",
// [ts] },
// [ts] {
// [ts] name: "parsel",
// [ts] file: "dist/nomodule/parsel.min.js",
// [ts] format: "iife",
// [ts] },
// [ts] {
// [ts] name: "parsel",
// [ts] file: "dist/umd/parsel.min.js",
// [ts] format: "umd",
// [ts] },
// [ts] {
// [ts] file: "dist/parsel.min.js",
// [ts] format: "es",
// [ts] },
// [ts] ].map((output) => Object.assign(output, { plugins: [terser()] }))
// [ts] ),
// [ts] plugins: [typescript({ outputToFilesystem: true })],
// [ts] },
// [ts] ];
