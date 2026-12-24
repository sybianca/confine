# Continuous integration

`.github/workflows/ci.yml` builds and tests Confine on macOS, Linux and Windows for every push to `main` and every pull request. Binaries of each system are uploaded as workflow artifacts.

- macOS and Linux keep a compiler cache ([ccache](https://ccache.dev)) from one run to the next, so only what changed is compiled again; the "Compiler cache statistics" step shows the hit rate. Windows has none: the Visual Studio generator ignores the compiler launcher that ccache relies on. Its build runs in parallel instead.
- Tests run four at a time (`jobs` in the test presets of `CMakePresets.json`), locally too; `ctest --preset <name> -j 1` runs them one by one. A test that writes files must use names no other test case uses.
- A push to `main` that only changes Markdown under `docs/` or `CLAUDE.md` starts no run. Pull requests always run. A new test that reads one of these files must remove it from `paths-ignore`.
- A newer push to the same branch cancels the run still in progress.
- **macOS** is the required check. Linux and Windows use `continue-on-error`: a failure shows as a red job but does not fail the workflow.
- Branch protection cannot be set from the repository files. After the first successful run, the owner turns it on once (the check name is `macOS`):

```bash
gh api -X PUT repos/<owner>/confine/branches/main/protection \
  --input - <<'JSON'
{
  "required_status_checks": { "strict": true, "contexts": ["macOS"] },
  "enforce_admins": false,
  "required_pull_request_reviews": null,
  "restrictions": null
}
JSON
```

- The validators (`auval`, pluginval, clap-validator) run locally with `scripts/validate-macos.sh`. Running them in CI is part of CONF-50 and CONF-51.

## Timing limits

The 100 ms limit for reading 500 user presets is checked on local machines only. When the `CI` environment variable is set, the test still reads them and reports the time, without judging it.
