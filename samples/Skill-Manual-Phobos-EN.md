# Phobos Edition: Complete Skill System & SkillUI Tag Reference Manual

> This manual is written specifically for the **Phobos port of Skill + SkillUI**, matching the Phobos C++ implementation and the standalone pure-Phobos sample configuration `samples/rulesmodstupid.ini`.  
> Kratos-only modules that depend on Kratos's component framework (`Counter` costs, `UI.Info.*` counter watchers, AE `Skill.*` mutators, AE `CommandLink`, and `Host`/`GiftBox`/`Vector`) are **not part of the Phobos port** and are excluded from this manual. All AttachEffect (`AE`) and mark (`Mark`) hooks bridge directly to **native Phobos `[AttachEffectTypes]` and their `Groups=` definitions**.

---

## Conventions

Sections are organized by INI location:

- `[General]` and `[SkillUI]`: Global rules sections.
- `[TechnoType]`: Unit, infantry, aircraft, and building sections that bind skills, container skills, and UI panels.
- `[CommandSet]`, `[Group]`, and `[CommandButton]`: UI panel, group, and button sections (**registered on reference** — no global registration list is needed).
- `[SkillXxx]`: Skill definition sections (**registered on reference** — no global registration list is needed).
- `[AttachEffectTypes]`: Standard Phobos AttachEffect registry. Any Phobos `AttachEffectType` referenced by name in `Skill.*.AttachEffects`, `SpawnAttachEffects`, `Production.AttachEffects`, or `Factory.AttachEffects` must be registered under `[AttachEffectTypes]` (e.g. `+=MyBuffAE`).

Notation used throughout this manual:

```text
Key=DefaultValue ; Purpose; other valid values and behavior
<Stage> = Windup | Channel | Cast
<Cond>  = Hide | Disable | Enable
<N>     = 1..32
<empty> = omitted or left blank
```

## Table of Contents

1. Global Configuration (`[General]` & `[SkillUI]`)
2. TechnoType Configuration (`[TechnoType]`: Multi-Instance Channels, Container Skills & Auto-FLH)
3. Command Panels & Groups (`[CommandSet]` & `[Group]`)
   - 3.1 Panel Identity, Grouping & Visibility Scope
   - 3.2 Slot Merging, Stacking & Button Sources
   - 3.3 Dynamic Collectors (`UI.Collect`)
   - 3.4 Dynamic Passenger / Occupant Eject Bar (`UI.ShowPassenger`)
   - 3.5 Anchors, Layout & Panel Backgrounds
   - 3.6 Viewport Scrolling & Native Sidebar Hijacking (`UI.OverrideOriginal`)
4. Command Buttons (`[CommandButton]`)
   - 4.1 Actions, Bindings & Collector Tags
   - 4.2 Icons & Per-Button Custom Backgrounds
   - 4.3 Tooltips, Hotkeys, AE/Group Gates & Mouse Interactions
5. Skills (`[Skill]`)
   - 5.1 Identity, Skill Types, Caster Selection & Range
   - 5.2 Target Filtering (`Target` / `Ground` / `Object`)
   - 5.3 Target Constraints (Cliffs, Walls, LandTypes, Designators, Inhibitors, Adjacency)
   - 5.4 Costs, Cooldowns & Multi-Channel Charges
   - 5.5 Availability, Prerequisites & Phobos AE / Group Conditions
   - 5.6 Three-Stage Pipeline (`Windup` / `Channel` / `Cast`)
   - 5.7 Stage Effects (Weapons, Phobos AEs, Spawns & Foundation Eviction, Tech Stacks, BuildingEffect, OwnerTransfer, Teleport)
   - 5.8 Stage Weapon & AE Target Settings (Including Auto-FLH Resolution)
   - 5.9 Targeting & Placement Previews (Single SHP, Shard Lines & Building Foundations)
   - 5.10 Chaining (`Skill.Next`) & Per-Caster Cast Queue
   - 5.11 Two-Click Recorded Points (`RecordClickPoint`) & `FireOnce`
   - 5.12 Repeat Casting, Cursors, Range Circles & Failure Audio
   - 5.13 AutoCast (`AutoCast` & `AutoCastForAI`)
   - 5.14 `Production` Mode & Ready Placement Lifecycle
   - 5.15 `Factory` Rollout Mode (3D Spawn Height, Trajectory & Door Animations)
6. Pure-Phobos Sample Reference (`samples/rulesmodstupid.ini`)

---

## 1. Global Configuration (`[General]` & `[SkillUI]`)

### `[General]`

```ini
QueueLimit=5 ; Maximum queued cast entries per caster (shared across all skills on that unit); 0=disable cast queueing and Skill.Next queueing; positive integer=capacity in pending executions
DefaultPassengerSet= ; Comma-separated list of CommandSet sections with UI.ShowPassenger=Yes automatically bound to all transports and garrisonable buildings (aliases: DefaultPassengerSets, UI.PassengerSet, UI.PassengerSets)
```

**Cast queue overflow rules**:
- When a caster's queue reaches `QueueLimit`, clicking a queueable skill overwrites the next queued entry of **that same skill** in round-robin order if at least one entry for that skill is already queued; otherwise the click is ignored.
- `Skill.Next` chaining consumes capacity from the same per-caster queue (`Skill.Next.Count` slots). If remaining capacity is smaller than `Next.Count`, it is truncated; if remaining capacity is `0`, the chain stops.

### `[SkillUI]`

```ini
UI.FocusKey=192 ; Virtual-key code (1..255, rising-edge triggered) used to cycle between active local panels; 192 = '~' (tilde/backquote)
UI.ButtonWidth=60 ; Global default button width in pixels (clamped to 16..128)
UI.ButtonHeight=48 ; Global default button height in pixels (clamped to 16..128)
UI.Spacing=4 ; Global default spacing between buttons in pixels (clamped to 0..32)
UI.DrawBackground=Yes ; Global default for drawing the built-in translucent dark panel box when no UI.Background SHP is set (aliases: UI.SystemBackground, UI.DefaultBackground); No=disable built-in dark box globally
DefaultPassengerSet= ; Same as [General] -> DefaultPassengerSet (entries from [General] and [SkillUI] are merged and deduplicated)
```

**Global keyboard shortcuts & input behavior**:
- **Local panel cycling (`UI.FocusKey`)**: Only one local (`UI.IsGlobal=No`) panel group is shown at a time (except independent `UI.ShowPassenger=Yes` bars, which coexist alongside skill panels). Pressing `UI.FocusKey` cycles through active local panel groups; changing unit selection resets focus to the highest-`UI.Priority` group. Global panels (`UI.IsGlobal=Yes`) are always visible and do not participate in cycling.
- **`ESC` key**: Pressing `ESC` while aiming a target skill or previewing a building placement exits skill targeting/placement cleanly without deselecting units. (While holding `Shift` or `Skill.Repeat=Yes` continuous-cast mode, `ESC` does not force-exit continuous mode.)
- **Native sidebar tab hotkeys (`Q` / `W` / `E` / `R`)**: When `UI.OverrideOriginal=Yes` hijacks the native sidebar tabs (`0..3`), pressing the corresponding tab key switches to that sidebar tab; if any `Production` skill on that tab currently holds a **`Ready`** item, SkillUI automatically selects it and enters placement/targeting mode immediately.
- **Chat / alt-tab / load-game edge protection**: Keyboard edge detection continuously tracks observed keys across chat input, focus loss, and scenario/save loads so held keys never misfire a false rising edge upon returning to gameplay.

---

## 2. TechnoType Configuration (`[TechnoType]`)

Skills and UI panels are attached directly on any `[InfantryType]`, `[UnitType]`, `[AircraftType]`, or `[BuildingType]` section:

