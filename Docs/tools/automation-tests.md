---
title: "Running automated tests and pre-commit checks"
description: "Run DreamGUI's automated test suites: the 12 presets including Quick and All, minimum test counts of 2986 for Quick and 3303 for All, exit codes, reports, pre-flight and static checks, the packaged text smoke test, and the Tools/Bench benchmarks."
---

The `DreamGUITests` module runs in the editor; test names look like `DreamGUI.Button.ATapOnTheButtonClicksItOnce`, and tween tests use the `DreamTween.*` prefix. In 1.1.0, `Tools/Tests/presets.json` sets the minimum test count for `Quick` to **2986** and for `All` to **3303**; when fewer tests actually run than the minimum, the runner cannot judge the result, and the report lists the real count.

The full pre-release check is broader than the test suite: on Win64 it runs BuildPlugin and the packaged Development text smoke test; Android and Quest smoke tests are recorded separately. For platform scope see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

The Niagara compatibility test uses `NS_DreamUITest_Unsupported` to check that DreamGUI reports the GPU sprite and draws only the CPU sprite. Keep the GPU emitter's local fixed bounds at the system's extent of 200 cm on each side of the origin. After rebuilding the fixture from `DreamSource/FX/Tests/`, run `DreamGUI.GeneratedAssets.ForgetFullPaths /DreamGUI/Tests/Niagara` in the editor console before committing the package.

<a id="quickest-run"></a>

## The quickest way to run

In the editor console:

```text
Automation RunTests DreamGUI
```

or headless:

```powershell
UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests DreamGUI" -unattended -nopause -NullRHI -TestExit="Automation Test Queue Empty"
```

`RunTests` splits the filter on `+` and ORs the terms: `StartsWith:X` matches names starting with `X.`, `^X$` matches exactly, `Group:X` expands an ini group, and anything else is a case-insensitive substring. A filter cannot contain commas, semicolons or quotes — `-ExecCmds` splits on commas and the Automation command on semicolons.

Under `-nullrhi` the engine drops all tests flagged `NonNullRHI` (the ones that read pixels) by itself; these tests need `-RenderOffScreen` to provide a real RHI without a window. Navigation fixtures without an active scope must explicitly select the input mode they need and restore it afterwards; a host can legitimately set `InputModeWithoutScope=Game`, in which mode the built-in arrow and paging keys do not operate an unscoped HUD, and menu integration tests should create a real scope instead of changing the host fallback setting.

<a id="the-runner"></a>

## The runner: Invoke-DreamGUITests.ps1

For daily use, use `Tools/Tests/Invoke-DreamGUITests.ps1`. It handles pre-flight, static checks, build, module manifest, run and verdict, and reports how many tests actually ran. Requirements:

- PowerShell 7.2 or newer (`pwsh`);
- Python 3.8 or newer on `PATH` (command name `python`);
- git;
- an Unreal editor and a project (the test host is used by default, see below).

```powershell
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1                        # Quick：构建后跑无头套件
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Preset Rhi -NoBuild
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Filter "StartsWith:DreamGUI.Button" -Repeat 5
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Project <path>\MyGame.uproject -Engine <engine root>
```

It does six things in order:

<a id="pre-flight"></a>

### Pre-flight

The engine and project exist; the report directory is not on drive C (`-AllowSystemDrive` or the environment variable `DREAMGUI_ALLOW_DRIVE_C=1` allows it); Python responds; no editor process has that `.uproject` on its command line. An open editor holds the DLLs the build needs to replace (LNK1104) and shares `Saved` with the run, so the runner refuses to run and exits `2` unless `-AllowEditorOpen` is added. `-SkipIfEditorOpen` exits `0` immediately when it detects that an editor is open.

Which project: `-Project`, otherwise `DREAMGUI_TEST_PROJECT`, otherwise the test host when it exists. The plugin under test is the project's `Plugins/DreamGUI`; it need not be the checkout the runner lives in; the runner banner prints its path, branch and commit. Engine: `-Engine`, otherwise `DREAMGUI_ENGINE`.

