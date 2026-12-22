# WinSize3
My version of WinSize2, a tool which position windows to a previously stored size and/or position depending on the screen resolution
Just store it anywhere on your PC and make a link to your autostart menu folder
Use hot key Ctrl+Alt+Z to store the position of the active window.
If this window is opened again, it`s position will be restored.
For each screen resolution, you can store your own positions

Binary download: https://henry-kellner.net/Download/WinSize3.zip


## Scheduled startup (fork test build)

Open an elevated terminal under the Windows account that will use WinSize3.
Keep the executable at its final location. Use:

- `WinSize3.exe --install-task` — install or update a per-user logon task, with a 10-second delay and highest available privileges.
- `WinSize3.exe --task-status` — report installation state and executable path (exit 2 when absent).
- `WinSize3.exe --remove-task` — remove the managed task, without stopping the running app.

For PowerShell, use `Start-Process .\WinSize3.exe -ArgumentList '--install-task' -Wait`.
The task name is `WinSize3-<user SID>`; manually created tasks/Startup shortcuts are not modified. Remove your old startup entry yourself to avoid duplicate launches.
Moving the EXE requires running install again. Tray registration retries at two-second intervals and recovers after Explorer restarts.

## Test-build configuration compatibility

The upstream source omitted four private support components. This build provides
local replacements and uses RapidXML (see third_party/rapidxml/license.txt).
The config remains in the Public Documents WinSize3 folder. A successful first
save preserves the original as Config.xml.pre-fork.bak; unsupported/unreadable
files are not overwritten. Back up your existing Config.xml before testing:
compatibility with real upstream configuration files still needs verification.