```ini
Skills= ; Comma-separated Skill section names owned by this TechnoType; duplicate entries (e.g. Skills=Salvo,Salvo) create parallel multi-instance channels
UI.CommandSets= ; Comma-separated top-level CommandSet section names bound to this TechnoType
Occupy.Skills= ; Comma-separated Skill section names dynamically granted to a garrisonable building while this infantry occupies it (supports duplicates)
Occupy.EliteSkills= ; Comma-separated Skill section names granted instead of Occupy.Skills when the garrisoned infantry is Elite (falls back to Occupy.Skills if empty)
Passenger.Skills= ; Comma-separated Skill section names dynamically granted to a transport vehicle/aircraft while this unit is carried inside (supports duplicates)
Passenger.EliteSkills= ; Comma-separated Skill section names granted instead of Passenger.Skills when the passenger is Elite (falls back to Passenger.Skills if empty)
```

### Multi-Instance Duplicate Skill Channels

Whenever a unit owns multiple instances of the same skill section — either by repeating the name in `Skills=A,A` or by boarding multiple occupants/passengers with the same `Occupy.Skills` / `Passenger.Skills`:
- **Single button, stacked charge count**: SkillUI renders a single button for that skill and dynamically stacks all instances like charges.
- **Independent parallel timers**: Each instance maintains its own independent cooldown, charge pool, recharge timer, and `AutoCast` timer.
  - For **uncharged skills** (`Skill.MaxCharges=0`), each ready instance contributes `1` available stack on the button, and casting puts only the selected channel on cooldown while remaining ready channels can fire immediately.
  - For **charged skills** (`Skill.MaxCharges>0`), the button displays the sum of charges across all channels, and each channel recharges independently at `Skill.ChargeTime`.
- **Channel locking across `Windup`**: Once a cast selects a channel (manual or `AutoCast`), that channel index remains locked through `Windup`, `Channel`, and `Cast` payment.

### Container Member Skills, Veterancy Sync & Automatic FLH Matching

1. **Heterogeneous garrison ranges (`Occupy.Skills`)**:
   - In vanilla Yuri's Revenge, garrisoned buildings normalize firing range across occupants. Granting `AutoCast` skills via `Occupy.Skills` gives each occupant its own independent channel and `Skill.Range` on the building (e.g. Conscript range 5, GI range 6, Tesla Trooper range 8, Boris range 12).
   - Native garrison firing is suppressed **only** while the building actually holds at least one valid, loaded occupant skill channel; invalid/missing section names never lock out vanilla garrison weapons.
2. **Manual attack, ground force-fire & `Stop` (`S`) integration on garrisoned buildings**:
   - Selecting a building driven by `Occupy.Skills` and clicking an enemy target, `Ctrl`+clicking the ground to force-fire, or pressing `S` (`Stop`) routes directly into the building's occupant skill channels (showing proper attack/out-of-range cursors, engaging targets, or clearing targets and pausing current casts).
3. **Event-driven elite promotion sync**:
   - If an occupant or passenger promotes to Elite while inside a building or transport, its granted channels automatically upgrade from `Occupy.Skills` / `Passenger.Skills` to `Occupy.EliteSkills` / `Passenger.EliteSkills` on the promotion event without per-frame polling.
4. **Automatic container slot FLH resolution (`Auto-FLH`)**:
   - When a stage weapon leaves `Skill.<Stage>.Weapon.FireFLH=0,0,0`, the firing coordinate automatically resolves according to the channel's container slot index:
     1. **Garrisoned building (`Occupant` channel)** -> Building art `MuzzleFlash<SlotIndex>` pixel offset (with proper muzzle animation playback);
     2. **Transport (`Passenger` or multi-instance channel)** -> Transport `AlternateFLH0..N` matching the slot index (e.g. Battle Fortress firing ports `AlternateFLH0` through `AlternateFLH4`);
     3. **Fallback / standard unit skill** -> Primary weapon FLH (`Weapon0` / turret or body origin).

---

## 3. Command Panels & Groups (`[CommandSet]` & `[Group]`)

An INI section is recognized as a `CommandSet` if it defines at least one of: `UI.Buttons`, `UI.Slot1`, `UI.Layout`, `UI.Collect`, `UI.CollectTags`, `UI.ShowPassenger` (`UI.ShowPassengers`), `UI.OverrideOriginal`, or `UI.RevealToAll`.

### 3.1 Panel Identity, Grouping & Visibility Scope

```ini
UI.Group= ; Panel group identifier (case-insensitive, trimmed); <empty>=defaults to THISPANELISBLESSEDBYKENOSIS; all CommandSets sharing a UI.Group merge into one panel and read group-wide settings from an optional [<UI.Group>] section
UI.IsGlobal=No ; No=local panel (members come only from currently selected units; one active local skill panel is shown at a time); Yes=global panel (members come from all in-play player-owned units that have at least one visible button in this panel; always shown)
UI.RevealToAll=No ; Yes=allows a local panel to appear in read-only mode when selecting non-owned/enemy units (shows icons, cooldown/charge/production clocks, and tooltips, but blocks casting, order placement, and autocast toggling); ignored on global panels
UI.Priority=0 ; Integer priority used both to pick which local panel group is shown first and which CommandSet inside a group acts as the base set (higher wins; ties prefer StackMode=Add)
```

> **Important**: Do not mix `UI.IsGlobal=Yes` and `UI.IsGlobal=No` sets inside the same `UI.Group`. Global panels and local panels must use separate `UI.Group` names.

### 3.2 Slot Merging, Stacking & Button Sources

```ini
UI.Combine=No ; Yes=grid-merge buttons from all participating sets in the group into empty slots of the base set (up to 32 slots); No=use StackMode
UI.StackMode=Replace ; Replace=only display the highest-priority base CommandSet in the group (unless UI.Combine=Yes); Add=append lower-priority sets in the group sequentially after the last button of the preceding set
UI.StackOffset=0,0 ; X,Y pixel offset from the last button of the previous set when UI.StackMode=Add (e.g. 0,52 to start a new row below)
UI.Buttons= ; Comma-separated ordered list of CommandButton sections (deduplicated within the group)
UI.Slot<N>= ; Comma-separated candidate CommandButton sections for slot N (N=1..32); picks the first candidate that is not hidden (if all visible candidates are disabled/grayed, picks the first disabled candidate)
```

### 3.3 Dynamic Collectors (`UI.Collect`)

```ini
UI.Collect=No ; Yes=turn this CommandSet into a dynamic Collector (ignores its own UI.Buttons and UI.SlotN, scanning all registered CastSkill buttons instead); No=use explicit UI.Buttons / UI.SlotN
UI.CollectTags= ; Comma-separated tag filter (case-insensitive); <empty>=collect all registered CastSkill buttons; tag list=collect buttons whose UI.Tags intersect this list
```

**Collector rules**:
- Collected buttons are sorted by descending `UI.CollectPriority` (ties preserve deterministic registration order).
- A button only appears in the Collector panel if at least one member unit of the panel owns the bound skill and the skill is currently visible (not hidden).
- Unlike fixed 32-slot sets, Collector panels dynamically size to all matching buttons and support viewport scrolling (`UI.MaxRows` / `UI.MaxColumns` / `UI.ScrollMode`).

### 3.4 Dynamic Passenger / Occupant Eject Bar (`UI.ShowPassenger`)

```ini
UI.ShowPassenger=No ; Yes=turn this CommandSet into a dynamic container member bar (alias: UI.ShowPassengers; forces local scope UI.IsGlobal=No)
```

