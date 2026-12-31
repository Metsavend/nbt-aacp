# SRM update: installing the plugin without REMOTE_HMI coding (experimental)

SRM replaces the coding, not SSH: a USB stick installs the plugin with or without it.

The plugin normally needs `REMOTE_HMI` in the head unit's coding (README; not `TERMINAL_UI`). This fork supports
both the normal coded loader path and an SRM path that runs the plugin without that coding bit, with one shared
install/update/uninstall service:

- `src/srm/aa_service.h` – the boot service shared by `aa_guard.c` (SRM) and `aa_loader.c` (normal). Installers only
  stage files and write a request; the service applies install/update/uninstall before the plugin is loaded.
- `src/srm/aa_guard.c` – `libnbt_aa_guard.so`, the tiny global library SRM's `<EnvSpec>` preloads into
  `HmiMain3D`; it processes the service request, picks the slot, marks a non-proven slot `unproven`, writes
  `/fs/ram3/nbt-aa-srm` and loads the hook from the chosen slot.
- `src/srm/aa_hook.c` – per-slot `libnbt_aa_hook.so` (`slot-a/libnbt_aa_hook.so` or `slot-b/libnbt_aa_hook.so`),
  `dlopen`ed by the guard.
- `installer/nbt_aa_installer.py` – the single installer (SSH or USB method). In USB mode it builds a SWIP update
  from its bundled payload: staged files + bootstrap + request; uninstall writes a small request-only update.

`scripts/build_all.py` builds the packages and makes the installer payload with `installer/make_payload.py`.

## How the update works

A USB update is the same SWIP layout as `NBT_SSH.BIN` and `UPD12345.BIN`: a tar archive whose first member is the
symlink `SWIP_000014AF_002_255_077.xml/423/114 -> /var`, followed by an empty file with the prefix name and the
payload under that path. The extractor follows the symlink and writes under `/var`:

| Path under `/var` | Content |
|---|---|
| `opt/hmi/data/rw/NbtAndroidAutoUpdate/{slot,plugin,rt,sys}/...` | staged package files; `request` is written last (`install a\|b` or `uninstall`) |
| `opt/hmi/data/rw/Plugins/NbtAndroidAuto/...` | normal mode bootstrap: loader + manifest, so the loader can run the service next boot |
| `opt/sys/libnbt_aa_guard.so`, `opt/sys/srm.cfg` | SRM mode bootstrap: guard + config, so the guard can run the service next boot |

The installers stage a complete slot (including `slot/version` and the slot hook) under
`NbtAndroidAutoUpdate/slot/`, plugin files under `plugin/`, shared RT files under `rt/`, and SRM global files under
`sys/`. The request is last so an interrupted extraction never gets applied. On the next boot:

- normal mode: `Plugins/NbtAndroidAuto/libNbtAndroidAuto.so` checks the request before its normal slot loading;
- SRM mode: the preloaded guard checks the request before slot checks and hook loading.

The shared service:

- `install <a|b|auto>`: swaps the whole target slot with the staged slot (so old markers and old files are gone, and
  the other slot remains untouched as fallback), swaps `Plugins/NbtAndroidAuto`, moves shared RT files and global SRM
  files into place, writes the slot file, removes `disabled`/`gateway`, deletes the staging directory, and `sync()`s.
  To guard against BMW's SWIP daemon automatically re-extracting `UPD12345.BIN` from a USB stick left plugged in, the
  service refuses to overwrite a slot marked `unproven` with the exact same staged `version` (keeping `unproven`
  intact; when no other slot can start it goes on once more, the file `again` in the slot says so: the first start may
  only have been cut short), and `install auto` skips re-installing the same version over an already valid selected slot (unless
  upgrading from non-SRM to SRM).
