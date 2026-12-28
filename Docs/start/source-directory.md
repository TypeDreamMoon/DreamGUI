---
title: "Source directories and legacy DUI folders"
description: "This page explains how to determine the .dui source directories for a project and the plugin, resolve the three path forms, handle legacy DUI/ folders and migration notifications, and covers the symbol and diagnostics files the editor generates."
---

`.dui` is source, not an asset. It lives in `DreamSource/UI/` in the project or plugin and is found through the source directory setting; the `DUI/` directory used by earlier versions is still read but deprecated. This page covers how the source directory is chosen, how relative paths resolve, how to migrate the old directory, and which files the editor generates alongside it. For the overall layout of the settings pages see [Project Settings and default assets](settings.md).

<a id="source-directory-rules"></a>

## Source directory rules

DreamGUI has two sources for its source roots:

| Source | Location | Configurable |
| --- | --- | --- |
| Project source root | `<Project>/<SourceDirectory>`, default `<Project>/DreamSource/UI/` | Yes, Project Settings ▸ Dream Source ▸ UI |
| Plugin source root | `<Plugin>/DreamSource/UI/` | No, fixed |

`DreamSource/` is the directory where each Dream plugin keeps its text sources, split into folders by purpose: `DreamSource/UI/`, `DreamSource/Shader/`, `DreamSource/FX/`, etc. 1.1.0 moved Shader and Niagara definitions to `DreamSource/Shader/` and `DreamSource/FX/`; the generated asset paths are unchanged.

**Do not put `.dui` under `Content/`.** It is source, not an asset: under `Content/` it is walked by the cook, appears as a file that cannot be opened in the Content Browser, and does not make the Blueprint asset's hierarchy source correct either.

<a id="project-source-directory-setting"></a>

### The project source directory setting

In **Project Settings ▸ Dream Source ▸ UI**, enter a path relative to the project directory in **Source Directory**. The default is `DreamSource/UI`, saved in `Config/DefaultDreamSource.ini`:

```ini
[/Script/DreamGUI.DreamUISourceSettings]
SourceDirectory=(Path="DreamSource/UI")
```

- The path is relative to the project directory; the VS Code extension reads this same file.
- Empty values or absolute paths are treated as the default `DreamSource/UI`: absolute paths cannot move with the project to another machine, and the VS Code extension reads the same ini and only accepts relative paths.
- The plugin's source root is not configurable; the plugin's own `.dui` files are always found under `<Plugin>/DreamSource/UI/` (falling back to the old `<Plugin>/DUI/` only when not found).

The order matters when changing the setting: put the existing `.dui` files in the new directory first, then change the setting. If the new directory does not exist yet while the old `DUI/` does, resolution keeps using `DUI/` (see the next section), which easily makes it look like the setting did not take effect.

<a id="resolution-and-legacy"></a>

## Resolution order and the old DUI/

Each time the project source root is resolved, the directory actually read is chosen in this order:

| Configured `DreamSource/UI` | Old `DUI/` | Actually read | Notice |
| --- | --- | --- | --- |
| Exists | Does not exist | `DreamSource/UI/` | None |
| Exists | Exists | `DreamSource/UI/` | `DUI/` is ignored: merge anything still stored there, then delete it |
| Does not exist | Exists | `DUI/` | `DUI/` is deprecated: migrate to `DreamSource/UI/` |
| Does not exist | Does not exist | None | None; the editor uses `DreamSource/UI/` for new files |

Details and exceptions:

- **The old directory is still read, with no end date.** A project with only `DUI/` keeps working; each editor session shows one reminder: a warning in the Output Log and a notification with **Migrate**, **Don't show again** and **Later** buttons (see the next section).
- **When both directories exist, only the new one is read.** Files in the old directory are not seen unless you merge them into the new directory under the same relative paths and delete the old directory. The same per-session warning and notification appear, but the only buttons are **Don't show again** and **Later** (there is no migratable target; **Migrate** appears only when only the old directory exists).
- **Old plugin directories only log.** If `<Plugin>/DUI/` is still the plugin's source directory, no notification appears; only one warning in the Output Log suggests migrating to `<Plugin>/DreamSource/UI/`.
- **Writing the setting back to `DUI` by hand does not count as the old directory.** If `SourceDirectory` is intentionally set to `DUI`, the configured directory and the old directory point to the same path and the "old directory ignored" check is not triggered; it is equivalent to explicitly asking to use it.
- Warnings are logged once per "source root" per session, not repeated every frame. When old and new directories contain files with the same name, only the copy in the new directory resolves; the old copy does not participate.

