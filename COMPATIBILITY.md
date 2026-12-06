# Game compatibility and tested builds

**Current public release [v0.1.1-b1238](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.1-b1238) · Latest game tests 5 December 2026.**

[b1238 startup tests with built-in AGC](#b1238-startup-tests-with-built-in-agc) cover KAGE and Little Nightmares Enhanced Edition on RTX 5060 Ti. The [release notes](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.1-b1238) describe the rendering and automated validation.

[Gameplay](#gameplay-records) · [Scenes](#scene-progress) · [Menus](#menus-and-title-screens) · [Startup](#opening-and-startup-records) · [PS4](#experimental-ps4-records) · [28-session RTX follow-up](#latest-rtx-startup-survey) · [Report a result](CONTRIBUTING.md#compatibility-reports)

Gameplay means player-controlled progress in the tested section. FPS applies to the named hardware, scene and settings. Menus, videos and demonstrations are recorded separately. Earlier milestones remain visible alongside later checks when profiles or test scope differ.

## b1238 startup tests with built-in AGC

Windows x64 · RTX 5060 Ti · Vulkan · build b1238 on 5 December 2026. Each test ran in an isolated installation with `system/modules` empty. The built-in AGC was selected explicitly to exclude any external copy, including one embedded in the Little Nightmares test package.

| Game / title ID | Latest tested build | Stage reached | Observed result |
| --- | --- | --- | --- |
| KAGE: Shadow of the Ninja / PPSA20450 | b1238 | Title and opening sequence | The title prompt and opening sequence rendered during an 80-second startup run. |
| Little Nightmares Enhanced Edition / PPSA10737 | b1238 | Title | Publisher logos and the title prompt rendered during a 100-second startup run. |

The startup runs ended at their planned time limits. The gameplay and Intel Iris Xe records below retain their original hardware, build and scope.

## Older CPU test

**KAGE: Shadow of the Ninja reached 60 FPS on a third-generation Intel Core i5 (Ivy Bridge)** in a project test reported on 24 November 2026. GPU, tested build, scene, and settings are unspecified.

ZeraPS5 detects the host CPU features automatically. When loading game code, it replaces selected instructions the host lacks, including forms of AVX2, BMI1/BMI2, and FMA3, with software routines or sequences supported by the host. [CPU compatibility code in b1152](https://github.com/zeraps5/ZeraPS5-Releases/blob/v0.1.1-b1152/src/cpu/x64_compat.h).

## Gameplay records

| Game / title ID | Hardware | Recorded test / latest follow-up | Stage reached | Result and remaining issues |
| --- | --- | --- | --- | --- |
| Quake / PPSA01880 | Intel Iris Xe | 2026-11-23 development session | Gameplay | The first map reached gameplay with HUD and weapon at approximately 33–37 FPS during the 150-second session. |
| Alone in the Dark 2 — PS1 classic / PPSA24515 | Core i5-1235U / Intel Iris Xe | b861 · `540ebaf` · 2026-11-08 | Gameplay | Character movement and combat at about 60 FPS in the tested section. Language selection, opening and text rendering work in this record. |
| Arkanoid: Eternal Battle / PPSA06328 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay | RETRO mode recorded. |
| BUBBLE BOBBLE Sugar Dungeons / PPSA26356 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: b756 · `1c4893f` · 2026-11-02 | Gameplay tutorial | Bub responds to controls and reaches Training Room movement/bubble tutorial. FPS not measured. Later b837 startup check stopped at the autosave notice; see the startup survey. RTX startup follow-up: Autosave notice ([survey details](#latest-rtx-startup-survey)). |
| Dead Cells: Return to Castlevania Edition / PPSA15552 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay | Sound present. Menu-layer flicker is reported fixed in the 1 November record. |
| Disney's Atlantis: The Lost Empire — PS1 classic / PPSA14421 | Core i5-1235U / Intel Iris Xe | `claude/ratchet-psp` · 2026-11-02; UI follow-up `claude/font-layout` · 2026-11-03 | Gameplay / UI follow-up | Whitmore's Mansion about 6–7 FPS; menu about 60 FPS in the gameplay run. Later UI record shows emulator menu/hint text. No new gameplay FPS measurement was recorded for that UI revision. |
| Dolphin Spirit: Ocean Mission / PPSA13711 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Gameplay | Underwater movement and camera respond. About 30–56 FPS during the 181-second run; 55.9 FPS over the last recorded 20 seconds. 1080p output, game internal resolution. |
| Dragon Ball: Sparking! ZERO / PPSA15211 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay / combat | Combat reached; image remains dark. |
| Fatal Frame / Project Zero: Maiden of Black Water / PPSA04333 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: b756 · `1c4893f` · 2026-11-02 | Gameplay / camera tutorial | Miu Hinasaki's prologue camera tutorial; dialogue and camera respond. Very dark scene. The later b837 survey reached the prologue tutorial but did not verify analog control in that run. RTX startup follow-up: In-game tutorial ([survey details](#latest-rtx-startup-survey)). |
| Grand Theft Auto V / PPSA04263 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | b974 · `675cb09` · 2026-11-15 | Gameplay / bank prologue | Bank room, characters and radar render; scripted forward movement responds in the 842-second session. About 3–5 FPS in the final observation window. Longer play and transitions remain outside this run. |
| KAGE: Shadow of The Ninja / PPSA20450 | Core i5-1235U / Intel Iris Xe | [Latest RTX startup: b1238](#b1238-startup-tests-with-built-in-agc) · 2026-12-05<br>Result below: 2026-11-01 developer record; per-run build not recorded | Gameplay | Stage 1 is reported playable and rendered correctly in the updated developer record. The older triangular-black-area note is superseded for this Intel record. RTX startup follow-up: title and opening sequence ([b1238 startup test](#b1238-startup-tests-with-built-in-agc)). |
| Minecraft / PPSA17221 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | b974 · `675cb09` · 2026-11-15 | Gameplay | World, HUD, movement/camera and day/night transition in the 601-second run. Settled windows about 9 FPS, also observed in the retested public b898; no measured percentage gain. |
| New Joe & Mac: Caveman Ninja / PPSA02801 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer record; menu correction recorded in `1eebf77` | Playable segment | About 60 FPS reported. The updated developer record says all menu-item text is visible. Full-game completion was not assessed. |
| No Man's Sky / PPSA02110 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | 2026-10-28 development run; per-run build not recorded | Planet / inventory | Planet and inventory rendered at very low speed with texture/lighting defects. The Intel record covers menus, mode selection and the galaxy sequence. |
| Planet of Lana / PPSA19450 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: b756 · `1c4893f` · 2026-11-02 | Gameplay tutorial | New Game reaches village movement; Lana crosses the walkway with analog input. FPS not measured. Later b837 startup check recorded loading/black frames within 90 seconds. RTX startup follow-up: Loading ([survey details](#latest-rtx-startup-survey)). |
| Quake II / PPSA09477 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | b981 · `e2feb98` · 2026-11-15 | Gameplay / Outer Base | Loaded Outer Base save: HUD, weapon, scripted movement/camera and firing with visible recoil in 361 seconds. Final active window about 31–53 FPS, median 43; not an A/B performance-gain benchmark. The stripped b984 package separately passed a 211-second opening/demo smoke test. |
| Quake III Arena — PS5_Quake3e homebrew / PPSA99319 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | Experimental b906 · `6c44020` + local changes · 2026-11-12 | Local gameplay / q3dm1 | Homebrew PS5_Quake3e v1.4.0: menu and a local match with one human client; scripted movement, camera and firing. Fixes later integrated into 0.1.1. Bots, split screen, audible output, long sessions and external multiplayer were not validated. |
| Ratchet & Clank: Size Matters — PSP classic / PPSA14431 | Core i5-1235U / Intel Iris Xe | `64f19a6` · 2026-11-03; UI follow-up `claude/font-layout` · 2026-11-03 | Gameplay | Pokitaru gameplay about 17–18 FPS, with correct textures/colors. Earlier branch/merge tests were about 11–15 FPS. The later font-layout record shows text in the emulator Options menu; it is a separate UI check. |
| Record of Lodoss War: Deedlit in Wonder Labyrinth / — | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay | In-game progress recorded; no whole-game completion result. |
| Return to Monkey Island / PPSA10122 | Core i5-1235U / Intel Iris Xe | 2026-11-07; per-run build not recorded | Gameplay | Prologue and first park scene with characters. Accented subtitle text is visible. |
| Rugrats: Adventures in Gameland / PPSA23396 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay | In-game progress recorded. |
| Sonic Frontiers / PPSA03831 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: User confirmation · 2026-10-30; developer assessment · 2026-11-01 | Playable segment | User-confirmed playable segment. The developer record notes an initial-logo video without image. Per-run build was not supplied. RTX startup follow-up: Opening cutscene ([survey details](#latest-rtx-startup-survey)). |
| Sonic Origins Plus / PPSA05324 | Core i5-1235U / Intel Iris Xe | 2026-11-15 · `71db681` (1080p); dated 720p developer follow-up | Gameplay / Green Hill Zone | Sonic 1 Anniversary Mode reaches Green Hill Zone. About 23 FPS at 1080p and 35–38 FPS with 720p internal resolution in the developer record. Display setup now follows output size instead of fixed 4K. The 720p per-run revision was not recorded; these are development observations, not a new b984 ZIP benchmark. |
| Sonic Superstars / PPSA06888 | Core i5-1235U / Intel Iris Xe | `9bb4367` · 2026-11-15 | Gameplay / Bridge Island | Logos, title, menu, character selection and opening video render; Bridge Island has the HUD and scenery. About 15–16 FPS in the reported gameplay section; menu about 60 FPS. Dated development result, not a fresh b984-package benchmark. |
| The Rogue Prince of Persia / PPSA28155 | Core i5-1235U / Intel Iris Xe | b851 · `628cb73` · 2026-11-08 | Gameplay | First level with the Prince and dialogue, about 11–12 FPS, CPU-limited. Loading takes about 15 seconds in this record. |
| TMNT: Splintered Fate / PPSA25582 | Core i5-1235U / Intel Iris Xe | `claude/tmnt-tela` · 2026-11-08 | Gameplay tutorial | Menu and movement tutorial, about 23 FPS at 720p internal resolution and 14 FPS at 1080p. Opening/terms fill the screen; lighting improved. Entering gameplay can show 8–15 seconds of shader-compilation black frames. |
| void tRrLM(); //Void Terrarium / — | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Gameplay | In-game progress with sound recorded. |

## Scene progress

| Game / title ID | Hardware | Recorded test / latest follow-up | Stage reached | Result and remaining issues |
| --- | --- | --- | --- | --- |
| Arcade Game Zone / PPSA19015 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | Rendered air-hockey scene | Court, paddles, puck and score render. Player control was not exercised; may be attract/demo mode. Replaces the older b756 startup-failure result for this hardware. |
| ASTRO BOT / PPSA21567 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest check: b981 · `e2feb98` · 2026-11-15<br>Historical milestone: b703 · `319d150` · 2026-11-01 | Experimental hub scene | 302-second standard-profile check: dark background without a useful scene. A 302-second public b898 comparison also failed to produce a useful scene; the historical direct-hub result is a different profile. Earlier milestone: Ship, character and objects visible with a direct-hub experimental profile. Distant terrain, lighting/UI, very low speed and slow shutdown remain. Keep separate from the older Intel opening-only record. |
| Marvel's Wolverine / PPSA03671 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest check: b981 · `e2feb98` · 2026-11-15<br>Historical milestone: Development work through `a1b4e1a` · 2026-10-31 | Menus / save selection / incomplete scene | 240-second check: animated Marvel opening/logo, then black output. The public b898 comparison repeats that limitation; no player-controlled gameplay result. Earlier milestone: Menu navigation and save handling advanced in specific development profiles. Player-controlled gameplay was not established. Keep separate from the older opening-only record. |
| Red Dead Redemption / PPSA30528 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | b974 · `675cb09` · 2026-11-15 | Opening 3D cinematic | City, NPCs and train in the 902-second opening run. Player-controlled gameplay was not established. Translucent NPCs also occur in the retested b898 city shot; no new rendering fix is claimed for that defect. |
| The Elder Scrolls V: Skyrim / PPSA03747 | Ryzen 7 5700G / RTX 5060 Ti 16 GB / 32 GB RAM | b981 · `e2feb98` · 2026-11-15 | In-game introduction | New Game reaches the 3D cart introduction; camera responds in both directions and characters are opaque. Vegetation has stippling. Median about 6 FPS in the later observation window of this 362-second session; free roaming was not tested. |
| TMNT: Mutants Unleashed / PPSA17245 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: b703 · `319d150` · 2026-11-01 | Menus / introduction / level loading | Vulkan device loss at about 568 seconds in the first run. Later b837 startup check ended at the Unity opening; gameplay was not documented. RTX startup follow-up: Opening ([survey details](#latest-rtx-startup-survey)). |

## Menus and title screens

| Game / title ID | Hardware | Recorded test / latest follow-up | Stage reached | Result and remaining issues |
| --- | --- | --- | --- | --- |
| The Messenger / PPSA24643 | Intel Iris Xe | 2026-11-25 development session | Title screen | Portuguese opening text and the press-cross title screen at about 50 FPS after the framebuffer alias fix. |
| Goodnight Universe / PPSA29727 | Intel Iris Xe | 2026-11-25 development session | Main menu | About 14 FPS on a 4.xx backport PKG. Two of three runs encountered Vulkan device loss, including runs without the presentation fix. |
| Octopath Traveler II / PPSA09809 | Intel Iris Xe | 2026-11-25 development session | Language and brightness settings | Reached the initial setup screens. No input was exercised. |
| Harvest Days / PPSA14677 | Intel Iris Xe | 2026-11-25 development session | Main menu | Main menu with a 3D scene at about 50 FPS. |
| Enchanted Portals / PPSA17144 | Intel Iris Xe | 2026-11-25 development session | Menu | Portuguese menu at about 4 FPS at 4K. |
| Aeterna Noctis / PPSA04109 | Intel Iris Xe | 2026-11-25 development session | Menu | Opening logos and Portuguese menu at about 47 FPS. |
| Asterix & Obelix XXL 3 / PPSA07498 | Intel Iris Xe | 2026-11-25 development session | Title prompt | Startup notice and press-cross title prompt over a 3D scene at about 26 FPS. |
| Ghost Song / PPSA09232 | Intel Iris Xe | 2026-11-25 development session | Main menu | Opening credits and the main menu at about 21 FPS on the 4.xx backport. |
| Q.U.B.E. 2 / PPSA06246 | Intel Iris Xe | 2026-11-25 development session | Menu with black output | The game log confirmed menu navigation after the welcome icon. The scene and text stayed black, and the game reported a missing Roboto-Regular font in the package. |
| Plants vs. Zombies: Replanted / PPSA29802 | Intel Iris Xe | 2026-11-23 development session | Title and agreement screens | Readable user agreement and privacy screens at approximately 58 FPS. The session stopped at the agreements. |
| LEGO Party / PPSA29141 | Intel Iris Xe | 2026-11-23 development session | Title screen | Reached the LET’S PARTY! title screen at approximately 7–16 FPS in the 150-second session on the 4.xx+ backport. |
| Alone in the Dark (2024) / PPSA08240 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Main menu | Continue / New Game / Options visible after an Intel shader issue. RTX b837 survey separately recorded loading. RTX startup follow-up: Loading ([survey details](#latest-rtx-startup-survey)). |
| Atari 50: The Anniversary Celebration / PPSA08601 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | Gallery / menu | Pong cabinet and gallery text. Minigame controls were not exercised. |
| Balan Wonderworld / PPSA02058 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Main menu | Portuguese menus and language selection. New Game produced a black image and repeated ATRAC9 errors in the 182-second run. |
| Commandos: Origins / PPSA14708 | Core i5-1235U / Intel Iris Xe | Development branch record · 2026-11-03 | Menus / first-mission loading | Opening video with sound, language selection and main menu; New Game/difficulty reaches first-mission loading during a ten-minute test. Rendering was below 1 FPS in the recorded 4K Unreal profile. Branch fixes are integrated into 0.1.1; this is not a new packaged-gameplay result. |
| Crash Bandicoot 4: It's About Time / PPSA02433 | Core i5-1235U / Intel Iris Xe | b893 · `bbecd5a` · 2026-11-10 | Title | Correct PRESS START image, about 31 FPS with pauses up to 0.6 seconds. |
| Diablo II: Resurrected / PPSA03912 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Title | Press X to begin about 20 FPS after approximately 60 seconds loading. RTX b837 separately reached the title. RTX startup follow-up: Title ([survey details](#latest-rtx-startup-survey)). |
| Double Dragon Gaiden: Rise of the Dragons / PPSA16018 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Title | About 50 FPS at the title after plugin-loading fixes. Later RTX b837 survey also reached the title. RTX startup follow-up: Title ([survey details](#latest-rtx-startup-survey)). |
| Dying Light: The Beast / PPSA24002 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Title / loading | Local account emulation can pass the login prompt and reach loading. This does not connect to PSN. |
| Hello Kitty Island Adventure / PPSA18176 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Title | Backported game copy with a decrypted executable folder. RTX b837 separately reached New Game/save selection. RTX startup follow-up: Main menu ([survey details](#latest-rtx-startup-survey)). |
| Jurassic Park Classic Games Collection / PPSA17217 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Title | Opening video and PRESS X TO START, about 40 FPS. RTX b837 survey separately reached game selection/preview. RTX startup follow-up: Game selection ([survey details](#latest-rtx-startup-survey)). |
| LEGO Bricktales / PPSA07430 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Menu | 4K output reported for the menu; gameplay/FPS were not measured in this record. |
| Little Nightmares Enhanced Edition / PPSA10737 | Core i5-1235U / Intel Iris Xe | [Latest RTX startup: b1238](#b1238-startup-tests-with-built-in-agc) · 2026-12-05<br>Intel developer record updated 2026-11-01; per-run build not recorded | Title | About 3.5–4 FPS, GPU-limited. Ray-tracing paths are experimental opt-ins. Separate from the original Little Nightmares entry. |
| Peppa Pig / PPSA03706 | Core i5-1235U / Intel Iris Xe | b571 video change; developer assessment · 2026-11-01 | Menus / opening videos | Opening videos play in the developer record; per-run build of the later assessment was not supplied. |
| Poppy Playtime: Chapter 2 / PPSA21631 | Core i5-1235U / Intel Iris Xe | b893 · `bbecd5a` · 2026-11-10 | Main menu | Portuguese Play/Settings menu, about 7–12 FPS. |
| R-Type Delta HD Boosted / PPSA26414 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Title / 3D demonstration | About 45 FPS near the end of the demonstration. Opening geometry/color defects; the demonstration is not a player-controlled gameplay result. |
| Resident Evil 2 / — | Core i5-1235U / Intel Iris Xe | Developer assessment · 2026-11-01; earlier cinematic record · 2026-10-24 | Menus / New Game / cinematic | Earlier 3D scene was black; the later assessment does not document a stronger gameplay result. |
| The Mortuary Assistant — PS5 / PPSA16110 | Core i5-1235U / Intel Iris Xe | `f4e3795` · 2026-11-03 | Main menu | Menu about 3 FPS, improved from about 1 FPS on `1c4893f`. Earlier logos/warning about 40–60 FPS. |
| The Smurfs: Mission Vileaf / PPSA02876 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: 2026-11-01 developer assessment; per-run build not recorded | Menu | Developer menu record. Later RTX b837 startup survey shows opening artwork only. RTX startup follow-up: Opening ([survey details](#latest-rtx-startup-survey)). |
| TMNT Arcade: Wrath of the Mutants / PPSA18571 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Character selection | Character selection reached after module-loading fixes. RTX b837 survey separately reached the title. RTX startup follow-up: Title ([survey details](#latest-rtx-startup-survey)). |
| Tomb Raider IV-VI Remastered / PPSA18154 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | License agreement | Agreement displayed; session stopped before acceptance. |
| Wizard with a Gun / PPSA06416 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Main menu | About 42 FPS reported; first frame contains blue/red blocks. |
| Wobbly Life / PPSA29413 | Core i5-1235U / Intel Iris Xe | b850 · `8ffa708` · 2026-11-07 | World selection / opening story | World selection and the opening story render. The P in one continue prompt is shaded incorrectly. Interactive gameplay beyond this scene was not documented. |
| XIII / PPSA02775 | Core i5-1235U / Intel Iris Xe | b893 · `bbecd5a` · 2026-11-10 | Title | Microids/PlayMagic videos and Press any button prompt, about 36 FPS. |

## Opening and startup records

**Grand Theft Auto VI.** The 26 November RTX 5060 Ti development test reached the first-run setup and displayed the Portuguese legal text. The test stopped at the unchecked agreement screen. [Release notes and test scope](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.1-b1216).

| Game / title ID | Hardware | Recorded test / latest follow-up | Stage reached | Result and remaining issues |
| --- | --- | --- | --- | --- |
| What Remains of Edith Finch / PPSA06207 | Intel Iris Xe | 2026-11-25 development session | Opening logos | Publisher logos at 4K at about 8 FPS. The session logged 126 pipeline compilations in 38 seconds. |
| Grendizer: The Feast of the Wolves / PPSA14376 | Intel Iris Xe | 2026-11-25 development session | Opening scene | The opening scene rendered at about 21 FPS. |
| POSTAL: Brain Damaged / PPSA18144 | Intel Iris Xe | 2026-11-25 development session | Opening scene | Opening logos and 3D scenes at about 41 FPS from a 4.xx backport PKG. |
| The Exit 8 / Platform 8 / PPSA23276 | Intel Iris Xe | 2026-11-25 development session | One frame during startup | One frame in 90 seconds on the 4.xx backport. At 4K the Unreal workload spent seconds in individual compute shaders. |
| Age of Mythology: Retold / PPSA18653 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Package loading stopped | Package reader reported a zero-byte eboot.bin. Cause under investigation; this does not establish the cause of the package condition. |
| Ghost of Yōtei / PPSA26344 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: 2026-11-01 developer assessment; per-run build not recorded | Splash | Initial splash in the Intel assessment. RTX b837 startup survey separately ended in Vulkan device loss; older RTX b498 calibration images remain historical. RTX startup follow-up: Vulkan failure ([survey details](#latest-rtx-startup-survey)). |
| God of War Sons of Sparta / — | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Opening | Stops at Sony presents in the developer record. |
| Goosebumps: Terror in Little Creek / PPSA27305 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | Opening / loading | Logos and street/loading screen during 182 seconds. |
| Gothic 1 / PPSA09846 | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Startup blocked by game data | Tested game copy reports Global shader library missing. The incomplete-data case does not establish behavior with a complete copy. Title ID corrected from the older catalog value in the b984 source record; no new gameplay test. |
| Grand Theft Auto: San Andreas — The Definitive Edition / PPSA03524 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Opening | Initial logo advances, 751 frames in 60 seconds in this record. RTX b837 survey also reached the San Andreas logo. RTX startup follow-up: Opening ([survey details](#latest-rtx-startup-survey)). |
| Halloween: The Game / PPSA29340 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Opening / guest exception | Opening logo followed by a loading-thread exception writing to address 0x28. |
| Little Nightmares II / — | Core i5-1235U / Intel Iris Xe | 2026-11-01 developer assessment; per-run build not recorded | Opening / black screen | Logos about 5 FPS in the developer record, then black screen. |
| Little Nightmares — original / — | Core i5-1235U / Intel Iris Xe | b484 · 2026-10-20 | Opening | Unreal logo recorded. Separate title from Enhanced Edition and Little Nightmares II. |
| Resident Evil 4 / PPSA07411 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | Initialization exception | Memory access fault in PlayGo thread, libc+0x479b, after about seven seconds. Root cause not established. |
| SILENT HILL: Townfall / PPSA33286 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Opening / very slow rendering | About five frames in 60 seconds on Iris Xe during shader/resource work. RTX b837 survey separately reached the SCREEN logo. RTX startup follow-up: Opening ([survey details](#latest-rtx-startup-survey)). |
| Sonic Unleashed Recompiled / PPSA99902 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b837 · `913a5ec` · 2026-11-06 | Guest abort | Homebrew/recompiled port calls abort and UD2, ending after about five seconds. This is not evidence of a missing host CPU instruction. |
| SpongeBob SquarePants: Titans of the Tide / PPSA26893 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Opening / warning | exFAT image: THQ Nordic/Purple Lamp logos and Portuguese epilepsy notice. RTX b837 survey separately recorded autosave/loading. RTX startup follow-up: Autosave notice / loading ([survey details](#latest-rtx-startup-survey)). |
| Super Bomberman R 2 / PPSA07190 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: b117 prompt fix; developer assessment · 2026-11-01 | Opening / PSN prompt | Passed the PSN login request in the developer record. RTX b837 survey separately reached initial language/region settings. RTX startup follow-up: Initial settings ([survey details](#latest-rtx-startup-survey)). |
| Tetris Effect: Connected / PPSA07923 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Initial warning | Passes the prior large-allocation failure and shows the photosensitivity warning. RTX b837 survey also reached this warning. RTX startup follow-up: Initial warning ([survey details](#latest-rtx-startup-survey)). |
| The Last of Us Part I / PPSA07642 | Core i5-1235U / Intel Iris Xe | b893 · `bbecd5a` · 2026-11-10 | Loading / black frames | Direct .pkg v02.002.000 passes flexible-memory/PlayGo initialization, loads files and selects language; black frames at about 0.4 FPS. Longer RTX b897 tests reached rendering work but hit the memory guard. |
| Trifox / PPSA06408 | Core i5-1235U / Intel Iris Xe | Latest RTX startup: b837 · `913a5ec` · 2026-11-06<br>Result below: `d9d6194` · 2026-11-06 | Opening | Initial logos in a backported game copy. RTX b837 survey showed FMOD then black frames to the time limit. RTX startup follow-up: Opening, then black ([survey details](#latest-rtx-startup-survey)). |

## Experimental PS4 records

| Game / title ID | Hardware | Recorded test / latest follow-up | Stage reached | Result and remaining issues |
| --- | --- | --- | --- | --- |
| Cloudberry Kingdom — PS4 / CUSA57754 | Core i5-1235U / Intel Iris Xe | Developer compatibility update `ad4aeaa` · 2026-11-04; per-run build not recorded | Gameplay | Logos, video, menus and levels render in the updated record. Some PS4 2D-tiled textures remain black. This replaces the older initialization-only assessment. |
| The Mortuary Assistant — PS4 / CUSA43772 | Ryzen 7 5700G / RTX 5060 Ti 16 GB | b897 · `a1e7371` · 2026-11-10 | Requires user-provided keys | Package loading stops at the PS4-key requirement before loading the game executable. Separate from the PS5 version. |

## Latest RTX startup survey

The following **28 short sessions on b837 / `913a5ec`, 6 November 2026**, are the latest documented RTX startup follow-up for these titles. Gameplay tests on other builds or Intel hardware remain separately identified above. Sessions usually lasted 90 seconds, with selected extensions. This survey was not an FPS comparison.

<details>
<summary>Show all 28 dated startup results, game versions and observations</summary>

Hardware: Ryzen 7 5700G, RTX 5060 Ti 16 GB, Windows. Exact source: `913a5ec`. 28 short sessions, normally 90 s with selected extensions. Capture and staging work were enabled: this was not an FPS comparison. Original saves were preserved. Several windows were manually closed, so normal code-0 closures are not classified as crashes. A title, video, preview or attract scene is not a gameplay confirmation. Short new sessions do not replace earlier verified gameplay records.

| Game | ID | Version | Stage observed | Observation |
|---|---|---|---|---|
| Shadow of the Ninja | PPSA20450 | 01.000.000 | Title | Opening animation and PRESS ANY BUTTON. Gameplay not tested. |
| Planet of Lana | PPSA19450 | 01.010.000 | Loading | Loading icon, then black frames during the 90 s window. Earlier gameplay record is not invalidated by this short load test. |
| Atari 50: The Anniversary Celebration | PPSA08601 | 01.009.000 | Gallery/menu | Pong cabinet and text rendered in the gallery. Minigame controls not tested. |
| Goosebumps: Terror in Little Creek | PPSA27305 | 01.000.002 | Loading | Publisher logos and street/loading screen. No gameplay in 182 s. |
| PROJECT ZERO: MAIDEN OF BLACK WATER | PPSA04333 | 01.000.005 | In-game tutorial | 3D prologue scene with Miu and a movement tutorial. Scene is dark; analog movement was not verified in this session. |
| Tomb Raider IV-VI Remastered | PPSA18154 | 01.000.005 | License agreement | Agreement displayed; not accepted automatically. Gameplay pending user acceptance. |
| Resident Evil 4 | PPSA07411 | 01.000.000 | Initialization fault | Memory access fault in PlayGo thread, libc+0x479b, after about 7 s. Root cause not established. |
| TMNT: Splintered Fate | PPSA25582 | 01.017.000 | Terms / UI defect | Terms panel displayed, displaced/cropped at the lower right. Agreement not accepted automatically. |
| Arcade Game Zone | PPSA19015 | 01.003.000 | Rendered scene | Air-hockey court, paddles, puck and score rendered. May be attract/demo mode; player control not verified. |
| The Smurfs: Mission Vileaf | PPSA02876 | 01.000.001 | Opening | Splash/title artwork. Menu and gameplay not reached in this session. |
| Grand Theft Auto: San Andreas – The Definitive Edition | PPSA03524 | 01.003.000 | Opening | San Andreas logo displayed. No gameplay in this session. |
| SONIC FRONTIERS | PPSA03831 | 01.041.000 | Opening cutscene | 3D Eggman cutscene and Skip prompt displayed. Gameplay not tested. |
| Diablo® II: Resurrected™ | PPSA03912 | 01.039.000 | Title | Title screen with fire colors and Press X to start. Gameplay not tested. |
| Trifox | PPSA06408 | 01.002.000 | Opening, then black | FMOD logo followed by black frames until the 90 s limit. No spontaneous crash recorded. |
| SUPER BOMBERMAN R 2 | PPSA07190 | 01.003.001 | Initial settings | Language/region settings displayed. Navigation attempt did not advance; gameplay not verified. |
| Tetris® Effect: Connected | PPSA07923 | 02.000.021 | Initial warning | Photosensitivity warning displayed. Menu/gameplay not verified. |
| Alone in the Dark | PPSA08240 | 01.000.000 | Loading | Dark mansion/loading screen. No gameplay within 182 s. |
| Double Dragon Gaiden: Rise of the Dragons | PPSA16018 | 01.000.013 | Title | Double Dragon Gaiden title and credit counter displayed. Gameplay not tested. |
| Jurassic Park Classic Games Collection | PPSA17217 | 01.000.000 | Game selection | Jurassic Park 8-bit selection and preview video displayed. Preview is not proof that the minigame was started. |
| TMNT: Mutants Unleashed | PPSA17245 | 01.000.000 | Opening | Last captured image was Unity. Logs show additional rendering during the final seconds; no documented gameplay in 91 s. |
| Hello Kitty Island Adventure | PPSA18176 | 02.000.000 | Main menu | New Game / save-slot selection displayed after Cross. Window closed with exit code 0; session interrupted before starting a game. |
| Teenage Mutant Ninja Turtles Arcade: Wrath of the Mutants | PPSA18571 | 01.000.002 | Title | Warning followed by Press X to start. Window closed with code 0; gameplay not tested. |
| Alone in the Dark 2 (1996) | PPSA24515 | 01.000.003 | Controls / UI defect | Controller/START screen displayed with poorly legible or missing elements. Window closed with code 0 in 35 s; gameplay not tested. |
| Ghost of Yōtei | PPSA26344 | 01.512.000 | Vulkan failure | No image presented; VK_ERROR_DEVICE_LOST while waiting for a batch fence, exit code 1 after 13 s. |
| BUBBLE BOBBLE SUGAR DUNGEONS | PPSA26356 | 01.002.000 | Autosave notice | Autosave notice and Yes button displayed. Window closed with code 0 in 33 s; gameplay not tested. |
| SILENT HILL: Townfall | PPSA33286 | 02.003.000 | Opening | SCREEN logo displayed after a long initial pipeline/resource load. No menu/gameplay in 152 s. |
| Sonic Unleashed Recompiled | PPSA99902 | 01.003.000 | Guest abort | Homebrew/recompiled port. Calls abort and executes UD2 at eboot+0x33c17d9; exits with code 3 after 5 s. This is not proof of a missing host CPU instruction. |
| SpongeBob SquarePants: Titans of the Tide | PPSA26893 | not read from image | Autosave notice / loading | Read directly from the exFAT image. Portuguese autosave notice displayed; process ended with code 0 during resource loading at 127 s. Gameplay and exact closure cause not established. |

Three PKG-only folders were excluded by choice. The survey used 27 extracted game folders and one exFAT image. Sonic Unleashed Recompiled is a homebrew/recompiled port. No license agreement was accepted automatically.

</details>

## Test history and evidence

- [Matching b1152 source archive](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.1-b1152/ZeraPS5-v0.1.1-b1152-win64-source.zip) contains the 23 November development records in COMPATIBILIDADE.md.

- [15 November candidate test summary](docs/release-candidate-b984.md) identifies the seven RTX sessions, development records and update validation.
- [Earlier published records through b838](docs/compatibility-history-through-b838.md) retain the original tests, settings and hardware context.
- [Machine-readable current records](docs/compatibility-records.json) identify the evidence source for every current table entry.
- [Matching b898 source archive](https://github.com/zeraps5/ZeraPS5-Releases/releases/download/v0.1.0-b898/ZeraPS5-v0.1.0-b898-win64-source.zip) contains COMPATIBILIDADE.md, the development compatibility record included with this release.
- [b898 release notes](https://github.com/zeraps5/ZeraPS5-Releases/releases/tag/v0.1.0-b898) document runtime improvements, the six b897 RTX package tests and the validated public-launcher update.

Where a per-run build was not recorded, the dated assessment or UI-only follow-up is shown explicitly. Different games and platforms retain separate entries, including the three TMNT titles, the Little Nightmares editions, both Alone in the Dark games and PS4/PS5 Mortuary Assistant.

[Download the latest release](https://github.com/zeraps5/ZeraPS5-Releases/releases/latest) · [Technical changelog](CHANGELOG.md) · [Back to README](README.md)
