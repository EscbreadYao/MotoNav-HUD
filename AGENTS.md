# Agent Working Rules

## Version Lines (do not ask again)

All version strings follow:

```text
<channel>.<major>.<minor>.<YYYYMMDDHHMM>
```

Use single dots between fields; the timestamp is the 12-digit Asia/Shanghai build/publish time.

Shared reference lines (cross-project; MotoNav-HUD Android/phone uses its own alpha line below):

```text
release.2.06.202612051911
alpha.3.27.<发布时间>
beta.3.34.<发布时间>
```

Rules:

- `release` line uses the latest known release timestamp; current reference is `release.2.06.202612051911`.
- `alpha` line uses `alpha.3.27.<发布时间>`; the timestamp is the build/publish time in Asia/Shanghai `YYYYMMDDHHMM`.
- `beta` line uses `beta.3.34.<发布时间>`; the timestamp is the build/publish time in Asia/Shanghai `YYYYMMDDHHMM`.
- All version timestamps use Asia/Shanghai time in `YYYYMMDDHHMM` format.
- Never use the old `0.3.0-beta.N.0` format for new version strings; it is legacy history only.
- When the user says “beta 版本号递增”, keep the beta channel and use `beta.3.31.<new timestamp>` unless the user explicitly gives new major/minor numbers.
- Alpha, beta, and release are separate lines; do not mix them.
- Do not overwrite the release2.05 firmware rollback package.
- Do not ask the user to choose a version line; read this table and act.

## MotoNav-HUD Versioning

- Current Android/phone version: `alpha.1.03.202612171726` (build/publish time: 2026-12-17 17:26, Asia/Shanghai).
- Future Android/phone alpha versions in this repo use `alpha.1.03.<发布时间>`. Do not mix the shared `alpha.3.27.<发布时间>` reference line into this repo's Android/phone versioning.
- All Android/phone-side version references must match (for example, `MotoNav-HUD-Android/app/build.gradle.kts` and the root `README.md`).
- Firmware identifiers (`FW_VERSION` currently `v1.0-hud-pure`, `PROJECT_VER` `7.12.10-ota.6-map.6-pro.1`) are a separate firmware line and do not use the Android/phone alpha version.
