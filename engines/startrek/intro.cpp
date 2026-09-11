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

#include "startrek/resource.h"
#include "startrek/startrek.h"

namespace StarTrek {

void StarTrekEngine::playIntro() {
	// 2c64:0016 opens the intro with an MT-32-only preamble: loadMusicFile("init")
	// at 2c64:0020 and track 0 of INIT.MT at 2c64:002b, before the logo.
	if (_sound->isMT32()) {
		_sound->loadMusicFile("init");
		// Not playMidiMusicTracks(): 2c64:002b goes straight to the slot, leaving
		// the looping track alone.
		_sound->playMidiTrackInSlot(0, MIDITRACK_0);
	}

	_frameIndex = 0;

	initStarfieldPosition();
	// The intro's own corners and half angle, pushed at 2c64:003c.
	initStarfield(10, 20, 309, 169, EIGHTH_TURN);

	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	// 2c64:008a takes the Enterprise back out of the object table here, because
	// 252f:0458 has just put it in: the DOS counterpart of loadR3ShipData() ends
	// with that addR3() and runs at 252f:00a3, one call ahead of playIntro(). Here
	// loadBridge() loads the ship instead and a restart clears it through
	// resetBattle(), so it is already absent and the same call would only raise
	// delR3()'s "shape not found" error, which 1972:03fc raises as well.

	R3 planetR3 = R3();
	planetR3.matrix = initMatrix();
	planetR3.objectType = kR3ObjectBillboard;
	planetR3.funcPtr1 = 0;
	planetR3.funcPtr2 = 0;

	_gfx->clearScreenAndPriBuffer();
	_gfx->fadeoutScreen();
	_gfx->loadPalette("gold");
	_gfx->setBackgroundImage("goldlogo");
	_sound->playVoc("logo");
	_gfx->copyBackgroundScreen();
	_system->updateScreen();
	_system->delayMillis(10);
	_gfx->fadeinScreen();

	uint32 clockTicks = _clockTicks;

	Sprite subtitleSprite;
	_gfx->addSprite(&subtitleSprite);
	subtitleSprite.setXYAndPriority(0, 0, 12);
	subtitleSprite.setBitmap(_resource->loadBitmapFile("blank"));
	subtitleSprite.drawPriority2 = 16;

	int index = 12;
	while (index >= 0) {
		Common::String file = Common::String::format("credit%02d.shp", index);
		// TODO: This loads the file, but does not do anything with the resulting data, so
		// this is just for caching it?
		// Remember to deal with similar commented function calls below, too.
		//loadFileWithParams(file, false, true, false);
		index -= 1;
	}

	//loadFileWithParams("legal.bmp", false, true, false);

	index = 6;
	while (index >= 0) {
		Common::String file = Common::String::format("tittxt%02d.bmp", index);
		//loadFileWithParams(file, false, true, false);
		index -= 1;
	}

	//loadFileWithParams("planet.shp", false, true, false);

	index = 6;
	while (index >= 0) {
		Common::String file = Common::String::format("ent%d3.r3s", index);
		//loadFileWithParams(file, false, true, false);
		index -= 1;
	}

	// TODO: kirkintr

	clockTicks += 540;

	while (_clockTicks < clockTicks && _sound->isMidiPlaying()) {
		waitForNextTick(true);
	}

	// The second half of the MT-32 preamble: 2c64:0294 plays track 1 of INIT.MT and
	// 2c64:02a0 spins until nothing is sounding, so the rest of the patch upload
	// completes before the title music loads.
	if (_sound->isMT32()) {
		_sound->playMidiTrackInSlot(0, MIDITRACK_1);

		while (_sound->isMidiPlaying())
			waitForNextTick(true);
	}

	_gfx->fadeoutScreen();
	_gfx->loadPalette("bridge");
	_gfx->clearScreenAndPriBuffer();
	_sound->loadMusicFile("title");
	clockTicks = _clockTicks;

	int32 starfieldZoomSpeed = 0;
	int16 frame = 0;
	bool buttonPressed = false;

	while (frame != 0x180 || (_sound->isMidiPlaying() && !buttonPressed)) {
		if (!buttonPressed) {
			TrekEvent event;
			while (popNextEvent(&event, false)) {
				if (event.type == TREKEVENT_KEYDOWN) {
					_gfx->fadeoutScreen();
					buttonPressed = true;
				} else if (event.type == TREKEVENT_TICK)
					break;
			}
		}

		switch (frame) {
		case 0: // Starfield is shown
			starfieldZoomSpeed = 10;
			_sound->playMidiMusicTracks(MIDITRACK_0);
			_byte_45b3c = 0;
			break;

		case 30: // Kirk starts narrating
			_sound->playVoc("kirkintr");
			loadSubtitleSprite(0, &subtitleSprite); // "Space..."
			break;

		case 36:
			loadSubtitleSprite(1, &subtitleSprite); // "The final frontier"
			break;

		case 42: // Enterprise moves toward camera
			loadSubtitleSprite(-1, &subtitleSprite);
			addR3(&_enterpriseR3);
			_enterpriseR3.bitmap = nullptr;
			_enterpriseR3.objectType = kR3ObjectShip;
			// 252f:037c fills the ship's shape set, cull radius and scale from the
			// first three words of its description file (252f:03d5, 252f:03e0,
			// 252f:03e7) before playIntro() is called at 252f:00bd; the intro's own
			// case 42 never opens it. Read them here, as loadR3ShipData() does.
			{
				Common::MemoryReadStreamEndian *dsc = _resource->loadFile("enterpri.dsc", 0, false);
				if (dsc != nullptr) {
					_enterpriseR3.shapeId = dsc->readSint16LE();
					_enterpriseR3.boundRadius = dsc->readSint16LE();
					_enterpriseR3.scale = dsc->readSint16LE();
					delete dsc;
				}
			}
			initIntroR3ObjectToMove(&_enterpriseR3, 330, 5000, 0, 0, 18);
			break;

		case 60: // Enterprise moves away from camera
			initIntroR3ObjectToMove(&_enterpriseR3, 0, 0, 30, 5000, 6);
			break;

		case 66: // Cut to scene with planet
			loadSubtitleSprite(2, &subtitleSprite);
			planetR3.boundRadius = 2000;
			planetR3.scale = 10000 / _starfieldCameraDistance;
			planetR3.bitmap = new Bitmap(_resource->loadFile("planet.shp"));
			planetR3.ownsBitmap = true;
			initIntroR3ObjectToMove(&planetR3, 6, 10000, 6, 10000, 0);
			addR3(&planetR3);
			initIntroR3ObjectToMove(&_enterpriseR3, -15, 250, 15, 500, 18);
			starfieldZoomSpeed = 0;
			break;

		case 90:
			loadSubtitleSprite(3, &subtitleSprite);
			initIntroR3ObjectToMove(&planetR3, 0, 5000, 0, 5000, 0);
			planetR3.pos.y = -2500;
			initIntroR3ObjectToMove(&_enterpriseR3, -30, 450, 45, 540, 54);
			break;

		case 108:
			loadSubtitleSprite(4, &subtitleSprite);
			break;

		case 126:
			loadSubtitleSprite(5, &subtitleSprite);
			break;

		case 144:
			loadSubtitleSprite(6, &subtitleSprite);
			initIntroR3ObjectToMove(&planetR3, 30, 5600, 30, 5600, 0);
			planetR3.pos.y = -2500;
			initIntroR3ObjectToMove(&_enterpriseR3, -10, 800, 155, 600, 18);
			break;

		case 150:
			loadSubtitleSprite(6, &subtitleSprite);
			break;

		case 162:
			// 2c64:056c restores the zoom that frame 66 stopped, and the body runs on
			// into frame 168's: 2c64:058e is followed by 2c64:0591 with no jump.
			starfieldZoomSpeed = 10;
			delR3(&planetR3);
			// fall through

		case 168:
			loadSubtitleSprite(-1, &subtitleSprite);
			initIntroR3ObjectToMove(&_enterpriseR3, 340, 5000, 0, 0, 18);
			break;

		case 186:
			delR3(&_enterpriseR3);
			showCreditsScreen(&planetR3, 0, false);
			initIntroR3ObjectToMove(&planetR3, 0, 0, 0, _starfieldCameraDistance, 18);
			// TODO: the rest
			break;

		case 204:
			// 2c64:061b (reached from the dispatch at 2c64:0b04) pins the credits object
			// one camera distance ahead of the camera and 2c64:0632 clears its z speed.
			// The loop below then adds the starfield zoom to both, so the gap holds and
			// every later credit is drawn at native size.
			planetR3.pos.z = _starfieldPosition.z + _starfieldCameraDistance;
			planetR3.speed.z = 0;
			break;

		case 216:
			// 2c64:063b (from the dispatch at 2c64:0b0c) puts the notice straight on the
			// subtitle sprite; the subtitle flag that loadSubtitleSprite() tests at
			// 2c64:0e0d is not on this path.
			subtitleSprite.setBitmap(_resource->loadBitmapFile("legal"));
			break;

		case 222:
			// 2c64:0661 takes the notice back down before releasing the credit bitmap
			// and the object.
			subtitleSprite.setBitmap(_resource->loadBitmapFile("blank"));
			delR3(&planetR3);
			break;

		case 228:
			showCreditsScreen(&planetR3, 1, false);
			break;

		case 240:
			showCreditsScreen(&planetR3, 2);
			break;

		case 252:
			showCreditsScreen(&planetR3, 3);
			break;

		case 264:
			showCreditsScreen(&planetR3, 4);
			break;

		case 276:
			showCreditsScreen(&planetR3, 5);
			break;

		case 288:
			showCreditsScreen(&planetR3, 6);
			break;

		case 300:
			showCreditsScreen(&planetR3, 7);
			break;

		case 312:
			showCreditsScreen(&planetR3, 8);
			break;

		case 324:
			showCreditsScreen(&planetR3, 9);
			break;

		case 330:
			showCreditsScreen(&planetR3, 10);
			break;

		case 336:
			showCreditsScreen(&planetR3, 11);
			break;

		case 342:
			showCreditsScreen(&planetR3, 12);
			break;

		case 348:
			showCreditsScreen(&planetR3, 13);
			break;

		case 354:
			showCreditsScreen(&planetR3, 14);
			break;

		case 360:
			showCreditsScreen(&planetR3, 15);
			break;

		case 366:
			if (getFeatures() & GF_CDROM)
				delR3(&planetR3);
			break;

		case 378:
			_gfx->delSprite(&subtitleSprite);
			_byte_45b3c = 1;
			break;

		default:
			break;
		}

		if (!buttonPressed) {
			updateStarfieldAndShips(false);
			_gfx->drawAllSprites();
			_gfx->incPaletteFadeLevel();
			clockTicks += 3;

			while (_clockTicks < clockTicks)
				waitForNextTick();
		}

		_starfieldPosition.z += starfieldZoomSpeed;

		// The DOS build folds the starfield zoom into each intro object's depth in this
		// loop as well, right after the starfield's own (2c64:0c16 for the Enterprise,
		// 2c64:0c38 for the planet).
		_enterpriseR3.pos.z += starfieldZoomSpeed;
		planetR3.pos.z += starfieldZoomSpeed;

		frame++;
		if (frame >= 0x186)
			frame = 0x186;
	}

	_gfx->fadeoutScreen();
	// The object type frame 186's delR3 cleared, written back at 2c64:0c5b.
	_enterpriseR3.objectType = kR3ObjectShip;
	_gfx->delSprite(&_starfieldSprite);
}

void StarTrekEngine::showCreditsScreen(R3 *creditsBuffer, int index, bool deletePrevious) {
	if (!(getFeatures() & GF_CDROM) && index > 0)
		return;

	if (deletePrevious) {
		delR3(creditsBuffer);
	}

	creditsBuffer->bitmap = new Bitmap(_resource->loadFile(Common::String::format("credit%02d.shp", index)));
	creditsBuffer->ownsBitmap = true;
	creditsBuffer->objectType = kR3ObjectBillboard;
	creditsBuffer->boundRadius = 1;
	creditsBuffer->scale = 1;

	addR3(creditsBuffer);
}

// The angles passed in are degrees, while the tables hold a full turn in 1024 steps.
static int angleToTableIndex(int16 degrees) {
	int index = ((int32)degrees * 1024 / 360) % 1024;
	if (index < 0)
		index += 1024;
	return index;
}

void StarTrekEngine::initIntroR3ObjectToMove(R3 *r3, int16 srcAngle, int16 srcDepth, int16 destAngle, int16 destDepth, int16 ticks) {
	int32 srcAngleX = (int32)floor((double)_sineTable.at(angleToTableIndex(srcAngle)) * srcDepth);
	int32 srcAngleZ = (int32)floor((double)_cosineTable.at(angleToTableIndex(srcAngle)) * srcDepth);
	r3->pos = Point3(srcAngleX + _starfieldPosition.x, 0, srcAngleZ + _starfieldPosition.z);

	int32 destAngleX = (int32)floor((double)_sineTable.at(angleToTableIndex(destAngle)) * destDepth);
	int32 destAngleZ = (int32)floor((double)_cosineTable.at(angleToTableIndex(destAngle)) * destDepth);
	int32 deltaX = destAngleX + _starfieldPosition.x - r3->pos.x;
	int32 deltaZ = destAngleZ + _starfieldPosition.z - r3->pos.z;
	Angle angle = atan2(deltaX, deltaZ);

	r3->matrix = initSpeedMatrixForXZMovement(angle, initMatrix());

	debugCN(5, kDebugSpace, "initIntroR3ObjectToMove: pos %x,%x,%x; ", r3->pos.x, r3->pos.y, r3->pos.z);

	if (ticks != 0) {
		debugC(5, kDebugSpace, "speed %x,%x,%x\n", r3->speed.x, r3->speed.y, r3->speed.z);
		r3->speed.x = deltaX / ticks;
		r3->speed.z = deltaZ / ticks;
		r3->speed.y = 0;
	} else {
		debugC(5, kDebugSpace, "speed 0\n");
		r3->speed.x = 0;
		r3->speed.z = 0;
		r3->speed.y = 0;
	}
}

void StarTrekEngine::loadSubtitleSprite(int index, Sprite *sprite) {
	if (_showSubtitles) {
		if (index == -1)
			sprite->setBitmap(_resource->loadBitmapFile("blank"));
		else {
			Common::String file = Common::String::format("tittxt%02d", index);
			sprite->setBitmap(_resource->loadBitmapFile(file));
		}
	}
}

} // End of namespace StarTrek
