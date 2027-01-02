// test/cdp/test_cli_options.cp
// CapSurf Phase 8 Comprehensive CLI Options & Arguments Test Suite

import { test, expect_eq } from "cap:test";
import { CliOptions } from "../../../src/cli/options.cp";
import { DumpFormat } from "../../../src/actor/protocol.cp";

fn testCliDefaults()! {
    let empty_args: [][]const u8 = [];
    const opts = CliOptions.parseFromArgs(empty_args);
    expect_eq(opts.port, 9222);
    expect_eq(opts.headless, true);
    expect_eq(opts.window_width, 1280);
    expect_eq(opts.window_height, 720);
    expect_eq(std.mem.eql(u8, opts.address, "127.0.0.1"), true);
    expect_eq(std.mem.eql(u8, opts.url, "about:blank"), true);
    expect_eq(opts.show_help, false);
    expect_eq(opts.show_version, false);
}

fn testCliChromiumFlags()! {
    let raw_args: [9][]const u8 = [
        "--remote-debugging-port=19888",
        "--remote-debugging-address=0.0.0.0",
        "--window-size=1920,1080",
        "--user-data-dir=/tmp/capsurf-profile",
        "--headless=new",
        "--no-sandbox",
        "--disable-gpu",
        "--disable-dev-shm-usage",
        "https://example.com/login",
    ];

    const opts = CliOptions.parseFromArgs(raw_args[0..]);
    expect_eq(opts.port, 19888);
    expect_eq(std.mem.eql(u8, opts.address, "0.0.0.0"), true);
    expect_eq(opts.window_width, 1920);
    expect_eq(opts.window_height, 1080);
    expect_eq(std.mem.eql(u8, opts.user_data_dir, "/tmp/capsurf-profile"), true);
    expect_eq(opts.headless, true);
    expect_eq(std.mem.eql(u8, opts.url, "https://example.com/login"), true);
}

fn testCliSeparatePortArg()! {
    let raw_args: [3][]const u8 = [
        "--remote-debugging-port",
        "9333",
        "--version",
    ];

    const opts = CliOptions.parseFromArgs(raw_args[0..]);
    expect_eq(opts.port, 9333);
    expect_eq(opts.show_version, true);
}

fn testCliDumpAliases()! {
    const text_cases: [3][]const u8 = ["text", "semantic", "semantic_tree_text"];
    for (fmt of text_cases) {
        let raw_args: [2][]const u8 = ["--dump", fmt];
        const opts = CliOptions.parseFromArgs(raw_args[0..]);
        expect_eq(opts.dump_format, DumpFormat.semantic_tree_text);
        expect_eq(std.mem.eql(u8, opts.url, "about:blank"), true);
    }

    const json_cases: [4][]const u8 = ["json", "ax", "semantic_tree", "semantic_tree_json"];
    for (fmt of json_cases) {
        let raw_args: [2][]const u8 = ["--dump", fmt];
        const opts = CliOptions.parseFromArgs(raw_args[0..]);
        expect_eq(opts.dump_format, DumpFormat.semantic_tree_json);
        expect_eq(std.mem.eql(u8, opts.url, "about:blank"), true);
    }

    const full_cases: [2][]const u8 = ["screenshot-full", "screenshot_full"];
    for (fmt of full_cases) {
        let raw_args: [2][]const u8 = ["--dump", fmt];
        const opts = CliOptions.parseFromArgs(raw_args[0..]);
        expect_eq(opts.dump_format, DumpFormat.screenshot_full);
        expect_eq(std.mem.eql(u8, opts.url, "about:blank"), true);
    }

    let md_args: [2][]const u8 = ["--dump", "md"];
    const md_opts = CliOptions.parseFromArgs(md_args[0..]);
    expect_eq(md_opts.dump_format, DumpFormat.markdown);
    expect_eq(std.mem.eql(u8, md_opts.url, "about:blank"), true);

    let shot_args: [2][]const u8 = ["--screenshot", "/tmp/out.png"];
    const shot_opts = CliOptions.parseFromArgs(shot_args[0..]);
    expect_eq(shot_opts.dump_format, DumpFormat.screenshot);
    expect_eq(std.mem.eql(u8, shot_opts.output_file, "/tmp/out.png"), true);

    let fetch_args: [4][]const u8 = ["fetch", "--dump", "semantic_tree_text", "https://example.com"];
    const fetch_opts = CliOptions.parseFromArgs(fetch_args[0..]);
    expect_eq(fetch_opts.dump_format, DumpFormat.semantic_tree_text);
    expect_eq(std.mem.eql(u8, fetch_opts.url, "https://example.com"), true);
}

fn main() {
    test("1. CLI Options Default Configuration", () => {
        testCliDefaults() catch unreachable;
    });

    test("2. CLI Options Standard Chromium Flags Parsing", () => {
        testCliChromiumFlags() catch unreachable;
    });

    test("3. CLI Options Separate Port Argument & Version", () => {
        testCliSeparatePortArg() catch unreachable;
    });

    test("4. CLI Options Dump Format Aliases & URL Preservation", () => {
        testCliDumpAliases() catch unreachable;
    });
}