- `uninstall`: removes `/var/opt/sys/srm.cfg` first if it names our guard (so a later boot never preloads a missing
  guard; any other `srm.cfg`, e.g. HU Tool's for SSH on port 31, stays), then the guard and legacy hook, then
  `Plugins/NbtAndroidAuto`, `NbtAndroidAutoRT`, and finally the staging directory with the request, followed by `sync()`. No reboot is required for the current boot: the service runs before the plugin is
  loaded, and the next boot has no SRM/plugin files.

After an install the target slot is fresh: no `proven`, no `unproven`; the guard/loader marks it `unproven` when it
starts it and the plugin's 2-minute proof writes `proven`.

`sysinit` starts SRM whenever `/var/opt/sys/srm.cfg` exists and waits for SRM to daemonize
(`procmgr_daemon`). SRM processes `<EnvSpec>` first and writes `/dev/shmem/srm_<srm pid>.env`:

```
"TOPS" | u32 count=1 | "LD_PRELOAD_HmiMain3D\t/var/opt/sys/libnbt_aa_guard.so\0" | "SPOT"
```

`sysinit` reads that file and passes the entry to the launcher (`starter`), whose environment rule
`LD_PRELOAD_<process name>` turns it into `LD_PRELOAD=/var/opt/sys/libnbt_aa_guard.so` for `HmiMain3D`; `ldqnx` then
preloads the guard into `HmiMain3D`. There is no ToolSpec or StartupSpec in `srm.cfg`.

The risk trade-off: a missing or corrupt `srm.cfg` is harmless (SRM continues without the env file); a missing or
corrupt **guard** is still a fatal `LD_PRELOAD` failure in `ldqnx` because it is the library in the env file. The
per-slot hook is loaded with `dlopen()`, so a missing or corrupt hook only makes `dlopen` return NULL; the guard then
removes its SRM marker and `HmiMain3D` starts normally. Because the hook is inside the slot, a new slot install
replaces plugin and hook together and the same `unproven`/`proven` lifecycle covers both.

Note: the update overwrites `/var/opt/sys/srm.cfg`. On a head unit that got SSH access from `NBT_SSH.BIN` or
`UPD12345.BIN`, the old config's ToolSpecs are replaced (a legacy `/var/opt/sys/libsrm.so` is no longer chain-loaded);
keep a backup of `/var/opt/sys/` and merge the old ToolSpecs into `srm.cfg` if that is needed.

## What the guard does

The guard's constructor runs before `HmiMain3D`'s `main()`:

0. it first runs the shared installer/uninstaller service request if one is staged (uninstall or error stops here);
1. with `NbtAndroidAutoRT/disabled` or `disable_aacp.txt` on `/fs/usb0` or `/fs/usb1` it does nothing;
2. it reads the selected slot from `/var/opt/hmi/data/rw/NbtAndroidAutoRT/slot` (default `a`) and uses it when
   valid, else the other slot when valid. A slot is valid as in the loader: `slot-<x>/libNbtAndroidAutoMain.so`
   exists and `slot-<x>/unproven` is absent;
3. with no valid slot it does nothing, so normal loader behaviour is untouched;
4. if the slot is not `proven`, it creates `slot-<x>/unproven` before loading anything (so a crash leaves the mark
   and the slot is not tried again; a proven slot stays proven), writes `/fs/ram3/nbt-aa-srm` (`slot=<x>`) so the loader and plugin know SRM is running, then `dlopen`s
   the chosen slot's own `slot-<x>/libnbt_aa_hook.so` and calls its exported `nbt_aa_hook_start(slot, slot_dir)`.
   A slot that already has `proven` is not marked `unproven`; proven stays proven. No slot/disabled checks are
   repeated in the hook. The early 2012 software (`NBT_C12341I`) starts `HmiMain3D` 3 s before it mounts `/fs/ram3`:
   the guard goes on without the marker there, and the hook's worker writes it as soon as `/fs/ram3` takes it;
5. if `dlopen` or `dlsym` fails, it removes `/fs/ram3/nbt-aa-srm` and leaves `unproven` on a non-proven slot so the
   other slot is tried next boot; if `nbt_aa_hook_start` cleanly returns 0 (e.g. build scanner mismatch), it removes
   `/fs/ram3/nbt-aa-srm` and undoes an `unproven` mark made here so switching `srm-mode` or using the coded loader can
   still start the slot. `HmiMain3D` still starts. When the hook starts normally on a non-proven slot, `unproven` stays
   and the real plugin removes it and writes `proven` after 2 minutes of running, as before.

The loader (`aa_loader.c`) and plugin (`aa_entry_plugin.cpp`) see `/fs/ram3/nbt-aa-srm`: the loader uses the
guard's slot instead of the normal slot selection/validity check (the guard created `unproven` if the slot was not proven), and the
plugin's `slotFind()` reads the SRM marker instead of `/fs/ram3/nbt-aa-slot-info`. Without the marker, both behave
as before. The hook's log is `/var/opt/hmi/data/rw/NbtAndroidAutoRT/logs/srm-hook.log` (fallback
`/dev/shmem/nbt-aa-srm-hook.log`).