<a id="static-checks-stage"></a>

### Static checks

Runs `python Tools/Tests/static_checks.py`; rules are below. `-SkipStaticChecks` skips it.

<a id="build-stage"></a>

### Build

Builds the whole editor target, with `-NoEngineChanges`: any build that would recompile or rewrite anything in the engine is refused before the first action. **Never use `-Module=`**: a restricted build does not rewrite the plugin's module manifest, and a manifest missing a module makes the plugin fail to load as a whole. `-NoBuild` skips this step.

<a id="manifest-stage"></a>

### Module manifest

The plugin's `Binaries\Win64\UnrealEditor.modules` must carry the engine's BuildId and list every module that `DreamGUI.uplugin` builds into the editor, each with a non-empty DLL. This manifest is checked even with `-NoBuild`.

<a id="run-stage"></a>

### Run

`UnrealEditor-Cmd.exe` runs with `Automation RunTests <filter>` and the preset's arguments; after the preset's timeout (`-TimeoutMinutes` overrides it), the editor and everything it started are terminated. `-Repeat N` runs N times after one build, each in a fresh editor. Under `-Filter` the minimum test count defaults to 1.

<a id="digest-stage"></a>

### Verdict

`digest.py` judges from the engine's JSON report and logs. The final exit code is the maximum `Code` across runs (0 green, 1 red, anything else not judged), and `-Repeat` summarises by taking the worst run. The script's own traps and pre-flight failures exit with `2`.

<a id="presets-and-floors"></a>

## Presets and minimums

Presets are defined in `presets.json`; the runner owns the list and does not depend on the engine's ini groups. 1.1.0 has 12:

| Preset | What it runs | Editor arguments |
| --- | --- | --- |
| `Quick` | All `DreamGUI.*` and `DreamTween.*` tests except `DreamGUI.Pie.*` and `DreamGUI.Lifecycle.Smoke.*`; the default preset, minimum **2986**, timeout 20 minutes | `-nullrhi` |
| `Interaction` | Tests declared under `Private/Interaction` and `Private/Driver/Tests` | `-nullrhi` |
| `Designer` | `DreamGUI.Designer.*` and `DreamGUI.SpatialDesigner.*` | `-nullrhi` |
| `Spatial` | Anchor, callout, interaction, layout and 3D Designer panel readback | `-RenderOffScreen` |
| `Profiler` | Runtime recording, session changes, export and editor panel readback | `-RenderOffScreen` |
| `Rhi` | All tests flagged `NonNullRHI`, except the PIE layer's and the benchmark | `-RenderOffScreen` |
| `Validate` | Same as Rhi, under the RHI validation layer | `-RenderOffScreen -rhivalidation` |
| `Pie` | `DreamGUI.Pie.*` (its `NonNullRHI` tests run in `PieRhi`) | `-nullrhi` |
| `PieRhi` | The `NonNullRHI` tests of `DreamGUI.Pie.*`, on a real RHI | `-RenderOffScreen` |
| `Exit` | `DreamGUI.Lifecycle.Smoke.*`, then the editor exits by itself and its log is searched afterwards | `-nullrhi` |
| `Perf` | The benchmark `DreamGUI.Performance.*`, alone in its editor | `-RenderOffScreen` |
| `All` | Everything, in one editor using a real RHI; minimum **3303** | `-RenderOffScreen -dpcvars` |

`All` turns off GPU Scene's reserved buffers (`-dpcvars`) because the suite creates too many worlds: each test world's scene reserves 8 GiB of GPU address space, destroyed worlds keep their scene until the next garbage collection (about a minute apart in the editor), and at twenty worlds per second the process runs out of address space within seconds, after which D3D12 removes the device. Headless, the same worlds consume no GPU resources.

The script's built-in help text only lists 9 presets (missing `Exit`, `PieRhi`, `Perf`); the list in `presets.json` and what actually runs are authoritative. Each preset has a **minimum**: the least number of tests that must actually run, with fewer being an infrastructure failure (exit code `2`). It prevents a plugin that loaded without its test module from passing as "0 tests, 0 failures"; minimums only go up, and the report lists the real count.

