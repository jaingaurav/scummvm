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

#include "gui/saveload.h"

#include "graphics/thumbnail.h"

#include "common/file.h"
#include "common/savefile.h"
#include "common/serializer.h"

#include "startrek/resource.h"
#include "startrek/room.h"
#include "startrek/startrek.h"

namespace StarTrek {

bool StarTrekEngine::showSaveMenu() {
	GUI::SaveLoadChooser *dialog;
	Common::String desc;
	int slot;

	dialog = new GUI::SaveLoadChooser(true);

	slot = dialog->runModalWithCurrentTarget();
	desc = dialog->getResultString();

	if (desc.empty()) {
		// create our own description for the saved game, the user didn't enter it
		desc = dialog->createDefaultSaveDescription(slot);
	}

	if (desc.size() > 28)
		desc = Common::String(desc.c_str(), 28);

	delete dialog;

	if (slot < 0)
		return true;

	return saveGame(slot, desc);
}

bool StarTrekEngine::showLoadMenu() {
	GUI::SaveLoadChooser *dialog;
	int slot;

	dialog = new GUI::SaveLoadChooser(false);
	slot = dialog->runModalWithCurrentTarget();

	delete dialog;

	if (slot < 0)
		return true;

	return loadGame(slot);
}

const uint32 CURRENT_SAVEGAME_VERSION = 2;

bool StarTrekEngine::saveGame(int slot, Common::String desc) {
	Common::String filename = getSavegameFilename(slot);
	Common::OutSaveFile *out;

	if (!(out = _saveFileMan->openForSaving(filename))) {
		warning("Can't create file '%s', game not saved", filename.c_str());
		return false;
	} else {
		debug(3, "Successfully opened %s for writing", filename.c_str());
	}

	SavegameMetadata meta;
	meta.version = CURRENT_SAVEGAME_VERSION;
	memset(meta.description, 0, sizeof(meta.description));
	strncpy(meta.description, desc.c_str(), SAVEGAME_DESCRIPTION_LEN);

	TimeDate curTime;
	_system->getTimeAndDate(curTime);
	meta.setSaveTimeAndDate(curTime);
	meta.playTime = g_engine->getTotalPlayTime();

	if (!saveOrLoadMetadata(nullptr, out, &meta)) {
		delete out;
		return false;
	}
	if (!saveOrLoadGameData(nullptr, out, &meta)) {
		delete out;
		return false;
	}

	out->finalize();
	delete out;
	return true;
}

bool StarTrekEngine::loadGame(int slot) {
	Common::String filename = getSavegameFilename(slot);
	Common::InSaveFile *in;

	if (!(in = _saveFileMan->openForLoading(filename))) {
		warning("Can't open file '%s', game not loaded", filename.c_str());
		return false;
	} else {
		debug(3, "Successfully opened %s for loading", filename.c_str());
	}

	SavegameMetadata meta;
	if (!saveOrLoadMetadata(in, nullptr, &meta)) {
		delete in;
		return false;
	}

	if (meta.version > CURRENT_SAVEGAME_VERSION) {
		delete in;
		error("Savegame version (%u) is newer than current version (%u). A newer version of ScummVM is needed", meta.version, CURRENT_SAVEGAME_VERSION);
	}

	if (!saveOrLoadGameData(in, nullptr, &meta)) {
		delete in;
		return false;
	}

	delete in;

	_lastGameMode = _gameMode;

	if (_gameMode == GAMEMODE_AWAYMISSION) {
		for (int i = 0; i < NUM_ACTORS; i++) {
			Actor *a = &_actorList[i];
			if (a->spriteDrawn) {
				if (a->animType != 1)
					a->animFile = SharedPtr<Common::MemoryReadStreamEndian>(_resource->loadFile(a->animFilename + ".anm"));
				_gfx->addSprite(&a->sprite);
				a->sprite.setBitmap(loadAnimationFrame(a->bitmapFilename, a->scale));
			}
		}
	} else if (_gameMode == -1) {
		initBridge(true);
		// The loaded mode becomes the previous mode for every branch (1e8e:0731),
		// which is the assignment above. This branch's loaded mode is -1, so it has
		// to be corrected (1e8e:0771) or main's comparison would run a mode change
		// and tear down the bridge this branch has just set up.
		_lastGameMode = GAMEMODE_BRIDGE;
	} else {
		_resource->setTxtFileName(_missionToLoad);
		initBridge(false);
	}

	// None of the three branches returns to its caller in the DOS build: each ends in
	// a longjmp into the setjmp at the top of main's loop (252f:016d), carrying the
	// loaded mode as the value - 2 from the away mission branch (1e8e:074d) and 1
	// from both bridge branches (1e8e:077c, 1e8e:07a6).
	_resetGameMode = true;

	return true;
}

// One object in space, as much of it as is state rather than working room. The DOS
// build writes the whole structure by value (0x1ce bytes, 1972:407c) and reinstalls
// the two far function pointers from the object's type on the way back in
// (1972:40e0 through 1972:4117), those being the only fields a copy cannot carry.
// Here the handlers are chosen by objectType at every call, so nothing stands in for
// them, and the projected position, the chosen view and the bitmap it names are all
// remade by the next redraw.
void StarTrekEngine::saveLoadR3(Common::Serializer &ser, R3 *r3) {
	ser.syncAsSint32LE(r3->pos.x);
	ser.syncAsSint32LE(r3->pos.y);
	ser.syncAsSint32LE(r3->pos.z);
	for (int i = 0; i < 3; i++) {
		r3->matrix[i].x.saveLoadWithSerializer(ser);
		r3->matrix[i].y.saveLoadWithSerializer(ser);
		r3->matrix[i].z.saveLoadWithSerializer(ser);
	}
	ser.syncAsSint16LE(r3->objectType);
	ser.syncAsSint16LE(r3->shapeId);
	ser.syncAsSint16LE(r3->boundRadius);
	ser.syncAsSint16LE(r3->scale);
	ser.syncAsSint16LE(r3->speed.x);
	ser.syncAsSint16LE(r3->speed.y);
	ser.syncAsSint16LE(r3->speed.z);

	for (int i = 0; i < ARRAYSIZE(r3->weapons); i++) {
		R3Weapon *weapon = &r3->weapons[i];
		ser.syncAsUint32LE(weapon->nextFireFrame);
		ser.syncAsSint16LE(weapon->lifetime);
		ser.syncAsSint16LE(weapon->speed);
		ser.syncAsSint16LE(weapon->reload);
		ser.syncAsSint32LE(weapon->muzzle.x);
		ser.syncAsSint32LE(weapon->muzzle.y);
		ser.syncAsSint32LE(weapon->muzzle.z);
		ser.syncAsSint16LE(weapon->shapeId);
	}
	for (int i = 0; i < NUM_R3_SIDES; i++) {
		ser.syncAsSint16LE(r3->shields[i].fitted);
		ser.syncAsSint16LE(r3->shields[i].maxCharge);
		ser.syncAsSint16LE(r3->shields[i].charge);
	}
	for (int i = 0; i < kR3NumSystems; i++) {
		ser.syncAsSint16LE(r3->systems[i].fitted);
		ser.syncAsSint16LE(r3->systems[i].maxCharge);
		ser.syncAsSint16LE(r3->systems[i].charge);
	}

	ser.syncAsSint16LE(r3->shieldsRequested);
	ser.syncAsSint16LE(r3->shieldsUp);
	ser.syncAsSint16LE(r3->weaponsRequested);
	ser.syncAsSint16LE(r3->weaponsArmed);
	ser.syncAsSint16LE(r3->cloakDevice);
	ser.syncAsSint16LE(r3->cloakRequested);
	ser.syncAsSint16LE(r3->cloakActive);
	ser.syncAsSint16LE(r3->cloakPhase);
	ser.syncAsSint16LE(r3->power);

	ser.syncAsSint32LE(r3->pitchCommand);
	ser.syncAsSint32LE(r3->yawCommand);
	ser.syncAsSint32LE(r3->rollCommand);
	ser.syncAsSint32LE(r3->pitchRate);
	ser.syncAsSint32LE(r3->yawRate);
	ser.syncAsSint32LE(r3->rollRate);
	ser.syncAsSint32LE(r3->accumPitch);
	ser.syncAsSint32LE(r3->accumYaw);
	ser.syncAsSint32LE(r3->accumRoll);
	ser.syncAsSint32LE(r3->thrust);
	ser.syncAsSint32LE(r3->maxAccel);
	ser.syncAsSint32LE(r3->speedScalar);
	for (int i = 0; i < ARRAYSIZE(r3->shipParams); i++)
		ser.syncAsSint16LE(r3->shipParams[i]);

	ser.syncAsSint16LE(r3->maneuverTimer);
	ser.syncAsSint16LE(r3->maneuverSubState);
	ser.syncAsSint16LE(r3->maneuverId);
	ser.syncAsSint32LE(r3->range);
	ser.syncAsSint32LE(r3->closingRate);
	ser.syncAsSint32LE(r3->preferredRange);
	ser.syncAsSint16LE(r3->retreating);
	ser.syncAsSint16LE(r3->destroyed);
	ser.syncAsSint16LE(r3->explosionFrame);

	// The DOS build's load zeroes this one as it reads each ship back (1972:42e1), so
	// a restored ship starts its next attack run from the beginning.
	r3->attackState = 0;
}

bool StarTrekEngine::saveOrLoadGameData(Common::SeekableReadStream *in, Common::WriteStream *out, SavegameMetadata *meta) {
	Common::Serializer ser(in, out);

	if (ser.isLoading()) {
		if (_lastGameMode == GAMEMODE_BRIDGE)
			cleanupBridge();
		else // Assume GAMEMODE_AWAYMISSION
			unloadRoom();
		// Everything live goes off the object list before anything is read back, which
		// is what the DOS build's load does with the 0x30 slot list (1972:4246). It
		// also clears the damage control order, which the save does not carry
		// (1972:42f4 passes -1 to the routine that sets it).
		resetBattle();
	}

	ser.syncAsUint16LE(_gameMode);

	// The ship and any enemies, in the order the DOS build writes them (1972:41cb).
	if (meta->version >= 2) {
		saveLoadR3(ser, &_enterpriseR3);
		ser.syncAsSint16LE(_bridgeShipCount);
		for (int i = 0; i < ARRAYSIZE(_bridgeShipR3); i++)
			saveLoadR3(ser, &_bridgeShipR3[i]);

		// A battle the DOS build is fighting is in the save as the index of the
		// installed frame handler (1e8e:034c writes it, 1e8e:0718 indexes it back out
		// of the table at DS:0x6c). The port fights one from the bridge loop instead,
		// so what has to come back is which battle is on and how it ends; without it
		// the restored enemies would never be finished with.
		ser.syncAsByte(_battle.active);
		ser.syncAsSint16LE(_battle.endSequence);
		ser.syncAsByte(_battle.endsOnOwnDamage);
		ser.syncAsByte(_battle.lost);

		if (ser.isLoading()) {
			// The stats came out of the save, so loadBridge() must not reload them
			// over the top and put the ship back at the origin undamaged.
			_enterpriseStatsLoaded = true;
			// Only the enemies go back on the object list. The Enterprise is the
			// camera and is not drawn, and the only states that put her on it are the
			// cutscenes and the wreck, none of which a save can be taken during.
			for (int i = 0; i < _bridgeShipCount; i++) {
				if (_bridgeShipR3[i].objectType != kR3ObjectNone)
					addR3(&_bridgeShipR3[i]);
			}
		}
	}

	Common::String midiFilename = _sound->_loadedMidiFilename;
	ser.syncString(midiFilename);
	ser.syncAsSint16LE(_sound->_loopingMidiTrack);

	if (ser.isLoading()) {
		if (midiFilename.empty())
			_sound->clearAllMidiSlots();
		else {
			_sound->loadMusicFile(midiFilename);
			_sound->playMidiTrackInSlot(0, _sound->_loopingMidiTrack);
		}
	}

	// The DOS build writes four bytes here (1e8e:0251), which is the width of the
	// counter: 11dc:0574 carries it with ADD and ADC and the frame handler reads the
	// pair at 11dc:1e0d.
	if (meta->version >= 2)
		ser.syncAsUint32LE(_frameIndex);
	else
		ser.syncAsUint16LE(_frameIndex);
	ser.syncAsUint16LE(_mouseControllingShip);
	if (meta->version >= 1) {
		ser.syncAsSint16LE(_enterpriseState.inOrbit);
		ser.syncAsSint16LE(_enterpriseState.underAttack);
		ser.syncAsSint16LE(_randomEncounterType);

		if (meta->version < 2) {
			// Two of three placeholders a version 1 savegame carries; nothing here ever
			// set them, so all three were written as zeros.
			int16 encounterHailDelay = 0;
			int32 sequenceFrame = 0;
			ser.syncAsSint16LE(encounterHailDelay);
			ser.syncAsSint32LE(sequenceFrame);
		}

		ser.syncAsSint16LE(_currentPlanet);
		ser.syncAsSint16LE(_targetPlanet);

		if (meta->version < 2) {
			// The third of them.
			int16 cameraDirection = 0;
			ser.syncAsSint16LE(cameraDirection);
		}
	}

	ser.syncString(_missionToLoad);

	if (meta->version >= 1) {
		// The DOS build writes the whole reserve as one twelve byte block, the flag
		// first (1e8e:02de). Version 1 savegames held only the flag, always zero, so
		// they come back to a fresh reserve.
		if (ser.isLoading() && meta->version < 2)
			_emergencyPower.reset();
		ser.syncAsSint16LE(_emergencyPower.active);
		if (meta->version >= 2) {
			ser.syncAsSint32LE(_emergencyPower.framesLeft);
			ser.syncAsSint16LE(_emergencyPower.perFrame);
			ser.syncAsSint16LE(_emergencyPower.reloadPerFrame);
			ser.syncAsSint16LE(_emergencyPower.reloadFrames);
		}

		ser.syncAsUint16LE(_hailedTarget);
		ser.syncAsSint16LE(_lastMissionId);
		for (int i = 0; i < 7; i++) {
			ser.syncAsUint16LE(_missionPoints[i]);
		}
	}

	ser.syncString(_sound->_loopingAudioName);

	if (ser.isLoading()) {
		if (!_sound->_loopingAudioName.empty())
			_sound->playVoc(_sound->_loopingAudioName);
	}

	if (meta->version >= 1) {
		ser.syncAsSint16LE(_bridgeSequenceToLoad);
	}

	for (int i = 0; i < NUM_OBJECTS; i++) {
		ser.syncAsByte(_itemList[i].have);
	}

	if (_gameMode == GAMEMODE_AWAYMISSION) {
		ser.syncString(_missionName);
		ser.syncAsSint16LE(_roomIndex);

		if (ser.isLoading()) {
			_gfx->fadeoutScreen();
			_resource->setTxtFileName("ground");

			// This must be done before loading the actor variables, since this clears
			// them.
			loadRoom(_missionName, _roomIndex);
		}

		ser.syncAsUint32LE(_roomFrameCounter);
		// Not redundant: the DOS build writes the frame counter in the away mission
		// block (1e8e:0033) as well as the common section (1e8e:0251), four bytes
		// both times.
		ser.syncAsUint32LE(_frameIndex);

		byte filler = 0;

		// Serialize the "actor" class
		for (int i = 0; i < NUM_ACTORS; i++) {
			Actor *a = &_actorList[i];
			ser.syncAsUint16LE(a->spriteDrawn);
			ser.syncString(a->animFilename);
			if (a->animFilename.size() < 15) {
				filler = 0;
				for (uint j = 0; j < 16 - a->animFilename.size() - 1; ++j)
					ser.syncAsByte(filler);	// make sure that exactly 16 bytes are synced
			}
			a->animFilename.trim();

			ser.syncAsUint16LE(a->animType);

			a->sprite.saveLoadWithSerializer(ser);

			ser.syncString(a->bitmapFilename);
			if (a->bitmapFilename.size() < 9) {
				filler = 0;
				for (uint j = 0; j < 10 - a->bitmapFilename.size() - 1; ++j)
					ser.syncAsByte(filler);	// make sure that exactly 10 bytes are synced
			}
			a->bitmapFilename.trim();

			a->scale.saveLoadWithSerializer(ser);
			// Can't save "animFile" (will be reloaded)
			ser.syncAsUint16LE(a->numAnimFrames);
			ser.syncAsUint16LE(a->animFrame);
			ser.syncAsUint32LE(a->frameToStartNextAnim);
			ser.syncAsSint16LE(a->pos.x);
			ser.syncAsSint16LE(a->pos.y);
			ser.syncAsUint16LE(a->field60);
			ser.syncAsUint16LE(a->field62);
			ser.syncAsUint16LE(a->triggerActionWhenAnimFinished);
			ser.syncAsUint16LE(a->finishedAnimActionParam);
			ser.syncString(a->animationString2);
			if (a->animationString2.size() < 7) {
				filler = 0;
				for (uint j = 0; j < 8 - a->animationString2.size() - 1; ++j)
					ser.syncAsByte(filler);	// make sure that exactly 8 bytes are synced
			}
			ser.syncAsUint16LE(a->field70);
			ser.syncAsUint16LE(a->field72);
			ser.syncAsUint16LE(a->field74);
			ser.syncAsUint16LE(a->field76);
			ser.syncAsSint16LE(a->iwSrcPosition);
			ser.syncAsSint16LE(a->iwDestPosition);
			a->granularPosX.saveLoadWithSerializer(ser);
			a->granularPosY.saveLoadWithSerializer(ser);
			a->speedX.saveLoadWithSerializer(ser);
			a->speedY.saveLoadWithSerializer(ser);
			ser.syncAsSint16LE(a->dest.x);
			ser.syncAsSint16LE(a->dest.y);
			ser.syncAsUint16LE(a->field90);
			ser.syncAsByte(a->field92);
			ser.syncAsByte(a->direction);
			ser.syncAsUint16LE(a->field94);
			ser.syncAsUint16LE(a->field96);
			ser.syncString(a->animationString);
			if (a->animationString.size() < 9) {
				filler = 0;
				for (uint j = 0; j < 10 - a->animationString.size() - 1; ++j)
					ser.syncAsByte(filler);	// make sure that exactly 10 bytes are synced
			}
			ser.syncAsUint16LE(a->fielda2);
			ser.syncAsUint16LE(a->fielda4);
			ser.syncAsUint16LE(a->fielda6);
		}

		Common::String unused = getScreenName();
		ser.syncString(unused);

		// Away mission struct
		for (int i = 0; i < 8; i++)
			ser.syncAsSint16LE(_awayMission.timers[i]);
		ser.syncAsSint16LE(_awayMission.mouseX);
		ser.syncAsSint16LE(_awayMission.mouseY);
		for (int i = 0; i < 4; i++)
			ser.syncAsSint16LE(_awayMission.crewGetupTimers[i]);
		ser.syncAsByte(_awayMission.disableWalking);
		ser.syncAsByte(_awayMission.disableInput);
		ser.syncAsByte(_awayMission.redshirtDead);
		ser.syncAsByte(_awayMission.activeAction);
		ser.syncAsByte(_awayMission.activeObject);
		ser.syncAsByte(_awayMission.passiveObject);
		ser.syncAsByte(_awayMission.rdfStillDoDefaultAction);
		ser.syncAsByte(_awayMission.crewDownBitset);
		for (int i = 0; i < 4; i++)
			ser.syncAsByte(_awayMission.crewDirectionsAfterWalk[i]);

		if (_missionName == "DEMON") {
			_awayMission.demon.saveLoadWithSerializer(ser);
			_room->_roomVar.demon.saveLoadWithSerializer(ser);
		} else if (_missionName == "TUG") {
			_awayMission.tug.saveLoadWithSerializer(ser);
			_room->_roomVar.tug.saveLoadWithSerializer(ser);
		} else if (_missionName == "LOVE") {
			_awayMission.love.saveLoadWithSerializer(ser);
			_room->_roomVar.love.saveLoadWithSerializer(ser);
		} else if (_missionName == "MUDD") {
			_awayMission.mudd.saveLoadWithSerializer(ser);
			_room->_roomVar.mudd.saveLoadWithSerializer(ser);
		} else if (_missionName == "FEATHER") {
			_awayMission.feather.saveLoadWithSerializer(ser);
			_room->_roomVar.feather.saveLoadWithSerializer(ser);
		} else if (_missionName == "TRIAL") {
			_awayMission.trial.saveLoadWithSerializer(ser);
			_room->_roomVar.trial.saveLoadWithSerializer(ser);
		} else if (_missionName == "SINS") {
			_awayMission.sins.saveLoadWithSerializer(ser);
			_room->_roomVar.sins.saveLoadWithSerializer(ser);
		} else if (_missionName == "VENG") {
			_awayMission.veng.saveLoadWithSerializer(ser);
			_room->_roomVar.veng.saveLoadWithSerializer(ser);
		}

		// The action queue
		if (ser.isLoading()) {
			_actionQueue = Common::Queue<Action>();
			int16 n = 0;
			ser.syncAsSint16LE(n);
			for (int i = 0; i < n; i++) {
				Action a;
				a.saveLoadWithSerializer(ser);
				_actionQueue.push(a);
			}
		} else { // Saving
			int16 n = _actionQueue.size();
			ser.syncAsSint16LE(n);
			for (int i = 0; i < n; i++) {
				Action a = _actionQueue.pop();
				a.saveLoadWithSerializer(ser);
				_actionQueue.push(a);
			}
		}

		// Original game located changes in RDF files and saved them. Since RDF files
		// aren't modified directly here, that's skipped.

		ser.syncAsSint16LE(_objectHasWalkPosition);
		ser.syncAsSint16LE(_objectWalkPosition.x);
		ser.syncAsSint16LE(_objectWalkPosition.y);

		for (int i = 0; i < MAX_BUFFERED_WALK_ACTIONS; i++) {
			_actionOnWalkCompletion[i].saveLoadWithSerializer(ser);
			ser.syncAsByte(_actionOnWalkCompletionInUse[i]);
		}

		ser.syncAsSint16LE(_warpHotspotsActive);
	}

	return true;
}

Common::String StarTrekEngine::getSavegameFilename(int slotId) const {
	Common::String saveLoadSlot = _targetName;
	saveLoadSlot += Common::String::format(".%.3d", slotId);
	return saveLoadSlot;
}


// Static function (reused in detection.cpp)
bool saveOrLoadMetadata(Common::SeekableReadStream *in, Common::WriteStream *out, SavegameMetadata *meta) {
	Common::Serializer ser(in, out);

	ser.syncAsUint32LE(meta->version);
	ser.syncBytes((byte *)meta->description, SAVEGAME_DESCRIPTION_LEN + 1);

	// Thumbnail
	if (ser.isLoading()) {
		if (!::Graphics::loadThumbnail(*in, meta->thumbnail))
			meta->thumbnail = nullptr;
	} else
		::Graphics::saveThumbnail(*out);

	// Creation date/time
	ser.syncAsUint32LE(meta->saveDate);
	debugC(5, kDebugSavegame, "Save date: %d", meta->saveDate);
	ser.syncAsUint16LE(meta->saveTime);
	debugC(5, kDebugSavegame, "Save time: %d", meta->saveTime);
	ser.syncAsByte(meta->saveTimeSecs); // write seconds of save time as well
	ser.syncAsUint32LE(meta->playTime);
	debugC(5, kDebugSavegame, "Play time: %d", meta->playTime);

	return true;
}

} // End of namespace StarTrek
