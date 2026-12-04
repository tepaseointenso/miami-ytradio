# NEXT-001: upstream-based compatibility trial

Base: upstream `main` commit `1c4c6f15ca50a9e1e7351870f1c9b08f550a44ec`
(1.0.3 code with subsequent README updates). This is a separate trial build,
identified as `upstream-next-001`, not an official release.
The previously user-tested compatibility build is kept unchanged in the
separate `miami-ytradio` / `miami-ytradio-release` directories.

## Optional NanoDNS in the web UI

The **Connection / Conexión** card has a **Use NanoDNS / Usar NanoDNS** checkbox.

* Off by default: preserve upstream's `sceNetResolver` lookup path.
* On: send IPv4 A queries to NanoDNS on **`127.0.0.1:53`**. The NanoDNS payload
  must already be running. This does not start, install or reconfigure NanoDNS.
* No automatic public-DNS fallback; no changes to the console's DNS settings.
* Save the boolean `nano_dns` in `/data/vi-ytm/settings.json`, preserving the
  existing playlist/volume/track settings. Older settings without the key
  keep the default system resolver. Invalid types are not accepted by the API.
* Selection is atomic across request threads. It applies to subsequent name
  lookups; an existing request may still complete or time out using its old
  resolver. Retry a failed search/song after changing the option.
* If saving fails, the API reports an error and restores the previous mode;
  the checkbox also rolls back. Stale polling must not overwrite an in-flight
  checkbox update.

API: `POST /api/network` with `{"nano_dns":true}` or `false`, using the same
`X-VI-YTM: 1` header as the other mutations. `GET /api/status` reports the
current boolean. The configuration UI is local at `http://PS5-IP:9201`.
NanoDNS lookup results are written to `dns.log`; resolver changes to `radio.log`.
Do not expose the control port to the Internet or upload private account files.

The local DNS codec is IPv4-only. It validates response IDs, flags, the echoed
question and packet boundaries, accepts A records following CNAME records,
rejects truncated/error packets, and uses a three-second socket receive timeout.
It does not add IPv6, DNS-over-HTTPS or TCP retry. Tests use synthetic packets,
not an observation of NanoDNS running on a console.

## Loader and icon changes on top of current main

* Keep the primary loader at RVA `0x8F69380`; if occupied, try the fixed
  radio-only fallback at `0x8F69400`.
* Relocate all seven external operands **before** constructing any Gyro tail.
  Preserve upstream's original/Gyro site snapshot and restore it after the
  call, including failure/timeout paths. Reject a jump into the loader itself.
* Accept only empty bytes or the complete expected loader; verify code writes
  and require empty state before installing into a fresh slot.
* Preserve upstream's two-pass icon algorithm: reuse a complete existing hook
  before choosing an empty slot, with upstream's 16-byte margins on fresh slots.
* Keep the upstream candidates, but filter both passes against LPZ's conservative
  text envelope **`0x8F6A600..0x8F6BD31`** and the active loader span. In particular,
  skip `0x8F6A980` even when empty, and skip `0x8F69410` when it overlaps the
  alternative loader at `0x8F69400`.
* Add the fixed radio-only icon fallback **`0x8F69C00`**, previously user-tested
  in DEBUG-008. Keep upstream's 17-operand icon relocation and worker addressing.
* Reset selected locations when attaching to a new game process.

Reservations remain conditional: do not combine the loader alternative with
**Unlock hidden settings**, or the icon alternative with **Mandy/Vicky swaps**.
Preserving Gyro chaining is not a guarantee that Gyro and LPZ themselves can
share their own reservations. No universal mod/firmware/build compatibility
is claimed.

The LPZ envelope comes from offline inspection of the supplied v1.3 artifact,
SHA-256 `43165f44a87a338b3bfa91a0f3d3d291d92a2094372091a9e890f76b0eaab985`.
Neither its ELF nor game dumps are added to this repository.

## Upstream features deliberately preserved

`src/homeapp.cpp` is unchanged: upstream's runtime installer lookup remains,
so firmware without the installer can skip the tile and still run the radio.
The radio, account, playlist, decoder, label, controller, and image/texture
creation code remain upstream implementations. The local old profile's
unconditional tile disablement and mandatory NanoDNS were not copied over.
`tools/build.sh` no longer overwrites the user's PATH/LLVM_CONFIG with macOS
Homebrew paths, allowing the existing SDK/dependency setup to build in WSL.

## Validation and first console trial

Run `bash tools/test-compat.sh`. The checks cover:

* original/fallback loader destinations, Gyro tail targets, ownership and bounds;
* mocked production loader execution flow and restoration on timeout/failure;
* all 17 icon destinations, the internal worker, reuse and fresh-slot margins;
* refusal of an exact old icon hook **or empty space** inside LPZ's reservation;
* active-loader/icon overlap avoidance and preserving upstream's preferred slot
  when it does not conflict;
* DNS packet parsing/fuzz cases and actual resolver selection with host stubs;
* real settings JSON/save/load handlers in a temporary filesystem, including
  legacy settings, strict boolean validation and rollback on write failure;
* DOM/fetch simulation of the actual web script, including checkbox saves,
  errors, pending/stale polling and Spanish/English labels (requires Node.js).

These are host tests, not execution of PS5/LPZ code. The original audio/network
host suite is separate and is not implied by this test runner.

For the console trial, save and close the game. Keep your normal kstuff,
NanoDNS and LPZ startup order, load **`miami-ytradio-next-001.elf`**, then open
the game. On the web page, enable **Use NanoDNS** first to reproduce the known
working network configuration. Check search, playback, icon and persistence
after a payload restart. Then optionally uncheck it and retry to test the
system resolver. Do not change PS5's DNS settings for this experiment.

Log: `/data/vi-ytm/payload.log`, starting with **`upstream-next-001`**.
The user subsequently reported that NEXT-001 works in their configuration,
whereas the official release they tried did not attach to the game. See the
[test report](NEXT-001-TEST-REPORT.md). This is separate from the earlier
DEBUG-008 report, but is still one user's configuration rather than broad
compatibility or exhaustive checkbox/persistence testing.
