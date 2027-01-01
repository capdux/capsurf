# Security Policy

## Reporting a Vulnerability

If you discover a security vulnerability in CapSurf, please do **not** open a
public issue. Report it privately to the maintainers via the project's
security contact or private advisory channel with:

- Affected version / commit hash
- Minimal reproduction steps or PoC
- Expected vs. actual behavior and potential impact

We will acknowledge receipt and coordinate a fix before public disclosure.

## Production Hardening Recommendations

When deploying CapSurf for multi-tenant or high-concurrency AI agent workloads:

1. **Block loopback port scans**: Enable `blockLoopbackProbes: true` via
   `CapSurf.setDeviceProfile` (or equivalent network egress policy) so remote
   web pages cannot probe `127.0.0.1`, `localhost`, `[::1]`, or `0.0.0.0`.
2. **Bound tab resources**: Always run daemon mode with explicit limits:
   ```bash
   ./bin/capsurf-lite --daemon --socket /tmp/capsurf.sock \
     --max-tabs <N> --tab-mem-mb <MB> --tab-timeout-ms <MS>
   ```
3. **Prefer `capsurf-lite` for untrusted scraping**: `capsurf-lite` omits
   WebAssembly (`iwasm`), PDF export, and extended CDP surfaces, reducing
   attack surface and idle RSS.
4. **Network isolation**: Restrict outbound egress at the container/namespace
   level (e.g., disallow RFC 1918 / link-local / cloud metadata endpoints such
   as `169.254.169.254`).
5. **Decompression limits**: Built-in `zstd` response decoding enforces a
   64 MiB output cap to guard against decompression bombs.
