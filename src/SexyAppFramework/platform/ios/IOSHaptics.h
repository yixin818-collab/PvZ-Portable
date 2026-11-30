/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef __IOSHAPTICS_H__
#define __IOSHAPTICS_H__

#include "graphics/DisplayLayout.h"

// Global haptic feedback toggle (default ON). Persisted via user config and exposed for external menus/mods.
extern bool gHapticsEnabled;

namespace IOSHaptics
{

#if PVZP_TARGET_IOS

// Pre-initialize and prepare Taptic Engine feedback generators on the main thread.
void Init();

// Light impact: card selection, UI button press, toggling haptics ON.
void PlayLight();

// Selection feedback (with ~30ms debounce cooldown): collecting sun / coins.
void PlaySelection();

// Medium impact: planting, shoveling, Wall-nut / Squash slam.
void PlayMedium();

// Heavy impact: Cherry Bomb, Jalapeno, Doom-Shroom, Potato Mine, Explode-o-nut, Cob Cannon explosion.
void PlayHeavy();

#else

inline void Init() {}
inline void PlayLight() {}
inline void PlaySelection() {}
inline void PlayMedium() {}
inline void PlayHeavy() {}

#endif

} // namespace IOSHaptics

#endif // __IOSHAPTICS_H__
