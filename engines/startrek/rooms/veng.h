/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef STARTREK_ROOMS_VENG_H
#define STARTREK_ROOMS_VENG_H

namespace StarTrek {

/**
 * The four lines Dr. McCoy has for a dead crewman, shared by VENG1, VENG3, VENG5,
 * VENG6 and VENG7. Each of those rooms' RDF files carries its own copy of the four
 * strings; VENG0.RDF, which holds the text the Vengeance rooms share, carries only
 * VEN0_016 and words it differently. So these ids have to resolve against the room's
 * own text offsets, which puts them above the ids a room numbers from zero and below
 * TX_COMMON_IDS_OFFSET_START. They cannot be shared with the room each line's audio
 * is named for either: DEM3_019 reads "He's dead, jim." here and "He's dead, Jim..."
 * in DEMON3.
 */
enum vengSharedTextIds {
	TX_DEM3_019 = 4000,
	TX_VEN4_016,
	TX_G_014,
	TX_VEN0_016
};

} // End of namespace StarTrek

#endif