The mode is read from `/var/opt/hmi/data/rw/NbtAndroidAutoRT/srm-mode`: `1` or `coding` selects avenue 1; absent,
`2` or `direct` selects avenue 2 (the default).

### Avenue 1 – coding override (`srm-mode` contains `1` or `coding`)

The hook resolves the four raw coding feature ids dynamically by name from `HmiMain3D`'s `.data` coding table
(`{ uint32_t id; const char *name; uint32_t zero; }`):

| coding table name | coding bit (CAFD 00000DED, block 0x3000) | example ids (`003_005_001` / `003_012_003`+) |
|---|---|---|
| `va_REMOTE_HMI` | `REMOTE_HMI` = aktiv | `0x4b6` / `0x4e8` |
| `va_A4A` | `A4A` = aktiv | `0x4b9` / `0x4eb` |
| `va_A4A_REMOTE_APPS` | `A4A_REMOTE_APPS` = aktiv | `0x4bc` / `0x4ee` |
| `va_TERMINAL_UI` | `TERMINAL_UI` = aktiv | `0x4bd` / `0x4ef` |

It then resolves `CVACoding::isCodingFeature` via Itanium RTTI (`17CHmiVariantServer` vtable slot +8 ->
`CHmiVariantServer::getVariant`'s tail-jump `leave; jmp rel32`), falling back to a call-site vote scanner using
the four dynamically resolved feature ids. The function's first instruction bytes (decoded cleanly to >= 6 bytes,
e.g. `push ebp; mov ebp, esp; push edi; push esi; push ebx`) are copied to a trampoline and replaced by an
absolute jump `push imm32; ret` to the hook's `hook_isCodingFeature`. It returns 1 for those four resolved ids
and forwards all other ids to the original function through the trampoline. QNX imagefs text pages cannot gain
write protection through `mprotect` (EACCES); the hook then replaces the page with a private anonymous copy at
the same address (the technique of the emulator's `work/bridge-v2/guest/native_patch.c`). No file on disk is
changed; the override is gone at the next boot.

With these bits answered as coded, `HmiMain3D` loads `Plugins/NbtAndroidAuto` (the slot loader and the real plugin)
as on a coded head unit.

Verified in the emulator with all four codings switched off (`--coding REMOTE_HMI=nicht_aktiv TERMINAL_UI=nicht_aktiv
A4A=nicht_aktiv A4A_REMOTE_APPS=nicht_aktiv`), plugin preloaded through the emulator's `LD_PRELOAD` list (the hook
logic was tested directly then; the guard/SRM split has not been retested in the emulator yet): the plugin
was created 0.02 s after the HMI start (`app start at create 1`, `loaded from slot a`) and the Online Entertainment
takeover ran (`oe takeover: ...`, `oe plugin: app='NbtAndroidAuto'...`). Without the hook the same run creates no
plugin and no slot info.

### Avenue 2 – direct attach (default; `srm-mode` absent or `2` / `direct`)

