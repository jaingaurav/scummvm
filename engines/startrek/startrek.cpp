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


#include "base/plugins.h"
#include "base/version.h"
#include "common/archive.h"
#include "common/config-manager.h"
#include "common/debug-channels.h"
#include "common/error.h"
#include "common/events.h"
#include "common/file.h"
#include "common/macresman.h"

#include "graphics/pixelformat.h"
#include "graphics/surface.h"

#include "engines/util.h"
#include "video/qt_decoder.h"

#include "startrek/console.h"
#include "startrek/iwfile.h"
#include "startrek/lzss.h"
#include "startrek/resource.h"
#include "startrek/room.h"
#include "startrek/startrek.h"

namespace StarTrek {

StarTrekEngine::StarTrekEngine(OSystem *syst, const StarTrekGameDescription *gamedesc) :
	Engine(syst),
	_gameDescription(gamedesc),
	_randomSource("Star Trek"),
	_planetRandom("Star Trek planet surfaces"),
	_kirkActor(&_actorList[0]),
	_spockActor(&_actorList[1]),
	_mccoyActor(&_actorList[2]),
	_redshirtActor(&_actorList[3]),
	_planetTexture(nullptr),
	_r3LastTargetHit(nullptr),
	_planetData(nullptr),
	_planetTextureKey(-1),
	_bridgeShipCount(0),
	_bridgePlanetSpin(0),
	_bridgeScannerStep(0),
	_sineTable(1024),
	_cosineTable(1024) {
	initR3AngleTables();
	for (int i = 0; i < ARRAYSIZE(_r3CloakMaps); i++)
		_r3CloakMaps[i] = nullptr;
	_bridgeRepairTarget = kR3RepairNone;
	_battle.reset();
	_battle.lost = false;
	_emergencyPower.reset();
	_enterpriseRollKey = 0;
	_bridgeFullScreen = false;
	_starfieldMagnification = BRIDGE_VIEW_MAGNIFICATION;
	_restartGame = false;
	_confineBridgeCursor = false;
	_analysisPanelBackup = nullptr;
	_r3ScratchBitmap = nullptr;
	for (int i = 0; i < ARRAYSIZE(_planetBitmaps); i++)
		_planetBitmaps[i] = nullptr;
	for (int i = 0; i < NUM_STARS; i++)
		_starBitmaps[i] = nullptr;
	_bridgeEventCount = 0;
	_enterpriseStatsLoaded = false;

	// The pool is scanned whole when a battle is torn down, so every slot has to
	// start empty or delR3() frees a bitmap that was never loaded.
	for (int i = 0; i < ARRAYSIZE(_r3Projectiles); i++)
		_r3Projectiles[i] = R3();

	if (getPlatform() == Common::kPlatformAmiga)
		error("Amiga versions of Star Trek: 25th Anniversary are not yet supported");
	else if (getGameType() == GType_STJR)
		error("Star Trek: Judgment Rites is not yet supported");

	_gfx = nullptr;
	_activeMenu = nullptr;
	_sound = nullptr;
	_room = nullptr;
	_resource = nullptr;

	memset(_actionOnWalkCompletionInUse, 0, sizeof(_actionOnWalkCompletionInUse));

	_clockTicks = 0;

	_musicEnabled = true;
	_sfxEnabled = true;
	_word_467a6 = true;
	_musicWorking = true;
	_sfxWorking = true;
	_finishedPlayingSpeech = false;

	_lookActionBitmapIndex = 0;

	_mouseControllingShip = false;
	_keyboardControlsMouse = true;
	_heldCursorKey = Common::KEYCODE_INVALID;
	_heldCursorKeyChanged = false;
	_heldCursorKeyTick = 0;

	_inQuitGameMenu = false;
	_textDisplayMode = TEXTDISPLAY_SUBTITLES;
	_textboxVar2 = 0;
	_textboxVar6 = 0;
	_textboxHasMultipleChoices = false;

	_missionToLoad = "";
	_roomIndexToLoad = 0;
	_mapFile = nullptr;
	_iwFile = nullptr;

	_showSubtitles = true;
	Common::fill(_r3List, _r3List + NUM_SPACE_OBJECTS, (R3 *)nullptr);
	Common::fill(_orderedR3List, _orderedR3List + NUM_SPACE_OBJECTS, (R3 *)nullptr);

	for (int i = 0; i < NUM_OBJECTS; i++)
		_itemList[i] = g_itemList[i];

	for (int i = 0; i < MAX_BAN_FILES; i++)
		_banFiles[i] = nullptr;

	_targetPlanet = -1;
	_currentPlanet = -1;
	_gameIsPaused = false;
	_hailedTarget = false;
	_sinsBriefingGiven = false;
	_featherTarazDue = false;
	_featherTarazDelay = 0;
	_featherTarazHostile = false;
	_deadMasadaPrisoners = 0;
	_beamDownAllowed = true;
	_missionEndFlag = 0;
	_randomEncounterType = 0;
	_lastMissionId = -1;
	Common::fill(_missionPoints, _missionPoints + 7, 0);

	_awayMission.demon.missionScore = 0;
	_awayMission.tug.missionScore = 0;
	_awayMission.love.missionScore = 0;
	_awayMission.mudd.missionScore = 0;
	_awayMission.feather.missionScore = 0;
	_awayMission.trial.missionScore = 0;
	_awayMission.sins.missionScore = 0;
	_awayMission.veng.missionScore = 0;

	const Common::FSNode gameDataDir(ConfMan.getPath("path"));
	SearchMan.addSubDirectoryMatching(gameDataDir, "patches");
}

StarTrekEngine::~StarTrekEngine() {
	delete _activeMenu->nextMenu;
	delete _activeMenu;

	delete[] _planetTexture;
	delete[] _planetData;

	for (int i = 0; i < ARRAYSIZE(_r3CloakMaps); i++)
		delete[] _r3CloakMaps[i];
	delete[] _analysisPanelBackup;
	delete _r3ScratchBitmap;
	freeR3Caches();
	for (int i = 0; i < NUM_STARS; i++)
		delete _starBitmaps[i];

	delete _gfx;
	delete _sound;
	delete _resource;
}

// Where a new game begins, for the launch and for Restart alike. FUN_252f_0000
// plays the intro once (252f:00bd) and opens its mode loop on the bridge
// (252f:01a1). Returns the mode to run; the demo has no intro and starts in its
// one away mission.
int StarTrekEngine::startNewGame() {
	_gfx->replaceMouseBitmap(!(getFeatures() & GF_DEMO) ? "pushbtn" : "cursor");

	if ((getFeatures() & GF_CDROM) || !(getFeatures() & GF_DEMO)) {
		playIntro();
		_missionToLoad = "DEMON";
		_bridgeSequenceToLoad = 0;
		return GAMEMODE_BRIDGE;
	}

	_missionToLoad = "DEMO";
	_bridgeSequenceToLoad = -1;
	return GAMEMODE_AWAYMISSION;
}

Common::Error StarTrekEngine::run() {
	const Common::FSNode gameDataDir(ConfMan.getPath("path"));
	SearchMan.addSubDirectoryMatching(gameDataDir, "misc");

	bool isDemo = getFeatures() & GF_DEMO;
	_resource = new Resource(getPlatform(), isDemo);
	_gfx = new Graphics(this);
	_sound = new Sound(this);
	setDebugger(new Console(this));

	initGraphics(SCREEN_WIDTH, SCREEN_HEIGHT);
	initializeEventsAndMouse();

	if (!isDemo)
		loadBridgeComputerTopics();

	_gfx->setMouseBitmap(!isDemo ? "pushbtn" : "cursor");

	bool loadedSave = false;

	if (ConfMan.hasKey("save_slot")) {
		if (!loadGame(ConfMan.getInt("save_slot")))
			error("Failed to load savegame %d", ConfMan.getInt("save_slot"));
		loadedSave = true;
	}

	if (!loadedSave) {
		runGameMode(startNewGame(), false);
	} else {
		_roomIndexToLoad = -1;
		_bridgeSequenceToLoad = -1;
		runGameMode(_gameMode, true);
	}

	return Common::kNoError;
}

Common::Error StarTrekEngine::runGameMode(int mode, bool resume) {
	_gfx->toggleMouse(true);

	if (!resume) { // Only run this if not just resuming from a savefile
		_frameIndex = 0;
		_lastGameMode = -1;
		_gameMode = mode;

		_sound->stopAllVocSounds();

		_resetGameMode = true;
		if (_gameMode == GAMEMODE_START)
			_gameMode = GAMEMODE_BRIDGE;
	}

	while (true) {
		if (_restartGame) {
			_restartGame = false;
			_resetGameMode = false;
			if (_lastGameMode == GAMEMODE_BRIDGE)
				cleanupBridge();
			else if (_lastGameMode == GAMEMODE_AWAYMISSION)
				unloadRoom();
			resetGameForRestart();
			_gameMode = startNewGame();
			_lastGameMode = -1;
			_frameIndex = 0;
			continue;
		}
		if (_resetGameMode) {
			if (!_sound->_loopingAudioName.empty())
				_sound->playVoc(_sound->_loopingAudioName);
			_resetGameMode = false;
		}
		TrekEvent event;

		if (_gameMode != _lastGameMode) {
			// Cleanup previous game mode
			switch (_lastGameMode) {
			case GAMEMODE_BRIDGE:
				cleanupBridge();
				break;

			case GAMEMODE_AWAYMISSION:
				cleanupAwayMission();
				break;

			case GAMEMODE_BEAMDOWN:
			case GAMEMODE_BEAMUP:
			default:
				break;
			}

			_lastGameMode = _gameMode;

			// Load next game mode
			switch (_gameMode) {
			case GAMEMODE_BRIDGE:
				_sound->loadMusicFile("bridge");
				// 252f:0213 passes 1. The flag gates initStarfieldPosition()
				// (11dc:0b34), which the load path skips (1e8e:0797) because the
				// camera position comes back out of the save; ours does not carry
				// it, so initBridge() still resets it either way.
				initBridge(true);
				break;

			case GAMEMODE_AWAYMISSION:
				initAwayMission();
				break;

			case GAMEMODE_BEAMDOWN:
				_awayMission.redshirtDead = false;
				_sound->loadMusicFile("ground");
				runTransportSequence("teled");
				_gameMode = GAMEMODE_AWAYMISSION;
				continue; // Back to start of loop

			case GAMEMODE_BEAMUP:
				runTransportSequence("teleb");
				_gameMode = GAMEMODE_BRIDGE;
				//sub_15c61();
				_sound->stopAllVocSounds();
				_sound->playVoc("bridloop");
				continue; // Back to start of loop

			default:
				break;
			}
		}

		// Run current game mode
		switch (_gameMode) {
		case GAMEMODE_BRIDGE:
			popNextEvent(&event);
			runBridge();
			break;

		case GAMEMODE_AWAYMISSION:
			runAwayMission();
			break;

		case GAMEMODE_BEAMDOWN:
		case GAMEMODE_BEAMUP:
			error("Can't be here.");
			break;

		default:
			break;
		}
	}

	return Common::kNoError;
}

// The Enterprise and the battle as the constructor leaves them. A load runs this
// first to clear the object list, as FUN_1972_4238 does over its 0x30 slots
// (1972:4246), then reads both back over the top of it.
void StarTrekEngine::resetBattle() {
	// Dropped from the object list if it blew up; loadBridge reloads it undamaged.
	if (hasR3(&_enterpriseR3))
		delR3(&_enterpriseR3);
	_enterpriseR3.destroyed = 0;
	_enterpriseR3.explosionFrame = 0;
	_enterpriseStatsLoaded = false;
	_enterpriseState = EnterpriseState();
	_enterpriseRollKey = 0;

	removeR3Projectiles();
	removeBridgeShips();
	if (hasR3(&_bridgeBillboardR3))
		delR3(&_bridgeBillboardR3);
	_bridgeBillboardR3 = R3();
	_battle.reset();
	_battle.lost = false;
	_bridgeFullScreen = false;
	_starfieldMagnification = BRIDGE_VIEW_MAGNIFICATION;
	_bridgeRepairTarget = kR3RepairNone;
	_r3LastTargetHit = nullptr;
	_bridgeEventCount = 0;
}

// Game state as the constructor leaves it. The DOS build restarts by reloading the
// savegame.new snapshot 2e72:0115 writes at startup (FUN_2e72_0267).
void StarTrekEngine::resetGameForRestart() {
	resetBattle();

	_sound->stopAllVocSounds();
	_sound->_loopingAudioName.clear();

	// The reserve grows with the campaign, so it starts over with it.
	_emergencyPower.reset();
	_awayMission = AwayMission();
	for (int i = 0; i < NUM_OBJECTS; i++)
		_itemList[i] = g_itemList[i];
	Common::fill(_missionPoints, _missionPoints + 7, 0);
	_missionEndFlag = 0;
	_lastMissionId = -1;
	_currentPlanet = -1;
	_targetPlanet = -1;
	_hailedTarget = false;
	_sinsBriefingGiven = false;
	_featherTarazDue = false;
	_featherTarazDelay = 0;
	_featherTarazHostile = false;
	_beamDownAllowed = true;
	_deadMasadaPrisoners = 0;
	_randomEncounterType = 0;
	_missionName = "";
	_roomIndexToLoad = 0;
	_gameIsPaused = false;
}

void StarTrekEngine::runTransportSequence(const Common::String &name) {
	const uint16 crewmanTransportPositions[][2] = {
		{ 0x8e, 0x7c },
		{ 0xbe, 0x7c },
		{ 0x7e, 0x72 },
		{ 0xaa, 0x72 }
	};

	_sound->stopAllVocSounds();
	_gfx->fadeoutScreen();
	removeDrawnActorsFromScreen();
	initActors();

	_gfx->setBackgroundImage("transprt");
	_gfx->clearPri();
	_gfx->loadPalette("palette");
	_gfx->copyBackgroundScreen();
	_system->updateScreen();
	_system->delayMillis(10);

	for (int i = 0; i < (_awayMission.redshirtDead ? 3 : 4); i++) {
		Common::String filename = getCrewmanAnimFilename(i, name);
		int x = crewmanTransportPositions[i][0];
		int y = crewmanTransportPositions[i][1];
		loadActorAnim(i, filename, x, y, 1.0);
		_actorList[i].animationString.clear();
	}

	if (_missionToLoad.equalsIgnoreCase("feather") && name[4] == 'b') {
		loadActorAnim(9, "qteleb", 0x61, 0x79, 1.0);
	} else if (_missionToLoad.equalsIgnoreCase("trial")) {
		if (name[4] == 'd') {
			loadActorAnim(9, "qteled", 0x61, 0x79, 1.0);
		} else if (_missionEndFlag >= 3) {
			loadActorAnim(9, "qteleb", 0x61, 0x79, 1.0);
		}
	}

	loadActorAnim(8, "transc", 0, 0, 1.0);

	// The DOS build keeps the cursor off every frame of the sequence: it calls
	// Sprite::dontDrawNextFrame on the mouse sprite before the first redraw
	// (11dc:2c47) and again on every tick (11dc:2ccc), because drawAllSprites
	// consumes and clears that flag each time (3227:03c1, 3227:0473). A ScummVM
	// cursor stays hidden until it is shown again, so one toggle does the same job.
	_gfx->toggleMouse(false);

	_gfx->drawAllSprites();
	_gfx->fadeinScreen();

	_sound->playSoundEffectIndex(kSfxTransporterEnergize);

	if (name.equalsIgnoreCase("teled"))
		_sound->playSoundEffectIndex(kSfxTransporterDematerialize);
	else
		_sound->playSoundEffectIndex(kSfxTransporterMaterialize);

	while (_actorList[0].field62 == 0) {
		TrekEvent event;
		if (popNextEvent(&event)) {
			if (event.type == TREKEVENT_TICK) {
				_frameIndex++;
				updateActorAnimations();
				_gfx->drawAllSprites();
			}
		}
	}

	// The closing redraw is the one frame of the sequence the DOS build does not
	// hide the cursor for (11dc:2cfb hides only the scan bar), so it is back up
	// before the fade-out.
	_gfx->toggleMouse(true);

	_gfx->drawAllSprites();
	_gfx->fadeoutScreen();
	removeDrawnActorsFromScreen();
	initActors();
}

void StarTrekEngine::playMovie(Common::String filename) {
	if (getPlatform() == Common::kPlatformMacintosh)
		playMovieMac(filename);
	else
		error("Interplay MVE not yet supported");
}

void StarTrekEngine::playMovieMac(Common::String filename) {
	// Swap to 16bpp mode
	initGraphics(512, 384, NULL);

	Video::QuickTimeDecoder *qtDecoder = new Video::QuickTimeDecoder();

	if (!qtDecoder->loadFile(Common::Path(filename)))
		error("Could not open '%s'", filename.c_str());

	bool continuePlaying = true;

	qtDecoder->start();

	while (!qtDecoder->endOfVideo() && !shouldQuit() && continuePlaying) {
		if (qtDecoder->needsUpdate()) {
			const ::Graphics::Surface *frame = qtDecoder->decodeNextFrame();

			if (frame) {
				::Graphics::Surface *convertedFrame = frame->convertTo(_system->getScreenFormat());
				_system->copyRectToScreen(convertedFrame->getPixels(), convertedFrame->pitch, 0, 0, convertedFrame->w, convertedFrame->h);
				_system->updateScreen();
				convertedFrame->free();
				delete convertedFrame;
			}
		}

		Common::Event event;
		while (g_system->getEventManager()->pollEvent(event))
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				continuePlaying = false;

		_system->delayMillis(10);
	}

	delete qtDecoder;

	// Swap back to 8bpp mode
	initGraphics(SCREEN_WIDTH, SCREEN_HEIGHT);
}

uint16 StarTrekEngine::getRandomWord() {
	return _randomSource.getRandomNumber(0xffff);
}

} // End of namespace StarTrek
