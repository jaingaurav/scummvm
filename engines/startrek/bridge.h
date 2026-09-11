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

#ifndef STARTREK_BRIDGE_H
#define STARTREK_BRIDGE_H

namespace StarTrek {

enum BridgeMenuEvent {
	kBridgeNone = -1,
	kBridgeKirkCommand = 0,
	kBridgeFirePhasers = 1,
	kBridgeFireTorpedoes = 2,
	kBridgeStarfieldFullScreen = 3,
	kBridgeKirkCaptainsLog = 16,
	kBridgeKirkTransporter = 17,
	kBridgeKirkOptions = 18,
	kBridgeSpock = 32,
	kBridgeSpockComputer = 33,
	kBridgeScottyDamageControl = 48,
	kBridgeScottyEmergencyPower = 49,
	kBridgeUhura = 64,
	kBridgeSuluOrbit = 80,
	kBridgeSuluShields = 81,
	kBridgeChekovNavigation = 96,
	kBridgeChekovWeapons = 97,
	kBridgeChekovRepairShields = 112,
	kBridgeChekovRepairPhasers = 113,
	kBridgeChekovRepairPhotonTorpedoes = 114,
	kBridgeChekovRepairSensors = 115,
	kBridgeChekovRepairBridge = 116,
	kBridgeChekovRepairHull = 117,
	kBridgeChekovRepairWarpDrives = 118,
	kBridgeSuluTargetAnalysis = 119
};

enum Planet {
	kPlanetNone = -1,
	kPlanetCenturius = 0,
	kPlanetCameronsStar = 1,
	kPlanetArk7 = 2,      // Chapter 3: Love's Labor Jeopardized (love)
	kPlanetHarlequin = 3, // Chapter 4: Another Fine Mess (mudd)
	kPlanetHarrapa = 4,
	kPlanetElasiPrime = 5,
	kPlanetDigifal = 6, // Chapter 5A: The Feathered Serpent (feather)
	kPlanetStrahkeer = 7,
	kPlanetHrakkour = 8, // Chapter 5B: The Feathered Serpent (trial)
	kPlanetTriRhoNautica = 9,
	kPlanetShivaOmicron = 10,
	kPlanetAlphaProxima = 11, // Chapter 6: The Old Devil Moon (sins)
	kPlanetOmegaMaelstrom = 12,
	kPlanetArgosIV = 13,
	kPlanetBetaMyamid = 14, // Chapter 2: Hijacked (tug)
	kPlanetSirius = 15,
	kPlanetSigmaZhukova = 16,
	kPlanetCastor = 17,
	kPlanetPollux = 18, // Chapter 1: Demon world (demon)
	kPlanetChristgen = 19
};

enum BridgeTalkers {
	kBridgeTalkerNone = -1,
	kBridgeTalkerKirk = 0,
	kBridgeTalkerSpock,
	kBridgeTalkerSulu,
	kBridgeTalkerChekov,
	kBridgeTalkerUhura,
	kBridgeTalkerScotty,
	kBridgeTalkerMcCoy,
	kBridgeTalkerCaptainsLog,
	kBridgeTalkerElasiCaptain,
	kBridgeTalkerElasiCereth,
	kBridgeTalkerAutobeacon,
	kBridgeTalkerHarryMuddsVoice,
	kBridgeTalkerHarryMudd,
	kBridgeTalkerTaraz,
	kBridgeTalkerAdmiralKenka,
	kBridgeTalkerKallarax
};

enum RandomEncounterType {
	kRandomEncounterNone = 0,
	kRandomEncounterKlingon = 1,
	kRandomEncounterRomulan = 2,
	kRandomEncounterElasi = 3
};

// What the combat model has to tell the crew. The bridge picks the speaker and
// the words, so the simulation carries no dialogue. The DOS build's dispatcher
// speaks a third damage line, BRID_S47 "We can't maintain our speed!"
// (11dc:1d43), but nothing in the bridge or combat modules ever queues its type,
// so there is no event for it here.
enum BridgeEvent {
	kBridgeEventShieldsFailing,
	kBridgeEventWeaponsOffline,
	kBridgeEventRepaired // arg: the system, or kR3RepairShields
};

enum BridgeSequence {
	kSeqNone = -1,
	// -- Chapter 1 ----
	kSeqStartMissionDemon = 0,
	kSeqEndMockBattle = 1,
	kSeqShowDebriefDemon = 2,
	kSeqArrivedAtPolluxV = 3,
	kSeqEndMissionDemon = 4,
	// -- Chapter 2 ----
	kSeqStartMissionTug = 5,
	kSeqStartElasiPirateBattle = 6,
	kSeqArrivedAtBetaMyamid = 7,
	kSeqApproachedTheMasada = 8,
	kSeqEndMissionTug = 9,
	// -- Chapter 3 ----
	kSeqStartMissionLove = 10,
	kSeqAfterLoveDebrief = 11,
	kSeqStartRomulanBattle = 12,
	kSeqAfterRomulanBattle = 13,
	kSeqArrivedAtArk7 = 14,
	kSeqEndMissionLove = 15,
	// -- Chapter 4 ----
	kSeqStartMissionMudd = 16,
	kSeqFightElasiShipsAndContactMudd = 17,
	kSeqEndMissionMudd = 18,
	// -- Chapter 5 ----
	kSeqStartMissionFeather = 19,
	kSeqTarazArrives = 20,
	kSeqEndMissionFeather = 21,
	kSeqStartMissionTrial = 22,
	kSeqEndMissionTrial = 23,	// In the original, the same function was used for both start and end
	// -- Chapter 6 ----
	kSeqStartMissionSins = 24,
	kSeqEndMissionSins = 25,
	// -- Chapter 7 ----
	kSeqStartMissionVeng = 26,
	kSeqEndMissionVengAndGame = 27,

	// The DOS build runs a battle inline within the sequence that starts it. Here the
	// battle must be fought before the sequence can continue, so the follow-on is
	// split into a sequence of its own. These two are not in the DOS build's numbering.
	kSeqAfterElasiPirateBattle = 28,
	kSeqAfterMuddElasiBattle = 29,
	kSeqAfterKlrtaBattle = 30,
	kSeqAfterTrialKlrtaBattle = 31
};

} // End of namespace StarTrek

#endif