<a id="exit-codes-and-reports"></a>

## Exit codes and reports

| Code | Meaning |
| --- | --- |
| `0` | Green: every test that ran passed, except known issues |
| `1` | Red: at least one test that is not a known issue failed |
| `2` | Not judged: static checks, build, manifest, a crash, an ensure, a timeout, missing report, fewer tests than the minimum, declared tests that should have run but did not, or the editor exiting with a non-zero exit code |

**A run with an ensure is not green**, even if every test passes: an ensure is a bug the tests did not assert on. `known-issues.json` lists tests that are currently deliberately red (with reason, decision and date); listed failures are not counted, but crashes, ensures or timeouts still count. When a listed test passes, the summary says so, and you should remove that entry so the next regression turns red again.

Reports go to `<project>\Saved\DreamGUITestReports\<timestamp>-<Preset>\` (`-ReportDir` moves the root directory). Read `summary.md` first: verdict, counts, each failure with its first error, known issues, ensures, crashes, slow and flaky tests. Beside it are `digest.json` for scripts, the engine's own `index.json` / `index.html`, the editor log `run.log`, and the output of each earlier step. The report root keeps `latest.txt` and `history.csv` — one line per test per run; in clean-workspace runs, a test that both passed and failed at the same commit under the same preset is listed as **flaky**.

Pixel test comparison images go to `<project>\Saved\DreamGUITests\Captures\<name>.png`; when they mismatch, the adjacent `<name>.diff.png` marks differing pixels in magenta. Goldens live in `Source/DreamGUITests/Resources/Golden/`. A picture without a golden yet passes with a warning: look at it, and once it is right, copy it there. When a renderer change is intentional, adding `-DreamGUIWriteGoldens` to the editor command line overwrites every picture with its golden. The `Perf` preset writes `Saved/DreamGUITests/Perf/Benchmark.json` and a CPU trace, read by `perf_report.py show / compare / insights`; nothing fails because of timing — a number is only meaningful next to another run on the same machine.

<a id="static-check-rules"></a>

## Static checks

```powershell
python Tools/Tests/static_checks.py
python Tools/Tests/static_checks.py --list-rules
```

These are cheap checks that run before the build: rules shaped like UHT and MSVC catch problems that would stop the build, and test rules hold the suite to its own conventions. At the end of a run it prints `N error(s), M warning(s), K allowed`.

| Rule | Level | Why |
| --- | --- | --- |
| `reflected-name` | error | UHT refuses a second reflected type or delegate with the same name |
| `shadowed-property` | error | UHT refuses a `UPROPERTY` that hides an ancestor `UPROPERTY` |
| `category-required` | error | BuildPlugin compiles the plugin as an engine plugin, where UHT refuses an exposed property or Blueprint-callable function without `Category` |
| `redeclared-function` | error | UHT refuses `UFUNCTION()` on an `override`, and a UPROPERTY named like an ancestor UFUNCTION |
| `ufunction-param` | error | UHT refuses a UFUNCTION parameter named like a class UPROPERTY |
| `param-hides-member` | error | C4458 is an error in this build |
| `test-unreadable` | error | A test the runner cannot read cannot be selected, counted or expected |
| `test-class-unique` | error | Two test declarations with the same class define `RunTest` twice |
| `test-path-unique` | error | The framework records tests by full name; the second one is lost |
| `test-path-format` | error | Presets, filters and the coverage matrix all read this name: `DreamGUI.<Area>.<Sentence>` |
| `test-flags` | error | Tests without `EditorContext` never run in the editor |
| `test-tags` | error | The framework files tags under the full name given, silently; a typo files them under a test that does not exist |
| `hand-fed-hit` | error | A test that feeds hit results directly to the event system tests a pointer nobody can produce — drive the pointer instead |
| `pixels-need-rhi` | error | Under `-nullrhi` nothing draws; a pixel test without `NonNullRHI` fails there, or worse, passes |
| `rig-needs-bindtest` | error | An unbound driver rig reports nothing to the test; a failing step does not fail the test either |
| `plan-label` | error | Plan labels do not belong in code, test names or comments |
| `eol` | warn | Mixed line endings make every later diff of the file noisy |
| `layering` | error | A lower-layer module that includes a higher layer cannot be split from it |
| `layering-stale` | error | The list of edges still to split only shrinks; an edge that no longer exists must be removed from the list |
| `engine-private-path` | error | The engine's `Private`/`Internal` headers change without warning; the plugin reads the engine only through public headers |
| `preset-names` | error | Screens change appearance by naming another preset, so every preset in `DreamSource/UI/Presets/` must declare the resources and styles that `Default.dui` declares |

Findings that should be kept can be allowed in place (on that line or the line above), or written into `static-checks-allow.json` (path glob, optional regex, reason):

```cpp
HitContainer.HitResult.Widget = Target;   // static-checks: allow(hand-fed-hit) 这个测试针对事件系统处理给定命中
```

**The layering rules** keep runtime files within the module layers: at the bottom are `DreamGUIRenderer` and `DreamTween`, then core `DreamGUI`, input `DreamGUIInput`, the side-by-side `DreamGUIControls` and `DreamGUIExtensions`, and at the top `DreamGUISamples`; `module-owners.csv` says which module each file belongs to, a file may include only headers of its own module and lower layers, and not of higher layers or sibling modules (`layering`); includes that still do so are listed in `layering-allow.json`, and that list only gets shorter.

**Coverage matrix**: `Tools/Tests/COVERAGE.md` is a table of "control × input method × configuration", where each cell is either covered by a driver test, declared not applicable with a reason, or a hole. Tests claim cells with tags (`[Pointer]`, `[Touch]`, `[Nav]`, `[Text]` × `[Animated]`, `[Disabled]`, `[Scaled]`, `[World]`); `coverage_matrix.py` draws the table, and `--fail-on-holes` turns it into a gate. Day to day there is also `Tools/Tests/Invoke-DreamGUINightly.ps1` (moves the host's plugin worktree to a commit, runs a set of presets, writes a summary and compares it with the last one) and an optional pre-push hook `Install-DreamGUIHooks.ps1` (runs `Quick` before pushing).

<a id="the-test-host"></a>

## The test host

`Tools/TestHost/` is a minimal Unreal project that exists only to build DreamGUI and run the suite, separate from the project you actually work in:

- **Your editor can stay open**: the host's `Plugins/DreamGUI` is a separate **git worktree** of the DreamGUI repository, with its own `Binaries/` and `Intermediate/`, so building and running it does not touch what your editor has loaded.
- **Other sessions cannot change it**: it tests the committed content checked out in its worktree, not the uncommitted state of your working copy.
- **"The project builds" is not "the plugin builds"**: the host enables only DreamGUI and Enhanced Input and has no code of its own (apart from the smoke probe below), so it can expose dependencies the plugin forgot to declare; it uses `UDreamGameViewportClient`, as the README requires of games.

```powershell
pwsh -NoProfile -File Tools\TestHost\New-DreamGUITestHost.ps1 -WhatIf   # 看看它要做什么
pwsh -NoProfile -File Tools\TestHost\New-DreamGUITestHost.ps1 -Root <host dir> -RepoPath <DreamGUI checkout> -Branch <branch>
```

The script can be re-run at any time: missing template files are added, matching ones are left alone, differing ones are listed and kept (`-Force` replaces them and keeps a `.bak` of each old file); an existing worktree is never deleted, reset or switched. `-Root` is refused on drive C by default unless `-AllowSystemDrive`. Afterwards, the runner uses the host automatically when the host's `.uproject` exists.

Every host run loads **old-asset fixtures**: widget Blueprints and a level saved by the plugin at 1.0.0 (the baseline later versions must keep loading), along with a snapshot of what they held when saved. The `DreamGUI.Compatibility` tests compare them with the snapshot, so classes moved or renamed without a redirect, or properties lost in a change, show up here. The first fixture set was saved on 2026-09-28, before any class moved between modules, and could only load through the plugin's CoreRedirects; from 1.0.0 no redirects are carried, so it was replaced by a set saved by 1.0.0. Fixtures are inputs, never outputs — the command that writes them refuses to overwrite an existing fixture.

<a id="packaged-text-smoke-and-release-gate"></a>

## Packaged text smoke test and release gate

The rest of the suite runs in the editor on uncooked content; this one is a **packaged game**. One screen of text cases covers problems exposed only by cooking and packaging presets: reading fonts from cooked bytes, per-culture fallback, colour emoji, small text drawn from coverage glyphs, a justified paragraph, Japanese line breaking and the safe zone. The probe records field by field, then compares against a run of the same build on uncooked content.

| Part | Location |
| --- | --- |
| Screen | `Tools/TestHost/Template/DreamSource/UI/TextSmoke.dui`, copied to the host's `DreamSource/UI/` |
| Assets | `/Game/DreamGUISmoke`, generated by `Tools/TestHost/make_text_smoke_assets.py` |
| Probe | `DreamGUIPackagedSmoke.cpp` in the host's game module, enabled by `-DreamGUITextSmoke=<dir>`, works in Shipping too |
| Comparison | `Tools/Tests/compare_text_smoke.py`, exit code `0` when the two runs agree |

The probe waits for the player to be ready, puts `WBP_TextSmoke` on the viewport, waits until every glyph has landed and small text has settled, then writes `TextSmoke.json` (each text's display list, the fonts' answers, fallback entries, ICU fallback, safe zone, frame times, the `DreamGUI.Memory Json` memory report) and a viewport screenshot `TextSmoke.png`, then asks the game to exit.

The full flow includes: building the editor target, generating assets, building the game target in Development and Shipping, an uncooked reference run, cooking and packaging with `-I18NPreset=EFIGSCJK`, the packaged run and the comparison. It builds two targets and cooks, taking about an hour on the author's machine; the official advice is to write it as a script and run it in the background, with full commands in `Tools/TestHost/README.md`. Before release, first run **BuildPlugin** on Win64 (compiles the editor, Development game and Shipping game targets), then run the **packaged Development text smoke test**; separate records for Android phones and Quest 3 are counted on their own. For fonts and packaging background see [Packaging, platforms and known limits](../troubleshooting/platforms.md) and [Glyph packs, font diagnostics and packaging](../features/glyph-packs.md).

<a id="benchmarks"></a>

## Benchmarks

`Tools/Bench` holds the two scenarios behind DreamGUI's performance work, each representing the worst case for a kind of UI; they can run in the editor's PIE or in a `-game` process of the editor binary:

| Mode | Scenario | Where the cost is |
| --- | --- | --- |
| `screen` | 5,000 buttons on one screen-space canvas, all spinning at once after clicking Play, round after round | Game thread: animation players, render layers, canvas updates |
| `world` | 2,688 world-space button panels in a level, each an independent Actor and canvas, each playing animation | Both threads: per-panel processing on the game thread, one draw per panel on the render thread |

**These scenarios are not in the plugin repository**: they belong to the content of a project using DreamGUI and must be copied to the test host's `Content` before running. The screen wall is a widget Blueprint (root node containing these buttons, with a `Button_On_Clicked` event or a row with a `CallAnimation` function), specified by `-ScreenWidget`; the world wall is a level made of `DreamWorldWidgetActor`s, specified by `-Map`. The defaults are the names used in the development project.

<a id="generated-world-workloads"></a>

### Generated world workloads

Run from the plugin root in a built host; this pair of tests needs no benchmark map or extra assets:

```powershell
pwsh -NoProfile -File Tools/Bench/bench_world_xr.ps1 -Project '<host>/DreamGUITestHost.uproject' -Engine '<UE_5.8>' -Panels '100,500,1000,3000' -Samples 30 -Warmup 5
```

Each scale runs one headless session, measuring static content, animated content, moving panels and panels outside the field of view with LOD off and on; the second test compares two rays with the spatial index disabled and enabled, including when all root nodes are moving. The ray test compares hit results only, without pose writes or physics. Both are **game-thread CPU measurements** under NullRHI and cannot determine GPU time, display latency or headset frame rate. Each session writes new samples, logs and automation index for that run under `Saved/DreamGUIBench`; read `summary.md` for medians and P95. Missing tests, any ensure, stale data or mismatched statistics invalidate the session; disable debug drawing during measurement and avoid other builds at the same time.

<a id="session-options-and-report-scripts"></a>

### Session options and report scripts

```powershell
$env:DREAMGUI_TEST_PROJECT = '<host>\DreamGUITestHost.uproject'
$env:DREAMGUI_ENGINE = '<engine root>'