The four CAFD coding bits stay off. The hook instead patches `CHmiVariantServer::getVariant` (its vtable slot +8,
located at run time by the Itanium RTTI name `17CHmiVariantServer`) to answer 1 for the two derived coding
features that gate A4A and Remoting in `CHmiMainProcess::init` (which shift across I-step builds: e.g.
`0x4f4e`/`0x4f4f` on `003_005_001`, `0x4f5a`/`0x4f5b` on `003_012_003`, `0x4f5c`/`0x4f5d` on `003_013_001`;
NBT_C12341I from 2012 has one for both, `0x4f3f`, and no `CSpecialAppsHelper` to compare it with). The ids are
resolved dynamically at start-up from `CHmiMainProcess::init` right before `"NULL != m_pA4AProcUnit"` and
cross-checked against `CSpecialAppsHelper::allow` (RTTI `18CSpecialAppsHelper` vtable slot +8); if unresolved or
mismatched, the hook leaves `HmiMain3D` untouched. With those answered true, `HmiMain3D` builds its remote-UI
infrastructure and scans `/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto` itself (creating the real
`ManagedPluginApp` with the parsed config/parameters bundles, connector settings and listener). Without this step
`PluginApp::start`'s connector activation faults because `CRemotingProcUnit` does not exist.

The hook worker then makes the loader's RAM state (`/fs/ram3/nbt-aa-slot` link and `/fs/ram3/nbt-aa-slot-info`),
loads the slot's `libNbtAndroidAutoMain.so` and calls its `nbt_aa_direct_attach()` export. After a 500 ms startup
delay (letting `ldqnx` finish pre-main constructors), the plugin polls every 250 ms (up to 45 s) for the live
`CAppManager` (`11CAppManager`) and its `ManagedPluginApp` (`16ManagedPluginApp`) by RTTI, and dynamically
resolves `ManagedPluginApp::createConnector(mpa)` and the `ManagedPluginApp` / `CAppManager` field offsets from
`HmiMain3D`'s own code (falling back to verified defaults if a pattern does not match). If `CAppManager` is there
without our `ManagedPluginApp`, it waits 5 s for `HmiMain3D`'s own manifest scan before running the scanner
itself. Once the app exists it waits ~3 s for `HmiMain3D`'s own state machine to start it, and otherwise takes
over:

1. it checks that `CRemotingProcUnit` exists (else logs and leaves `HmiMain3D` alone);
2. it temporarily points the provider object's vtable +8 at a stub returning 1 while scanning/loading the manifest
   (needed if the derived feature answer is not enough on another build);
3. `HmiMain3D`'s connector constructor needs `getHmiProcUnit(pthread_self())`; the hook worker has no
   `CHmiAppProcUnit`, so its thread id is put into the live `CHmiAppProcUnit`'s `CHmiProcUnit` base subobject
   (`+4`) for the duration of the connector creation and then restored;
4. it creates the Etch `pluginAppConnector` by calling `HmiMain3D`'s own dynamically resolved
   `ManagedPluginApp::createConnector(mpa)` (falling back to provider vtable +0x20), replaces the config bundle's
   `pluginAppConnector` pointer `Variant` with its own box, calls `create(dispatcher, name, config, parameters)`,
   stores the created app, sets the `ManagedPluginApp` state to 5 (and clears its autoStart byte so the manager
   cannot start it a second time), and calls the returned `PluginApp`'s virtual `activate()` (vtable slot +0x10) –
   the step `HmiMain3D`'s state machine normally performs after create.

Verified in the emulator with all four codings off and **no** `srm-mode` file (default mode): the plugin logged
`app start at create 1`, `loaded from slot a`, the OE takeover (`oe takeover: vtables swapped ...`),
`oe plugin: app='NbtAndroidAuto' hold state 13 -> HmiId 70001`, `oe register: addMainTableState(cmd=4, HmiId=70001)
+ row visible` and `oe label: row 2 col 0 ...`; `HmiMain3D` stayed up. If the variant-server patch or derived ids
cannot be resolved, the hook skips direct attach; if `CRemotingProcUnit` is missing the plugin skips the start.