**`UI.ShowPassenger=Yes` behavior**:
- **Single-selection activation**: Appears automatically only when the local player single-selects an owned, non-empty transport (ground vehicle, naval transport, hovercraft, jumpjet/aircraft) or a garrisoned building.
- **Coexistence with skill bars**: Uses its own `UI.Group` (e.g. `UI.Group=PassengerBar`) and renders simultaneously alongside the selected container's own `SkillUI` panel without competing for `UI.FocusKey`.
- **Fixed-capacity anchor invariance**: The panel's screen bounding box and origin are computed from the container's maximum capacity (`Passengers` or `MaxNumberOccupants`, clamped by `UI.Columns` / `UI.MaxRows`), so boarding or ejecting passengers never causes the bar or remaining buttons to shift position on screen.
- **Event-driven updates**: Rebuilds only when container membership changes (attach/detach/enter/eject/death), adding zero idle frame overhead.
- **Single-click targeted ejection**:
  - **Ground / naval transports**: Ejects the clicked passenger immediately, even while the transport is moving.
  - **Airborne transports**: Parachutes the clicked passenger from mid-air and automatically resets any leftover `Enter` order back to `Guard`.
  - **Garrisoned buildings**: Ejects the clicked infantry outside the building, adjusts `FiringOccupantIndex` safely, and resynchronizes all `Occupy.Skills` channels.

### 3.5 Anchors, Layout & Panel Backgrounds

```ini
UI.Anchor=Screen ; Screen=anchor to screen edge/corner using UI.ScreenAnchor + UI.X/UI.Y; Unit=follow the representative selected unit's screen projection + UI.X/UI.Y (clamped inside viewport with a 4px margin; local panels only, global panels fall back to Screen)
UI.ScreenAnchor=BottomRight ; Screen anchor point: TopLeft | TopRight | BottomLeft | BottomRight | TopCenter | BottomCenter | MiddleLeft (alias LeftMiddle); top anchors automatically add an 8px top margin
UI.X=-8 ; Horizontal pixel offset added to the anchor position
UI.Y=-8 ; Vertical pixel offset added to the anchor position
UI.Layout=Grid ; Button arrangement for standard/stacking sets (Collectors and Combine=Yes panels always use Grid): Grid=wrap by UI.Columns; Horizontal=single row; Vertical=single column
UI.Columns=0 ; Columns per row in Grid layout; 0=single row containing all buttons; positive integer=buttons per row
UI.ButtonWidth=60 ; Button width in pixels (16..128; defaults to [SkillUI] -> UI.ButtonWidth)
UI.ButtonHeight=48 ; Button height in pixels (16..128; defaults to [SkillUI] -> UI.ButtonHeight)
UI.Spacing=4 ; Pixel gap between buttons (0..32; defaults to [SkillUI] -> UI.Spacing)
UI.Background= ; Panel background SHP filename (draws frame 0 on the base CommandSet; .shp extension optional); setting none or no disables the panel background AND turns off UI.DrawBackground
UI.DrawBackground=Yes ; Whether to draw the built-in translucent dark rectangle behind the panel when UI.Background is empty (aliases: UI.SystemBackground, UI.DefaultBackground); No=no dark panel box
UI.Palette= ; Palette filename for UI.Background (.pal optional; <empty>=defaults to palette.pal)
UI.Cloak=gclock2.shp ; Cooldown / recharge / production progress clock overlay SHP (.shp optional; requires >=2 frames; <empty>=disable clock overlay)
UI.Darken=darken.shp ; Disabled / zero-charge darkening overlay SHP (.shp optional; <empty>=disable darken overlay)
```

### 3.6 Viewport Scrolling & Native Sidebar Hijacking (`UI.OverrideOriginal`)

These six keys are read from **Collector CommandSets** and/or from an optional **`[<UI.Group>]` group section** whose section name matches `UI.Group` (Collector values take precedence over group-section values when explicitly set):

```ini
UI.MaxRows=0 ; Maximum visible rows in a floating panel viewport (0=uncapped; ignored when hijacking native sidebar)
UI.MaxColumns=0 ; Maximum visible columns in a floating panel viewport (0=uncapped; ignored when hijacking native sidebar)
UI.ScrollMode=None ; Mouse-wheel scroll axis for floating panels: None | Rows | Columns
UI.ScrollStep=1 ; Rows or columns scrolled per mouse-wheel notch (minimum 1)
UI.OverrideOriginal=No ; Yes=stop drawing vanilla sidebar cameos across all 4 tabs and route this group's panel into native sidebar cameo slots (2 columns, column stride 64px, row stride 50px, mouse-wheel row scrolling over sidebar); No=render as floating panel
UI.OriginalTab=-1 ; Target native sidebar tab when UI.OverrideOriginal=Yes (button UI.OverrideGoTo overrides Collector UI.OriginalTab, which overrides [Group] UI.OriginalTab):
                  ;   -1 = follow currently active native sidebar tab
                  ;   0  = Building tab (aliases: STRUCTURES, TECH, POWER, RESOURCE, INFRASTRUCTURE, DONTCARE)
                  ;   1  = Defense tab  (aliases: DEFENSES, COMBAT)
                  ;   2  = Infantry tab (alias: INFANTRY)
                  ;   3  = Unit tab     (aliases: UNITS, AIRCRAFT)
```

Example standalone `[Group]` section:

```ini
[ProductionVehicles]
UI.OverrideOriginal=Yes
UI.OriginalTab=3
UI.MaxRows=3
UI.MaxColumns=2
UI.ScrollMode=Rows
UI.ScrollStep=1
```

---

## 4. Command Buttons (`[CommandButton]`)

An INI section is recognized as a `CommandButton` if it defines at least one of: `UI.Action`, `UI.Skill`, `UI.Icon`, `UI.IconPCX`, `UI.UIName`, `UI.Text`, `UI.Tags`, or `UI.CollectPriority`.

### 4.1 Actions, Bindings & Collector Tags

```ini
UI.Action=CastSkill ; Button click behavior:
                    ;   CastSkill = cast or order the skill specified by UI.Skill
                    ;   OpenSet   = push UI.CommandSet onto the local panel override stack
                    ;   Back      = pop the top CommandSet from the local override stack
                    ;   Cancel    = clear the entire local override stack
                    ;   Nothing   = passive display/tooltip button (ignores clicks; aliases: ChannelTogglePause, ChannelCancel)
UI.Skill= ; Skill section name bound when UI.Action=CastSkill (auto-registers the Skill section; units must still own the skill for the button to appear)
UI.CommandSet= ; Target local CommandSet section pushed when UI.Action=OpenSet (ignored if target set has UI.IsGlobal=Yes)
UI.Tags= ; Comma-separated tags matched by Collector UI.CollectTags (case-insensitive; any section with UI.Tags or UI.CollectPriority is auto-registered for Collectors even if no CommandSet lists it in UI.Buttons)
UI.CollectPriority=0 ; Descending sort priority inside Collector panels (higher comes first)
UI.OverrideGoTo=-1 ; Per-button native sidebar tab override when inside an OverrideOriginal panel (-1 | 0..3 | STRUCTURES | DEFENSES | INFANTRY | UNITS)
```

### 4.2 Icons & Per-Button Custom Backgrounds

```ini
UI.Icon= ; Button icon SHP filename (.shp optional; always drawn with cameo.pal)
UI.IconFrame=0 ; Frame index of UI.Icon (>=0)
UI.IconPCX= ; Fallback PCX icon filename (.pcx optional; used only when UI.Icon is empty; stretched/clipped to button size)
UI.Background= ; Per-button background SHP filename drawn underneath this button's icon (.shp optional)
UI.BackgroundFrame=0 ; Frame index of the per-button UI.Background SHP (>=0)
UI.BackgroundPalette= ; Palette filename for the per-button UI.Background SHP (.pal optional; <empty>=defaults to palette.pal)
UI.DrawBackground=Yes ; Yes=draw the default dark slot background behind this button when no custom background covers it; No=skip default dark slot fill for this button
```

> **Panel background vs. per-button background**:
> - `UI.Background` / `UI.DrawBackground` on **`[CommandSet]`** controls the **entire panel's** backdrop frame/dark box.
> - `UI.Background` / `UI.BackgroundFrame` / `UI.BackgroundPalette` / `UI.DrawBackground` on **`[CommandButton]`** controls **that individual button's** backdrop underneath its cameo icon.

### 4.3 Tooltips, Hotkeys, AE/Group Gates & Mouse Interactions

