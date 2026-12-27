# Project Acoustics localization

The plugin follows Unreal's language setting. English (`en`) is the source language. Use `ja` for Japanese, `ko` for Korean, `zh-Hans` for Simplified Chinese, or `zh-Hant` for Traditional Chinese. To try a language for one editor session, pass `-culture=ko` (or another language tag) when launching the editor. The rest of the editor may fall back to English if the engine lacks that translation.

The plugin ships compiled translations in `Content/Localization/ProjectAcoustics`. In packaged games, the host project controls which cultures and internationalization data are included.

## Update translations

1. Rebuild the editor target after changing C++ or reflected settings. GatherText reads property names and tooltips from the compiled modules.
2. Run the gather command below from the sample project root. It collects C++ and Python text, imports existing translations, compiles resources, and updates the PO files.
3. Edit the `msgstr` fields in the translated PO files. Preserve format arguments such as `{0}` and category separators such as `|`. Run the gather command again.
4. Run the check below. Commit the updated PO files, `.locres` files and `.locmeta` file. The manifest and archives are regenerated locally.

With `UnrealEditor-Cmd.exe` on the PowerShell path, gather and compile with

```powershell
$project = (Resolve-Path .\AcousticsGameUE51.uproject).Path
UnrealEditor-Cmd.exe $project -run=GatherText '-config=Plugins/ProjectAcousticsNative/Config/Localization/ProjectAcoustics.ini' -SkipNestedMacroPrepass -DisablePython -unattended -NullRHI -NoP4
```

To compare each compiled translation against its PO entry and check the Python bake status messages, run

```powershell
$check = (Resolve-Path .\Plugins\ProjectAcousticsNative\Tests\CheckLocalization.py).Path
UnrealEditor-Cmd.exe $project -run=PythonScript "-script=$check" -unattended -NullRHI -NoP4
```