pwsh -File Tools/Bench/bench_launch.ps1 -Mode world -Tag w1 -Csv 1          # PIE，动画窗口的 CSV profile
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Tag s1 -Game -Csv 1   # -game：帧里没有编辑器 UI
pwsh -File Tools/Bench/bench_series.ps1 -Runs world:warm,world:w1,world:w2,screen:s1,screen:s2 -Report r1
```

All output goes to `<host>/Saved/DreamGUIBench`: copied logs, traces (`-Trace 1`) and samples (`-Sample 1`). `bench_launch.ps1` is one session: it starts the editor driven by `bench_run.py`, measures the idle window first and then the animated window, and prints `[DreamPerf]` lines (frame count, average, median, P95, max). It stops only processes it started itself, and refuses to start while an editor for the same project is running; during the session it turns off the test host's two verification switches (`r.DreamUI.VerifyPartialPrepare`, `r.DreamUI.VerifyKeptPointers`), whose cost is exactly what these shortcuts save.

| Option | Effect |
| --- | --- |
| `-Mode` / `-Tag` | `screen` or `world`; the name of this run, which traces, samples and copied logs are named after |
| `-Game` | Use a `-game` process on the editor binary instead of PIE |
| `-Map`, `-ScreenWidget` | The level; the widget class of the screen wall |
| `-Csv 1`, `-Trace 1`, `-TraceChannels` | A CSV profile, an Insights trace, extra trace channels (such as `DreamUIDetail`) |
| `-StatsCmds` / `-AbCmds` / `-SetupCmds` | Commands to run at the start and end of the animated window (separated by `;`, e.g. `DreamUI.Stats`); commands to run after measuring side A in an A/B comparison; commands the same on both sides of the whole session (e.g. `r.DreamUI.RenderLayers 0`) |
| `-Warmup`, `-Window`, `-Rounds` | Warm-up seconds, measurement window seconds, number of rounds |
| `-Sample 1`, `-SamplePhase` | Sample the game thread with `StackSampler.cs` during the `window`, `all`, `edges` or `ends` phase |
| `-Cursor` | Where the pointer rests: `away` (top-left, no ray entering the wall), `center` or `keep` |

| Script | Effect |
| --- | --- |
| `bench_series.ps1` | Runs several sessions and aggregates the median of each session's CSV into one report; labels starting with `warm` are excluded |
| `csv_summary.py` | Median, average and P95 of each column of a CSV profile (`--columns=`, `--dir=`) |
| `csv_spikes.py` | How many frames exceed each budget, and frames exceeding `--over=` plus adjacent frames |
| `insights_top.py` | The heaviest timers of a trace within a region (`--region DreamPerf_Anim_A`), per frame |
| `frame_breakdown.py` | The slowest frames of a trace, breaking down what makes up each spike frame by frame |
| `run_sampler.ps1`, `StackSampler.cs`, `cmp_samples.py` | A sampling profiler for a thread of a running process, and comparison of two reports |

<a id="small-text-under-motion"></a>

### Small-text example under motion

Small text (20 device pixels and below) is drawn from coverage glyphs and must repaint when it moves off the device pixel grid. Its cost can be A/B tested in one session: coverage on for side A, off for side B (`DreamGUI.Text.SmallTextCoverage 0`):

```powershell
# 跑两次：构建后的第一次启动会在后台编译着色器，应丢弃
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag covwarm -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0'
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag cov1 -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0'
# 两面都关闭渲染层
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag cov2 -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0' -SetupCmds 'r.DreamUI.RenderLayers 0'
```

The screen wall's labels are the buttons' own 16 px text, so small text is everywhere, and 5,000 buttons start spinning in the same frame. Compare `[DreamPerf] screen anim A` with `anim B` (the CSV covers only side A), and read counters from `DreamUI.Stats` at the start and end of each side. The following indicate a problem: the worst frame of each round's first frame (when each button starts spinning) is 5 ms or more higher than side B; during scrolling, per-frame `TextMoveRepaints` is close to the number of moving texts (repainting on every move); once animated text becomes render layers, per-frame `SmallTextPlacements` is close to the number of animated texts; `CoverageFlushes` is not 0 in steady rounds. Coverage never runs in world space, so the two sides should not differ on the world wall.

The in-editor fixed-scene version of the same question is the `Perf` preset's rendering benchmark: labels slide 0.37 pixels per frame, scroll in whole pixels, tween scale, rotate (render layers on and off), scale and pulse colour, with each motion timed with coverage on and off; results go to `Saved/DreamGUITests/Perf/Benchmark.json`.

<a id="reading-the-numbers"></a>

### Rules for reading the numbers

- **Discard the first launch after a build**: shaders compile in the background and that run is slower. `bench_series.ps1` runs labels starting with `warm` and excludes them from the report.
- **Compare within the same run**: numbers from different dates, or before and after something else on the machine changes (another program, a second monitor, an occluded window), are not comparable; a 60 FPS frame-rate cap hides differences until it no longer can. Judge a change with an A/B within one session (`-AbCmds`), or look at the function's share in a sampling profile.
- **PIE pays for the editor**: about half of PIE's game thread is the editor's own UI; `-Game` excludes it, and a packaged build excludes the rest.
- **A trace itself costs frame time**: on the author's machine each timing scope is about 0.3 µs; measurement sessions run with `-Trace 0`, and breakdowns use a separate session with tracing. DreamGUI's per-canvas, per-widget and per-player scopes are on a separate `DreamUIDetail` channel, off unless specified in `-TraceChannels`.

Packaged builds can also benchmark the world wall (it plays its own animation): cook and package the world-wall level with `RunUAT.bat BuildCookRun`, run the packaged game with `-csvCaptureFrames=1800 -ExitAfterCsvProfiling` (exits when capture ends), then read the new CSV with `csv_summary.py`. Note: add `-DisableAdaptiveUnity` to the build (the host's plugin is a freshly synced git worktree, adaptive unity treats every file as being edited, and compiling several hundred files one by one can take over an hour); the world-wall level has no PlayerStart, so the default view looks at the panels from behind and the first few frames are still loading (this does not affect the median but affects the average); the screen wall needs editor Python to put widgets on screen, and packaged builds have no Python, so test it with `-Game` instead. Full commands are in `Tools/Bench/README.md`.

<a id="minimum-before-commit"></a>

## Minimum checks before committing

1. Changed `.dui`: first run `pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 check -All` (or `check` through DreamMCP); after compiling, use `layout` to check multiple viewports; for how to use these tools see [DreamMCP, scripting and the VS Code workflow](mcp-scripting.md).
2. Changed code or tests: run `python Tools/Tests/static_checks.py` and `pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Preset Quick`; on failure, read `summary.md` and DUI diagnostics first ([Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md), [Diagnostic codes](../diagnostics/index.md)).
3. Changed Web/desktop layout or packaging-related paths: run at least the relevant presets such as `Spatial`, `Profiler` and `Rhi`; before release, run BuildPlugin and the packaged text smoke test on Win64 according to the gate in [Packaging, platforms and known limits](../troubleshooting/platforms.md).
4. For contribution flow and conventions see [Contributing](../contributing/index.md); for version differences see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).
