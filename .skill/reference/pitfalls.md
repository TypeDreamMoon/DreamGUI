# Common pitfalls

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/troubleshooting/diagnostics.md` by `.skill/build-reference.ps1`.
Troubleshooting starts with the diagnostic code. Every message DreamGUI gives for a `.dui` carries a stable `DUInnnn` code: one cause maps to one code, codes are never renumbered or reused, wording may improve while the code stays, and tests assert on the code, not the wording. Complete per-code meanings, trigger conditions and fixes are in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/); this page gives the stage families, where to view output, the main codes, log categories, key commands and entry points for common faults.

<a id="the-eight-families"></a>

## The eight diagnostic families

Output has the form `File.dui(line,col): error DUI3001: …`: file name first, then a 1-based line and column, severity, code, and a sentence pointing at the problem text; with no location it degrades to `severity DUIxxxx: …`. The first digit indicates the stage where rejection happened:

| Family | Stage | Meaning | Code count |
| --- | --- | --- | --- |
| `DUI1xxx` | Lexer | Characters that cannot start any token | 7 |
| `DUI2xxx` | Parser | Tokens that cannot form syntax | 25 |
| `DUI3xxx` | Meaning | Syntax is valid but the tree is not: duplicate IDs, unknown types, etc. | 25 |
| `DUI4xxx` | Values | A value does not match the property written to | 9 |
| `DUI5xxx` | Building the tree | Reflection refuses the write, or the target object does not exist | 27 |
| `DUI6xxx` | Compiling into the Blueprint | `.dui` cannot be attached to its Blueprint | 25 |
| `DUI7xxx` | Write-back | The designer cannot write an edit into the text | 5 |
| `DUI8xxx` | Layout | A screen that compiles shows problems at some viewport size; reported only by DreamMCP's `layout` and `preview`, never fails compilation | 10 |

Most codes are errors, and errors fail compilation; **a parse failure keeps the Blueprint's previous hierarchy and does not clear it**. A few are warnings. The documentation overview lists six warnings: `DUI3008`, `DUI3013`, `DUI3023`, `DUI3025`, `DUI5007`, `DUI6003`; the per-code table of the same documentation set also marks `DUI5027` (visual state overlapping a timeline), `DUI6024` (translation does not fit) and `DUI6025` (translation has missing glyphs) as warnings. Here the per-code table and the source enum are authoritative; the overview list simply missed some. `DUI8xxx` has only warnings and info, and `DUI6024`/`DUI6025` only appear when DreamLoc is configured.

<a id="where-to-read-diagnostics"></a>

## Where to view diagnostics

- **Blueprint compile results and MessageLog**: during compilation, the diagnostics collected by the whole read go first into the Blueprint's compile results and are posted to the diagnostics mailbox; MessageLog lines themselves carry `file(line,col)` that can be double-clicked to jump.
- **Diagnostics mailbox and `Intermediate/DreamSource/ui.db`**: the diagnostics mailbox is the `diagnostics` table of that SQLite database, one row per compiled `.dui`, rewritten entirely after each compile; a clean compile writes an empty array to clear squiggles in external editors (such as VS Code). The VS Code Problems panel and DreamMCP's `diagnostics` action read the same table. VS Code symbol completion reads the `symbols` table of the same database; the legacy plugin layout falls back to `DUI/.dui-symbols.json`, `DUI/.dui-diagnostics.json` and `Saved/DreamGUI/Bridge/`.
- **VS Code extension**: problems a single file can determine on its own (lexing, brackets, duplicate names, etc.) are checked as you type; the rest enter the Problems panel through the `diagnostics` table of `ui.db` after compiling in the Unreal editor. The extension reports the same codes and wording and links to [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/); the compiler is always authoritative. When symbols are missing the status bar says so explicitly rather than silently degrading.
- **DreamMCP**: `check` reports DUI1xxx–5xxx (parsing and tree building only, no writes); only `compile` reports DUI6xxx; `diagnostics` reads the results of the last `check`/`compile`; `layout` and `preview` report DUI8xxx. For paths and limits see [DreamMCP, scripting and the VS Code workflow](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/).
- **Command line `.skill/dui.ps1`**: `check` / `compile` / `layout` print the same diagnostics, ending with `RESULT=OK` or `RESULT=FAILED`, and exit codes `0` (no errors), `1` (errors), `2` (rejected or unable to run).
- **Designer**: structural or property changes may already be rejected before they happen (`DUI7002`, `DUI7003`, `DUI7004`); **Layout Debug** in the viewport toolbar shows measurement, arrangement, slot and clipping diagnostics for the selected widget. For the designer and tool entry points see [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/).

<a id="major-codes"></a>

## Quick reference to the main error codes

The per-code table and complete fixes are in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/); here are the codes seen most often, with the key point:

| Code | Name | Key point |
| --- | --- | --- |
| `DUI1001` | `UnexpectedCharacter` | Character cannot start any token |
| `DUI1002` | `UnterminatedString` | String still unclosed at end of line |
| `DUI1003` | `UnterminatedComment` | `/*` without a matching `*/` |
| `DUI1004` | `MalformedNumber` | Two decimal points, trailing dot, glued unit (such as `24px`) |
| `DUI1005` | `MalformedHexColor` | Color digit count is not 3, 4, 6 or 8 |
| `DUI1006` / `DUI1007` | `IdentifierTooLong` / `AssetPathTooLong` | Longer than `FName` can hold |
| `DUI2001` | `UnexpectedToken` | Token appears where syntax expects something else; the message names both |
| `DUI2002` / `DUI2003` | `UnclosedBlock` / `UnclosedTuple` | `{` or `(` not closed |
| `DUI2004` / `DUI2005` | `MissingNodeId` / `MissingPropertyValue` | Node has neither id nor block, or property has no value |
| `DUI2006` | `MalformedRoot` | A file compiled into a class has no root or has multiple roots (empty `.dui` lands here, not `DUI6002`) |
| `DUI2007` / `DUI2016` / `DUI2017` | `MalformedClassDeclaration` / `MalformedPropsBlock` / `MalformedEventsBlock` | `class`, `props`, `events` blocks written wrongly |
| `DUI2012` | `ImportFailed` | A `use` file does not exist, cannot be read, fails to parse, or has a cycle |
| `DUI2018` / `DUI2024` | `MalformedConditional` / `MalformedTag` | Wrong `if`/`else` structure; `@tag` line cannot be parsed or is misplaced |
| `DUI2020` / `DUI2021` | `MalformedRows` / `MalformedViewModelsBlock` | Malformed `rows` table or `viewmodels` lines |
| `DUI2025` | `MalformedVisualState` | `states` declaration, transition or event trigger incomplete |
| `DUI3001` / `DUI3002` | `DuplicateNodeId` / `InvalidNodeId` | Duplicate node id; id is not an identifier, starts with a digit or is a keyword |
| `DUI3003` | `UnknownNodeType` | Not a tag, container, alias, registered widget or class path |
| `DUI3004` / `DUI3005` | `UnknownStyle` / `DuplicateStyle` | Style not visible in the file; duplicate style name |
| `DUI3006` | `UnknownBehaviourClass` | A `+ Name` pointing at something the widget cannot carry |
| `DUI3008` / `DUI3013` | `ShadowedLoopVariable` / `RenameGraphReferenceAmbiguous` | Warning: loop variable shadowing; old id is also another member's name |
| `DUI3018` | `AliasShadowsBuiltIn` | A `use … as` name is the same as a tag or container |
| `DUI3023` / `DUI3025` | `DuplicateRowKey` / `StyleAlreadyApplied` | Warning: `rows` first values generate the same id; the same style is applied twice in one clause |
| `DUI4001` | `UnknownProperty` | Property does not exist; `@slot Size <- …` also lands here because `Size` is shorthand and cannot be bound |
| `DUI4003` | `ValueTypeMismatch` | Value shape cannot become that property type |
| `DUI4005` | `UnknownEnumValue` | The property's enum has no such word |
| `DUI4006` | `PropertyNotWritable` | Transient, deprecated, object graph members, delegates and similar cannot be written from text |
| `DUI4007` / `DUI4008` | `UnknownResource` / `ResourceTypeMismatch` | No matching resource for `@Name`; value or usage does not match the declared resource type |
| `DUI4009` | `ContainerTypeMismatch` | List/Map written to the wrong property or in the wrong shape |
| `DUI5001` | `AssetNotFound` | Asset or class path that cannot load |
| `DUI5002` / `DUI5003` | `NoVisualForProperty` / `NoPanelSlotForProperty` | Node type has no such visual object; parent does not lay out panels yet a slot line was written |
| `DUI5004` / `DUI5005` | `BindingFunctionNotFound` / `BindingTargetHasNoSetter` | Class has no such binding function (or the binding function takes parameters); bound property has no setter |
| `DUI5006` | `NotAUserWidgetClass` | Node type is not a concrete DreamUI user widget |
| `DUI5008` | `BindingTargetNotSupported` | Binding lands on something that cannot be named, such as a slot, layout container or struct field |
| `DUI5010` / `DUI5012` / `DUI5014` | `EventNotFound` / `EachMisplaced` / `LoopBodyBindingUnsupported` | Event is not an event on the target; `each` position or template wrong; loop body has an expression or `<->` |
| `DUI5018` / `DUI5019` / `DUI5020` | `ComponentAliasUnresolved` / `SlotFillOutsideComponent` / `UnknownSlotToFill` | Component alias cannot be resolved; slot fill not under a component instance; fills an undeclared slot |
| `DUI5022` | `SecondLayoutContainer` | A second layout container on one node |
| `DUI5023` / `DUI5024` | `MemberPathNotFound` / `MemberPathThroughNonObject` | A segment of a member path does not exist or is not Blueprint-visible; the path passes through a non-object |
| `DUI5025` / `DUI5026` / `DUI5027` | `RouteOperatorMismatch` / `InvalidVisualState` / `VisualStateTimelineOverlap` | `+=` for unicast or `=` for multicast; invalid state group or two writers declare the same property; warning: timeline and visual state may write the same property |
| `DUI6001` | `SourceFileUnreadable` | The file Source File points to does not exist or cannot be read; the message gives the author's form, the resolved path and the source roots searched |
| `DUI6002` | `EmptyTree` | File finished parsing but produced no tree, with no other error explaining why |
| `DUI6003` | `ClassPathMismatch` | Warning: the `class` line points to another Blueprint; does not affect compile success |
| `DUI6004` / `DUI6005` | `EventHandlerNotFound` / `EventHandlerSignatureMismatch` | A route's handler function does not exist; parameters do not match the event signature |
| `DUI6006` / `DUI6007` | `EachSourceNotFound` / `EachSourceNotObjectArray` | Loop source not found; source is not an object array |
| `DUI6008` / `DUI6009` / `DUI6013` | `PropTypeUnknown` / `PropNameTaken` / `PropDefaultInvalid` | `props` type has no matching pin; name taken or same as a widget id; default value type mismatched |
| `DUI6010` / `DUI6011` / `DUI6012` | `EmitUnknownEvent` / `EmitArgumentMismatch` / `EmitRouteUnsupported` | `emit` of an undeclared event, mismatched arguments, cannot generate a handler (such as inside a loop body) |
| `DUI6014` | `EventNameTaken` | An `events` name is taken by another member of the class |
| `DUI6015` / `DUI6016` / `DUI6017` | `ViewModelClassUnknown` / `ViewModelNameTaken` / `ViewModelSourceInvalid` | ViewModel class not found or ambiguous; name taken; `= new` on an abstract class |
| `DUI6018` / `DUI6019` / `DUI6020` | `RouteMemberFunctionNotFound` / `RouteArgumentMismatch` / `TwoWayTargetReadOnly` | Member function does not exist or is not Blueprint-callable; argument mismatch; `<->` target cannot be written back |
| `DUI6021` / `DUI6022` | `LoopItemMemberNotFound` / `LoopItemRouteMismatch` | The loop item's element class has no such member; `Item.Func` missing or arguments mismatch |
| `DUI6023` | `SourceFileWritePending` | The document has a write-back not yet on disk, so compiling an older file is refused; current hierarchy and edits are kept |
| `DUI6024` / `DUI6025` | `TranslationDoesNotFit` / `TranslationGlyphsMissing` | Warning (when DreamLoc is configured): translation truncated or overflows its box; translation contains characters no font face has |
| `DUI7001` | `PatchTargetNotFound` | A designer edit cannot find a place in the file |
| `DUI7002` | `SourceFileChangedUnderEdit` | The file changed under a pending edit, so nothing was written |
| `DUI7003` | `PatchValueNotRepresentable` | A value the language cannot write (such as a non-finite float) |
| `DUI7004` | `PatchSyntaxNotWritable` | An edit with no line to write: `if`-decided visibility, loop rows, `Tags` changes that cannot fit, etc. |
| `DUI7005` | `PatchStyleComponentNotWritable` | Editing a node value for a style `+` line; the designer writes an override line on the node instead |
| `DUI8001`–`DUI8010` | Layout diagnostics | Out of bounds (8001), text overflow (8002), too small (8003), overlapping pressable widgets (8004), near alignment (8005), problems at other sizes (8006), low contrast (8007), outside frame (8008), covering text (8009), unbalanced distribution (8010). All warnings/info; for details and thresholds see [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/) |

The codes above are the ones most often met while troubleshooting; the remaining codes (for example `DUI2019`, `DUI2022`, `DUI4002`, `DUI5015` and so on) are listed by family in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/), each with meaning, trigger conditions and a fix.

<a id="log-categories"></a>

## Log categories

| Category | Who writes it |
| --- | --- |
| `DreamGUI` | Core and the input, controls, extensions and samples modules; the core runtime log's category name is `DreamGUI`, not `LogDreamUI` |
| `LogDreamGUIRenderer` | Renderer, including PSO precaching (prints `Precaching N DreamGUI graphics pipelines…` when first drawing to a target of a format/sample count) |
| `DreamTween` | Tween |
| `DreamGUIEditor` | Designer and asset tools (text compile, write-back, bridge) |
| `DreamGUIK2Nodes` | Blueprint nodes |
| `LogDreamGUIReferenceDocs` | Reference docs commandlet |
| `LogDreamGUIMCP` | DreamMCP endpoint; startup failure logs an Error under this category |
| `LogDreamPsdCommandlet` | `DreamPsdImport` command line |

Set verbosity the engine's own way: `-LogCmds="DreamGUI Verbose"` on the command line, or `Log DreamGUI Verbose` in the console. When the headless DreamMCP host does not start answering within `-DreamMCPStartupTimeout` seconds (default 600), the watchdog logs an error and exits with code `3`.

<a id="commands-and-cvars"></a>

## Quick reference to commands and CVars

For full tool documentation see [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/); here are only the most common ones for troubleshooting. Defaults are the shipped behavior.

| Command or variable | Default | Purpose |
| --- | --- | --- |
| `DreamUI.Stats` | — | Prints per-frame milliseconds for each phase (`ManagerTick`, `CanvasUpdate`, `Batching`, `DrawCallSubmit`, `RenderRecord`), counts and batch/text counters since the last call, then restarts counting |
| `DreamUI.Capture [Directory]` | A timestamped new directory under `Saved/DreamUI/Captures` | Writes the current world's UI to PNG: one for the viewport, one for each root canvas rendered to a render target |
| `DreamGUI.Memory` / `Json` / `File=<path>` | — | Glyph atlas per font (slices, GPU/CPU bytes, cells, glyphs), sprite atlas pages and canvas mesh sections; `Json` outputs JSON, `File=` writes to a path relative to `Saved` |
| `DreamGUI.Profile Start [frames] [threshold]` | 120 frames, threshold 0 | Records a frame history; `Freeze`/`Status`/`Pause`/`Resume`/`Stop`/`Export` control the session |
| `DreamUI.Binding.Dump` | — | Lists every user widget with property bindings: how many are subscribed/per-frame/constant/old format, and which member keeps each polled binding on polling |
| `DreamUI.Binding.ForcePoll` | `0` | Set to `1` so widgets initialized with it read all dependency-subscribed bindings every frame; use it to distinguish "no one announced a change" from "it never changed" |
| `DreamGUI.Inspect <UserIndex> <PointerID>` | both arguments 0 | Inspects the last hit processed by that user and pointer; `DreamGUI.Inspect.Hotkey` and `DreamGUI.Inspect.Pointer` both default to `0` (off, mouse); exists only in non-Shipping builds |
| `DreamGUI.Scroll.SkipUnseenLines` | `1` | On a large jump in a fixed-size list, bind only the target items; set `0` to keep per-line callbacks; loop views still visit row by row |
| `DreamGUI.Scroll.SnapToDevicePixels` | `0` | Scroll views on 2D canvases move content by whole device pixels |
| `DreamGUI.Text.IncrementalLayout` / `IncrementalParse` / `IncrementalMeasure` / `InPlaceDisplayList` | `1` / `1` / `1` / `1` | Incremental text layout, partial re-read, partial shaping measurement, in-place display list rewriting |
| `DreamGUI.Text.VerifyIncremental` | `0` (non-Shipping builds only) | After every retained-state layout, lays out again from scratch and compares; logs the first difference and uses the new result |
| `DreamGUI.Text.ShapeCache` / `ShapeCacheKB` | `1` / `4096` | Reuses shaped words; budget about 15000 words, changing it clears the cache; `DreamGUI.Text.ShapeCacheFlush` clears it manually |
| `DreamGUI.Text.SmallTextCoverage` / `SmallTextMaxPixelSize` / `SmallTextOnMove` | `-1` / `0` / `0` | Whether small text draws from hinted coverage glyphs (-1 follows project settings); pixel size limit for covered small text; redraw policy when small text moves off the pixel grid |
| `dreamgui.PSOPrecache` | `1` | DreamGUI hands its own graphics pipelines to the engine's PSO precaching; `0` turns it off, `2` additionally logs the pipelines precached per target; when `r.PSOPrecaching` is 0 the engine precaches nothing |
| `r.DreamUI.VerifyPartialPrepare` / `r.DreamUI.VerifyKeptPointers` | `0` / `0` | Compares incremental prepare with full prepare, and re-looks-up kept objects; ensure on mismatch. Test hosts turn them on, benchmarks turn them off |
| `dreamgui.LayoutTrace` / `dreamgui.ScrollBoxTrace` / `dreamgui.DumpMaterialDraws` | `0` / `0` / `0` | When turned on, writes to the log: panel arrangement rectangles, scroll box drag deltas and ticks, the branch taken by screen-space material draws (until set back to 0) |
| `DreamUI.ExportSymbols` | — | Rewrites the symbol table of `Intermediate/DreamSource/ui.db`; writing also happens at editor startup when the project has source folders |
| `DUI8xxx` layout diagnostics | — | Given in DreamMCP's `layout`/`preview`; `@tag Bleed` exempts DUI8008/DUI8009 |

In Unreal Insights, phase scopes start with `DreamUI_`; fine-grained per-canvas/per-widget scopes are on the `DreamUIDetail` channel, off by default, enabled with `-trace=default,DreamUIDetail` or `Trace.Enable DreamUIDetail`. `stat DreamGUI` is the plugin's stat group.

<a id="common-faults"></a>

## Common faults and troubleshooting entry points

| Symptom | Check first | Where to go |
| --- | --- | --- |
| Chinese, Japanese or Korean shows as boxes or blank; the missing-glyph log has `has no glyph for U+4E2D` | The font lacks that glyph; DreamGUI warns once per font and gives the code point; the default font has `DefaultFont_DistanceField_CJK` (DroidSansFallback) covering CJK; a custom font needs fallbacks in `Fallbacks`, or run `DreamGlyphBake` separately; at packaging the ICU preset must include the CJK dictionary | [Text layout, fonts and rich text](https://gui.toolchain.64hz.cn/en/docs/features/text/), [Glyph packs, font diagnostics and packaging](https://gui.toolchain.64hz.cn/en/docs/features/glyph-packs/), [Packaging, platforms and known limits](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/platforms/) |
| A property changed but the bound widget does not update (1.1.0) | After recompiling, bindings to read-only FieldNotify variables subscribe to field changes; C++ setters must broadcast with `DREAM_VM_SET` or `BroadcastFieldValueChanged`; use `DreamUI.Binding.Dump` to see whether each binding subscribes or polls every frame; use `DreamUI.Binding.ForcePoll 1` to put polling back and distinguish "no one announced a change" from "it never changed"; a binding target without a setter reports `DUI5005`, and `<->` that cannot write back reports `DUI6020` | [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/) |
| Clicking outside a menu/dropdown to close it also presses the button underneath (1.1.0) | The new default `bMenusConsumeOutsideClick = false`: closing a menu by an outside click passes that press through to the widget below, so buttons get pressed and text fields start editing; set `true` in Project Settings ▸ Plugins ▸ DreamGUI to restore "close and consume"; an individual dropdown is also governed by `bUseInteractionBlock`; the click that the menu itself triggers does not reopen it | [Input, focus navigation, drag and drop and popups](https://gui.toolchain.64hz.cn/en/docs/features/input/) |
| Tweens on the same property interrupt each other, flicker or end wrong (1.1.0) | Default `bReplacesEarlierTweens = true`: a new tween on the same target with overlapping property bits stops earlier tweens (stopped ones go through `OnKill`, not `OnComplete`); to coexist call `SetReplacesEarlierTweens(false)` (which still requires the property bits set first with a property verb or `SetExclusive`); child tweens inside `UDreamTweenerSequence` do not take part in replacement. Sudden value jumps may also be a replaced `bAutoKill` tween being `Kill(false)`, or a `SetAutoKill(false)` tween paused and kept | [Animation: tweens, timelines, motion and visual states](https://gui.toolchain.64hz.cn/en/docs/features/animation/) |
| A widget inside a panel does not move with `AnchoredPositionTo`, or its position snaps back after animating | Panels write position back into layout. Animate render transforms instead: `RenderOffsetTo`, `RenderScaleTo`, `RenderRotationTo`, `RenderPoseTo` | [Animation: tweens, timelines, motion and visual states](https://gui.toolchain.64hz.cn/en/docs/features/animation/) |
| Text labels do not receive hover or clicks (1.1.0) | New `UDreamText` defaults to `bRaycastTarget = false`; a `.dui` label that handles presses itself must write `bRaycastTarget = true` explicitly; text assets saved by older versions still have `true` by object version. Writing `bRaycastTarget` on a `Widget` node is wrong — it belongs to the visual object | [Writing interfaces in `.dui` text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/), [Input, focus navigation, drag and drop and popups](https://gui.toolchain.64hz.cn/en/docs/features/input/) |
| Typing on a non-US keyboard produces wrong characters, or UI-only mode receives no input at all | Without `UDreamGameViewportClient`, text fields fall back to the built-in `FKey`→character table, correct only on US QWERTY, and warn once on first edit; in `DefaultEngine.ini` set `GameViewportClientClassName=/Script/DreamGUIInput.DreamGameViewportClient`, or derive from it and call `RouteViewportCharacter` in your own `InputChar`; in UI-only mode, not attaching it means UI input is not heard | [Configuring keyboard character input and input modes](https://gui.toolchain.64hz.cn/en/docs/start/keyboard-input/) |
| `.dui` changed but the interface did not, or compiling reports `DUI6001`, `DUI6003`, `DUI6023` | Check `SourceFile` and the source roots; `DUI6001` means the file cannot be read and the message gives the author's form, resolved path and searched source roots; `DUI6003` is just a `class` line warning; `DUI6023` means a write-back has not reached disk — fix the write-back before compiling; a parse failure does not clear the old hierarchy. External saves are collected for 0.75 seconds first; more than 8 files at once are not compiled automatically — use Rebuild DUI | [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/), [Writing interfaces in `.dui` text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/) |
| The designer refuses to add, delete or rename | For classes backed by `.dui`, the file is the single source of truth for the hierarchy: `DUI7002` the file was changed externally under the edit, `DUI7003` the value cannot be written as a literal, `DUI7004` the edit has no line to write (`if`-decided visibility, `for`/`each` templates, inside a component in another file, lines nobody wrote, etc.); structural edits are rejected before they happen with the reason given | [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/) |
| Click events or routes do not fire | `DUI6004` (handler does not exist), `DUI6005` (parameters do not match the event signature); handler functions can only live on the user widget, and a missing event on the target widget only writes to MessageLog; the old `FDreamUIEventDelegate` per-instance event list is a read-only leftover and new entries cannot be created there — rewrite as routes | [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/) |
| A style or style variant does not take effect | `StyleSource` defaults to `ProjectStyleSheet`; `Style.X = v` in `.dui` only works with `StyleSource = Inline` (or a project style sheet override); without a style sheet or when the variant name does not exist, it falls back to the widget's own `Style`; a misspelled `StyleVariant` name does not error, it just falls back | [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/) |
| A world-space panel is offset from its Actor, or faces away from the screen center when it should face it | Pivot and size apply to the user widget, and the root node is anchored `(0, 0)`–`(1, 1)` without a size of its own; a positive Yaw brings the right edge closer, so a left-side panel needs negative Yaw and a right-side panel positive Yaw to face the center, and a tilted-back plane uses negative Pitch; `layout`/`preview` explain face by face which way it faces | [Spatial UI, world space and screen markers](https://gui.toolchain.64hz.cn/en/docs/spatial/world-space/) |
| Blur turns flat gray inside a fade or mask container; custom materials ignore clipping and gradients; pixelated fade starts fast and slows down | `GroupOpacity`/`GroupMask` groups isolate drawing, so background effects inside a group only see that group — put the blur outside the group and shape it with `StrengthMap`; a custom material only takes part in clipping, masks and fading through `MF_DreamUI_Shade`; pixelation strength is not block size | [Rendering, blending, masks, gradients and effects](https://gui.toolchain.64hz.cn/en/docs/features/rendering/) |
| No UI on a dedicated server, or only one warning appears | By design: a dedicated server has no UI manager, so widgets do not lay out, draw, tick or receive input; widgets registered in a dedicated server world warn once per world (naming the first widget), as a warning, not an error. Create UI only where local players are: check `Is Local Controller`, use `AHUD`, or read replicated state on the client | [Multiplayer and local UI](https://gui.toolchain.64hz.cn/en/docs/features/multiplayer/) |
| UI is blank after packaging or default assets are missing | The cook dependency for `/DreamGUI` is missing: the plugin's `Config/Game.ini` adds `/DreamGUI` to `DirectoriesToAlwaysCook`; `Config/FilterPlugin.ini` makes Game.ini, Docs, DreamSource and other content go into the BuildPlugin package; verify with the packaged text smoke test | [Packaging, platforms and known limits](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/platforms/) |
| Line breaking, culture switching or text differs in the package from the editor | The editor always ships all ICU data, while the package is decided by `InternationalizationPreset` (default English); use `EFIGSCJK` for Chinese/Japanese/Korean and `All` for Thai/Lao/Khmer/Burmese; under English the culture cannot switch to Chinese or Japanese and the line-breaking dictionary is lost; `PhraseWrap` only works when that preset carries the CJK dictionary | [Packaging, platforms and known limits](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/platforms/) |
| Text shows one letter per line, is cut off in a narrow box, or the whole screen is scaled up at 1280×720 | A horizontal box measuring wrapped text along its own axis only offers single-line width — set `WrapTextAt` explicitly; in a vertical box a row with `SizeDelta` width 0 measures at width 0 — give it `@slot HorizontalAlignment = Fill` or a width; a `ScaleBox` around a 1920×1080 canvas also needs `@slot Size = (1920, 1080)` on the canvas | [Layout containers, anchors and pivots](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/), [Text layout, fonts and rich text](https://gui.toolchain.64hz.cn/en/docs/features/text/) |
| First opening of an interface stutters (phone/Quest) | DreamGUI pipelines are gathered and requested only on the first draw to a target; `dreamgui.PSOPrecache` defaults to on (1), and does not take effect when `r.PSOPrecaching` is 0 or the RHI does not precache; pipelines needed by the first frame itself cannot finish in time; cover it with a packaged pipeline cache | [Packaging, platforms and known limits](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/platforms/) |
| Screen recording has the wrong aspect ratio, or two recordings overwrite each other | Pass `-ForceRes` and `-ResX/-ResY` together; record only one at a time — two recordings write to the same shared output directory | [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/) |
| You try to type `DreamUI.Memory` and there is no such command | The memory report command is `DreamGUI.Memory`; `DreamUI.Stats` and `DreamUI.Capture` are the other two | [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/) |
| No completion or diagnostics in VS Code | The project needs a source folder (`DreamSource/UI/` or legacy `DUI/`); open the project once in the Unreal editor or run `DreamUI.ExportSymbols` in the editor; symbols are in `Intermediate/DreamSource/ui.db`; open from the `DreamUI.code-workspace` generated by the editor for cross-file resolution; keep only one editor open per project | [DreamMCP, scripting and the VS Code workflow](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/) |
| `layout` reports a pile of `DUI8xxx` | These are layout findings, not compile errors; read the hint, path and generating node line attached to each finding; mark intentional bleed decorations with `@tag Bleed`; use small-screen/multi-size `sizes` to check DUI8006; for full thresholds see [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/) | [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/), [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/) |

<a id="changes-in-1-1-0"></a>

## Behavior changes in 1.1.0 and troubleshooting

After upgrading, check these default behaviors first; they are often the source of "it used to work and now it does not":

- **Source directories**: the default changed to `DreamSource/UI/`; projects with only `DUI/` can still be read, and when both exist only the new directory is read; editor symbols and diagnostics moved to `Intermediate/DreamSource/ui.db`, and the bridge to `Intermediate/DreamSource/UI/Bridge/`. For steps see [Upgrading old versions and assets, and migrating source directories](https://gui.toolchain.64hz.cn/en/docs/upgrade/migration/) and [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/).
- **Bindings**: after a Blueprint recompile, bindings to read-only FieldNotify variables subscribe to changes instead of polling every frame; C++ setters must broadcast, otherwise code depending on the old polling behaves as "not updating". Debug with `DreamUI.Binding.Dump` and `DreamUI.Binding.ForcePoll 1`.
- **Menus and dropdowns**: outside clicks pass through to widgets underneath by default; restore the old behavior with `bMenusConsumeOutsideClick = true`, and for an individual dropdown with `bUseInteractionBlock`.
- **Tween**: a new tween on the same property replaces the old one by default; to coexist call `SetReplacesEarlierTweens(false)`; tweens inside a sequence keep their own timing.
- **Text**: new text defaults to `bRaycastTarget = false`; `.dui` tags that need to receive presses themselves set `true` explicitly. Also, visible text shows glyphs on its first draw and is refined in the background (`bImmediateGlyphPreview` on by default); on Android `AndroidAsyncGlyphSyncBudgetPerFrame` defaults to `0`, on desktop `AsyncGlyphSyncBudgetPerFrame` defaults to `24`.
- **Scrolling**: large jumps in fixed-size lists skip unseen rows by default (`DreamGUI.Scroll.SkipUnseenLines` defaults to 1); set `0` if per-row assignment callbacks are needed; loop views still visit row by row.
- **Lists and touch**: in multi-select list/tile/tree, a plain mouse click selects one, Ctrl/Cmd toggles, Shift selects a range; a finger under Multi only adds to the selection, with no Ctrl/Shift semantics; finger dragging scrolls the list by default, and to drag rows set `FingerDrag = PickUpRow`; touch does not trigger tooltips; presses on disabled widgets pass to the parent.
- **Visual states**: a file's own `timeline` and a visual state may write the same property, which only warns with `DUI5027`; separate them or use a different target when playing; editing `Visibility`/`Shown` inside an `if` branch is still rejected (`DUI7004`).
- **Scripting and assets**: `Create Dream Widget Of Class` no longer appears in Blueprint menus or Python (old graphs still compile; scripts switch to `add_widget_of_class_to_viewport` or build their own C++ function); palette category names are now read from `DreamUIPaletteCategory`.

For the complete release notes see [What changed from 1.0.0 to 1.1.0](https://gui.toolchain.64hz.cn/en/docs/changelog/release-1-1-0/) and [Changelog](https://gui.toolchain.64hz.cn/en/docs/changelog/).

<a id="where-to-start"></a>

## Where to start

1. **Turn the symptom into evidence**: note the DUI code and line number (`/docs/diagnostics`), log category and level; for runtime problems, first locate with `DreamUI.Stats`, `DreamGUI.Memory`, the Profiler or the Runtime Inspector.
2. **Compile/write-back problems**: fix the first error, then rerun `check` and `layout`; on a parse failure the old hierarchy is still there, so do not mistake "no change" for "no error".
3. **Runtime problems**: check input, bindings, tweens, text hits and style sources per the table above; open the Profiler and record a frame, and use the Runtime Inspector to follow a click.
4. **Platform and packaging problems**: go to [Packaging, platforms and known limits](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/platforms/) and check the allow lists, cook contract, fonts/ICU and the release gate.
5. **Filing an issue**: include the exact DUI code, the `.dui` excerpt, `layout` output (if applicable) and reproduction steps; issues written with an AI agent should include the tool and model. For how to contribute see [Contributing](https://gui.toolchain.64hz.cn/en/docs/contributing/), and for class and function signatures check the [API reference](https://gui.toolchain.64hz.cn/en/docs/reference/). For agent access and automatic checks see [DreamMCP, scripting and the VS Code workflow](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/) and [Running automated tests and pre-commit checks](https://gui.toolchain.64hz.cn/en/docs/tools/automation-tests/), respectively.