```ini
UI.UIName= ; CSF string table key for the button tooltip title
UI.Text= ; Literal fallback tooltip title when UI.UIName is empty or missing (if both are empty, falls back to Skill.Name -> button section name; skills with positive Money cost automatically append a credit cost line)
UI.Hotkey= ; Keyboard hotkey (rising-edge triggered while the button's panel is active): A-Z | 0-9 | F1-F12 | Space | Tab | Enter | Esc
UI.RequireAE= ; Comma-separated Phobos AttachEffectType names required on at least one panel member unit for the button to be listed
UI.RequireMark= ; Comma-separated Phobos AttachEffectType Groups names required on at least one panel member unit for the button to be listed
UI.RequireMode=All ; All=all listed AEs AND all listed Groups must be present; Any=any listed AE or Group suffices
UI.OnFail=Hide ; Hide=omit button from the panel when UI.RequireAE / UI.RequireMark fails; Disable=still list the button
```

**Mouse click summary**:
- **Left-click**: Triggers `UI.Action` (for `Production` / `Factory`, holding `Shift` + left-click queues **5 orders** at once; if paused orders exist, left-click resumes paused orders first; if a `Ready` item is waiting, left-click enters placement/retargeting first). Disabled (grayed) `CastSkill` buttons ignore left-clicks.
- **Right-click**:
  - On `Production` / `Factory` buttons: pauses an active build -> cancels the newest queued order -> cancels a paused order (refunding paid credits) -> or cancels one `Ready` ticket (refunding full price).
  - On non-production buttons with `Skill.AutoCast=Yes`: toggles `AutoCast` across all member units owning that skill (if any member has AutoCast enabled, turns all off; otherwise turns all on).

---

## 5. Skills (`[Skill]`)

An INI section is recognized as a `Skill` if it defines at least one of: `Skill.Name`, `Skill.Type`, `Skill.Cast.AttachEffects`, `Skill.Cast.Weapon`, or `Skill.Cast.Weapons`.

### 5.1 Identity, Skill Types, Caster Selection & Range

```ini
Skill.Name=<section name> ; Display name used as tooltip fallback
Skill.Description= ; Author comment/documentation string (not rendered in UI)
Skill.Type=Self ; Skill execution archetype:
                ;   Self       = instant self-cast on button click
                ;   Target     = enters cursor targeting mode for object or cell selection
                ;   Ground     = alias for Target with Skill.Target.AllowGround defaulting to Yes
                ;   Object     = alias for Target
                ;   Production = build-bar order queue producing Effects, Ready chains, or Building placement
                ;   Factory    = factory build-bar order queue rolling units directly out of the building
Skill.SelectCaster=All ; How many eligible casters act per click:
                       ;   All     = every eligible selected/global member casts (or queues 1 order each)
                       ;   Nearest = picks 1 caster (closest to target for Target skills, preferring fewest queued casts when Queueable=Yes; shortest remaining queue build time excluding paused queues for Production/Factory)
Skill.Range=0 ; Maximum cast distance in cells (2D planar distance); <=0 or GLOBAL means unlimited range (disables distance & MinRange checks)
Skill.MinRange=0 ; Minimum cast distance in cells (only checked when Skill.Range > 0; mobile units closer than MinRange back away first, immobile units fail)
Skill.ApproachTarget=No ; Movement strategy when an object target is beyond Skill.Range: Yes=use engine approach flow; No=approach via Attack mission
Skill.OpportunityFire=No ; Yes=cast immediately on the frame the moving caster enters Skill.Range without stopping first; No=stop movement before starting cast stages
Skill.SetTarget=No ; Default for whether stage start writes the skill target into the caster's native attack target and switches to Attack mission (Target/Ground/Object skills only)
```

### 5.2 Target Filtering (`Target` / `Ground` / `Object`)

Ignored on `Self`, `Production`, and `Factory` skills.

```ini
Skill.Target.AllowGround=No ; Allow targeting empty ground cells (defaults to Yes when Skill.Type=Ground; trees/terrain objects count as ground cells)
Skill.Target.AllowAir=Yes ; Allow targeting airborne Technos
Skill.Target.AllowGroundTarget=Yes ; Allow targeting grounded Technos
Skill.UseOnSelf=No ; Behavior when clicking a unit in the current caster pool / selection (ignored when BuildingEffect is set): Yes=treat as valid object target if filters pass; No=swallow click and stay in targeting mode
Skill.Target.AffectTypes= ; Comma-separated TechnoType ID whitelist (exact case-sensitive ID match; None=<empty>)
Skill.Target.NotAffectTypes= ; Comma-separated TechnoType ID blacklist (checked before AffectTypes)
Skill.Target.OnlyAffectMarks= ; Target must carry at least one active Phobos AttachEffectType belonging to these Groups
Skill.Target.NotAffectMarks= ; Target must not carry any active Phobos AttachEffectType belonging to these Groups
Skill.Target.AffectsOwner=Yes ; Allow targeting same-house units (if both AffectsAllies and AffectsOwner are present, explicit AffectsOwner wins)
Skill.Target.AffectsAllies=Yes ; Allow targeting allied units (setting this also sets the default of AffectsOwner unless AffectsOwner is explicitly specified)
Skill.Target.AffectsEnemies=Yes ; Allow targeting enemy units
Skill.Target.AffectsCivilian=Yes ; Allow targeting civilian / neutral / defeated / MultiplayPassive houses
Skill.Target.AffectBuilding=Yes ; Allow targeting BuildingClass
Skill.Target.AffectInfantry=Yes ; Allow targeting InfantryClass
Skill.Target.AffectUnit=Yes ; Allow targeting UnitClass (vehicles/ships)
Skill.Target.AffectAircraft=Yes ; Allow targeting AircraftClass
Skill.Versus=1,1,1,1,1,1,1,1,1,1,1 ; 11 armor-type flags (None, Flak, Plate, Light, Medium, Heavy, Wood, Steel, Concrete, Special_1, Special_2); 0=disallow target, non-zero=allow target (missing trailing entries default to 1)
Skill.Versus.<ArmorName>=1 ; Custom armor flag (0=disallow, non-zero=allow) for custom armor types registered in [ArmorTypes]
```

**Special target filter overrides**:
- If any stage configures `BuildingEffect`, the skill **only** accepts `BuildingClass` object targets (skipping `AllowAir`/`AllowGroundTarget` and `Versus` checks, checking only house, category, type lists, and `Groups` marks).
- Stage weapons re-validate object targets against the same filter right before firing.

### 5.3 Target Constraints (Cliffs, Walls, LandTypes, Designators, Inhibitors, Adjacency)

Checked independently of `Skill.Range` (even when `Skill.Range=GLOBAL`):

```ini
Skill.SubjectToCliffs=No ; Yes=block cast if the straight line from caster to target cell crosses cliffs
Skill.SubjectToWalls=No ; Yes=block cast if the straight line from caster to target cell crosses walls
Skill.NotAffectLands= ; Comma-separated forbidden target cell LandTypes: Clear, Road, Water, Rock, Wall, Tiberium, Beach, Rough, Ice, Railroad, Tunnel, Weeds
Skill.DesignatorRange=<unset> ; Require at least one valid designator within N cells of target cell (unset or <0 disables check; 0=target cell only)
Skill.Designators= ; Comma-separated TechnoType IDs that count as designators (exact ID match)
Skill.AnyDesignator=No ; Yes=any living non-limbo active Techno matching Designator.Houses counts as a designator
Skill.Designator.Houses=owner ; Comma-separated house filters for designators: owner | allies | team (allies excluding self) | enemy | neutral
Skill.InhibitorRange=<unset> ; Forbid cast if any valid inhibitor (buildings must also be powered) is within N cells of target cell (unset or <0 disables check; 0=target cell only)
Skill.Inhibitors= ; Comma-separated TechnoType IDs that count as inhibitors
Skill.AnyInhibitor=No ; Yes=any active Techno matching Inhibitor.Houses counts as an inhibitor
Skill.Inhibitor.Houses=enemy ; Comma-separated house filters for inhibitors: owner | allies | team | enemy | neutral
Skill.Adjacent=<unset> ; Require a friendly (or allied EligibileForAllyBuilding) BaseNormal building within an N-cell square around target cell (unset or <0 disables check)
```