<a id="migration-notification"></a>

### Migration notification

Only when the project has an old `DUI/` and uses it does the editor show a notification with three buttons:

- **Migrate**: moves `DUI/` to the configured directory. **Refused** when the target directory already exists, because that would overwrite or confuse the contents of both sides; merge manually or delete the target directory first.
- **Don't show again**: stops showing this notification on this machine; the warning in the Output Log remains.
- **Later**: dismisses the notification for now and shows it again next session.

The VS Code extension also provides the corresponding command **DreamUI: Migrate DUI/ to DreamSource**, with the same effect as migrating in the editor. An old `DUI/` under the plugin directory only logs and offers no notification.

When both directories exist, the notification also appears but without the **Migrate** button (it says to merge the old directory's contents and delete it; the only buttons are **Don't show again** and **Later**).

<a id="manual-migration"></a>

### Manual migration steps

1. Close the editor (avoid moving files while they are being watched or compiled).
2. Move all files under `DUI/` to `DreamSource/UI/` **keeping their relative paths unchanged**. For example, `DUI/Panels/Settings.dui` moves to `DreamSource/UI/Panels/Settings.dui`.
3. If both directories exist, first merge files from the old directory that are missing from the new one, then delete the old `DUI/`.
4. Check in the editor that the deprecation/ignore warnings for the old directory are gone, then open a few Blueprints with text-based hierarchies and recompile to confirm their hierarchies are fine.

Moving changes no file contents or asset references: the Blueprint `SourceFile` and `use` store paths relative to the source root, so after resolving into the new directory the result is the same.

<a id="legacy-generated-files"></a>

### Old generated files to delete after migrating

- `DUI/.dui-symbols.json` and `DUI/.dui-diagnostics.json`: the old symbol and diagnostics files. Migrate deletes them; you can delete them too when migrating manually. This data is now written to `Intermediate/DreamSource/ui.db`.
- `Saved/DreamGUI/Bridge/`: the old bridge directory between the editor and the VS Code extension. 1.1.0 no longer reads or writes it, and the extension uses the new location too; leaving it is harmless, but you can clean it up.

<a id="path-resolution"></a>

## How paths are written and resolved

`SourceFile` in Blueprint class defaults and `use` in `.dui` both accept the same path forms:

| Form | Meaning |
| --- | --- |
| `Panels/Settings.dui` | Bare relative path: search the project source root first, then each enabled plugin's source root in plugin manager order, taking the **first** root that has the file |
| `Plugin.MyPlugin:Panels/Settings.dui` | That plugin's source root (`<Plugin>/DreamSource/UI/`, falling back to the old directory) |
| `D:/Work/Proj/DreamSource/UI/Panels/Settings.dui` | Absolute path, used as is |

Rules and boundaries:

- **A bare relative path takes whichever root has it, so the same relative path in two roots is ambiguous.** When you need to point at a plugin file explicitly, use the `Plugin.Name:` form. When a file picker or `use` needs predictable results, prefer the qualified form.
- **When nothing is found, the project's candidate path is returned.** The resolver never returns an empty string; it gives the project's candidate file location so later diagnostics can print a path; the error also includes the path the author wrote, the resolved absolute path and the source roots searched.
- **When `Plugin.X:` names a plugin that is not enabled**, the resolution cannot give a real path and the diagnostic names that plugin; first confirm the plugin is enabled and has a source directory.
- **The file picker saves portable paths.** When choosing a file with `Set Source File...` or `use`, files under the project source root are saved relative, files under a plugin source root are saved as `Plugin.X:...`; files outside all source roots keep an absolute path (rejecting them would make the file picker silently discard your choice), but such paths are only valid on the current machine.
- **Source paths are unrelated to asset paths.** Where a `.dui` comes from is decided by `SourceFile`; the `class` line in the file only does class path validation and localization namespace; when it differs from the Blueprint package path the compile only gives a DUI6003 warning and does not change which file the hierarchy comes from. See [Creating your first text widget Blueprint](first-widget.md) for details.

Example:

```dui
use "Settings/SettingsLibrary.dui"
use "Plugin.MyPlugin:Panels/Row.dui" as Row
use /Game/UI/WBP_Slider as Slider
```

