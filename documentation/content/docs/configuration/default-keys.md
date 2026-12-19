---
title: "Default keys"
bookToC: false
---

# {{% param "title" %}}

## Preface

When it comes to mods with non-standard commands that the player wants to have bound to the key, there's no easy and trusty way to provide the default bindings for these commands. Opposing Force and Counter Strike both introduce custom user commands and they provide their own **config.cfg** files. This means that your Half-Life settings (like keybindings, user name, sensitivity, etc.) are not carried over to these games making you to manually reapply the changes if you want to have the same custom controls and other settings in all games.

Featureful SDK introduces some custom commands, like `nightvision`, `recruit_followers` and `disband_followers`, so the mods based on Featureful SDK face the same problem if the developer wants these commands to be bound by default.

The BURN movement controls use this mechanism too: `SHIFT` is the default acceleration key (`+accelerate`, with `+speed` retained as an alias), while `ALT` is the default walk key (`+walk`). Existing user bindings are not overwritten.

The actions are also available in the in-game **Options → Keyboard** menu. The mod ships `gfx/shell/kb_act.lst` with **Acceleration** (`+accelerate`) and **Walk** (`+walk`) entries, and `gfx/shell/kb_def.lst` maps them to **Shift** and **Alt** when the player restores the default controls. Players can select either action in the menu and press a new key to rebind it.

## BURN movement controls

- **Shift** holds acceleration. The existing `+speed` command remains an alias, so a pre-existing Shift-to-`+speed` bind continues to work.
- **Left Alt** is the default `+walk` key. It selects the HL2-style walk speed of 150 units/second and keeps the slower view-turning behavior.
- Movement uses a modified HL2-style speed profile: **150** units/second walking, **245** normal running, and **370** acceleration. Forward, diagonal and lateral movement share one vector-length cap; there is no separate strafe multiplier. Existing weapon-specific speed restrictions remain in effect.
- Sprint works during ordinary jumps and falls and stays active when landing. It is unavailable during walk mode, crouch/duck, water, ladder, noclip, train, frozen/dead/spectator states, use interactions, rope movement, and movement-suppressed states. While Shift remains held, acceleration is retried every usercmd and automatically starts or resumes as soon as the movement mode allows it. Pressing Shift while acceleration is unavailable plays `common/wpn_denyselect.wav` locally only once for that key press; retries and later mode changes do not repeat the deny sound.
- Footstep timing keeps the cadence from the previous speed profile: ordinary movement uses 400 ms, while valid acceleration uses 300 ms. The ordinary interval does not change when strafing without acceleration. Ducking adds 100 ms; ladder steps use 350 ms plus the ladder 100 ms adjustment, and wading steps use 600 ms. Material-specific footstep samples and volume selection remain unchanged.

Another problem with Half-Life's config distributed by default is that it doesn't specify any keys bound to `slot6`, `slot7`, etc. commands. Which means that if you want to use weapon slots past 5 (which is possible in Featureful SDK) you also face the problem of players not being able to directly use these slots unless they change their settings.

Featureful SDK comes with a solution that allows to avoid distributing the custom **config.cfg** while still providing the default bindings, without the fear of rebinding the player's keys that have already been bound to something else.

## default_keys.cfg

The **default_keys.cfg** can be used to define the commands and the default keys bound to them.

The format is simple as `"<command>" "desired key"` on each line.

Example:

```c
"slot6" "6"
"slot7" "7"
"nightvision" "n"
"+accelerate" "SHIFT"
"+walk" "ALT"
"nightvision" "h"
"recruit_followers" "z"
"disband_followers" "x"
"impulse 1" "m"
```

Upon loading the game it will do the following checks:

1. Check if the command is already bound on some key/button. If it's true nothing will be done for this command. E.g. the user might have bound some keys to `slot6` and `slot7` in their Half-Life config. Or it's not the first time the user launches the mod and all commands have already been bound.
2. Check if the desired key/button is unbound. If it's already bound to something, another desired key will be used (if provided). In the example above we set desired keys for `nightvision` command to `n` and `h`, so if the player already has something bound to the `n` key (e.g. the `noclip` command), the `nightvision` will be bound to `h`. If the latter is already bound to something as well it won't do anything leaving the command not bound to any key.
3. The first desired unbound key will be bound to the specified command.

{{% hint info %}}
The default keybindings are applied during the client initialization (in the game menu) in GoldSource. On Xash3D due to the design differences the default keybindings will be applied only once the player is in the actual game (i.e. on some map).
{{% /hint %}}

{{% hint info %}}
The custom `impulse` commands are meant for map-specific actions that can be set up via the [trigger_impulse]({{< ref trigger_impulse >}}).
{{% /hint %}}

## Adding new commands to the options menu

You probably want to add new commands to **gfx/shell/kb_act.lst** and **gfx/shell/kb_def.lst**

Read also: [TWHL article on setting game strings](https://twhl.info/wiki/page/Tutorial%3A_Setting_up_a_Mod%3A_Part_3_-_Game_Strings_%28Steam%29)