> During cursor hover/placement preview, cell constraint results are cached for 15 frames per `(Skill, Cell)` and switch the cursor to `Skill.Cursor.NoCast` on failure; clicking forces an immediate fresh check.

### 5.4 Costs, Cooldowns & Multi-Channel Charges

```ini
Skill.Cost.Money=0 ; Credit cost: positive=deduct credits; negative=grant credits (bypasses affordability check); DYNAMIC=use produced BuildingType/UnitType cost * house CostMult (alias: Skill.Cost=Dynamic)
Skill.Cost.Health=0 ; HP cost: positive=deduct HP (requires current HP strictly > cost; never kills caster); negative=heal HP up to max Strength
Skill.Cost.Ammo=0 ; Ammo cost: positive=require MaxAmmo > 0 and current Ammo >= cost, deducts Ammo and triggers reload
Skill.InitialCooldown=0 ; Cooldown frames applied when the skill channel is first granted
Skill.Cooldown=0 ; Cooldown frames applied on payment (ticks down by 1 per logic frame, including while in limbo)
Skill.MaxCharges=0 ; Maximum charges per channel (0=uncharged mode and no charge-based production order cap)
Skill.InitialCharges=<MaxCharges> ; Starting charges per channel (clamped to 0..MaxCharges)
Skill.ChargeTime=0 ; Logic frames to regenerate 1 charge when below MaxCharges (0=never auto-recharges)
```

**Payment & deduction timing**:
- **All-or-nothing payment**: If any cost (`Money`, `Health`, `Ammo`, or charge/cooldown availability) fails, nothing is deducted and the cast aborts.
- **`Windup` protection**: Skills with `Windup.Duration <= 0` pay immediately before entering `Channel`. Skills with `Windup.Duration > 0` pay **when `Windup` completes** right before entering `Channel` — interrupting or canceling `Windup` forfeits zero costs and zero charges.
- **`Production` & `Factory` charges**: `MaxCharges > 0` caps total concurrent orders (`1 active + queued + Ready <= current charges`). Standard `Production` skills deduct `1` charge only when a `Building` is actually placed on the map or a `Ready` ticket is consumed by its `Skill.Next` skill (`Factory` skills use `MaxCharges` strictly as an order concurrency cap without consuming charges).

### 5.5 Availability, Prerequisites & Phobos AE / Group Conditions

```ini
Skill.Default=Available ; Fallback state when no Hide/Disable/Enable condition triggers: Available | Disable | Hide
Skill.Prerequisite= ; Primary AND-list of BuildingType IDs or generic tokens (POWER, FACTORY, BARRACKS, RADAR, TECH, PROC); failing prerequisites always hides the skill
Skill.Prerequisite.Lists=0 ; Number of extra OR-ed prerequisite groups read from Skill.Prerequisite.List0 .. Skill.Prerequisite.List<K> (passing ANY group satisfies prerequisites)
Skill.Prerequisite.List<K>= ; Prerequisite group K (0-indexed; List0 overrides Skill.Prerequisite)
Skill.PrerequisiteOverride= ; Owning ANY type/token in this list bypasses all prerequisite groups
Skill.Prerequisite.Negative= ; Owning ANY type/token in this list hides the skill immediately (evaluated even before PrerequisiteOverride)
Skill.RequireAE= ; Comma-separated active Phobos AttachEffectType names required on the caster
Skill.RequireMark= ; Comma-separated active Phobos AttachEffectType Groups required on the caster
Skill.RequireMode=All ; All=require all listed AEs and Groups; Any=any listed AE or Group satisfies requirement
Skill.OnFail=Hide ; Result when RequireAE / RequireMark fails: Hide | Disable
```

**Dynamic `Hide` / `Disable` / `Enable` condition matrices** (`<Cond>` = `Hide`, `Disable`, or `Enable`):

```ini
Skill.<Cond>.WithTech= ; Trigger if caster's house has ALL listed tech keys at >= WithTechStacks
Skill.<Cond>.WithTechStacks= ; Per-item positive integer stack thresholds aligned with WithTech (defaults to 1)
Skill.<Cond>.WithoutTech= ; Trigger if caster's house has NONE of the listed tech keys at >= WithoutTechStacks
Skill.<Cond>.WithoutTechStacks= ; Per-item positive integer stack thresholds aligned with WithoutTech (defaults to 1)
Skill.<Cond>.WithPrerequisite= ; Trigger if caster's house owns ALL listed TechnoTypes (total owned count, including queued/limbo)
Skill.<Cond>.WithoutPrerequisite= ; Trigger if caster's house owns NONE of the listed TechnoTypes
Skill.<Cond>.WithOwnedTypes= ; Trigger if in-play count of ALL listed TechnoTypes is >= WithOwnedTypesNums
Skill.<Cond>.WithOwnedTypesNums= ; Per-item positive integer thresholds aligned with WithOwnedTypes (defaults to 1)
Skill.<Cond>.WithoutOwnedTypes= ; Trigger if in-play count of ALL listed TechnoTypes is < WithoutOwnedTypesNums
Skill.<Cond>.WithoutOwnedTypesNums= ; Per-item positive integer thresholds aligned with WithoutOwnedTypes (defaults to 1)
Skill.<Cond>.WithAttachEffects= ; Trigger if caster currently has ALL listed Phobos AttachEffectTypes active
Skill.<Cond>.WithoutAttachEffects= ; Trigger if caster currently has NONE of the listed Phobos AttachEffectTypes active
Skill.<Cond>.WithMarks= ; Trigger if caster currently has ALL listed Phobos AttachEffectType Groups active
Skill.<Cond>.WithoutMarks= ; Trigger if caster currently has NONE of the listed Phobos AttachEffectType Groups active
Skill.<Cond>.BelowVeteran=No ; Yes=trigger when caster is below Veteran (or follow rank rule)
Skill.<Cond>.BelowElite=No ; Yes=trigger when caster is below Elite
```

**Fixed evaluation precedence**:
1. `Prerequisite.Negative` / `Prerequisite` / `RequireAE` & `RequireMark` (`OnFail=Hide`) -> **`Hidden`**
2. Any `Skill.Hide.*` clause matches -> **`Hidden`**
3. `RequireAE` & `RequireMark` (`OnFail=Disable`) or any `Skill.Disable.*` clause matches -> **`Disabled`** (button visible & darkened, cannot cast)
4. Any `Skill.Enable.*` clause matches -> **`Available`** (promotes skills whose `Skill.Default` is `Disable` or `Hide`)
5. Otherwise -> **`Skill.Default`**

*(Within a single key such as `WithAttachEffects=A,B`, items combine with **AND**; across different keys under `Skill.Hide.*`, clauses combine with **OR**.)*

### 5.6 Three-Stage Pipeline (`Windup` / `Channel` / `Cast`)

`<Stage>` is one of `Windup`, `Channel`, or `Cast`:

```ini
Skill.<Stage>.Duration=0 ; Duration in logic frames (on Channel, -1 means infinite channeling until interrupted/stopped)
Skill.<Stage>.SetTarget= ; Tri-state override of Skill.SetTarget for this stage: Yes | No | <empty> (inherit Skill.SetTarget)
Skill.<Stage>.Seq= ; Infantry custom sequence frames: StartFrame,FrameCount,FacingMultiplier (infantry lock facing toward target during positive-duration stages)
Skill.<Stage>.StartFrame=0 ; Vehicle custom animation start frame (requires FramesPerFacing > 0)
Skill.<Stage>.FramesPerFacing=0 ; Vehicle frames per facing (0=no custom vehicle frame override)
Skill.<Stage>.Facings=0 ; Vehicle facings count for custom sequence (0=use unit type's Facings, fallback 8)
Skill.<Stage>.FrameRate=1 ; Game frames per animation step (>=1)
Skill.<Stage>.Loop=No ; Yes=loop custom stage sequence; No=hold on final frame
```

