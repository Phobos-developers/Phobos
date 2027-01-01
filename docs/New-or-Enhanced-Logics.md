# New / Enhanced Logics

This page describes all the engine features that are either new and introduced by Phobos or significantly extended or expanded.

## New types / ingame entities

### Attached Effects

- Similar (but not identical) to [Ares' AttachEffect](https://ares-developers.github.io/Ares-docs/new/attacheffect.html), but with some differences and new features. The largest difference is that here attached effects are explicitly defined types.
  - `Duration` determines how long the effect lasts for. It can be overriden by `DurationOverrides` on TechnoTypes and Warheads.
    - If `Duration.ApplyFirepowerMult` set to true, the duration will multiply the invoker's firepower multipliers if it's not negative. Can't reduce duration to below 0 by a negative firepower multiplier.
    - If `Duration.ApplyArmorMultOnTarget` set to true, the duration will divide the target's armor multipliers if it's not negative. This'll also include `ArmorMultiplier` from its own and ignore `ArmorMultiplier.Allow/DisallowWarheads`. Can't reduce duration to below 0 by a negative armor multiplier.
  - `Cumulative`, if set to true, allows the same type of effect to be applied on same object multiple times, up to `Cumulative.MaxCount` number or with no limit if `Cumulative.MaxCount` is a negative number. If the target already has `Cumulative.MaxCount` number of the same effect applied on it, trying to attach another will refresh duration of the attached instance with shortest remaining duration.
  - `Powered` controls whether or not the effect is rendered inactive if the object it is attached to is deactivated (`PoweredUnit` or affected by EMP) or on low power. What happens to animation is controlled by `Animation.OfflineAction`.
  - `DiscardOn` accepts a list of values corresponding to conditions where the attached effect should be discarded. Defaults to `none`, meaning it is never discarded.
    - `entry`: Discard on exiting the map when entering transports or buildings etc.
    - `move`: Discard when the object the effect is attached on moves. Ignored if the object is a building.
    - `stationary`: Discard when the object the effect is attached on stops moving. Ignored if the object is a building.
    - `drain`: Discard when the object is being affected by a weapon with `DrainWeapon=true`.
    - `inrange`: Discard if within weapon range from current target. Distance can be overridden via `DiscardOn.RangeOverride`.
    - `outofrange`: Discard if outside weapon range from current target. Distance can be overridden via `DiscardOn.RangeOverride`.
    - `firing`: Discard when firing a weapon. This counts special weapons that are not actually fired such as ones with `Spawner=true` or `DrainWeapon=true`. `DiscardOn.Firing.Count` determines the firing amount to discard the effect.
    - `receiveddamage`: Discard when receiving damage. `DiscardOn.ReceivedDamage.Count` determines the received damage amount to discard the effect. `DiscardOn.ReceivedDamage.AffectsHouse` determines it can be discarded by which house's damage.
    - `selling`: Discard when the building to which the effect is attached is sold.
    - `undeploying`: Discard when the building to which the effect is attached performs undeploy.
    - `harvesting`: Discard when the object the effect is attached is harvesting ore. This can only be used when `DiscardOn.ConsiderHarvestingAsStationary=false`.
    - `invokerdie`: Discard when the invoker of the effect is destroyed.
    - `ammo`: Discard when the ammo of the object the effect is attached to is within the interval `[DiscardOn.Ammo.MinimumAmount, DiscardOn.Ammo.MaximumAmount]` (set to `-1` to ignore either bound).
    - `health`: Discard when the health percentage of the object the effect is attached to is within the interval `(DiscardOn.Health.AbovePercent, DiscardOn.Health.BelowPercent]` (set to `-1` to ignore either bound).
    - `mission`: Discard when the current mission of the object the effect is attached to matches any one in the `DiscardOn.Missions` list (or `DiscardOn.AIMissions` for AI-controlled objects, if set).
    - `landtype`: Discard when the land type of the cell where the object the effect is attached to is currently located matches any land type in the `DiscardOn.LandTypes` list.
    - `sequence`: Discard when the infantry to which the effect is attached is playing a sequence that matches any one in the `DiscardOn.Sequences` list.
    - `ownerchange`: Discard when an owner change of the object the effect is attached to happens. `DiscardOn.OwnerChange.IgnoreRevertOnExit` defines whether to ignore the case where `Passengers.SyncOwner.RevertOnExit=true` causes ownership change. `DiscardOn.OwnerChange.HumanToComputer/ComputerToHuman` defines whether the discard will happen if the object's ownership has been changed from human to computer or from computer to human.
  - `DiscardOn.Sequences.Immediate` defines whether the `sequence` discard condition triggers immediately while the infantry is playing a matching sequence, or only when the infantry starts playing its next sequence after finishing that sequence.
  - `DiscardOn.MoveBasedOnDestination` defines whether to determine the movement state according to the presence or absence of a destination. It treats Jumpjet units hovering in the air as movement, and units that have no destination but are turning as stationary.
    - If used for an AE that has `DiscardOn=harvesting`, in order for it to judge correctly, this should be set to `true`.
  - `DiscardOn.ConsiderHarvestingAsStationary` defines whether to treat `harvesting` as `stationary`. When this flag is set to `false`, `DiscardOn=harvesting` can be used and it will not be considered `stationary` while `harvesting`.
    - In other words, the original `DiscardOn=stationary` is equivalent to `DiscardOn=harvesting,stationary` when this flag is set to `false`.
  - `AllowTransfer` controls whether or not the effect can be transferred if the TechnoType changes (such as `(Un)DeploysInto` or Ares type conversion). If not set, defaults to false if the effect was attached by the TechnoType itself, otherwise true.
    - `AllowTransfer.Convert` can be used to set this separately for type conversion, defaults to value of `AllowTransfer`.
  - If `PenetratesIronCurtain` is not set to true, the effect is not applied on currently invulnerable objects.
    - `PenetratesForceShield` can be used to set this separately for Force Shielded objects, defaults to value of `PenetratesIronCurtain`.
  - `AffectTypes`, if set to a non-empty list, restricts the effect to only be applicable on the specific unit types listed. If this is not set or empty, no whitelist filtering occurs. This check has the highest priority.
  - `IgnoreTypes`, if set to a non-empty list, prevents the effect from being applied to any of the specific unit types listed. If this is not set or empty, no blacklist filtering occurs. This check is performed after `AffectTypes`.
  - `AffectsTarget`, if set to a non-empty list, restricts the effect to only be applicable on units belonging to the specified target categories (e.g., infantry, units, aircraft, buildings). This check is performed after both type-based filters.
  - `Animation` defines animation to play in an indefinite loop for as long as the effect is active on the object it is attached to.
    - If `Animation.ResetOnReapply` is set to true, the animation playback is reset every time the effect is applied if `Cumulative=false`.
    - `Animation.OfflineAction` determines what happens to the animation when the attached object is deactivated or not powered. Only applies if `Powered=true`.
    - `Animation.TemporalAction` determines what happens to the animation when the attached object is under effect of `Temporal=true` Warhead.
    - `Animation.UseInvokerAsOwner` can be used to set the house and TechnoType that created the effect (e.g firer of the weapon that applied it) as the animation's owner & invoker instead of the object the effect is attached to.
    - `Animation.HideIfAttachedWith` contains list of other AttachEffectTypes that if attached to same techno as the current one, will hide this effect's animation.
    - `Animation.DrawOffsetN` (where N is integer starting from 0) can be used to define draw offset rules for the animation. These are parsed starting from index 0 until offset with value 0,0 is encountered.
      - `Animation.DrawOffsetN.RequiredTypes` contains list other AttachEffectTypes that need to be attached on the same techno as the current one for the draw offset rule to apply. Note that this does not currently work correctly together with `Animation.HideIfAttachedWith`, animations hidden by this may not cause drawing offset rules to be updated even if they should.
  - `CumulativeAnimations` can be used to declare a list of animations used for `Cumulative=true` types instead of `Animation`. An animation is picked from the list in order matching the number of active instances of the type on the object, with last listed animation used if number is higher than the number of listed animations. This animation is only displayed once and is transferred from the effect to another of same type (specifically one with longest remaining duration), if such exists, upon expiration or removal. Note that because `Cumulative.MaxCount` limits the number of effects of same type that can be applied this can cause animations to 'flicker' here as effects expire before new ones can be applied in some circumstances.
    - `CumulativeAnimations.RestartOnChange` determines if the animation playback is restarted when the type of animation changes, if not then playback resumes at frame at same position relative to the animation's length.
    - `CumulativeAnimations.CountIncrement` controls how many active instances are required to move onto next animation in the list. Has to be greater than 0, values below 1 will behave as if it was set to 1 and will output developer warning in the log.
  - Attached effect can fire off a weapon when expired / removed / object dies by setting `ExpireWeapon`.
    - `ExpireWeapon.TriggerOn` determines the exact conditions upon which the weapon is fired, defaults to `expire` which means only if the effect naturally expires.
    - `ExpireWeapon.CumulativeOnlyOnce`, if set to true, makes it so that `Cumulative=true` attached effects only detonate the weapon once period, instead of once per active instance. On `remove` and `expire` condition this means it will only detonate after last instance has expired or been removed.
    - `ExpireWeapon.UseInvokerAsOwner` can be used to set the house and TechnoType that created the effect (e.g firer of the weapon that applied it) as the weapon's owner & invoker instead of the object the effect is attached to.
  - `Tint.Color` & `Tint.Intensity` can be used to set a color tint effect and additive lighting increase/decrease on the object the effect is attached to, respectively.
    - `Tint.VisibleToHouses` can be used to control which houses can see the tint effect.
    - `Tint.Cumulative` can be used to customize if the tinting stacks with effects that have `Cumulative` set to true.
  - `FirepowerMultiplier`, `ArmorMultiplier`, `SpeedMultiplier` and `ROFMultiplier` can be used to modify the object's firepower, armor strength, movement speed and weapon reload rate, respectively.
    - `ArmorMultiplier.AllowWarheads` and `ArmorMultiplier.DisallowWarheads` can be used to restrict which Warheads the armor multiplier is applied to when dealing damage.
    - `ArmorMultiplier.Chance` can be used to set the chance of whether the armor multiplier will take effect or not when taking damage.
    - `ArmorMultiplier.Delay` can be used to set the delay of armor multiplier taking effect when taking damage since the last time.
    - `ArmorMultiplier.AffectsHouse` can be used to set which houses the armor multiplier will take effect.
    - `ArmorMultiplier.HitAnim` can be used to set the animation that'll be played when taking damage. Won't be displayed if the armor multiplier doesn't take effect due to `ArmorMultiplier.Allow/DisallowWarheads`, `ArmorMultiplier.Chance` or `ArmorMultiplier.AffectsHouse` settings. If more than one animation is listed, a random one is selected.
    - If `ROFMultiplier.ApplyOnCurrentTimer` is set to true, `ROFMultiplier` is applied on currently running reload timer (if any) when the effect is first applied.
  - If `Cloakable` is set to true, the object the effect is attached to is granted ability to cloak itself for duration of the effect.
  - `ForceDecloak`, if set to true, will uncloak and make the object the effect is attached to unable to cloak itself for duration of the effect.
  - `WeaponRange.Multiplier` and `WeaponRange.ExtraRange` can be used to multiply the weapon firing range of the object the effect is attached to, or give it an increase / decrease (measured in cells), respectively. `ExtraRange` is cumulatively applied from all attached effects after all `Multiplier` values have been applied.
    - `WeaponRange.AllowWeapons` can be used to list only weapons that can benefit from this range bonus and `WeaponRange.DisallowWeapons` weapons that are not allowed to, respectively.
    - On TechnoTypes with `OpenTopped=true`, `OpenTopped.UseTransportRangeModifiers` can be set to true to make passengers firing out use the transport's active range bonuses instead. `[General] -> OpenTopped.UseTransportRangeModifiers` defines its global default value.
  - `Crit.Multiplier` and `Crit.ExtraChance` can be used to multiply the [critical hit](#chance-based-extra-damage-or-warhead-detonation--critical-hits) chance or grant a fixed bonus to it for the object the effect is attached to, respectively.
    - `Crit.AllowWarheads` can be used to list only Warheads that can benefit from this critical hit chance multiplier and `Crit.DisallowWarheads` weapons that are not allowed to, respectively.
  - `RevengeWeapon` can be used to temporarily grant the specified weapon as a [revenge weapon](#revenge-weapon) for the attached object.
    - `RevengeWeapon.AffectsHouse` customizes which houses can trigger the revenge weapon.
    - `RevengeWeapon.UseInvokerAsOwner` can be used to set the house and TechnoType that created the effect (e.g firer of the weapon that applied it) as the weapon's owner & invoker instead of the object the effect is attached to.
  - `ReflectDamage` can be set to true to have any positive damage dealt to the object the effect is attached to be reflected back to the attacker. `ReflectDamage.Warhead` determines which Warhead is used to deal the damage, defaults to `[CombatDamage] -> C4Warhead`. If `ReflectDamage.Warhead.Detonate` is set to true, the Warhead is fully detonated instead of used to simply deal damage. `ReflectDamage.Chance` determines the chance of reflection. `ReflectDamage.Delay` can be used to set the delay of reflect damage taking effect when taking damage since the last time. `ReflectDamage.Multiplier` is a multiplier to the damage received and then reflected back, while `ReflectDamage.Override` directly overrides the damage. Already reflected damage cannot be further reflected back.
    - Warheads can prevent reflect damage from occuring by setting `SuppressReflectDamage` to true. `SuppressReflectDamage.Types` can control which AttachEffectTypes' reflect damage is suppressed, if none are listed then all of them are suppressed. `SuppressReflectDamage.Groups` does the same thing but for all AttachEffectTypes in the listed groups.
    - `ReflectDamage.UseInvokerAsOwner` can be used to set the house and TechnoType that created the effect (e.g firer of the weapon that applied it) as the reflected damage's owner & invoker instead of the object the effect is attached to.
  - `DisableWeapons` can be used to disable ability to fire any and all weapons.
    - On TechnoTypes with `OpenTopped=true`, `OpenTopped.CheckTransportDisableWeapons` can be set to true to make passengers not be able to fire out if transport's weapons are disabled by `DisableWeapons`. `[General] -> OpenTopped.CheckTransportDisableWeapons` defines its global default value.
  - `Unkillable` can be used to prevent the techno from being killed by taken damage (minimum health will be 1).
  - It is possible to set groups for attach effect types by defining strings in `Groups`.
    - Groups can be used instead of types for removing effects and weapon filters.

- AttachEffectTypes can be attached to TechnoTypes using `AttachEffect.AttachTypes`.
  - `AttachEffect.DurationOverrides` can be used to override the default durations. Duration matching the position in `AttachTypes` is used for that type, or the last listed duration if not available.
  - `AttachEffect.Delays` can be used to set the delays for recreating the effects on the TechnoType after they expire. Defaults to 0 (immediately), negative values mean the effects are not recreated. Delay matching the position in `AttachTypes` is used for that type, or the last listed delay if not available.
  - `AttachEffect.InitialDelays` can be used to set the delays before first creating the effects on TechnoType. Defaults to 0 (immediately). Delay matching the position in `AttachTypes` is used for that type, or the last listed delay if not available.
  - `AttachEffect.RecreationDelays` is used to determine if the effect can be recreated if it is removed completely (e.g `AttachEffect.RemoveTypes`), and if yes, how long this takes. Defaults to -1, meaning no recreation. Delay matching the position in `AttachTypes` is used for that type, or the last listed delay if not available.
    - Note that neither `InitialDelays` or `RecreationDelays` count down if the effect cannot currently be active due to `DiscardOn` condition.

- AttachEffectTypes can be attached to TechnoTypes of a specific Country when they're created using `AttachEffect.AttachTypes`.
  - `AffectTypes`, `IgnoreTypes` and `AffectsTarget` of the attached effect can be used to define which TechnoType can these effects attached to.
  - `AttachEffect.DurationOverrides`, `AttachEffect.Delays`, `AttachEffect.InitialDelays` and `AttachEffect.RecreationDelays` have the same functionalities like those tags on TechnoTypes.
  - `AttachEffect.AttachOnOwnerChange` can be used to make the Country's AttachEffectTypes also attach to a TechnoType once it's changed to this house.

- AttachEffectTypes can be attached to objects via Warheads or Weapons using `AttachEffect.AttachTypes`. When it is used on a Warhead, it will only be used when the warhead hits the target within the cellspread range. When it is used on a Weapon, it will directly act on the target at the instant after firing.
  - `AttachEffect.DurationOverrides` can be used to override the default durations. Duration matching the position in `AttachTypes` is used for that type, or the last listed duration if not available.
  - `AttachEffect.InitialDelays` can be used to set the delays before first creating the effects on TechnoType. Defaults to 0 (immediately). Delay matching the position in `AttachTypes` is used for that type, or the last listed delay if not available.
  - `AttachEffect.CumulativeSourceMaxCount` can be used to determine the maximum count of `Cumulative=true` effect from this source, or with no limit if `AttachEffect.CumulativeSourceMaxCount` is a negative number. Work independently from `Cumulative.MaxCount` of the effect. If the target already has `AttachEffect.CumulativeSourceMaxCount` number of the same effect from the same source applied on it, trying to attach another will refresh duration of the attached instance with shortest remaining duration.
  - `AttachEffect.CumulativeRefreshAll` if set to true makes it so that trying to attach `Cumulative=true` effect to a target that already has `Cumulative.MaxCount` amount of effects will refresh duration of all attached effects of the same type instead of only the one with shortest remaining duration. If `AttachEffect.CumulativeRefreshAll.OnAttach` is also set to true, this refresh applies even if the target does not have maximum allowed amount of effects of same type.
  - `AttachEffect.CumulativeRefreshSameSourceOnly` controls whether or not trying to apply `Cumulative=true` effect on target requires any existing effects of same type to come from same Warhead by same firer for them to be eligible for duration refresh.
  - `AttachEffect.ReplaceLongerDuration` controls whether or not to refresh duration if there's already an attached instance (or the attached instance with shortest remaining duration if `Cumulative=true` and already reaches `Cumulative.MaxCount`) with longer remaining duration. Doesn't work when `AttachEffect.CumulativeRefreshAll=true`.
  - Attached Effects can be removed from objects by Warheads using `AttachEffect.RemoveTypes` or `AttachEffect.RemoveGroups`.
    - `AttachEffect.CumulativeRemoveMinCounts` sets minimum number of active instaces per `RemoveTypes`/`RemoveGroups` required for `Cumulative=true` types to be removed.
    - `AttachEffect.CumulativeRemoveMaxCounts` sets maximum number of active instaces per `RemoveTypes`/`RemoveGroups` for `Cumulative=true` that are removed at once by this Warhead.

- Weapons can require attached effects on target to fire, or be prevented by firing if specific attached effects are applied.
  - `AttachEffect.RequiredTypes` can be used to list attached effects required to be on target to fire. If `AttachEffect.Required.Any` is set to true, any of the listed effect types will allow firing if present. Otherwise, all listed effect types must be present to allow firing.
  - `AttachEffect.DisallowedTypes` can be used to list attached effects that when present prevent the weapon from firing. If `AttachEffect.Disallowed.Any` is set to true, any of the listed effect types will prevent firing if present. Otherwise, all listed effect types must be present to prevent firing.
  - `AttachEffect.Required/DisallowedGroups` have the same effect except applied with/to all types that have one of the listed groups in their `Groups` listing.
  - `AttachEffect.Required/Disallowed.Houses` can be used to set effects from which houses can allow/prevent firing.
  - `AttachEffect.(Required|Disallowed)MinCounts & (Required|Disallowed)MaxCounts` can be used to set the minimum and maximum number of instances required / disallowed to be on the Techno for `Cumulative=true` types (ignored for other types) respectively.
  - `AttachEffect.IgnoreFromSameSource` can be set to true to ignore effects that have been attached by the firer of the weapon and its Warhead. `AttachEffect.SameSourceOnly` does the opposite thing that'll ignore effects that come from other sources.
  - `AttachEffect.CheckOnFirer` is set to true makes it so that the required / disallowed attached effects are checked from the firer of the weapon instead of the target.

In `rulesmd.ini`:
```ini
[General]
DiscardOn.Sequences.Immediate=true                 ; boolean
DiscardOn.MoveBasedOnDestination=false             ; boolean
DiscardOn.ConsiderHarvestingAsStationary=true      ; boolean
OpenTopped.UseTransportRangeModifiers=false        ; boolean
OpenTopped.CheckTransportDisableWeapons=false      ; boolean
AttachEffect.ReplaceLongerDuration=false           ; boolean
AttachEffect.AttachOnOwnerChange=false             ; boolean

[AttachEffectTypes]
0=SOMEATTACHEFFECT

[SOMEATTACHEFFECT]                                 ; AttachEffectType
Duration=0                                         ; integer - game frames or negative value for indefinite duration
Duration.ApplyFirepowerMult=false                  ; boolean
Duration.ApplyArmorMultOnTarget=false              ; boolean
Cumulative=false                                   ; boolean
Cumulative.MaxCount=-1                             ; integer
Powered=false                                      ; boolean
DiscardOn=none                                     ; List of discard condition enumeration (none|entry|move|stationary|drain|inrange|outofrange|firing|receiveddamage|selling|undeploying|harvesting|invokerdie|ammo|health|mission|landtype|sequence|ownerchange)
DiscardOn.Ammo.MinimumAmount=-1                    ; integer
DiscardOn.Ammo.MaximumAmount=-1                    ; integer
DiscardOn.Health.BelowPercent=-1                   ; floating point value
DiscardOn.Health.AbovePercent=-1                   ; floating point value
DiscardOn.Firing.Count=1                           ; integer
DiscardOn.ReceivedDamage.Count=1                   ; integer
DiscardOn.ReceivedDamage.AffectsHouse=all          ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
DiscardOn.Missions=                                ; List of MissionTypes
DiscardOn.AIMissions=                              ; List of MissionTypes, default to [AttachEffectType] -> DiscardOn.Missions
DiscardOn.LandTypes=                               ; List of LandTypes (none | clear | road | water | rock | wall | tiberium | beach | rough | ice | railroad | tunnel | weeds)
DiscardOn.Sequences=                               ; List of Sequences (ready | guard | prone | walk | fireup | fireprone | secondaryfire | secondaryprone | down | crawl | up | idle1 | idle2 | die1 | die2 | die3 | die4 | die5 | deploy | deployed | deployedfire | deployedidle | undeploy | paradrop | cheer | panic | shovel | carry | fly | hover | firefly | tumble | airdeathstart | airdeathfalling | airdeathfinish | tread | swim | wetattack | wetidle1 | wetidle2 | wetdie1 | wetdie2)
DiscardOn.Sequences.Immediate=                     ; boolean, default to [General] -> DiscardOn.Sequences.Immediate
DiscardOn.RangeOverride=                           ; floating point value, distance in cells
DiscardOn.MoveBasedOnDestination=                  ; boolean, default to [General] -> DiscardOn.MoveBasedOnDestination
DiscardOn.ConsiderHarvestingAsStationary=          ; boolean, default to [General] -> DiscardOn.ConsiderHarvestingAsStationary
DiscardOn.OwnerChange.HumanToComputer=true         ; boolean
DiscardOn.OwnerChange.ComputerToHuman=true         ; boolean
DiscardOn.OwnerChange.IgnoreRevertOnExit=false     ; boolean
AllowTransfer=                                     ; boolean
AllowTransfer.Convert=                             ; boolean
PenetratesIronCurtain=false                        ; boolean
PenetratesForceShield=                             ; boolean
AffectTypes=                                       ; List of TechnoTypes
IgnoreTypes=                                       ; List of TechnoTypes
AffectsTarget=all                                  ; List of TechnoType Enumeration (none|infantry|units|aircraft|buildings|all)
Animation=                                         ; AnimationType
Animation.ResetOnReapply=false                     ; boolean
Animation.OfflineAction=Hides                      ; AttachedAnimFlag (None, Hides, Temporal, Paused or PausedTemporal)
Animation.TemporalAction=None                      ; AttachedAnimFlag (None, Hides, Temporal, Paused or PausedTemporal)
Animation.UseInvokerAsOwner=false                  ; boolean
Animation.HideIfAttachedWith=                      ; List of AttachEffectTypes
Animation.DrawOffsetN=0,0                          ; X,Y, pixels relative to default
Animation.DrawOffsetN.RequiredTypes=               ; List of AttachEffectTypes
CumulativeAnimations=                              ; List of AnimationTypes
CumulativeAnimations.RestartOnChange=true          ; boolean
CumulativeAnimations.CountIncrement=1              ; integer
ExpireWeapon=                                      ; WeaponType
ExpireWeapon.TriggerOn=expire                      ; List of expire weapon trigger condition enumeration (none|expire|remove|death|discard|all)
ExpireWeapon.CumulativeOnlyOnce=false              ; boolean
ExpireWeapon.UseInvokerAsOwner=false               ; boolean
Tint.Color=0,0,0                                   ; integer - Red,Green,Blue
Tint.Intensity=0.0                                 ; floating point value
Tint.VisibleToHouses=all                           ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
Tint.Cumulative=true                               ; boolean
FirepowerMultiplier=1.0                            ; floating point value
ArmorMultiplier=1.0                                ; floating point value
ArmorMultiplier.AllowWarheads=                     ; List of WarheadTypes
ArmorMultiplier.DisallowWarheads=                  ; List of WarheadTypes
ArmorMultiplier.Chance=1.0                         ; floating point value
ArmorMultiplier.Delay=0                            ; integer
ArmorMultiplier.AffectsHouse=all                   ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
ArmorMultiplier.HitAnim=                           ; List of AnimationTypes
SpeedMultiplier=1.0                                ; floating point value
ROFMultiplier=1.0                                  ; floating point value
ROFMultiplier.ApplyOnCurrentTimer=true             ; boolean
Cloakable=false                                    ; boolean
ForceDecloak=false                                 ; boolean
WeaponRange.Multiplier=1.0                         ; floating point value
WeaponRange.ExtraRange=0.0                         ; floating point value
WeaponRange.AllowWeapons=                          ; List of WeaponTypes
WeaponRange.DisallowWeapons=                       ; List of WeaponTypes
Crit.Multiplier=1.0                                ; floating point value
Crit.ExtraChance=0.0                               ; floating point value
Crit.AllowWarheads=                                ; List of WarheadTypes
Crit.DisallowWarheads=                             ; List of WarheadTypes
RevengeWeapon=                                     ; WeaponType
RevengeWeapon.AffectsHouse=all                     ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
RevengeWeapon.UseInvokerAsOwner=false              ; boolean
ReflectDamage=false                                ; boolean
ReflectDamage.Warhead=                             ; WarheadType
ReflectDamage.Warhead.Detonate=false               ; WarheadType
ReflectDamage.Multiplier=1.0                       ; floating point value, percents or absolute
ReflectDamage.AffectsHouse=all                     ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
ReflectDamage.Chance=1.0                           ; floating point value
ReflectDamage.Delay=0                              ; integer
ReflectDamage.Override=                            ; integer
ReflectDamage.UseInvokerAsOwner=false              ; boolean
DisableWeapons=false                               ; boolean
Unkillable=false                                   ; boolean
LaserTrail.Type=                                   ; LaserTrailType
Groups=                                            ; comma-separated list of strings (group IDs)

[SOMETECHNO]                                       ; TechnoType
AttachEffect.AttachTypes=                          ; List of AttachEffectTypes
AttachEffect.DurationOverrides=                    ; integer - duration overrides (comma-separated) for AttachTypes in order from first to last.
AttachEffect.Delays=                               ; integer - delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.InitialDelays=                        ; integer - initial delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.RecreationDelays=                     ; integer - recreation delays (comma-separated) for AttachTypes in order from first to last.
OpenTopped.UseTransportRangeModifiers=             ; boolean, default to [General] -> OpenTopped.UseTransportRangeModifiers
OpenTopped.CheckTransportDisableWeapons=           ; boolean, default to [General] -> OpenTopped.CheckTransportDisableWeapons

[SOMECOUNTRY]                                      ; Country
AttachEffect.AttachTypes=                          ; List of AttachEffectTypes
AttachEffect.DurationOverrides=                    ; integer - duration overrides (comma-separated) for AttachTypes in order from first to last.
AttachEffect.Delays=                               ; integer - delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.InitialDelays=                        ; integer - initial delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.RecreationDelays=                     ; integer - recreation delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.AttachOnOwnerChange=                  ; boolean, default to [General] -> AttachEffect.AttachOnOwnerChange

[SOMEWEAPON]                                       ; WeaponType
AttachEffect.AttachTypes=                          ; List of AttachEffectTypes
AttachEffect.CumulativeRefreshAll=false            ; boolean
AttachEffect.CumulativeRefreshAll.OnAttach=false   ; boolean
AttachEffect.CumulativeRefreshSameSourceOnly=true  ; boolean
AttachEffect.RemoveTypes=                          ; List of AttachEffectTypes
AttachEffect.RemoveGroups=                         ; comma-separated list of strings (group IDs)
AttachEffect.CumulativeRemoveMinCounts=            ; integer - minimum required instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.CumulativeRemoveMaxCounts=            ; integer - maximum removed instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.DurationOverrides=                    ; integer - duration overrides (comma-separated) for AttachTypes in order from first to last.
AttachEffect.ReplaceLongerDuration=                ; boolean, default to [General] -> AttachEffect.ReplaceLongerDuration
AttachEffect.InitialDelays=                        ; integer - initial delays (comma-separated) for AttachTypes in order from first to last.
AttachEffect.RequiredTypes=                        ; List of AttachEffectTypes
AttachEffect.DisallowedTypes=                      ; List of AttachEffectTypes
AttachEffect.RequiredGroups=                       ; comma-separated list of strings (group IDs)
AttachEffect.DisallowedGroups=                     ; comma-separated list of strings (group IDs)
AttachEffect.RequiredMinCounts=                    ; integer - minimum required instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.RequiredMaxCounts=                    ; integer - maximum required instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.Required.Any=false                    ; boolean
AttachEffect.Required.Houses=all                   ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
AttachEffect.DisallowedMinCounts=                  ; integer - minimum disallowed instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.DisallowedMaxCounts=                  ; integer - maximum disallowed instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.Disallowed.Any=true                   ; boolean
AttachEffect.Disallowed.Houses=all                 ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
AttachEffect.IgnoreFromSameSource=false            ; boolean
AttachEffect.SameSourceOnly=false                  ; boolean
AttachEffect.CheckOnFirer=false                    ; boolean

[SOMEWARHEAD]                                      ; WarheadType
AttachEffect.AttachTypes=                          ; List of AttachEffectTypes
AttachEffect.CumulativeSourceMaxCount=-1           ; integer
AttachEffect.CumulativeRefreshAll=false            ; boolean
AttachEffect.CumulativeRefreshAll.OnAttach=false   ; boolean
AttachEffect.CumulativeRefreshSameSourceOnly=true  ; boolean
AttachEffect.RemoveTypes=                          ; List of AttachEffectTypes
AttachEffect.RemoveGroups=                         ; comma-separated list of strings (group IDs)
AttachEffect.CumulativeRemoveMinCounts=            ; integer - minimum required instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.CumulativeRemoveMaxCounts=            ; integer - maximum removed instance count (comma-separated) for cumulative types in order from first to last.
AttachEffect.DurationOverrides=                    ; integer - duration overrides (comma-separated) for AttachTypes in order from first to last.
AttachEffect.ReplaceLongerDuration=                ; boolean, default to [General] -> AttachEffect.ReplaceLongerDuration
AttachEffect.InitialDelays=                        ; integer - initial delays (comma-separated) for AttachTypes in order from first to last.
SuppressReflectDamage=false                        ; boolean
SuppressReflectDamage.Types=                       ; List of AttachEffectTypes
SuppressReflectDamage.Groups=                      ; comma-separated list of strings (group IDs)
```

### Custom Radiation Types

![image](_static/images/radtype-01.png)
*Mixing different radiation types*

- Any weapon can now have a custom radiation type. More details on radiation [here](https://www.modenc.renegadeprojects.com/Radiation).
- There are several new properties available to all radiation types.
  - `RadApplicationDelay.Building` can be set to value higher than 0 to allow radiation to damage buildings. How many times a single radiation site can deal this damage to same building (every cell of the foundation is hit by all radiation sites on a cell) can be customized with `RadBuildingDamageMaxCount`, negative values mean no limit.
  - `RadSiteWarhead.Detonate` can be set to make `RadSiteWarhead` detonate on affected objects rather than only be used to dealt direct damage. This enables most Warhead effects, display of animations etc. If `RadSiteWarhead.Detonate.Full` is set to false instead, instead of full Warhead detonation it only applies area damage and Phobos Warhead effects.
  - `RadHasOwner`, if set to true, makes damage dealt by the radiation count as having been dealt by the house that fired the projectile that created the radiation field. This means that Warhead controls such as `AffectsAllies` will be respected and any units killed will count towards that player's destroyed units count.
  - `RadHasInvoker`, if set to true, makes the damage dealt by the radiation count as having been dealt by the TechnoType (the 'invoker') that fired the projectile that created the radiation field. In addition to the effects of `RadHasOwner`, this will also grant experience from units killed by the radiation to the invoker. Note that if the invoker dies at any point during the radiation's lifetime it continues to behave as if not having an invoker.
- By default `UseGlobalRadApplicationDelay` is set to true. This makes game always use `RadApplicationDelay` and `RadApplicationDelay.Building` from `[Radiation]` rather than specific radiation types. This is a performance-optimizing measure that should be disabled if a radiation type declares different application delay.

In `rulesmd.ini`:
```ini
[RadiationTypes]
0=SOMERADTYPE

[Radiation]
UseGlobalRadApplicationDelay=true  ; boolean

[SOMEWEAPON]                       ; WeaponType
RadType=Radiation                  ; RadType to use instead of default of [Radiation]

[SOMERADTYPE]                      ; RadType
RadDurationMultiple=1              ; integer
RadApplicationDelay=16             ; integer
RadApplicationDelay.Building=0     ; integer
RadBuildingDamageMaxCount=-1       ; integer
RadLevelMax=500                    ; integer
RadLevelDelay=90                   ; integer
RadLightDelay=90                   ; integer
RadLevelFactor=0.2                 ; floating point value
RadLightFactor=0.1                 ; floating point value
RadTintFactor=1.0                  ; floating point value
RadColor=0,255,0                   ; integer - Red,Green,Blue
RadSiteWarhead=RadSite             ; WarheadType
RadSiteWarhead.Detonate=false      ; boolean
RadSiteWarhead.Detonate.Full=true  ; boolean
RadHasOwner=false                  ; boolean
RadHasInvoker=false                ; boolean
```

```{warning}
Due to performance concerns, unless any radiation type has `RadApplicationDelay.Building` set to above 0, all functionality related to it is completely disabled in game. This decision is made at earliest available opportunity (at end of initial scenario start or after loading saved game) and will **not** update with further scenario changes or save game loadings during same game session.

Similarly, unless you really have a need, `UseGlobalRadApplicationDelay` should remain `true`, because not doing so will be very resource-intensive.
```

### Laser Trails

![Laser Trails](_static/images/lasertrails.gif)
*Laser trails used in [Rise of the East](https://www.moddb.com/mods/riseoftheeast)*

- Technos, Projectiles, and VoxelAnims can now have colorful trails of different transparency, thickness and color, which are drawn via laser drawing code.
- Technos, Projectiles, and VoxelAnims can have multiple laser trails. For technos each trail can have custom laser trail type and FLH offset relative to turret and body.
- LaserTrail can also be drawn as EBolt or RadBeam.

In `artmd.ini`:
```ini
[LaserTrailTypes]
0=SOMETRAIL

[SOMETRAIL]                      ; LaserTrailType
DrawType=laser                   ; laser trail type (laser | ebolt | radbeam)
FadeDuration=                    ; integer, default to 64 for laser, 17 for ebolt, 15 for radbeam
SegmentLength=128                ; integer, minimal length of each trail segment
IgnoreVertical=false             ; boolean, whether the trail won't be drawn on vertical movement
CloakVisible=false               ; boolean, whether the laser is visible when the attached unit is cloaked
CloakVisible.DetectedOnly=false  ; boolean, whether CloakVisible=true laser is visible only to those who can detect the attached unit
; laser
Color=255,0,0                    ; integer - Red,Green,Blue
IsHouseColor=false               ; boolean
Thickness=4                      ; integer
IsIntense=false                  ; boolean, whether the laser is "supported" (AKA prism forwarding)
; ebolt
IsAlternateColor=false           ; boolean
Bolt.Color1=                     ; integer - Red,Green,Blue
Bolt.Disable1=false              ; boolean
Bolt.Color2=                     ; integer - Red,Green,Blue
Bolt.Disable2=false              ; boolean
Bolt.Color3=                     ; integer - Red,Green,Blue
Bolt.Disable3=false              ; boolean
Bolt.Arcs=8                      ; integer
Bolt.ZAdjust=0                   ; integer
; radbeam
Beam.Color=                      ; integer - Red,Green,Blue
Beam.Amplitude=40.0              ; floating point value

[SOMEPROJECTILE]                 ; Projectile Image
LaserTrail.Types=SOMETRAIL       ; List of LaserTrailTypes

[SOMETECHNO]                     ; TechnoType Image
LaserTrailN.Type=SOMETRAIL       ; LaserTrailType
LaserTrailN.FLH=0,0,0            ; integer - Forward,Lateral,Height
LaserTrailN.IsOnTurret=false     ; boolean, whether the trail origin is turret
; where N = 0, 1, 2, ...
```

In `rulesmd.ini`:
```ini
[SOMEVOXELANIM]                  ; VoxelAnim
LaserTrail.Types=SOMETRAIL       ; List of LaserTrailTypes
```

```{warning}
Laser trails are very resource intensive! Due to the game not utilizing GPU having a lot of trails can quickly drop the FPS on even good machines. To reduce that effect:
 - don't put too many laser trails on units and projectiles;
 - make sure you set as high `SegmentLength` value as possible without trails being too jagged;
 - try to keep the length of the trail minimal (can be achieved with smaller `FadeDuration` durations).
```

### Shields

![image](_static/images/technoshield-01.gif)
*Buildings, Infantry and Vehicles with Shield in [Fantasy ADVENTURE](https://www.moddb.com/mods/fantasy-adventure)*

In `rulesmd.ini`:
```ini
[CombatDamage]
ShieldApplyArmorMult=false                  ; boolean

[AudioVisual]
Shield.ConditionYellow=                     ; floating point value, percents or absolute
Shield.ConditionRed=                        ; floating point value, percents or absolute
Pips.Shield=-1,-1,-1                        ; integer, frames of pips.shp (zero-based) for Green, Yellow, Red
Pips.Shield.Building=-1,-1,-1               ; integer, frames of pips.shp (zero-based) for Green, Yellow, Red
Pips.Shield.Background=PIPBRD.SHP           ; filename - including the .shp/.pcx extension
Pips.Shield.Building.Empty=0                ; integer, frame of pips.shp (zero-based) for empty building pip

[ShieldTypes]
0=SOMESHIELDTYPE

[SOMESHIELDTYPE]                            ; ShieldType
Strength=0                                  ; integer
InitialStrength=0                           ; integer
ConditionYellow=                            ; floating point value, percents or absolute
ConditionRed=                               ; floating point value, percents or absolute
Armor=none                                  ; ArmorType
InheritArmorFromTechno=false                ; boolean
InheritArmor.Allowed=                       ; List of TechnoTypes
InheritArmor.Disallowed=                    ; List of TechnoTypes
ApplyArmorMult=                             ; boolean, default to [CombatDamage] -> ShieldApplyArmorMult
Powered=false                               ; boolean
AbsorbOverDamage=false                      ; boolean
SelfHealing=0.0                             ; floating point value, percents or absolute
SelfHealing.Rate=0.0                        ; floating point value, ingame minutes
SelfHealing.RestartInCombat=true            ; boolean
SelfHealing.RestartInCombatDelay=0          ; integer, game frames
SelfHealing.EnabledBy=                      ; List of BuildingTypes
Respawn=0.0                                 ; floating point value, percents or absolute
Respawn.Rate=0.0                            ; floating point value, ingame minutes
Respawn.RestartInCombat=true                ; boolean
Respawn.RestartInCombatDelay=0              ; integer, game frames
Respawn.Anim=                               ; List of AnimationTypes
Respawn.Weapon=                             ; WeaponType
BracketDelta=0                              ; integer - pixels
Pips=-1,-1,-1                               ; integer, frames of pips.shp (zero-based) for Green, Yellow, Red
Pips.Building=-1,-1,-1                      ; integer, frames of pips.shp (zero-based) for Green, Yellow, Red
Pips.Background=                            ; filename - including the .shp/.pcx extension
Pips.Building.Empty=                        ; integer, frame of pips.shp (zero-based) for empty building pip
Pips.HideIfNoStrength=false                 ; boolean
IdleAnim=                                   ; AnimationType
IdleAnim.ConditionYellow=                   ; AnimationType
IdleAnim.ConditionRed=                      ; AnimationType
IdleAnimDamaged=                            ; AnimationType
IdleAnimDamaged.ConditionYellow=            ; AnimationType
IdleAnimDamaged.ConditionRed=               ; AnimationType
IdleAnim.OfflineAction=Hides                ; AttachedAnimFlag (None, Hides, Temporal, Paused or PausedTemporal)
IdleAnim.TemporalAction=Hides               ; AttachedAnimFlag (None, Hides, Temporal, Paused or PausedTemporal)
BreakAnim=                                  ; List of AnimationTypes
HitAnim=                                    ; List of AnimationTypes
HitFlash=false                              ; boolean
HitFlash.FixedSize=                         ; integer
HitFlash.Red=true                           ; boolean
HitFlash.Green=true                         ; boolean
HitFlash.Blue=true                          ; boolean
HitFlash.Black=false                        ; boolean
BreakWeapon=                                ; WeaponType
AbsorbPercent=1.0                           ; floating point value
PassPercent=0.0                             ; floating point value
ReceivedDamage.Minimum=-2147483648          ; integer
ReceivedDamage.Maximum=2147483647           ; integer
AllowTransfer=                              ; boolean
AllowTransfer.Convert=                      ; boolean
ImmuneToBerserk=no                          ; boolean
ImmuneToCrit=no                             ; boolean
Tint.Color=0,0,0                            ; integer - Red,Green,Blue
Tint.Intensity=0.0                          ; floating point value
Tint.VisibleToHouses=all                    ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)

[SOMETECHNO]                                ; TechnoType
ShieldType=SOMESHIELDTYPE                   ; ShieldType; none by default

[SOMEWARHEAD]                               ; WarheadType
Shield.Penetrate=false                      ; boolean
Shield.Break=false                          ; boolean
Shield.BreakAnim=                           ; List of AnimationTypes
Shield.HitAnim=                             ; List of AnimationTypes
Shield.SkipHitAnim=false                    ; boolean
Shield.HitFlash=true                        ; boolean
Shield.BreakWeapon=                         ; WeaponType
Shield.AbsorbPercent=                       ; floating point value
Shield.PassPercent=                         ; floating point value
Shield.ReceivedDamage.Minimum=              ; integer
Shield.ReceivedDamage.Maximum=              ; integer
Shield.ReceivedDamage.MinMultiplier=1.0     ; floating point value
Shield.ReceivedDamage.MaxMultiplier=1.0     ; floating point value
Shield.Respawn.Duration=0                   ; integer, game frames
Shield.Respawn.Amount=0.0                   ; floating point value, percents or absolute
Shield.Respawn.Rate=-1.0                    ; floating point value, ingame minutes
Shield.Respawn.RestartInCombat=             ; boolean
Shield.Respawn.RestartInCombatDelay=-1      ; integer, game frames
Shield.Respawn.RestartTimer=false           ; boolean
Shield.Respawn.Anim=                        ; List of AnimationTypes
Shield.Respawn.Weapon=                      ; WeaponType
Shield.SelfHealing.Duration=0               ; integer, game frames
Shield.SelfHealing.Amount=0.0               ; floating point value, percents or absolute
Shield.SelfHealing.Rate=-1.0                ; floating point value, ingame minutes
Shield.SelfHealing.RestartInCombat=         ; boolean
Shield.SelfHealing.RestartInCombatDelay=-1  ; integer, game frames
Shield.SelfHealing.RestartTimer=false       ; boolean
Shield.AffectTypes=                         ; List of ShieldTypes
Shield.Penetrate.Types=                     ; List of ShieldTypes
Shield.Break.Types=                         ; List of ShieldTypes
Shield.Respawn.Types=                       ; List of ShieldTypes
Shield.SelfHealing.Types=                   ; List of ShieldTypes
Shield.AttachTypes=                         ; List of ShieldTypes
Shield.RemoveTypes=                         ; List of ShieldTypes
Shield.RemoveAll=false                      ; boolean
Shield.ReplaceOnly=false                    ; boolean
Shield.ReplaceNonRespawning=false           ; boolean
Shield.MinimumReplaceDelay=0                ; integer, game frames
Shield.InheritStateOnReplace=false          ; boolean
```

- Now you can have a shield for any TechnoType. It serves as a second health pool with independent `Armor` and `Strength` values.
  - Shield will not take damage if the TechnoType is under effects of `Temporal` warhead, is Iron Curtained / Force Shielded, has `Immune=true` or if it has `TypeImmune=true` and the damage source is another instance of same TechnoType belonging to same house.
  - Negative damage will recover shield, unless shield has been broken. If shield isn't full, all negative damage will be absorbed by shield.
    - Negative damage weapons will consider targets with active, but not at full health shields in need of healing / repairing unless the Warhead has `Shield.Penetrate=true`, in which case only object health is considered.
  - When a TechnoType has an unbroken shield, `[ShieldType] -> Armor` will replace `[TechnoType] -> Armor` for targeting and damage calculation purposes.
    - `InheritArmorFromTechno` can be set to true to override this so that `[TechnoType] -> Armor` is used even if shield is active and `[ShieldType] -> Armor` is ignored.
    - `InheritArmor.Allowed` lists TechnoTypes whose armor can be overridden. If empty, any TechnoType not listed in `InheritArmor.Disallowed` is okay.
    - `InheritArmor.Disallowed` lists TechnoTypes whose armor can't be overridden. If empty, any TechnoTypes are okay as long as `InheritArmor.Allowed` is empty or they are listed on it.
    - `ApplyArmorMult` can be set to true to allow the shield to benefit from the armor multiplier.
  - `InitialStrength` can be used to set a different initial strength value from maximum.
  - `ConditionYellow` and `ConditionRed` can be used to set the thresholds for shield damage states, defaulting to `[AudioVisual] -> Shield.ConditionYellow & Shield.ConditionRed` respectively which in turn default to just `ConditionYellow & ConditionRed`.
- When executing `DeploysInto` or `UndeploysInto`, if both of the TechnoTypes have shields, the transformed unit/building would keep relative shield health (in percents), same as with `Strength`. If one of the TechnoTypes doesn't have shields, it's shield's state on conversion will be preserved until converted back.
  - This also works with Ares' `Convert.*`.
- `Powered` controls whether or not the shield is active when a unit is running low on power or it is affected by EMP.
  - Attention, if TechnoType itself is not `Powered`, then the shield won't be offline when low power.
- `AbsorbOverDamage` controls whether or not the shield absorbs damage dealt beyond shield's current strength when the shield breaks.
- `SelfHealing` and `Respawn` respect the following settings: 0.0 disables the feature, 1%-100% recovers/respawns the shield strength in percentage, other number recovers/respawns the shield strength directly. Specially, `SelfHealing` with a negative number deducts the shield strength.
  - If you want shield recovers/respawns 1 HP per time, currently you need to set tag value to any number between 1 and 2, like `1.1`.
  - If `SelfHealing.RestartInCombat` is set, self-healing timer pauses and then resumes after `SelfHealing.RestartInCombatDelay` frames have passed when the shield gets damaged.
  - If `Respawn.RestartInCombat` is set, respawn timer pauses and then resumes after `Respawn.RestartInCombatDelay` frames have passed when the TechnoType has a shield that's under respawn process.
- `SelfHealing.Rate` and `Respawn.Rate` respect the following settings: 0.0 instantly recovers the shield, other values determine the frequency of shield recovers/respawns in ingame minutes.
- `Respawn.Anim`, if set, will be played when the shield respawns. If more than one animation is listed, a random one is selected.
- `Respawn.Weapon`, if set, will be fired at the TechnoType once the shield respawns.
- `SelfHealing.EnabledBy` can be used to control the self-heal and respawn of the shield. If the owner has no structures from this list then the shield won't self-heal or respawn.
- `IdleAnim`, if set, will be played while the shield is intact. This animation is automatically set to loop indefinitely.
  - `IdleAnim.ConditionYellow` and `IdleAnim.ConditionRed` can be used to set different animations for when shield health is at or below the percentage defined in `[AudioVisual] -> ConditionYellow/ConditionRed`, respectively. If `IdleAnim.ConditionRed` is not set it falls back to `IdleAnim.ConditionYellow`, which in turn falls back to `IdleAnim`.
  - `IdleAnimDamaged`, `IdleAnimDamaged.ConditionYellow` and `IdleAnimDamaged.ConditionRed` are used in an identical manner, but only when health of the object the shield is attached to is at or below `[AudioVisual] -> ConditionYellow`. Follows similar fallback sequence to regular `IdleAnim` variants and if none are set, falls back to the regular `IdleAnim` or variants thereof.
  - `Bouncer=true` and `IsMeteor=true` animations can exhibit irregular behaviour when used as `IdleAnim` and should be avoided.
- `IdleAnim.OfflineAction` indicates what happens to the animation when the shield is in a low power state.
- `IdleAnim.TemporalAction` indicates what happens to the animation when the shield is attacked by temporal weapons.
- `BreakAnim`, if set, will be played when the shield has been broken. If more than one animation is listed, a random one is selected.
- `HitAnim`, if set, will be played when the shield is attacked, similar to `WeaponNullifyAnim` for Iron Curtain. If more than one animation is listed, a random one is selected.
- `HitFlash`, if set to true, makes it so that a light flash is generated when the shield is attacked by a Warhead unless it has `Shield.HitFlash=false`. Size of the flash is determined by damage dealt, unless `HitFlash.FixedSize` is set to a number, in which case that value is used instead (range of values that produces visible effect are increments of 4 from 81 to 252, anything higher or below does not have effect). Color can be customized via `HitFlash.Red/Green/Blue`. If `HitFlash.Black` is set to true, the generated flash will be black regardless of other color settings.
- `BreakWeapon`, if set, will be fired at the TechnoType once the shield breaks.
- `AbsorbPercent` controls the percentage of damage that will be absorbed by the shield. Defaults to 1.0, meaning full damage absorption.
- `PassPercent` controls the percentage of damage that will *not* be absorbed by the shield, and will be dealt to the unit directly even if the shield is active. Defaults to 0.0 - no penetration.
- `ReceivedDamage.Minimum` & `ReceivedDamage.Maximum` control the minimum and maximum amount of damage that can be dealt to shield in a single hit. This is applied after armor type and `AbsorbPercent` adjustments. If `AbsorbOverDamage=false`, the residual damage dealt to the TechnoType is still based on the original damage before the clamping to the range.
- `AllowTransfer` controls whether or not the shield can be transferred if the TechnoType changes (such as `(Un)DeploysInto` or Ares type conversion). If not set, defaults to true if shield was attached via `Shield.AttachTypes`, otherwise false.
  - `AllowTransfer.Convert` can be used to set this separately for type conversion, defaults to value of `AllowTransfer`.
- `ImmuneToBerserk` gives the immunity against `Psychedelic=yes` warhead. Otherwise the berserk effect penetrates shields by default. Note that this shouldn't prevent the unit from targeting at the shielded object. `Versus.shieldArmor=0%` is still required in this case.
- A tint effect similar to that used by Iron Curtain / Force Shield or `Psychedelic=true` Warheads can be applied to TechnoTypes with shields by setting `Tint.Color` and/or `Tint Intensity`.
  - `Tint.Intensity` is additive lighting increase/decrease - 1.0 is the default object lighting.
  - `Tint.VisibleToHouses` can be used to customize which houses can see the tint effect.
- A TechnoType with a shield will show its shield Strength. An empty shield strength bar will be left after destroyed if it is respawnable. Several customizations are available for the shield strength pips.
  - By default, buildings use the 6th frame of `pips.shp` to display the shield strength while others use the 17th frame.
  - `Pips.Shield` can be used to specify which pip frame should be used as shield strength. If only 1 digit is set, then it will always display that frame, or if 3 digits are set, it will use those if shield's current strength is at or below `ConditionYellow` and `ConditionRed`, respectively. `Pips.Shield.Building` is used for BuildingTypes. -1 as value will use the default frame, whether it is fallback to first value or the aforementioned hardcoded defaults.
  - `Pips.Shield.Background` can be used to set the background or 'frame' for non-building pips, which defaults to `pipbrd.shp`. 4th frame is used to display an infantry's shield strength and the 3th frame for other units, or 2nd and 1st respectively if not enough frames are available.
  - `Pips.Shield.Building.Empty` can be used to set the frame of `pips.shp` displayed for empty building strength pips, defaults to 1st frame of `pips.shp`.
  - `Pips.HideIfNoStrength` can be used to hide the shield's pip frame if the `Strength` is 0.
  - The above customizations are also available on per ShieldType basis, e.g `[ShieldType] -> Pips` instead of `[AudioVisual] -> Pips.Shield` and so on. ShieldType settings take precedence over the global ones, but will fall back to them if not set.
  - `BracketDelta` can be used as additional vertical offset (negative shifts it up) for shield strength bar. Much like `PixelSelectionBracketDelta`, it is not applied on buildings.
- Warheads have new options that interact with shields. Note that all of these that do not by their very nature require ability to target the shield (such as modifiers like `Shield.Break` or removing / attaching) still require Warhead `Verses` to affect the target unless `EffectsRequireVerses` is set to false on the Warhead.
  - `Shield.Penetrate` allows the warhead ignore the shield and always deal full damage to the TechnoType itself. It also allows targeting the TechnoType as if shield doesn't exist.
  - `Shield.Break` allows the warhead to always break shields of TechnoTypes. This is done before damage is dealt.
  - `Shield.BreakAnim` will be displayed instead of ShieldType `BreakAnim` if the shield is broken by the Warhead, either through damage or `Shield.Break`. If more than one animation is listed, a random one is selected.
  - `Shield.HitAnim` will be displayed instead of ShieldType `HitAnim` if set when Warhead hits the shield. If more than one animation is listed, a random one is selected.
  - If `Shield.SkipHitAnim` is set to true, no hit anim is shown when the Warhead damages the shield whatsoever.
  - `Shield.BreakWeapon` will be fired instead of ShieldType `BreakWeapon` if the shield is broken by the Warhead, either through damage or `Shield.Break`.
  - `Shield.AbsorbPercent` overrides the `AbsorbPercent` value set in the ShieldType that is being damaged.
  - `Shield.PassPercent` overrides the `PassPercent` value set in the ShieldType that is being damaged.
  - `Shield.ReceivedDamage.Minimum` & `Shield.ReceivedDamage.Maximum` override the values set in in the ShieldType that is being damaged.
    - `Shield.ReceivedDamage.MinMultiplier` and `Shield.ReceivedDamage.MinMultiplier` are multipliers to the effective `Shield.ReceivedDamage.Minimum` and `Shield.ReceivedDamage.Maximum` respectively that are applied when the Warhead deals damage to a shield.
  - `Shield.Respawn.Rate`, `Shield.Respawn.Amount`, `Shield.Respawn.Anim` and `Shield.Respawn.Weapon` override ShieldType `Respawn.Rate`, `Respawn.Amount`, `Respawn.Anim` and `Respawn.Weapon` for duration of `Shield.Respawn.Duration` amount of frames. Negative rate & zero or lower amount & empty values default to ShieldType values.
    - If `Shield.Respawn.RestartTimer` is set, currently running shield respawn timer is reset, otherwise the timer's duration is adjusted in proportion to the new `Shield.Respawn.Rate` (e.g timer will be same percentage through before and after) without restarting the timer. If the effect expires while respawn timer is running, remaining time is adjusted to proportionally match ShieldType `Respawn.Rate`.
    - Re-applying the effect resets the duration to `Shield.Respawn.Duration`. If another warhead with `Shield.Respawn.Duration` is applied on top of an existed one, all Respawn properties will be reset to this new warhead's values, or to the ShieldType's default values if it's negative rate & zero or lower amount & empty values.
    - Additionally `Shield.Respawn.RestartInCombat` & `Shield.Respawn.RestartInCombatDelay` can be used to override ShieldType settings.
  - `Shield.SelfHealing.Rate` & `Shield.SelfHealing.Amount` override ShieldType `SelfHealing.Rate` and `SelfHealing.Amount` for duration of `Shield.SelfHealing.Duration` amount of frames. Negative rate & zero or lower amount default to ShieldType values.
    - If `Shield.SelfHealing.RestartTimer` is set, currently running self-healing timer is restarted, otherwise timer's duration is adjusted in proportion to the new `Shield.SelfHealing.Rate` (e.g timer will be same percentage through before and after) without restarting the timer. If the effect expires while self-healing timer is running, remaining time is adjusted to proportionally match ShieldType `SelfHealing.Rate`.
    - Re-applying the effect resets the duration to `Shield.SelfHealing.Duration`. If another warhead with `Shield.SelfHealing.Duration` is applied on top of an existed one, all SelfHealing properties will be reset to this new warhead's values, or to the ShieldType's default values if it's negative rate & zero or lower amount.
    - Additionally `Shield.SelfHealing.RestartInCombat` & `Shield.SelfHealing.RestartInCombatDelay` can be used to override ShieldType settings.
  - `Shield.AffectTypes` allows listing which ShieldTypes can be affected by any of the effects listed above. If none are listed, all ShieldTypes are affected.
    - `Shield.AffectTypes` can be overriden for specific shield interactions by using keys `Shield.Penetrate.Types`, `Shield.Break.Types`, `Shield.Respawn.Types` and `Shield.SelfHealing.Types` respectively.
  - `Shield.AttachTypes` & `Shield.RemoveTypes` allows listing ShieldTypes that are attached or removed, respectively from any targets affected by the warhead (positive `Verses` values). Normally only first listed ShieldType in `Shield.AttachTypes` is applied.
    - If `Shield.ReplaceOnly` is set, shields from `Shield.AttachTypes` are only applied to affected targets from which shields were simultaneously removed, matching the order listed in `Shield.RemoveTypes`. If `Shield.AttachTypes` contains less items than `Shield.RemoveTypes`, last item from the former is used for any remaining removed shields.
    - If `Shield.ReplaceNonRespawning` is set, shield from `Shield.AttachTypes` replaces existing shields that have been broken and cannot respawn on their own.
    - If `Shield.RemoveAll` is set, all shield types are removed from the affected targets, even those that are not listed in `Shield.RemoveTypes`. If `Shield.ReplaceOnly` is set, first type listed in `Shield.AttachTypes` is used to replace any removed types not listed in `Shield.RemoveTypes`. Notice that the techno's own `ShieldType` will be permanantly removed by this.
    - `Shield.MinimumReplaceDelay` can be used to control how long after the shield has been broken (in game frames) can it be replaced. If not enough frames have passed, it won't be replaced.
    - If `Shield.InheritStateOnReplace` is set, shields replaced via `Shield.ReplaceOnly` inherit the current strength (relative to ShieldType `Strength`) of the previous shield and whether or not the shield was currently broken. Self-healing and respawn timers are always reset.

```{note}
When using `Convert` or `(Un)DeploysInto` to change TechnoType, shield interaction will be like the following:
- If the previous TechnoType doesn't have a shield, while the new TechnoType has `ShieldType` defined, the new TechnoType's shield will be applied immediately.
- If the previous TechnoType has a shield with `AllowTransfer=true`, it will be transferred to the new TechnoType whether it's broken or not, and whether the new TechnoType has `ShieldType` defined or not. If `AllowTransfer` for old shield type is set to false, it will be removed immediately, and changed to the new TechnoType's `ShieldType` if defined.
- If the previous TechnoType has a shield that is broken and `AllowTransfer=false`, while the new TechnoType has `ShieldType` defined, the new shield will be created but still in broken status, which can be respawned if the new shield type has `Respawn` set or being affected by a warhead with Respawn modifiers.
  - If the old shield type also has Respawn, the new shield's Respawn timer will be adjusted to the same percentage through before and after. Otherwise the timer will be reset to the new shield's `Respawn.Rate`. If the Respawn timer is applied via warhead, then it will continue to tick without value change.
  - If the old shield type is during the delay of `Respawn.RestartInCombatDelay` when the change of TechnoType is happening, it will prevent the Respawn from happening until it's over.
  - The shield's `SelfHealing` properties also follow an identical transfer rule of `Respawn` when the change of TechnoType is happening.
- Whenever a shield is passed between TechnoTypes, its current strength will be adjusted to the same percentage through before and after, and most of the properties will be transferred. Notice that the timers for warhead modifiers and combat delay will not be reset to the same percentage; they keep their remaining time as‑is, for simplicity.
```

## Aircraft

### Custom cruise missiles

- From RockPatch to Ares, custom missiles have never had a way to enter cruise missile mode, so neither RP's `MissileRaiseRate` nor Ares' `Missile.RaiseRate` have ever been effective, and modders cannot create another type of cruise missile beyond the type set in `[General] -> CMislType=`. Now, you can customize whether a custom missile is a cruise missile.
  - The take-off animation of a cruise missile is actually the continuously created trail smoke during the ascent phase, rather than the animation created only once at launch like a conventional missile. Now, the creation interval of this animation can be customized via `Missile.TakeOffSeparation`.

In `rulesmd.ini`:
```ini
[SOMEAIRCRAFT]                ; AircraftType, with Locomotor=Rocket
Missile.Cruise=false          ; boolean
Missile.TakeOffSeparation=24  ; integer
```

```{note}
Like Ares' `Missile.TrailerSeparation`, `Missile.TakeOffSeparation` also works without requiring `Missile.Custom=true`, which means it can be directly applied to the unit specified by `[General] -> CMislType=` without completely rewriting it as a custom missile.
```

```{seealso}
- [MissileSpawn Control on ModEnc](https://modenc.renegadeprojects.com/MissileSpawn_Control)
- [Custom Missiles - Ares documentation](http://ares-developers.github.io/Ares-docs/new/custommissiles.html)
```

### Damaged aircraft image changes

- When an aircraft is damaged (health points percentage is lower than `[AudioVisual] -> ConditionYellow` percentage), it now may use different image set by `Image.ConditionYellow` AircraftType.
- Similar, `Image.ConditionRed` is used as image if aircraft health points percentage is lower than `[AudioVisual] -> ConditionRed` percentage.

In `rulesmd.ini`:
```ini
[SOMEAIRCRAFT]                ; AircraftType
Image.ConditionYellow=        ; AircraftType entry
Image.ConditionRed=           ; AircraftType entry
```

```{warning}
Note that the AircraftTypes had to be defined under [AircraftTypes].
```

## Animations

### Anim-to-Unit

![image](_static/images/animToUnit.gif)

- Animations can now create (or "convert" to) any unit (vehicles, aircraft and infantry) when they end via `CreateUnit`. This offers more settings than `MakeInfantry` does for infantry.
  - `CreateUnit.Owner` determines which house will own the created unit. This only works as expected if the animation has owner set. If there is no owner or the owner house has been defeated, the created unit will be owned by first house from Civilian side unless `CreateUnit.RequireOwner` is set to true in which case no unit will be created.
    - Vehicle [destroy animations](Fixed-or-Improved-Logics.md#destroy-animations), animations from Warhead `AnimList/SplashList` and map trigger action `41 Play Anim At` will have the owner set correctly.
    - `CreateUnit.RemapAnim`, if set to true, will cause the animation to be drawn in unit palette and remappable to owner's team color.
  - `CreateUnit.Mission` determines the initial mission of the created unit. This can be overridden for AI players by setting `CreateUnit.AIMission`.
  - `CreateUnit.Facing` determines the initial facing of created unit.
    - `CreateUnit.RandomFacing`, if set to true, makes it so that a random facing is picked instead.
    - For VehicleTypes only, `CreateUnit.InheritFacings` and `CreateUnit.InheritTurretFacings` inherit facings for vehicle body and turret respectively from the destroyed vehicle if the animation is a vehicle destroy animation. `InheritTurretFacings` does not work with jumpjet vehicles due to technical constraints.
  - `CreateUnit.AlwaysSpawnOnGround`, if set to true, ensures the unit will be created on the cell at ground level even if animation is in air. If set to false, jumpjet units spawned on ground will take off automatically after being spawned regardless.
  - `CreateUnit.SpawnParachutedInAir`, if set to true, makes it so that the unit is created with a parachute if it is spawned in air. Has no effect if `CreateUnit.AlwaysSpawnOnGround` is set to true.
  - `CreateUnit.ConsiderPathfinding`, if set to true, will consider whether or not the cell where the animation is located is occupied by other objects or impassable to the unit being created and will attempt to find a nearby cell that is not. Otherwise the unit will be created at the animation's location despite these obstacles if possible.
  - `CreateUnit.SpawnAnim` can be used to play another animation at created unit's location after it has appeared. This animation has same owner and invoker as the parent animation. If more than one animation is listed, a random one is selected.
  - `CreateUnit.SpawnHeight` can be set to override the animation's height when determining where to spawn the created unit if set to positive value. Has no effect if `CreateUnit.AlwaysSpawnOnGround` is set to true.

In `artmd.ini`:
```ini
[SOMEANIM]                             ; AnimationType
CreateUnit=                            ; TechnoType
CreateUnit.Owner=Victim                ; Owner house kind, Invoker/Killer/Victim/Civilian/Special/Neutral/Random
CreateUnit.RequireOwner=false          ; boolean
CreateUnit.RemapAnim=false             ; boolean
CreateUnit.Mission=Guard               ; MissionType
CreateUnit.AIMission=                  ; MissionType
CreateUnit.Facing=0                    ; Direction type (integers from 0-255)
CreateUnit.RandomFacing=true           ; boolean
CreateUnit.InheritFacings=false        ; boolean
CreateUnit.InheritTurretFacings=false  ; boolean
CreateUnit.AlwaysSpawnOnGround=false   ; boolean
CreateUnit.SpawnParachutedInAir=false  ; boolean
CreateUnit.ConsiderPathfinding=false   ; boolean
CreateUnit.SpawnAnim=                  ; List of AnimationTypes
CreateUnit.SpawnHeight=-1              ; integer, height in leptons
```

```{note}
Due to technical constraints, infantry death animations including Ares' `InfDeathAnim` cannot have `CreateUnit.Owner` correctly applied to them. You can use Ares' `MakeInfantryOwner` as a workaround instead, which should function for this use-case even without `MakeInfantry` set.
```

### Attached particle system

- It is now possible to attach a particle system to an animation. Only particle systems with `BehavesLike=Smoke` are supported. This works similarly to the identically named key on `VoxelAnims`.
  - On animations with `Next`, the particle system will be deleted when the next animation starts playing and new one created in its stead if the `Next` animation defines a different particle system.

In `artmd.ini`:
```ini
[SOMEANIM]       ; AnimationType
AttachedSystem=  ; ParticleSystemType
```

### Customizable animation visibility settings

- It is now possible to customize which players can see an animation using `VisibleTo`.
  - `VisibleTo.ConsiderInvokerAsOwner`, if set, makes it so that animation's invoker house is considered as owner for purposes of `VisibleTo` instead of owning house of TechnoType it is attached to or animation's owning house. On most animations the they are the same, but it can be different for some.
  - Note that this is a purely visual feature, any logic attached to these animations like damage is still processed for all players.
- `RestrictVisibilityIfCloaked`, if set to true, makes so that attached animations or aircraft `Trailer` animations (due to technical constraints, spawned missile trailers are exempt from this) on cloaked objects are only visible to observers and players who can currently detect them.
- `DetachOnCloak` can be set to false to override vanilla game behaviour where attached animations are removed from cloaked objects.

In `artmd.ini`:
```ini
[SOMEANIM]                              ; AnimationType
VisibleTo=all                           ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
VisibleTo.ConsiderInvokerAsOwner=false  ; boolean
RestrictVisibilityIfCloaked=false       ; boolean
DetachOnCloak=true                      ; boolean
```

### Play sound as a detached sound event

- It is now possible for animation to play a sound that is not attached to an audio event handler by using `DetachedReport`. By default animation `Report` / `StartSound` is played by an audio event handler, which allows the sound to loop and play at correct location even if it changes after its initial creation. This can also cause issues with animations that chain different types through `Next`, as the audio event handler resets when the animation restarts.

In `artmd.ini`:
```ini
[SOMEANIM]       ; AnimationType
DetachedReport=  ; Sound entry
```

## Buildings

### AI base plan rebuilding

- `AI.BasePlan.Rebuild=false` prevents the AI from rebuilding base plan nodes that have already been placed, including matching preplaced buildings. It applies in campaigns, skirmish and multiplayer.
- Initial placement, repairs and new nodes added for power or economic needs remain unchanged. Buildings may therefore still be built again for those reasons.

In `rulesmd.ini`:
```ini
[AI]
AI.BasePlan.Rebuild=true  ; boolean

[SOMEBUILDING]            ; BuildingType
AI.BasePlan.Rebuild=      ; boolean, defaults to [AI] -> AI.BasePlan.Rebuild
```

### Allow Ares Academy add country-level filters

- Ares' Academy feature could previously only add `Academy.Types` and `Academy.Ignore` to buildings. Now, countries for which `Academy.AllowCountryFilter` is set to `true` will use the academy's `Academy.Country.Types.*` and `Academy.Country.Ignore.*` settings instead of `Academy.Types` and `Academy.Ignore`.

In `rulesmd.ini`:
```ini
[SOMECOUNTRY]                       ; Country
Academy.AllowCountryFilter=false    ; boolean

[SOMEBUILDING]                      ; BuildingType, belonging to a house with Academy.AllowCountryFilter=true
Academy.Country.Types.N=            ; List of TechnoType, empty for all types
Academy.Country.Ignore.N=           ; List of TechnoType
; Where N is 0,1,2...15.
```

### Build area customizations

- There are now additional customizations available for building placement next to other buildings.
  - `Adjacent.Allowed` lists BuildingTypes this BuildingType can be placed off (within distance defined by `Adjacent`). If empty, any BuildingType not listed in `Adjacent.Disallowed` is okay.
  - `Adjacent.Disallowed` lists BuildingTypes this BuildingType cannot be placed off from. If empty, any BuildingTypes are okay as long as `Adjacent.Allowed` is empty or they are listed on it.
    - `Adjacent.Disallowed.Prohibit` if set to true makes this behaviour strict and disallows placement even if there are eligible buildings around if the placement is within range of a disallowed one. `Adjacent.Disallowed.ProhibitDistance` can be used to override `Adjacent` for this check if set to value higher than 0.
  - If `NoBuildAreaOnBuildup` is set to true, no building can be built next to this building regardless of any other settings if it is currently displaying its buildup animation.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]                          ; BuildingType
Adjacent.Allowed=                       ; List of BuildingTypes
Adjacent.Disallowed=                    ; List of BuildingTypes
Adjacent.Disallowed.Prohibit=false      ; boolean
Adjacent.Disallowed.ProhibitDistance=0  ; integer, cell offset
NoBuildAreaOnBuildup=false              ; boolean
```

### Building placing and deploying logic enhancement

- In vanilla games, buildings are always cannot placing or deploying on the cells that other infantries or units on. Now this can be changed by setting `ExtendedBuildingPlacing` to true, when you try to place the building on these cells, it will check whether the occupiers can be scatter by yourself (include your own technos and allies technos) and whether there are enough spaces to scatter. If can, it will record which building you are placing and show a preview to you and your allies, then start a timer to record this placement and order the occupiers to leave this building area. When the area is cleared, the building will be truly place down and the production queue will be restored to original state. But when the timer expires or an unexpected situation has occurred which make the building impossible be constructed here anymore, it will stop the action and play "cannot deploy here", then you should re-place or re-deploy the building in a valid space.
- `AutoUpgrade` controls whether building upgrades can be automatically placed on the correct and earliest built building.

In `rulesmd.ini`:
```ini
[General]
ExtendedBuildingPlacing=false   ; boolean

[SOMEBUILDING]                  ; BuildingType
AutoUpgrade=false               ; boolean
```

### Destroyable pathfinding obstacles

- It is possible to make buildings be considered pathfinding obstacles that can be destroyed by setting `IsDestroyableBlockage` to true. What this does is make the building be considered impassable and impenetrable pathfinding obstacle to every unit that is not flying or have appropriate `MovementZone` (ones that allow destroyable obstacles to be overcome, e.g `(Infantry|Amphibious)Destroyer`) akin to wall overlays and TerrainTypes.
  - Keep in mind that if an unit has appropriate `MovementZone` but no means to actually destroy an obstacle (such as a weapon that can fire and deal damage at them), they will get stuck trying to go through them instead of pathing around.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]               ; BuildingType
IsDestroyableObstacle=false  ; boolean
```

### Engineer repair customization

- You can now set a maximum amount when engineer repair a building for either of them. 0 means the building will be repaired to full health.
  - Negative value means percentage. For example, `EngineerRepairAmount=-50` means you can only repair 50% of the building's health per Engineer.
  - If both the building and the engineer has `EngineerRepairAmount` set, the actual repair amount will be the minimum of them.
- `BuildingRepairedSound` can now be set individually for each building type.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]                     ; BuildingType
EngineerRepairAmount=0             ; integer
BuildingRepairedSound=             ; Sound entry, default to [AudioVisual] -> BuildingRepairedSound

[SOMEINFANTRY]                     ; InfantryType
EngineerRepairAmount=0             ; integer
```

### Extended building upgrades

![image](_static/images/powersup.owner-01.png)
*Upgrading own and allied Power Plants in [CnC: Final War](https://www.moddb.com/mods/cncfinalwar)*

- Building upgrades now can be placed on own buildings, on allied buildings and/or on enemy buildings. These three owners can be specified by `PowersUp.Owner`. When upgrade is placed on building, it automatically changes it's owner to match the building's owner.
- One upgrade can now be applied to multiple different types of buildings specified by `PowersUp.Buildings`.
  - Ares-introduced build limit for building upgrades works with this feature.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]       ; BuildingType, as an upgrade
PowersUp.Owner=Self  ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
PowersUp.Buildings=  ; List of BuildingTypes
```

```{note}
Due to technical limitations, with Ares, upgrades placed through `PowersUp.Buildings` instead of `PowersUpBuilding` (note that internally `PowersUpBuilding` is set to first entry of `PowersUp.Buildings` if former is not set but latter is) **DO NOT** satisfy prerequisites. Suggested workaround is to use the upgrades to provide Superweapons that spawn in buildings via [LimboDelivery](#limbodelivery) logic to function as prerequisites, which are destroyed by another SW that becomes available if parent building is gone and so on.
```

### Power plant enhancer

- It can modify the power supplied by buildings and units. Power drain remains unchanged.
  - When enhancing structures are sold or destroyed, the power amount returns to normal.
  - `PowerPlantEnhancer.AffectTypes` lists the affected InfantryTypes, VehicleTypes, AircraftTypes and BuildingTypes.
  - `PowerPlantEnhancer.MaxCount` determines the maximum amount of this type of building that can be used for power plant enhancement. Negative value means no limitation.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]                     ; BuildingType
PowerPlantEnhancer.AffectTypes=    ; List of TechnoTypes
PowerPlantEnhancer.Range=0         ; floating point value, distance in cells
PowerPlantEnhancer.Amount=0        ; integer
PowerPlantEnhancer.Factor=1.0      ; floating point value
PowerPlantEnhancer.MaxCount=-1     ; integer
```

### Roof production anim

- Now, you can use the `RoofProductionAnim*` series of flags to replace the `ProductionAnim*` series of flags when the produced infantry and vehicles are leaving the factory through the roof hatch.

```{hint}
Whether technos exit from the roof depends on [`ExitThroughRoof`](Fixed-or-Improved-Logics.md#customize-whether-the-unit-exits-from-the-roof). The criterion for it defaulting to true is the same as `RoofDeployingAnim` in vanilla: the techno has `JumpJet=yes` or `BalloonHover=yes`.
```

In `artmd.ini`:
```ini
[SOMEBUILDING]                     ; BuildingType, with Factory=InfantryType or Factory=UnitType
RoofProductionAnim=                ; AnimationType, falls back to ProductionAnim if unset
RoofProductionAnimDamaged=         ; AnimationType, falls back to RoofProductionAnim if unset
RoofProductionAnimGarrisoned=      ; AnimationType, falls back to RoofProductionAnim if unset
RoofProductionAnimX=               ; integer, defaults to ProductionAnimX
RoofProductionAnimY=               ; integer, defaults to ProductionAnimY
RoofProductionAnimYSort=           ; integer, defaults to ProductionAnimYSort
RoofProductionAnimZAdjust=         ; integer, defaults to ProductionAnimZAdjust
RoofProductionAnimPowered=         ; boolean, defaults to ProductionAnimPowered
RoofProductionAnimPoweredLight=    ; boolean, defaults to ProductionAnimPoweredLight
RoofProductionAnimPoweredEffect=   ; boolean, defaults to ProductionAnimPoweredEffect
RoofProductionAnimPoweredSpecial=  ; boolean, defaults to ProductionAnimPoweredSpecial
```

### Spy effects

- Additional espionage bonuses can be toggled with `SpyEffect.Custom`.
  - `SpyEffect.VictimSuperWeapon` instantly launches a Super Weapon for the owner of the infiltrated building at building's coordinates.
  - `SpyEffect.InfiltratorSuperWeapon` behaves the same as above, with the Super Weapon's owner being the owner of the spying unit.
  - `SpyEffect.RevealRadar.Immediate` allows a spy to gain line of sight immediately after infiltrating a radar building with `SpyEffect.RevealRadar`, without having to wait for the owner of the infiltrated building to refresh their line of sight.
    - This is default to true to match the intention of this feature. Set it to false to restore the Ares behavior.

In `rulesmd.ini`:
```ini
[SOMEBUILDING]                        ; BuildingType
SpyEffect.Custom=false                ; boolean
SpyEffect.VictimSuperWeapon=          ; SuperWeaponType
SpyEffect.InfiltratorSuperWeapon=     ; SuperWeaponType
SpyEffect.RevealRadar.Immediate=true  ; boolean
```

## Infantry

### Allow infantry to perform type conversion when deploying and undeploying

- Now infantry can perform type conversion immediately after the `Deploy` or `Undeploy` sequence action has been executed.
  - If a deployable infantry has no deploy sequence, it will immediately execute `Convert.Deploy` after a deploy order is issued, just like deployable vehicles.

In `rulesmd.ini`:
```ini
[SOMEINFANTRY]             ; InfantryType
Convert.Deploy=            ; InfantryType
Convert.Undeploy=          ; InfantryType
```

### Customizable FLH when infantry is prone or deployed

- Now infantry can override `PrimaryFireFLH` and `SecondaryFireFLH` if is prone (crawling) or deployed. Also works in conjunction with [burst-index specific firing offsets](#firing-offsets-for-specific-burst-shots).

In `artmd.ini`:
```ini
[SOMEINFANTRY]             ; InfantryType image
PronePrimaryFireFLH=       ; integer - Forward,Lateral,Height
ProneSecondaryFireFLH=     ; integer - Forward,Lateral,Height
DeployedPrimaryFireFLH=    ; integer - Forward,Lateral,Height
DeployedSecondaryFireFLH=  ; integer - Forward,Lateral,Height
```

### Customizable infantry sequence rates

In vanilla, the number of game frames each animation frame of the infantry sequence stays (i.e., its playback rate) is hardcoded. Now it can be customized for each sequence in each infantry's sequence section.
- `<Sequence>Rate` defines the number of game logic frames that 1 animation frame stays; 0 means still, for example, the `Ready` and `Guard` sequences in vanilla are still.
- `<Sequence>Normalized` defines whether the playback rate is affected by game speed, for example, the `Idle1`, `Idle2`, `WetIdle1`, `WetIdle2`, `Hover`, and `Cheer` sequences in vanilla are affected by game speed.

```{note}
The effective rate of a normalized sequence is `rate` adjusted by the game speed:

- `rate < 5`: from the table below (`rate` row, `GameSpeed` column).
- `rate >= 5`: `rate * 8 / (GameSpeed + 1)`.

| Rate \ GameSpeed | 0 | 1 | 2 | 3 | 4 | 5 | 6 |
| ---------------- | - | - | - | - | - | - | - |
| 1                | 2 | 2 | 1 | 1 | 1 | 1 | 1 |
| 2                | 3 | 3 | 3 | 2 | 2 | 2 | 1 |
| 3                | 5 | 4 | 4 | 3 | 3 | 2 | 2 |
| 4                | 7 | 6 | 5 | 4 | 4 | 4 | 3 |

`GameSpeed` goes from `0` (fastest) to `6` (slowest).
```

In `rulesmd.ini`:
```ini
[AudioVisual]
Sequence.<Sequence>.DefaultRate=0         ; integer
Sequence.<Sequence>.DefaultNormalized=no  ; boolean
```

```{dropdown} Default value table
| Name            | DefaultRate | Normalized |
|-----------------|-------------|------------|
| Ready           | 0           | false      |
| Guard           | 0           | false      |
| Prone           | 6           | false      |
| Walk            | 3           | false      |
| FireUp          | 1           | false      |
| Down            | 1           | false      |
| Crawl           | 1           | false      |
| Up              | 1           | false      |
| FireProne       | 1           | false      |
| Idle1           | 3           | true       |
| Idle2           | 3           | true       |
| Die1            | 1           | false      |
| Die2            | 1           | false      |
| Die3            | 1           | false      |
| Die4            | 1           | false      |
| Die5            | 1           | false      |
| Tread           | 3           | false      |
| Swim            | 1           | false      |
| WetIdle1        | 3           | true       |
| WetIdle2        | 3           | true       |
| WetDie1         | 1           | false      |
| WetDie2         | 1           | false      |
| WetAttack       | 1           | false      |
| Hover           | 2           | true       |
| Fly             | 1           | false      |
| Tumble          | 1           | false      |
| FireFly         | 1           | false      |
| Deploy          | 1           | false      |
| Deployed        | 1           | false      |
| DeployedFire    | 1           | false      |
| DeployedIdle    | 1           | false      |
| Undeploy        | 1           | false      |
| Cheer           | 3           | true       |
| Paradrop        | 1           | false      |
| AirDeathStart   | 3           | false      |
| AirDeathFalling | 1           | false      |
| AirDeathFinish  | 3           | false      |
| Panic           | 4           | false      |
| Shovel          | 6           | false      |
| Carry           | 3           | false      |
| SecondaryFire   | 1           | false      |
| SecondaryProne  | 1           | false      |
```

In `artmd.ini`:
```ini
[SEQUENCE]                                ; Sequence
<Sequence>Rate=                           ; integer, defaults to [AudioVisual] -> Sequence.<Sequence>.DefaultRate
<Sequence>Normalized=                     ; boolean, defaults to [AudioVisual] -> Sequence.<Sequence>.DefaultNormalized
```

### Customizable `SlavesFreeSound`

- `SlavesFreeSound` can now be set individually for each enslavable infantry type.

In `rulesmd.ini`:
```ini
[SOMEINFANTRY]        ; InfantryType, with Slaved=yes
SlavesFreeSound=      ; Sound entry, default to [AudioVisual] -> SlavesFreeSound
```

### Default disguise for individual InfantryTypes

- Infantry can now have its `DefaultDisguise` overridden per-type.
  - This tag's priority is higher than Ares' per-side `DefaultDisguise`.

In `rulesmd.ini`:
```ini
[SOMEINFANTRY]      ; InfantryType
DefaultDisguise=    ; InfantryType
```

### Random death animaton for NotHuman infantry

- Infantry with `NotHuman=yes` can now play random death anim sequence between `Die1` to `Die5` instead of the hardcoded `Die1`.
  - Do not forget to tweak infantry anim sequences before enabling this feature, otherwise it will play invisible anim sequence.

In `rulesmd.ini`:
```ini
[General]
NotHuman.RandomDeathSequence=no   ; boolean

[SOMEINFANTRY]                    ; InfantryType, with NotHuman=true
NotHuman.RandomDeathSequence=     ; boolean, default to [General] -> NotHuman.RandomDeathSequence
```

### Slaves' house decision customization when owner is killed

- You can now decide the slaves' house when the corresponding slave miner is killed using `Slaved.OwnerWhenMasterKilled`:
  - `suicide`: Kill each slave if the slave miner is killed.
  - `master`: Free the slaves but keep the house of the slave unchanged.
  - `neutral`: The slaves belong to civilian house.
  - `killer`: Free the slaves and give them to the house of the slave miner's killer. (vanilla behavior)

In `rulesmd.ini`:
```ini
[SOMEINFANTRY]                       ; InfantryType, with Slaved=yes
Slaved.OwnerWhenMasterKilled=killer  ; enumeration (suicide | master | killer | neutral)
```

### Use land sequences even in water

- Setting `OnlyUseLandSequences` to true will make infantry display only the regular sequences used on land even if it is in water.

In `rulesmd.ini`:
```ini
[General]
OnlyUseLandSequences=false  ; boolean
```

In `artmd.ini`:
```ini
[SOMEINFANTRY]              ; InfantryType image
OnlyUseLandSequences=       ; boolean, default to [General] -> OnlyUseLandSequences
```

## Projectiles

### Attack technos underground

- Now, you can enable projectiles to attack technos underground.
  - To actually damage the technos, you need [AffectsUnderground](#damage-technos-underground).

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]      ; Projectile
AU=false              ; boolean
```

```{note}
Only vanilla projectiles with `Inviso=yes` set or [Phobos projectiles](#projectile-trajectories) `Straight` with `Trajectory.Straight.SubjectToGround=false` enabled and `Bombard` with `Trajectory.Bombard.SubjectToGround=false` enabled can go beneath the ground. Otherwise, the projectile will be forced to detonate upon hitting the ground.

In order to attack units moving horizontally underground, the attacker needs to have `SensorsSight` settings.
```

### Parabombs

- Restored feature from Red Alert 1 (also partially implemented in Ares but undocumented, if used together Phobos' version takes priority) that allows projectiles to be parachuted down to ground if fired by an aerial unit.
  - Setting `Parachuted` to true enables this behaviour. Note that using any other projectile logics like `ROT` > 0 or `Vertical=true` together with this feature is unnecessary and can cause unwanted effects.
  - Falling speed can be customized by setting `Parachuted.FallRate` and is capped to `Parachuted.MaxFallRate`.
  - `BombParachute` can be used to customize the parachute animation used. The animation is drawn in unit palette using team color of the firing house if available.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]         ; Projectile
Parachuted=false         ; boolean
Parachuted.FallRate=1    ; integer
Parachuted.MaxFallRate=  ; integer, default to [General] -> ParachuteMaxFallRate
BombParachute=           ; AnimationType, default to [General] -> BombParachute
```

### Projectile interception logic

![image](_static/images/projectile-interception-01.gif)
*Interception logic used in [Tiberium Crisis](https://www.moddb.com/mods/tiberium-crisis)*

- Projectiles can now be made interceptable by certain TechnoTypes by setting `Interceptable=true` on them. The TechnoType scans for interceptable projectiles within a range if it has no other target and will use one of its weapons to shoot at them. Projectiles can define `Armor` and `Strength`. Weapons that cannot target the projectile's armor type will not attempt to intercept it. On interception, if the projectile has `Armor` set, an amount equaling to the intercepting weapon's `Damage` adjusted by Warhead `Verses` is deducted from the projectile's current strength. Regardless of if the current projectile strength was reduced or not, if it sits at 0 or below after interception, the projectile is detonated.
  - `Interceptor.Weapon` determines the weapon (0 = `Primary`, 1 = `Secondary`) to be used for intercepting projectiles.
    - The interceptor weapon may need `AA` set to true on its projectile to be able to target projectiles depending on their elevation from ground. If you don't set those then the weapon won't be able to target high-flying projectiles respectively.
  - `Interceptor.TargetingDelay` determines how often (in frames) interceptor TechnoType scans for suitable projectiles to intercept. Smaller delay is better for interceptor's capabilities but worse for game performance. Delay cannot be set to 0, this will change the delay to 1 and outputs a developer warning to log.
  - `Interceptor.CanTargetHouses` controls which houses the projectiles (or rather their firers) can belong to be eligible for interception.
  - `Interceptor.GuardRange` (and `Interceptor.(Rookie|Veteran|EliteGuardRange)`) is maximum range of the unit to intercept projectile. The unit weapon range will limit the unit interception range though.
  - `Interceptor.MinimumGuardRange` (and `Interceptor.(Rookie|Veteran|EliteMinimumGuardRange)`) is the minimum range of the unit to intercept projectile. Any projectile under this range will not be intercepted.
  - `Interceptor.GuardRange.IsCylindrical`, if set to true, makes it so that all range checks ignore height/elevation differences.
  - `Interceptor.ApplyFirepowerMult` determines whether or not the intercepting weapon's damage should multiply the TechnoType's firepower multipliers.
  - `Interceptable.DeleteOnIntercept` determines whether or not the projectile will simply be deleted on detonation upon interception, or if it will properly detonate. Will be overridden by `Interceptor.DeleteOnIntercept` setting on the interceptor.
  - `Interceptable.WeaponOverride` can be set to a WeaponType that will be used to override characteristics such as `Damage` and `Warhead` of the current projectile for detonation after interception. Will be overridden by `Interceptor.WeaponOverride` setting on the interceptor.
    - On interceptors, `Interceptor.WeaponReplaceProjectile` can be set to true to make `Interceptor.WeaponOverride` also replace the intercepted projectile's type (including `Image` and other projectile characteristics) and `Speed` with its own. Does not replace particle systems (`AttachedSystem`, *Ares feature*).
    - On interceptors, `Interceptor.WeaponCumulativeDamage` can be set to true to make `Damage` from `Interceptor.WeaponOverride` weapon be added on the projectile's damage rather than override it.
  - `Interceptor.KeepIntact` can be set to true to allow intercepted projectiles to continue traveling as if they were not intercepted, but effects such as `Interceptor.WeaponOverride` will still be applied.

In `rulesmd.ini`:
```ini
[CombatDamage]
ProjectileInterceptable=false               ; boolean
Interceptor.GuardRange.IsCylindrical=false  ; boolean
Interceptor.ApplyFirepowerMult=true         ; boolean

[SOMETECHNO]                                ; TechnoType
Interceptor=false                           ; boolean
Interceptor.Weapon=0                        ; integer, weapon slot index (0 or 1)
Interceptor.TargetingDelay=1                ; integer, game frames
Interceptor.CanTargetHouses=enemies         ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
Interceptor.GuardRange=0.0                  ; floating point value
Interceptor.VeteranGuardRange=              ; floating point value
Interceptor.EliteGuardRange=                ; floating point value
Interceptor.MinimumGuardRange=0.0           ; floating point value
Interceptor.GuardRange.IsCylindrical=       ; boolean, default to [CombatDamage] -> Interceptor.GuardRange.IsCylindrical
Interceptor.VeteranMinimumGuardRange=       ; floating point value
Interceptor.EliteMinimumGuardRange=         ; floating point value
Interceptor.ApplyFirepowerMult=             ; boolean, default to [CombatDamage] -> Interceptor.ApplyFirepowerMult
Interceptor.DeleteOnIntercept=false         ; boolean
Interceptor.WeaponOverride=                 ; WeaponType
Interceptor.WeaponReplaceProjectile=false   ; boolean
Interceptor.WeaponCumulativeDamage=false    ; boolean
Interceptor.KeepIntact=false                ; boolean

[SOMEPROJECTILE]                            ; Projectile
Interceptable=false                         ; boolean, default to [CombatDamage] -> ProjectileInterceptable
Interceptable.DeleteOnIntercept=false       ; boolean
Interceptable.WeaponOverride=               ; WeaponType
Strength=0                                  ; integer
Armor=                                      ; ArmorType
```

```{note}
Currently interceptor weapons with projectiles that do not have `Inviso=true` will be unable to intercept projectiles if the firer of the interceptor weapon dies before the interceptor weapon projectile reaches its target. This may change in future.
```

### Projectile life cycle logic

- Projectile now has more ways to define its lifecycle and end methods.
  - `LifeDuration` controls the duration the projectile can exist, and at the end of the time, the projectile will detonate. If it is a non positive number, there will be no timing. The following are exceptions.
    - In `Trajectory=Engrave`, if it is a non positive number, automatically use `Trajectory.Engrave.SourceCoord` and `Trajectory.Engrave.TargetCoord` to calculate the process duration. At this point, `Trajectory.Engrave.TargetCoord` can be regarded as the endpoint coordinates of the cutting line segment.
    - In `Trajectory=Tracing`, if set to zero, use weapon's `ROF`-10 as the duration. At least 1 frame. If it is negative, do not time it.
  - `NoTargetLifeTime` controls how long the projectile will live after losing the target. If it is 0, it will detonate instantly when switching targets.
  - `CreateCapacity` controls the capacity that this type of trajectory projectile can be fired. When it is set to a non negative number, the trajectory projectile can only be fired when number of this trajectory type fired by the firer on the map is less than this value, namely effective. That is, every firer can have this number of projectiles.
  - `PeacefulVanish` controls whether the projectile disappears directly when it is about to detonate, without producing animation or causing damage. Default to true if `Trajectory=Engrave` or `ProximityImpact` not equal to 0 or `DisperseCycle` not equal to 0.
  - `ApplyRangeModifiers` controls whether any applicable weapon range modifiers from the firer are applied to the projectile. Effective options include `LifeDuration`, `DamageEdgeAttenuation` and `Trajectory.DetonationDistance`.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]           ; Projectile
LifeDuration=0             ; integer
NoTargetLifeTime=-1        ; integer
CreateCapacity=-1          ; integer
ApplyRangeModifiers=false  ; boolean
PeacefulVanish=            ; boolean
```

```{warning}
This feature has been tested against [Trajectory](#projectile-trajectories) system. The support for Arcing, ROT etc. is not guaranteed because of Trajectory system offering better and more bug-free replacements. Please use this feature specifically with Trajectory system.
```

### Projectile release warheads

- Projectile can now detonate warheads during the flight.
  - `PassDetonate` enables extra detonations when the projectile is traveling. (You can use this when you want the projectile to detonate warheads every other distance/time during the flight.)
    - `PassDetonateWarhead` defines the warhead detonated by `PassDetonate`. If not set, use the original warhead of the projectile.
    - `PassDetonateDamage` defines the damage caused by `PassDetonateWarhead`. If not set, use the original damage of the projectile.
    - `PassDetonateDelay` controls the delay for detonating the warhead defined by `PassDetonateWarhead`.
    - `PassDetonateInitialDelay` controls the initial delay for detonating the warhead defined by `PassDetonateWarhead`.
    - `PassDetonateLocal` controls whether `PassDetonateWarhead` and weapon's `Warhead` are always detonate at ground level.
  - `ProximityImpact` controls the initial proximity fuse times of detonations. When there are enough remaining times of detonations and the projectile approaches another valid target, it will detonate a warhead defined by `ProximityWarhead` on it. If the times is about to run out, it will also detonate itself at its location. This function can be cancelled by setting to 0. A negative integer means unlimited times. By the way, you can use the weapon's `Warhead` with low `Versus` only to aim at the target, and use the `ProximityWarhead` to causing actual harm. (You can use this to cause non repeated damage to all units encountered during the flight of the projectile.)
    - `ProximityWarhead` defines the warhead detonated by `ProximityImpact`. If not set, use the original warhead of the projectile.
    - `ProximityDamage` defines the damage caused by `ProximityWarhead`. If not set, use the original damage of the projectile.
    - `ProximityRadius` controls the range of proximity fuse. It can NOT be set as a negative value.
    - `ProximityDirect` controls whether let the target receive damage instead of detonating the warhead.
    - `ProximityMedial` controls whether to detonate `ProximityWarhead` at the bullet's location rather than the proximity target's location. If `ProximityDirect` is set to true, this will only affect the calculation result of `DamageEdgeAttenuation`.
    - `ProximityAllies` controls whether allies will also trigger the proximity fuse.
    - `ProximityFlight` controls whether to count units in the air.
    - `ProximitySphere` controls whether to ignore height differences when calculating `ProximityRadius`.
  - `PassThroughVehicles` controls whether the projectile will not be obstructed by vehicles or aircrafts on the ground. When it is obstructed, it will be directly detonated at its location. If it still have `ProximityImpact` times, it will also detonate a `ProximityWarhead` at the location of the obstacle. Before the projectile being blocked, `ProximityImpact` will also not cause damage to vehicles or aircrafts.
  - `PassThroughBuilding` controls whether the projectile will not be obstructed by buildings. When it is obstructed, it will be directly detonated at its location. If it still have `ProximityImpact` times, it will also detonate a `ProximityImpact` at the location of the obstacle. Before the projectile being blocked, `ProximityImpact` will also not cause damage to buildings.
  - `DamageEdgeAttenuation` controls the edge attenuation ratio of projectile damage (includes all types of the trajectory's damage), that is, the actual damage caused will be this value multiplied by the ratio of the current distance to the weapon's range. Can NOT be set to a negative value.
  - `DamageCountAttenuation` controls the attenuation coefficient related to frequency of projectile damage (includes all types of the trajectory's damage), that is, how many times the next damage after each bounce is the damage just caused. Can NOT be set to a negative value.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]            ; Projectile
PassDetonate=false          ; boolean
PassDetonateWarhead=        ; WarheadType
PassDetonateDamage=         ; integer
PassDetonateDelay=1         ; integer, game frames
PassDetonateInitialDelay=0  ; integer, game frames
PassDetonateLocal=false     ; boolean
ProximityImpact=0           ; integer
ProximityWarhead=           ; WarheadType
ProximityDamage=            ; integer
ProximityRadius=0.7         ; floating point value
ProximityDirect=false       ; boolean
ProximityMedial=false       ; boolean
ProximityAllies=false       ; boolean
ProximityFlight=false       ; boolean
ProximitySphere=true        ; boolean
PassThroughVehicles=true    ; boolean
PassThroughBuilding=true    ; boolean
DamageEdgeAttenuation=1.0   ; floating point value
DamageCountAttenuation=1.0  ; floating point value
```

```{note}
- The listed Warheads in `PassDetonateWarhead` and `ProximityWarhead` must be listed in `[Warheads]` for them to work.
- Make sure you set a low `ProximityRadius` value unless necessary.
```

```{hint}
- `SubjectToBuildings` and `PassThroughBuilding` are different. But the two are not in conflict and can take effect simultaneously. The former can affect the search for enemies and ignore the main target, follows the settings of Ares and will only self destruct when conditions are met. While the latter will self destruct when touching only non-allies building (including main target) and trigger its effect if `ProximityImpact` is set.
- Simply put, `PassDetonate` is periodically effect and `ProximityImpact` is once per person effect.
- If `ProximityImpact` is set to non-zero, the default value of `PeacefulVanish` will be changed.
```

```{warning}
This feature has been tested against [Trajectory](#projectile-trajectories) system. The support for Arcing, ROT etc. is not guaranteed because of Trajectory system offering better and more bug-free replacements. Please use this feature specifically with Trajectory system.
```

### Projectile release weapons

- Projectile can now launching weapons during the flight.
  - `UseDisperseCoord` controls whether the fire position need to replaced with the FLH of its superior's trajectory. It can be nested and inherited. Only takes effect when it is fired from one of the `DisperseWeapons`.
    - In `Trajectory=Engrave` or `Trajectory=Tracing`, it will also be used as a starting point for laser drawing.
  - `DisperseWeapons` defines the dispersal weapons of the projectile.
  - `DisperseBursts` defines how many corresponding weapons each time the projectile will fire. When the quantity is lower than `DisperseWeapons`, the last value in the list will be used.
  - `DisperseCounts` controls how many times the projectile can fire the weapon. Set to a negative value means unlimited times. If set to zero, the cooling will be calculated directly without firing the weapon. If the quantity is less than the number of firing groups, the last value in the list will be used.
  - `DisperseDelays` controls the interval delays for dispersing the weapons, at least 1 frame. If the quantity is less than the number of firing groups, the last value in the list will be used.
  - `DisperseCycle` controls how many rounds of weapons the projectile can fire, zero will not fire weapons, and negative numbers are considered infinite.
  - `DisperseInitialDelay` controls the initial delay for dispersing the weapons defined by `DisperseWeapons`.
  - `DisperseEffectiveRange` controls the weapon dispersing timer to start counting only within this distance of reaching the target. Set to 0 to disable this function. Set to a negative value means it will only Disperse the weapon at most once before detonation.
  - `DisperseSeparate` controls whether the projectile no longer fire all the weapons in `DisperseWeapons` at once and instead fire a group of weapons in the list order, following `DisperseBursts`. And control how to calculate the number of firing groups. In short, if true, group the weapons and fire them the corresponding counts of times in `DisperseWeapons` order. Otherwise, fire all weapons simultaneously and fire sequentially in `DisperseCounts` order.
  - `DisperseRetarget` controls whether the Disperse weapons will find new targets on their own. Using the `Range`, `CanTarget`, `CanTargetHouses`, required `AttachedEffects` of weapons to search new targets.
  - `DisperseLocation` controls whether the Disperse weapons will search for new targets at the center of the spreading position, otherwise they will focus on the original target.
  - `DisperseTendency` controls whether the Disperse weapons will choose the original target as the first new target in each group of weapons.
  - `DisperseHolistic` controls whether the Disperse weapons will choose targets that are in different states from the original target (in air and on ground).
  - `DisperseMarginal` controls whether the Disperse weapons will choose unimportant items such as trees (regard as on ground), streetlights (regard as on ground) or bullets (regard as in air) as secondary targets.
  - `DisperseDoRepeat` controls whether the Disperse weapons will select duplicate targets when the number of targets is insufficient. If it is set to true, when the weapon can select both the technos and the ground as targets, the technos will be prioritized, then if all non-repeating technos have been selected and the weapon can still be launched at this time (in each round of salvo), it will start selecting duplicate technos. If it is set to false, when the weapon can select both the technos and the ground as targets, the technos will be prioritized, followed by the ground cells, then if all non-repeating targets have been selected and the weapon can still be launched at this time (in each round of salvo), it will stop firing remaining bursts. (The priority of secondary targets is between the technos and the ground.)
  - `DisperseSuicide` controls whether the projectile will self destruct after the number of times it spreads the weapon has been exhausted.
  - `DisperseFromFirer` controls whether the weapons will be fired by the firer towards the projectile. Otherwise, the tracing weapons will be fired from the projectile towards the target. When `Trajectory=Engrave` or `Trajectory=Tracing`, the default is true, while others are false.
  - `DisperseFaceCheck` controls whether the projectile will check its orientation before firing the weapons. Ignore this if there is no `Trajectory` setting or there is `Trajectory.BulletFacing=Velocity` or `Trajectory.BulletFacing=Spin`.
  - `DisperseForceFire` controls whether still fire disperse weapon when the projectile itself has no target or when `Synchronize=true` and the target of the projectile is beyond the weapon's range.
  - `DisperseCoord` controls the FLH where the projectile fires the weapon when set `DisperseFromFirer` to false.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]          ; Projectile
UseDisperseCoord=false    ; boolean
DisperseWeapons=          ; list of WeaponTypes
DisperseBursts=           ; list of integers
DisperseCounts=           ; list of integers
DisperseDelays=           ; list of integers, game frames
DisperseCycle=0           ; integer
DisperseInitialDelay=0    ; integer, game frames
DisperseEffectiveRange=0  ; floating point value
DisperseSeparate=false    ; boolean
DisperseRetarget=false    ; boolean
DisperseLocation=false    ; boolean
DisperseTendency=false    ; boolean
DisperseHolistic=false    ; boolean
DisperseMarginal=false    ; boolean
DisperseDoRepeat=false    ; boolean
DisperseSuicide=true      ; boolean
DisperseFromFirer=        ; boolean
DisperseFaceCheck=false   ; boolean
DisperseForceFire=true    ; boolean
DisperseCoord=0,0,0       ; integer - Forward,Lateral,Height
```

```{note}
- The listed Weapons in `DisperseWeapons` must be listed in `[WeaponTypes]` for them to work.
- If you set `DisperseRetarget=true`, also make sure you set `DisperseWeapons` a low `Range` value unless necessary.
```

```{hint}
- Although `DisperseDoRepeat=false` will disable duplicate target selection, if the weapon is able to attack the ground, it may still attack duplicate targets by locking onto the cell where the target is located.
- `DisperseRetarget` will not change the true target of the projectile itself.
- If `DisperseCycle` is set to non-zero, the default value of `PeacefulVanish` will be changed.
```

```{warning}
This feature has been tested against [Trajectory](#projectile-trajectories) system. The support for Arcing, ROT etc. is not guaranteed because of Trajectory system offering better and more bug-free replacements. Please use this feature specifically with Trajectory system.
```

### Projectile retargeting logic

- Projectile can now re-search an enemy after losing the original target.
  - `RetargetRadius` controls the radius of the projectile to search for a new target after losing its original target. The projectile will search for new target at the original target's location. The following have exceptions.
    - In `Trajectory=Missile`, if the projectile hasn't arrived `Trajectory.Missile.PreAimCoord` yet, the last coordinate of the original target is taken as the center of the searching circle. Otherwise, the coordinate of the distance in front of the projectile is taken as the center of the circle. Set to 0 indicates that this function is not enabled, and it will still attempt to attack the original target's location. If it is set to a negative value, it will self explode in place when it starts searching.
    - In `Trajectory=Tracing`, the projectile will search for new target at the current position of itself.
  - `RetargetInterval` controls the interval between each search for a new target again.
  - `RetargetHouses` controls the projectile can find new target from which houses.
  - `Synchronize` controls whether the target of the projectile is synchronized with the target of its firer. If not, the projectile will not update the target.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]           ; Projectile
RetargetRadius=0           ; floating point value
RetargetInterval=1         ; integer
RetargetHouses=enemies     ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|all)
Synchronize=false          ; boolean
```

```{note}
- Make sure you set a low `RetargetRadius` value unless necessary.
```

```{warning}
This feature has been tested against [Trajectory](#projectile-trajectories) system. The support for Arcing, ROT etc. is not guaranteed because of Trajectory system offering better and more bug-free replacements. Please use this feature specifically with Trajectory system.
```

### Projectile trajectories

- Projectiles can now have customizable trajectories.
  - `Trajectory` should not be combined with original game's projectile trajectory logics (`Arcing`, `ROT`, `Vertical` or `Inviso`). Attempt to do so will result in the other logics being disabled and a warning being written to log file.
  - `Trajectory.Speed` defines the speed of the projectile, which unlike `Speed` used by `ROT` > 0 projectiles is defined on projectile not weapon.
    - In `Trajectory=Straight`, it refers to the whole distance speed of the projectile.
    - In `Trajectory=Bombard`, it refers to the initial speed of the projectile.
    - In `Trajectory=Missile`, it refers to the final speed of the projectile. `Trajectory.Speed` will be fixed at 192 by setting `Trajectory.Missile.UniqueCurve=true`.
    - In `Trajectory=Engrave`, it refers to the horizontal engrave speed of the projectile and it cannot exceed 128. Recommend set as about 40.
    - In `Trajectory=Parabola`, it refers to the horizontal velocity of the projectile and is only used for modes `Speed`, `SpeedAndHeight`, or `SpeedAndAngle`.
    - In `Trajectory=Tracing`, it refers to the moving speed of the projectile.
  - `Trajectory.BulletROT` controls the rotational speed of the projectile's orientation (facing direction).
  - `Trajectory.BulletFacing` controls what direction the projectile should face. This has the following 7 modes.
    - `Velocity` - Towards the direction of motion of the projectile. When `Trajectory.BulletROT` is a non-positive value, it will always face this direction. `Trajectory.BulletFacingOnPlane` controls whether it will only rotates on a horizontal plane.
    - `Spin` - Continuously rotating itself on a horizontal plane. When `Trajectory.BulletROT` is 0, it will be unable to rotate. The positive and negative of `Trajectory.BulletROT` can control the direction.
    - `Stable` - Static after launch and no longer rotates towards the direction. `Trajectory.BulletFacingOnPlane` controls whether its direction will only on a horizontal plane.
    - `Target` - Towards the target unit. When `Trajectory.BulletROT` is a non-positive value, it will always face this direction. `Trajectory.BulletFacingOnPlane` controls whether it will only rotates on a horizontal plane.
    - `Destination` - Towards the direction of the projectile's destination (Not necessarily to the target. For example, in `Trajectory=Straight`, it will be the initial position of the target, and with `Trajectory.LeadTimeCalculate`, it will be a position in front of the target). When `Trajectory.BulletROT` is a non-positive value, it will always face this direction. `Trajectory.BulletFacingOnPlane` controls whether it will only rotates on a horizontal plane.
    - `FirerBody` - Follow the orientation of the firer's body, and remain still after the launcher is killed. When `Trajectory.BulletROT` is a non-positive value, it will always face this direction. Only rotates on a horizontal plane.
    - `FirerTurret` - Follow the orientation of the firer's turret, and remain still after the launcher is killed. When `Trajectory.BulletROT` is a non-positive value, it will always face this direction. Only rotates on a horizontal plane.
  - `Trajectory.OffsetCoord` controls the offsets of the target. Projectile will aim at the relative coordinates of the target to attack. It also supports `Inaccurate` and `Trajectory.LeadTimeCalculate` on this basis.
    - In `Trajectory=Engrave` or `Trajectory=Tracing`, these are invalid.
    - `Trajectory.RotateCoord` controls whether to rotate the projectile's firing direction within the angle bisector of `Trajectory.OffsetCoord` (or `Trajectory.Missile.PreAimCoord` in `Trajectory=Missile`) according to the most superior's weapon's `Burst`. Set to 0 to disable this function. Negative values will reverse the direction of rotation.
    - `Trajectory.MirrorCoord` controls whether `Trajectory.OffsetCoord` (and `Trajectory.Missile.PreAimCoord` in `Trajectory=Missile`) need to automatically mirror the lateral value to adapt to the firer's current burst index. At the same time as mirroring, the rotation direction calculated by `Trajectory.RotateCoord` will also be reversed, and the rotation angle between each adjacent projectile on each side will not change as a result.
    - `Trajectory.AxisOfRotation` controls the rotation axis when calculating `Trajectory.RotateCoord`. The axis will rotates with the unit orientation or the vector that from target position to the source position. The length is not important, but the direction is important (the opposite vector will also reverse the rotation direction).
  - `Trajectory.LeadTimeCalculate` controls whether the projectile need to calculate the lead time of the target when firing.
    - `Trajectory.LeadTimeMaximum` controls the projectile to predict how long the target will continue to move (used to prevent the projectile from flying too far).
  - `Trajectory.DetonationDistance` controls the maximum distance in cells from intended target at which the projectile will be forced to detonate. Set to 0 to disable forced detonation. The following are exceptions.
    - In `Trajectory=Straight`, if `ApplyRangeModifiers` is set to true, any applicable weapon range modifiers from the firer are applied here as well. By setting `Trajectory.Straight.PassThrough=true`, it refers to the distance that projectile should travel from its firer when it above 0, and the distance that projectile should move behind the target when it below 0 (use the absolute value), and keep moving without distance restrictions when it is zero.
    - In `Trajectory=Bombard` and `Trajectory=Parabola`, when it is set to a negative value, if the target is movable, it will change its target to the cell where the target is located (This is a function expanded for `DisperseWeapons` and `AirburstWeapon`).
  - `Trajectory.TargetSnapDistance` controls the maximum distance in cells from intended target the projectile can be at moment of detonation to make the projectile 'snap' on the intended target. Set to 0 to disable snapping.
  - `Trajectory.DetonationHeight` controls when the projectile is in a descending state and below the height of the launch position plus this value, it will detonate prematurely. Taking effect when it is set to non negative value. If `Trajectory.EarlyDetonation` is set to true, it'll take effect during the ascending stage instead, which makes it detonate when its height is above the launch position plus this value.
    - Only in `Trajectory=Bombard` or `Trajectory=Parabola`, these are valid.
  - `Trajectory.AllowFirerTurning` controls whether the projectile allow for significant changes in the orientation of the firer, otherwise it will be immediately detonated.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]                      ; Projectile
Trajectory=                           ; Trajectory type enumeration (Straight|Bombard|Missile|Engrave|Parabola|Tracing)
Trajectory.Speed=100.0                ; floating point value
Trajectory.BulletROT=0                ; integer
Trajectory.BulletFacing=velocity      ; Bullet facing enumeration (Velocity|Spin|Stable|Target|Destination|FirerBody|FirerTurret)
Trajectory.BulletFacingOnPlane=false  ; boolean
Trajectory.OffsetCoord=0,0,0          ; integer - Forward,Lateral,Height
Trajectory.RotateCoord=0              ; floating point value
Trajectory.MirrorCoord=true           ; boolean
Trajectory.AxisOfRotation=0,0,1       ; integer - Forward,Lateral,Height
Trajectory.LeadTimeCalculate=false    ; boolean
Trajectory.LeadTimeMaximum=0          ; integer, game frames
Trajectory.DetonationDistance=0.4     ; floating point value
Trajectory.TargetSnapDistance=0.5     ; floating point value
Trajectory.EarlyDetonation=false      ; boolean
Trajectory.DetonationHeight=-1        ; integer
Trajectory.AllowFirerTurning=true     ; boolean
```

```{note}
- `Trajectory.LeadTimeCalculate` will not affect the facing of the turret.
```

```{hint}
- `Trajectory.LeadTimeCalculate` performs best when the projectile speed is 2 to 3 times the target speed.
```

- It also has linkage functions with `Inaccurate`, `BallisticScatter.Min`, `BallisticScatter.Max`, `Gravity`, `SubjectToGround`.
- The following table will briefly display the support of various types for various general functions. (✔️ - effective / ❌ - invalid)

| Key | `Straight` | `Bombard` | `Missile` | `Engrave` | `Parabola` | `Tracing` |
|:---|:---:|:---:|:---:|:---:|:---:|:---:|
| `Trajectory.Speed` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Trajectory.BulletROT` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Trajectory.BulletFacing` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Trajectory.BulletFacingOnPlane` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Trajectory.OffsetCoord` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.RotateCoord` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.MirrorCoord` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Trajectory.AxisOfRotation` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.LeadTimeCalculate` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.LeadTimeMaximum` | ✔️ | ✔️ | ❌ | ❌ | ✔️ | ❌ |
| `Trajectory.DetonationDistance` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.TargetSnapDistance` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Trajectory.EarlyDetonation` | ❌ | ✔️ | ❌ | ❌ | ✔️ | ❌ |
| `Trajectory.DetonationHeight` | ❌ | ✔️ | ❌ | ❌ | ✔️ | ❌ |
| `Trajectory.AllowFirerTurning` | ❌ | ❌ | ❌ | ✔️ | ❌ | ✔️ |
| `Inaccurate` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `FlakScatter` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `BallisticScatter` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `Gravity` | ❌ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `SubjectToGround` | ✔️ | ✔️ | ❌ | ❌ | ❌ | ❌ |
| `ProjectileRange(Weapon's)` | ✔️ | ✔️ | ✔️ | ❌ | ✔️ | ❌ |
| `LifeDuration` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `NoTargetLifeTime` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `CreateCapacity` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `ApplyRangeModifiers` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `RetargetRadius` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `Synchronize` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `PeacefulVanish` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `PassDetonate` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `ProximityImpact` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `PassThroughVehicles` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `PassThroughBuilding` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `DamageEdgeAttenuation` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `DamageCountAttenuation` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `UseDisperseCoord` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |
| `DisperseWeapons` | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ | ✔️ |

```{note}
- `SubjectToGround` can cause the projectile with `Trajectory=Straight` during the entire process or the projectile with `Trajectory=Bombard` during the ascent phase to detonate prematurely due to impact with the ground. For other trajectory types, only its original function of checking the launch position is available.
- Setting `Trajectory.Missile.UniqueCurve` will ignore all of these settings except of `PassDetonate`, `ProximityImpact` and `DisperseWeapons`.
```

#### Straight trajectory

![Straigh trajectory blasters](_static/images/straight.gif)
*Straight trajectory used to make blasters in a private mod by @brsajo#9745*

- Self-explanatory, is a straight-shot trajectory.
  - `Trajectory.Straight.PassThrough` enables special case logic where the projectile does not detonate in contact with the target but instead travels up to a distance defined by `Trajectory.DetonationDistance`. Note that if `Trajectory.DetonationDistance` is a non negative value, the firing angle of the projectile is adjusted with this in mind, making it fire straight ahead if the target is on same elevation.
  - `Trajectory.Straight.ConfineAtHeight` controls the height above ground that projectile will try to travel as it can. It can not move down from the cliff by setting `SubjectToCliffs` to true. It can be cancelled by setting as a non positive integer. It will be forcibly cancelled by setting `Trajectory.Speed` above 256. If `PassDetonateLocal` is set to true at the same time, the vertical speed will not be limited.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]                       ; Projectile
Trajectory.Straight.PassThrough=false  ; boolean
Trajectory.Straight.ConfineAtHeight=0  ; integer
```

#### Bombard trajectory

- Similar trajectory to `Straight`, but targets a coordinate between the attacker and intended target first. When the projectile approaches that turning point, it'll turn to the intended target and explodes when it hits the target or ground.
  - `Trajectory.Bombard.Height` controls the height of the turning point.
  - `Trajectory.Bombard.FallPercent` controls the distance of the turning point by its percentage of the total distance between attacker and intended target. If set to 0%, then it'll fly up vertically. If set to 100%, then it'll travel to the top of the intended target.
    - For each launch the turning point percentage could add or minus a random value, which is not greater than `Trajectory.Bombard.FallPercentShift`. If set to 0%, random shift will be disabled.
    - You can also makes the turning point scatter randomly in a circle with `Trajectory.Bombard.FallScatter.Max` as its radius. If set to 0, random scatter will be disabled. `Trajectory.Bombard.FallScatter.Min` can be used to determine the minimum radius of the circle. If `Trajectory.Bombard.FallScatter.Linear` set to true, the random scatter will be limited to the line that is vertical to the original direction of the projectile.
  - `Trajectory.Bombard.FreeFallOnTarget` controls how it'll hit the intended target. If set to true, the projectile will be respawned above the intended target and free fall. If set to false, the projectile will travel to the intended target from the turning point.
  - `Trajectory.Bombard.NoLaunch` controls whether the attacker will fire the projectile by itself. If set to true, projectile will directly fall from the turning point.
  - `Trajectory.Bombard.FallSpeed` controls the initial speed of the projectile after it turns. If set to 0.0, then it'll use `Trajectory.Speed`. Can't work when `Trajectory.Bombard.FreeFallOnTarget` set to true.
  - `Trajectory.Bombard.TurningPointAnims`, if set, will play an anim when the projectile reaches the turning point. If `Trajectory.Bombard.FreeFallOnTarget` is set to true, it'll be spawned above the target with the projectile together. If `Trajectory.Bombard.NoLaunch` is set to true, it'll be played at where the projectile falls, no matter if it's free fall or not. If more than one animation is listed, a random one is selected.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]                             ; Projectile
Trajectory.Bombard.Height=0.0                ; floating point value
Trajectory.Bombard.FallPercent=1.0           ; floating point value
Trajectory.Bombard.FallPercentShift=0.0      ; floating point value
Trajectory.Bombard.FallScatter.Max=0.0       ; floating point value
Trajectory.Bombard.FallScatter.Min=0.0       ; floating point value
Trajectory.Bombard.FallScatter.Linear=false  ; boolean
Trajectory.Bombard.FreeFallOnTarget=true     ; boolean
Trajectory.Bombard.NoLaunch=false            ; boolean
Trajectory.Bombard.FallSpeed=0.0             ; floating point value
Trajectory.Bombard.TurningPointAnims=        ; List of AnimationTypes
```

#### Missile trajectory

- Its trajectory looks a bit like a `ROT`, but its settings are more flexible. It also has a unique trajectory.
  - `Trajectory.Missile.UniqueCurve` controls whether to enable simulated Qian Xuesen trajectory. After enabling this, it will NOT respect the other items.
  - `Trajectory.Missile.PreAimCoord` controls the initial flight direction of the projectile, and after reaching this coordinate, it will begin to turn towards the target direction. When it is set to 0,0,0 , it will directly face the target.
    - `Trajectory.Missile.PreAimScatter.Min` and `Trajectory.Missile.PreAimScatter.Max` control the random scatter range of `Trajectory.Missile.PreAimCoord`.
    - `Trajectory.Missile.FacingCoord` controls whether the forward direction in `Trajectory.Missile.PreAimCoord` is depending on the orientation of the firer. By default, it will depend on the vector between the firer and the target.
    - `Trajectory.Missile.ReduceCoord` controls whether `Trajectory.Missile.PreAimCoord` defines the initial movement coordinates when the attack distance is 10 cells, and the actual initial movement coordinates will change with the length of the attack distance. It can be simply understood as an optimization term aimed at ensuring hits at close range.
  - `Trajectory.Missile.LaunchSpeed` controls the initial flight speed of the projectile.
    - `Trajectory.Missile.Acceleration` controls the acceleration of the projectile's flight speed, increasing or decreasing the speed per frame according to this value, the final speed will be `Trajectory.Speed`. The velocity superposition with gravity will not be limited by this value.
    - `Trajectory.Missile.TurningSpeed` controls the turning speed of the projectile's locomotion (moving direction) which refers to the maximum angle that the projectile can rotate per frame in terms of direction.
  - `Trajectory.Missile.LockDirection` controls whether after reaching `Trajectory.Missile.PreAimCoord` and completing the first turn, the projectile will lock the direction of motion without further adjustment.
  - `Trajectory.Missile.CruiseEnable` controls whether after reaching `Trajectory.Missile.PreAimCoord`, the projectile will maintain altitude while moving towards the target.
    - `Trajectory.Missile.CruiseUnableRange` controls how far away it is from the target to end the cruise phase, no longer maintaining the cruise altitude, and begins to move directly towards the target. If the distance is already below this value by the time `Trajectory.Missile.PreAimCoord` is reached, the cruise phase will be skipped.
    - `Trajectory.Missile.CruiseAltitude` controls the altitude of the projectile in the cruise phase.
    - `Trajectory.Missile.CruiseAlongLevel` controls whether to calculate `Trajectory.Missile.CruiseAltitude` by the ground height of the current position, otherwise it will be calculated by the height of the launch position.
  - `Trajectory.Missile.CollisionDetection` controls whether the projectile will attempt to fly up when it's going to collide a terrain.
  - `Trajectory.Missile.SuicideShortOfROT` controls whether the projectile will explode when it detected its insufficient turning ability.
  - `Trajectory.Missile.SuicideAboveRange` controls the projectile to self destruct directly after reaching the flight distance. Set to 0 to disable suicide. When set to a negative number, its absolute value represents a multiple of the initial distance.
  - `Trajectory.Missile.VolatilityRange` controls the volatility amplitude of projectiles during flight.
  - `Trajectory.Missile.VolatilityPeriod` controls the volatility period of projectiles during flight.

In `rulesmd.ini`:
```ini
Trajectory.Missile.UniqueCurve=false        ; boolean
Trajectory.Missile.PreAimCoord=0,0,0        ; integer - Forward,Lateral,Height
Trajectory.Missile.PreAimScatter.Min=0      ; floating point value
Trajectory.Missile.PreAimScatter.Max=0      ; floating point value
Trajectory.Missile.FacingCoord=false        ; boolean
Trajectory.Missile.ReduceCoord=true         ; boolean
Trajectory.Missile.LaunchSpeed=0            ; floating point value
Trajectory.Missile.Acceleration=10.0        ; floating point value
Trajectory.Missile.TurningSpeed=10.0        ; floating point value
Trajectory.Missile.LockDirection=false      ; boolean
Trajectory.Missile.CruiseEnable=false       ; boolean
Trajectory.Missile.CruiseUnableRange=5.0    ; floating point value
Trajectory.Missile.CruiseAltitude=800       ; integer
Trajectory.Missile.CruiseAlongLevel=false   ; boolean
Trajectory.Missile.CollisionDetection=false ; boolean
Trajectory.Missile.SuicideShortOfROT=false  ; boolean
Trajectory.Missile.SuicideAboveRange=-3.0   ; floating point value
Trajectory.Missile.VolatilityRange=0        ; floating point value
Trajectory.Missile.VolatilityPeriod=4       ; integer
```

```{hint}
- The trajectory can be affected by `Gravity`, so if `Trajectory.Missile.TurningSpeed` is too low, the missile will crash to the ground. If you are sure that you do not need it to be affected by it, you can set `Gravity=0` separately.
- If the value of `Trajectory.Missile.CruiseUnableRange` is too small, it may cause the projectile to be permanently stay in cruise mode.
```

#### Engrave trajectory

- Visually, like the thermal lance. Calling it 'trajectory' may not be appropriate. It does not read the settings on the weapon.
  - `Trajectory.Engrave.SourceCoord` controls the starting point of engraving line segment. Taking the target as the coordinate center. Specifically, it will start from the firing position when set to 0,0 . The height of the point will always at ground level, unless the target is in the air.
  - `Trajectory.Engrave.TargetCoord` controls the end point of engraving line segment. If `LifeDuration` is set to a positive number, it is only used for direction calculation. Taking the target as the coordinate center. The height of the point will always at ground level, unless the target is in the air.
  - `Trajectory.Engrave.AttachToTarget` controls whether the center position of the engrave laser will update with the target position.
  - `Trajectory.Engrave.UpdateDirection` controls whether the engrave laser updates the direction with the firer and target position.

In `rulesmd.ini`:
```ini
Trajectory.Engrave.SourceCoord=0,0         ; integer - Forward,Lateral
Trajectory.Engrave.TargetCoord=0,0         ; integer - Forward,Lateral
Trajectory.Engrave.AttachToTarget=false    ; boolean
Trajectory.Engrave.UpdateDirection=false   ; boolean
```

```{note}
- It's best not to let it be intercepted.
- In this type, the `IsLaser` of the weapon will continuously connect the firing position of the firer and the position of the bullet. Similarly, the laser will be removed after the duration defined by `LaserDuration`.
```

```{hint}
- Directly using the laser drawing in `Trajectory=Engrave` with `PassDetonateWarhead` is more cost-effective than using `DisperseWeapons`. If you need the laser to be blocked by the Fire Storm Wall, you can try using the latter.
- The default value of `PeacefulVanish` will be changed when using this type of trajectory.
```

#### Parabola trajectory

- As the name says, this is a completely reset `Arcing` with different enhanced functions.
  - `Trajectory.Parabola.OpenFireMode` controls how should the projectile be launched. This has the following 6 modes.
    - Speed - Automatic calculation mode with fixed horizontal velocity, using `Trajectory.Speed` and target coordinates as calculation conditions.
    - Height - Automatic calculation mode with fixed maximum height, useing `Trajectory.Parabola.ThrowHeight` and target coordinates as calculation conditions, i.e. the detonation time of the projectile is relatively fixed.
    - Angle - Automatic calculation mode with fixed fire angle, useing `Trajectory.Parabola.LaunchAngle` and target coordinates as calculation conditions.
    - SpeedAndHeight - Fixed horizontal velocity and maximum height mode, using `Trajectory.Speed` and `Trajectory.Parabola.ThrowHeight` as calculation conditions, i.e. the trajectory will only undergo altitude changes with the height of the target.
    - HeightAndAngle - Fixed maximum height and fire angle mode, using `Trajectory.Parabola.ThrowHeight` and `Trajectory.Parabola.LaunchAngle` as calculation conditions, i.e. the trajectory will change horizontally with the height of the target.
    - SpeedAndAngle - Fixed horizontal velocity and fire angle mode, using `Trajectory.Speed` and `Trajectory.Parabola.LaunchAngle` as calculation conditions, i.e. the trajectory will be permanently fixed.
  - `Trajectory.Parabola.ThrowHeight` controls the maximum height of the projectile and is only used for modes `Height`, `SpeedAndHeight`, or `HeightAndAngle`. The specific height will be determined by taking the larger of the launch height and the target height then increasing this value. Non positive numbers are not supported.
  - `Trajectory.Parabola.LaunchAngle` controls the fire angle of the projectile and is only used for modes `Angle`, `HeightAndAngle`, or `SpeedAndAngle`. Only supports -90.0 ~ 90.0 (Cannot use boundary values) in Mode `Angle` or `SpeedAndAngle`, and 0.0 ~ 90.0 (Cannot use boundary values) in Mode `HeightAndAngle`.
  - `Trajectory.Parabola.DetonationAngle` controls when the angle between the projectile in the current velocity direction and the horizontal plane is less than this value, it will detonate prematurely. Taking effect when the value is at -90.0 ~ 90.0 (Cannot use boundary values).
  - `Trajectory.Parabola.BounceTimes` controls how many times can it bounce back when the projectile hits the ground or cliff. Be aware that excessive projectile speed may cause abnormal operation.
    - `Trajectory.Parabola.BounceOnTarget` controls the projectile can bounce on which cells or technos.
    - `Trajectory.Parabola.BounceOnHouses` controls the projectile can bounce on whose technos.
    - `Trajectory.Parabola.BounceDetonate` controls whether it detonates the warhead once extra during each bounce.
    - `Trajectory.Parabola.BounceAttenuation` controls the attenuation coefficient of projectile bounce damage, that is, how many times the next damage after each bounce is the damage just caused. This will also affect the damage of the final detonation.
    - `Trajectory.Parabola.BounceCoefficient` controls the attenuation coefficient of projectile bounce elasticity, that is, how many times the speed after each bounce is the speed before bouncing.

In `rulesmd.ini`:
```ini
Trajectory.Parabola.OpenFireMode=Speed     ; ParabolaFireMode value enumeration (Speed|Height|Angle|SpeedAndHeight|HeightAndAngle|SpeedAndAngle)
Trajectory.Parabola.ThrowHeight=600        ; integer
Trajectory.Parabola.LaunchAngle=30         ; floating point value
Trajectory.Parabola.DetonationAngle=-90.0  ; floating point value
Trajectory.Parabola.BounceTimes=0          ; integer
Trajectory.Parabola.BounceOnTarget=land    ; List of Affected Target Enumeration (none|land|water|empty|infantry|units|buildings|all)
Trajectory.Parabola.BounceOnHouses=all     ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|all)
Trajectory.Parabola.BounceDetonate=false   ; boolean
Trajectory.Parabola.BounceAttenuation=0.8  ; floating point value
Trajectory.Parabola.BounceCoefficient=0.8  ; floating point value
```

```{note}
- If `Trajectory.Parabola.OpenFireMode=Angle`, the performance consumption is high, and may have no solution. It is not recommended to enable `SubjectToCliffs` or enable `AA` with a smaller `MinimumRange` when using this mode.
```

```{hint}
- Be aware that `Trajectory.DetonationDistance` do not conflict with `Trajectory.Parabola.BounceTimes` and will take effect simultaneously. So if you want to explode the bullet only after the times of bounces is exhausted, you should set `Trajectory.DetonationDistance` to a non positive value.
```

#### Tracing trajectory

- A trajectory that can keep following the target and only detonate when its survival time is exhausted.
  - `Trajectory.Tracing.TraceMode` controls how should the projectile trace the target. This is used to calculate coordinate axis of `Trajectory.Tracing.AttachCoord` located on the tracking target. The H axis is not affected by the tilt and deflection of the tracking target, and always faces directly above. This has the following 6 modes.
    - Connection - Line vector. Take the horizontal component of the vector between the launch position and the target position as the F axis.
    - Global - Map direction. Take the lower right side of the map as the F axis.
    - Body - Follow the body. The F axis is the body orientation of the tracking target.
    - Turret - Follow the turret. The F axis is the turret orientation of the tracking target.
    - RotateCW - Rotate clockwise. Rotate clockwise around the H axis with the resultant offset in the FL direction as the radius.
    - RotateCCW - Rotate counterclockwise. Rotate counterclockwise around the H axis with the resultant offset in the FL direction as the radius.
  - `Trajectory.Tracing.TrackTarget` controls whether the target tracked by the projectile is the target of the projectile. Otherwise, it will trace the firer, and at the same time, the projectile will detonate if the firer dies.
  - `Trajectory.Tracing.CreateAtTarget` controls whether the projectile is directly generated at the target position.
  - `Trajectory.Tracing.StableRotation` controls whether the projectile will automatically rotate at the same angle interval when `Trajectory.Tracing.TraceMode` is `RotateCW` or `RotateCCW`.
  - `Trajectory.Tracing.CreateCoord` controls the generate position. Not related to `Trajectory.Tracing.TraceMode`.
  - `Trajectory.Tracing.AttachCoord` controls the tracing position on its target, use `Trajectory.Tracing.TraceMode` determines the specific location.
  - `Trajectory.Tracing.ChasableDistance` controls the maximum distance between the target's center of the projectile pursuing and the firer's center, the distance will not exceed this value. When the firer dies, if it is a positive number, it will peacefully vanish. And if it is a negative number, the projectile will explode. When it is zero, the weapon's range will be used and considered a positive number.

In `rulesmd.ini`:
```ini
Trajectory.Tracing.TraceMode=Connection  ; TraceMode value enumeration (Connection|Global|Body|Turret|RotateCW|RotateCCW)
Trajectory.Tracing.TrackTarget=true      ; boolean
Trajectory.Tracing.CreateAtTarget=false  ; boolean
Trajectory.Tracing.StableRotation=false  ; boolean
Trajectory.Tracing.CreateCoord=0,0,0     ; integer - Forward,Lateral,Height
Trajectory.Tracing.AttachCoord=0,0,0     ; integer - Forward,Lateral,Height
Trajectory.Tracing.ChasableDistance=0    ; floating point value
```

```{note}
- `Trajectory.Tracing.StableRotation` need to cooperate with `CreateCapacity` records to take effect.
- In this type, the `IsLaser` of the weapon will continuously connect the firing position of the firer and the position of the bullet. Similarly, the laser will be removed after the duration defined by `LaserDuration`.
```

```{note}
- `Trajectory.Tracing.StableRotation` need to cooperate with `CreateCapacity` records to take effect.
- In this type, the `IsLaser` of the weapon will continuously connect the firing position of the firer and the position of the bullet. Similarly, the laser will be removed after the duration defined by `LaserDuration`.
```

#### Trajectory demo

````{dropdown} Click to show

  - The referenced images, weapons, and warheads should be supplemented by yourself.

  ```{note}
  - It is recommended to start reading from the first one, as some of the content may have already been explained in previous cases.
  - Regarding the name: `SOMEPROJECTILEXX` corresponds to its image `SOMEIMAGEXX`, its weapon `SOMEWEAPONXX` and its warhead `SOMEWARHEADXX` (Can be the same as the warhead of the weapon, please determine according to the actual situation).
  ```

  ---

  ![Trajectory-Demo-A](_static/images/Trajectory-demo-A.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEA1]
  AA=no
  AG=yes
  ; Same as vanilla, when the distance reaches or exceeds the weapon's `Range`,
  ; the deviation distance will reach the setting here
  Inaccurate=yes
  FlakScatter=yes
  BallisticScatter.Min=0
  BallisticScatter.Max=0.5
  SubjectToCliffs=yes
  SubjectToElevation=yes
  SubjectToWalls=yes
  SubjectToBuildings=yes
  ; Enable units to automatically select suitable terrain height for firing,
  ; avoiding bullet passing through the ground
  SubjectToGround=yes
  Image=SOMEIMAGEA1
  Trajectory=Straight
  Trajectory.DetonationDistance=0
  ; Ensure that inaccurate take effect normally without snapping to the target
  Trajectory.TargetSnapDistance=0
  ; Supporting ultra-high projectile speeds
  Trajectory.Speed=400.0
  ```

  ---

  ![Trajectory-Demo-B](_static/images/Trajectory-demo-B.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEB1]
  AA=no
  AG=yes
  SubjectToCliffs=yes
  SubjectToElevation=no
  SubjectToWalls=yes
  SubjectToBuildings=yes
  ; Just need to perform a terrain height check on the main weapon's projectile,
  ; and the unit will automatically find the suitable terrain height for firing
  SubjectToGround=yes
  ; Invisible images can be used
  Image=SOMEIMAGEB1
  Trajectory=Missile
  Trajectory.Missile.LaunchSpeed=0
  Trajectory.Missile.Acceleration=0
  Trajectory.Missile.TurningSpeed=0
  Trajectory.Missile.LockDirection=yes
  ; After the launch is completed, it will be automatically destroyed,
  ; and an automatically set `PeacefulVanish=yes` is hidden here
  DisperseSuicide=yes
  ; Weapons that actually cause damage
  DisperseWeapons=SOMEWEAPONB2
  DisperseBursts=5
  DisperseCounts=1
  DisperseCycle=1
  Trajectory.Speed=0

  [SOMEPROJECTILEB2]
  AA=no
  AG=yes
  SubjectToCliffs=yes
  SubjectToElevation=no
  SubjectToWalls=yes
  SubjectToBuildings=yes
  Image=SOMEIMAGEB2
  Trajectory=Straight
  ApplyRangeModifiers=yes
  ; Rotate the fire angle within a range of half the angle on each side
  Trajectory.RotateCoord=15
  Trajectory.MirrorCoord=no
  ; Aiming at the position behind the target
  Trajectory.DetonationDistance=-0.5
  Trajectory.TargetSnapDistance=0
  ; Make the setting of 'aiming behind the target' effective
  Trajectory.Straight.PassThrough=yes
  ; This is necessary if you need to activate the original warhead of the weapon,
  ; if the damage, animation, etc. of the weapon's original warhead is useless,
  ; you can ignore this setting or explicitly set it as `yes`
  PeacefulVanish=no
  ; Due to the use of impact damage, recommend using `Damage=1` on weapon
  ProximityImpact=1
  ; If left blank, the warhead of the original weapon will be used
  ProximityWarhead=SOMEWARHEADB2
  ; If left blank, the damage of the original weapon will be used
  ProximityDamage=50
  ProximityRadius=0.4
  ; Not actually detonating the warhead, directly causing damage
  ProximityDirect=yes
  ; Vehicles and buildings will not trigger impact,
  ; but they will block projectiles on the route
  PassThroughVehicles=no
  PassThroughBuilding=no
  ; The farther the target is, the lower the damage
  DamageEdgeAttenuation=0.6
  Trajectory.Speed=300.0
  ```

  ---

  ![Trajectory-Demo-C](_static/images/Trajectory-demo-C.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEC1]
  AA=yes
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEC1
  Trajectory=Missile
  ; Launch towards the side
  Trajectory.Missile.PreAimCoord=0,200,250
  ; Avoid the influence of distance on the angle
  Trajectory.Missile.ReduceCoord=no
  ; The rotation angle is relatively large,
  ; and an automatically set `Trajectory.MirrorCoord=yes` is hidden here,
  ; so it is recommended that weapon's `Burst` be greater than or equal to 6
  Trajectory.RotateCoord=120
  ; The orientation of the rotation axis is the same as that of the unit,
  ; positive and negative values will affect the direction of rotation
  ; It will only rotate to one side with `Trajectory.MirrorCoord=yes`,
  ; half of the projectiles will be mirrored to the other side of the unit
  Trajectory.AxisOfRotation=-1,0,0
  Trajectory.Missile.LaunchSpeed=50
  Trajectory.Missile.Acceleration=10
  Trajectory.Missile.TurningSpeed=20
  ; After losing the original target, a new target will be searched
  RetargetRadius=4
  Trajectory.Speed=250.0
  ```

  ---

  ![Trajectory-Demo-D](_static/images/Trajectory-demo-D.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILED1]
  AA=no
  AG=yes
  Inaccurate=yes
  FlakScatter=yes
  BallisticScatter.Min=0.8
  BallisticScatter.Max=1.2
  SubjectToCliffs=yes
  SubjectToElevation=no
  SubjectToWalls=yes
  SubjectToBuildings=yes
  Image=SOMEIMAGED1
  Trajectory=Straight
  ApplyRangeModifiers=yes
  ; The projectile flies to a fixed length position and detonates,
  ; the corresponding weapon's `Range` here is 4.5
  Trajectory.DetonationDistance=4.7
  Trajectory.TargetSnapDistance=0
  Trajectory.Straight.PassThrough=yes
  ; Damage all targets along the way
  ProximityImpact=-1
  ProximityWarhead=SOMEWARHEADD1
  ProximityDamage=40
  ProximityRadius=0.8
  ProximityDirect=yes
  ; It can also cause damage to friendly forces,
  ; and you can also use it in conjunction with allies damage multiplier
  ProximityAllies=yes
  PassThroughVehicles=no
  PassThroughBuilding=no
  ; The projectile is 'hovering' at a height of 75 leptons over the ground
  Trajectory.Straight.ConfineAtHeight=75
  ; 'Hovering' only effective at low speeds
  Trajectory.Speed=60.0
  ```

  ---

  ![Trajectory-Demo-E](_static/images/Trajectory-demo-E.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEE1]
  AA=no
  AG=yes
  Inaccurate=yes
  FlakScatter=yes
  BallisticScatter.Min=0.25
  BallisticScatter.Max=0.75
  SubjectToCliffs=yes
  SubjectToElevation=no
  SubjectToWalls=yes
  SubjectToBuildings=yes
  SubjectToGround=yes
  Image=SOMEIMAGEE1
  Trajectory=Straight
  ApplyRangeModifiers=yes
  ; The corresponding weapon's `Range` here is 6.5
  Trajectory.DetonationDistance=6.7
  Trajectory.TargetSnapDistance=0
  Trajectory.Straight.PassThrough=yes
  PeacefulVanish=no
  ; The projectile will detonate after triggering impact three times
  ProximityImpact=3
  ProximityWarhead=SOMEWARHEADE1
  ProximityDamage=40
  ProximityRadius=0.4
  ProximityDirect=yes
  PassThroughBuilding=no
  DamageEdgeAttenuation=0.75
  Trajectory.Speed=300.0
  ```

  ---

  ![Trajectory-Demo-F](_static/images/Trajectory-demo-F.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEF1]
  AA=no
  AG=yes
  Inaccurate=yes
  FlakScatter=yes
  BallisticScatter.Min=0
  BallisticScatter.Max=1
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEF1
  Trajectory=Straight
  ApplyRangeModifiers=yes
  ; The corresponding weapon's `Range` here is 12
  Trajectory.DetonationDistance=12.5
  Trajectory.TargetSnapDistance=0
  Trajectory.Straight.PassThrough=yes
  ; This involves detonating the projectile at regular intervals,
  ; and if the target is within the range of multiple warheads,
  ; it will cause multiple damages to the target
  PassDetonate=yes
  ; If left blank, the warhead of the original weapon will be used
  PassDetonateWarhead=SOMEWARHEADF1
  ; If left blank, the damage of the original weapon will be used
  PassDetonateDamage=60
  PassDetonateDelay=5
  PassDetonateInitialDelay=1
  ; Combination use allows projectiles to advance at a fixed horizontal speed,
  ; ignoring changes in height, and detonate the warhead at ground level
  ; This can make the horizontal distance between the detonated warheads the same
  PassDetonateLocal=yes
  Trajectory.Straight.ConfineAtHeight=32
  Trajectory.Speed=60.0
  ```

  ---

  ![Trajectory-Demo-G](_static/images/Trajectory-demo-G.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEG1]
  AA=yes
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEG1
  Trajectory=Missile
  ; An automatically set `Trajectory.Missile.PreAimCoord=0,0,0` is hidden here,
  ; this can make the missile launch directly towards the target like a shell
  Trajectory.Missile.LaunchSpeed=50
  Trajectory.Missile.Acceleration=50
  Trajectory.Missile.TurningSpeed=30
  RetargetRadius=2.5
  Trajectory.Speed=150.0
  ; This can eliminate the influence of gravity on missiles
  Gravity=0
  ```

  ---

  ![Trajectory-Demo-I](_static/images/Trajectory-demo-I.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEI1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEI1
  Trajectory=Missile
  ; A ballistic missile with a unique trajectory
  Trajectory.Missile.UniqueCurve=yes
  ```

  ---

  ![Trajectory-Demo-M](_static/images/Trajectory-demo-M.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEM1]
  AA=yes
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEM1
  Trajectory=Missile
  ; Different from the rotational speed in the direction of motion,
  ; it is the rotational speed in the direction of facing
  Trajectory.BulletROT=6
  ; The direction facing is the direction of the target
  Trajectory.BulletFacing=Target
  ; Vertically launched missile
  Trajectory.Missile.PreAimCoord=0,0,360
  Trajectory.Missile.ReduceCoord=no
  Trajectory.Missile.LaunchSpeed=20
  Trajectory.Missile.Acceleration=12
  RetargetRadius=5
  Trajectory.Speed=200.0
  ```

  ---

  ![Trajectory-Demo-N](_static/images/Trajectory-demo-N.gif)

  - The assets of the case come from mod [*Light Cone*](https://www.moddb.com/mods/lightcone).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEN1]
  AA=no
  AG=yes
  ; Cannot pass through a cliff even if encounter it halfway
  SubjectToCliffs=yes
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEN1
  Trajectory=Engrave
  PassDetonate=yes
  PassDetonateDelay=2
  ; The coordinates were set to default and stop after 75 frames
  LifeDuration=75
  Trajectory.Speed=40.0
  ```

  ---

  ![Trajectory-Demo-O](_static/images/Trajectory-demo-O.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEO1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  Image=SOMEIMAGEO1
  Trajectory=Parabola
  ; Combined use to achieve horizontal firing effect
  Trajectory.Parabola.OpenFireMode=Height
  Trajectory.Parabola.ThrowHeight=1
  PeacefulVanish=no
  DisperseSuicide=yes
  DisperseWeapons=SOMEWEAPONO2
  DisperseBursts=12
  DisperseCounts=1
  DisperseCycle=1
  ; Trigger disperse weapons only when about to detonate
  DisperseEffectiveRange=-1
  ; Low gravity can prevent trajectory from being too straight
  Gravity=3.0

  [SOMEPROJECTILEO2]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEO2
  Trajectory=Parabola
  Trajectory.DetonationDistance=0
  Trajectory.TargetSnapDistance=0
  ; Using a relatively fixed trajectory
  Trajectory.Parabola.OpenFireMode=SpeedAndAngle
  Trajectory.Parabola.LaunchAngle=60
  ; The projectile can bounce an additional three times
  Trajectory.Parabola.BounceTimes=3
  Trajectory.Parabola.BounceOnTarget=all
  ; Each bounce will trigger an additional warhead of the weapon
  Trajectory.Parabola.BounceDetonate=yes
  ; After bouncing, the damage caused next time will be 0.9 times that of this time
  Trajectory.Parabola.BounceAttenuation=0.9
  ; After bouncing, the velocity next time will be 0.9 times that of this time
  Trajectory.Parabola.BounceCoefficient=0.9
  ; Due to the existence of target deviation,
  ; the actual detonation position and target position may be different,
  ; and a huge offset value can offset the impact of errors
  Trajectory.OffsetCoord=100000,0,0
  ; Each weapon rotates 30 degrees
  Trajectory.RotateCoord=330
  Trajectory.MirrorCoord=no
  Trajectory.Speed=40.0
  Gravity=8.0
  ```

  ---

  ![Trajectory-Demo-P](_static/images/Trajectory-demo-P.gif)

  - The assets of the case come from mod [*Mental Omega*](https://www.mentalomega.com).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEP1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  Image=SOMEIMAGEP1
  Trajectory=Parabola
  Trajectory.DetonationDistance=-1
  Trajectory.TargetSnapDistance=0
  Trajectory.Parabola.OpenFireMode=Angle
  ; Similar to the angle of the unit's barrel
  Trajectory.Parabola.LaunchAngle=65.0
  ; Ignite at the highest point
  Trajectory.Parabola.DetonationAngle=0
  DisperseWeapons=SOMEWEAPONP2
  DisperseBursts=3
  DisperseCounts=1
  DisperseCycle=1
  DisperseEffectiveRange=-1
  ; Disperse weapon will search for enemies on its own,
  ; and the range will be determined by disperse weapon's `Range`,
  ; `SOMEWEAPONP2`'s `Range` here is 2
  DisperseRetarget=yes

  [SOMEPROJECTILEP2]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEP2
  Trajectory=Parabola
  Trajectory.DetonationDistance=0.2
  Trajectory.TargetSnapDistance=0.2
  ; Combined use to achieve horizontal firing effect
  Trajectory.Parabola.OpenFireMode=Angle
  Trajectory.Parabola.LaunchAngle=0.0
  ```

  ---

  ![Trajectory-Demo-R](_static/images/Trajectory-demo-R.gif)

  - The assets of the case come from mod [*Mental Omega*](https://www.mentalomega.com).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILER1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGER1
  Trajectory=Bombard
  ; Free fall from a high altitude,
  ; an automatically set `Trajectory.Bombard.FreeFallOnTarget=yes` is hidden here
  Trajectory.Bombard.Height=12000.0
  ; Skip the rising phase
  Trajectory.Bombard.NoLaunch=yes
  ; It should still retain its ability to inflict damage,
  ; because the projectile that actually causes damage is still itself
  PeacefulVanish=no
  ; Similarly, it should not self destruct after firing the weapon
  DisperseSuicide=no
  ; Disperse weapon uses `Inviso` projectile can provide a landing point prompt
  DisperseWeapons=SOMEWEAPONR2
  DisperseBursts=1
  DisperseCounts=1
  DisperseCycle=1
  ; Make the projectile fall faster
  Gravity=15.0
  ```

  ---

  ![Trajectory-Demo-S](_static/images/Trajectory-demo-S.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILES1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGES1
  Trajectory=Tracing
  Trajectory.Tracing.TraceMode=RotateCW
  ; Projectiles will maintain the same angles between each other
  Trajectory.Tracing.StableRotation=yes
  ; Rotate around the launcher itself
  Trajectory.Tracing.TrackTarget=no
  ; Rotate with a radius of 520 leptons on a plane 200 leptons below the launcher
  Trajectory.Tracing.AttachCoord=520,0,-200
  ; Unlimited duration
  LifeDuration=-1
  ; But if there is no target, it will disappear after 30 frames
  NoTargetLifeTime=30
  ; Up to 3 can be generated
  CreateCapacity=3
  Trajectory.BulletROT=3
  Trajectory.BulletFacing=Target
  ; Facing only supports rotation on the horizontal plane
  Trajectory.BulletFacingOnPlane=yes
  PeacefulVanish=yes
  ; Projectile will synchronize with the target of the launcher
  Synchronize=yes
  ; Launch the disperse weapon from a position of 100 leptons in front of it
  DisperseCoord=100,0,0
  ; Launch the disperse weapon based on projectile position
  DisperseFromFirer=no
  DisperseWeapons=SOMEWEAPONS2
  DisperseBursts=2
  DisperseCounts=-1
  DisperseDelays=40
  DisperseCycle=1
  DisperseRetarget=yes
  ; Each group of weapons should have at least one weapon that does not retarget,
  ; and directly attacks the original target
  DisperseTendency=yes
  ; When the projectile is not facing the target, the disperse weapon cannot be fired
  DisperseFaceCheck=yes
  ; When the projectile has no target or the target is beyond the weapon's `Range`,
  ; it will temporarily stop firing
  DisperseForceFire=no
  Trajectory.Speed=30.0

  [SOMEPROJECTILES2]
  AA=yes
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGES2
  Trajectory=Missile
  Trajectory.Missile.PreAimCoord=0,0,-50
  Trajectory.Missile.ReduceCoord=no
  Trajectory.Missile.LaunchSpeed=50
  Trajectory.Missile.Acceleration=5
  Trajectory.Missile.TurningSpeed=12
  Trajectory.Missile.RetargetRadius=2.5
  ; The missile will have a cruising phase
  Trajectory.Missile.CruiseEnable=yes
  ; When the horizontal distance from the target is below this value,
  ; the missile will turn towards the target
  Trajectory.Missile.CruiseUnableRange=3.0
  ; The missile will try to maintain at this altitude during the cruise phase
  Trajectory.Missile.CruiseAltitude=450
  ; The cruise altitude will change with the terrain height
  Trajectory.Missile.CruiseAlongLevel=yes
  Trajectory.Speed=90.0
  ```

  ---

  ![Trajectory-Demo-T](_static/images/Trajectory-demo-T.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILET1]
  AA=yes
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGET1
  Trajectory=Tracing
  Trajectory.Tracing.TraceMode=RotateCCW
  Trajectory.Tracing.StableRotation=yes
  Trajectory.Tracing.AttachCoord=640,0,500
  ; The projectile can only pursue targets within 10 cells from the launcher
  Trajectory.Tracing.ChasableDistance=10
  Synchronize=yes
  LifeDuration=-1
  NoTargetLifeTime=0
  CreateCapacity=5
  Trajectory.BulletFacing=Target
  PeacefulVanish=yes
  DisperseCoord=100,0,0
  DisperseFromFirer=no
  DisperseWeapons=SOMEWEAPONT2
  DisperseBursts=1
  DisperseCounts=-1
  DisperseDelays=1
  DisperseInitialDelay=50
  DisperseCycle=-1
  DisperseForceFire=no
  Trajectory.Speed=45.0
  ```

  ---

  ![Trajectory-Demo-U](_static/images/Trajectory-demo-U.gif)

  - The assets of the case come from mod [*Source Deity*](https://www.moddb.com/mods/source-deity).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEU1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  SubjectToGround=yes
  Image=SOMEIMAGEU1
  Trajectory=Missile
  Trajectory.Missile.LaunchSpeed=0
  Trajectory.Missile.Acceleration=0
  Trajectory.Missile.TurningSpeed=0
  DisperseSuicide=yes
  DisperseWeapons=SOMEWEAPONU2,SOMEWEAPONU3,SOMEWEAPONU4
  DisperseBursts=1
  DisperseCounts=1
  DisperseCycle=1
  Trajectory.Speed=0

  [SOMEPROJECTILEU2]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  ; If there is no suitable warhead animation,
  ; using invisible projectile image with laser trails is also a good choice
  Image=SOMEIMAGEU2
  Trajectory=Engrave
  PassDetonate=yes
  PassDetonateDelay=2
  Trajectory.Engrave.SourceCoord=0,600
  Trajectory.Engrave.TargetCoord=0,-600
  ; Use the recorded launch location
  UseDisperseCoord=yes
  ; When the orientation of the launcher changes significantly,
  ; it will directly destroy the projectile
  Trajectory.AllowFirerTurning=no
  ; The calculation of coordinates will be updated with the target position
  Trajectory.Engrave.AttachToTarget=yes
  ; The calculation of direction will be updated with the target position
  Trajectory.Engrave.UpdateDirection=yes
  Trajectory.Speed=40.0

  [SOMEPROJECTILEU3]:[SOMEPROJECTILEU2]
  Trajectory.Engrave.SourceCoord=300,520
  Trajectory.Engrave.TargetCoord=-300,-520

  [SOMEPROJECTILEU4]:[SOMEPROJECTILEU2]
  Trajectory.Engrave.SourceCoord=-300,520
  Trajectory.Engrave.TargetCoord=300,-520
  ```

  ---

  ![Trajectory-Demo-V](_static/images/Trajectory-demo-V.gif)

  - The assets of the case come from mod [*Source Deity*](https://www.moddb.com/mods/source-deity).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEV1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  SubjectToGround=yes
  Image=SOMEIMAGEV1
  Trajectory=Missile
  Trajectory.Missile.LaunchSpeed=0
  Trajectory.Missile.Acceleration=0
  Trajectory.Missile.TurningSpeed=0
  DisperseSuicide=yes
  DisperseWeapons=SOMEWEAPONV2,SOMEWEAPONV3,SOMEWEAPONV4
  DisperseBursts=1
  DisperseCounts=1
  DisperseCycle=1
  Trajectory.Speed=0

  [SOMEPROJECTILEV2]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=yes
  SubjectToWalls=no
  Image=SOMEIMAGEV2
  Trajectory=Engrave
  Trajectory.Engrave.SourceCoord=0,400
  Trajectory.Engrave.TargetCoord=0,0
  UseDisperseCoord=yes
  Trajectory.AllowFirerTurning=no
  Trajectory.Engrave.AttachToTarget=yes
  Trajectory.Engrave.UpdateDirection=yes
  Trajectory.Speed=10.0

  [SOMEPROJECTILEV3]:[SOMEPROJECTILEV2]
  Trajectory.Engrave.SourceCoord=0,-400

  [SOMEPROJECTILEV4]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  SubjectToGround=no
  Image=SOMEIMAGEV4
  Trajectory=Tracing
  LifeDuration=80
  NoTargetLifeTime=0
  UseDisperseCoord=yes
  PeacefulVanish=yes
  Trajectory.AllowFirerTurning=no
  ; Here, the corresponding `SOMEWEAPONV5` is the thick laser,
  ; and `SOMEWEAPONV6` is the final weapon fired
  DisperseWeapons=SOMEWEAPONV5,SOMEWEAPONV6
  DisperseBursts=1
  DisperseCounts=10,1
  DisperseDelays=1
  DisperseInitialDelay=40
  DisperseCycle=1
  ; The disperse weapons will be fired one by one in sequence
  DisperseSeparate=yes
  DisperseSuicide=yes
  ; Generate projectile directly at the target location
  Trajectory.Tracing.CreateAtTarget=yes
  Trajectory.Tracing.ChasableDistance=15
  Trajectory.Speed=10000.0
  ```

  ---

  ![Trajectory-Demo-W](_static/images/Trajectory-demo-W.gif)

  - The assets of the case come from an unreleased mod by [jingliujiang](https://github.com/jingliujiang).

  In `rulesmd.ini`:
  ```ini
  [SOMEPROJECTILEW1]
  AA=no
  AG=yes
  SubjectToCliffs=no
  SubjectToElevation=no
  SubjectToWalls=no
  Image=SOMEIMAGEW1
  Trajectory=Tracing
  LifeDuration=210
  NoTargetLifeTime=30
  Synchronize=yes
  Trajectory.Tracing.CreateCoord=150,0,0
  PassDetonate=yes
  PassDetonateWarhead=SOMEWARHEADW2
  PassDetonateDamage=40
  PassDetonateDelay=5
  PassDetonateInitialDelay=1
  DisperseWeapons=SOMEWEAPONW2
  DisperseBursts=3
  DisperseCounts=-1
  DisperseDelays=30
  DisperseInitialDelay=40
  DisperseCycle=1
  DisperseRetarget=yes
  ; Using the position of the projectile to search for enemies
  DisperseLocation=yes
  DisperseFromFirer=no
  DisperseForceFire=no
  Trajectory.Speed=20.0
  ```

````

### Projectiles blocked by land or water

- It is now possible to make projectiles consider either land or water as obstacles that block their path by setting `SubjectTo(Land/Water)` to true, respectively. Weapons firing such projectiles will consider targets blocked by such obstacles as out of range and will attempt to reposition themselves so they can fire without being blocked by the said obstacles before firing and if `SubjectTo(Land/Water).Detonate` is set to true, the projectiles will detonate if they somehow manage to collide with the said obstacles.
  - `Level=true` projectiles detonate on tiles belonging to non-water tilesets by default, but will not consider such tiles as true obstacles. This behaviour can be overridden by setting these keys.
- As for `SubjectToGround`, if set it to true ,it will predict the height of the connecting straight line from the bullet's source coordinates to target coordinates. If the predicted height is lower than the ground height of the current predicted position, the firer will also consider targets blocked by such obstacles as out of range and will attempt to reposition themselves. Due to technical reasons, this feature will not be effective for the Air Force and buildings. Technos attacking in `OpenTopped=true` vehicles will not be affected either.

In `rulesmd.ini`:
```ini
[SOMEPROJECTILE]              ; Projectile
SubjectToLand=                ; boolean
SubjectToLand.Detonate=true   ; boolean
SubjectToWater=               ; boolean
SubjectToWater.Detonate=true  ; boolean
SubjectToGround=false         ; boolean
```

### Return weapon

- It is now possible to make another weapon & projectile go off from a detonated projectile (in somewhat similar manner to `AirburstWeapon` or `ShrapnelWeapon`) straight back to the firer by setting `ReturnWeapon`. If the firer perishes before the initial projectile detonates, `ReturnWeapon` is not fired off.
  - `ReturnWeapon.ApplyFirepowerMult` determines whether or not the auxiliary weapon's damage should multiply the firer's firepower multipliers.

In `rulesmd.ini`:
```ini
[CombatDamage]
ReturnWeapon.ApplyFirepowerMult=false   ; boolean

[SOMEPROJECTILE]                        ; Projectile
ReturnWeapon=                           ; WeaponType
ReturnWeapon.ApplyFirepowerMult=        ; boolean, default to [CombatDamage] -> ReturnWeapon.ApplyFirepowerMult
```

## Super Weapons

### AI Superweapon delay timer

- By default AI houses only process superweapon logic e.g checks if it can fire any superweapons firing them at randomized intervals of 106 to 112 game frames. This behaviour can now be customized by setting explicit delay, or disabling it entirely. Values of 0 and below disable the delay and cause AI houses to check superweapons on every game frame.

In `rulesmd.ini`:
```ini
[General]
AISuperWeaponDelay=  ; integer, game frames
```

### Aux technos and TechLevel requirement of superweapon

- `SW.AuxTechnos` specifies the auxiliary technos without which this super weapon cannot become available. The player has to own at least one techno of any of these types to get access to this super weapon.
- `SW.NegTechnos` specifies the negative auxiliary technos whose presence will cause the super weapon to become unavailable. This super weapon can become available only if the player does not own any techno of any of these types.
- `SW.TechLevel` specifies the TechLevel that the owner must not fall below in order to use this super weapon. The super weapon becomes available only if the player's TechLevel reaches that level.

In `rulesmd.ini`:
```ini
[SOMESW]        ; SuperWeaponType
SW.AuxTechnos=  ; List of TechnoTypes
SW.NegTechnos=  ; List of TechnoTypes
SW.TechLevel=0  ; integer
```

```{note}
`SW.TechLevel` does not treat `-1` as a special value. If you want to restrict a super weapon to be available only to AI players, please use `SW.AllowPlayer` and `SW.AllowAI`.
```

### Convert TechnoType

- Warheads can now change TechnoTypes of affected units to other Types in the same category (infantry to infantry, vehicles to vehicles, aircraft to aircraft).
  - `ConvertN.From` (where N is 0, 1, 2...) specifies which TechnoTypes are valid for conversion. This entry can have many types listed, meanging that many types will be converted at once. When no types are included, conversion will affect all valid targets.
  - `ConvertN.To` specifies the TechnoType which is the result of conversion.
  - `ConvertN.AffectsHouse` specifies whose units can be converted.
  - `Convert.From`, `Convert.To` and `Convert.AffectsHouse` (without numbers) are a valid alternative to `Convert0.From`, `Convert0.To` and `Convert0.AffectsHouse` if only one pair is specified.
  - Conversion affects *all* existing units of set TechnoTypes, this includes units in: transports, occupied buildings, buildings with `InfantryAbsorb=yes` or `UnitAbsorb=yes`, buildings with `Bunker=yes`.

In example, this superweapon would convert all owned and friendly `SOLDIERA` and `SOLDIERB` to `NEWSOLDIER`:
```ini
[ExampleSW]
Convert.From=SOLDIERA,SOLDIERB
Convert.To=NEWSOLDIER
Convert.AffectsHouse=team
```

In `rulesmd.ini`:
```ini
[SOMESW]                        ; SuperWeaponType
ConvertN.From=                  ; List of TechnoTypes
ConvertN.To=                    ; TechnoType
ConvertN.AffectsHouse=owner     ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
; where N = 0, 1, 2, ...
; or
Convert.From=                   ; List of TechnoTypes
Convert.To=                     ; TechnoType
Convert.AffectsHouse=owner      ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
```

```{warning}
This feature has the same limitations as [Ares' Type Conversion](https://ares-developers.github.io/Ares-docs/new/typeconversion.html). This feature does not support BuildingTypes.
```

```{warning}
This feature requires Ares 3.0 or higher to function! When Ares 3.0+ is not detected, not all properties of a unit may be updated.
```

### Customize SuperWeapon TabIndex

- You can now assign a Super Weapon's cameo to any sidebar tab using `TabIndex`.
  - Valid values are: 0 (buildings tab), 1 (arsenal tab), 2 (infantry tab), 3 (vehicle tab).

In `rulesmd.ini`:
```ini
[SOMESW]    ; SuperWeaponType
TabIndex=1  ; integer
```

### EMPulse settings

- It is possible to customize which weapon a building with `EMPulseCannon=true` fires when an associated `Type=EMPulse` superweapon (**only** if `EMPulse.TargetSelf=false` or omitted) is fired by setting `EMPulse.WeaponIndex`.
  - Note that if you fire another `Type=EMPulse` superweapon with different weapon index that the same building is capable of launching before the first weapon was fired, the latter superweapon's settings will take precedence.
  - Additionally, due to technical limitations the targeting constraints will always default to primary weapon's `Range/MinimumRange` unless `SW.RangeMinimum` / `SW.RangeMaximum` are explicitly set.
- Is is now also possible to have all other `Type=EMPulse` superweapons that can be fired by same buildings as current one be put on hold until first of the buildings currently set to fire goes off if the firing superweapon has `EMPulse.SuspendOthers=true`.

In `rulesmd.ini`:
```ini
[SOMESW]                     ; SuperWeaponType
EMPulse.WeaponIndex=0        ; integer, weapon slot index
EMPulse.SuspendOthers=false  ; boolean
```

```{note}
`Type=EMPulse` superweapon and any associated keys are [Ares features](https://ares-developers.github.io/Ares-docs/new/superweapons/types/empulse.html).
```

### LimboDelivery

- Superweapons can now deliver off-map buildings that act as if they were on the field.
  - `LimboDelivery.Types` is the list of BuildingTypes that will be created when the Superweapons fire. Superweapon `Type` and coordinates do not matter.
  - `LimboDelivery.IDs` is the list of numeric IDs that will be assigned to buildings. Necessary for LimboKill to work.

- Created buildings are not affected by any on-map threats. The only way to remove them from the game is by using a Superweapon with `LimboKill.IDs` set.
  - `LimboKill.AffectsHouse` sets which houses are affected by this feature.
  - `LimboKill.IDs` lists IDs that will be targeted. Buildings with these IDs will be removed from the game instantly.
  - `LimboKill.Counts` sets how many buildings of each type will be removed. Value from position matching the position from `LimboKill.IDs` is used if found, or no limitation if not found. If list is empty, there's no limitation for all types.

- Delivery can be made random with these optional tags. The game will randomly choose only a single building from the list for each roll chance provided.
  - `LimboDelivery.RollChances` lists chances of each "dice roll" happening. Valid values range from 0% (never happens) to 100% (always happens). Defaults to a single sure roll.
  - `LimboDelivery.RandomWeightsN` lists the weights for each "dice roll" that increase the probability of picking a specific building. Valid values are 0 (don't pick) and above (the higher value, the bigger the likelyhood). `RandomWeights` are a valid alias for `RandomWeights0`. If a roll attempt doesn't have weights specified, the last weights will be used.

```{note}
- This feature might not support every building flag. Flags that are confirmed to work correctly are listed below:
  - FactoryPlant
  - OrePurifier
  - SpySat
  - KeepAlive (Ares 3.0)
  - Prerequisite, PrerequisiteOverride, Prerequisite.List# (Ares 0.1), Prerequisite.Negative (Ares 0.1), GenericPrerequisites (Ares 0.1)
  - SuperWeapon, SuperWeapon2, SuperWeapons (Ares 0.9), SW.AuxBuildings (Ares 0.9), SW.NegBuildings (Ares 0.9)

- In order for this feature to work with AITriggerTypes conditions ("Owning house owns ???" and "Enemy house owns ???"), `LegalTarget` must be set to true.
```

In `rulesmd.ini`:
```ini
[SOMESW]                        ; SuperWeaponType
LimboDelivery.Types=            ; List of BuildingTypes
LimboDelivery.IDs=              ; List of numeric IDs, -1 cannot be used
LimboDelivery.RollChances=      ; List of percentages
LimboDelivery.RandomWeightsN=   ; List of integers
LimboKill.AffectsHouse=self     ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
LimboKill.IDs=                  ; List of numeric IDs
LimboKill.Counts=               ; List of integers
```

```{warning}
Remember that Limbo Delivered buildings don't exist physically! This means they should never have enabled machanics that require interaction with the game world (i.e. factories, cloning vats, service depots, helipads). They also **should have either `KeepAlive=no` set or be killable with LimboKill** - otherwise the game might never end.
```

### Linked superweapons

- Superweapons can now set a list of linked superweapons with `SW.Link`, which will be granted or set timers when the original superweapon is launched.
- `SW.Link.Grant` allow the linked superweapons to be added 1-time to the firer like the nuke crate if it's not presented.
- `SW.Link.Ready` specifies if superweapons timers should be set to readiness.
- `SW.Link.Reset` specifies if superweapons timers should be reset. Takes precedence over `SW.Link.Ready`.
  - For a granted superweapon, the other will be:
    1. Check `SW.Link.Reset` to see if it needs to be reset.
    2. If false, check `SW.Link.Ready` to see if it needs to be set to readiness.
    3. If false, whether it'll be ready or not is decided by the granted superweapon's `SW.InitialReady`.
- `Message.LinkedSWAcquired` will be displayed to the firer when at least 1 linked superweapon is acquired or has timer set.
- `EVA.LinkedSWAcquired` will be played to the firer when at least 1 linked superweapon is acquired or has timer set.
- These superweapons can be made random with these optional tags. The game will randomly choose only a single superweapon from the list for each roll chance provided.
  - `SW.Link.RollChances` lists chances of each "dice roll" happening. Valid values range from 0% (never happens) to 100% (always happens). Defaults to a single sure roll.
  - `SW.Link.RandomWeightsN` lists the weights for each "dice roll" that increase the probability of picking a specific superweapon. Valid values are 0 (don't pick) and above (the higher value, the bigger the likelyhood). `RandomWeights` are a valid alias for `RandomWeights0`. If a roll attempt doesn't have weights specified, the last weights will be used.

In `rulesmd.ini`:
```ini
[SOMESW]                     ; SuperWeaponType
SW.Link=                     ; List of SuperWeaponTypes
SW.Link.Grant=false          ; boolean
SW.Link.Ready=               ; boolean, default to SW.InitialReady for granted superweapons, false otherwise
SW.Link.Reset=false          ; boolean
SW.Link.RollChances=         ; List of percentages.
SW.Link.RandomWeightsN=      ; List of integers.
Message.LinkedSWAcquired=    ; CSF entry key
EVA.LinkedSWAcquired=        ; EVA entry
```

### Next

![image](_static/images/swnext.gif)
*Use of `SW.Next` to link multiple ChronoSphere and ChronoWarp superweapons into a chained SuperWeapon system in [Cylearun](https://www.moddb.com/mods/Cylearun)*

- Superweapons can now launch other superweapons at the same target. Launched types can be additionally randomized using the same rules as with LimboDelivery (see above).
  - `SW.Next.RealLaunch` controls whether the owner who fired the initial superweapon must own all listed superweapons and sufficient funds to support `Money.Amout`. Otherwise they will be launched forcibly.
  - `SW.Next.IgnoreInhibitors` ignores `SW.Inhibitors`/`SW.AnyInhibitor` of each superweapon, otherwise only non-inhibited superweapons are launched.
  - `SW.Next.IgnoreDesignators` ignores `SW.Designators` / `SW.AnyDesignator` respectively.
- These superweapons can be made random with these optional tags. The game will randomly choose only a single superweapon from the list for each roll chance provided.
  - `SW.Next.RollChances` lists chances of each "dice roll" happening. Valid values range from 0% (never happens) to 100% (always happens). Defaults to a single sure roll.
  - `SW.Next.RandomWeightsN` lists the weights for each "dice roll" that increase the probability of picking a specific superweapon. Valid values are 0 (don't pick) and above (the higher value, the bigger the likelyhood). `RandomWeights` are a valid alias for `RandomWeights0`. If a roll attempt doesn't have weights specified, the last weights will be used.

In `rulesmd.ini`:
```ini
[SOMESW]                        ; SuperWeaponType
SW.Next=                        ; List of SuperWeaponTypes
SW.Next.RealLaunch=true         ; boolean
SW.Next.IgnoreInhibitors=false  ; boolean
SW.Next.IgnoreDesignators=true  ; boolean
SW.Next.RollChances=            ; List of percentages.
SW.Next.RandomWeightsN=         ; List of integers.
```

### Recipient-specific message and EVA on superweapon activation

- Superweapons can now display messages and play EVA voices for specific recipient groups when activated.
  - `Message.Activated.Owner` and `EVA.Activated.Owner` are shown / played only for the player who activates the superweapon.
  - `Message.Activated.Allies` and `EVA.Activated.Allies` are shown / played only for allies of the player who activates the superweapon, excluding the activating player.
  - `Message.Activated.Enemies` and `EVA.Activated.Enemies` are shown / played only for enemies of the player who activates the superweapon.

In `rulesmd.ini`:
```ini
[SOMESW]                        ; SuperWeaponType
Message.Activated.Owner=        ; CSF entry key
Message.Activated.Allies=       ; CSF entry key
Message.Activated.Enemies=      ; CSF entry key

EVA.Activated.Owner=            ; EVA entry
EVA.Activated.Allies=           ; EVA entry
EVA.Activated.Enemies=          ; EVA entry
```

### Warhead or Weapon detonation at target cell

- Any superweapon can now detonate a Warhead or a weapon at superweapon's target cell.
  - If both `Detonate.Warhead` and `Detonate.Weapon` are set, latter takes precedence.
  - `Detonate.Warhead.Full` customizes whether or not the Warhead is detonated fully (as part of a dummy weapon) or simply deals area damage and applies Phobos' Warhead effects.
  - `Detonate.Damage`, if not set, defaults to weapon `Damage` for `Detonate.Weapon` and 0 for `Detonate.Warhead`.
  - Both the weapon and Warhead behave as if fired by whatever building fired the Superweapon. This respects controls like `SW.RangeMinimum/Maximum` (similar to Ares' GenericWarhead superweapon in this regard). If firing building could not be found, the house the Superweapon belonged to is still used to deal damage and apply Phobos-introduced Warhead effects.
  - If `Detonate.AtFirer` is set to true, the weapon or Warhead is detonated at the firing building instead of the superweapon's target cell. If there is no firer, no detonation will occur.

In `rulesmd.ini`:
```ini
[SOMESW]                    ; SuperWeaponType
Detonate.Warhead=           ; WarheadType
Detonate.Warhead.Full=true  ; boolean
Detonate.Weapon=            ; WeaponType
Detonate.Damage=            ; integer
Detonate.AtFirer=false      ; boolean
```

## Technos

### Aggressive attack move mission

- `AttackMove.Aggressive` allows your technos to attack the enemy's unarmed buildings more aggressively when in attack move mission (Ctrl+Shift).
- `AttackMove.UpdateTarget` allows your technos to automatically change and select a higher threat target when in attack move mission (Ctrl+Shift).

In `rulesmd.ini`:
```ini
[General]
AttackMove.Aggressive=false    ; boolean
AttackMove.UpdateTarget=false  ; boolean

[SOMETECHNO]                   ; TechnoType
AttackMove.Aggressive=         ; boolean, default to [General] -> AttackMove.Aggressive
AttackMove.UpdateTarget=       ; boolean, default to [General] -> AttackMove.UpdateTarget
```

### AI power budgeting

- `AI.Power` sets the base power used for technos (including installed upgrades) when the AI decides whether to build additional power plants.
- `AI.Power.AffectedByEnhancers` controls whether [power plant enhancers](#power-plant-enhancer) apply to that value.

```{note}
`AI.Power` follows each object's normal `Power` calculation and state rules. Current contributions come from owned, living objects, including buildings created by `LimboDelivery`, and update with normal power recalculation.
```

```{hint}
`AI.Power` does not change the actual power supply. For infantry, vehicles and aircraft, these settings require `[General] -> UnitPowerDrain=true`.
```

In `rulesmd.ini`:
```ini
[AI]
AI.Power.AffectedByEnhancers=true   ; boolean

[SOMETECHNO]                        ; TechnoType, including installed upgrades
AI.Power=                           ; integer, defaults to [TechnoType] -> Power
AI.Power.AffectedByEnhancers=       ; boolean, defaults to [AI] -> AI.Power.AffectedByEnhancers
```

### Aircraft spawner customizations

![image](_static/images/spawnrange-01.gif)
*Limited pursue range for spawns in [Fantasy ADVENTURE](https://www.moddb.com/mods/fantasy-adventure)*

- If `Spawner.LimitRange` is set, the spawned units will abort their pursuit if the enemy is out of the range of the largest weapon `Range` of a `Spawner=true` weapon of the spawner.
  - `Spawner.ExtraLimitRange` adds extra pursuit range on top of the weapon range.
- `Spawner.DelayFrames` can be used to set the minimum number of game frames in between each spawn ejecting from the spawner. By default this is 10 frames for launchers with `MissileSpawn=true` and 20 for everything else.
- If `Spawner.AttackImmediately` is set to true, spawned aircraft will assume attack mission immediately after being spawned instead of waiting for the remaining aircraft to spawn first.
- `Spawner.UseTurretFacing`, if set, makes spawned aircraft face the same way as turret does upon being created if the spawner has a turret.
- `Spawner.RecycleRange` defines the range (in cell) that the spawned is considered close enough to the spawner to be recycled.
- `Spawner.RecycleAnim` can be used to play an anim on the spawned location when it is recycled. If more than one animation is listed, a random one is selected.
- `Spawner.RecycleCoord` defines the relative position to the carrier that the spawned aircraft will head to.
  - `Spawner.RecycleOnTurret` defines if the FLH is relative to the turret rather than the body.

In `rulesmd.ini`:
```ini
[General]
Spawner.AttackImmediately=false    ; boolean
Spawner.UseTurretFacing=false      ; boolean
Spawner.RecycleRange=-1            ; floating point value, range in cells
Spawner.RecycleOnTurret=false      ; boolean

[SOMETECHNO]                       ; TechnoType
Spawner.LimitRange=false           ; boolean
Spawner.ExtraLimitRange=0          ; integer, range in cells
Spawner.DelayFrames=               ; integer, game frames
Spawner.AttackImmediately=         ; boolean, default to [General] -> Spawner.AttackImmediately
Spawner.UseTurretFacing=           ; boolean, default to [General] -> Spawner.UseTurretFacing
Spawner.RecycleRange=              ; floating point value, range in cells, default to [General] -> Spawner.RecycleRange
Spawner.RecycleAnim=               ; List of AnimationTypes
Spawner.RecycleCoord=0,0,0         ; integer - Forward,Lateral,Height
Spawner.RecycleOnTurret=           ; boolean, default to [General] -> Spawner.RecycleOnTurret
```

```{note}
If you set recycle FLH, it is best to set a recycle range of at least `0.5` at the same time. Otherwise, the spawner may not recycle correctly.
```

### Attack move - follow

- Now you can have some units following surrounding units when executing an attack move command. The follow behavior is equivalent to the behavior of follow command (`[Ctrl]+[Alt]`).
  - Use `AttackMove.Follow.IncludeAir` to determine whether the follower will follow an air unit.
  - Mind control units with `AttackMove.Follow.IfMindControlIsFull=true` set will follow if they reach the capacity.
- This feature should be useful for supportive units such as medics and repairers.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                                     ; TechnoType
AttackMove.Follow=false                          ; boolean
AttackMove.Follow.IncludeAir=false               ; boolean
AttackMove.Follow.IfMindControlIsFull=false      ; boolean
```

### Attack move - without weapon

- In vanilla, attack move command is not allowed to be given to units without weapons. Now you can disable this hardcoded behavior using `AttackMove.IgnoreWeaponCheck=true`.
  - Unarmed units cannot actually execute attack move commands. This feature is to prevent the attack move pointer from being disabled when you select unarmed units and other units at the same time.

In `rulesmd.ini`:
```ini
[General]
AttackMove.IgnoreWeaponCheck=false    ; boolean
```

### Attack non-threatening structures (Techno)

- You can now freely configure whether units can automatically target non-threatening structures.
  - `AutoTarget.NoThreatBuildings` affects player-controlled units, `AutoTargetAI.NoThreatBuildings` affects other units.

In `rulesmd.ini`:
```ini
[General]
AutoTarget.NoThreatBuildings=false      ; boolean
AutoTargetAI.NoThreatBuildings=true     ; boolean
```

### Automatic conversion based on ammo

- Units can now be converted into another unit by ammo count.
- `Ammo.AutoConvertMinimumAmount` determines the minimal number of ammo at which a unit converts automatically after the ammo update.
- `Ammo.AutoConvertMaximumAmount` determines the maximum number of ammo at which a unit converts automatically after the ammo update.
- `Ammo.AutoConvertType` specify the new techno after the conversion. This unit must be of the same type of the original (infantry -> infantry, vehicle -> vehicle or aircraft -> aircraft).
- Setting a negative number will disable the ammo count check, and when both checks are disabled, conversion will not occur.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                      ; TechnoType, before conversion
Ammo.AutoConvertMinimumAmount=-1  ; integer
Ammo.AutoConvertMaximumAmount=-1  ; integer
Ammo.AutoConvertType=             ; TechnoType, after conversion
```

```{warning}
This feature has the same limitations as [Ares' Type Conversion](https://ares-developers.github.io/Ares-docs/new/typeconversion.html). This feature does not support BuildingTypes.
```

```{warning}
This feature requires Ares 3.0 or higher to function! When Ares 3.0+ is not detected, not all properties of a unit may be updated.
```

### Automatic conversion based on health

- Units can now be converted into another unit by health percentage.
- `Convert.Health.AbovePercent` determines the minimal health percentage at which a unit converts automatically.
- `Convert.Health.BelowPercent` determines the maximum health percentage at which a unit converts automatically.
- `Convert.Health` specify the new techno after the conversion. This unit must be of the same type of the original (infantry -> infantry, vehicle -> vehicle or aircraft -> aircraft).
- Setting a negative number will disable the HP check, and when both checks are disabled, conversion will not occur.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                         ; TechnoType, before conversion
Convert.Health.AbovePercent=-1.0     ; floating point value, percents or absolute
Convert.Health.BelowPercent=-1.0     ; floating point value, percents or absolute
Convert.Health=                      ; TechnoType, after conversion
```

```{warning}
This feature has the same limitations as [Ares' Type Conversion](https://ares-developers.github.io/Ares-docs/new/typeconversion.html). This feature does not support BuildingTypes.
```

```{warning}
This feature requires Ares 3.0 or higher to function! When Ares 3.0+ is not detected, not all properties of a unit may be updated.
```

### Automatic passenger deletion

- Transports can erase passengers over time. Passengers are deleted in order of entering the transport, from first to last.
  - `PassengerDeletion.Rate` determines the interval in game frames that it takes to erase a single passenger.
    - If `PassengerDeletion.Rate.SizeMultiply` is set to true, this time interval is multiplied by the passenger's `Size`.
  - `PassengerDeletion.UseCostAsRate`, if set to true, changes the time interval for erasing a passenger to be based on the passenger's `Cost`. This does not factor in modifiers like `FactoryPlant`.
    - `PassengerDeletion.CostMultiplier` can be used to modify the cost-based time interval.
    - `PassengerDeletion.CostRateCap` can be used to set a cap to the cost-based time interval.
  - `PassengerDeletion.AllowedHouses` determines which houses passengers can belong to be eligible for deletion.
  - `PassengerDeletion.DontScore`, if set to true, makes it so that the deleted passengers are not counted as having been killed by the transport (no experience, not recorded towards owning house's score etc).
  - If `PassengerDeletion.Soylent` is set to true, an amount of credits is refunded to the owner of the transport. The exact amount refunded is determined by the passengers `Soylent`, or if not set, its `Cost` (this is affected by modifiers such as `FactoryPlant`).
    - `PassengerDeletion.SoylentMultiplier` is a direct multiplier applied to the refunded amount of credits.
    - `PassengerDeletion.SoylentAllowedHouses` determines which houses passengers can belong to be eligible for refunding.
    - `PassengerDeletion.DisplaySoylent` can be set to true to display the amount of credits refunded on the transport. `PassengerDeletion.DisplaySoylentToHouses` determines which houses can see this and `PassengerDeletion.DisplaySoylentOffset` can be used to adjust the display offset.
  - `PassengerDeletion.ReportSound` and `PassengerDeletion.Anim` can be used to specify a sound and animation to play when a passenger is erased, respectively. If more than one animation is listed, a random one is selected.
  - If `PassengerDeletion.UnderEMP` is set to true, the deletion will be processed when the transport is under EMP or deactivated.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                                    ; TechnoType
PassengerDeletion.Rate=0                        ; integer, game frames
PassengerDeletion.Rate.SizeMultiply=true        ; boolean
PassengerDeletion.UseCostAsRate=false           ; boolean
PassengerDeletion.CostMultiplier=1.0            ; floating point value, percents or absolute
PassengerDeletion.CostRateCap=                  ; integer, game frames
PassengerDeletion.AllowedHouses=all             ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
PassengerDeletion.DontScore=false               ; boolean
PassengerDeletion.Soylent=false                 ; boolean
PassengerDeletion.SoylentMultiplier=1.0         ; floating point value, percents or absolute
PassengerDeletion.SoylentAllowedHouses=enemies  ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
PassengerDeletion.DisplaySoylent=false          ; boolean
PassengerDeletion.DisplaySoylentToHouses=all    ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
PassengerDeletion.DisplaySoylentOffset=0,0      ; X,Y, pixels relative to default
PassengerDeletion.ReportSound=                  ; Sound entry
PassengerDeletion.Anim=                         ; List of AnimationTypes
PassengerDeletion.UnderEMP=false                ; boolean
```

### Automatic passenger owner change to match transport owner

- Transports with `Passengers.SyncOwner` set to true will have the owner of their passengers changed to match the transport if transport's owner changes.
  - On `OpenTopped=true` transports this will also disable checks that prevent target acquisition by passengers when the transport is temporarily mind controlled.
  - `Passengers.SyncOwner.RevertOnExit`, if set to true (which is the default), changes the passengers' owner back to whatever it was originally when they entered the transport when they are ejected.
  - Does not work on passengers acquired through use of `Abductor=true` weapon *(Ares feature)*.

In `rulesmd.ini`:
```ini
[General]
Passengers.SyncOwner=false              ; boolean
Passengers.SyncOwner.RevertOnExit=true  ; boolean

[SOMETECHNO]                            ; TechnoType
Passengers.SyncOwner=                   ; boolean, default to [General] -> Passengers.SyncOwner
Passengers.SyncOwner.RevertOnExit=      ; boolean, default to [General] -> Passengers.SyncOwner.RevertOnExit
```

### Automatically firing weapons

- You can now make TechnoType automatically fire its weapon(s) without having to scan for suitable targets by setting `AutoTargetOwnPosition`, on either its base cell (in which case the weapon that is used for force-firing is used) or itself (in which case normal targeting and weapon selection rules and are respected) depending on if `AutoTargetOwnPosition.Self` is set or not.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                            ; TechnoType
AutoTargetOwnPosition=false             ; boolean
AutoTargetOwnPosition.Self=false        ; boolean
```

```{note}
To make this logic work properly, you need to ensure that there is no flag like `CanPassiveAquire=false` set on units that prevents target scanning.
```

### Build limit group

- You can now make different technos share build limit in a group.
- `BuildLimitGroup.Types` determines the technos that'll be used for build limit conditions of the selected techno. Note that the limit won't be applied to technos in the list. To do this, you'll have to manually define the limit per techno.
- `BuildLimitGroup.Nums` determines the amount of technos that would reach the build limit. If using a single integer, it'll use the sum of all technos in the group to calculate build limit. If using a list of integers with the same size of `BuildLimitGroup.Types`, it'll calculate build limit per techno with value matching the position in `BuildLimitGroup.Types` is used for that type.
- `BuildLimitGroup.Factor` determines each of this techno instance will count as what value when calculating build limit.
  - This is only used by BuildLimitGroup. No other place will use it when counting owned objects, including `BuildLimitGroup.ExtraLimit`.
- `BuildLimitGroup.ContentIfAnyMatch` determines the rule of calculating build limit per techno. If set to true, build limit will be content if the amount of any techno in the group reaches its `BuildLimitGroup.Nums` value. If set to false, then it'll only be content if the amount of all technos in the group reached.
- `BuildLimitGroup.NotBuildableIfQueueMatch` determines the moment to stop the techno's production. If set to true, its production will be stopped once the condition is content by the sum of real technos and technos in production queue. If set to false, it'll only be stopped when the condition is content by real technos.
- You can also add an extra value into `BuildLimitGroup.Nums`, determined by the amount of specific technos owned by its house.
  - `BuildLimitGroup.ExtraLimit.Types` determines the technos that'll be used for extra value calculation.
  - `BuildLimitGroup.ExtraLimit.Nums` determines the actual value of increment. Value matching the position in `BuildLimitGroup.ExtraLimit.Types` is used for that type. For each of these technos, it'll increase the extra value by its amount * corresponding value from the list.
  - `BuildLimitGroup.ExtraLimit.MaxCount` determines the maximum amount of technos being counted into the extra value calculation. Value matching the position in `BuildLimitGroup.ExtraLimit.Types` is used for that type. If not set or set to a value below 1, it'll be considered as no maximum count.
  - `BuildLimitGroup.ExtraLimit.MaxNum` determines the maximum of values in `BuildLimitGroup.Nums` after extra limit calculation. If not set or set to a value below 1, it'll be considered as no maximum value.

In `rulesmd.ini`:
```ini
[General]
BuildLimitGroup.ContentIfAnyMatch=false         ; boolean
BuildLimitGroup.NotBuildableIfQueueMatch=false  ; boolean

[SOMETECHNO]                                    ; TechnoType
BuildLimitGroup.Types=                          ; List of TechnoTypes
BuildLimitGroup.Nums=                           ; integer, or a List of integers
BuildLimitGroup.Factor=1                        ; integer
BuildLimitGroup.ContentIfAnyMatch=              ; boolean, default to [General] -> BuildLimitGroup.ContentIfAnyMatch
BuildLimitGroup.NotBuildableIfQueueMatch=       ; boolean, default to [General] -> BuildLimitGroup.NotBuildableIfQueueMatch
BuildLimitGroup.ExtraLimit.Types=               ; List of TechnoTypes
BuildLimitGroup.ExtraLimit.Nums=                ; List of integers
BuildLimitGroup.ExtraLimit.MaxCount=            ; List of integers
BuildLimitGroup.ExtraLimit.MaxNum=0             ; integer
```

### Cloak Enhancement

- When unit start cloak or stop cloaking, an animation can play on his location.
  - You can also set whether cloak units kick out parasites.

In `rulesmd.ini`:
```ini
[General]
Cloak.KickOutParasite=false   ; boolean

[AudioVisual]
CloakAnims=                   ; List of Animation
DecloakAnims=                 ; List of Animation

[SOMETECHNO]                  ; TechnoType
CloakAnims=                   ; List of Animation, default to [AudioVisual] -> CloakAnims
DecloakAnims=                 ; List of Animation, default to [AudioVisual] -> DecloakAnims
Cloak.KickOutParasite=        ; boolean, default to [General] -> Cloak.KickOutParasite
```

### Convert TechnoType on owner house change

- You can now change a unit's type when changing ownership from human to computer or from computer to human.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                ; TechnoType
Convert.HumanToComputer=    ; TechnoType
Convert.ComputerToHuman=    ; TechnoType
```

### Custom tint on TechnoTypes

- A tint effect similar to that used by Iron Curtain / Force Shield or `Psychedelic=true` Warheads can be applied to TechnoTypes naturally by setting `Tint.Color` and/or `Tint.Intensity`.
  - `Tint.Intensity` is additive lighting increase/decrease - 1.0 is the default object lighting.
  - `Tint.VisibleToHouses` can be used to customize which houses can see the tint effect.
  - Tint effects can also be applied by [attached effects](#attached-effects) and on [shields](#shields).

In `rulesmd.ini`:
```ini
[SOMETECHNO]              ; TechnoType
Tint.Color=0,0,0          ; integer - Red,Green,Blue
Tint.Intensity=0.0        ; floating point value
Tint.VisibleToHouses=all  ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
```

### Customizable disk drain logic

- It is possible to set properties of drain logic per technotypes.
  - `DrainMoneyDisplay` and `DrainMoneyDisplay.OnTarget` determine whether drain money will be displayed at firer and target respectively.
  - `DrainMoneyDisplay.Houses` determines which houses can see the credits display on firer.
  - `DrainMoneyDisplay.Offset` is additional pixel offset for the center of the credits display, by default `0,0` at firer's center.
  - `DrainMoneyDisplay.OnTarget.UseDisplayIncome` determines whether drain money display on target will use its `DisplayIncome.Houses` and `DisplayIncome.Offset` settings. If set to false, it'll respect the firer's `DrainMoneyDisplay.Houses` and `DrainMoneyDisplay.Offset` settings instead.

In `rulesmd.ini`:
```ini
[AudioVisual]
DrainMoneyDisplay=false                             ; boolean
DrainMoneyDisplay.Houses=all                        ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
DrainMoneyDisplay.OnTarget=false                    ; boolean
DrainMoneyDisplay.OnTarget.UseDisplayIncome=true    ; boolean

[SOMETECHNO]                                        ; TechnoType
DrainMoneyFrameDelay=                               ; integer, default to [CombatDamage] -> DrainMoneyFrameDelay
DrainMoneyAmount=                                   ; integer, default to [CombatDamage] -> DrainMoneyAmount
DrainAnimationType=                                 ; AnimationType, default to [CombatDamage] -> DrainAnimationType
DrainMoneyDisplay=                                  ; boolean, default to [AudioVisual] -> DrainMoneyDisplay
DrainMoneyDisplay.Houses=                           ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all), default to [AudioVisual] -> DrainMoneyDisplay.Houses
DrainMoneyDisplay.Offset=0,0                        ; X,Y, pixels relative to default
DrainMoneyDisplay.OnTarget=                         ; boolean, default to [AudioVisual] -> DrainMoneyDisplay.OnTarget
DrainMoneyDisplay.OnTarget.UseDisplayIncome=        ; boolean
```

### Customizable OpenTopped properties

- You can now override global `OpenTopped` transport properties per TechnoType.
- `OpenTopped.IgnoreRangefinding` can be used to disable `OpenTopped` transport rangefinding behaviour where smallest weapon range between transport and all passengers is used when approaching targets that are out of range and when scanning for potential targets.
- `OpenTopped.AllowFiringIfDeactivated` can be used to customize whether or not passengers can fire out when the transport is deactivated (EMP, powered unit etc).
- `OpenTopped.AllowFiringIfAttackedByLocomotor` can be used to customize whether or not passengers can fire out when the transport is being attacked by a weapon whose warhead has `IsLocomotor=true`.
- `OpenTopped.ShareTransportTarget` controls whether or not the current target of the transport itself is passed to the passengers as well.
- You can also customize range bonus and damage multiplier for passenger inside the transport with `OpenTransport.RangeBonus/DamageMultiplier`, which works independently from transport's `OpenTopped.RangeBonus/DamageMultiplier`.
- `OpenTopped.DecloakToFire` can customize if a transport has to uncloak to have passengers fireout if transport is also OpenTopped.
- `OpenTopped/OpenTransport.FireWhileMoving` can be used to customize whether or not passengers can fire out when the transport is moving, for transport and passenger respectively. Both of them and the weapon's `FireWhileMoving` toggle need to be set to true to allow firing out when moving.
  - `OpenTopped.FireWhileMoving.BasedOnDestination` defines whether to determine the movement state according to the presence or absence of a destination. This is more similar to how vanilla `FireWhileMoving` work.

In `rulesmd.ini`:
```ini
[General]
OpenTopped.IgnoreRangefinding=false                  ; boolean
OpenTopped.AllowFiringIfDeactivated=true             ; boolean
OpenTopped.AllowFiringIfAttackedByLocomotor=true     ; boolean
OpenTopped.ShareTransportTarget=true                 ; boolean
OpenTopped.DecloakToFire=true                        ; boolean
OpenTopped.FireWhileMoving=true                      ; boolean
OpenTopped.FireWhileMoving.BasedOnDestination=false  ; boolean
OpenTransport.FireWhileMoving=true                   ; boolean

[CombatDamage]
OpenTransport.RangeBonus=0                           ; integer
OpenTransport.DamageMultiplier=1.0                   ; floating point value

[SOMETECHNO]                                         ; TechnoType, transport with OpenTopped=yes
OpenTopped.RangeBonus=                               ; integer, default to [CombatDamage] -> OpenToppedRangeBonus
OpenTopped.DamageMultiplier=                         ; floating point value, default to [CombatDamage] -> OpenToppedDamageMultiplier
OpenTopped.WarpDistance=                             ; integer, default to [CombatDamage] -> OpenToppedWarpDistance
OpenTopped.IgnoreRangefinding=                       ; boolean, default to [General] -> OpenTopped.IgnoreRangefinding
OpenTopped.AllowFiringIfDeactivated=                 ; boolean, default to [General] -> OpenTopped.AllowFiringIfDeactivated
OpenTopped.AllowFiringIfAttackedByLocomotor=         ; boolean, default to [General] -> OpenTopped.AllowFiringIfAttackedByLocomotor
OpenTopped.ShareTransportTarget=                     ; boolean, default to [General] -> OpenTopped.ShareTransportTarget
OpenTopped.DecloakToFire=                            ; boolean, default to [General] -> OpenTopped.DecloakToFire
OpenTopped.FireWhileMoving=                          ; boolean, default to [General] -> OpenTopped.FireWhileMoving
OpenTopped.FireWhileMoving.BasedOnDestination=       ; boolean, default to [General] -> OpenTopped.FireWhileMoving.BasedOnDestination

[SOMETECHNO]                                         ; TechnoType, passenger
OpenTransport.RangeBonus=                            ; integer, default to [CombatDamage] -> OpenTransport.RangeBonus
OpenTransport.DamageMultiplier=                      ; floating point value, default to [CombatDamage] -> OpenTransport.DamageMultiplier
OpenTransport.FireWhileMoving=                       ; boolean, default to [General] -> OpenTransport.FireWhileMoving
```

```{note}
Range of passive acquiring of passengers in an OpenTopped transport won't be affected by these RangeBonus values.
```

```{note}
Due to technical issues, the behaviors of `OpenTopped/OpenTransport.FireWhileMoving` and `FireWhileMoving` for opentopped transport are somewhat different from `FireWhileMoving` for regular techno even if `OpenTopped.FireWhileMoving.BasedOnDestination` is set to true. This might be changed in the future.
```

### Customizable spawns queue

- It is now possible to spawn multiple types of spawnees from a spawner with `Spawns.Queue`. The order of spawnees in this queue is the order of their respawn.
  - `Spawns` still needs to be set to enable the spawner logic and act as a default spawnee.
  - `SpawnsNumber` still needs to be set to determine the amount of spawnee slots.
  - If the length of the queue is longer than the spawner's `SpawnsNumber`, spawnee after this length will be omitted. If the length is shorter however, the rest of the positions will be filled by the spawnee defined by `Spawns`. Hence, it's recommended to make them the same.

In `rulesmd.ini`:
```ini
[SOMETECHNO]        ; TechnoType
Spawns.Queue=       ; List of AircraftTypes, in order
```

```{warning}
Note that all spawnees in a queue should have `MissileSpawn` set to the same value (all to true or false). Mixing them will make missile spawnees can't hit their targets.
```

### Customize Ares's radar jam logic

- It is now possible to customize some properties of Ares's radar jam logic.
  - `RadarJamHouses` determines which houses will be affected by the jam.
  - `RadarJamDelay` determines the interval of the jam, default to 30 frames like Ares did. Shorter interval means the jam will be applied more timely, but worse for performance.
  - `RadarJamAffect` determines a list of buildings with `Radar=yes` or `SpySat=yes` that could be affected by the jam. If it's empty, all radar buildings will be affected.
  - `RadarJamIgnore` determines a list of buildings with `Radar=yes` or `SpySat=yes` that couldn't be affected by the jam.

In `rulesmd.ini`:
```ini
[General]
RadarJamHouses=enemies            ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
RadarJamDelay=30                  ; integer

[SOMETECHNO]                      ; TechnoType, with RadarJamRadius=
RadarJamHouses=                   ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all), default to [General] -> RadarJamHouses
RadarJamDelay=                    ; integer, default to [General] -> RadarJamDelay
RadarJamAffect=                   ; List of BuildingTypes
RadarJamIgnore=                   ; List of BuildingTypes
```

### Customize EVA voice and `SellSound` when selling units

- When a building or a unit is sold, a sell sound as well as an EVA is played to the owner. These configurations have been deglobalized.
  - `EVA.Sold` is used to customize the EVA voice when selling.
  - `SellSound` is used to customize the report sound when selling.

In `rulesmd.ini`:
```ini
[SOMETECHNO]    ; BuildingType or VehicleType
EVA.Sold=       ; EVA entry, default to EVA_StructureSold for buildings and EVA_UnitSold for vehicles
SellSound=      ; Sound entry, default to [AudioVisual] -> SellSound
```

```{note}
Vanilla game played vehicles' `SellSound` globally. This has been changed in consistency with buildings' `SellSound`.
```

### Customize whether the unit can deploy

- You can now set lower/high priority for TechnoType deploying. This will not affect the cursor action which requires no other objects to be selected in the first place.
  - `LowDeployPriority` will be excluded from deploy command if selected together with other units.
  - `HighDeployPriority` will exclude other units without it from deploy command if selected together.
- You can also set `DeployForbidTypes` to exclude TechnoType from deploy command if selected together with units listed in it.

In `rulesmd.ini`:
```ini
[SOMETECHNO]              ; TechnoType
LowDeployPriority=false   ; boolean
HighDeployPriority=false  ; boolean
DeployForbidTypes=        ; List of TechnoTypes
```

- Low/high deploy priority is designed to be toggleable by users. For now you can only do that externally via client or manually.

In `RA2MD.INI`:
```ini
[Phobos]
PriorityDeployFiltering=true  ; boolean
```

### Customize whether transport can kept or kill passengers when driver has been killed

- It is now possible to customize whether transport can kept or kill passengers when [driver has been killed](http://ares-developers.github.io/Ares-docs/new/killingdrivers.html).

```{note}
When `DriverKilled.KeptPassengers=true` is set, passengers will always be retained regardless of the `DriverKilled.KillPassengers` setting. If the transport also has `OpenTopped=true` and [`OpenTopped.AllowFiringIfDeactivated=false`](New-or-Enhanced-Logics.md#customizable-opentopped-properties) is not set, then passengers will continue attacking the target they were originally attacking, whether that target is inherited from the transport or acquired by themselves.
```

In `rulesmd.ini`:
```ini
[CombatDamage]
DriverKilled.KeptPassengers=false   ; boolean
DriverKilled.KillPassengers=false   ; boolean

[SOMETECHNO]                        ; TechnoType, transport
DriverKilled.KeptPassengers=        ; boolean, defaults to [CombatDamage] -> DriverKilled.KeptPassengers
DriverKilled.KillPassengers=        ; boolean, defaults to [CombatDamage] -> DriverKilled.KillPassengers
```

```{warning}
If `DriverKilled.KeptPassengers=true` is set, even if there are other passengers that can be matched by `Operator` besides the killed driver, the transport unit will still change its owner to `Special House` and change its mission to `Harmless`, but it will not be disabled or have its brightness adjusted.
- If a new passenger enters the transport unit and can be matched by `Operator`, then the owner will be changed normally.
- This feature was originally designed for some special `OpenTopped` units, and has not yet been fully adapted to situations outside the design.
```

### Disabling fallback to (Elite)Secondary weapon

- It is now possible to disable the fallback to `(Elite)Secondary` weapon from `(Elite)Primary` weapon if it cannot fire at the chosen target by setting `NoSecondaryWeaponFallback` to true (defaults to false). `NoSecondaryWeaponFallback.AllowAA` controls whether or not fallback because of projectile `AA` setting and target being in air is still allowed. This does not apply to special cases where `(Elite)Secondary` weapon is always chosen, including but not necessarily limited to the following:
  - `OpenTransportWeapon=1` on an unit firing from inside `OpenTopped=true` transport.
  - `NoAmmoWeapon=1` on an unit with `Ammo` value higher than 0 and current ammo count lower or  equal to `NoAmmoAmount`.
  - Deployed `IsSimpleDeployer=true` units with `DeployFireWeapon=1` set or omitted.
  - `DrainWeapon=true` weapons against enemy `Drainable=yes` buildings.
  - Units with `IsLocomotor=true` set on `Warhead` of `(Elite)Primary` weapon against buildings.
  - Weapons with `ElectricAssault=true` set on `Warhead` against `Overpowerable=true` buildings belonging to owner or allies.
  - `Overpowerable=true` buildings that are currently overpowered.
  - Any system using `(Elite)WeaponX`, f.ex `Gunner=true` or `IsGattling=true` is also wholly exempt.
- If `[CombatDamage] -> AllowWeaponSelectAgainstWalls` is set to true, `Secondary` will now be used against walls if `Primary` weapon Warhead has `Wall=false`, `Secondary` has `Wall=true` and the firer does not have `NoSecondaryWeaponFallback` set to true. Can be overriden by setting `AllowWeaponSelectAgainstWalls` for a techno.

In `rulesmd.ini`:
```ini
[CombatDamage]
AllowWeaponSelectAgainstWalls=false      ; boolean

[SOMETECHNO]                             ; TechnoType
NoSecondaryWeaponFallback=false          ; boolean
NoSecondaryWeaponFallback.AllowAA=false  ; boolean
AllowWeaponSelectAgainstWalls=           ; boolean, default to [CombatDamage] -> AllowWeaponSelectAgainstWalls
```

### Disguise logic additions (disguise-based movement speed, disguise blinking visibility)

- `DisguiseBlinkingVisibility` can be used to customize which players can see disguises blinking on units of the set Country. This does not affect targeting but does affect veterancy insignia visibility - blinking disguise means the original unit's insignia is visible always instead of disguise's.
  - Another thing to note is that in singleplayer missions, for purposes of the disguise blinking, disguised objects owned by any player-controlled houses are also considered to be owned by the current player even if they are not allied, meaning players are always able to see their disguises blinking unless `DisguiseBlinkingVisibility` is set to `none` or `enemies`.
- `UseDisguiseMovementSpeed`, if set, makes disguised unit adjust its movement speed to match that of the disguise, if applicable. Note that this applies even when the disguise is revealed, as long as it has not been removed.

In `rulesmd.ini`:
```ini
[General]
DisguiseBlinkingVisibility=owner  ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
UseDisguiseMovementSpeed=false

[SOMECOUNTRY]
DisguiseBlinkingVisibility=       ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all), default to [General] -> DisguiseBlinkingVisibility

[SOMETECHNO]                      ; TechnoType
UseDisguiseMovementSpeed=         ; boolean, default to [General] -> UseDisguiseMovementSpeed
```

### Drop crates on death

![image](_static/images/dropcrate-01.gif)
*Drop crates on infantry and vehicles example in [C&C: Reloaded](https://www.moddb.com/mods/cncreloaded)*

- If `DropCrate` is declared then the specified crate will be spawned when the object is destroyed.

In `rulesmd.ini`:
```ini
[SOMETECHNO]  ; TechnoType
DropCrate=    ; Powerup crate type enum (money|unit|healbase|cloak|explosion|napalm|squad|reveal|armor|speed|firepower|icbm|invulnerability|veteran|ionstorm|gas|tiberium|pod)
```

### Exclusion from base center calculations

- It is possible to exclude TechnoType from base center calculations (used for number of things such as certain AI scripts and AI superweapon targeting modes etc). Normally only buildings are factored in, but the initial base center does count house's starting technos which this does affect.

In `rulesmd.ini`:
```ini
[SOMETECHNO]               ; TechnoType
IgnoreForBaseCenter=false  ; boolean
```

### Extended gattling rate down logic

- Now you can customize some effects of `RateDown`.
  - `RateDown.Delay` controls the delay before using `RateDown` to reduce the gattling value.
  - `RateDown.Reset` controls whether to reset the gattling value directly when the techno has no target or changes targets.
  - `RateDown.Cover.Value` replaces the original `RateDown` when techno's ammo is lower than `RateDown.Cover.AmmoBelow`.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                  ; TechnoType, with IsGattling=yes
RateDown.Delay=0              ; integer, game frames
RateDown.Reset=false          ; boolean
RateDown.Cover.Value=0        ; integer
RateDown.Cover.AmmoBelow=-2   ; integer
```

### Extended health bar drawing logic

- In vanilla, the algorithm used for drawing the health bar is very crude, with problems of insufficient accuracy and incorrect boundary handling. 
- You can now enable a new way of drawing the health bar through the following flag.
  - The new logic will draw the last pip of the health bar with a transparency fade.

In `rulesmd.ini`:
```ini
[AudioVisual]
ExtendedHealthBarDrawing=false  ; boolean
```

### Extra threat

- Now you can adjust the techno's evaluation of the threat posed by the target in more ways. This will help the techno in auto - targeting.
  - When the target poses a threat to the techno, it will receive an additional threat value defined by `ExtraThreat.IsThreat`.
    - Generally speaking, "Posing a threat" means the target can fire at the techno.
    - Using `AlwaysConsideredThreat` makes the target always considered to be a threat.
  - When the target is within the techno's range, it will receive an additional threat value defined by `ExtraThreat.InRange`.
  - When the target is within the techno's range, it will receive an additional threat value equal to `ExtraThreatCoefficient.InRangeDistance` multiplied by the distance (in cells) from the target to the techno.
    - Only considering in-range is because the vanilla flag `TargetDistanceCoefficientDefault` only considers outside-range. This flag is complementary to that.
  - The target will receive an additional threat value equal to `ExtraThreatCoefficient.Facing` multiplied by the difference in facing from the techno's current firing-facing to the target's facing.
    - "Firing-facing" refers to the facing the techno uses to check if it "is already facing the target and can fire". Infantry doesn't check the facing when firing, so this is also invalid for infantry.
    - The unit of facing is the in-game internal numerical scale. A full circle corresponds to 65536.
  - The target will receive an additional threat value equal to `ExtraThreatCoefficient.DistanceToLastTarget` multiplied by the distance (in cells) from the target to the techno's last target.
    - Each techno will record its current target as the "last target" per frame. This record will be retained for at most 15 frames after the target becomes invalid.
    - If the techno doesn't have a "last target", then this will not take effect.

In `rulesmd.ini`:
```ini
[General]
ExtraThreat.IsThreat=0.0                            ; double
ExtraThreat.InRange=0.0                             ; double
ExtraThreatCoefficient.InRangeDistance=0.0          ; double
ExtraThreatCoefficient.Facing=0.0                   ; double
ExtraThreatCoefficient.DistanceToLastTarget=0.0     ; double

[SOMETECHNO]                                        ; TechnoType
AlwaysConsideredThreat=false                        ; boolean
ExtraThreat.IsThreat=                               ; double, default to the flag in [General] with same name
ExtraThreat.InRange=                                ; double, default to the flag in [General] with same name
ExtraThreatCoefficient.InRangeDistance=             ; double, default to the flag in [General] with same name
ExtraThreatCoefficient.Facing=                      ; double, default to the flag in [General] with same name
ExtraThreatCoefficient.DistanceToLastTarget=        ; double, default to the flag in [General] with same name
```

### Fast access vehicle/structure

- Now you can let infantry or vehicle passengers quickly enter or leave the transport vehicles/structures without queuing.
  - `NoQueueUpToEnter.BoardDistance` can be used to define the minimum distance that passengers must reach to enter the transport.

In `rulesmd.ini`:
```ini
[General]
NoQueueUpToEnter=false              ; boolean
NoQueueUpToUnload=false             ; boolean
NoQueueUpToEnter.BoardDistance=384  ; integer, distance in leptons (1/256th of a cell)
NoQueueUpToEnter.Buildings=         ; boolean, default to NoQueueUpToEnter
NoQueueUpToUnload.Buildings=        ; boolean, default to NoQueueUpToUnload

[SOMEVEHICLE/SOMEBUILDING]          ; VehicleType/BuildingType, transport
NoQueueUpToEnter=                   ; boolean, default to [General] -> NoQueueUpToEnter(.Buildings)
NoQueueUpToEnter.BoardDistance=     ; integer, distance in leptons (1/256th of a cell), default to [General] -> NoQueueUpToEnter.BoardDistance
NoQueueUpToUnload=                  ; boolean, default to [General] -> NoQueueUpToUnload(.Buildings)
```

```{note}
Note that this logic is used for [Passenger](https://modenc.renegadeprojects.com/Passengers) logic, which is different from [Occupier](https://modenc.renegadeprojects.com/Occupier).
```

```{warning}
If `NoQueueUpToEnter.BoardDistance` is set to a too small value, the passenger units may be blocked by other units and fail to reach the required distance before successfully entering the transport, in which case they will continue trying to get closer and keep moving.
```

### Firing offsets for specific Burst shots

- You can now specify separate firing offsets for each of the shots fired by weapon with `Burst` via using `(Elite)(Prone/Deployed)PrimaryFire|SecondaryFire|WeaponX|FLH.BurstN` keys, depending on which weapons your TechnoType makes use of. *N* in `BurstN` is zero-based burst shot index, and the values are parsed sequentially until no value for either regular or elite weapon is present, with elite weapon defaulting to regular weapon FLH if only it is missing. If no burst-index specific value is available, value from the base key (f.ex `PrimaryFireFLH`) is used.
- Burst-index specific firing offsets are absolute firing offsets and the lateral shifting based on burst index that occurs with the base firing offsets is not applied.

In `artmd.ini`:
```ini
[SOMETECHNO]    ; TechnoType Image
FLHKEY.BurstN=  ; integer - Forward,Lateral,Height. FLHKey refers to weapon-specific FLH key name and N is zero-based burst shot index.
```

### Forcing specific weapon against certain targets

![image](_static/images/underwater-new-attack-tag.gif)
*Naval underwater target behavior with `ForceWeapon.Naval.Decloaked` in [C&C: Reloaded](https://www.moddb.com/mods/cncreloaded)*

![image](_static/images/forceweapon_emp.gif)
*Enemy behavior against EMP targets with `ForceWeapon.UnderEMP` in [C&C: Reloaded](https://www.moddb.com/mods/cncreloaded)*

- Can be used to override normal weapon selection logic to force specific weapons to use against certain targets. If multiple are set and target satisfies the conditions, the first one in listed order satisfied takes effect.
  - `ForceWeapon.Naval.Decloaked` forces specified weapon to be used against uncloaked `Naval=yes` targets. Useful if your naval unit has one weapon only for underwater and another weapon for surface targets.
  - `ForceWeapon.Cloaked` forces specified weapon to be used against any cloaked targets.
  - `ForceWeapon.Disguised` forces specified weapon to be used against any disguised targets.
  - `ForceWeapon.UnderEMP` forces specified weapon to be used if the target is under EMP effect.
  - `ForceWeapon.InRange` forces specified a list of weapons to be used once the target is within their `Range`. If `ForceWeapon.InRange.TechnoOnly` set to true, it'll only be forced on TechnoTypes like other forced weapons, otherwise it'll also be forced when attacking empty grounds. The first weapon in the listed order satisfied will be selected. Can be applied to both ground and air target if `ForceAAWeapon.InRange` is not set.
    - `ForceAAWeapon.InRange` does the same thing but only for air target. Taking priority to `ForceWeapon.InRange`, which means that it can only be applied to ground target when they're both set.
    - `Force(AA)Weapon.InRange.Overrides` overrides the range when decides which weapon to use. Value from position matching the position from `Force(AA)Weapon.InRange` is used if found, or the weapon's own `Range` if not found or set to a value below 0.
    - If `Force(AA)Weapon.InRange.ApplyRangeModifiers` is set to true, any applicable weapon range modifiers from the firer are applied to the decision range.
  - A series of tags can force specified weapons based on the target's type.
    - `ForceWeapon.Naval.Units` forces specified weapon to be used against `Naval=yes` units. Taking priority to `ForceWeapon.Units`.
    - If `ForceWeapon.Defenses` is enabled, it'll be used if the target is a building with `BuildCat=Combat`. Otherwise it'll follow `ForceWeapon.Buildings`, if enabled.
    - `ForceWeapon.Infantry/Units/Aircraft` can be applied to both ground and air target if `ForceAAWeapon.Infantry/Units/Aircraft` is not set.
    - `ForceAAWeapon.Infantry/Units/Aircraft` do the same things but only for air target. Taking priority to `ForceWeapon.Infantry/Units/Naval.Units/Aircraft`, which means that they can only be applied to ground target when they're both set.

In `rulesmd.ini`:
```ini
[General]
ForceWeapon.InRange.TechnoOnly=true              ; boolean
ForceWeapon.InRange.ApplyRangeModifiers=false    ; boolean
ForceAAWeapon.InRange.ApplyRangeModifiers=false  ; boolean

[SOMETECHNO]                                     ; TechnoType
ForceWeapon.Naval.Decloaked=-1                   ; integer, -1 to disable
ForceWeapon.Cloaked=-1                           ; integer, -1 to disable
ForceWeapon.Disguised=-1                         ; integer, -1 to disable
ForceWeapon.UnderEMP=-1                          ; integer, -1 to disable
ForceWeapon.InRange=                             ; List of integers
ForceWeapon.InRange.TechnoOnly=                  ; boolean, default to [General] -> ForceWeapon.InRange.TechnoOnly
ForceWeapon.InRange.Overrides=                   ; List of floating-point values
ForceWeapon.InRange.ApplyRangeModifiers=         ; boolean, default to [General] -> ForceWeapon.InRange.ApplyRangeModifiers
ForceAAWeapon.InRange=                           ; List of integers
ForceAAWeapon.InRange.Overrides=                 ; List of floating-point values
ForceAAWeapon.InRange.ApplyRangeModifiers=       ; boolean, default to [General] -> ForceAAWeapon.InRange.ApplyRangeModifiers
ForceWeapon.Buildings=-1                         ; integer, -1 to disable
ForceWeapon.Defenses=-1                          ; integer, -1 to disable
ForceWeapon.Infantry=-1                          ; integer, -1 to disable
ForceWeapon.Naval.Units=-1                       ; integer, -1 to disable
ForceWeapon.Units=-1                             ; integer, -1 to disable
ForceWeapon.Aircraft=-1                          ; integer, -1 to disable
ForceAAWeapon.Infantry=-1                        ; integer, -1 to disable
ForceAAWeapon.Units=-1                           ; integer, -1 to disable
ForceAAWeapon.Aircraft=-1                        ; integer, -1 to disable
```

```{note}
Specifically, if a position has `Force(AA)Weapon.InRange` set to -1 and `Force(AA)Weapon.InRange.Overrides` set to a positive value, it'll use default weapon selection logic once satisfied.
```

### Initial spawns number

- It is now possible to set the initial amount of spawnees for a spawner, instead of always being filled. Won't work if it's larger than `SpawnsNumber`.

In `rulesmd.ini`:
```ini
[SOMETECHNO]              ; TechnoType
InitialSpawnsNumber=      ; integer
```

### Initial strength for TechnoTypes and cloned infantry

![image](_static/images/initialstrength.cloning-01.png)
*Initial strength for cloned infantry example in [C&C: Reloaded](https://www.moddb.com/mods/cncreloaded)*

- `InitialStrength` can be used to set how many hitpoints a TechnoType starts with.
- `InitialStrength.Cloning` can be used to specify a percentage of hitpoints (single value or a range from which a random value is picked) cloned infantry produced by `Cloning=true` building start with.

In `rulesmd.ini`:
```ini
[SOMETECHNO]              ; TechnoType
InitialStrength=          ; integer

[SOMEBUILDING]            ; BuildingType
InitialStrength.Cloning=  ; floating point value - single or comma-sep. range (percentages)
```

```{note}
Both `InitialStrength` and `InitialStrength.Cloning` never surpass the type's `Strength`, even if your values are bigger than it.
```

### Kill Object Automatically

- Objects can be destroyed automatically if *any* of these conditions is met:
  - `OnAmmoDepletion`: The object will die if the remaining ammo reaches 0.
  - `OnOwnerChange`: The object's ownership has been changed.
    - `OnOwnerChange.IgnoreRevertOnExit`: Whether to ignore the case where `Passengers.SyncOwner.RevertOnExit=true` causes ownership change.
    - `OnOwnerChange.HumanToComputer/ComputerToHuman`: The object's ownership has been changed from human to computer or from computer to human. Default to `OnOwnerChange` if not set.
  - `AfterDelay`: The object will die if the countdown (in frames) reaches 0.
  - `TechnosExist` / `TechnosDontExist`: The object will die if TechnoTypes exist or do not exist, respectively.
    - `Technos(Dont)Exist.Any` controls whether or not a single listed TechnoType is enough to satisfy the requirement or if all are required.
    - `Technos(Dont)Exist.AllowLimboed` controls whether or not limboed TechnoTypes (f.ex those in transports) are counted.
    - `Technos(Dont)Exist.Houses` controls which houses are checked.
  - `PlayerPowerState`: The object will die if its owner's power status matches the configured state.
    - `low` / `consumer`: Trigger when the owner is in low power.
    - `full` / `normal`: Trigger when the owner is not in low power.
  - `PlayerMoney.Max` / `PlayerMoney.Min`: The object will die based on the owner's available credits.
    - If only `PlayerMoney.Max` is set, triggers when money is not above this value.
    - If only `PlayerMoney.Min` is set, triggers when money is not below this value.
    - If both are set, triggers when money is **inside the range**.

- The auto-death behavior can be chosen from the following:
  - `kill`: The object will be destroyed normally.
  - `vanish`: The object will be directly removed from the game peacefully instead of actually getting killed.
  - `sell`: If the object is a **building** with buildup, it will be sold instead of destroyed.
- If this option is not set, the self-destruction logic will not be enabled. `AutoDeath.VanishAnimation` can be set to animation to play at object's location if `vanish` behaviour is chosen. If more than one animation is listed, a random one is selected.
- `AutoDeath.AllowLimboed` can be used to define whether the auto death effect is triggered when the unit is in limbo state.
- This logic also supports buildings delivered by [LimboDelivery](#limbodelivery). However in this case, all `AutoDeath.Behavior` values produce identical result where the building is simply deleted.

In `rulesmd.ini`:
```ini
[CombatDamage]
AutoDeath.AllowLimboed=true                       ; boolean
AutoDeath.OnOwnerChange.IgnoreRevertOnExit=false  ; boolean
AutoDeath.TechnosDontExist.AllowLimboed=false     ; boolean
AutoDeath.TechnosExist.AllowLimboed=false         ; boolean

[SOMETECHNO]                                      ; TechnoType
AutoDeath.Behavior=                               ; enumeration (kill | vanish | sell), default not set
AutoDeath.AllowLimboed=true                       ; boolean, defaults to [CombatDamage] -> AutoDeath.AllowLimboed
AutoDeath.VanishAnimation=                        ; List of AnimationTypes
AutoDeath.OnAmmoDepletion=false                   ; boolean
AutoDeath.OnOwnerChange=false                     ; boolean
AutoDeath.OnOwnerChange.IgnoreRevertOnExit=       ; boolean, defaults to [CombatDamage] -> AutoDeath.OnOwnerChange.IgnoreRevertOnExit
AutoDeath.OnOwnerChange.HumanToComputer=          ; boolean, default to AutoDeath.OnOwnerChange
AutoDeath.OnOwnerChange.ComputerToHuman=          ; boolean, default to AutoDeath.OnOwnerChange
AutoDeath.AfterDelay=0                            ; positive integer
AutoDeath.TechnosDontExist=                       ; List of TechnoTypes
AutoDeath.TechnosDontExist.Any=false              ; boolean
AutoDeath.TechnosDontExist.AllowLimboed=          ; boolean, default to [CombatDamage] -> AutoDeath.TechnosDontExist.AllowLimboed
AutoDeath.TechnosDontExist.Houses=owner           ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
AutoDeath.TechnosExist=                           ; List of TechnoTypes
AutoDeath.TechnosExist.Any=true                   ; boolean
AutoDeath.TechnosExist.AllowLimboed=              ; boolean, default to [CombatDamage] -> AutoDeath.TechnosExist.AllowLimboed
AutoDeath.TechnosExist.Houses=owner               ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
AutoDeath.PlayerPowerState=none                   ; Player Power Enumeration (none|low/consumer|full/normal)
AutoDeath.PlayerMoneyLessThan=-1                  ; integer
AutoDeath.PlayerMoneyMoreThan=-1                  ; integer
```

```{note}
Please notice that if the object is a unit which carries passengers, they will not be released even with the `kill` option **if you are not using Ares 3.0+**.
```

### Mind Control enhancement

![image](_static/images/mindcontrol-max-range-01.gif)
*Mind Control Range Limit used in [Fantasy ADVENTURE](https://www.moddb.com/mods/fantasy-adventure)*
![image](_static/images/mindcontrol-multiple-01.gif)
*Multiple Mind Control unit auto-releases the first victim in [Fantasy ADVENTURE](https://www.moddb.com/mods/fantasy-adventure)*

- Mind controllers now can have the upper limit of the control distance. Tag values greater than 0 will activate this feature.
- Mind controlled *targets* can have size of control, like passengers in transport.
- Mind controllers now can decide which house can see the link drawn between itself and the controlled units.
- Mind controllers with multiple controlling slots can now release the first controlled unit when they have reached the control limit and are ordered to control a new target.

In `rulesmd.ini`:
```ini
[General]
MindControl.IgnoreSize=true           ; boolean
MindControlLink.VisibleToHouse=all    ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
MultiMindControl.ReleaseVictim=false  ; boolean

[SOMETECHNO]                          ; TechnoType, as Mind controllers
MindControlRangeLimit=-1.0            ; floating point value
MindControl.IgnoreSize=               ; boolean, default to [General] -> MindControl.IgnoreSize
MindControlLink.VisibleToHouse=       ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all), default to [General] -> MindControlLink.VisibleToHouse
MultiMindControl.ReleaseVictim=       ; boolean, default to [General] -> MultiMindControl.ReleaseVictim

[SOMETECHNO]                          ; TechnoType, as Mind controlled targets
MindControlSize=1                     ; integer
```

### Multi VoiceAttack

- Units can customize the attack voice that plays when using more weapons.
  - If you need to assign an attack-voice to `Weapon1`, simply set `VoiceWeapon1Attack`. The same applies to other weapons.
  - `VoiceEliteWeaponNAttack` can also be used to specify attack voices for `EliteWeaponN`. The default is `VoiceWeaponNAttack`.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                ; TechnoType
VoiceWeaponNAttack=         ; Sound entry
VoiceEliteWeaponNAttack=    ; Sound entry
```

### Multi Weapon

![image](_static/images/multiweapons.gif)
*Multi Weapon used to release different weapons against different targets in **Zero Boundary** by @[Stormsulfur](https://space.bilibili.com/11638715/lists/5358986)*

- You can now use `WeaponX` to enable more than 2 weapons for a TechnoType without hardcoded `Gunner=yes`, `IsGattling=yes` or `IsChargeTurret=yes` restriction.
  - Set `MultiWeapon=yes` to enable this feature, be careful not to forget `WeaponCount`.
  - `MultiWeapon.IsSecondary` specifies which weapons will be considered as `Secondary` when selecting weapons or triggering infantry's `SecondaryFire` settings. If not set, `Weapon1` will be considered as `Secondary`.
  - `MultiWeapon.SelectCount` determines the number of weapons that can be selected by default weapon selection logic. Notice that higher number is bad for performance.
    - If the number is smaller than the total amount of weapons, the ones with smaller indices will be picked.
    - Other weapons can still be used for logic that specify a weapon index, such as [ForceWeapon](#forcing-specific-weapon-against-certain-targets).

In `rulesmd.ini`:
```ini
[SOMETECHNO]                    ; TechnoType
MultiWeapon=false               ; boolean
MultiWeapon.IsSecondary=        ; List of integers
MultiWeapon.SelectCount=2       ; integer
```

### No Ammo Weapons

- You can now use multiple weapons with `NoAmmoWeapons` while `NoAmmoAmount` is active.
 - `NoAmmoWeapons` selects an appropriate weapon based on the weapon's `CanTarget` and other tags, as well as the projectile's `Verses`.
 - If no suitable weapon is found, it continues to use `NoAmmoWeapon`.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                        ; TechnoType
NoAmmoWeapons=                      ; List of integers
NoAmmoWeapons.IgnoreNeverUse=yes    ; boolean
```

### No Manual Move

- You can now specify whether a TechnoType is unable to receive move command.
 - Set this to `true` on a building with `UndeploysInto` set could prevent it from undeploying when setting the rally point.

In `rulesmd.ini`:
```ini
[SOMETECHNO]        ; TechnoType
NoManualMove=false  ; boolean
```

```{note}
Note that you can still undeploy the building by using a `BuildingUndeploy=true` warhead or by setting a rally point and selling it.
```

### No rearm and reload in EMP or temporal

- Now you can make technos unable to rearm and reload when they are in EMP or locked by a temporal weapon. Defaults to values in `[General]`. This will not affect the reloading of the airport aircraft.

In `rulesmd.ini`:
```ini
[General]
NoRearm.UnderEMP=false   ; boolean
NoRearm.Temporal=false   ; boolean
NoReload.UnderEMP=false  ; boolean
NoReload.Temporal=false  ; boolean

[SOMETECHNO]             ; TechnoType
NoRearm.UnderEMP=        ; boolean
NoRearm.Temporal=        ; boolean
NoReload.UnderEMP=       ; boolean
NoReload.Temporal=       ; boolean
```

### Overload characteristic dehardcoded

- It is now possible to customize `Overload` behaviors for a TechnoType with `InfiniteMindControl=yes` weapon.

In `rulesmd.ini`:
```ini
[CombatDamage]
Overload.ParticleSysCount=5   ; integer

[SOMETECHNO]                  ; TechnoType
Overload.Count=               ; List of integers, default to [CombatDamage] -> OverloadCount
Overload.Damage=              ; List of integers, default to [CombatDamage] -> OverloadDamage
Overload.Frames=              ; List of integers, default to [CombatDamage] -> OverloadFrames
Overload.DeathSound=          ; Sound entry, default to [AudioVisual] -> MasterMindOverloadDeathSound
Overload.ParticleSys=         ; ParticleSystemType, default to [CombatDamage] -> DefaultSparkSystem
Overload.ParticleSysCount=    ; integer, default to [CombatDamage] -> Overload.ParticleSysCount
```

### Promoted Spawns

![image](_static/images/promotedspawns-01.gif)
*Promoted Spawns in [Fantasy ADVENTURE](https://www.moddb.com/mods/fantasy-adventure)*

- The spawned units will promote as their owner's veterancy.

In `rulesmd.ini`:
```ini
[General]
Promote.IncludeSpawns=false  ; boolean

[SOMETECHNO]                 ; TechnoType
Promote.IncludeSpawns=       ; boolean, default to [General] -> Promote.IncludeSpawns
```

### Promotion animation

- You can now specify an animation on the unit or structure promotion.
  - `Promote.VeteranAnimation` is used when unit or structure is promoted to veteran. If this is set for a TechnoType, it'll override the global setting in `[AudioVisual]`. If more than one animation is listed, a random one is selected.
  - `Promote.EliteAnimation` is used when unit or structure is promoted to elite. If this is set for a TechnoType, it'll override the global setting in `[AudioVisual]`. If more than one animation is listed, a random one is selected.
  - If `Promote.EliteAnimation` is not defined, `Promote.VeteranAnimation` will play instead when unit or structure is promoted to elite.

In `rulesmd.ini`:
```ini
[AudioVisual]
Promote.VeteranAnimation=         ; List of AnimationTypes
Promote.EliteAnimation=           ; List of AnimationTypes

[SOMETECHNO]                      ; TechnoType
Promote.VeteranAnimation=         ; List of AnimationTypes, default to Promote.VeteranAnimation in [AudioVisual]
Promote.EliteAnimation=           ; List of AnimationTypes, default to Promote.EliteAnimation in [AudioVisual]
```

### Raise alert when technos are taking damage

- In Vanilla, non-building technos will not generate radar events or EVAs when attacked, so players can hardly notice them until they are destroyed. You can now receive a radar event (and optionally a sound effect) when your units is attacked, so you can respond to the combats in time.
- `[AudioVisual] -> CombatAlert` is a global switch, set it to `true` to enable the entire logic.
- These flags controlls when to trigger a combat alert.
  - You can disable this logic on specific techno by setting `[TechnoType] -> CombatAlert` to `false`, which default to `[AudioVisual] -> CombatAlert.Default`. If `CombatAlert.Default` is also empty, it is defaultly disabled for technos with `Insignificant=yes` or `Spawned=yes`.
  - `[AudioVisual] -> CombatAlert.IgnoreBuilding` will turn the logic off on buildings. You can override it for specific building by setting `[TechnoType] -> CombatAlert.NotBuilding` to true. You may hope to use it on veh-buildings.
  - `[AudioVisual] -> CombatAlert.SuppressIfInScreen` decides whether to disable the logic for the units in the current screen.
  - `[AudioVisual] -> CombatAlert.Interval` decides the time interval (in frames) between alerts, to prevent the alert from being anonying. It is default to 150 frames.
  - `[AudioVisual] -> CombatAlert.SuppressIfAllyDamage` decides whether to disable the logic for the damage from allys.
  - Technos hitted by a warhead with `[WarheadType] -> CombatAlert.Suppress` setted to `true` will not raise a radar event or EVA. This flag is default to the logical or of inverse value of ares flag `[WarheadType] -> Malicious` and `[WarheadType] -> Nonprovocative`.
- And the following flags controlls the effect of a combat alert.
  - `[AudioVisual] -> CombatAlert.MakeAVoice` decides whether to play some sound effect with the combat alert. Set it to `true` will enable the following flags, otherwise they will be ignored.
  - `[TechnoType] -> CombatAlert.UseFeedbackVoice` decides whether to use the sound defined by `VoiceFeedback`. Default to `[AudioVisual] -> CombatAlert.UseFeedbackVoice`.
  - `[TechnoType] -> CombatAlert.UseAttackVoice` decides whether to use the sound defined by `VoiceAttack`. Default to `[AudioVisual] -> CombatAlert.UseAttackVoice`.
  - `[TechnoType] -> CombatAlert.UseEVA` decides whether to play an EVA. Default to `[AudioVisual] -> CombatAlert.UseEVA`. The EVA to play is default to `EVA_UnitsInCombat`, and can be specified through `[TechnoType] -> CombatAlert.EVA`.
  - The sound effect is taken **at order**, feedback first, attack then, eva finally. The flags in `[AudioVisual]` controlls whether to check it globally, and can be specify per techno.
  - An example: You set `CombatAlert.UseFeedbackVoice` and `CombatAlert.UseEVA` to `true` and `CombatAlert.UseAttackVoice` to `false`. A unit with `VoiceFeedback` `VoiceAttack` and `CombatAlert.EVA` are all set will play `VoiceFeedback`. A unit with `VoiceAttack` set will play `EVA_UnitsInCombat`.

In `rulesmd.ini`:
```ini
[AudioVisual]
CombatAlert=false                      ; boolean
CombatAlert.Default=                   ; boolean
CombatAlert.IgnoreBuilding=true        ; boolean
CombatAlert.SuppressIfInScreen=true    ; boolean
CombatAlert.Interval=150               ; integer, game frames
CombatAlert.SuppressIfAllyDamage=true  ; boolean
CombatAlert.MakeAVoice=true            ; boolean
CombatAlert.UseFeedbackVoice=true      ; boolean
CombatAlert.UseAttackVoice=true        ; boolean
CombatAlert.UseEVA=true                ; boolean

[SOMETECHNO]                           ; TechnoType
CombatAlert=                           ; boolean
CombatAlert.NotBuilding=false          ; boolean
CombatAlert.UseFeedbackVoice=true      ; boolean
CombatAlert.UseAttackVoice=true        ; boolean
CombatAlert.UseEVA=true                ; boolean
CombatAlert.EVA=EVA_UnitsInCombat      ; EVA entry

[SOMEWARHEAD]                          ; WarheadType
CombatAlert.Suppress=                  ; boolean
```

### Recount burst index

- You can now make technos recount their current burst index when they have changed the firing weapon or have maintained for a period of time without any targets (take the larger value of last firing weapon's `ROF` and 30 frames).

In `rulesmd.ini`:
```ini
[General]
RecountBurst=false  ; boolean

[SOMETECHNO]        ; TechnoType
RecountBurst=       ; boolean, default to [General] -> RecountBurst
```

### Reload speed adjustment on promotion

- Now you can add the following abilities to `VeteranAbilities` and `EliteAbilities` to speed up or slow down their ammo reload.
  - `RELOAD` scales the duration of normal reload cycles.
  - `EMPTY_RELOAD` scales the duration of the reload cycle that starts when the clip is completely empty, which is only used when the TechnoType has a positive `EmptyReload`.

```{hint}
- Abilities from `VeteranAbilities` keep working at elite level, and `EliteAbilities` are added on top, matching how vanilla abilities accumulate.
- `VeteranReload` and `VeteranEmptyReload` are multipliers applied to the final reload duration computed by the game, so other reload modifiers such as `ReloadIncrement` are still taken into account.
  - Values greater than `1.0` lengthen the reload, values smaller than `1.0` shorten it, and `1.0` (the default) leaves it unchanged.
```

In `rulesmd.ini`:
```ini
[General]
VeteranReload=1.0        ; floating point value, multiplier
VeteranEmptyReload=      ; floating point value, multiplier, default to [General] -> VeteranReload

[SOMETECHNO]             ; TechnoType, with VeteranAbilities and/or EliteAbilities containing RELOAD or EMPTY_RELOAD.
VeteranReload=           ; floating point value, multiplier, default to [General] -> VeteranReload
VeteranEmptyReload=      ; floating point value, multiplier, default to [General] -> VeteranEmptyReload
```

```{note}
For `EMPTY_RELOAD` to have any effect, the TechnoType must not set `EmptyReload` to `-1`, otherwise the empty clip uses the regular `Reload` duration instead. Note that `EmptyReload=0` still takes the empty-clip path and reloads the clip instantly.
```

### Reset MindControl after transformation

- After the unit conversion is completed, its mind control can be reset.
  - If all warheads don't have `MindControl=true`, then `Convert.ResetMindControl=true` will release all controlled units.
  - If any warhead has `MindControl=true`, then `Convert.ResetMindControl=true` resets its maximum number of controls.
  - If all weapons don't have `InfiniteMindControl=true`, then `Convert.ResetMindControl=true` release controlled units that exceed the limit.

In `rulesmd.ini`:
```ini
[General]
Convert.ResetMindControl=false  ; boolean

[SOMETECHNO]                    ; TechnoType, before conversion
Convert.ResetMindControl=       ; boolean, default to [General] -> Convert.ResetMindControl
```

### Revenge weapon

![Revenge Weapon](_static/images/revengeweapon.gif)
*Revenge Weapon usage in [RA2: Reboot](https://www.moddb.com/mods/reboot)*

- Similar to `DeathWeapon` in that it is fired after a TechnoType is killed, but with the difference that it will be fired on whoever dealt the damage that killed the TechnoType. If TechnoType died of sources other than direct damage dealt by another TechnoType, `RevengeWeapon` will not be fired.
  - `RevengeWeapon.AffectsHouse` can be used to filter which houses the damage that killed the TechnoType is allowed to come from to fire the weapon.
  - It is possible to grant revenge weapons through [attached effects](#attached-effects) as well.
  - If a Warhead has `SuppressRevengeWeapons` set to true, it will not trigger revenge weapons. `SuppressRevengeWeapons.Types` can be used to list WeaponTypes affected by this, if none are listed all WeaponTypes are affected.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                    ; TechnoType
RevengeWeapon=                  ; WeaponType
RevengeWeapon.AffectsHouse=all  ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)

[SOMEWARHEAD]                   ; WarheadType
SuppressRevengeWeapons=false    ; boolean
SuppressRevengeWeapons.Types=   ; List of WeaponTypes
```

### Shared Ammo

- Transports with `OpenTopped=yes` and `Ammo.Shared=yes` will transfer ammo to passengers that have `Ammo.Shared=yes`.
In addition, a transport can filter who will receive ammo if passengers have the same value in `Ammo.Shared.Group=<integer>` of the transport, ignoring other passengers with different groups values.
- Transports with `Ammo.Shared.Group=-1` will transfer ammo to any passenger with `Ammo.Shared=yes` ignoring the group.
- Transports must have ammo and should be able to reload ammo.

In `rulesmd.ini`:
```ini
[SOMETECHNO1]         ; TechnoType, transport with OpenTopped=yes
Ammo.Shared=no        ; boolean
Ammo.Shared.Group=-1  ; integer

[SOMETECHNO2]         ; TechnoType, passenger
Ammo.Shared=no        ; boolean
Ammo.Shared.Group=-1  ; integer
```

### Sound entry on unit's creation

- When a unit is created, sound specified in `VoiceCreated` will be played for the unit owner.
- If `IsVoiceCreatedGlobal` is set to true, `VoiceCreated` will be played globally instead of `EVA_UnitReady`.

In `rulesmd.ini`:
```ini
[AudioVisual]
IsVoiceCreatedGlobal=false   ; boolean

[SOMETECHNO]                 ; TechnoType
VoiceCreated=                ; Sound entry
```

### Targeting limitation for berzerk technos

- Now you can specify which houses berzerk's technos can target and fire.

In `rulesmd.ini`:
```ini
[General]
BerzerkTargeting=all  ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
```

### Tiberium eater

- TechnoTypes can convert the ores underneath them into credits in real time, like GDI's MARV in Command & Conquer 3 Kane's Wrath.
- `TiberiumEater.TransDelay` specifies the interval frames between two eating processes, 0 means eat in every frame. When it's below 0, the logic will be turned off for this TechnoType.
- `TiberiumEater.CellN` set a list of cells that'll process tiberium eating, where `N` is 0-based and the values are offset related to the TechnoType's current cell. If not set, only the ores on the TechnoType's current cell will be eaten.
- `TiberiumEater.AmountPerCell` controls the amount of ores that can be eaten at each cell at once. No limit when it's below 0.
- By default, ores mined in this way worth the same as regular harvesting. This can be adjusted by `TiberiumEater.CashMultiplier`.
- `TiberiumEater.Display`, if set to true, will create a flying text to display the total credits received in each eating process.
  - `TiberiumEater.Display.Houses` determines which houses can see the credits display.
  - `TiberiumEater.Display.Offset` specifies an additional pixel offset for the floating credits text at each mined cell.
- An animation will be played at each mined cell in an eating process. If `TiberiumEater.Anims` contains 8 entries, entry from position matching the TechnoType's current facing will be chosen. Otherwise, an entry will be chosen randomly.
  - `TiberiumEater.Anims.TiberiumN`, if set, will override `TiberiumEater.Anims` when eating corresponding tiberium type.
  - If `TiberiumEater.AnimMove` set to true, the animations will move with the TechnoType.
  - If `TiberiumEater.UnderEMP` is set to true, the eating will be processed when the TechnoType is under EMP or deactivated.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                      ; InfantryType, VehicleType or AircraftType
TiberiumEater.TransDelay=-1       ; integer
TiberiumEater.CellN=              ; X,Y - cell offset
TiberiumEater.CashMultiplier=1.0  ; floating point value
TiberiumEater.AmountPerCell=0     ; integer
TiberiumEater.Display=true        ; boolean
TiberiumEater.Display.Houses=all  ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
TiberiumEater.Display.Offset=0,0  ; X,Y, pixels relative to default
TiberiumEater.Anims=              ; List of AnimationTypes
TiberiumEater.Anims.Tiberium0=    ; List of AnimationTypes
TiberiumEater.Anims.Tiberium1=    ; List of AnimationTypes
TiberiumEater.Anims.Tiberium2=    ; List of AnimationTypes
TiberiumEater.Anims.Tiberium3=    ; List of AnimationTypes
TiberiumEater.AnimMove=true       ; boolean
TiberiumEater.UnderEMP=false      ; boolean
```

### Weapon range adjustment on promotion

- Now you can add `RANGE` to `VeteranAbilities` and `EliteAbilities` to adjust the weapon range of this TechnoType.
  - `ProjectileRange` of the weapon's projectile will also be affected if `Projectile.ApplyModifiers` set to true.

```{hint}
- Abilities from `VeteranAbilities` keep working at elite level, and `EliteAbilities` are added on top, matching how vanilla abilities accumulate.
- `VeteranRange` will be applied to the range calculation. Values greater than `1.0` lengthen the range, values smaller than `1.0` shorten it, and `1.0` (the default) leaves it unchanged.
```

In `rulesmd.ini`:
```ini
[General]
VeteranRange=1.0        ; floating point value, multiplier

[SOMETECHNO]            ; TechnoType, with VeteranAbilities and/or EliteAbilities containing RANGE.
VeteranRange=           ; floating point value, multiplier, default to [General] -> VeteranRange
```

### Weapons fired on warping in / out

- It is now possible to add weapons that are fired on a teleporting TechnoType when it warps in or out. They are at the same time as the appropriate animations (`WarpIn` / `WarpOut`) are displayed.
  - `WarpInMinRangeWeapon` is used instead of `WarpInWeapon` if the distance traveled (in leptons) was less than `ChronoRangeMinimum`. This works regardless of if `ChronoTrigger` is set or not. If `WarpInMinRangeWeapon` is not set, it defaults to `WarpInWeapon`.
  - If `WarpInWeapon.UseDistanceAsDamage` is set, `Damage` of `WarpIn(MinRange)Weapon` is overriden by the number of whole cells teleported across.

In `rulesmd.ini`:
```ini
[SOMETECHNO]                            ; TechnoType
WarpInWeapon=                           ; WeaponType
WarpInMinRangeWeapon=                   ; WeaponType
WarpInWeapon.UseDistanceAsDamage=false  ; boolean
WarpOutWeapon=                          ; WeaponType
```

## Terrain

### Destroy animation & sound

- You can now specify a destroy animation and sound for a TerrainType that are played when it is destroyed.
  - If more than one animation is listed in `DestroyAnim`, a random one is selected.

In `rulesmd.ini`:
```ini
[SOMETERRAINTYPE]  ; TerrainType
DestroyAnim=       ; List of AnimationTypes
DestroySound=      ; Sound entry
```

## Vehicles

### Amphibious access vehicle

- Now you can let amphibious infantry or vehicle passengers enter or leave amphibious transport vehicles on water surface.

In `rulesmd.ini`:
```ini
[General]
AmphibiousEnter=false    ; boolean
AmphibiousUnload=false   ; boolean

[SOMEVEHICLE]            ; VehicleType, transport
AmphibiousEnter=         ; boolean, default to [General] -> AmphibiousEnter
AmphibiousUnload=        ; boolean, default to [General] -> AmphibiousUnload
```

### Automatic deploy and blocking deploying based on ammo

- It is now possible for deployable vehicles (`DeploysInto`, `DeployFire`, `IsSimpleDeployer` and those that have passengers) to automatically deploy or prevent deploying based on their current ammo.
  - `Ammo.AutoDeployMinimumAmount` & `Ammo.AutoDeployMaximumAmount` determine minimum and maximum ammo the vehicle should have for it to automatically deploy. Negative values disable the check.
  - `Ammo.DeployUnlockMinimumAmount` & `Ammo.DeployUnlockMaximumAmount` determine minimum and maximum ammo the vehicle should have for deploying to be available in general. Negative values disable the check.

In `rulesmd.ini`:
```ini
[SOMEVEHICLE]                      ; VehicleType
Ammo.AutoDeployMinimumAmount=-1    ; integer
Ammo.AutoDeployMaximumAmount=-1    ; integer
Ammo.DeployUnlockMinimumAmount=-1  ; integer
Ammo.DeployUnlockMaximumAmount=-1  ; integer
```

### Custom hover vehicles shutdown drowning death

- `HoverDrownable` allows customization of whether hover vehicles will drown and die when deactivated on water zone.

In `rulesmd.ini`:
```ini
[General]
HoverDrownable=true     ; boolean

[SOMEVEHICLE]           ; VehicleType
HoverDrownable=         ; boolean, default to [General] -> HoverDrownable
```

### Damaged unit image changes

- When a unit is damaged (health points percentage is lower than `[AudioVisual] -> ConditionYellow` percentage), it now may use different image set by `Image.ConditionYellow` VehicleType.
- Similar, `Image.ConditionRed` is used as image if unit health points percentage is lower than `[AudioVisual] -> ConditionRed` percentage.
- It is also works on water by setting `WaterImage.ConditionYellow` and `WaterImage.ConditionRed` VehicleType, similar to Ares' `WaterImage`.

In `rulesmd.ini`:
```ini
[SOMEVEHICLE]                         ; VehicleType
Image.ConditionYellow=                ; VehicleType entry
Image.ConditionRed=                   ; VehicleType entry
WaterImage.ConditionYellow=           ; VehicleType entry
WaterImage.ConditionRed=              ; VehicleType entry
```

```{warning}
Note that the VehicleTypes had to be defined under [VehicleTypes] and use same image type (SHP/VXL) for vanilla/damaged states.
```

### Default mirage disguise for individual VehicleTypes

- Vehicle can now have its `DefaultMirageDisguises` overridden per-type.

In `rulesmd.ini`:
```ini
[SOMEVEHICLE]              ; VehicleType
DefaultMirageDisguises=    ; List of TerrainTypes
```

### Independent SHP Vehicle Turret Files

- SHP turret vehicles support the use of `*tur.shp` files.
  - If the SHP vehicle has a Shape file named `*tur.shp` when drawing the turret, the turret starts from frame 0 of that file; otherwise, it starts from the frame at index `WalkFrames * Facings` (0-based) within the vehicle's main body shape.
  - If you want to split the existing shape file in two, simply extract the 32 frames of the turret image along with their corresponding 32 frames of shadow from the source file, and combine them into a new shape file.
  - When you need to change the turret used by a vehicle, splitting it into two files can simplify the process.

### Jumpjet Tilts While Moving

![image](_static/images/jumpjet-tilt.gif)
*Jumpjet Tilts in [Project Rush - Conquer](https://www.moddb.com/mods/project-rush-conquer)*

- Now you can make jumpjets tilt forward when moving forward and sideways when turning by setting `JumpjetTilt` to true.
- The maximum tilt angle will not exceed 90 degrees.
  - The magnitude of the forward tilt is related to the current speed and acceleration. They are additive and have two coefficients that can be adjusted for details.
  - The magnitude of the sideways tilt is related to the current speed and rotation angle. They are multiplied and also have two coefficients that can be adjusted for details.

In `rulesmd.ini`:
```ini
[AudioVisual]
JumpjetTilt=false                       ; boolean
JumpjetTilt.ForwardAccelFactor=1.0      ; floating point value
JumpjetTilt.ForwardSpeedFactor=1.0      ; floating point value
JumpjetTilt.SidewaysRotationFactor=1.0  ; floating point value
JumpjetTilt.SidewaysSpeedFactor=1.0     ; floating point value

[SOMEVEHICLE]                           ; VehicleType, with Locomotor=Jumpjet
JumpjetTilt=                            ; boolean, default to [AudioVisual] -> JumpjetTilt
JumpjetTilt.ForwardAccelFactor=         ; floating point value, default to [AudioVisual] -> JumpjetTilt.ForwardAccelFactor
JumpjetTilt.ForwardSpeedFactor=         ; floating point value, default to [AudioVisual] -> JumpjetTilt.ForwardSpeedFactor
JumpjetTilt.SidewaysRotationFactor=     ; floating point value, default to [AudioVisual] -> JumpjetTilt.SidewaysRotationFactor
JumpjetTilt.SidewaysSpeedFactor=        ; floating point value, default to [AudioVisual] -> JumpjetTilt.SidewaysSpeedFactor
```

### RA1-Style Multi-Turret and Multi-Barrel

![image](_static/images/multiTurretAndMultiBarrel.gif)
*Shogun Battleship in [Project Rush - Conquer](https://www.moddb.com/mods/project-rush-conquer)*

- Vehicles can now draw and fire the same turret at multiple positions (RA1-style multi-turret) and draw multiple barrels for each turret, only supports regular VXL vehicles.
  - `ExtraTurretCount` controls how many extra turret positions a unit has. `ExtraTurretOffsetX` controls the offset of the X-th turret position relative to the center of the unit. X is 0-based.
  - `ExtraBarrelCount` controls how many extra barrels each turret draws. `BarrelOffset` controls the offset distance of the main barrel relative to the center of the turret in the left-right direction (positive values shift left). `ExtraBarrelOffsetX` controls the offset distance of the X-th extra barrel of each turret relative to the center of the turret in the left-right direction (positive values shift left). X is 0-based.
  - `BarrelOverTurret` controls whether the barrel layer is always above the turret layer. Otherwise, the layer relationship will be judged according to the direction of the turret.
  - When a unit fires, it will first use the original turret to fire `BurstPerTurret` times, then switch to the 0th additional turret position to fire `BurstPerTurret` times, then switch to the 1st, and so on.
- The firing FLH is also calculated relative to the firing turret's position. If the unit's turret or barrel has recoil effects set, the turret/barrel index will be automatically calculated based on `Burst`.
- The firing position is essentially determined by the current `Burst`. If you want the rear turrets to fire, you need weapons with high `Burst`. For example, a battleship with 2 additional turret positions (3 turrets total) and `BurstPerTurret=3` would need at least `Burst=9` to allow all turrets to fire completely once. The same applies to barrels on each turret.

In `artmd.ini`:
```ini
[SOMEVEHICLE]               ; VehicleType
BarrelOverTurret=           ; boolean
BarrelOffset=0              ; integer
ExtraBarrelCount=0          ; integer
ExtraBarrelOffsetX=0        ; integer
ExtraTurretCount=0          ; integer
ExtraTurretOffsetX=0,0,0    ; integer - Forward,Lateral,Height
BurstPerTurret=0            ; integer
```

```{note}
This is essentially designed to restore multi-turrets in RA1, not to help you make a Zantos. Therefore, features like different turrets using different weapons/targeting separately/calculating cooldown separately/having separate health are not within the scope of this function. Please use techno attachment for such requirements.
```

### Turret Response

- When the vehicle loses its target, you can customize whether to align the turret direction with the vehicle body.
  - If VehicleType has `Speed=0` or `MovementRestrictedTo` prevents it from moving on the cell, the default value is no; in other cases, it is yes.

In `rulesmd.ini`:
```ini
[SOMEVEHICLE]       ; VehicleType
TurretResponse=     ; boolean
```

### Turretless Shape Vehicle FireUp

![image](_static/images/vehiclefireup.gif)
*Use the pre-firing animation effect for Shape vehicle-type mecha units in **Zero Boundary** by @[Stormsulfur](https://space.bilibili.com/11638715/lists/5358986)*

- `Voxel=no` turretless vehicles now support the use of `FireUp`.
 - `FireUp.ResetInRetarget` determines whether a vehicle's FireUp count is reset when its target changes. Forced to be `yes` when there is no target.

In `artmd.ini`:
```ini
[SOMEVEHICLE]                   ; VehicleType
FireUp=                         ; integer
FireUp.ResetInRetarget=true     ; boolean
```

## Warheads

```{hint}
All new Warhead effects
- Can be used with `CellSpread` and Ares' GenericWarhead superweapon where applicable.
- Cannot be used with `MindControl.Permanent=yes` of Ares.
- Respect `Verses` where applicable unless `EffectsRequireVerses` is set to `false`.
- If target has an active [shield](#shields), its armor type is used instead unless warhead can penetrate the shield.
```

### Allow merging AOE damage to buildings into one

- Warheads are now able to damage building only once by merging the AOE damage when setting `MergeBuildingDamage` to true, which default to `[CombatDamage] -> MergeBuildingDamage`.

In `rulesmd.ini`:
```ini
[CombatDamage]
MergeBuildingDamage=false    ; boolean

[SOMEWARHEAD]                ; WarheadType
MergeBuildingDamage=         ; boolean
```

```{note}
- This is different from `CellSpread.MaxAffect`.
- Due to the rounding of damage, there may be a slight increase in damage.
```

### Allow warhead to only affect invoker

- In the past, modders used many methods such as `Dropping` and extremely small `CellSpread` to prevent a weapon fired by a unit from affecting others, thereby achieving complex combination logic. However, existing methods merely reduced the range of affected objects through various means. Now, you can directly use the following flag to check whether the victim is the unit itself:
  - `AffectsInvokerOnly` can be used to make the affected object only the unit itself.
  - `AffectsInvokerOnly.Reverse` can be used to exclude the unit from the affected objects.
  - `AffectsInvokerOnly.IgnoreInvokerState` can be used to determine whether to consistently avoid affecting other objects regardless of the unit's state.

```ini
[CombatDamage]
AffectsInvokerOnly.IgnoreInvokerState=true  ; boolean

[SOMEWARHEAD]                               ; WarheadType
AffectsInvokerOnly=false                    ; boolean
AffectsInvokerOnly.Reverse=false            ; boolean
AffectsInvokerOnly.IgnoreInvokerState=      ; boolean, default to [CombatDamage] -> AffectsInvokerOnly.IgnoreInvokerState
```

```{hint}
When pure damage effects use `AffectsInvokerOnly`, it still checks settings such as `DamageSelf` and [`AllowDamageOnSelf`](Fixed-or-Improved-Logics.md#allowing-damage-dealt-to-firer)—they default to false; if left unchanged, this will produce a scenario where `AffectsInvokerOnly` builds a set containing only the invoker, while `DamageSelf` and `AllowDamageOnSelf` build a set excluding the invoker object, and the intersection of these two sets is empty—so ultimately it still will not deal damage to the invoker. Warhead effects will follow the damage transfer when [`ApplyPerTargetEffectsOnDetonate=false`](New-or-Enhanced-Logics.md#toggle-per-target-warhead-effects-apply-timing), and at that time they also follow this same rule.
```

### Break Mind Control on impact

![image](_static/images/remove-mc.gif)
*Mind control break warhead being utilized in [RA2: Reboot](https://www.moddb.com/mods/reboot)*

- Warheads can now break mind control (doesn't apply to perma-MC-ed objects).
- Both `RemoveMindControl` and `MindControl.Permanent` will remove the target's original conventional mind control effect and play the `MindClearedSound` sound effect. This can now be configured via `RemoveMindControl.Silent`, which defaults to `[AudioVisual] -> RemoveMindControl.Silent` for removing conventional mind control, and defaults to `[AudioVisual] -> MindControl.Permanent.ReplaceSilent` for cases where permanent mind control replaces conventional mind control.

```{hint}
You can simply use this flag to reduce some noise, or play another sound effect at the same time when muting the original sound effect...
```

In `rulesmd.ini`:
```ini
[AudioVisual]
RemoveMindControl.Silent=false             ; boolean
MindControl.Permanent.ReplaceSilent=false  ; boolean

[SOMEWARHEAD]                              ; WarheadType
RemoveMindControl=false                    ; boolean
RemoveMindControl.Silent=                  ; boolean, normal removal defaults to [AudioVisual] -> RemoveMindControl.Silent, permanent replacement defaults to [AudioVisual] -> MindControl.Permanent.ReplaceSilent
```

### CellSpread enhancement

- In vanilla, the damage area of an AOE warhead is spherical. In some case, e.g. you want to make a warhead superweapon buff all units in an area, the affectted range for air units is always smaller than ground units. Now you can use a new flag `CellSpread.Cylinder` to overcome this problem.
- `AffectsAir` allow you to make a warhead only damage the units with height more than 208.
- `AffectsGround` allow you to make a warhead only damage the units with height less than 208.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]              ; WarheadType
CellSpread.Cylinder=false  ; boolean
AffectsAir=true            ; boolean
AffectsGround=true         ; boolean
```

```{note}
- These features do not override the effects of the ares flag `DamageAirThreshold`: A warhead with `CellSpread.Cylinder` detonating on floor will not affect units in air, unless it has `DamageAirThreshold=-1`.
- These will also affect application of Phobos' Warhead effects where relevant. Due to technical constraints Ares' Warhead effects such as EMP and Iron Curtain are excluded.
```

### Chance-based extra damage or Warhead detonation / 'critical hits'

- Warheads can now apply additional chance-based damage or Warhead detonation ('critical hits') with the ability to customize chance, damage, affected targets, affected target HP threshold and animations of critical hit.
  - `Crit.Chance` determines chance for a critical hit to occur. By default this is checked once when the Warhead is detonated and every target that is susceptible to critical hits will be affected. If `Crit.ApplyChancePerTarget` is set, then whether or not the chance roll is successful is determined individually for each target.
  - `Crit.ExtraDamage` determines the damage dealt by the critical hit. If `Crit.Warhead` is set, the damage is used to detonate the specified Warhead on each affected target, otherwise the damage is directly dealt based on current Warhead's `Verses` settings.
  - `Crit.ExtraDamage.ApplyFirepowerMult` determines whether or not the critical hit damage should multiply the TechnoType's firepower multipliers.
  - `Crit.Warhead` can be used to set a Warhead to detonate instead of using current Warhead.
  - `Crit.Warhead.FullDetonation` controls whether or not the Warhead is detonated fully on the targets (as part of a dummy weapon) or simply deals area damage and applies Phobos' Warhead effects.
  - `Crit.AffectsTarget` can be used to customize types of targets that this Warhead can deal critical hits against. Critical hits cannot affect empty cells or cells containing only TerrainTypes, overlays etc.
  - `Crit.AffectsHouse` can be used to customize houses that this Warhead can deal critical hits against.
  - `Crit.AffectsBelowPercent` and `Crit.AffectsAbovePercent` can be used to set the health percentage that targets must be above and/or below/equal to respectively to be affected by critical hits. If target has zero health left this check is bypassed.
  - `Crit.AnimList` can be used to set a list of animations used instead of Warhead's `AnimList` if Warhead deals a critical hit to even one target. If `Crit.AnimList.PickRandom` is set (defaults to `AnimList.PickRandom`) then the animation is chosen randomly from the list. If `Crit.AnimList.CreateAll` is set (defaults to `AnimList.CreateAll`), all animations from the list are created.
    - `Crit.AnimOnAffectedTargets`, if set, makes the animation(s) from `Crit.AnimList` play on each affected target *in addition* to animation from Warhead's `AnimList` playing as normal instead of replacing `AnimList` animation. Note that because these animations are independent from `AnimList`, `Crit.AnimList.PickRandom` and `Crit.AnimList.CreateAll` will not default to their `AnimList` counterparts here and need to be explicitly set if needed.
  - `Crit.ActiveChanceAnims` can be used to set animation to be always displayed at the Warhead's detonation coordinates if the current Warhead has a chance to critically hit. If more than one animation is listed, a random one is selected.
  - `Crit.SuppressWhenIntercepted`, if set, prevents critical hits from occuring at all if the warhead was detonated from a [projectile that was intercepted](#projectile-interception-logic).
  - `ImmuneToCrit` can be set on TechnoTypes and ShieldTypes to make them immune to critical hits. You can also add `CRITIMMUNE` to the TechnoTypes' `VeteranAbilities` and `EliteAbilities` to grant them immunity when promoting.
  - You can add `CRITCHANCE` to `VeteranAbilities` and `EliteAbilities` to adjust the critical hit chance of this TechnoType.

```{hint}
- Abilities from `VeteranAbilities` keep working at elite level, and `EliteAbilities` are added on top, matching how vanilla abilities accumulate.
- `VeteranCritChance` will be applied to the chance calculation. Values greater than `1.0` increase the chance, values smaller than `1.0` decrease it, and `1.0` (the default) leaves it unchanged.
```

In `rulesmd.ini`:
```ini
[General]
VeteranCritChance=1.0                      ; floating point value

[CombatDamage]
Crit.ApplyChancePerTarget=false            ; boolean
Crit.ExtraDamage.ApplyFirepowerMult=false  ; boolean
Crit.AnimOnAffectedTargets=false           ; boolean
Crit.SuppressWhenIntercepted=false         ; boolean

[SOMEWARHEAD]                              ; WarheadType
Crit.Chance=0.0                            ; floating point value, percents or absolute (0.0-1.0)
Crit.ApplyChancePerTarget=                 ; boolean, default to [CombatDamage] -> Crit.ApplyChancePerTarget
Crit.ExtraDamage=0                         ; integer
Crit.ExtraDamage.ApplyFirepowerMult=       ; boolean, default to [CombatDamage] -> Crit.ExtraDamage.ApplyFirepowerMult
Crit.Warhead=                              ; WarheadType
Crit.Warhead.FullDetonation=true           ; boolean
Crit.AffectsTarget=all                     ; List of Affected Target Enumeration (none|land|water|infantry|units|buildings|all)
Crit.AffectsHouse=all                      ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
Crit.AffectsBelowPercent=1.0               ; floating point value, percents or absolute (0.0-1.0)
Crit.AffectsAbovePercent=0.0               ; floating point value, percents or absolute (0.0-1.0)
Crit.AnimList=                             ; List of AnimationTypes
Crit.AnimList.PickRandom=                  ; boolean
Crit.AnimList.CreateAll=                   ; boolean
Crit.ActiveChanceAnims=                    ; List of AnimationTypes
Crit.AnimOnAffectedTargets=                ; boolean, default to [CombatDamage] -> Crit.AnimOnAffectedTargets
Crit.SuppressWhenIntercepted=              ; boolean, default to [CombatDamage] -> Crit.SuppressWhenIntercepted

[SOMETECHNO]                               ; TechnoType
ImmuneToCrit=false                         ; boolean

[SOMETECHNO]                               ; TechnoType, with VeteranAbilities and/or EliteAbilities containing CRITCHANCE.
VeteranCritChance=                         ; floating point value, multiplier, default to [General] -> VeteranCritChance
```

```{warning}
If you set `Crit.Warhead` to the same Warhead it is defined on, or create a chain of Warheads with it that loops back to the first one there is a possibility for the game to get stuck in a loop and freeze or crash afterwards.
```

### Change target Owner on impact

- Warheads can now change targets owner to warhead's owner.
- `ChangeOwner.SetAsMindControl` makes the effect work like permanent mind control, which respects `ImmuneToPsionics`.
  - `ChangeOwner.MindControlAnim` determines the mind control anim of this effect, which respects `MindControlRingOffset`.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                               ; WarheadType
ChangeOwner=false                           ; boolean
ChangeOwner.SetAsMindControl=false          ; boolean
ChangeOwner.MindControlAnim=                ; Animation
```

### Convert TechnoType on impact

![image](_static/images/convertwh.gif)
*Vehicle version of Genetic Converter in [NanoStorm](https://www.bilibili.com/opus/896077937747427433)*

- Warheads can now change TechnoTypes of affected units to other Types in the same category (infantry to infantry, vehicles to vehicles, aircraft to aircraft).
  - `ConvertN.From` (where N is 0, 1, 2...) specifies which TechnoTypes are valid for conversion. This entry can have many types listed, meanging that many types will be converted at once. When no types are included, conversion will affect all valid targets.
  - `ConvertN.To` specifies the TechnoType which is the result of conversion.
  - `ConvertN.AffectsHouse` specifies whose units can be converted.
  - `Convert.From`, `Convert.To` and `Convert.AffectsHouse` (without numbers) are a valid alternative to `Convert0.From`, `Convert0.To` and `Convert0.AffectsHouse` if only one pair is specified.

In example, this warhead would convert all affected owned and friendly `SOLDIERA` and `SOLDIERB` to `NEWSOLDIER`:
```ini
[ExampleWH]
Convert.From=SOLDIERA,SOLDIERB
Convert.To=NEWSOLDIER
Convert.AffectsHouse=team
```

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                   ; WarheadType
ConvertN.From=                  ; List of TechnoTypes
ConvertN.To=                    ; TechnoType
ConvertN.AffectsHouse=all       ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
; where N = 0, 1, 2, ...
; or
Convert.From=                   ; List of TechnoTypes
Convert.To=                     ; TechnoType
Convert.AffectsHouse=all        ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
```

```{warning}
This feature has the same limitations as [Ares' Type Conversion](https://ares-developers.github.io/Ares-docs/new/typeconversion.html). This feature does not support BuildingTypes.
```

```{warning}
This feature requires Ares 3.0 or higher to function! When Ares 3.0+ is not detected, not all properties of a unit may be updated.
```

### Custom Mind Control Animation

- Allows Warheads to play custom `MindControl.Anim`.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                         ; WarheadType
MindControl.Anim=                     ; Animation, defaults to [CombatDamage] -> ControlledAnimationType
```

### Custom 'SplashList' on Warheads

![image](_static/images/splashlist-01.gif)
- Allows Warheads to play custom water splash animations. See vanilla's [Conventional](https://www.modenc.renegadeprojects.com/Conventional) system here. `SplashList.PickRandom` can be set to true to pick a random animation to play from the list.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                ; WarheadType
SplashList=                  ; List of AnimationTypes, default to [CombatDamage] -> SplashList
SplashList.PickRandom=false  ; boolean
```

### Customize whether warhead can prevent crew escape from techno

- Now you can customize on warheads whether to prevent survivors/passengers/occupant infantry from appearing when destroying a target.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                          ; WarheadType
PreventCrewEscape=false                ; boolean
PreventPassengerEscape=false           ; boolean
PreventOccupantEscape=false            ; boolean
```

### Damage multipliers

- Warheads are now able to define the extra damage multiplier for owner house, ally houses and enemy houses.
  - `DamageOwnerMultiplier.NotAffectsEnemies` and `DamageAlliesMultiplier.NotAffectsEnemies` is used as the default value if `AffectsEnemies=false` is set on the warhead.
  - `DamageOwnerMultiplier.Berzerk` , `DamageAlliesMultiplier.Berzerk` and `DamageEnemiesMultiplier.Berzerk` is used when the techno is in berzerk.
- An extra damage multiplier based on the firer or target's health percentage will be added to the total multiplier. To be elaborate: the damage multiplier will firstly increased by the firer's health percentage multiplies `DamageSourceHealthMultiplier`, then increased by the target's health percentage multiplies `DamageTargetHealthMultiplier`.
- These multipliers will not affect damage with ignore defenses like `Suicide`.etc .

In `rulesmd.ini`:
```ini
[CombatDamage]
DamageOwnerMultiplier=1.0                                  ; floating point value
DamageAlliesMultiplier=1.0                                 ; floating point value
DamageEnemiesMultiplier=1.0                                ; floating point value
DamageOwnerMultiplier.NotAffectsEnemies=                   ; floating point value, default to [CombatDamage] -> DamageOwnerMultiplier
DamageAlliesMultiplier.NotAffectsEnemies=                  ; floating point value, default to [CombatDamage] -> DamageAlliesMultiplier
DamageOwnerMultiplier.Berzerk=                             ; floating point value, default to [CombatDamage] -> DamageOwnerMultiplier
DamageAlliesMultiplier.Berzerk=                            ; floating point value, default to [CombatDamage] -> DamageAlliesMultiplier
DamageEnemiesMultiplier.Berzerk=                           ; floating point value, default to [CombatDamage] -> DamageEnemiesMultiplier

[SOMEWARHEAD]                                              ; WarheadType
DamageOwnerMultiplier=                                     ; floating point value, default to [CombatDamage] -> DamageOwnerMultiplier or [CombatDamage] -> DamageOwnerMultiplier.NotAffectsEnemies, depending on AffectsEnemies
DamageAlliesMultiplier=                                    ; floating point value, default to [CombatDamage] -> DamageAlliesMultiplier or [CombatDamage] -> DamageAlliesMultiplier.NotAffectsEnemies, depending on AffectsEnemies
DamageEnemiesMultiplier=                                   ; floating point value, default to [CombatDamage] -> DamageEnemiesMultiplier
DamageOwnerMultiplier.Berzerk=                             ; floating point value, default to [CombatDamage] -> DamageOwnerMultiplier.Berzerk
DamageAlliesMultiplier.Berzerk=                            ; floating point value, default to [CombatDamage] -> DamageAlliesMultiplier.Berzerk
DamageEnemiesMultiplier.Berzerk=                           ; floating point value, default to [CombatDamage] -> DamageEnemiesMultiplier.Berzerk
DamageSourceHealthMultiplier=0.0                           ; floating point value
DamageTargetHealthMultiplier=0.0                           ; floating point value
```

```{note}
`DamageAlliesMultiplier` won't affect your own units like `AffectsAllies` did.
```

### Damage technos underground

- Now you can make the warhead damage technos underground!
  - To allow weapons to target underground technos, you need [AU](#attack-technos-underground).
- Notice that if the projectile detonates underground, its animation effect may look strange.
  - You can use `[WarheadType] -> PlayAnimUnderground=false` to prevent the warhead animation from playing when the projectile detonates underground.
  - You can also use `[WarheadType] -> PlayAnimAboveSurface=true` to make the warhead animation play on the ground directly above when the projectile detonates underground.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                         ; WarheadType
AffectsUnderground=false              ; boolean
PlayAnimUnderground=true              ; boolean
PlayAnimAboveSurface=false            ; boolean
```

### Detonate ivan bomb on impact

![image](_static/images/IvanBombDetonate.gif)
*Ivan detonated the bomb via deploy*

- Now you can detonate planted Ivan bombs using custom werhead.
  - `IvanBomb.Detonate.SameInvokerOnly` can be used to configure whether the warhead can detonate ivan bombs only if they come from the same invoker.
  - `IvanBomb.Detonate.PenetratesTransport` can be used to configure whether the warhead can detonate ivan bombs on a unit that is inside a transport. The bomb will explode after the unit is unloaded.
  - `IvanBomb.Detonate.PenetratesGarrison` can be used to configure whether the warhead can detonate ivan bombs on a unit that is inside a building. The bomb will explode after the unit leaves the building.
  - `IvanBomb.Detonate.AffectsParasite` can be used to configure whether the warhead can detonate IvanBombs on a parasite. the bomb will explode after the parasite leave the victim.
  - `IvanBomb.Detonate.AffectTypes` can be used to configure Ivan bombs from which TechnoType can be detonated by warhead, use empty for all types.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                                ; WarheadType
IvanBomb.Detonate=false                      ; boolean
IvanBomb.Detonate.SameInvokerOnly=true       ; boolean
IvanBomb.Detonate.PenetratesTransport=false  ; boolean
IvanBomb.Detonate.PenetratesGarrison=false   ; boolean
IvanBomb.Detonate.AffectsParasite=false      ; boolean
IvanBomb.Detonate.AffectTypes=               ; List of TechnoTypes
```

```{note}
`IvanBomb.Detonate.AffectTypes` doesn't work if the owner of the Ivan bomb is dead. This may change in future.
```

### Detonate Warhead on all objects on map

- Setting `DetonateOnAllMapObjects` to true allows a Warhead that is detonated by a projectile (for an example, this excludes things like animation `Warhead` and Ares' GenericWarhead superweapon but includes `Crit.Warhead` and animation `Weapon`) and consequently any `AirburstWeapon/ShrapnelWeapon` that may follow to detonate on each object currently alive and existing on the map regardless of its actual target, with optional filters. Note that this is done immediately prior Warhead detonation so after `PreImpactAnim` *(Ares feature)* has been displayed.
  - `DetonateOnAllMapObjects.Full` customizes whether or not the Warhead is detonated fully on the targets (as part of a dummy weapon) or simply deals area damage and applies Phobos' Warhead effects.
  - `DetonateOnAllMapObjects.AffectsTarget` is used to filter which types of targets (TechnoTypes) are considered valid and must be set to a valid value other than `none` for this feature to work. Only `none`, `all`, `aircraft`, `buildings`, `infantry` and `units` are valid values. This is set to `none` by default as inclusion of all object types can be performance-heavy.
  - `DetonateOnAllMapObjects.AffectsHouse` is used to filter which houses targets can belong to be considered valid and must be set to a valid value other than `none` for this feature to work. Only applicable if the house that fired the projectile is known. This is set to `none` by default as inclusion of all houses can be performance-heavy.
  - `DetonateOnAllMapObjects.AffectTypes` can be used to list specific TechnoTypes to be considered as valid targets. If any valid TechnoTypes are listed, then only matching objects will be targeted. Note that `DetonateOnAllMapObjects.AffectsTarget` and `DetonateOnAllMapObjects.AffectsHouse` take priority over this setting.
  - `DetonateOnAllMapObjects.IgnoreTypes` can be used to list specific TechnoTypes to be never considered as valid targets.
  - `DetonateOnAllMapObjects.RequireVerses`, if set to true, only considers targets whose armor type the warhead has non-zero `Verses` value against as valid. On targets with active shields, shield's armor type is used unless the Warhead has `Shield.Penetrate=true`. This is checked after all other filters listed above.

 In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                                ; WarheadType
DetonateOnAllMapObjects=false                ; boolean
DetonateOnAllMapObjects.Full=true            ; boolean
DetonateOnAllMapObjects.AffectsTarget=none   ; List of Affected Target Enumeration (none|aircraft|buildings|infantry|units|all)
DetonateOnAllMapObjects.AffectsHouse=none    ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
DetonateOnAllMapObjects.AffectTypes=         ; List of TechnoTypes
DetonateOnAllMapObjects.IgnoreTypes=         ; List of TechnoTypes
DetonateOnAllMapObjects.RequireVerses=false  ; boolean
```

```{warning}
While this feature can provide better performance than a large `CellSpread` value, it still has potential to slow down the game, especially if used in conjunction with things like animations, alpha lights etc. Modder discretion and use of the filter keys (`AffectsTarget/House/Types` etc.) is advised.
```

### Fire weapon when Warhead kills something

- `KillWeapon` will be fired at the target TechnoType's location once it's killed by this Warhead.
- `KillWeapon.OnFirer` will be fired at the attacker's location once the target TechnoType is killed by this Warhead. If the source of this Warhead is not another TechnoType, `KillWeapon.OnFirer` will not be fired.
- `KillWeapon.AffectsHouse` / `KillWeapon.OnFirer.AffectsHouse` and `KillWeapon.AffectsTarget` / `KillWeapon.OnFirer.AffectsTarget` can be used to filter which houses targets can belong to and which types of targets are be considered valid for `KillWeapon` and `KillWeapon.OnFirer` respectively.
  - If the source of this Warhead is not another TechnoType, `KillWeapon` will be fired regardless of the target's house or type.
- If a TechnoType has `SuppressKillWeapons` set to true, it will not trigger `KillWeapon` or `KillWeapon.OnFirer` upon being killed. `SuppressKillWeapons.Types` can be used to list WeaponTypes affected by this, if none are listed all WeaponTypes are affected.

 In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                         ; WarheadType
KillWeapon=                           ; WeaponType
KillWeapon.OnFirer=                   ; WeaponType
KillWeapon.AffectsHouse=all           ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
KillWeapon.OnFirer.AffectsHouse=all   ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
KillWeapon.AffectsTarget=all          ; List of Affected Target Enumeration (none|aircraft|buildings|infantry|units|all)
KillWeapon.OnFirer.AffectsTarget=all  ; List of Affected Target Enumeration (none|aircraft|buildings|infantry|units|all)

[SOMETECHNO]                          ; TechnoType
SuppressKillWeapons=false             ; boolean
SuppressKillWeapons.Types=            ; List of WeaponTypes
```

### Generate credits on impact

![image](_static/images/hackerfinallyworks-01.gif)
*`TransactMoney` used in [Rise of the East](https://www.moddb.com/mods/riseoftheeast)*

- Warheads can now give credits to its owner at impact.
  - `TransactMoney.Display` can be set to display the amount of credits given or deducted. The number is displayed in green if given, red if deducted and will move upwards after appearing.
    - `TransactMoney.Display.AtFirer` if set, makes the credits display appear on firer instead of target. If set and firer is not known, it will display at target regardless.
    - `TransactMoney.Display.Houses` determines which houses can see the credits display.
    - `TransactMoney.Display.Offset` is additional pixel offset for the center of the credits display, by default `0,0` at target's/firer's center.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                        ; WarheadType
TransactMoney=0                      ; integer - credits added or subtracted
TransactMoney.Display=false          ; boolean
TransactMoney.Display.AtFirer=false  ; boolean
TransactMoney.Display.Houses=all     ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
TransactMoney.Display.Offset=0,0     ; X,Y, pixels relative to default
```

### Iron Curtain & Force Shield damage penetration

- It is now possible to have Warhead be able to deal damage to Iron Curtained and/or Force Shielded objects. `PenetratesForceShield` defaults to value of `PenetratesIronCurtain`.
  - Note that this does not affect any Warhead effects other than those adjacent to damage (e.g `Psychedelic`) and things like debris generation and detonation of `AirburstWeapon` that do not normally occur if the hit was nullified.
  - Negative damage bypasses invulnerability by default. An explicit or inherited `false` for the applicable penetration setting blocks negative damage as well.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                ; WarheadType
PenetratesIronCurtain=       ; boolean
PenetratesForceShield=       ; boolean
```

### Launch superweapons on impact

- Superweapons can now be launched when a warhead is detonated.
  - `LaunchSW` specifies the superweapons to launch when the warhead is detonated. If superweapon has negative `Money.Amount`, the firing house must have enough credits in order for it to be fired.
  - `LaunchSW.RealLaunch` controls whether the owner who fired the warhead must own all listed superweapons. Otherwise they will be launched out of nowhere.
  - `LaunchSW.IgnoreInhibitors` ignores `SW.Inhibitors`/`SW.AnyInhibitor` of each superweapon, otherwise only non-inhibited superweapons are launched.
  - `LaunchSW.IgnoreDesignators` ignores `SW.Designators` / `SW.AnyDesignator` respectively.
  - `LaunchSW.DisplayMoney` can be set to display the amount of credits given or deducted by the launched superweapon by `Money.Amount`. The number is displayed in green if given, red if deducted and will move upwards after appearing.
    - `LaunchSW.DisplayMoney.Houses` determines which houses can see the credits display.
    - `LaunchSW.DisplayMoney.Offset` is additional pixel offset for the center of the credits display, by default `0,0` at superweapon's target cell.

```{note}
- For animation warheads/weapons to take effect, `Damage.DealtByInvoker` must be set.
- The superweapons are launched on the *cell* where the warhead is detonated, instead of being click-fired.
```

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                     ; WarheadType
LaunchSW=                         ; List of SuperWeaponTypes
LaunchSW.RealLaunch=true          ; boolean
LaunchSW.IgnoreInhibitors=false   ; boolean
LaunchSW.IgnoreDesignators=true   ; boolean
LaunchSW.DisplayMoney=false       ; boolean
LaunchSW.DisplayMoney.Houses=all  ; Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
LaunchSW.DisplayMoney.Offset=0,0  ; X,Y, pixels relative to default
```

```{warning}
Due to the nature of some superweapon types, not all superweapons are suitable for launch. **Please use with caution!**
```

### Modify ammo on impact

- When this warhead detonates, it increases the ammo of affected targets by the set amount; a negative value decreases it.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]   ; WarheadType
Ammo=0          ; integer
```

```{note}
This will not raise the ammo above the maximum defined by `[TechnoType] -> Ammo=`, nor below 0.
```

### Parasite removal

- By default if unit takes negative damage from a Warhead (before `Verses` are calculated), any parasites infecting it are removed and deleted. This behaviour can now be customized to disable the removal for negative damage, or enable it for any arbitrary warhead.
- `RemoveParasite.Allow` can be used to define which parasites can be removed.
- `RemoveParasite.Disallow` can be used to define which parasites cannot be removed.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]             ; WarheadType
RemoveParasite=           ; boolean
RemoveParasite.Allow=     ; List of TechnoTypes
RemoveParasite.Disallow=  ; List of TechnoTypes
```

### Penetrates damage on transporter

- Warheads can now damage passenger on impact.
  - If `PenetratesTransport.Level` of warhead larger than `PenetratesTransport.Level` of target and it's passengers, it will enable penetrates damage logic on passenger.
  - `PenetratesTransport.PassThrough` is the chance of penetration, actual chance will multiply by `PenetratesTransport.PassThroughMultiplier` of target.
  - `PenetratesTransport.FatalRate` is the chance of one hit kill passenger, actual change will multiply by `PenetratesTransport.FatalRateMultiplier` of target.
  - `PenetratesTransport.DamageAll` control whether it will damage all passengers or random one passenger in transport.
  - `PenetratesTransport.DamageMultiplier` is multiplier of damage on passenger.
  - `PenetratesTransport.CleanSound` will play when all passengers has been killed.

In `rulesmd.ini`:
```ini
[CombatDamage]
PenetratesTransport.Level=10                    ; integer

[SOMEWARHEAD]                                   ; WarheadType
PenetratesTransport.Level=0                     ; integer
PenetratesTransport.PassThrough=1.0             ; double
PenetratesTransport.FatalRate=0.0               ; double
PenetratesTransport.DamageMultiplier=1.0        ; double
PenetratesTransport.DamageAll=false             ; boolean
PenetratesTransport.CleanSound=                 ; sound entry

[SOMETECHNO]                                    ; TechnoType
PenetratesTransport.Level=                      ; integer, default to [CombatDamage] -> PenetratesTransport.Level
PenetratesTransport.PassThroughMultiplier=1.0   ; double
PenetratesTransport.FatalRateMultiplier=1.0     ; double
PenetratesTransport.DamageMultiplier=1.0        ; double
```

### Remove disguise on impact

- Warheads can now remove disguise from disguised spies or mirage tanks. This will work even if the disguised was acquired by default through `PermaDisguise`.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]         ; WarheadType
RemoveDisguise=false  ; boolean
```

### Return warhead

- For each techno affected by this warhead, a warhead owned by the target techno will be detonated at the owner of the original warhead.
  - `ReturnWarhead` determines the warhead that'll 'return' to the original owner from the target.
  - `ReturnWarhead.Damage` determines the damage dealt by the return warhead.
  - `ReturnWarhead.Chance` determines chance for a return warhead to occur. By default this is checked once when the original warhead is detonated and every target that is susceptible to triggering a return warhead will be affected. If `ReturnWarhead.ApplyChancePerTarget` is set, then whether or not the chance roll is successful is determined individually for each target.
  - `ReturnWarhead.FullDetonation` controls whether or not the return warhead is detonated fully on the original owner (as part of a dummy weapon) or simply deals area damage and applies Phobos' Warhead effects.
  - `ReturnWarhead.AffectsTarget` can be used to customize types of targets that original warhead can trigger a return warhead. Return warhead cannot affect empty cells or cells containing only TerrainTypes, overlays etc.
  - `ReturnWarhead.AffectsHouse` can be used to customize houses that original warhead can trigger a return warhead.

In `rulesmd.ini`:
```ini
[CombatDamage]
ReturnWarhead.ApplyChancePerTarget=false    ; boolean

[SOMEWARHEAD]                               ; WarheadType
ReturnWarhead=                              ; WarheadType
ReturnWarhead.Damage=0                      ; integer
ReturnWarhead.Chance=0.0                    ; floating point value, percents or absolute (0.0-1.0)
ReturnWarhead.ApplyChancePerTarget=         ; boolean, default to [CombatDamage] -> ReturnWarhead.ApplyChancePerTarget
ReturnWarhead.FullDetonation=true           ; boolean
ReturnWarhead.AffectsTarget=all             ; List of Affected Target Enumeration (none|land|water|infantry|units|buildings|all)
ReturnWarhead.AffectsHouse=all              ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
```

```{warning}
If you set `ReturnWarhead` to the same Warhead it is defined on, or create a chain of Warheads with it that loops back to the first one there is a possibility for the game to get stuck in a loop and freeze or crash afterwards.
```

### Reveal map for owner on impact

- Warheads can now reveal an area or the entire map on impact.
  - Reveal only applies to the owner of the warhead.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]  ; WarheadType
Reveal=0       ; integer, range in cells
```

```{note}
Negative values mean reveal the entire map.
```

### Reverse engineer warhead

- Warheads can now uses the reverse-engineering logic *(Ares feature)* , the technology of the victim will be reversed.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]          ; WarheadType
ReverseEngineer=false  ; boolean
```

```{warning}
This feature requires Ares 3.0 or higher to function!
```

### Sell or undeploy building on impact

- Warheads with `BuildingSell` can now sell buildings with build up image. It has a higher priority than `BuildingUndeploy`.
  - `BuildingSell.IgnoreUnsellable` controls whether to ignore all possible situations where sales may be disabled except for build up image.
- Warheads with `BuildingUndeploy` can now undeploy buildings with `UndeploysInto`.
  - `BuildingUndeploy.Leave` controls whether need to let them move to low threat locations nearby. The threat degree here is calculated using the technos' cost. If a nearby techno has no primary weapons or is owned by your allies, it will not be included.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                        ; WarheadType
BuildingSell=false                   ; boolean
BuildingSell.IgnoreUnsellable=false  ; boolean
BuildingUndeploy=false               ; boolean
BuildingUndeploy.Leave=false         ; boolean
```

### Shroud map for enemies on impact

- Warheads can now shroud an area or the entire map on impact.
  - Shroud only applies to enemies of the warhead owner.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]  ; WarheadType
CreateGap=0    ; integer, range in cells
```

```{note}
Negative values mean shroud the entire map.
```

### Spawn powerup crate

- Warheads can now spawn powerup crates of specified type(s) on their impact cells (if free, or nearby cells if occupied something other than a crate) akin to map trigger action `108 Create Crate`.
  - `SpawnsCrateN` where N is a number starting from 0, parsed until no key is found can be used to define the type of crate spawned.
  - `SpawnsCrateN.Weight` is a number that determines relative weighting of spawning corresponding crate type vs. other listed ones (0 is no chance, higher means higher probability) defaulting to 1 if not defined.
  - `SpawnsCrate.Type/Weight` is an alias for `SpawnsCrate0.Type/Weight` if latter is not set.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]            ; WarheadType
SpawnsCrate(N).Type=     ; Powerup crate type enum (money|unit|healbase|cloak|explosion|napalm|squad|reveal|armor|speed|firepower|icbm|invulnerability|veteran|ionstorm|gas|tiberium|pod)
SpawnsCrate(N).Weight=1  ; integer
```

### Taunt warhead

- Now you can use the following tags to make the warhead "taunt" the target, override its current mission, and force it to attack the source of the damage.
  - The taunted target will behaves like doing retaliation.
  - If there is no source unit for the damage, the taunt will not take effect.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]    ; WarheadType
Taunt=false      ; boolean
```

### Toggle per-target warhead effects apply timing

- Now you can set the following flag to `false` to apply the **Phobos** warhead effects that take effect on each target when taking damage, rather than when the projectiles detonate.
  - This will allow such effects to be applied through damage without projectiles, including but not limited to damage from particles, vanilla radiation, and Ares' `GenericWarhead` superweapon.
  - This will also cause all effects that can completely prevent damage to also prevent these warhead effects, including but not limited to `DamageSelf`, `DamageAirThreshold`, `AffectsAllies`, `AffectsAir`.
  - If you use a warhead with `CellSpread` to damage a building multiple times, then these effects will be applied multiple times. If you don't want this to happen, use [`MergeBuildingDamage`](#allow-merging-aoe-damage-to-buildings-into-one).
  - The affected effects include:
    - [Remove mind-control](#break-mind-control-on-impact)
    - [Change owner](#change-target-owner-on-impact)
    - [Type conversion](#convert-technotype-on-impact)
    - [`BuildingSell` & `BuildingUndeploy`](#sell-or-undeploy-building-on-impact)
    - [`RemoveDisguise`](#remove-disguise-on-impact)
    - [`ReverseEngineer`](#reverse-engineer-warhead)
    - [`Taunt`](#taunt-warhead)
    - [Penetrates damage on transporter](#penetrates-damage-on-transporter)
    - [Detonate ivan bomb](#detonate-ivan-bomb-on-impact)
    - [Modify shield](#shields)
    - [Modify attach-effects](#attached-effects)
    - [Modify ammo on impact](#modify-ammo-on-impact)
    - [Critical hits](#chance-based-extra-damage-or-warhead-detonation--critical-hits)
      - Due to technical reasons, `Crit.SuppressWhenIntercepted=false` and `Crit.ApplyChancePerTarget=true` will be forced to use.
    - [Return warhead](#return-warhead)
      - Due to technical reasons, `ReturnWarhead.ApplyChancePerTarget=true` will be forced to use.

In `rulesmd.ini`:
```ini
[CombatDamage]                        ; WarheadType
ApplyPerTargetEffectsOnDetonate=true  ; boolean

[SOMEWARHEAD]                         ; WarheadType
ApplyPerTargetEffectsOnDetonate=      ; boolean, default to [CombatDamage] -> ApplyPerTargetEffectsOnDetonate
```

```{note}
- Ares' warhead effects, such as EMP or IronCurtain warhead, will not be affected.
- Ares' warhead effect controllers, such as `EffectsRequireDamage`, only affect Ares' effects. So they have nothing to do with this.
```

### Trigger specific NotHuman infantry Death anim sequence

- Warheads are now able to trigger specific `NotHuman=yes` infantry `Death` anim sequence using the corresponding tag. It's value represents sequences from `Die1` to `Die5`.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]            ; WarheadType
NotHuman.DeathSequence=  ; integer (1 to 5)
```

### Unlimbo detonate warhead

![Unlimbo Detonate](_static/images/unlimbodetonate.gif)
*Unlimbo Detonate used in **The Call of the Panic Spear** by @[Octagonal prism](https://space.bilibili.com/360577336)*

- `UnlimboDetonate` allows units that have fired weapons with `LimboLaunch=yes` to reappear.
  - `UnlimboDetonate.ForceLocation` allows units to forcefully appear at the projectile explosion location, otherwise they will search for other available cells.
  - `UnlimboDetonate.KeepTarget` allows units to retain their original attack target when they reappear.
  - `UnlimboDetonate.KeepSelected` allows units to retain their original selected state when they appear.

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]                          ; WarheadType
UnlimboDetonate=false                  ; boolean
UnlimboDetonate.ForceLocation=false    ; boolean
UnlimboDetonate.KeepTarget=true        ; boolean
UnlimboDetonate.KeepSelected=true      ; boolean
```

```{warning}
`UnlimboDetonate` cannot be used in conjunction with `Parasite`.
```

### Warhead that can not kill

- Warheads can now damage the enemy without killing them (minimum health will be 1).

In `rulesmd.ini`:
```ini
[SOMEWARHEAD]  ; WarheadType
CanKill=true   ; boolean
```

## Weapons

### Allow Laser drawing position update

- Now you can define via `LaserPositionUpdate` whether the endpoints of a laser drawing are updated during its duration.
  - `None`: No update.
  - `Firer`: The start point follows the firer's FLH; if the firer dies, the update stops.
    - Since the FLH of `DiskLaser` actually determines the center of the ring, in this scenario, during the update process, the direction of the line connecting the beam's starting point to the center is fixed relative to the ground and the distance is constant - that is, the starting point will still remain on the ring.
  - `Target`: The end point follows the target; if the target object dies, the update stops.
  - `All`: Equivalent to specifying both `Firer` and `Target`.
- `LaserPositionUpdate.StopOnFirerConvert` determines whether the laser source stops updating when the firer transforms. If set to false (default), the laser will continue to update using the transformed unit's corresponding parameters.

```{note}
For a sub-weapon created by `ShrapnelWeapon` or `AirburstWeapon`, its start point is the position where the parent weapon detonates, not the firer's FLH.
- If `Firer` is set, it will be treated as `None`.
- If `All` is set, it will be treated as `Target`.
```

In `rulesmd.ini`:
```ini
[AudioVisual]
LaserPositionUpdate.StopOnFirerConvert=false  ; boolean

[SOMEWEAPON]                                  ; WeaponType with IsLaser=yes or DiskLaser=yes
LaserPositionUpdate=none                      ; Position Follow Enumeration (none|firer|target|all)
LaserPositionUpdate.StopOnFirerConvert=false  ; boolean, default to [AudioVisual] -> LaserPositionUpdate.StopOnFirerConvert
```

```{warning}
If the weapon sets this logic to a non-`None` value while also using other logics that change the drawing position, such as `FlakScatter` and `VisualScatter`, then after initially drawing the laser according to those other logics, the drawing position will be forced to change due to the update rules.
```

### AreaFire target customization

- You can now specify how AreaFire weapon picks its target. By default it targets the base cell the firer is currently on, but this can now be changed to fire on the firer itself or at a random cell within the radius of the weapon's `Range` by setting `AreaFire.Target` to `self` or `random` respectively.
- `AreaFire.Target=self` respects normal targeting rules (Warhead `Verses` etc.) against the firer itself.
- `AreaFire.Target=random` ignores cells that are ineligible or contain ineligible objects based on listed values in weapon's `CanTarget` & `CanTargetHouses`.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]          ; WeaponType
AreaFire.Target=base  ; AreaFire Target Enumeration (base|self|random)
```

### Attack non-threatening structures (Weapon)

- `AttackNoThreatBuildings` permits shooters to attack non-threatening structures. This setting overrides other configurations.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                ; WeaponType
AttackNoThreatBuildings=    ; boolean
```

### Burst delay customizations

- `Burst.Delays` allows specifying weapon-specific burst shot delays. Takes precedence over the old `BurstDelayX` logic available on VehicleTypes, functions with Infantry & BuildingType weapons (AircraftTypes are not supported due to their weapon firing system being completely different) and allows every shot of `Burst` to have a separate delay instead of only first four shots.
  - If no delay is defined for a shot, it falls back to last delay value defined (f.ex `Burst=3` and `Burst.Delays=10` would use 10 as delay for all shots).
  - Using `-1` as delay reverts back to old logic (`BurstDelay0-3` for VehicleTypes if available or random value between 3-5 otherwise) for that shot.
- `Burst.FireWithinSequence` is only used if the weapon is fired by InfantryType or `Voxel=no` turretless VehicleType, and setting it to true allows infantry/vehicle to fire multiple `Burst` shots within same firing sequence.
  - First shot is always fired at sequence frame determined by firing frame controls on InfantryType image (`FireUp` et al).
  - Following shots come at intervals determined by `Burst.Delays` (with minimum delay of 1 frame) or random delay between 3 to 5 frames if not defined. Note that if next shot would be fired at a frame that is beyond the firing sequence's length, burst shot count is reset and weapon starts reloading.
  - Burst shot counter is not immediately reset if firing is ceased mid-sequence after at least one shot, but the frame at which each burst shot is fired will not be influenced by this (in other words, resuming firing afterward without weapon reload taking place would restart firing sequence but no firing will take place until the frame at which next burst shot should be fired is hit).

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                    ; WeaponType
Burst.Delays=-1                 ; integer - burst delays (comma-separated) for shots in order from first to last.
Burst.FireWithinSequence=false  ; boolean
```

### Burst without delay

- In vanilla, vehicles and infantry will only fire once in one frame, even if their `ROF` or `BurstDelay` is set to 0. Now you can force units to fire all bursts in one frame by setting the `Burst.NoDelay` to true.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]          ; WeaponType
Burst.NoDelay=false   ; boolean
```

```{note}
- This is useless for buildings and aircraft.
- This will ignore `Burst.Delays` setting.
```

### Customize whether weapon can target iron-curtained technos

- In vanilla, computer players always don't attack iron-curtained technos. Now you can customize it.
  - `CanTarget.IronCurtained` affects human player, `CanTargetAI.IronCurtained` affects computer.
  - `AutoTarget.IronCurtained` determines whether player-controlled technos can fire at iron-curtained objects positively. Computer will ignore this setting while only following `CanTarget.IronCurtained`.

In `rulesmd.ini`:
```ini
[CombatDamage]
CanTarget.IronCurtained=true        ; boolean
CanTargetAI.IronCurtained=false     ; boolean
AutoTarget.IronCurtained=true       ; boolean

[SOMEWEAPON]                        ; WeaponType
CanTarget.IronCurtained=            ; boolean, default to [CombatDamage] -> CanTarget.IronCurtained for human player and CanTargetAI.IronCurtained for computer
AutoTarget.IronCurtained=           ; boolean, default to [CombatDamage] -> AutoTarget.IronCurtained
```

### Customize whether weapon can target driver-killed vehicles

- In Ares, you cannot skip certain objectives based on whether a unit's driver is dead; this feature has now been added (requires at least Ares 3.0).
  - `CanTarget.DriverKilled` allows to attack units whose drivers have been killed.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                       ; WeaponType
CanTarget.DriverKilled=true        ; boolean
```

### Delayed firing

- It is possible to have any weapon fire with a delay by setting `DelayedFire.Duration` on a WeaponType - it supports a single integer or two comma-separated ones for a random range to pick value from.
  - If `DelayedFire.SkipInTransport` is set to true and firer is in a transport, no delay is applied to firing.
  - `DelayedFire.Animation` can be used to define animation to create when the delay timer starts. `DelayedFire.OpenToppedAnimation` is used instead if set if the firer is in a transport.
    - If `DelayedFire.AnimIsAttached` is set to true, the animation is attached to the firing TechnoType. If `DelayedFire.RemoveAnimOnNoDelay` is also set to true the animation is removed when the duration expires or firing is interrupted regardless of its remaining lifetime.
    - `DelayedFire.AnimOffset` can be used to override the weapon's firing coordinates / FLH for the animation's position.
    - `DelayedFire.AnimOnTurret` determines whether or not the animation's position is calculated relative to firer's body or turret (only if it has one).
    - If `DelayedFire.CenterAnimOnFirer` is set the animation is created at the firer's center rather than at the firing coordinates.
  - If the weapon was fired by InfantryType and `DelayedFire.PauseFiringSequence` is set to true, the infantry's firing sequence animation is paused when it hits the firing frame defined by `FireUp/Prone` or `SecondaryFire/Prone` in its `artmd.ini` entry until the delay timer has expired.
  - If the weapon has `Burst` > 1 and `DelayedFire.OnlyOnInitialBurst` set to true, the delay occurs only before the initial burst shot. Note that if using Ares, `Burst` index does not reset if firing is interrupted or the firer loses target, meaning it will be able to resume firing without waiting for the delay.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                           ; WeaponType
DelayedFire.Duration=                  ; integer - single or comma-sep. range (game frames)
DelayedFire.SkipInTransport=false      ; boolean
DelayedFire.Animation=                 ; Animation
DelayedFire.OpenToppedAnimation=       ; Animation
DelayedFire.AnimIsAttached=true        ; boolean
DelayedFire.AnimOffset=                ; integer - Forward,Lateral,Height
DelayedFire.AnimOnTurret=true          ; boolean
DelayedFire.CenterAnimOnFirer=false    ; boolean
DelayedFire.RemoveAnimOnNoDelay=false  ; boolean
DelayedFire.PauseFiringSequence=false  ; boolean
DelayedFire.OnlyOnInitialBurst=false   ; boolean
```

```{note}
AircraftTypes, due to their different attack patterns, will not wait for the delay to expire before attempting to fire and will instead continue without firing if the delay is too long.
```

### Extra range

- Now you can adjust weapon's range when the firer or target are under specific conditions. Only work during the attack process and cannot affect other behaviors such as path finding.
- `ExtraRange.TargetMoving` grants the weapon extra range when the target is in a moving state.
  - `ExtraRange.TargetMoving.CloseRangeOnly` is used to restrict whether the global default value only applies to units with `CloseRange=yes`.
- `ExtraRange.FirerMoving` grants the weapon extra range when the firer is in a moving state.
- `ExtraRange.Prefiring` grants the weapon extra range when the firer is in a pre-firing state, including:
    - Vehicles with tags such as `FiringSyncFrame%d`.
    - Aircraft that are firing.
    - Buildings with tags such as `IsAnimDelayedFire`.
    - Infantry with tags such as `FireUp`.
    - Any unit with [`DelayedFire`](#delayed-firing).
  - `ExtraRange.Prefiring.IncludeBurst` is used to decide whether the execution of burst is considered as being in a pre-firing state.

In `rulesmd.ini`:
```ini
[General]
ExtraRange.TargetMoving=0.0                     ; floating point value, range in cells
ExtraRange.TargetMoving.CloseRangeOnly=false    ; boolean
ExtraRange.FirerMoving=0.0                      ; floating point value, range in cells
ExtraRange.Prefiring=0.0                        ; floating point value, range in cells
ExtraRange.Prefiring.IncludeBurst=true          ; boolean

[SOMEWEAPON]                                    ; WeaponType
ExtraRange.TargetMoving=                        ; floating point value, range in cells, the default values refer to the descriptions above
ExtraRange.FirerMoving=                         ; floating point value, range in cells, default to [General] -> ExtraRange.FirerMoving
ExtraRange.Prefiring=                           ; floating point value, range in cells, default to [General] -> ExtraRange.Prefiring
ExtraRange.Prefiring.IncludeBurst=              ; boolean, default to [General] -> ExtraRange.Prefiring.IncludeBurst
```

```{note}
- In vanilla, melee units have difficulty attacking enemies that are moving away, even if they have a slightly higher speed than their targets. This is because the game's pathfinding algorithm searches for a firing position in units of cells, which creates an unacceptable error for melee units, causing the targets to move out of range before they can get close.
- Units with various forms of pre-firing behavior have similar problems. The target may move out of range before they fire.
- This feature can solve the above issues.
```

### Extra warhead detonations

- It is now possible to have same weapon detonate multiple Warheads on impact by listing `ExtraWarheads`. The warheads are detonated at same location as the main one, after it in listed order. This only works in cases where a projectile has been fired by a weapon and still remembers it when it is detonated (due to currently existing technical limitations, this excludes `AirburstWeapon`).
  - `ExtraWarheads.DamageOverrides` can be used to override the weapon's `Damage` for the extra Warhead detonations. Value from position matching the position from `ExtraWarheads` is used if found, or last listed value if not found. If list is empty, WeaponType `Damage` is used.
  - `ExtraWarheads.DetonationChances` can be used to customize the chance of each extra Warhead detonation occuring. Value from position matching the position from `ExtraWarheads` is used if found, or last listed value if not found. If list is empty, every extra Warhead detonation is guaranteed to occur.
  - `ExtraWarheads.FullDetonation` can be used to customize whether or not each individual Warhead is detonated fully (as part of a dummy weapon) or simply deals area damage and applies Phobos' Warhead effects. Value from position matching the position from `ExtraWarheads` is used if found, or last listed value if not found. If list is empty, defaults to true.
  - Note that the listed Warheads must be listed in `[Warheads]` for them to work.
- These warheads can be made random with these optional tags. The game will randomly choose only a single warhead from the list for each roll chance provided.
  - `ExtraWarheads.RollChances` lists chances of each "dice roll" happening. Valid values range from 0% (never happens) to 100% (always happens). Defaults to a single sure roll.
  - `ExtraWarheads.RandomWeightsN` lists the weights for each "dice roll" that increase the probability of picking a specific warhead. Valid values are 0 (don't pick) and above (the higher value, the bigger the likelyhood). `RandomWeights` are a valid alias for `RandomWeights0`. If a roll attempt doesn't have weights specified, the last weights will be used.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                      ; WeaponType
ExtraWarheads=                    ; List of WarheadTypes
ExtraWarheads.DamageOverrides=    ; List of integers
ExtraWarheads.DetonationChances=  ; List of floating-point values (percentage or absolute)
ExtraWarheads.FullDetonation=     ; List of booleans
ExtraWarheads.RollChances=        ; List of percentages
ExtraWarheads.RandomWeightsN=     ; List of integers
```

### Feedback weapon

![image](_static/images/feedbackweapon.gif)
*`FeedbackWeapon` used to apply healing aura upon firing a weapon in [Project Phantom](https://www.moddb.com/mods/project-phantom)*

- You can now specify an auxiliary weapon to be fired on the firer itself when a weapon is fired.
  - `FireInTransport` setting of the feedback weapon is respected to determine if it can be fired when the original weapon is fired from inside `OpenTopped=true` transport. If feedback weapon is fired, it is fired on the transport. `OpenToppedDamageMultiplier` is not applied on feedback weapons.

In `rulesmd.ini`:
```ini
[SOMEWEAPON]     ; WeaponType
FeedbackWeapon=  ; WeaponType
```

### Keep Range After Firing

- Technos can maintain a suitable distance after firing if `KeepRange` is not set to 0.
  - `KeepRange` controls how long the distance to maintain when the techno's ROF timer is ticking. What is actually read is its absolute value. If it is a positive value, it will be stayed outside this distance, just like it has a special `MinimumRange` after firing. If it is a negative value, it will be kept as close as possible to this distance, just like it has a special `Range` after firing. In addition, if the effective range section is too small, it will be considered unable to fire. It is best to have an effective range of 1.0, and 2.0 is best for Infantry.
    - `KeepRange.AllowAI` controls whether this function is effective for computer.
    - `KeepRange.AllowPlayer` controls whether this function is effective for human.
    - The function won't take effect if the techno's rearm time left is shorter than `KeepRange.EarlyStopFrame`.

```{note}
That is to say, the total duration of executing KeepRange equals the value of weapon `ROF` minus the value of `KeepRange.EarlyStopFrame`.
```

In `rulesmd.ini`:
```ini
[General]
KeepRange.AllowAI=false       ; boolean
KeepRange.AllowPlayer=false   ; boolean
KeepRange.EarlyStopFrame=0    ; integer

[SOMEWEAPON]                  ; WeaponType
KeepRange=0                   ; floating point value
KeepRange.AllowAI=            ; boolean, default to [General] -> KeepRange.AllowAI
KeepRange.AllowPlayer=        ; boolean, default to [General] -> KeepRange.AllowPlayer
KeepRange.EarlyStopFrame=     ; integer, default to [General] -> KeepRange.EarlyStopFrame
```

### Make units try turning to target when firing with `OmniFire=yes`

- The unit will try to turn the body to target even firing with `OmniFire=yes`.
  - Jumpjets are recommended to have the same value of body `ROT` and `JumpjetTurnRate`.

In `rulesmd.ini`:
```ini
[General]
OmniFire.TurnToTarget=false  ; boolean

[SOMEWEAPON]                 ; WeaponType, with OmniFire=yes
OmniFire.TurnToTarget=       ; boolean, default to [General] -> OmniFire.TurnToTarget
```

### Radiation enhancements

- In addition to allowing custom radiation types, several enhancements are also available to the default radiation type defined in `[Radiation]`, such as ability to set owner & invoker or deal damage against buildings. See [Custom Radiation Types](#custom-radiation-types) for more details.

### Range finding in cylinder

- In vanilla, technos in air will ignore the distance in Z axis when checking if the target is in range. Now you can use the following flags to make technos always range finding like that.
- `[General] -> CylinderRangefinding` controls this globally, and can be customized per weapon type.
- Mind that set the flags to `false` meaning "use default" rather than "disable". Technos in air will always range finding in cylinder like vanilla, despite what you set.

In `rulesmd.ini`:
```ini
[General]
CylinderRangefinding=false        ; boolean

[SOMEWEAPON]                      ; WeaponType
CylinderRangefinding=             ; boolean
```

### Strafing aircraft weapon customization

![image](_static/images/strafing-01.gif)
*Strafing aircraft weapon customization in [Project Phantom](https://www.moddb.com/mods/project-phantom)*

- Some of the behavior of strafing aircraft weapons can now be customized.
  - `Strafing` controls if the aircraft can strafe when firing at the target. Default to `true` if the projectile's `ROT` < 2 and `Inviso=false` without `Trajectory`, otherwise `false`.
  - `Strafing.Shots` controls the number of times the weapon is fired during a single strafe run, defaults to 5 if not set. `Ammo` is only deducted at the end of the strafe run, regardless of the number of shots fired.
  - `Strafing.SimulateBurst` controls whether or not the shots fired during strafing simulate behavior of `Burst`, allowing for alternating firing offset. Only takes effect if weapon has `Burst` set to 1 or undefined.
  - `Strafing.UseAmmoPerShot`, if set to `true` overrides the usual behaviour of only deducting ammo after a strafing run and instead doing it after each individual shot.
  - `Strafing.TargetCell` controls whether the aircraft will change the target of this round to the ground after firing the first shot, to ensure that all `Strafing.Shots` can be dropped. That is, the `Strafing` will not be interrupted by the premature death of the target.
  - `Strafing.EndDelay` can be used to override the delay after firing last shot in strafing run before aircraft resumes another strafing run or returns to base. Defaults to (Weapon `Range` * 256 + 1024) / Aircraft `Speed`. Note that using a short delay with aircraft that can do multiple strafing runs with their ammo can cause undesired behaviour like dancing around or facing weird way depending on other factors like ROF and/or movement speed.
  - `Strafing.CheckRange` can be used to customize whether or not the aircraft checks if assigned targets are in range of firing. If set to true, if assigned an out-of-range target during strafing run, the run is interrupted and aircraft moves towards the new target. Otherwise aircraft will fire its weapons normally ignoring range checks. Defaults to false for projectiles with `ROT=0`, `Vertical=true` or `Parachuted=true` and no other trajectory types e.g `Arcing=true`, `Inviso=true`, custom `Trajectory`, otherwise true.
- There is a special case for aircraft spawned by `Type=SpyPlane` superweapons on `SpyPlane Approach` or `SpyPlane Overfly` mission where `Strafing.Shots` only if explicitly set on its primary weapon, determines the maximum number of times the map revealing effect can activate irregardless of other factors.

In `rulesmd.ini`:
```ini
[General]
Strafing.SimulateBurst=false   ; boolean
Strafing.UseAmmoPerShot=false  ; boolean
Strafing.TargetCell=false      ; boolean

[SOMEWEAPON]                   ; WeaponType
Strafing=                      ; boolean
Strafing.Shots=                ; integer
Strafing.SimulateBurst=        ; boolean, default to [General] -> Strafing.SimulateBurst
Strafing.UseAmmoPerShot=       ; boolean, default to [General] -> Strafing.UseAmmoPerShot
Strafing.TargetCell=           ; boolean, default to [General] -> Strafing.TargetCell
Strafing.EndDelay=             ; integer, game frames
Strafing.CheckRange=           ; boolean
```

### Visual effect scatter

- You can now add a random offset to visual effect's (`IsLaser=true`, `IsElectricBolt=true` or `IsRadBeam=true`) target location if set `VisualScatter` to true.

In `rulesmd.ini`:
```ini
[AudioVisual]
VisualScatter.Min=0.03  ; floating point value, distance in cells
VisualScatter.Max=0.13  ; floating point value, distance in cells

[SOMEWEAPON]            ; WeaponType
VisualScatter=false     ; boolean
```

```{note}
This function is only used as an additional scattering visual display, which is different from `BallisticScatter.(Min/Max)` and can be used simultaneously, without affecting the actual explosion position of the projectile.
```

### Weapon targeting filter

![image](_static/images/weaponfilter.gif)
*`Weapon target filter - different weapon used against enemies & allies as well as units & buildings in [Project Phantom](https://www.moddb.com/mods/project-phantom)*

- You can now specify which targets or houses a weapon can fire at. This also affects weapon selection, other than certain special cases where the selection is fixed.
  - `CanTarget.MaxHealth` and `CanTarget.MinHealth` set health percentage thresholds for allowed targets (TechnoTypes only) that the target's health must be above and/or below/equal to, respectively. If target has zero health left this check is bypassed.
  - `neutral` can be used to specifically allow the targeting of neutral houses (houses whose type has `MultiplayPassive=yes`).

In `rulesmd.ini`:
```ini
[SOMEWEAPON]                ; WeaponType
CanTarget=all               ; List of Affected Target Enumeration (none|land|water|empty|infantry|units|buildings|all)
CanTargetHouses=all         ; List of Affected House Enumeration (none|owner/self|allies/ally|team|enemies/enemy|neutral|all)
CanTarget.MaxHealth=1.0     ; floating point value, percents or absolute
CanTarget.MinHealth=0.0     ; floating point value, percents or absolute
CanTargetVeterancy=all      ; List of Affected Veterancy Enumeration (none|rookie|veteran|elite|all)
```

```{note}
`CanTarget` explicitly requires either `all` or `empty` to be listed for the weapon to be able to fire at cells containing no TechnoTypes.
```
