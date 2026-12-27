# ui.desktop

Optional desktop integration sibling package (`namespace ui.desktop`; `caps: []`) providing native file dialogs, dock badge updates, scheme-validated external URL opening, file-manager reveal, bundle-guarded user notifications (with dismissal), clipboard file-URL/PNG access, and the pure-Blood `CredentialHost` credential-storage service. Kept separate from `pkg/ui` so web, mobile, headless, and overlay callers do not pull in desktop frameworks.

## Key files

- `package.blood` — package manifest and per-OS FFI link rules
- `desktop.blood` — public desktop integration API
- `system.blood` — native `Host.Live` layer over `desktop_abi.h` (short-circuits to `Unsupported` on WebAssembly)
- `memory.blood` — deterministic in-memory `Host.Memory` test double and `MemoryDesktopCtrl`
- `cred.blood` — pure-Blood `CredentialHost` service and deterministic in-memory `CredentialHost.Memory` / `MemoryCredentialCtrl` test double
- `cred_darwin.blood` — native Darwin Keychain `CredentialHost.Live` layer over `KeychainSys` (fails `CredentialError.Unsupported` on non-Darwin targets)
- `darwin/` — Darwin Keychain shim (`keychain_darwin.h`, `keychain_darwin.m`; linked on macOS with `Foundation` and `Security`)
- `desktop_abi.h`, `desktop_stub.c` — C ABI header and Linux host with optional GTK 3 dialogs
- `mac/` — macOS implementation (`desktop_mac.m`) and native test files (`desktop_mac_test_hooks.h`, `desktop_mac_tests.m`)
- `win/` — Windows C23 Win32/COM implementation (`desktop_win.c`; dock badges and notifications return `Unsupported`)
- `desktop_tests.blood`, `cred_tests.blood`, `cred_darwin_tests.blood` — unit tests

## Check & test

```sh
blood check pkg/ui/desktop/
blood test pkg/ui/desktop/
```

## Linux file dialogs

On Linux ELF targets, make GTK 3 development headers visible to the C compiler.
For example, point `BLOOD_CC` at an executable wrapper containing:

```sh
#!/bin/sh
exec clang $(pkg-config --cflags gtk+-3.0) "$@"
```

Blood links the optional libraries when the compiler finds the GTK headers.
Without them, open and save still return `Unsupported`. A GTK-enabled binary
needs the GTK 3 runtime and an available display. Call the synchronous dialogs
on the GTK main thread. The chooser accepts local files or directories, but
cannot select both in one dialog. Save asks before replacing an existing file.
These dialogs have no parent window and do not use the FileChooser portal.

From this directory, test the GTK implementation on a virtual display:

```sh
cc -std=c11 -I. -Wall -Wextra -Werror linux/dialog_test.c desktop_stub.c \
    $(pkg-config --cflags --libs gtk+-3.0) -o dialog-test
GSETTINGS_BACKEND=memory timeout 20 xvfb-run -a ./dialog-test
```