**Zero-duration stage semantics**:
- **`Windup.Duration = 0`**: Entire `Windup` stage is skipped (no teleport, no `Start*`/`End*` hooks, no `Windup` effects). Give `Windup` at least `1` frame if you attach effects or teleports to `Windup`.
- **`Channel.Duration = 0`**: Executes `SetTarget`, `TeleportDistance`, `Start*` hooks, and stage-end settlement once; periodic `Weapons` / `AttachEffects` inside `Channel` do not tick.
- **`Cast.Duration = 0`**: Executes `SetTarget`, `TeleportDistance`, `Start*` hooks, fires every entry in `Cast.Weapons` and `Cast.AttachEffects` **once** (ignoring intervals), runs stage-end settlement (`End*`, `SpawnTypes`, `RemoveEffects`, tech mutations, `BuildingEffect`, `OwnerTransfer`), and triggers `Skill.Next`.

### 5.7 Stage Effects (Weapons, Phobos AEs, Spawns & Foundation Eviction, Tech Stacks, BuildingEffect, OwnerTransfer, Teleport)

```ini
Skill.<Stage>.StartWeapons= ; WeaponTypes fired once each at stage start
Skill.<Stage>.StartAttachEffects= ; Phobos AttachEffectTypes attached once each at stage start
Skill.<Stage>.EndWeapons= ; WeaponTypes fired once each at stage end
Skill.<Stage>.EndAttachEffects= ; Phobos AttachEffectTypes attached once each at stage end
Skill.<Stage>.Weapons= ; WeaponTypes fired during the stage aligned with WeaponIntervals
Skill.<Stage>.WeaponIntervals=0 ; Frame intervals aligned with Weapons (<=0: fire once at stage start; N>0: fire every N frames starting on frame N)
Skill.<Stage>.AttachEffects= ; Phobos AttachEffectTypes attached during the stage aligned with AttachEffectIntervals
Skill.<Stage>.AttachEffectIntervals=0 ; Frame intervals aligned with AttachEffects (<=0: attach once at stage start; N>0: attach every N frames)
Skill.<Stage>.RemoveEffects= ; Phobos AttachEffectType names OR Groups names detached aligned with RemoveEffectIntervals
Skill.<Stage>.RemoveEffectIntervals=0 ; Frame intervals aligned with RemoveEffects (<=0: detach once at stage end; N>0: detach every N frames)
Skill.<Stage>.SpawnTypes= ; TechnoTypes spawned aligned with SpawnIntervals (Skill.Cast.SpawnType= is supported as a single-item alias when Cast.SpawnTypes is empty)
Skill.<Stage>.SpawnIntervals=0 ; Frame intervals aligned with SpawnTypes (<=0: spawn once at stage end; N>0: spawn every N frames)
Skill.<Stage>.SpawnAttachEffects= ; Phobos AttachEffectTypes attached to every unit/building spawned by this stage (caster is invoker; Skill.Cast.SpawnAttachEffects also supported)
Skill.<Stage>.SpawnForceMissions= ; Initial Mission names aligned with SpawnTypes (non-buildings only)
Skill.<Stage>.Spawn.ForceMission=None ; Fallback initial Mission for spawned units (e.g. Guard, AttackMove, Hunt, Area_Guard)
Skill.<Stage>.GrantTech= ; House tech stack keys incremented at stage end (permanent on caster's House)
Skill.<Stage>.GrantTechStacks= ; Positive integer stack increments aligned with GrantTech (defaults to 1)
Skill.<Stage>.RemoveTech= ; House tech stack keys decremented at stage end (floored at 0)
Skill.<Stage>.RemoveTechStacks= ; Positive integer stack decrements aligned with RemoveTech (defaults to 1)
Skill.<Stage>.BuildingEffect= ; Native building interaction at stage end:
                              ;   EngineerCapture (aliases: ENGINEER, CAPTURE) = repair friendly/allied/non-capturable neutral building, or capture Capturable=yes building
                              ;   SpyInfiltrate   (aliases: SPY, INFILTRATE)   = infiltrate Spyable=yes building using native infiltration rules
Skill.<Stage>.OwnerTransfer= ; Ownership change at stage end: ToCaster (target converts to caster's house) | ToTarget (caster converts to target's house)
Skill.<Stage>.TeleportDistance=<unset> ; Teleport caster toward target at stage start: <unset> or <=-2=disabled; -1=teleport directly to target cell; 0=stay in place; N>0=advance at most N cells toward target cell (searches up to 12 cells around destination for nearest valid cell and preserves Jumpjet/air altitude)
Skill.<Stage>.KillOccupying=No ; When spawning/placing a building: No=fail if another building occupies the foundation; Yes=destroy occupying buildings on the foundation
Skill.<Stage>.SpawnOnTerrains=Default ; Terrain validation for building placement/spawning:
                                      ;   Default    = reject Water, Rock, Wall, Overlays, and TerrainObjects
                                      ;   Amphibious = allow Water; reject Rock, Wall, Overlays, and TerrainObjects
                                      ;   Navy       = require all foundation cells to be Water without Overlays or TerrainObjects
                                      ;   Everywhere = bypass terrain type rejections
Skill.Cast.PlacementWaitFrames=0 ; Maximum logic frames to wait while evicting mobile units off a pending building foundation (0 = automatic 120 + FoundationCells * 3)
```

**Building placement & automatic foundation eviction**:
- When a `Target` or `Production` skill places a building onto a cell occupied by mobile units, Phobos invokes `Flush_For_Placement` plus scatter/eviction orders on blocking mobile units and polls the foundation for up to `PlacementWaitFrames` frames, placing the building automatically as soon as the cells clear.

### 5.8 Stage Weapon & AE Target Settings

```ini
Skill.<Stage>.WeaponTargetType=Auto ; Who stage weapons fire at: Auto (Target/Ground/Object -> skill target; Self/Production -> self) | Target | Self
Skill.<Stage>.Weapon.IsOnTurret=No ; Yes=compute explicit FireFLH in turret coordinates; No=body coordinates
Skill.<Stage>.Weapon.OmniFire=No ; Yes=cast without waiting for caster/turret to rotate toward target first (read from the first positive-duration stage, or Cast)
Skill.<Stage>.Weapon.FireFLH=0,0,0 ; Firing origin offset F,L,H in leptons (when left at 0,0,0, automatically resolves garrison MuzzleFlashN -> transport AlternateFLH0..N -> primary weapon FLH)
Skill.<Stage>.Weapon.TargetFLH=0,0,0 ; Impact offset F,L,H relative to target (non-zero spawns a temporary invisible Bullet/target proxy at Target + TargetFLH)
Skill.<Stage>.Weapon.FireToTarget=No ; Yes=force weapon to fire at caster's current native engine Target (skips firing if native Target is null)
Skill.<Stage>.AttachEffectTargetType=Auto ; Who stage Phobos AEs attach to: Auto (Self -> caster; Target -> target Techno) | Self | Target (skipped if target is a ground cell)
```

*Precedence for weapon target resolution*: `WeaponTargetType=Self` > `Weapon.FireToTarget=Yes` > `Weapon.TargetFLH` > standard target.

### 5.9 Targeting & Placement Previews

Evaluated from the first stage (in `Cast` -> `Channel` -> `Windup` order) that configures custom preview assets; otherwise falls back to building foundation preview (when placing/spawning/teleporting a building) or unit idle frame preview:

