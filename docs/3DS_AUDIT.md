# 3DS preview release checks

**Decision for v1.3.0 at 9cea0bc — local evaluation only.** Keep the current
preview out of GitHub Releases and downloadable CI artifacts. This review
covers the Windows x64 Libretro build, not the separate Azahar desktop app.

## Evidence

Compared the installed preview with the official
[Azahar 2127.1.1 release](https://github.com/azahar-emu/azahar/releases/tag/2127.1.1).
The Windows archive and unified source match the SHA-256 digests on the
release. The extracted DLL matches the pin in [the local preview script](../tests/azahar.ps1).
The unified archive identifies commit [5f885223](https://github.com/azahar-emu/azahar/tree/5f885223e336d9059835cc37255a3999f7dcb042).

| Input | SHA-256 |
| --- | --- |
| azahar-libretro-windows-x86_64-2127.1.1.zip | 54837abdc6c884df35aa1c0d1e225b257e168b5c278e3fbf4dbc52e8a0bc4ecd |
| azahar_libretro.dll | 14cc293cc87ae70a0246338c36e6558c4a3709cd034e8bdbbbff19dc0c7dc9d3 |
| azahar-unified-source-2127.1.1.tar.xz | ec69549178fe097c26f9a9146f57585ae0134e57f9f3d7ccb2309168d2d6659e |

## Offline operation

A disposable [Windows AppContainer](https://learn.microsoft.com/en-us/windows/win32/secauthz/appcontainer-isolation)
ran a copy of the packaged player and DLL. Before resuming each suspended
process, the test verified TokenIsAppContainer and zero TokenCapabilities.
No machine-wide firewall or adapter change was needed.

- Two independent generated homebrew runs with `--smoke` exited successfully.
- An isolated local cartridge run with `--check-profiles` also passed. This
  exercises state creation, switching to a second profile, returning to the
  first and loading its snapshot. No personal data is in this report.
- The ordinary launcher test passed outside the container. Inside it,
  the launcher exited with code 3. A diagnostic build traced this to
  Windows denying a write in the Qt temporary directory before import.
  End-to-end launcher operation under isolation remains unverified.

**Strict offline enforcement fails review.** The isolation above is test-only.
Azahar's [Libretro configuration](https://github.com/azahar-emu/azahar/blob/5f885223e336d9059835cc37255a3999f7dcb042/CMakeLists.txt#L109-L112)
disables web services and room support. Guest network services are still
compiled. The DLL imports Winsock socket, DNS and connection functions and
contains the address used by the [default interface lookup](https://github.com/azahar-emu/azahar/blob/5f885223e336d9059835cc37255a3999f7dcb042/src/core/hle/service/soc/soc_u.cpp#L2281-L2303).
GetHostId and NETOPT_IP_INFO can invoke a TCP connection to 8.8.8.8 port 53.
The [HTTP service](https://github.com/azahar-emu/azahar/blob/5f885223e336d9059835cc37255a3999f7dcb042/src/core/hle/service/http/http_c.cpp#L490)
can also submit requests. No traffic by a specific game is inferred.

Before release, disable guest network paths in a pinned core build or enforce
process isolation for every launch. Test normal startup, profile switching
and direct launches with network denied. Verify that guest network requests
fail locally, including DNS and interface lookup. Retest save persistence,
graphics, audio and controller access under the shipping configuration.

## Redistribution

- The upstream [license](https://github.com/azahar-emu/azahar/blob/2127.1.1/LICENSE.txt)
  and Libretro source headers permit GPLv3. ROMGarden's 3DS source files
  identify GPLv3 only. Keep the noncommercial launcher restrictions off
  the player, core, their sources and dependencies. Explicitly enumerate
  the 3DS executable, sources, shared headers and build scripts in the
  Player notice. Separate processes alone do not settle legal classification.
- The preview script adds two binaries after verification of the standard
  package. The standard inventory rejects them. The preview lacks the 3DS
  host's source files in PlayerSource/tests, upstream source in CoreSource
  and dedicated notices. Do not treat standard ZIP checks as clearance.
- Before distributing binaries, provide the full corresponding sources,
  exact build scripts, dependency inputs, changes, notices and license texts.
  Validate a clean rebuild and verify the final archive after staging.
  See [GPLv3 sections 1, 5 and 6](https://spdx.org/licenses/GPL-3.0-only.html).
- The DLL contains FAAD2 and LibreSSL 3.8.0 identifiers. Check the unified
  source's externals/faad2/faad2/README and libfaad/decoder.c for the Nero
  copyright acknowledgment. Preserve externals/libressl/COPYING and review
  its original OpenSSL and SSLeay advertising clauses against GPLv3.
  No specific linking exception was identified in the top-level license.
  Resolve that issue before bundling, preferably by removing unused network
  dependencies and verifying the final link inputs. Complete a component
  inventory from the actual build, including static libraries and runtime
  components. The DLL import table alone cannot establish completeness.

This is a technical release review, not a legal opinion. No license change,
public distribution or release approval follows from these checks.
