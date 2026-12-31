# Continuous integration

Two workflows, the same as in Confound, Conform, Contort, Convect and Converse:

- **CI** (`.github/workflows/ci.yml`), on every push to `main` and every pull request: the engine, `confine-render`, headers and notices, on Linux, without JUCE. `bash tools/quick-check.sh` does the same locally.
- **Portability** (`.github/workflows/portability.yml`), every night at 04:17 UTC, on version tags (`v*`) and on request: the plug-ins and every test on macOS, Linux and Windows, then `auval` on macOS. Binaries of each system are uploaded as workflow artifacts. A red platform makes the run fail; none hides behind the others.

What to know:

- A fault in `plugin/` or `ui/`, or one that only another compiler sees, shows the next morning, not on the push. Before merging such a change, start Portability on its branch: **Actions → Portability → Run workflow**, or `gh workflow run portability.yml --ref <branch> -f platform=all`.
- Tests that take more than 5 s on the Linux runner carry the Catch2 tag `[slow]`. CTest sees tags as labels, and the quick check leaves this one out (`ctest -LE '^slow$'`). Portability runs them all.
- macOS and Linux keep a compiler cache ([ccache](https://ccache.dev)) from one night to the next. Windows has none: the Visual Studio generator ignores the compiler launcher that ccache relies on. Its build runs in parallel instead.
- Tests run four at a time (`jobs` in the test presets of `CMakePresets.json`), locally too; `ctest --preset <name> -j 1` runs them one by one. A test that writes files must use names no other test case uses.
- A newer push to the same branch cancels the quick check still in progress.
- GitHub stops scheduled workflows after 60 days without activity in a public repository; it sends an e-mail first, and one click starts them again.
- Branch protection cannot be set from the repository files. The owner turns it on once (the check name is `quick`):

```bash
gh api -X PUT repos/<owner>/confine/branches/main/protection \
  --input - <<'JSON'
{
  "required_status_checks": { "strict": true, "contexts": ["quick"] },
  "enforce_admins": false,
  "required_pull_request_reviews": null,
  "restrictions": null
}
JSON
```

- pluginval and clap-validator run locally with `scripts/validate-macos.sh`. Running them in CI is part of CONF-50 and CONF-51.

## Timing limits

The 100 ms limit for reading 500 user presets is checked on local machines only. When the `CI` environment variable is set, the test still reads them and reports the time, without judging it.
