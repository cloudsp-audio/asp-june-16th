# ASP June-16th Chorus User Manual

![ASP June-16th Chorus](images/plugin.png)

ASP June-16th Chorus is a free stereo chorus plugin by ClouDSP. It is a model of the chorus built into
a classic analog synthesizer of the early 1980s: three buttons that turn a plain, flat sound into a
wide, warm and moving one, with the soft background noise of old circuits if you want it.

**Inspired by the chorus of the Roland Juno-60.**

This manual explains every control, gives you some starting points, and answers common questions.
You do not need to know the original hardware to use it.

## Contents

1. [What it is](#1-what-it-is)
2. [Installing](#2-installing)
3. [Quick start](#3-quick-start)
4. [The front panel](#4-the-front-panel)
5. [The special trick: from shimmer to vibrato with one fader](#5-the-special-trick-from-shimmer-to-vibrato-with-one-fader)
6. [The top bar](#6-the-top-bar)
7. [Presets](#7-presets)
8. [Mouse and keyboard](#8-mouse-and-keyboard)
9. [Starting points](#9-starting-points)
10. [How it measures](#10-how-it-measures)
11. [Troubleshooting and questions](#11-troubleshooting-and-questions)
12. [Licence and independence](#12-licence-and-independence)

---

## 1. What it is

A *chorus* makes one sound seem like several playing together. It copies the sound, delays the copy by
a few thousandths of a second, and keeps changing that delay. The changing delay makes the pitch of
the copy drift slightly up and down. Mixed with the original, it sounds like a second player who is
almost, but not exactly, in tune and in time.

ASP June-16th Chorus makes two copies, one for the left side and one for the right. When the left copy
drifts up, the right one drifts down. That is where the width comes from.

You choose between three types:

- **I**: slow and gentle. A soft shimmer.
- **II**: the same kind of movement, but faster, so you hear it more clearly.
- **I+II**: a fast wobble, close to vibrato or a rotating speaker.

### The original unit and how it is used

The unit that inspired this plugin is not a separate box. It is the chorus section of an analog
synthesizer that has only one oscillator per note. One oscillator alone sounds thin. The chorus made
it sound big, and for many players it became the most loved part of the instrument. The panel had no
knobs for it, just buttons, and its makers advised players to use both outputs, because the effect
lives in stereo.

Players use it mostly in three ways:

- **Make a thin sound rich.** Pads, strings and organ sounds from a simple synth get body and width.
- **Put a mono part in stereo.** A bass, an electric piano or a guitar that sits flat in the middle
  spreads out to both sides.
- **Add age.** The slow drift and the quiet noise give a clean digital sound some vintage character.

ASP June-16th Chorus is our own software model of this kind of circuit. It is not made by, or approved
by, any hardware maker.

What you get:

- Three chorus types, one click each.
- **Dry/Wet** and **Width** faders, which the original did not have.
- The circuit noise, which you can switch off, and a **Gate** that mutes it when nothing is playing.
- A **Mono Input** switch, for the centred input the original worked with, or your full stereo sound.
- Input and output trims, a separate Mix, A/B compare and factory presets.
- Optional oversampling (up to 4x), with separate settings for playback and for rendering, and no
  added latency.

### Our extra features (the top bar)

The strip above the panel holds tools the original did not have. Each is explained in
[The top bar](#6-the-top-bar).

| Feature | In one line |
|---|---|
| **Presets** | 12 factory settings sorted by chorus type, plus Default and your own. Load, save and browse them. |
| **A / B** | Two slots, to compare two settings at once. |
| **In and Out trims** | Set the level into and out of the plugin, -24 to +24 dB each. |
| **Link** | Moves In and Out in opposite directions, so the loudness stays about the same. |
| **Mix** | Blends the untouched original with everything the plugin does, 0 to 100 %. Not the same as Dry/Wet on the panel. |
| **Power (bypass)** | Switches the plugin off and on without clicks. |
| **Oversampling** | Runs the distortion stage at 2x or 4x for cleaner highs, at the cost of CPU. |
| **Menu** | Window size, graphics options, preset folder, help and About. |

Formats: VST3 and CLAP, for Windows, macOS and Linux. The plugin works on mono and stereo tracks, but
it needs a stereo output to sound wide.

---

## 2. Installing

Download the plugin from [Gumroad](https://cloudsp.gumroad.com/l/asp-june-16th). It is free: enter 0,
or pay what you like. Then copy the plugin file into your plugin folder:

| System | VST3 folder | CLAP folder |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

The files are called `ASP June-16th Chorus.vst3` and `ASP June-16th Chorus.clap`. Start your DAW and let it
scan for new plugins. The plugin is listed under **ClouDSP**, usually in the effects or
modulation group.

On Windows, the folders are inside `Program Files`, so copying into them needs administrator
rights.

### macOS: first start

The Mac builds are signed, but not yet with a paid Apple developer certificate, so macOS marks a
downloaded copy as "from an unidentified developer". After copying the plugin into your plugin
folder, clear that mark once in Terminal:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ASP June-16th Chorus.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"ASP June-16th Chorus.clap"
```

A plugin you build yourself on your own Mac does not need this.

### Files the plugin makes

| What | Where |
|---|---|
| Your presets | `Documents/ClouDSP/ASP June-16th Chorus/Presets` |
| Settings shared by all ClouDSP plugins | Windows: `%APPDATA%\ClouDSP\settings.json`<br>macOS: `~/Library/Application Support/ClouDSP/settings.json`<br>Linux: `~/.config/ClouDSP/settings.json` |

### Uninstalling

1. Close your DAW.
2. Delete the plugin files from the folders above.
3. If you also want to remove your presets and settings, delete the `ClouDSP` folders in
   Documents and in the settings location above. Copy your presets somewhere safe first.

---

## 3. Quick start

1. Put **ASP June-16th Chorus** on a track. A synth pad, an electric piano or a clean guitar shows it
   best.
2. Click **I**, **II** or **I+II** on the panel. The light above the button shows which one is on.
   Start with I.
3. Move **Dry/Wet**. At 20 to 30 % you get a light shimmer, at about 50 % the full chorus.
4. Play the part, then stop. If you hear a soft noise that bothers you, switch **Gate** on, or switch
   **Noise** off.
5. If your track was already in stereo and now sounds narrower, switch **Mono Input** off.
6. Click the lit button to hear the track without the plugin. Click it again to bring the chorus
   back.
7. If the plugin made the track louder, turn the **Out** trim down until the level matches. Louder
   almost always sounds "better", so compare at equal loudness.
8. Save your sound with **Save…** in the preset menu.

---

## 4. The front panel

![The front panel, numbered](images/overview-numbered.png)

| # | Control | Name in your DAW | What it does | Range |
|---|---|---|---|---|
| 1 | **Mono Input** | Mono Input | On (up): the left and right input are mixed to mono first. Off (down): your stereo input stays stereo. | On, Off |
| 2 | **I** | Chorus Mode | The slow, gentle chorus. | I, II, I+II (and Off, in your DAW) |
| 3 | **II** | Chorus Mode | The faster, clearer chorus. | |
| 4 | **I+II** | Chorus Mode | The fast wobble. | |
| 5 | **Lights** | | Show which type is on. All dark means the chorus is off. | |
| 6 | **Noise** | Noise | Adds the soft noise of the old circuit. | On, Off |
| 7 | **Gate** | Noise Gate | Mutes that noise while nothing is playing. | On, Off |
| 8 | **Dry/Wet** | Dry/Wet | Balance between the direct sound and the chorus copies. | 0 to 100 % |
| 9 | **Width** | Width | How far the sound spreads to the sides. | -100 to +100 % |

**Reading the panel.** The input switch says **MONO** and **STEREO**: MONO is Mono Input on. The left fader
runs from **DRY** to **WET**, the right one from **MONO** to **WIDE**: that is Width. In the middle of its travel
Width is at 0 %, the natural sound.

**Seeing a value.** Hover the mouse over a fader to see its exact value.

**Built-in starting values:** type I, Dry/Wet 50 %, Width 0 %, Noise on, Gate off, Mono Input on.

### The chorus types

![The chorus type buttons](images/section-types.png)

Only one type is on at a time. Click another button to change over. The sound glides to the new type
without a click.

**Click the lit button to turn the chorus off.** This bypasses the whole plugin, so it does the same as
the power icon in the top bar. Click any button to turn it on again with that type.

- **I** completes one slow up and down movement about every 2 seconds. Use it when you want
  width and warmth but should not notice an effect.
- **II** has the same depth of delay but takes only about 1.2 seconds per movement. Because it moves
  faster, the pitch drifts further, and you hear it.
- **I+II** is not I and II added together. It is a third sound of its own: about 10 wobbles
  every second.

### Dry/Wet

![The faders](images/section-faders.png)

- **0 %**: only the direct sound, no chorus. Noise and Mono Input still work.
- **20 to 30 %**: a light shimmer.
- **About 50 %**: the full, classic chorus. Direct sound and copies are both clearly there.
- **100 %**: only the copies. This is a wobbling vibrato. See
  [the special trick](#5-the-special-trick-from-shimmer-to-vibrato-with-one-fader).

Dry/Wet also changes the loudness a little; section 10 shows
[how much](#how-much-louder-does-the-chorus-make-the-sound).

### Dry/Wet or Mix?

There are two controls that sound alike. They do different things, and moving one never moves the
other.

| | **Dry/Wet** (fader on the panel) | **Mix** (knob in the top bar) |
|---|---|---|
| What it blends | The direct sound and the chorus copies, *inside* the chorus | Your untouched original and the *finished* sound of the plugin |
| At 0 % | No chorus, but Noise, Mono Input, Width and the trims still work | Exactly your original sound, nothing added |
| At 100 % | Only the chorus copies | The plugin's sound, as the panel sets it |
| Starts at | 50 % | 100 % |
| Use it for | Choosing how strong the chorus is | Making a finished setting milder, noise included |

In short: **set the chorus with Dry/Wet and leave Mix at 100 %.** Use Mix only when you like a setting
but want less of all of it.

### Width

Width works on the finished chorus sound.

- **0 %** (the middle) is the natural width. Nothing is made wider or narrower.
- **Above 0 %** spreads the sound further to the sides. At +100 % the difference between left and right
  is twice as strong.
- **Below 0 %** moves the sides towards the middle. At -100 % the output is mono, but you still hear the
  chorus moving.

Width never changes what you hear when left and right are added together in mono. So a wide setting does
not lose anything extra on a phone or a club system that plays mono.

### Mono Input

![The Mono Input switch](images/section-mono-input.png)

The original chorus had one input: the sum of all notes the synth played. Mono Input copies that.

- **On** (the start setting): left and right are mixed to mono before the chorus, and the chorus makes a
  new stereo sound. Best for mono parts, and for the most even, classic spread.
- **Off**: the left and the right input each get their own chorus. Use this on tracks that are already
  in stereo, such as a stereo pad or a whole mix, so that nothing moves to the middle.

Mono Input also changes the direct sound, not only the chorus.

### Noise and Gate

![The Noise and Gate switches](images/section-noise-and-gate.png)

Old chorus circuits are never silent. **Noise** adds that soft noise, and the chorus moves it around like
the rest of the sound. With type I and Dry/Wet at 50 % it sits at about -72 dBFS: hard to hear
under music, easy to hear in a pause.

- **Noise on, Gate off**: the noise is always there, also when your track is silent, as on the
  hardware.
- **Noise on, Gate on**: you hear the noise only while music plays. The gate opens when the input
  (after the In trim) is louder than -60 dBFS and closes a moment after the sound has faded.
- **Noise off**: a clean chorus. The Gate then has nothing to do.

The Gate only mutes the noise that the plugin adds. It never cuts your music, and it does not remove
noise that is already in your recording.

---

## 5. The special trick: from shimmer to vibrato with one fader

A chorus is two things added together: a steady sound and a copy whose pitch moves. What you hear
depends on the balance between them. So one fader, **Dry/Wet**, gives you three different effects:

| Dry/Wet | What you hear | Why |
|---|---|---|
| 15 to 30 % | **Shimmer** | The steady sound leads. The copies only add a soft edge and some width. |
| 40 to 60 % | **Chorus** | Both are strong. They sound like several players. |
| 90 to 100 % | **Vibrato** | The steady sound is gone or nearly gone. You hear the pitch itself go up and down. |

Try it on an electric piano or a clean guitar:

1. Load **Default** and switch **Noise** off, so you can listen closely.
2. Click **II** and set Dry/Wet to 20 %. The part gets wider, but you hardly notice an effect.
3. Move Dry/Wet up to 50 %. Now it is a clear chorus.
4. Move it to 100 %. The direct sound is gone and you hear the pitch itself move. When it goes up on the left,
   it goes down on the right.
5. Set **Width** to -100 %. Both copies now play in the middle and beat against each other. Move it back
   to 0 % to open the sound up again.
6. Click **I+II** and try Dry/Wet at 100 % and at 50 %. The first is a fast, nervous vibrato, the second
   is closer to a rotating speaker.

You can also automate it: bring Dry/Wet up in a chorus or a breakdown and down again in the verse.
In your DAW, choose the parameter called **Dry/Wet**, not **Mix**.

---

## 6. The top bar

The strip above the panel holds the tools the original hardware did not have.

![The top bar, numbered](images/top-bar-numbered.png)

| # | Control | What it does |
|---|---|---|
| 1 | **Previous / Next** | Loads the previous or next preset in the same folder. |
| 2 | **Preset name** | Shows the loaded preset. Click it to open the preset browser. |
| 3 | **A / B** | Two slots for comparing two settings. |
| 4 | **In** | Input trim, -24 to +24 dB. |
| 5 | **Link** | Links the In and Out trims. |
| 6 | **Out** | Output trim, -24 to +24 dB. |
| 7 | **Mix** | Blends the original (dry) and processed (wet) sound, 0 to 100%. |
| 8 | **Power** | Turns the plugin on and off (bypass). Lit means on. |
| 9 | **Oversampling** | Shows and sets the oversampling, for example "2x LP". |
| 10 | **Menu** | Settings, preset folder, help and information. |

### In, Out and Link

- **In** changes the level going into the chorus. More input drives the chorus copies harder, which adds
  warmth and, at high levels, audible distortion. The added noise stays the same, so a louder input
  also means less noise compared to the music.
- **Out** changes the level of the processed sound. Use it to match loudness when you compare
  with the plugin off.
- **Link** (the chain icon): when it is lit, In and Out move in opposite directions. Turn In up by
  3 dB and Out goes down by 3 dB, so you can change the drive without changing the loudness much.
  When you switch Link on, Out jumps to the opposite of In.

Both trims start at 0 dB, and Link starts off. Changes are smoothed, so they do not click. In your
DAW the trims are called **Input Trim** and **Output Trim**.

### Mix

**Mix** blends your untouched original with the finished sound of the plugin. 100% (the start value) is
only the plugin's sound, 0% is only the original. The chorus, the noise, Mono Input, Width and the In
and Out trims all belong to the plugin's sound, so at 0% you hear none of them.

Mix is not the **Dry/Wet** fader on the panel, and the two are not linked. Use Dry/Wet to choose how
strong the chorus is, and leave Mix at 100% unless you want less of everything. See
[Dry/Wet or Mix?](#drywet-or-mix)

### Power

The power icon turns the whole plugin on (lit) or off. It is the same control as the bypass button of
your DAW, and the same as clicking the lit type button on the panel. Your DAW shows it as **Active** or
**Bypassed**. Switching fades quickly (10 ms), so it does not click.

### A/B compare

A/B lets you try a change and compare it with what you had.

1. Start on **A** with a sound you like.
2. Click **B** and change something. A keeps the settings you had.
3. Click **A** and **B** to switch between the two.

**Copy A to B** in the menu makes B the same as A again. The A/B slots are saved with your project.
They are not part of presets.

### Oversampling

The chorus copies pass through a stage that distorts a little. Oversampling runs that stage at a higher
sample rate. This reduces aliasing (harsh, false high tones that distortion can create), at the cost of
more CPU. It matters most when you drive the plugin hard with bright sounds.

Click the oversampling button (9) to open its menu:

![The oversampling menu](images/section-oversampling-menu.png)

| Row | Choices | Starts at |
|---|---|---|
| **Real-time** (playback and recording) | 1x, 2x, 4x | 2x |
| **Offline** (render and export) | 1x, 2x, 4x | 4x |
| Phase (under each row) | Zero latency, Linear phase | No effect in this plugin |

If you have saved your own defaults in any ClouDSP plugin, the plugin starts with those instead.

- **Real-time** is used while you play and record. Keep it low to save CPU.
- **Offline** is used when your DAW renders or exports. It can be higher, because nothing has to
  run live.
- **The phase choice** is part of the menu that all ClouDSP plugins share. This plugin does not need it:
  it adds no latency and leaves the phase alone at every setting, so both choices sound the same.

The button shows the real-time setting, for example "2x LP" (LP is linear phase, ZL is zero latency).
The bottom of the menu shows the real-time latency, which is always 0 samples here. After an export, it
also shows how long the last offline render took and at which oversampling.

### The menu

Click the three-line icon (10) to open the menu.

| Item | What it does |
|---|---|
| **Settings > UI Scale** | Sets the window size: 75%, 85%, 100%, 150% or 200%. |
| **Settings > GPU Acceleration** | Draws the window with your graphics card (ticked) or in software (not ticked). Only shown when your system offers both. |
| **Settings > Animations** | When ticked, knobs and switches glide smoothly to new values, for example when a preset loads. Untick it to make them jump at once. |
| **Settings > Save Settings as Default…** | Saves the current oversampling, UI scale, GPU acceleration and animation settings for new instances of every ClouDSP plugin. It asks first. |
| **Copy A to B** | See [A/B compare](#ab-compare). |
| **Open Preset Folder** | Shows your preset folder in your file manager. |
| **Change Preset Folder…** | Chooses another folder for your presets. Your old presets stay where they are. |
| **Manual** | Opens this manual. |
| **Report a Problem…** | Opens a new issue page on GitHub with details about your system filled in, and copies the same details to the clipboard. You need a free GitHub account to send it. |
| **About** | Shows the version, build date, plugin format, system and DAW. **Check for Updates** (or a click on the version) asks GitHub whether a newer version exists and offers to open its release page, which links to the download on Gumroad. **GitHub** opens the plugin's page on GitHub, **Copy Info** copies the details, and **Licences & Credits** lists the open-source software inside the plugin. |
| **Support Development…** | Opens a page about supporting the project. |

**Privacy.** The plugin only goes online when you click **Check for Updates**, **Report a
Problem**, **GitHub**, **Support Development**, or a link in the About box. Nothing is sent when
the plugin loads, and nothing is checked in the background.

**Where the window settings are kept.** Oversampling, UI Scale, GPU Acceleration and Animations
are settings for your computer, not for a song. They are not saved in projects or presets. Each new
instance of the plugin starts with the settings saved by **Save Settings as Default** (or the
built-in ones), and a project you open later uses them too. To keep a change for the future, use
**Save Settings as Default**.

---

## 7. Presets

![The preset browser](images/preset-browser.png)

Click the preset name to open the preset browser. Folders open to the side when you point at them.
A tick marks the preset that is loaded. Point at a preset to read its notes, if it has any.

- When no preset is loaded, the bar shows **-init-**.
- A `*` and an underline after the name mean you have changed something since loading it.
- The arrows left of the name load the previous or next preset in the same folder.

At the bottom of the browser:

- **Initialize Preset** sets every control to its built-in starting value and
  clears the preset name.
- **Save…** opens a form with a **Name**, optional **Notes** and a **Folder**. New presets go to
  the `User` folder unless you pick another. If the name already exists, you are asked before it
  is replaced.
- **Delete** deletes the loaded preset, after asking. The file goes to the Recycle Bin (Windows)
  or the Trash (macOS).

### Presets in your DAW's own menu

Some DAWs also list the factory presets in their own preset menu, above the plugin window.

**In FL Studio, load the VST3 version if you want the factory presets in FL Studio's own preset menu.**
FL Studio does not read presets from CLAP plugins. The preset menu inside the plugin works in both.

### What a preset holds

A preset holds everything on the panel (chorus type, Dry/Wet, Width, Mono Input, Noise and Gate), the In
and Out trims, Link and Mix.
It does not hold Power, A/B, oversampling, or the window settings.

### The Default preset

A new instance of the plugin loads the preset called **Default** from the top of your preset
folder. The factory Default has every control at its built-in starting value, the same as
**Initialize Preset**.

To start every new instance your own way, save a preset named "Default" in the top folder (not in
a subfolder) and replace the old one. If there is no Default preset, the plugin starts with the
built-in values.

A project you saved earlier always restores its own settings. It never loads Default.

### Your preset folder

Presets are ordinary files ending in `.aspreset`, in `Documents/ClouDSP/ASP June-16th Chorus/Presets`.
You can copy them to another computer, share them, and sort them into your own folders. The
browser lists up to 1000 presets, in folders up to 10 levels deep.

The factory presets are copied into this folder when the plugin first starts.

### Factory presets after an update

A new version of the plugin can bring new and improved factory presets. They arrive by themselves
the first time you open the new version:

- **New factory presets** are added to your folder.
- **Old factory presets you have not edited** are replaced by their new version.
- **Presets you edited or made yourself are never changed**, even if they have a factory name.
- A factory preset you **deleted, renamed or moved** comes back once after an update that changes
  the factory presets. You can delete it again.

To get deleted factory presets back without an update, move or rename `Default.aspreset` and open
the plugin again. Files that are already there are not overwritten.

### Factory presets

**Default** is the classic starting point: type I, Dry/Wet at 50 %, Noise on and Gate off. The other 12
presets are in three folders, one for each chorus type. Treat them as starting points and adjust to your
material.

In all of them, Mono Input is on, Width is at 0 %, the trims are at 0 dB and Mix is at 100 %. Where the
noise is on, the Gate is on too, so your pauses stay silent. The percentages below are the **Dry/Wet**
fader on the panel, not Mix.

**Chorus I**: slow and gentle.

| Preset | Dry/Wet | Noise and Gate | What it is for |
|---|---|---|---|
| Light | 20 % | off | A little width, hardly an effect. |
| Rich | 39 % | off | A clean, full chorus for pads and keys. |
| Heavy | 69 % | on | Strong movement and an old, noisy colour. |
| Retro | 38 % | on | Like Rich, with the noise of the old circuit. |

**Chorus II**: faster and clearer.

| Preset | Dry/Wet | Noise and Gate | What it is for |
|---|---|---|---|
| Standard II | 50 % | on | The full, classic sound of type II. |
| Easy | 30 % | off | Light movement for guitar and electric piano. |
| Dance | 46 % | off | A clean, wide chorus for chords and plucks. |
| Thick | 68 % | on | Mostly chorus: dense and wobbly. |

**Chorus I+II**: the fast wobble.

| Preset | Dry/Wet | Noise and Gate | What it is for |
|---|---|---|---|
| Standard I+II | 48 % | on | The full sound of type I+II, like a rotating speaker. |
| Light + Busy | 24 % | off | A nervous shimmer on top of a steady sound. |
| Heavy Vibe | 44 % | on | A strong wobble with the old noise. |
| Max Stress | 68 % | on | The most extreme one: the wobble is in front of the steady sound. |

The factory presets do not match the loudness of your track. If one sounds louder, turn **Out** down a
little.

Where your DAW shows them in its own preset (program) list, Default comes first and then the order
above. Your own presets are not in that list.

---

## 8. Mouse and keyboard

| Action | What happens |
|---|---|
| **Click** | Chooses a chorus type, or turns the chorus off if that type is lit. Flips a switch. |
| **Drag up or down** | Moves a fader or turns a knob. You can also flip a switch with a short drag: up is on, down is off. |
| **Mouse wheel** | Moves a fader or a knob in small steps. |
| **Hover** | Shows the exact value of a fader or knob. |
| **Double-click** | Opens a box where you type a value. Press Enter to apply. Press Esc, or click elsewhere, to cancel. Works on faders and knobs, not on buttons and switches. |
| **Alt + click** | Resets a fader or knob to its built-in starting value. Holding Alt during a drag holds the starting value. |
| **Ctrl + drag** (Cmd on a Mac) | Fine adjustment, at one tenth of the speed. |
| **Shift + drag** | Snaps to round values: 10% steps on Dry/Wet and Mix, 20% steps on Width (the lines printed on the panel), 1 dB steps on In and Out. |
| **Right-click** | Opens your DAW's own menu for that control (for automation and similar), where the DAW offers one. Some DAWs have none; then nothing happens. |

A switch is always fully on or fully off. It never stops halfway, and it does not follow the mouse.

You can press or release Shift, Ctrl and Alt in the middle of a drag; the knob does not jump. If
you hold more than one, the one you pressed last counts.

### Typing values

The type-in box understands units and simple maths:

- A plain number: `45`.
- A unit: `3 dB` or `50%`. Units are optional.
- Sums: `30+5`, `90/2`, with `+ - * /` and brackets.
- A change to the current value: start with a doubled sign. `++1` adds 1, `--1` takes 1 away,
  `**2` doubles, `//2` halves.
- Pressing Enter with the number left as it was changes nothing.

Values outside a control's range are set to the nearest allowed value.

---

## 9. Starting points

These are places to start, not rules. Every recording is different: listen, then adjust. Always
compare with the plugin off at equal loudness (use the Out trim).

**Synth pad or strings: wide and warm**

- Type I, Dry/Wet at about 40 %, Mono Input on, Width 0 %.
- If the pad is already in stereo and should stay that way, switch Mono Input off.
- If it sounds too plain, go to type II.
- Presets: **Rich**, **Retro**, **Standard II**.

**Electric piano or clean guitar: gentle movement**

- Type II, Dry/Wet at about 30 %, Noise off.
- For a stronger, more obvious chorus, go up to about 50 %.
- Presets: **Easy**, **Standard II**.

**Bass: wider, but still solid**

- Type I, Dry/Wet at about 20 %, Width at about -40 %, Noise off.
- A chorus can make some low notes weaker and others stronger. If the low end gets unsteady, lower
  Dry/Wet.
- Presets: **Light**.

**Plucks, stabs and house chords: big and bright**

- Type II, Dry/Wet at about 45 %, Noise off. For more size, move Width up to about +30 %.
- Presets: **Dance**, **Thick**.

**Organ: rotating movement**

- Type I+II, Dry/Wet between 25 and 50 %.
- Presets: **Light + Busy**, **Standard I+II**.

**Clean digital sounds: some age**

- Type I, Dry/Wet at about 40 %, Noise on and Gate on. The noise then breathes in and out with the
  notes.
- Presets: **Retro**, **Heavy**.

**Backing vocals: behind the lead and to the sides**

- Type I, Dry/Wet at about 25 %, Noise off. Switch Mono Input off if they are already spread left and
  right.
- Presets: **Light**.

---

## 10. How it measures

These graphs come from our own test signals, run through the plugin's sound engine at 48 kHz with every
trim at 0 dB. They show what the plugin does, so you know what to expect. Each graph answers one
question, and the text under it says how to read it. The settings are printed under each title, so you
can set the same on your own copy. No hardware was measured.

### How does the pitch move in the three chorus types?

![How does the pitch move in the three chorus types](images/comparison-1-pitch-movement.png)

When a line is above the middle, the left copy is a little sharp; below the middle it is a little flat.
Type I moves about 10 cents up and down, once in about 2 seconds. Type II moves about 16 cents, once in
about 1.2 seconds. Type I+II moves about 33 cents, a third of a semitone, almost 10 times every second.
The right copy does the same in the opposite direction.

### How wide does the sound get when you move Width?

![How wide does the sound get when you move Width](images/comparison-2-width.png)

The higher the line, the more of the sound is different on the left and on the right. At the far left,
Width -100 %, the output is mono. At the natural setting, 0 %, about 15 % of the sound is stereo with
types I and II, and about 8 % with I+II. At +100 % it is about 42 % and 26 %. Types I and II lie on top
of each other.

### How does Dry/Wet change the tone?

![How does Dry/Wet change the tone](images/comparison-3-tone.png)

Look at the right side of the graph: the copies are darker than the direct sound. At 100 %, where you
hear only the copies, 10 kHz is about 6.5 dB quieter. At 25 and 50 % the direct sound keeps the highs,
so the change is small: at 50 %, 10 kHz is only about 1.3 dB quieter. At 50 % there is also a shallow dip
of about 2.5 dB around 125 Hz, where the copies and the direct sound partly cancel.

### How much louder does the chorus make the sound?

![How much louder does the chorus make the sound](images/comparison-4-loudness.png)

The line shows how much louder the output is than the input. At Dry/Wet 50 % types I and II add about
1 dB and I+II about 1.6 dB. At 100 % all three add about 3.5 dB. Turn the **Out** trim down by about that
much when you compare.

### What does the Gate do to the noise when the music stops?

![What does the Gate do to the noise when the music stops](images/comparison-5-noise-and-gate.png)

While the chord plays, both lines are the same. When it stops, the line with the Gate off stays at about
-72 dBFS: that is the noise you hear in a pause. With the Gate on, the noise is gone in less than a
tenth of a second.

### How much distortion does it add as you push the level?

![How much distortion does it add as you push the level](images/comparison-6-distortion.png)

The higher the line, the more distortion the chorus copies add at that input level. At Dry/Wet 50 % it is
about 0.04 % at -20 dBFS and 2.6 % at 0 dBFS. At 100 % it is about 0.07 % and 6 %. At normal music levels
you hear this as warmth, if you hear it at all. Turn the **In** trim up for more of it, and down for less.

- Method: 48 kHz, 2x oversampling, Mono Input on, Noise off except in the Gate graph. Pitch and
  distortion use a 1 kHz tone, the other graphs use pink noise or a chord.

More about the project is on its [GitHub page](https://github.com/cloudsp-audio/asp-june-16th).

---

## 11. Troubleshooting and questions

**The plugin does not show up in my DAW.**
Check that the file is in the right folder (see [Installing](#2-installing)), then rescan plugins
in your DAW or restart it. Make sure your DAW supports the format you installed (VST3 or CLAP).

**macOS will not open the plugin, or warns about an unidentified developer.**
Run the Terminal commands in [macOS: first start](#macos-first-start).

**I do not see the factory presets in FL Studio's own preset menu.**
In FL Studio, load the VST3 version if you want the factory presets in FL Studio's own preset menu. FL
Studio does not read presets from CLAP plugins. The preset menu inside the plugin works in both.

**I hear no chorus.**
Check that one of the three lights is on. If all are dark, click a type button. Then check that
**Dry/Wet** on the panel is above 0 % and that **Mix** in the top bar is at 100 %.

**I hear noise when nothing is playing.**
That is the noise of the modelled circuit, and it is on by default. Switch **Gate** on to hear it only
while music plays, or switch **Noise** off.

**My stereo track got narrower.**
**Mono Input** mixes left and right together before the chorus, and it is on by default. Switch it off
(down, to STEREO).

**The chorus is not wide, or Width does nothing.**
The effect needs a stereo output. Put the plugin on a stereo track or channel. On a mono track with a
mono output you hear only one copy, and Width and Mono Input have nothing to work on.

**What is the difference between Dry/Wet and Mix?**
Dry/Wet sets how strong the chorus is. Mix blends your untouched original with the finished result. See
[Dry/Wet or Mix?](#drywet-or-mix)

**The pitch sounds out of tune.**
At high Dry/Wet settings you hear mostly the moving copies. Turn Dry/Wet down to 50 % or less, or use
type I, which moves the least.

**The low end gets weaker or unsteady.**
That is normal for a chorus: copies and direct sound partly cancel each other. Lower Dry/Wet.

**I clicked the lit button and the whole plugin switched off.**
That is how the panel works: the lit button turns the chorus off, and with it the trims and the noise.
Click any type button to switch it on again.

**How do I automate the chorus type?**
Use the parameter **Chorus Mode** in your DAW. It has four values: Off, I, II and I+II. Off passes the
sound through without chorus or noise; the In and Out trims and Mix still work.

**The window is too small or too big.**
Open the menu and choose another **UI Scale**. To keep it for new instances, use **Save Settings
as Default**.

**The window looks wrong, flickers or feels slow.**
Open the menu and switch **GPU Acceleration** off (or on). If the window still feels slow, untick
**Animations**.

**The plugin uses too much CPU.**
Set the **Real-time** oversampling to 1x. You can keep **Offline** higher for a clean export.

**The sound is delayed.**
Not by this plugin: it adds no latency. The chorus copies come a few milliseconds after the direct sound,
because that is how a chorus works. At Dry/Wet 100 % you hear only the copies, so the part can feel
slightly late.

**My level jumps when I turn the plugin on.**
The chorus adds a little level. Match it with the **Out** trim. Section 10 shows
[how much it adds](#how-much-louder-does-the-chorus-make-the-sound).

**My saved project opens with different oversampling or window size.**
These are computer settings, not project settings (see [The menu](#the-menu)). Set them as you like
and use **Save Settings as Default**.

**Right-click does nothing.**
Right-click opens your DAW's own menu for a control, and some DAWs have none. Use double-click to
type a value and Alt + click to reset.

**My factory presets are gone, or one came back.**
See [Factory presets after an update](#factory-presets-after-an-update).

**Does the plugin go online?**
Only when you click an item that needs the internet, such as **Check for Updates**. See
[The menu](#the-menu).

**How do I report a problem or ask for a feature?**
Use **Report a Problem…** in the menu, or open an issue on the
[GitHub page](https://github.com/cloudsp-audio/asp-june-16th/issues). Please describe what you
did, what happened and what you expected.

---

## 12. Licence and independence

ASP June-16th Chorus is made by ClouDSP and is free software under the GNU Affero General Public
License version 3 (AGPL-3.0). The source code is on
[GitHub](https://github.com/cloudsp-audio/asp-june-16th). The open-source software it uses, with
each licence, is listed in the plugin under **About > Licences & Credits**.

ASP June-16th Chorus is an independent software model. ClouDSP has no connection to any maker of the
hardware that inspired it, and the plugin is not made, licensed or endorsed by them. The name,
graphics and code are our own.

Roland and Juno-60 are trademarks of their owner, named here only to say which hardware inspired this plugin.

VST is a registered trademark of Steinberg Media Technologies GmbH.

© 2026 ClouDSP.