```ini
Skill.<Stage>.PreviewSHP= ; Custom cursor/directional preview SHP (.shp optional; legacy alias: SpawnUnitPreviewSHP)
Skill.<Stage>.PreviewShards= ; Repeated line-shard preview SHP from PreviewOrigin to cursor (.shp optional; overrides PreviewSHP when non-empty, up to 128 shards)
Skill.<Stage>.PreviewPalette= ; Palette filename (.pal optional; legacy alias: SpawnUnitPreviewPalette; <empty>=unit/building palette with player house remap, fallback palette.pal)
Skill.<Stage>.PreviewBuilding= ; Explicit BuildingType used for building ghost & green/red foundation grid preview (overrides PreviewSHP/PreviewShards; <empty>=auto-detect from Production.BuildingType, Cast.SpawnType, stage SpawnTypes, or teleporting building caster)
Skill.<Stage>.PreviewBuildingOnTerrains= ; Terrain mode used for green/red preview cells (<empty>=inherit stage SpawnOnTerrains): Default | Amphibious | Navy | Everywhere
Skill.<Stage>.PreviewSHPOpacity=75 ; Blitter translucency level for SHP/shard/unit preview: 0 (opaque) | 25 | 50 | 75
Skill.<Stage>.PreviewBuildingOpacity=75 ; Blitter translucency level for building ghost preview: 0 (opaque) | 25 | 50 | 75
Skill.<Stage>.PreviewLow=0 ; Start frame (or facing-0 base frame when PreviewFacings > 1)
Skill.<Stage>.PreviewHigh=0 ; End frame for non-directional looping animation (used only when PreviewFacings == 1)
Skill.<Stage>.PreviewFacings=1 ; Directional facings count (1=non-directional; 2..128=Ares-compatible facing index formula)
Skill.<Stage>.PreviewAnimLength=1 ; Animation frames per facing (>=1)
Skill.<Stage>.AnimRate=1 ; Game frames per preview animation frame advance (>=1)
Skill.<Stage>.PreviewShardSpacing=1 ; Distance between shards in leptons (>=1)
Skill.<Stage>.PreviewOrigin=Cursor ; Origin & facing vector source: Cursor (draw at hovered cell, no directional vector) | Unit (caster -> cursor) | Record (recorded click point -> cursor, fallback caster)
```

### 5.10 Chaining (`Skill.Next`) & Per-Caster Cast Queue

```ini
Skill.Next= ; Next Skill section triggered when Cast completes or Production finishes building
Skill.Next.Count=1 ; Number of executions of Skill.Next enqueued (>=1, capped by remaining [General] -> QueueLimit)
Skill.Next.Delay=0 ; Wait frames at the head of the queue before Skill.Next executes (>=0)
Skill.Next.Mode=Auto ; Production completion handoff mode (ignored on non-Production skills, which always use Auto):
                     ;   Auto  = immediately enqueue Skill.Next into the caster's cast queue
                     ;   Ready = store +1 Ready ticket on the Production skill; clicking the Production button (or pressing its hijacked Q/W/E/R tab hotkey) consumes/aims Skill.Next
Skill.Next.Target=Keep ; Target source for Skill.Next:
                       ;   Keep     = reuse current target kind & target object/cell
                       ;   Retarget = open player cursor targeting for Skill.Next (or consume automatically if Skill.Next has AutoCast enabled)
                       ;   Self     = target the caster itself
Skill.Queueable=No ; Yes=player clicks enqueue into the caster's cast queue (allowing queued multi-cast while busy); No=immediate cast
Skill.DrawIndicatorLine=No ; Yes=draw green waypoint lines from the caster through pending and queued targets while SkillUI is active
```

### 5.11 Two-Click Recorded Points (`RecordClickPoint`) & `FireOnce`

Read on `Target` / `Ground` / `Object` skills:

```ini
Skill.RecordClickPoint=No ; Yes=record the clicked object (tracks live object position) or ground cell (bridge-aware) when cast validation succeeds
Skill.UseRecordedPoint=No ; Yes=consume the recorded point as the firing origin for all stage weapons in this cast (clears unconsumed record; persists as active consumed origin until overwritten or targeting is canceled)
Skill.UseRecordedPointForRange=No ; Yes=measure Skill.Range, Skill.MinRange, cursor in-range state, and RangeCircle center from the recorded point instead of the caster
Skill.FireOnce=No ; Yes=exit cursor targeting immediately after one valid click regardless of Shift or Skill.Repeat
```

> **Two-click vector skill pattern**: Set `Skill.RecordClickPoint=Yes`, `Skill.FireOnce=Yes`, `Skill.Next=SecondStageSkill`, `Skill.Next.Target=Retarget` on Skill A, and `Skill.UseRecordedPoint=Yes`, `Skill.Cast.PreviewOrigin=Record`, `Skill.Cast.PreviewShards=...`, `Skill.FireOnce=Yes` on Skill B. Clicking Point A immediately transitions the cursor to Point B with a live shard line anchored at Point A, then fires weapons from Point A toward Point B!

### 5.12 Repeat Casting, Cursors, Range Circles & Failure Audio

```ini
Skill.Repeat=No ; Yes=keep targeting/placement mode active after a valid click even without holding Shift; No=hold Shift to chain-cast
Skill.Cursor.InRange=Attack ; Mouse cursor inside range (built-in cursor name, numeric index, or custom [MouseCursors] entry)
Skill.Cursor.OutOfRange=AttackOutOfRange ; Mouse cursor outside Skill.Range
Skill.Cursor.NoCast=NoMove ; Mouse cursor on invalid target, closer than MinRange, or blocked terrain/designator/inhibitor/foundation
Skill.PreviewRange=0 ; Radius in cells of an extra yellow circle drawn around the hovered cell center during targeting (0=disabled)
Skill.RangeCircle=No ; Yes=draw red range circle(s) around eligible casters while targeting or hovering the skill button (requires Skill.Range > 0 and non-GLOBAL)
Skill.RangeCircle.Combine=No ; Yes=merge overlapping range circles across multiple selected casters into a single clean outer perimeter
Skill.FailSound= ; Voc sound name played on cast failure (ignored if FailEva is set)
Skill.FailEva= ; Vox EVA speech name played on cast failure (takes priority over FailSound)
```

### 5.13 AutoCast (`AutoCast` & `AutoCastForAI`)

```ini
Skill.AutoCast=No ; Yes=allow player-toggleable automatic casting (right-click button to toggle)
Skill.AutoCast.DefaultEnabled=Yes ; Initial AutoCast state when a unit/channel is created (requires Skill.AutoCast=Yes)
Skill.AutoCastForAI=No ; Yes=force-enable AutoCast whenever the skill owner is controlled by an AI house (ignores AutoCast / DefaultEnabled and always scans using Skill.Range)
Skill.AutoCast.Range=0 ; Scan radius in cells for human/standard AutoCast (0=fall back to Skill.Range; <0=scan full map; skills with Skill.Range=GLOBAL do not AutoCast)
Skill.AutoCast.Interval=15 ; Logic frames between target-scan attempts per channel (>=1)
Skill.AutoCast.AffectsOwner=No ; Include same-house objects in AutoCast scan
Skill.AutoCast.AffectsAllies=No ; Include allied objects in AutoCast scan (also enables AffectsOwner unless overridden)
Skill.AutoCast.AffectsEnemies=Yes ; Include enemy objects in AutoCast scan
Skill.AutoCast.AffectsCivilian=No ; Include civilian/neutral objects in AutoCast scan
Skill.AutoCast.AffectTypes= ; TechnoType ID whitelist for AutoCast scan
Skill.AutoCast.NotAffectTypes= ; TechnoType ID blacklist for AutoCast scan
Skill.AutoCast.AffectBuilding=Yes ; Include buildings in AutoCast scan
Skill.AutoCast.AffectInfantry=Yes ; Include infantry in AutoCast scan
Skill.AutoCast.AffectUnit=Yes ; Include vehicles/naval units in AutoCast scan
Skill.AutoCast.AffectAircraft=Yes ; Include aircraft in AutoCast scan
Skill.AutoCast.OnlyAffectMarks= ; Require ALL listed Phobos AttachEffectType Groups on candidate targets
Skill.AutoCast.NotAffectMarks= ; Exclude candidate targets carrying ANY listed Phobos AttachEffectType Group
```