The first line is a bare relative path; the second explicitly takes the file from plugin `MyPlugin`; the third is an asset class (not `.dui`) using the `use ... as` asset form and does not go through source roots. The first two lines both resolve source roots in "project first, then plugins" order.

<a id="generated-files"></a>

## Generated files the editor writes

Besides `.dui` source files, the editor generates the following files; none of them need version control:

| File | Description |
| --- | --- |
| `Intermediate/DreamSource/ui.db` | SQLite database: the `symbols` table stores tags, properties, enums, events and view models the compiler knows; the `diagnostics` table stores each `.dui` compiled in this session and its problems. Both the VS Code extension and DreamMCP's `diagnostics` read it. Only written when the project has a source folder |
| `Intermediate/DreamSource/UI/Bridge/` | Directory where the VS Code extension and the running editor exchange messages |
| `<source folder>/DreamUI.code-workspace` | Workspace file rewritten for the current source root and opened by Tools ▸ Open DreamUI Workspace (VSCode) |

Contents under `Intermediate/DreamSource/` are rebuilt automatically and are not version-controlled. It replaces `DUI/.dui-symbols.json`, `DUI/.dui-diagnostics.json` and `Saved/DreamGUI/Bridge/` from earlier versions; Migrate deletes the first two json files, and apart from that the plugin no longer reads or writes them. The `diagnostics` in `ui.db` is rewritten per transaction after each compile; a clean compile writes an empty array to clear error markers in external editors.

A project using DreamGUI roughly looks like this:

```text
MyProject/
  Config/
    DefaultDreamGUI.ini
    DefaultDreamSource.ini
    DefaultEngine.ini
  Content/
    UI/
      WBP_HelloDreamGUI.uasset
  DreamSource/
    UI/
      HelloDreamGUI.dui
      DreamUI.code-workspace
  Intermediate/
    DreamSource/
      ui.db
  Plugins/
    DreamGUI/
```

<a id="changes-in-1-1-0"></a>

## Source directory changes in 1.1.0

- The default project source directory changed from `DUI/` to `DreamSource/UI/`. Projects with only `DUI/` keep working; when both exist, only `DreamSource/UI/` is read.
- Shader and Niagara definitions moved to `DreamSource/Shader/` and `DreamSource/FX/`; generated asset paths are unchanged.
- Editor symbols and diagnostics data moved into `Intermediate/DreamSource/ui.db`, and the bridge directory moved to `Intermediate/DreamSource/UI/Bridge/`.
- Starting in 1.1.0, Blueprints with text-based hierarchies can load their saved hierarchy directly when the source file has not changed; for complete upgrade steps (including 1.0.0 assets, property tween and input behavior changes) see [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md), and for a summary of version differences see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).

<a id="source-directory-problems"></a>

## Common problems

| Symptom | Cause and fix |
| --- | --- |
| Compile reports DUI6001, saying the file cannot be opened | The message gives the path as written, the resolved path and the roots searched. Check the `SourceFile` form, whether the file really is under a source root, and whether the plugin in `Plugin.X:` is enabled |
| You changed a file but the compiler does not see it, or says the file has old contents | When `DreamSource/UI/` and `DUI/` both exist, only the former is read; merge files you still need into the new directory and delete the old one |
| The Migrate button is refused | The target directory already exists; manually merge same-named files from both sides and resolve conflicts first, then migrate or delete the old directory directly |
| You changed `SourceDirectory` but it still reads `DUI/` | The new directory does not exist yet while the old `DUI/` does. Create the directory and move files in first, then change the setting |
| After moving to another machine the Blueprint cannot find its source file | `SourceFile` stores an absolute path (only when the file is outside source roots); move the file into a source root and re-select it with `Set Source File...`, or change it to `Plugin.X:` |
| Two plugins have the same relative path and the wrong file resolves | A bare relative path takes the first existing file in root order; use `Plugin.X:` to qualify |
| VS Code completion or diagnostics do not update | Confirm the project has a source directory and `Intermediate/DreamSource/ui.db` exists; check whether old `DUI/.dui-symbols.json` / `.dui-diagnostics.json` are still lying around |
| `.dui` was placed under `Content/` | Move it back to `DreamSource/UI/` (or a plugin source root); `.dui` is source and should not be cooked as an asset |
