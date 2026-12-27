<div align="center">
  <img src="orbit.ico" width="72" alt="">

# Orbit

A read-only disk usage visualizer for Windows, built with [Blood](https://github.com/anomalyco/blood).
</div>

Choose a folder to see what takes up space. Each rectangle represents a file or an entire subfolder. Larger areas mean more bytes. Switch to the extension view to compare file types across the whole tree.

## Build and run

Use Windows x64 with Git, PowerShell, [Blood 0.0.24](https://github.com/anomalyco/blood/releases/tag/v0.0.24), LLVM with Clang and LLD, Visual Studio C++ Build Tools and a Windows SDK. See the [Blood Windows setup guide](https://github.com/anomalyco/blood/blob/v0.0.24/docs/windows-bootstrap.md) for installation details.

```powershell
git clone https://github.com/oruponu/orbit.git
Set-Location orbit
blood pkg fetch --frozen
New-Item -ItemType Directory -Force build | Out-Null
blood build orbit.main --release --frozen -o build/Orbit.exe
.\build\Orbit.exe
```

Click **Select folder** or **フォルダーを選択** and choose a folder or a drive. You can also pass a path on the command line. Use `.\build\Orbit.exe .` for the current directory or `.\build\Orbit.exe C:\` for a whole drive.

Orbit shows the file count and total size as the scan runs. Press **Esc** to cancel and return to the previous results. You can scan a drive without administrator privileges. Orbit reports any directories it cannot read in the skipped count.

## Language and appearance

Use the globe in the upper-right corner or press **Ctrl+Shift+L** to switch between Japanese and English without restarting a scan. Orbit starts in Japanese on Japanese-language Windows installations and English otherwise. It remembers the selection for the current user under `HKCU\Software\Orbit\Language`. Orbit keeps the current scan in memory and does not write folder paths or results to disk.

Orbit uses the Windows app color mode at launch. The folder picker's title and confirmation button follow the Orbit language. Windows supplies the remaining system dialog labels.

## Explore a folder

| Action | Control |
| --- | --- |
| Choose a folder | Ctrl+O |
| Enter a subfolder | Click its tile or the row with a folder icon |
| Go up one level | Backspace |
| Rescan the current folder and its contents | F5 |
| Stop scanning or clear a file selection | Esc |
| Locate an item in Explorer | Select a file and click **Show in Explorer** |
| Switch between items and extensions | **Items** / **Extensions** |

Opening a subfolder or moving back up within the scanned tree uses the results already in memory. Moving above the original folder starts a scan of its parent. Selecting a folder with **Ctrl+O** starts a new scan.

Changes on disk appear after a rescan. Press **F5** to update the current folder and its descendants. When you move up, the parent totals include those changes. Sibling folders keep their previous results. A failed or cancelled scan leaves the last successful results available.

The map groups small items to keep the display readable. The paged list includes zero-byte entries and individual items from grouped tiles. The extension view shows the five largest groups and combines the rest under **Other**.

Orbit reads directory metadata without opening each file. It sums logical file sizes in binary units and counts hard links once per path. It skips reparse points, including symbolic links and junctions. Physical disk allocation can differ, especially for sparse or compressed files.

## Development

```powershell
blood check --frozen
blood lint --frozen
blood test --frozen --engine native
```

The [Windows directory reader](directory.c) returns names and sizes together. Up to 12 readers process directories concurrently. The [background worker](worker.blood) adds each page to the [scan totals](scan.blood) as it arrives and schedules more work without waiting for slower directories. At most 64 reads are queued or in progress, including pages waiting for aggregation.

Cancellation stops new requests and lets outstanding reads finish so the worker can close their handles. With a single execution thread, Orbit reads one page at a time and yields between UI events.

The scanner, treemap layout and interface are written in Blood. The [Windows shell bridge](windows.c) handles the folder picker, Explorer integration, language preferences and color mode detection.