- `Self` skills auto-cast directly on the caster; `Production` / `Factory` skills automatically place 1 build order every `Interval` frames while eligible; `Target` skills scan in-play objects (never empty ground or the caster itself), apply both `AutoCast.*` filters and `Skill.Target.*` / `Versus` filters, skip targets inside `MinRange`, and pick the closest valid object.

### 5.14 `Production` Mode & Ready Placement Lifecycle

```ini
Skill.Production.Duration=0 ; Total build frames (0 or <0 completes next frame; GLOBAL=compute from produced BuildingType global cost & BuildSpeed, minimum 1 frame)
Skill.Production.BuildTimeMultiplier=1.0 ; Positive multiplier applied to computed build frames
Skill.Production.Payment=Upfront ; Upfront=pay full Money + non-money costs on order start; PerStep=pay non-money costs on start and deduct Money frame-by-frame across Duration (pauses automatically on insufficient funds and auto-resumes when credits recover)
Skill.Production.Mode=Effect ; Completion branch when Skill.Next is empty:
                             ;   Effect   = execute this skill's Cast stage immediately
                             ;   Building = grant +1 Ready ticket; clicking button enters building foundation preview & placement
Skill.Production.BuildingType= ; BuildingType placed when Production.Mode=Building (<empty>=fall back to Skill.Cast.SpawnType)
Skill.Production.AttachEffects= ; Phobos AttachEffectTypes attached to the newly placed building (caster is invoker)
Skill.QueueName=<section name> ; Shared FIFO production queue name on the same caster (all Production/Factory skills sharing QueueName share one active build slot and FIFO queue)
```

**EVA audio feedback (player-owned units)**:
- Order started (when idle with 0 queued/ready): `EVA_Building`
- Build bar finished (`Production`): `EVA_ConstructionComplete` (`Factory` plays `EVA_UnitReady` upon unit spawn instead)
- Right-click manual pause: `EVA_OnHold`
- Right-click cancel queued/paused/ready order: `EVA_Canceled`

### 5.15 `Factory` Rollout Mode (3D Spawn Height, Trajectory & Door Animations)

`Skill.Type=Factory` must be owned by a `BuildingClass` caster. It reuses `Skill.Production.Duration`, `BuildTimeMultiplier`, `Payment`, `QueueName`, `Skill.Cost.*`, and `Skill.MaxCharges` (as order cap), then spawns and rolls out `Skill.Factory.UnitType`:

```ini
Skill.Factory.UnitType= ; Non-building TechnoType spawned on completion (empty or BuildingType cancels the order)
Skill.Factory.SpawnCell=0,0 ; X,Y or X,Y,Height offset relative to the factory's top-left foundation cell; Height is an optional non-negative lepton Z offset above ground (e.g. 2,2,768 for elevated airship/aircraft rollout)
Skill.Factory.ExitFLH=0,0,0 ; Rollout destination F,L,H offset in leptons relative to the spawned unit's initial coordinate/facing
Skill.Factory.MoveTime=0 ; Rollout interpolation frames (0 or 1=arrive next frame; >=2=unmark occupation, interpolate smoothly per frame with optional ArcHeight, restore occupation on arrival, then issue rally move)
Skill.Factory.SpawnInitialDelay=0 ; Delay frames between build-bar completion and actual unit creation (build queue is freed immediately on bar completion; CreatePointAnim plays on bar completion)
Skill.Factory.SpawnFacing=E ; Initial body & turret facing: N | NE | E | SE | S | SW | W | NW (or full names), 0..255, or NONE/DEFAULT/-1 (keep default)
Skill.Factory.MoveToExit=Yes ; Yes=interpolate unit position from SpawnCell to ExitFLH over MoveTime; No=only run MoveTime timer without overriding unit coordinates
Skill.Factory.ArcHeight=0 ; Parabolic Z-arc peak offset in leptons added during MoveToExit interpolation (positive arches upward, negative downward)
Skill.Factory.ArcPeakPercent=50 ; Percentage (1..99, fallback 50) along MoveTime where ArcHeight reaches its apex
Skill.Factory.DoorTime=1 ; Lifetime in frames for factory door animations (>=1)
Skill.Factory.Door=Auto ; Which door animation pair to spawn when the unit is created: Auto (uses Ground) | Ground | Air
Skill.Factory.HideIdleAnim=No ; Yes=hide the factory building's native IdleAnim while DoorTime is active, restoring it afterward
Skill.Factory.AttachEffects= ; Phobos AttachEffectTypes attached to the spawned unit (factory building is invoker)
Skill.Factory.CreateAtRally=No ; Yes=if the factory has a valid rally point, spawn directly at the rally point (preserving SpawnCell Height) and skip SpawnCell->ExitFLH rollout
Skill.Factory.CreatePointAnim= ; AnimType played once at SpawnCell ground level when the build bar finishes (house-remapped to factory owner)
Skill.Factory.RallyPointAnim= ; AnimType played once at the factory rally point when the unit spawns at or finishes rolling out toward the rally point
Skill.Factory.<Group>.<Layer>.Anim= ; Door AnimType created at the factory's render coords (<Group> = Ground | Air, <Layer> = Under | Over)
Skill.Factory.<Group>.<Layer>.AnimDamaged= ; Damaged door AnimType used when factory health is Yellow/Red (<empty>=fall back to Anim)
Skill.Factory.<Group>.<Layer>.ZAdjust=0 ; ZAdjust offset for this door animation
Skill.Factory.<Group>.<Layer>.YSort=0 ; YSort offset for this door animation
```

---

## 6. Pure-Phobos Sample Reference (`samples/rulesmodstupid.ini`)

See `samples/rulesmodstupid.ini` (include via `[#include]` in `rulesmd.ini`) for a complete, ready-to-run pure Phobos + vanilla Yuri's Revenge showcase covering:
1. **`UI.OverrideOriginal=Yes` sidebar hijacking + `Collector` panels** on `NACNST` (buildings & defenses), `NAHAND` (infantry), and `NAWEAP` (vehicles).
2. **`Skill.Type=Factory` ground & elevated aerial rollouts** on `NAWEAP`: Rhino Tank (`PLV_Produce_HTNK`, ground rollout) and Kirov Airship (`PLV_Produce_ZEP`, elevated `SpawnCell=2,2,768` aerial rollout).
3. **Two-click `RecordClickPoint` -> `UseRecordedPoint` vector missile & `PreviewShards` line preview** on Conscript (`E2`).
4. **3-charge `Queueable` cast queue + `DrawIndicatorLine`, `Production` -> `Auto` `Self` unit spawn with native Phobos `[AttachEffectTypes]` (`HTNK_DropArmorBuff`), and `2x` duplicate multi-instance channels (`TestTwinSalvo,TestTwinSalvo`)** on Rhino Tank (`HTNK`).
5. **Global `UI.ShowPassenger=Yes` dynamic eject bar (`TestGlobalPassengerSet`)** supporting Flak Track (`HTK`), Battle Fortress (`BFRT`), Nighthawk Helicopter (`SHAD` mid-air parachute drop with `Guard` reset), and Battle Bunker (`NABNKR`).
6. **Heterogeneous-range `Occupy.Skills` & `Occupy.EliteSkills`** in Battle Bunker (`NABNKR`) with `E2` (range 5 / elite 6), `E1` (range 6), `SHK` (range 8), and `BORIS` (range 12), auto-matching `MuzzleFlash` slots and supporting manual target/ground force-fire/`Stop` (`S`).
7. **Multi-instance `Passenger.Skills` + automatic `AlternateFLH0..4` port matching** on Battle Fortress (`BFRT` + boarding `FLAKT`).