All dynamic resolvers (both Mode 1 and Mode 2 hook + `srm_direct.hpp` layout) have been verified offline against
three real `HmiMain3D` builds (`003_005_001`, `003_012_003`, and the emulator's `003_013_001`) via
`src/srm/test_srm_resolve_host.cpp`. The proc-unit thread-id swap is active only for the connector constructor call.

## The installer

`installer/nbt_aa_installer.py` (Windows: `installer\dist\NBT-AndroidAuto-Installer\`, built with
`installer\build_windows.ps1`) installs one of two ways:

- **Network cable (SSH):** uploads the staged package + request over SSH and writes the bootstrap files (loader/manifest
  for normal mode, guard/srm.cfg for SRM). The slot can be automatic (the other than the running one) or A/B.
  Uninstall queues an uninstall request.
- **USB stick:** into the slot not in use (default), or A or B under **Advanced**, optionally with **Install with SRM**.
  The installer builds the SWIP update from the bundled payload (staged files, bootstrap files, request last) and writes `UPD12345.BIN`
  to the selected folder or removable drive (the car's **Settings > Software update** looks for `UPD*.BIN`). **Uninstall** in USB mode writes a tiny
  `UPD12345.BIN` containing only the uninstall request. A stick that isn't FAT32 is formatted after a question (`--format`
  on the command line): Windows drive roots only, never fixed disks or `C:`.

Both methods are only transports for the same staged package and boot service. Uninstall finishes on the next start
of the head unit; no service processes are running yet when the guard/loader service runs.

CLI:

```
python installer/nbt_aa_installer.py --cli install --method usb --drive E:\ --slot a [--srm] [--format]
python installer/nbt_aa_installer.py --cli uninstall --method usb --drive E: [--format]
python installer/nbt_aa_installer.py --cli install --srm --slot b        # SSH
python installer/nbt_aa_installer.py --cli uninstall                     # SSH
```

Plug the stick into the head unit's USB port and start **Settings > Software update** in iDrive (then reboot the head unit). The
update process itself is the head unit's stock SWIP extractor; the generated package follows the same paths and
format.

The web interface (`nbt_remote`, Updates tab) has the same choices: slot (other/A/B), **Install with SRM**, and an
**Uninstall** button. All transports stage the same boot-service layout and request: "other" is the `auto` marker
resolved by the service before applying, and explicit A/B is written into the request. Web updates also write the
bootstrap loader/manifest (normal) or guard/srm.cfg (SRM) so the next start applies them; Uninstall queues the same
uninstall request.

## Tests and limits

- Emulator avenue 1: hook logic worked with all four codings off (see above); not retested with the guard/SRM split.
- Emulator avenue 2: hook logic worked with all four codings off and no `srm-mode` file (default; see above); not
  retested with the guard/SRM split.
- Both modes resolve feature ids, function targets, and struct offsets dynamically via RTTI, coding tables, and
  code patterns, and were verified offline against three distinct `HmiMain3D` builds (`003_005_001`,
  `003_012_003`, and `003_013_001`). Both USB install paths (normal and SRM) have been verified on a car
  (`003_012_003`, with dynamic derived-id resolution `0x4f5a`/`0x4f5b`, `layout dyn=0x7ff`, and the 2-minute
  stability proof passing; `create()` and `srmDirectAttach()` coordinate via a mutex so direct attach backs off
  cleanly whenever `HmiMain3D` starts the plugin itself). Mode 2's takeover path on a head unit with
  `REMOTE_HMI`/`TERMINAL_UI` coded `nicht_aktiv` has been verified in the emulator; if an unknown `HmiMain3D` build
  makes any resolver fail, the hook/plugin logs the reason and leaves `HmiMain3D` untouched (mode 1 can be selected
  with `srm-mode` if the direct path is unavailable).
- USB slot selection defaults to `auto` (resolved by the boot service to the slot not in use) or manual A/B; the
  service swaps the chosen slot on the next start and leaves the other untouched as fallback.
- Formatting and drive detection are Windows-only; elsewhere `--drive <folder>` writes into a mounted folder.
