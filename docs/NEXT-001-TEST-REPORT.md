# NEXT-001 user test report

## Artifact supplied for the test

* Build ID: `upstream-next-001`.
* Source base: upstream main `1c4c6f15ca50a9e1e7351870f1c9b08f550a44ec`.
* Filename: `miami-ytradio-next-001.elf`.
* Size: 10,609,992 bytes.
* Supplied ELF SHA-256: `cfcf9b7101da69fb2f6360972eb76c92f415117f4726997b37c2d00082d28c56`.

This identifies the file produced and supplied, not an independently measured
hash of the bytes running on the user's console. The ELF is unchanged after
the user's successful test; the follow-up updates are documentation only.

## User-reported result

On 2026-12-04 the user reported, in Spanish:

> funciona todo perfecto, ademas use la version ultima que publico el autor
> y no me detectaba el juego y con esta ultima version si funciona todo perfecto

The working configuration discussed during the investigation is PS5 firmware
13.40, PPSA38500 / 01.002.001 with integrated fixes, and the user's LPZ Framegen
and NanoDNS setup. The earlier DEBUG-008 result and this NEXT-001 result are
distinct user reports; the new port now has its own positive smoke-test report.

The exact version/tag/hash of the official release tried in this comparison
was not provided. It must not be silently identified with the source commit
above, and its reported attachment failure has not been independently
reproduced or diagnosed from a fresh official-release log.

## Supported conclusions and limits

* The user reports normal operation of NEXT-001 in this configuration.
* The user reports that the official release they tried did not attach to
  their game. This is useful comparison evidence, not proof of the exact cause.
* Earlier logs identified occupied loader/icon storage while the main radio
  hook bytes matched. That motivated the conditional fallbacks and LPZ guard;
  it does not prove that the newly tried official binary failed for precisely
  the same reason.
* Host checks separately cover both resolver paths, strict checkbox/API values,
  save/reload behavior, write-failure rollback and stale UI polling.
* The user has not separately itemized a hardware test of both checkbox states,
  persistence across restart, Gyro, home-tile installation, long-session
  stability, every LPZ mode, or other game/firmware/mod combinations.

No additional code change or firmware/build compatibility claim follows from
this report. Keep upstream credit and known reservation conflicts documented.
No account files, private logs, game executable/PKG or third-party payload
are needed as public PR attachments.
