/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Internal resolution of Unreal Engine games ([geral] escala_unreal=<percent>).
 *
 * Unreal titles render their PS5 output at 4K and pick the scene's size from the
 * PS5 device profile in their .pak (Little Nightmares: FSR at 77 %, Dragon Ball
 * Sparking Zero: dynamic resolution up to 100 % then 75 %). With the setting on,
 * the profile is read from the game's own pak, its screen-percentage, dynamic
 * resolution and upscaler quality lines are replaced by a fixed
 * r.ScreenPercentage, and the result goes into a small pak in the mods folder
 * (user/mods/<title id>/zeraps5-escala/<project>/Saved/Paks), which the game
 * mounts over its own files.
 *
 * With a 1080p TV ([geral] resolucao=1080, the default) the same pak also sets the
 * engine's PS5.DefaultBackBufferWidth/Height to 1920x1080: the engine defaults them to
 * 4K whatever the TV, and the 4K upscale and output passes cost the most on weak GPUs.
 * The size the game saved in its gameusersettings.ini (/download0) follows the back buffer
 * too, or the engine goes back to that size once it loads its settings, and so do the
 * sizes of a settings object kept in a save game (Stray); the save's original is kept in
 * <user>/zeraps5_backup/savedata. */
#ifndef PS5C_CORE_UE_SCALE_H
#define PS5C_CORE_UE_SCALE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Writes or removes the generated pak before the mods are listed. app_dir is the
 * game's folder (/app0), title_id a checked title ID, user_dir the game's user data
 * folder (user/<name>, holding download0). */
void ue_scale_prepare(const char *app_dir, const char *title_id, const char *user_dir);

/* The device profile ini with the scale lines of every "... DeviceProfile]" section
 * replaced when percent > 0, and a back buffer of back_height (16:9) when not 0
 * (exposed for the unit test). Returns the length written, 0 if out is too small. */
size_t ue_scale_profile(const char *in, size_t n, int percent, int back_height, char *out, size_t cap);

/* A gameusersettings.ini with its 3840x2160 / 1920x1080 size lines (GameUserSettings
 * sections) set to width x height (exposed for the unit test). Returns the length
 * written, 0 if out is too small. */
size_t ue_scale_settings(const char *in, size_t n, int width, int height, char *out, size_t cap);

/* A save game (GVAS) with its 3840x2160 / 1920x1080 ResolutionSize / DesiredScreen
 * properties set to width x height in place (exposed for the unit test). Returns how
 * many values changed. */
int ue_scale_save(uint8_t *d, size_t n, int width, int height);

/* The .utoc written beside the pak: an IoStore container with no chunks (Unreal 5 mounts a
 * pak only with a .utoc of the same name; the .ucas is empty). */
void ue_scale_utoc(uint8_t toc[144]);

/* A pak (version 7, uncompressed) holding one file; malloc'd, *size set. */
uint8_t *ue_scale_pak(const char *name, const void *data, size_t n, size_t *size);

#endif
