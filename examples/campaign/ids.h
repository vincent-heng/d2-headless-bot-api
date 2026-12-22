// Names for the ids the campaign uses: levels (Levels.txt rows), town NPCs and bosses (MonStats.txt rows), quest objects
// (Objects.txt rows) and quests (the engine's quest record index). Sources: docs/API_NOTES.md, "Campaign bots".
#pragma once

enum LevelId {
    kRogueEncampment = 1, kBloodMoor, kColdPlains, kStonyField, kDarkWood, kBlackMarsh, kTamoeHighland, kDenOfEvil, kCave1,
    kUndergroundPassage1, kHole1, kPit1, kCave2, kUndergroundPassage2, kHole2, kPit2, kBurialGrounds, kCrypt, kMausoleum, kForgottenTower,
    kTowerCellar1, kTowerCellar2, kTowerCellar3, kTowerCellar4, kTowerCellar5, kMonasteryGate, kOuterCloister, kBarracks, kJail1, kJail2,
    kJail3, kInnerCloister, kCathedral, kCatacombs1, kCatacombs2, kCatacombs3, kCatacombs4, kTristram,
    kLutGholein = 40, kRockyWaste, kDryHills, kFarOasis, kLostCity, kValleyOfSnakes, kCanyonOfTheMagi, kSewers1, kSewers2, kSewers3,
    kHarem1, kHarem2, kPalaceCellar1, kPalaceCellar2, kPalaceCellar3, kStonyTomb1, kHallsOfTheDead1, kHallsOfTheDead2, kClawViper1,
    kStonyTomb2, kHallsOfTheDead3, kClawViper2, kMaggotLair1, kMaggotLair2, kMaggotLair3, kAncientTunnels, kTombFirst, kTombLast = 72,
    kDurielsLair, kArcaneSanctuary,
    kKurastDocks = 75, kSpiderForest, kGreatMarsh, kFlayerJungle, kLowerKurast, kKurastBazaar, kUpperKurast, kKurastCauseway, kTravincal,
    kArachnidLair, kSpiderCavern, kSwampyPit1, kSwampyPit2, kFlayerDungeon1, kFlayerDungeon2, kSwampyPit3, kFlayerDungeon3, kKurastSewers1,
    kKurastSewers2, kRuinedTemple, kDurance1 = 100, kDurance2, kDurance3,
    kPandemoniumFortress = 103, kOuterSteppes, kPlainsOfDespair, kCityOfTheDamned, kRiverOfFlame, kChaosSanctuary,
    kHarrogath = 109, kBloodyFoothills, kFrigidHighlands, kArreatPlateau, kCrystallinePassage, kFrozenRiver, kGlacialTrail, kDrifterCavern,
    kFrozenTundra, kAncientsWay, kIcyCellar, kArreatSummit, kNihlathaksTemple, kHallsOfAnguish, kHallsOfPain, kHallsOfVaught,
    kWorldstoneKeep1 = 128, kWorldstoneKeep2, kWorldstoneKeep3, kThroneOfDestruction, kWorldstoneChamber
};

enum QuestId {
    kQuestDen = 1, kQuestBloodRaven, kQuestMalus, kQuestCain, kQuestCountess, kQuestAndariel,
    kQuestRadament = 9, kQuestStaff, kQuestTaintedSun, kQuestArcane, kQuestSummoner, kQuestDuriel,
    kQuestLamEsen = 17, kQuestKhalim, kQuestGidbinn, kQuestGoldenBird, kQuestTravincal, kQuestMephisto,
    kQuestIzual = 25, kQuestDiablo, kQuestHellforge,
    kQuestShenk = 35, kQuestBarbarians, kQuestAnya, kQuestNihlathak, kQuestAncients, kQuestBaal
};
// Bits of a quest record (bot_quest_state).
enum { kStateCompleted = 0, kStateRewardAwaits = 1, kStateJustCompleted = 13 };

enum NpcId {
    kGheed = 147, kAkara = 148, kKashya = 150, kCharsi = 154, kWarriv = 155, kCainAct1 = 265,
    kAtma = 176, kDrognan = 177, kFara = 178, kGreiz = 198, kJerhyn = 201, kMeshif = 210, kTyrael = 251,
    kAsheara = 252, kHratli = 253, kAlkor = 254, kOrmus = 255,
    kCainAct4 = 246, kHalbu = 257, kTyraelAct4 = 367, kJamella = 405,
    kLarzuk = 511, kAnyaInTown = 512, kMalah = 513, kQualKehk = 515
};

enum MonsterId {
    kCountess = 45, kAndariel = 156, kDuriel = 211, kRadament = 229, kMephisto = 242, kDiablo = 243, kSummoner = 250, kIzual = 256,
    kBloodRaven = 267, kCouncil1 = 345, kCouncil2 = 346, kCouncil3 = 347, kNecroSkeleton = 363, kSmith = 402, kHephasto = 409,
    kBarricade1 = 432, kBarricade2 = 433, kPrisonDoor = 434, kBarricade3 = 524, kBarricade4 = 525, kNihlathak = 526,
    kTalic = 540, kMadawc = 541, kKorlic = 542, kBaalOnThrone = 543, kBaal = 544
};

enum ObjectId {
    kObjCairnStoneFirst = 17, kObjCairnStoneLast = 21, kObjCainGibbet = 26, kObjInifussTree = 30, kObjTownPortal = 59, kObjPermanentPortal = 60,
    kObjDurielPortal = 100, kObjMalus = 108, kObjViperAltar = 149, kObjStaffOrifice = 152, kObjTomeStand = 193, kObjGidbinnAltar = 252,
    kObjArcanePortal = 298, kObjAct4Portal = 342, kObjCubeChest = 354, kObjStaffChest = 356, kObjJournal = 357, kObjHellforge = 376,
    kObjSealFirst = 392, kObjSealLast = 396, kObjCompellingOrb = 404, kObjHeartChest = 405, kObjBrainChest = 406, kObjEyeChest = 407,
    kObjAncientsAltar = 546, kObjFrozenAnya = 558, kObjWorldstonePortal = 563
};
